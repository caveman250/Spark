#pragma once

#include "spark.h"
#include "engine/ecs/World.h"
#include "engine/net/NetworkTypes.h"
#include "engine/profiling/ProfilerClient.h"
#include "math/IntVec2.h"

#if SPARK_EDITOR
#include "editor/Editor.h"
#endif

namespace se
{
    class IWindow;
    class PlatformRunLoop;
    class Application
    {
    public:
        template <typename T>
        static void CreateInstance();
        static Application* Get();
        void SetArguments(int argc, char* argv[]);
        bool HasArgument(std::string_view argument) const;
        std::string GetArgumentValue(std::string_view argument) const;
        bool HasEditorUI() const;
        static bool HasNetworking();
        bool StartNetworkSession(net::NetworkRole role, std::string_view address, uint16_t port);
        void StopNetworkSession();
        // The length of a simulation tick while one is running, otherwise the time since the last rendered frame.
        float GetDeltaTime() const { return m_DeltaTime; }
        float GetTickInterval() const;

        virtual void Init();
        virtual void RegisterAppComponents() {}
        virtual void CreateInitialSingletonComponents();
        virtual void CreateInitialObservers();
        virtual void Shutdown();

        IWindow* GetWindow() const { return m_PrimaryWindow; }
        math::IntVec2 GetGameViewportSize();
        ecs::World* GetWorld() { return &m_World; }

#if SPARK_EDITOR
        editor::Editor* GetEditor() { return &m_Editor; }
#endif

    protected:
        ecs::World m_World;

        virtual void Update();
        virtual void Render();

        // Instances run side by side must not share a prefs file, as each one rewrites it.
        virtual std::string GetPrefsPath() const { return HasArgument("-client") ? "/save/app_prefs_client.json" : "/save/app_prefs.json"; }
        virtual void ConnectToProfiler();

        virtual void OnPeerConnected([[maybe_unused]] net::PeerId peer) {}
        virtual void OnPeerDisconnected(net::PeerId peer);

#if SPARK_EDITOR
        virtual void InitEditor() { m_Editor.Init(); }
#endif

    private:
        void StartNetworking();
        uint32_t AdvanceTicks();
        void UpdateSimulation(bool simulate, uint32_t ticks);
        void LoadPrefs();
        void SavePrefs();
        void LoadDefaultMap();

        std::vector<std::string> m_Arguments;
        IWindow* m_PrimaryWindow = nullptr;
        profiling::ProfilerClient m_ProfilerClient;
        int m_WindowPosX = 1280;
        int m_WindowPosY = 720;
        int m_WindowSizeX = 1280;
        int m_WindowSizeY = 720;

        std::chrono::steady_clock::time_point m_TimeLastFrame = {};
        float m_DeltaTime = {};
        double m_TickAccumulator = 0;
        int m_TickRateOverride = 0;
        bool m_DefaultMapPending = true;

        static Application* s_Instance;

        friend class PlatformRunLoop;

#if SPARK_EDITOR
        editor::Editor m_Editor;
#endif
    };

    template <typename T>
    void Application::CreateInstance()
    {
        if (SPARK_VERIFY(!s_Instance, "Application::CreateInstance - Instance already exists"))
        {
            s_Instance = new T();
        }
    }
}
