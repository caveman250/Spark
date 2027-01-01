#if !SPARK_PLATFORM_WINDOWS

#include "platform/CrashHandler.h"

#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cxxabi.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <sys/ucontext.h>
#include <unistd.h>

namespace se
{
    static constexpr int s_MaxFrames = 128;
    static constexpr int s_CrashSignals[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP };

    static void WriteLine(const char* line, const int length, const int capacity)
    {
        if (length > 0)
        {
            [[maybe_unused]] const auto written = write(STDERR_FILENO, line, length < capacity ? length : capacity - 1);
        }
    }

    static void WriteFrame(const char* label, const uintptr_t address)
    {
        char line[1024];
        Dl_info info = {};
        if (!dladdr(reinterpret_cast<void*>(address), &info) || !info.dli_fname)
        {
            WriteLine(line, snprintf(line, sizeof(line), "  %s: 0x%zx\n", label, static_cast<size_t>(address)), sizeof(line));
            return;
        }

        char* demangled = info.dli_sname ? abi::__cxa_demangle(info.dli_sname, nullptr, nullptr, nullptr) : nullptr;
        const char* symbol = demangled ? demangled : info.dli_sname ? info.dli_sname : "???";
        const auto offset = static_cast<size_t>(address - reinterpret_cast<uintptr_t>(info.dli_fbase));
        WriteLine(line, snprintf(line, sizeof(line), "  %s: %s (%s + 0x%zx)\n", label, symbol, info.dli_fname, offset), sizeof(line));
        std::free(demangled);
    }

    static uintptr_t GetInstructionPointer(const void* context)
    {
        const auto* userContext = static_cast<const ucontext_t*>(context);
#if SPARK_PLATFORM_MAC && defined(__arm64__)
        return __darwin_arm_thread_state64_get_pc(userContext->uc_mcontext->__ss);
#elif SPARK_PLATFORM_MAC
        return userContext->uc_mcontext->__ss.__rip;
#elif defined(__aarch64__)
        return userContext->uc_mcontext.pc;
#else
        return userContext->uc_mcontext.gregs[REG_RIP];
#endif
    }

    void CrashHandler::LogCallstack()
    {
        void* frames[s_MaxFrames];
        const int frameCount = backtrace(frames, s_MaxFrames);

        for (int i = 0; i < frameCount; ++i)
        {
            char label[8];
            snprintf(label, sizeof(label), "%3d", i);
            WriteFrame(label, reinterpret_cast<uintptr_t>(frames[i]));
        }
    }

    static void OnCrashSignal(const int signalNumber, siginfo_t* info, void* context)
    {
        static std::atomic_flag s_Crashing = ATOMIC_FLAG_INIT;

        signal(SIGALRM, SIG_DFL);
        alarm(5);

        if (s_Crashing.test_and_set())
        {
            while (true)
            {
                pause();
            }
        }

        fflush(stdout);

        char line[128];
        WriteLine(line, snprintf(line, sizeof(line), "\nCrashed with signal %d (%s) at address %p\n", signalNumber, strsignal(signalNumber), info->si_addr), sizeof(line));
        WriteFrame("Faulting instruction", GetInstructionPointer(context));
        WriteLine(line, snprintf(line, sizeof(line), "Callstack:\n"), sizeof(line));
        CrashHandler::LogCallstack();

        signal(signalNumber, SIG_DFL);
        raise(signalNumber);
    }

    void InstallPlatformCrashHandler()
    {
        static char s_SignalStack[256 * 1024];
        stack_t stack = {};
        stack.ss_sp = s_SignalStack;
        stack.ss_size = sizeof(s_SignalStack);
        sigaltstack(&stack, nullptr);

        struct sigaction action = {};
        action.sa_sigaction = OnCrashSignal;
        action.sa_flags = SA_SIGINFO | SA_ONSTACK;
        sigemptyset(&action.sa_mask);
        for (const int signalNumber : s_CrashSignals)
        {
            sigaction(signalNumber, &action, nullptr);
        }
    }
}

#endif
