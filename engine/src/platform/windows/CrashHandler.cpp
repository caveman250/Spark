#include "platform/CrashHandler.h"

#include <Windows.h>
#include <DbgHelp.h>
#include <csignal>
#include <cstdio>

namespace se
{
    static constexpr int s_MaxFrames = 128;

    void CrashHandler::LogCallstack()
    {
        const HANDLE process = GetCurrentProcess();
        static const BOOL s_SymbolsLoaded = (SymSetOptions(SYMOPT_UNDNAME | SYMOPT_LOAD_LINES | SYMOPT_DEFERRED_LOADS), SymInitialize(process, nullptr, TRUE));

        void* frames[s_MaxFrames];
        const USHORT frameCount = CaptureStackBackTrace(0, s_MaxFrames, frames, nullptr);

        alignas(SYMBOL_INFO) char symbolBuffer[sizeof(SYMBOL_INFO) + MAX_SYM_NAME];
        auto* symbol = reinterpret_cast<SYMBOL_INFO*>(symbolBuffer);
        symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
        symbol->MaxNameLen = MAX_SYM_NAME;

        for (USHORT i = 0; i < frameCount; ++i)
        {
            const auto address = reinterpret_cast<DWORD64>(frames[i]);
            const char* name = s_SymbolsLoaded && SymFromAddr(process, address, nullptr, symbol) ? symbol->Name : "???";

            IMAGEHLP_LINE64 line = {};
            line.SizeOfStruct = sizeof(line);
            DWORD displacement = 0;
            if (s_SymbolsLoaded && SymGetLineFromAddr64(process, address, &displacement, &line))
            {
                fprintf(stderr, "  %2u: %s (%s:%lu)\n", i, name, line.FileName, line.LineNumber);
            }
            else
            {
                fprintf(stderr, "  %2u: %s (0x%llx)\n", i, name, address);
            }
        }
        fflush(stderr);
    }

    static LONG WINAPI OnUnhandledException(EXCEPTION_POINTERS* exception)
    {
        fflush(stdout);
        fprintf(stderr, "\nCrashed with exception 0x%08lx at address %p\n",
                exception->ExceptionRecord->ExceptionCode, exception->ExceptionRecord->ExceptionAddress);
        CrashHandler::LogCallstack();
        return EXCEPTION_CONTINUE_SEARCH;
    }

    static void OnAbort(int)
    {
        fflush(stdout);
        fprintf(stderr, "\nCrashed with abort\n");
        CrashHandler::LogCallstack();
    }

    void InstallPlatformCrashHandler()
    {
        SetUnhandledExceptionFilter(OnUnhandledException);
        signal(SIGABRT, OnAbort);
    }
}
