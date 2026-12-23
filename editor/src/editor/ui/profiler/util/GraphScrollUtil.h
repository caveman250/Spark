#pragma once

#include "editor/ui/profiler/EventRange.h"

namespace se::editor::ui::profiler::util
{
    constexpr double MinimumZoom = 1.0;

    EventRange GetVisibleCaptureRange(int viewportWidthPixels, int graphWidthPixels, double scrollAmount);

    double GetMaximumGraphZoom(int viewportWidthPixels, double initialVisibleCaptureSpan);

    int GetGraphContentWidthPixels(int viewportWidthPixels, double zoom, double initialVisibleCaptureSpan);

    double GetCaptureFractionAtPointer(double pointerOffsetX,
                                       int viewportWidthPixels,
                                       int graphWidthPixels,
                                       double scrollAmount);

    double GetScrollAmountForPointerAnchor(double captureFraction,
                                           double pointerOffsetX,
                                           int viewportWidthPixels,
                                           int graphWidthPixels);
}
