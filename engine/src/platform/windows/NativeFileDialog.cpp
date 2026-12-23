#include "spark.h"

#include "platform/NativeFileDialog.h"

#if SPARK_PLATFORM_WINDOWS

#include <commdlg.h>
#include <objbase.h>

#include <thread>

namespace se
{
    namespace
    {
        std::wstring Widen(const std::string& text)
        {
            const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring wide(size, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
            return wide;
        }

        std::string Narrow(const std::wstring_view text)
        {
            const int size = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            std::string narrow(size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), narrow.data(), size, nullptr, nullptr);
            return narrow;
        }

        std::string RunDialog(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
        {
            const auto title = Widen(options.title);
            const auto extension = Widen(options.extension);
            std::wstring filter = Widen(options.typeName);
            filter.push_back(L'\0');
            filter += L"*." + extension;
            filter.push_back(L'\0');

            wchar_t path[32768] = {};
            if (mode == NativeFileDialogMode::Save)
            {
                const auto name = Widen(options.defaultName);
                name.copy(path, std::size(path) - 1);
            }

            OPENFILENAMEW dialog = {};
            dialog.lStructSize = sizeof(dialog);
            dialog.lpstrTitle = title.c_str();
            dialog.lpstrFilter = filter.c_str();
            dialog.lpstrDefExt = extension.c_str();
            dialog.lpstrFile = path;
            dialog.nMaxFile = static_cast<DWORD>(std::size(path));
            dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR |
                (mode == NativeFileDialogMode::Open ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT);

            const BOOL chosen = mode == NativeFileDialogMode::Open ? GetOpenFileNameW(&dialog) : GetSaveFileNameW(&dialog);
            return chosen ? Narrow(path) : std::string();
        }
    }

    std::future<std::string> detail::ShowNativeFileDialog(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
    {
        std::promise<std::string> promise;
        auto result = promise.get_future();
        std::thread([mode, options, promise = std::move(promise)]() mutable
        {
            const bool initialised = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
            promise.set_value(RunDialog(mode, options));
            if (initialised)
            {
                CoUninitialize();
            }
        }).detach();
        return result;
    }
}

#endif
