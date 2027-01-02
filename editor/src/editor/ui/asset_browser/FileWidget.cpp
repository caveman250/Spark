#include "FileWidget.h"

#include "AssetBrowserUtil.h"
#include "editor/Transactions.h"
#include "editor/components/DragDropComponent.h"
#include "editor/singleton_components/DragDropStateComponent.h"
#include "editor/ui/Style.h"
#include "editor/ui/util/ShaderConvertUtil.h"
#include "engine/asset/binary/Database.h"
#include "engine/asset/shader/GraphShader.h"
#include "engine/Application.h"
#include "engine/asset/AssetManager.h"
#include "engine/asset/meta/MetaDataManager.h"
#include "engine/input/InputUtil.h"
#include "engine/ui/components/ButtonComponent.h"
#include "engine/ui/components/EditableTextComponent.h"
#include "engine/ui/components/HoverHighlightComponent.h"
#include "engine/ui/components/ImageComponent.h"
#include "engine/ui/components/KeyInputComponent.h"
#include "engine/ui/components/MouseInputComponent.h"
#include "engine/ui/components/RectTransformComponent.h"
#include "engine/ui/components/WidgetComponent.h"
#include "engine/ui/util/ContextMenuUtil.h"
#include "engine/ui/util/EditableTextUtil.h"
#include "engine/string/util/StringUtil.h"

namespace se::editor::ui::asset_browser
{
    static void AddConvertOption(se::ui::util::ContextMenuParams& params, const std::string& path)
    {
        if (!path.ends_with(".sass"))
        {
            return;
        }
        const auto db = asset::binary::Database::Load(path, true);
        if (!db)
        {
            return;
        }
        const auto* type = reflect::TypeFromString(db->GetRoot().GetStruct().GetName());
        if (type != asset::Shader::GetReflection() && type != asset::GraphShader::GetReflection())
        {
            return;
        }

        const char* label = type == asset::Shader::GetReflection() ? "Convert to Graph Shader" : "Convert to Text Shader";
        params.AddOption(label, [path]()
        {
            std::string error = {};
            if (util::ConvertShader(path, error))
            {
                SelectFile(path);
                return;
            }

            debug::Log::Error("Could not convert {}: {}", path, error);
            const auto* input = Application::Get()->GetWorld()->GetSingletonComponent<input::InputComponent>();
            se::ui::util::ContextMenuParams message = {
                .fontSize = style::FontSize,
                .mousePos = { input->mouseX, input->mouseY },
                .scene = Application::Get()->GetEditor()->GetEditorScene()
            };
            message.AddOption("Not converted: " + error.substr(0, error.find('\n')), []() {});
            se::ui::util::CreateContextMenu(message);
        });
    }

    static void SetHighlight(se::ui::components::HoverHighlightComponent& highlight, const FileViewMode viewMode, const bool selected)
    {
        const bool isList = viewMode == FileViewMode::List;
        if (selected)
        {
            highlight.normal = std::make_shared<render::MaterialInstance>(isList ?
                "/engine_assets/materials/editor_tree_selected.sass" : "/engine_assets/materials/editor_card_selected.sass");
            highlight.highlighted = highlight.normal;
            return;
        }

        highlight.normal = isList ? nullptr : std::make_shared<render::MaterialInstance>("/engine_assets/materials/editor_card.sass");
        highlight.highlighted = std::make_shared<render::MaterialInstance>(isList ?
            "/engine_assets/materials/editor_tree_hovered.sass" : "/engine_assets/materials/editor_card_hovered.sass");
    }

    static constexpr float ListRowHeight = 22.f;
    static constexpr float ListIconSize = 18.f;
    static constexpr float ListIconMargin = 4.f;

    asset::AssetReference<asset::Texture> FileWidget::FileTexture = asset::AssetReference<asset::Texture>("/engine_assets/textures/default_file.sass");
    asset::AssetReference<asset::Texture> FileWidget::FolderTexture = asset::AssetReference<asset::Texture>("/engine_assets/textures/default_folder.sass");

    std::shared_ptr<FileWidget> FileWidget::CreateFileWidget(const io::VFSFile& file, const std::shared_ptr<AssetBrowserWindow>& assetBrowser, const FileViewMode viewMode)
    {
        auto fileWidget = std::make_shared<FileWidget>();
        fileWidget->m_File = file;
        fileWidget->m_ViewMode = viewMode;
        const bool isList = viewMode == FileViewMode::List;

        const auto app = Application::Get();
        const auto editor = app->GetEditor();
        auto world = app->GetWorld();
        const auto assetManager = asset::AssetManager::Get();

        if (file.fileName.size() == 0)
        {
            return fileWidget;
        }

        fileWidget->m_Id = world->CreateEntity(editor->GetEditorScene(), "File");
        const auto rect = world->AddComponent<se::ui::components::RectTransformComponent>(fileWidget->m_Id);
        rect->minWidth = 100;
        rect->minHeight = isList ? ListRowHeight : 100;
        world->AddComponent<se::ui::components::WidgetComponent>(fileWidget->m_Id);
        world->AddComponent<se::ui::components::MouseInputComponent>(fileWidget->m_Id);
        world->AddComponent<se::ui::components::ImageComponent>(fileWidget->m_Id);
        SetHighlight(*world->AddComponent<se::ui::components::HoverHighlightComponent>(fileWidget->m_Id), viewMode, false);

        auto label= se::ui::util::CreateEditableText(world, style::FontPath, style::FontSizeSmall, editor->GetEditorScene());
        fileWidget->m_Label = label.entity;
        label.text->text = file.fileName;
        if (!isList && label.text->text.size() > 18)
        {
            label.text->text = label.text->text.substr(0, 16) + "...";
        }
        label.text->alignment = isList ? se::ui::text::Alignment::Left : se::ui::text::Alignment::Center;
        se::ui::util::SetEditTextMouseInputEnabled(label.mouseInput, false);
        const auto textRect = world->AddComponent<se::ui::components::RectTransformComponent>(label.entity);
        if (isList)
        {
            textRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            textRect->minX = ListIconSize + ListIconMargin * 2.f;
            textRect->minY = 4;
        }
        else
        {
            textRect->anchors = { .left = 0.f, .right = 1.f, .top = 1.f, .bottom = 1.f };
            textRect->minY = 20;
            textRect->maxWidth = 140;
        }
        label.text->onComitted.Subscribe([fileWidget, world](std::string newName)
        {
            std::string oldName = fileWidget->m_File.fileName;
            std::weak_ptr weakFileWidget = fileWidget;
            Transactions::Get()->PushAction([weakFileWidget, file = fileWidget->m_File, newName]()
            {
                DoRename(newName, file);
                if (!weakFileWidget.expired())
                {
                    weakFileWidget.lock()->EndRename(newName);
                }
            },
            [weakFileWidget, file = fileWidget->m_File, oldName, newName]()
            {
                const std::string newPath = file.isDirectory
                    ? std::format("{}/{}", file.dir, newName)
                    : std::format("{}/{}.sass", file.dir, newName);
                io::VFSFile newFile = file;
                newFile.fileName = newName;
                newFile.fullPath = newPath;
                DoRename(oldName, newFile);
                if (!weakFileWidget.expired())
                {
                    weakFileWidget.lock()->EndRename(oldName);
                }
            });


            auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(fileWidget->m_Label);
            se::ui::util::SetEditTextMouseInputEnabled(mouseInput, false);
        });
        label.text->onCancelled.Subscribe([world, labelEntity = label.entity]()
        {
            auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(labelEntity);
            se::ui::util::SetEditTextMouseInputEnabled(mouseInput, false);
        });
        world->AddChild(fileWidget->m_Id, label.entity);

        const ecs::Id buttonEntity = world->CreateEntity(editor->GetEditorScene(), "Button");
        const auto buttonRect = world->AddComponent<se::ui::components::RectTransformComponent>(buttonEntity);
        buttonRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
        const auto buttonWidget = world->AddComponent<se::ui::components::WidgetComponent>(buttonEntity);
        buttonWidget->visibility = se::ui::Visibility::Hidden;
        const auto button = world->AddComponent<se::ui::components::ButtonComponent>(buttonEntity);
        world->AddChild(fileWidget->m_Id, buttonEntity);

        const ecs::Id imageEntity = world->CreateEntity(editor->GetEditorScene(), "Image");
        const auto imageRect = world->AddComponent<se::ui::components::RectTransformComponent>(imageEntity);
        if (isList)
        {
            imageRect->anchors = { .left = 0.f, .right = 0.f, .top = 0.f, .bottom = 0.f };
            imageRect->minX = ListIconMargin;
            imageRect->maxX = ListIconMargin + ListIconSize;
            imageRect->minY = (ListRowHeight - ListIconSize) / 2.f;
            imageRect->maxY = imageRect->minY + ListIconSize;
        }
        else
        {
            imageRect->anchors = { .left = 0.f, .right = 1.f, .top = 0.f, .bottom = 1.f };
            imageRect->minY = 4;
            imageRect->maxY = 20;
            imageRect->minAspectRatio = 1.f;
            imageRect->maxAspectRatio = 1.f;
        }
        const auto image = world->AddComponent<se::ui::components::ImageComponent>(imageEntity);
        const std::shared_ptr<render::Material> material = assetManager->GetAsset<render::Material>("/engine_assets/materials/ui_alpha_texture.sass");
        image->materialInstance = std::make_shared<render::MaterialInstance>(material);
        if (file.isDirectory)
        {
            image->materialInstance->SetUniform("Texture", 1, &FolderTexture);
        }
        else
        {
            image->materialInstance->SetUniform("Texture", 1, &FileTexture);
        }
        world->AddChild(fileWidget->m_Id, imageEntity);
        fileWidget->m_Image = imageEntity;
        if (!file.isDirectory && file.extension == "sass")
        {
            editor->GetThumbnailCache().Request(file.fullPath);
        }

        if (!file.isDirectory)
        {
            button->onDragged.Subscribe([fileWidget, world](input::MouseButton)
            {
                const auto editor = Application::Get()->GetEditor();
                const auto dragDropStateComponent = world->GetSingletonComponent<singleton_components::DragDropStateComponent>();
                const auto assetManager = asset::AssetManager::Get();

                const auto entity = world->CreateEntity(editor->GetEditorScene(), "Drag Drop Image");
                world->AddComponent<components::DragDropComponent>(entity);
                auto* rect = world->AddComponent<se::ui::components::RectTransformComponent>(entity);
                rect->layer = -1;
                auto* image = world->AddComponent<se::ui::components::ImageComponent>(entity);
                const std::shared_ptr<render::Material> material = assetManager->GetAsset<render::Material>("/engine_assets/materials/ui_alpha_texture.sass");
                image->materialInstance = std::make_shared<render::MaterialInstance>(material);
                image->materialInstance->SetUniform("Texture", 1, &FileTexture);

                const auto db = asset::binary::Database::Load(fileWidget->GetFile().fullPath.data(), true);
                dragDropStateComponent->dragDropAsset = assetManager->GetAsset(fileWidget->GetFile().fullPath.data(), reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));
            });
        }

        button->onReleased.Subscribe([fileWidget, labelEntity = label.entity, assetBrowser](const input::MouseButton button, bool wasDoubleClick)
        {
            if (wasDoubleClick)
            {
                return;
            }

            const auto& file = fileWidget->GetFile();
            switch (button)
            {
                case input::MouseButton::Left:
                {
                    if (file.isDirectory)
                    {
                        SelectFolder(file.fullPath);
                    }
                    else
                    {
                        SelectFile(file.fullPath);
                    }
                    break;
                }
                case input::MouseButton::Right:
                {
                    auto world = Application::Get()->GetWorld();
                    const auto inputComp = world->GetSingletonComponent<input::InputComponent>();
                    se::ui::util::ContextMenuParams params = {
                        .fontSize = style::FontSize,
                        .mousePos = { inputComp->mouseX, inputComp->mouseY },
                        .scene = Application::Get()->GetEditor()->GetEditorScene()
                    };
                    params.AddOption("Rename", [labelEntity, fileName = file.fileName]()
                    {
                        BeginRename(labelEntity, fileName);
                    });
                    std::weak_ptr weakAssetBrowser = assetBrowser;
                    if (!file.isDirectory)
                    {
                        params.AddOption("Open Properties Window", [path = file.fullPath]()
                        {
                            const auto db = asset::binary::Database::Load(path, true);
                            Application::Get()->GetEditor()->OpenPropertiesWindow(asset::AssetManager::Get()->GetAsset(path,
                                reflect::TypeFromString(db->GetRoot().GetStruct().GetName())));
                        });
                    }
                    AddConvertOption(params, file.fullPath);
                    params.AddOption("Duplicate", [file, weakAssetBrowser]()
                    {
                        DuplicateFile(file, weakAssetBrowser);
                    });
                    params.AddOption("Delete", [file, weakAssetBrowser]()
                    {
                        DeleteFile(file, weakAssetBrowser);
                    });
                    se::ui::util::CreateContextMenu(params);
                    break;
                }
                default:
                    break;
            }
        });

        button->onDoubleClick.Subscribe([fileWidget, assetBrowser](const input::MouseButton button)
        {
            const auto& file = fileWidget->GetFile();
            switch (button)
            {
                case input::MouseButton::Left:
                {
                    if (file.isDirectory)
                    {
                        assetBrowser->SetActiveFolder(file.fullPath, false);
                    }
                    else
                    {
                        OpenFile(file.fullPath);
                    }
                    break;
                }
                default:
                    break;
            }
        });

        return fileWidget;
    }

    void FileWidget::DoRename(const std::string& newName, const io::VFSFile& file)
    {
        auto* app = Application::Get();
        auto* editor = app->GetEditor();
        auto* assetManager = asset::AssetManager::Get();
        auto& vfs = io::VFS::Get();

        if (file.isDirectory)
        {
            vfs.Rename(file.fullPath, std::format("{}/{}", file.dir, newName));
        }
        else
        {
            const std::string newPath = std::format("{}/{}.sass", file.dir, newName);
            const auto db = asset::binary::Database::Load(file.fullPath.data(), true);
            const auto asset = assetManager->GetAsset(file.fullPath.data(), reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));
            editor->RenameAsset(asset, newPath);
            if (editor->GetSelectedAsset() == asset)
            {
                SelectFile(newPath);
            }
        }
    }

    void FileWidget::Update()
    {
        UpdateThumbnail();
        UpdateSelection();

        if (!m_File.isDirectory)
        {
            return;
        }

        auto* app = Application::Get();
        auto* world = app->GetWorld();
        auto* dragDropState = world->GetSingletonComponent<singleton_components::DragDropStateComponent>();
        if (!dragDropState->dragDropAsset)
        {
            return;
        }

        auto* inputComp = world->GetSingletonComponent<input::InputComponent>();
        auto* rootRect = world->GetComponent<se::ui::components::RectTransformComponent>(m_Id);
        if (rootRect->rect.Contains(math::IntVec2(inputComp->mouseX, inputComp->mouseY)))
        {
            if (!input::InputUtil::IsMouseButtonDown(inputComp, input::MouseButton::Left))
            {
                std::string dir, filename;
                string::util::Split(dragDropState->dragDropAsset->m_Path, dir, filename, '/', true);

                auto* editor = app->GetEditor();
                editor->RenameAsset(dragDropState->dragDropAsset, std::format("{}/{}", m_File.fullPath, filename));
                editor->GetAssetBrowserWindow()->SetActiveFolder(editor->GetAssetBrowserWindow()->GetActiveFolder(), false);
            }
        }
    }

    void FileWidget::UpdateSelection()
    {
        auto* app = Application::Get();
        const auto& selectedAsset = app->GetEditor()->GetSelectedAsset();
        const bool selected = selectedAsset && selectedAsset->m_Path == m_File.fullPath;
        if (selected == m_Selected)
        {
            return;
        }

        m_Selected = selected;
        SetHighlight(*app->GetWorld()->GetComponent<se::ui::components::HoverHighlightComponent>(m_Id), m_ViewMode, selected);
    }

    void FileWidget::UpdateThumbnail()
    {
        if (m_File.isDirectory)
        {
            return;
        }

        const auto app = Application::Get();
        const auto thumbnail = app->GetEditor()->GetThumbnailCache().Get(m_File.fullPath);
        if (!thumbnail || thumbnail == m_Thumbnail)
        {
            return;
        }
        m_Thumbnail = thumbnail;

        const auto material = asset::AssetManager::Get()->GetAsset<render::Material>("/engine_assets/materials/ui_alpha_texture.sass");
        const auto image = app->GetWorld()->GetComponent<se::ui::components::ImageComponent>(m_Image);
        image->materialInstance = std::make_shared<render::MaterialInstance>(material);
        image->materialInstance->SetUniform("Texture", 1, &m_Thumbnail);
    }

    void FileWidget::BeginRename(const ecs::Id& labelEntity, const std::string& fileName)
    {
        auto* world = Application::Get()->GetWorld();
        const auto editText = world->GetComponent<se::ui::components::EditableTextComponent>(labelEntity);
        const auto textRect = world->GetComponent<se::ui::components::RectTransformComponent>(labelEntity);
        const auto keyInputComp = world->GetComponent<se::ui::components::KeyInputComponent>(labelEntity);
        se::ui::util::BeginEditingText(nullptr, labelEntity, *editText, *keyInputComp);
        auto* mouseInput = world->GetComponent<se::ui::components::MouseInputComponent>(labelEntity);
        se::ui::util::SetEditTextMouseInputEnabled(mouseInput, true);
        // undo any truncation
        editText->editText = fileName;
        editText->selectionStart = 0;
        editText->selectionEnd = static_cast<int>(editText->editText.size());
        textRect->needsLayout = true;
        se::ui::util::SetCaretPos(*editText, static_cast<int>(editText->editText.size()));
    }

    void FileWidget::EndRename(const std::string& newName)
    {
        auto* world = Application::Get()->GetWorld();
        auto* text = world->GetComponent<se::ui::components::EditableTextComponent>(m_Label);
        text->text = newName;
        if (m_ViewMode == FileViewMode::Grid && text->text.size() > 18)
        {
            text->text = text->text.substr(0, 18) + "...";
        }

        const std::string newPath = m_File.isDirectory
            ? std::format("{}/{}", m_File.dir, newName)
            : std::format("{}/{}.sass", m_File.dir, newName);
        m_File.fileName = newName;
        m_File.fullPath = newPath;
    }

    void FileWidget::DuplicateFile(const io::VFSFile& file, const std::weak_ptr<AssetBrowserWindow>& weakAssetBrowser)
    {
        struct DuplicateAssetState
        {
            std::string filePath = {};
        };

        Transactions::Get()->PushAction<DuplicateAssetState>([file, weakAssetBrowser]()
        {
            const auto db = asset::binary::Database::Load(file.fullPath, true);

            const std::shared_ptr<asset::Asset> asset = asset::AssetManager::Get()->GetAsset(file.fullPath,
                                                                                        reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));
            auto* state = Transactions::Get()->GetRedoState<DuplicateAssetState>();
            state->filePath = Editor::DuplicateAsset(asset);
            if (!weakAssetBrowser.expired())
            {
                auto assetBrowser = weakAssetBrowser.lock();
                assetBrowser->SetActiveFolder(assetBrowser->GetActiveFolder(), false);
            }
            SelectFile(state->filePath);
        },
        [weakAssetBrowser]()
        {
            auto* state = Transactions::Get()->GetUndoState<DuplicateAssetState>();
            const auto db = asset::binary::Database::Load(state->filePath, true);

            const std::shared_ptr<asset::Asset> asset = asset::AssetManager::Get()->GetAsset(state->filePath,
                                                                                        reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));

            auto* editor = Application::Get()->GetEditor();
            editor->DeleteAsset(asset);

            if (!weakAssetBrowser.expired())
            {
                auto assetBrowser = weakAssetBrowser.lock();
                assetBrowser->SetActiveFolder(assetBrowser->GetActiveFolder(), false);
            }
        });
    }

    void FileWidget::DeleteFile(const io::VFSFile& file,
        const std::weak_ptr<AssetBrowserWindow>& weakAssetBrowser)
    {
        const auto db = asset::binary::Database::Load(file.fullPath, true);

        const std::shared_ptr<asset::Asset> asset = asset::AssetManager::Get()->GetAsset(file.fullPath,
                                                                                    reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));

        std::shared_ptr<asset::meta::MetaData> meta = nullptr;
        if (asset->UsesMetaData())
        {
            meta = asset::meta::MetaManager::Get()->GetOrCreateMetaDataForAsset(asset.get());
        }

        Transactions::Get()->PushAction([file, weakAssetBrowser]()
        {
            const auto db = asset::binary::Database::Load(file.fullPath, true);

            const std::shared_ptr<asset::Asset> asset = asset::AssetManager::Get()->GetAsset(file.fullPath,
                                                                                        reflect::TypeFromString(db->GetRoot().GetStruct().GetName()));
            auto* editor = Application::Get()->GetEditor();
            editor->DeleteAsset(asset);

            if (!weakAssetBrowser.expired())
            {
                auto assetBrowser = weakAssetBrowser.lock();
                assetBrowser->SetActiveFolder(assetBrowser->GetActiveFolder(), false);
            }
        },
        [asset, meta, weakAssetBrowser]()
        {
            auto* editor = Application::Get()->GetEditor();
            editor->RestoreAsset(asset, meta);

            if (!weakAssetBrowser.expired())
            {
                auto assetBrowser = weakAssetBrowser.lock();
                assetBrowser->SetActiveFolder(assetBrowser->GetActiveFolder(), false);
            }
        });
    }
}
