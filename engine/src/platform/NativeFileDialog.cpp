#include "spark.h"

#include "platform/NativeFileDialog.h"

#include <chrono>
#include <format>

namespace se
{
    bool NativeFileDialog::Show(const NativeFileDialogMode mode, const NativeFileDialogOptions& options)
    {
        if (m_Path.valid())
        {
            return false;
        }

        m_Mode = mode;
        m_Extension = options.extension;
        m_Path = detail::ShowNativeFileDialog(mode, options);
        return true;
    }

    std::optional<NativeFileDialogResult> NativeFileDialog::Poll()
    {
        if (!m_Path.valid() || m_Path.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
        {
            return std::nullopt;
        }

        auto path = m_Path.get();
        if (path.empty())
        {
            return std::nullopt;
        }

        const auto suffix = std::format(".{}", m_Extension);
        if (m_Mode == NativeFileDialogMode::Save && !m_Extension.empty() && !path.ends_with(suffix))
        {
            path += suffix;
        }
        return NativeFileDialogResult{ m_Mode, std::move(path) };
    }
}
