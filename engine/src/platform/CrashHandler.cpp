#include "platform/CrashHandler.h"

#include <cstdio>
#include <cstdlib>
#include <exception>

namespace se
{
    static void OnTerminate()
    {
        if (const std::exception_ptr exception = std::current_exception())
        {
            try
            {
                std::rethrow_exception(exception);
            }
            catch (const std::exception& e)
            {
                fprintf(stderr, "Unhandled exception: %s\n", e.what());
            }
            catch (...)
            {
                fprintf(stderr, "Unhandled exception of unknown type\n");
            }
            fflush(stderr);
        }

        std::abort();
    }

    void InstallPlatformCrashHandler();

    void CrashHandler::Install()
    {
        std::set_terminate(OnTerminate);
        InstallPlatformCrashHandler();
    }
}
