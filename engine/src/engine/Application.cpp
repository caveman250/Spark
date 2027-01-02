#include "Application.h"
#include "engine/ui/observers/ScrollBoxObserver.h"
#include "engine/ui/singleton_components/UIRenderComponent.h"
#include "input/InputComponent.h"
#include "net/singleton_components/NetworkSessionComponent.h"
#include "net/util/NetworkUtil.h"
#include "net/util/SimulationUtil.h"
#include "platform/IWindow.h"
#include "render/Renderer.h"
#include "io/VFS.h"
#include "ui/components/TreeNodeComponent.h"
#include "ui/observers/ButtonObserver.h"
#include "ui/observers/RectTransformObserver.h"
#include "ui/observers/TitleBarObserver.h"
#include "ui/systems/TextRenderSystem.h"
#include "ui/systems/ButtonSystem.h"
#include "engine/ui/observers/TreeNodeObserver.h"
#include "engine/ui/observers/ImageObserver.h"
#include "engine/ui/observers/TextObserver.h"
#include "Components.generated.h"
#include "ui/observers/EditableTextObserver.h"

#include "Widgets.generated.h"
#include "Classes.generated.h"
#include "Systems.generated.h"
#include "camera/ActiveCameraComponent.h"
#include "render/components/PointLightComponent.h"
#include "render/singleton_components/MeshRenderComponent.h"
#include "../../../editor/src/editor/singleton_components/DragDropStateComponent.h"
#include "editor/singleton_components/EditorPickComponent.h"
#include "geo/singleton_components/CollisionComponent.h"
#include "navigation/singleton_components/NavMeshComponent.h"
#include "physics/singleton_components/PhysicsComponent.h"
#include "platform/MouseCursorUtil.h"
#include "platform/Process.h"
#include "threads/ThreadPool.h"
#include "profiling/ProfilerProtocol.h"
#include "project/ProjectSettings.h"

namespace se
{
    Application* Application::s_Instance = nullptr;

    static constexpr int MinTickRate = 10;
    static constexpr int MaxTickRate = 240;
    static constexpr double MaxTickBacklog = 0.25;

    // ReSharper disable once CppDFAConstantFunctionResult
    Application* Application::Get()
    {
        return s_Instance;
    }

    void Application::SetArguments(const int argc, char* argv[])
    {
        m_Arguments.assign(argv, argv + argc);
    }

    bool Application::HasArgument(const std::string_view argument) const
    {
        return std::ranges::find(m_Arguments, argument) != m_Arguments.end();
    }

    std::string Application::GetArgumentValue(const std::string_view argument) const
    {
        const auto it = std::ranges::find(m_Arguments, argument);
        return it != m_Arguments.end() && std::next(it) != m_Arguments.end() ? *std::next(it) : std::string();
    }

    bool Application::HasEditorUI() const
    {
#if SPARK_EDITOR
        return !HasArgument("-noeditor");
#else
        return false;
#endif
    }

    bool Application::HasNetworking()
    {
#if SPARK_NETWORKING
        return true;
#else
        return false;
#endif
    }

    void Application::Init()
    {
        threads::ThreadPool::Get().Start();

#if SPARK_PACKAGED
        std::filesystem::current_path(Process::GetApplicationDirectory());
#endif

#if SPARK_EDITOR
        io::VFS::Get().Mount(std::format("{}/{}", ENGINE_DIR, "engine_assets"), "/engine_source_assets", false);
        io::VFS::Get().Mount(std::format("{}/{}", APP_DIR, "assets"), "/source_assets", false);
#endif
        io::VFS::Get().Mount(std::format("{}/{}", ENGINE_DIR, "built"), "/engine_assets", true);
        io::VFS::Get().Mount(std::format("{}/{}", APP_DIR, "built"), "/assets", true);
        io::VFS::Get().Mount(std::format("{}/{}", APP_DIR, "config"), "/config", true);
        io::VFS::Get().Mount(std::format("{}/{}", APP_DIR, "save"), "/save", false);
        io::VFS::Get().Mount(std::format("{}/{}", APP_DIR, "temp"), "/tmp", false);

        LoadPrefs();
        if (const int width = std::atoi(GetArgumentValue("-width").c_str()); width > 0)
        {
            m_WindowSizeX = width;
        }
        if (const int height = std::atoi(GetArgumentValue("-height").c_str()); height > 0)
        {
            m_WindowSizeY = height;
        }

        m_TickRateOverride = std::atoi(GetArgumentValue("-tickrate").c_str());

        render::Renderer::Create();
        m_PrimaryWindow = IWindow::CreatePlatformWindow(m_WindowPosX, m_WindowPosY, m_WindowSizeX, m_WindowSizeY);
        m_PrimaryWindow->OnResized.Subscribe([this](int x, int y)
        {
            m_WindowSizeX = x;
            m_WindowSizeY = y;
            SavePrefs();
        });
        m_PrimaryWindow->OnMoved.Subscribe([this](int x, int y)
        {
            m_WindowPosX = x;
            m_WindowPosY = y;
            SavePrefs();
        });
        m_TimeLastFrame = std::chrono::steady_clock::now();

        MouseCursorUtil::InitCursors();

        RegisterComponents(&m_World);
        RegisterAppComponents();
        engine_InitClassReflection();

        m_World.CreateScene("Default");

        CreateInitialSingletonComponents();
        engine_InitSystems(&m_World);

#if SPARK_EDITOR
        if (HasEditorUI())
        {
            InitEditor();
        }
        else
        {
            m_Editor.InitWithoutUI();
        }
#endif

        CreateInitialObservers();

        m_World.Init();

        ConnectToProfiler();
        StartNetworking();
    }

    void Application::StartNetworking()
    {
        const bool host = HasArgument("-host");
        if (HasNetworking() && !HasEditorUI() && (host || HasArgument("-client")))
        {
            std::string address = "127.0.0.1";
            uint16_t port = 27015;
            if (const auto argAddress = GetArgumentValue("-address"); !argAddress.empty())
            {
                address = argAddress;
            }
            if (const auto argPort = GetArgumentValue("-port"); !argPort.empty())
            {
                port = static_cast<uint16_t>(std::strtoul(argPort.c_str(), nullptr, 10));
            }

            StartNetworkSession(host ? net::NetworkRole::Server : net::NetworkRole::Client, address, port);
        }
    }

    bool Application::StartNetworkSession(const net::NetworkRole role, std::string_view address, uint16_t port)
    {
        auto* session = m_World.GetSingletonComponent<net::singleton_components::NetworkSessionComponent>();
        session->onPeerConnected = [this](const net::PeerId peer) { OnPeerConnected(peer); };
        session->onPeerDisconnected = [this](const net::PeerId peer) { OnPeerDisconnected(peer); };

        net::ConnectionSettings settings = { .role = role, .address = std::string(address), .port = port };
        settings.latencyMilliseconds = std::strtoul(GetArgumentValue("-latency").c_str(), nullptr, 10);
        settings.jitterMilliseconds = std::strtoul(GetArgumentValue("-jitter").c_str(), nullptr, 10);
        return net::util::NetworkUtil::Connect(session, settings);
    }

    void Application::StopNetworkSession()
    {
        net::util::NetworkUtil::Disconnect(m_World.GetSingletonComponent<net::singleton_components::NetworkSessionComponent>());
    }

    void Application::OnPeerDisconnected(const net::PeerId peer)
    {
        const auto* session = m_World.GetSingletonComponent<net::singleton_components::NetworkSessionComponent>();
        for (const auto& entity : net::util::NetworkUtil::GetEntitiesOwnedBy(session, peer))
        {
            m_World.DestroyEntity(entity);
        }
    }

    void Application::ConnectToProfiler()
    {
#if !SPARK_DIST
        if (HasArgument("-profile"))
        {
            m_ProfilerClient.Start(profiling::protocol::Port);
        }
#endif
    }

    void Application::CreateInitialSingletonComponents()
    {
        m_World.AddSingletonComponent<input::InputComponent>();
        m_World.AddSingletonComponent<camera::ActiveCameraComponent>();
        m_World.AddSingletonComponent<ui::singleton_components::UIRenderComponent>();
        m_World.AddSingletonComponent<render::singleton_components::MeshRenderComponent>();
        m_World.AddSingletonComponent<geo::singleton_components::CollisionComponent>();
        m_World.AddSingletonComponent<physics::singleton_components::PhysicsComponent>();
        m_World.AddSingletonComponent<navigation::singleton_components::NavMeshComponent>();
        m_World.AddSingletonComponent<net::singleton_components::NetworkSessionComponent>();

#if SPARK_EDITOR
        m_World.AddSingletonComponent<editor::singleton_components::DragDropStateComponent>();
        m_World.AddSingletonComponent<editor::singleton_components::EditorShortcutsComponent>();
        m_World.AddSingletonComponent<editor::singleton_components::EditorPickComponent>();
#endif
    }

    void Application::CreateInitialObservers()
    {
        m_World.CreateObserver<ui::observers::ButtonObserver, ui::components::ButtonComponent>();
        m_World.CreateObserver<ui::observers::RectTransformObserver, ui::components::RectTransformComponent>();
        m_World.CreateObserver<ui::observers::TitleBarObserver, ui::components::TitleBarComponent>();
        m_World.CreateObserver<ui::observers::TreeNodeObserver, ui::components::TreeNodeComponent>();
        m_World.CreateObserver<ui::observers::ImageObserver, ui::components::ImageComponent>();
        m_World.CreateObserver<ui::observers::TextObserver, ui::components::TextComponent>();
        m_World.CreateObserver<ui::observers::EditableTextObserver, ui::components::EditableTextComponent>();
        m_World.CreateObserver<ui::observers::ScrollBoxObserver, ui::components::ScrollBoxComponent>();
    }

    void Application::Shutdown()
    {
        StopNetworkSession();
        m_ProfilerClient.Stop();
#if SPARK_EDITOR
        m_Editor.Shutdown();
#endif
        MouseCursorUtil::FreeCursors();
        threads::ThreadPool::Get().Shutdown();
    }

    math::IntVec2 Application::GetGameViewportSize()
    {
#if SPARK_EDITOR
        if (HasEditorUI())
        {
            return render::Renderer::Get<render::Renderer>()->GetFrameBufferSize(m_Editor.GetFrameBuffer()) * m_PrimaryWindow->GetContentScale();
        }
#endif
        return math::IntVec2(m_PrimaryWindow->GetWidth(), m_PrimaryWindow->GetHeight());
    }

    float Application::GetTickInterval() const
    {
        const int rate = m_TickRateOverride > 0 ? m_TickRateOverride : project::ProjectSettings::Get().simulationTickRate;
        return 1.f / static_cast<float>(std::clamp(rate, MinTickRate, MaxTickRate));
    }

    uint32_t Application::AdvanceTicks()
    {
        m_TickAccumulator += m_DeltaTime;
        if (m_TickAccumulator > MaxTickBacklog)
        {
            net::util::SimulationUtil::SkipTime(m_World, static_cast<float>(m_TickAccumulator - MaxTickBacklog));
            m_TickAccumulator = MaxTickBacklog;
        }

        const double interval = GetTickInterval();
        const auto ticks = static_cast<uint32_t>(m_TickAccumulator / interval);
        m_TickAccumulator -= ticks * interval;
        return ticks;
    }

    void Application::UpdateSimulation(const bool simulate, const uint32_t ticks)
    {
        SPARK_PROFILE_FUNCTION();
        net::util::SimulationUtil::Restore(m_World);
        net::util::NetworkUtil::Receive(m_World);
        if (!simulate)
        {
            net::util::SimulationUtil::SkipTime(m_World, m_DeltaTime);
            net::util::NetworkUtil::Send(m_World);
            return;
        }

        const float interval = GetTickInterval();
        const float frameTime = std::exchange(m_DeltaTime, interval);
        for (uint32_t i = 0; i < ticks; ++i)
        {
            net::util::SimulationUtil::BeginTick(m_World, interval);
            m_World.FixedUpdate();
            net::util::SimulationUtil::EndTick(m_World);
            net::util::NetworkUtil::Send(m_World);
        }
        m_DeltaTime = frameTime;
    }

    void Application::Update()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Application::Update");
        const auto now = std::chrono::steady_clock::now();
        const std::chrono::duration<float> elapsed_seconds = now - m_TimeLastFrame;
        m_DeltaTime = elapsed_seconds.count();
        m_TimeLastFrame = now;

        if (m_DefaultMapPending && !HasEditorUI())
        {
            m_DefaultMapPending = false;
            LoadDefaultMap();
        }

        bool inGame = true;
#if SPARK_EDITOR
        inGame = m_Editor.InGameMode();
#endif
        const bool simulate = inGame && !m_World.Paused();

        if (simulate)
        {
            m_World.UpdateApp();
        }

        const uint32_t ticks = simulate ? AdvanceTicks() : 0;
        if (ticks > 0 || !simulate)
        {
            UpdateSimulation(simulate, ticks);
        }

        if (inGame)
        {
            const auto alpha = static_cast<float>(std::clamp(m_TickAccumulator / GetTickInterval(), 0.0, 1.0));
            net::util::SimulationUtil::Present(m_World, alpha, simulate ? m_DeltaTime : 0.f);
        }
        else
        {
            m_World.FixedUpdateEngine();
        }

        if (simulate)
        {
            m_World.LateUpdateApp();
        }
        m_World.UpdateEngine();

#if SPARK_EDITOR
        m_Editor.Update();
        m_World.ProcessAllPending();
#endif
    }

    void Application::Render()
    {
        SPARK_PROFILE_BEGIN_BLOCK("Application::Render");

#if SPARK_EDITOR
        m_Editor.Render();
#endif

        m_World.Render();
    }

    void Application::LoadDefaultMap()
    {
        std::string map = GetArgumentValue("-map");
        if (map.empty())
        {
            const auto& gameMap = project::ProjectSettings::Get().defaultGameMap;
            map = gameMap.IsSet() ? gameMap.GetAssetPath() : std::string();
        }

        if (!map.empty() && io::VFS::Get().Exists(map))
        {
            m_World.LoadScene(map);
            m_World.ProcessAllPending();
        }
    }

    void Application::LoadPrefs()
    {
        const auto prefsPath = GetPrefsPath();
        if (!io::VFS::Get().Exists(prefsPath))
        {
            if (HasArgument("-client"))
            {
                m_WindowPosX = 0;
                m_WindowPosY = 0;
            }
            return;
        }

        nlohmann::json json = nlohmann::json::parse(io::VFS::Get().ReadText(prefsPath));
        m_WindowSizeX = json["WindowSizeX"];
        m_WindowSizeY = json["WindowSizeY"];
        m_WindowPosX = json["WindowPosX"];
        m_WindowPosY = json["WindowPosY"];
        io::VFS::Get().WriteText(prefsPath, json.dump(4));
    }

    void Application::SavePrefs()
    {
        nlohmann::json json;
        json["WindowSizeX"] = m_WindowSizeX;
        json["WindowSizeY"] = m_WindowSizeY;
        json["WindowPosX"] = m_WindowPosX;
        json["WindowPosY"] = m_WindowPosY;
        io::VFS::Get().WriteText(GetPrefsPath(), json.dump(4));
    }
}
