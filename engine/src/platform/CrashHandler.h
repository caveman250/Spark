#pragma once

namespace se
{
    class CrashHandler
    {
    public:
        static void Install();
        static void LogCallstack();
    };
}
