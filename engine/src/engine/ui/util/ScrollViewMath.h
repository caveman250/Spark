#pragma once

#include <algorithm>

namespace se::ui::util
{
    struct ScrollPosition
    {
        int availableTop = 0;
        int availableBottom = 0;
    };

    struct HorizontalScrollPosition
    {
        double availableLeft = 0.0;
        double availableRight = 0.0;
    };

    enum class ScrollAxis
    {
        None,
        Vertical,
        Horizontal
    };

    template<typename Event>
    inline ScrollAxis GetDominantWheelAxis(const Event& event)
    {
        const auto verticalDelta = std::abs(static_cast<float>(event.scrollDelta));
        const auto horizontalDelta = std::abs(event.horizontalScrollDelta);
        if (verticalDelta == 0.f && horizontalDelta == 0.f)
        {
            return ScrollAxis::None;
        }
        return verticalDelta >= horizontalDelta ? ScrollAxis::Vertical : ScrollAxis::Horizontal;
    }

    template<typename Event>
    inline float GetDominantWheelDelta(const Event& event)
    {
        return GetDominantWheelAxis(event) == ScrollAxis::Vertical
            ? static_cast<float>(event.scrollDelta)
            : event.horizontalScrollDelta;
    }

    template<typename Events>
    inline bool HasVerticalScrollEvent(const Events& events,
                                      const bool dominantAxisOnly = false)
    {
        return std::ranges::any_of(events, [dominantAxisOnly](const auto& event)
        {
            return event.scrollDelta != 0 &&
                   (!dominantAxisOnly || GetDominantWheelAxis(event) == ScrollAxis::Vertical);
        });
    }

    template<typename Events>
    inline bool HasHorizontalScrollEvent(const Events& events,
                                         const bool dominantAxisOnly = false)
    {
        return std::ranges::any_of(events, [dominantAxisOnly](const auto& event)
        {
            return event.horizontalScrollDelta != 0.f &&
                   (!dominantAxisOnly || GetDominantWheelAxis(event) == ScrollAxis::Horizontal);
        });
    }

    template<typename Events>
    inline ScrollPosition ApplyVerticalScrollEvents(const int availableTop,
                                                   const int availableBottom,
                                                   const Events& events,
                                                   const bool dominantAxisOnly = false)
    {
        auto top = static_cast<int64_t>(std::max(0, availableTop));
        auto bottom = static_cast<int64_t>(std::max(0, availableBottom));
        for (const auto& event : events)
        {
            if (event.scrollDelta == 0 ||
                (dominantAxisOnly && GetDominantWheelAxis(event) != ScrollAxis::Vertical))
            {
                continue;
            }

            const auto scrollDelta = static_cast<int64_t>(event.scrollDelta);
            if (scrollDelta > 0)
            {
                const auto delta = std::min(scrollDelta, bottom);
                top += delta;
                bottom -= delta;
            }
            else
            {
                const auto delta = std::min(-scrollDelta, top);
                top -= delta;
                bottom += delta;
            }
        }

        return { static_cast<int>(top), static_cast<int>(bottom) };
    }

    template<typename Events>
    inline HorizontalScrollPosition ApplyHorizontalScrollEvents(const double availableLeft,
                                                                const double availableRight,
                                                                const Events& events,
                                                                const bool dominantAxisOnly = false)
    {
        auto left = std::max(0.0, availableLeft);
        auto right = std::max(0.0, availableRight);
        for (const auto& event : events)
        {
            if (event.horizontalScrollDelta == 0.f ||
                (dominantAxisOnly && GetDominantWheelAxis(event) != ScrollAxis::Horizontal))
            {
                continue;
            }

            const auto delta = static_cast<double>(event.horizontalScrollDelta);
            if (delta > 0.0)
            {
                const auto movement = std::min(delta, left);
                left -= movement;
                right += movement;
            }
            else
            {
                const auto movement = std::min(-delta, right);
                left += movement;
                right -= movement;
            }
        }

        return { left, right };
    }

    inline int GetHorizontalScrollTranslation(const double currentAvailableLeft,
                                              const double nextAvailableLeft,
                                              double& translationRemainder)
    {
        translationRemainder += currentAvailableLeft - nextAvailableLeft;
        const auto translation = static_cast<int>(translationRemainder);
        translationRemainder -= translation;
        return translation;
    }

    inline double GetHorizontalScrollAmountAfterTranslation(const double currentAvailableLeft,
                                                            const int childTranslation,
                                                            const double totalScrollSpace)
    {
        if (totalScrollSpace <= 0.0)
        {
            return 0.0;
        }

        const auto nextAvailableLeft = std::clamp(currentAvailableLeft - childTranslation,
                                                  0.0, totalScrollSpace);
        return nextAvailableLeft / totalScrollSpace;
    }
}