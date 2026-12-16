#ifndef OPENMW_MWGUI_LOOTTABS_H
#define OPENMW_MWGUI_LOOTTABS_H

#include <cstdint>
#include <vector>

namespace MWGui
{
    /// The loot panel's tabs for a container's own items are All, then the inventory screen's tabs from Equipment to
    /// Misc, numbered as the inventory screen numbers them. The inventory's first tab, Recent, lists what the player
    /// picked up last, which means nothing for a container, so All takes its place.
    inline constexpr std::int32_t sLootTabAll = 0;

    /// Whether an item that belongs in the inventory screen's tab `itemTab` shows on the loot tab `tab`.
    inline bool isInLootTab(std::int32_t tab, std::int32_t itemTab)
    {
        return tab == sLootTabAll || tab == itemTab;
    }

    /// The tab that the shoulder buttons go to from `tab`, one step in the direction of `delta`, which is -1 or 1.
    /// `hasItems` says for each tab whether any of the container's items show on it. Tabs with no items are skipped,
    /// and the steps wrap around at either end. All counts as having items, so there is always a tab to go to, even in
    /// an empty container.
    inline std::int32_t steppedLootTab(std::int32_t tab, std::int32_t delta, const std::vector<bool>& hasItems)
    {
        const std::int32_t count = static_cast<std::int32_t>(hasItems.size());
        std::int32_t next = tab;
        for (std::int32_t i = 0; i < count; ++i)
        {
            next = (next + delta + count) % count;
            if (next == sLootTabAll || hasItems[static_cast<std::size_t>(next)])
                return next;
        }
        return sLootTabAll;
    }

    /// The tab to show: `tab`, unless none of the container's items show on it any more, such as after the player
    /// takes them all. Then the panel goes back to All, to show what the container still holds.
    inline std::int32_t shownLootTab(std::int32_t tab, const std::vector<bool>& hasItems)
    {
        return tab == sLootTabAll || hasItems[static_cast<std::size_t>(tab)] ? tab : sLootTabAll;
    }
}

#endif
