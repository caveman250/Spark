#include "GraphScrollUtil.h"

#include <algorithm>
#include <cmath>

namespace se::editor::ui::profiler::util
{
    namespace
    {
        constexpr double MaximumGraphContentWidthPixels = 1'000'000'000.0;
    }

    EventRange GetVisibleCaptureRange(const int viewportWidthPixels,
                                      const int graphWidthPixels,
                                      const double scrollAmount)
    {
        if (viewportWidthPixels <= 0 || graphWidthPixels <= 0)
        {
            return {};
        }

        const auto scrollRange = std::max(0, graphWidthPixels - viewportWidthPixels);
        const auto scrollOffset = std::clamp(scrollAmount, 0.0, 1.0) * scrollRange;
        return {
            std::clamp(scrollOffset / graphWidthPixels, 0.0, 1.0),
            std::clamp((scrollOffset + viewportWidthPixels) / graphWidthPixels, 0.0, 1.0)
        };
    }

    double GetMaximumGraphZoom(const int viewportWidthPixels, const double initialVisibleCaptureSpan)
    {
        if (viewportWidthPixels <= 0 || initialVisibleCaptureSpan <= 0.0)
        {
            return MinimumZoom;
        }

        return std::max(MinimumZoom,
                        MaximumGraphContentWidthPixels * initialVisibleCaptureSpan / viewportWidthPixels);
    }

    int GetGraphContentWidthPixels(const int viewportWidthPixels,
                                   const double zoom,
                                   const double initialVisibleCaptureSpan)
    {
        const auto visibleSpan = std::clamp(initialVisibleCaptureSpan, 0.0, 1.0);
        if (viewportWidthPixels <= 0 || visibleSpan <= 0.0)
        {
            return std::max(0, viewportWidthPixels);
        }

        const auto effectiveZoom = std::clamp(zoom, MinimumZoom,
                                              GetMaximumGraphZoom(viewportWidthPixels, visibleSpan));
        const auto contentWidth = std::ceil(viewportWidthPixels * effectiveZoom / visibleSpan);
        return static_cast<int>(std::clamp(contentWidth, static_cast<double>(viewportWidthPixels),
                                           MaximumGraphContentWidthPixels));
    }

    double GetCaptureFractionAtPointer(const double pointerOffsetX,
                                       const int viewportWidthPixels,
                                       const int graphWidthPixels,
                                       const double scrollAmount)
    {
        if (viewportWidthPixels <= 0 || graphWidthPixels <= 0)
        {
            return 0.0;
        }

        const auto scrollRange = std::max(0, graphWidthPixels - viewportWidthPixels);
        return std::clamp((scrollAmount * scrollRange + pointerOffsetX) / graphWidthPixels, 0.0, 1.0);
    }

    double GetScrollAmountForPointerAnchor(const double captureFraction,
                                           const double pointerOffsetX,
                                           const int viewportWidthPixels,
                                           const int graphWidthPixels)
    {
        const auto scrollRange = graphWidthPixels - viewportWidthPixels;
        if (scrollRange <= 0)
        {
            return 0.0;
        }

        const auto scrollOffset = std::clamp(captureFraction, 0.0, 1.0) * graphWidthPixels - pointerOffsetX;
        return std::clamp(scrollOffset / scrollRange, 0.0, 1.0);
    }
}
