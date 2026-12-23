#pragma once

#include <string>

#include "engine/profiling/Profiler.h"

namespace se::editor::ui::profiler
{
    class CaptureSource
    {
    public:
        virtual ~CaptureSource() = default;

        virtual bool IsConnected() const = 0;
        virtual std::string GetStatus() const = 0;
        virtual void Start() = 0;
        virtual void Stop() = 0;
        virtual bool IsRecording() const = 0;
        virtual profiling::ProfilerSnapshot GetSnapshot() const = 0;
    };

    class LocalCaptureSource final : public CaptureSource
    {
    public:
        bool IsConnected() const override { return true; }
        std::string GetStatus() const override { return {}; }
        void Start() override { profiling::Profiler::Get().StartCapture(); }
        void Stop() override { profiling::Profiler::Get().StopCapture(); }
        bool IsRecording() const override { return profiling::Profiler::Get().IsRecording(); }
        profiling::ProfilerSnapshot GetSnapshot() const override { return profiling::Profiler::Get().GetSnapshot(); }
    };
}
