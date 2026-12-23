#pragma once

#include <future>
#include <optional>
#include <string>

namespace se
{
    enum class NativeFileDialogMode
    {
        Open,
        Save
    };

    struct NativeFileDialogOptions
    {
        std::string title = {};
        std::string typeName = {};
        std::string extension = {};
        std::string defaultName = {};
    };

    struct NativeFileDialogResult
    {
        NativeFileDialogMode mode = NativeFileDialogMode::Open;
        std::string path = {};
    };

    class NativeFileDialog
    {
    public:
        bool Show(NativeFileDialogMode mode, const NativeFileDialogOptions& options);
        std::optional<NativeFileDialogResult> Poll();

    private:
        std::future<std::string> m_Path;
        NativeFileDialogMode m_Mode = NativeFileDialogMode::Open;
        std::string m_Extension;
    };

    namespace detail
    {
        std::future<std::string> ShowNativeFileDialog(NativeFileDialogMode mode, const NativeFileDialogOptions& options);
    }
}
