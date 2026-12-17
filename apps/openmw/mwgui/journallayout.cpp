#include "journallayout.hpp"

#include <algorithm>
#include <cstdint>

namespace MWGui::JournalLayout
{
    namespace
    {
        constexpr std::int32_t sPlaceWidth = 170;
        constexpr std::int32_t sFactionWidth = 180;
        // The parts of the row each column takes at most, which leave a wide screen's columns at their full widths.
        constexpr float sPlaceShare = 0.24f;
        constexpr float sFactionShare = 0.25f;
        // The room at the row's left edge, between the name and the columns, and at the row's right edge.
        constexpr std::int32_t sNameLeft = 12;
        constexpr std::int32_t sNameGap = 16;
        constexpr std::int32_t sRightEdge = 8;
    }

    Columns columns(std::int32_t rowWidth)
    {
        Columns result;
        result.mPlace = std::min(sPlaceWidth, static_cast<std::int32_t>(static_cast<float>(rowWidth) * sPlaceShare));
        result.mFaction
            = std::min(sFactionWidth, static_cast<std::int32_t>(static_cast<float>(rowWidth) * sFactionShare));
        result.mName = std::max(0, rowWidth - sRightEdge - result.mPlace - result.mFaction - sNameLeft - sNameGap);
        return result;
    }
}
