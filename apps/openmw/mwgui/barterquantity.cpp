#include "barterquantity.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MWGui::BarterQuantity
{
    namespace
    {
        // The first items a slide counts, and how far the finger moves for each of them.
        constexpr std::int32_t sCountedItems = 5;
        constexpr float sCountedItemMm = 5.f;
        // How far past those the finger moves for the rest of the stack.
        constexpr float sRestMm = 25.f;
    }

    std::int32_t afterPress(std::int32_t inDeal, std::int32_t stack)
    {
        if (inDeal >= stack)
            return 0;
        return inDeal + 1;
    }

    std::int32_t afterSlide(std::int32_t startInDeal, std::int32_t stack, float mm)
    {
        const float distance = std::abs(mm);
        const float countedMm = sCountedItems * sCountedItemMm;
        std::int32_t items = 0;
        if (distance < countedMm)
            items = static_cast<std::int32_t>(distance / sCountedItemMm);
        else
        {
            // The rest of the stack never goes by slower than the first items did.
            const std::int32_t rest = std::max(1, stack - sCountedItems);
            const float itemMm = std::min(sCountedItemMm, sRestMm / static_cast<float>(rest));
            items = sCountedItems + static_cast<std::int32_t>((distance - countedMm) / itemMm);
        }
        const std::int32_t count = mm < 0 ? startInDeal - items : startInDeal + items;
        return std::clamp(count, 0, stack);
    }
}
