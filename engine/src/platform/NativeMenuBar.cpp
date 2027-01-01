#include "spark.h"

#include "platform/NativeMenuBar.h"

#if !SPARK_PLATFORM_MAC

namespace se
{
    bool NativeMenuBar::IsSupported()
    {
        return false;
    }

    void NativeMenuBar::AddMenu(const std::string&, const NativeMenuItems&) {}

    void NativeMenuBar::AddAppMenuItems(const NativeMenuItems&) {}
}

#endif
