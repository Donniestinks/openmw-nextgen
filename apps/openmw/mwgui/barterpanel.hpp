#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL_events.h>

#include <apps/openmw/mwworld/ptr.hpp>

#include "controllerscreen.hpp"
#include "itemmodel.hpp"

namespace MyGUI
{
    class Widget;
}

namespace MWGui
{
    class TradeWindow;
    class TradeItemModel;

    /// The barter window's look in controller menus mode: an opaque panel on the right side of the screen, over the
    /// world, with Buy and Sell tabs. Items go into a deal and come back out of it, and the deal and the offer show
    /// beside the list. The trade window still keeps the deal and makes the trade, and the panel reads it from there.
    /// See ui-rework/design/barter.md.
    class BarterPanel
    {
    public:
        explicit BarterPanel(TradeWindow& window);
        ~BarterPanel();
        BarterPanel(const BarterPanel&) = delete;
        BarterPanel& operator=(const BarterPanel&) = delete;

        void show();
        void hide();
        void update();

        void onFrame(float duration);
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg);
        bool onControllerThumbstickEvent(const SDL_GamepadAxisEvent& arg);

    private:
        // Something the merchant sells or the player could sell, and how many of it are in the deal.
        struct Entry
        {
            ItemStack mStack{};
            // How many are left out of the deal, and how many are in it
            std::int32_t mAvailable = 0;
            std::int32_t mInDeal = 0;
        };

        // A line in the list: a group header, or an index into the entries.
        struct Row
        {
            std::string mHeader{};
            std::int32_t mEntry = -1;
        };

        TradeWindow& mWindow;
        MyGUI::Widget* mRoot = nullptr;
        bool mSelling = false;
        std::vector<Entry> mEntries{};
        ControllerList mList{};
        // The d-pad moves through the list, and also changes how many of the focused item are in the deal.
        HeldDirection mHeldDirection{};
        float mHaggleTimer = 0.f;
        // How many of the focused item were in the deal when a finger started sliding along it.
        std::int32_t mSlideStartInDeal = 0;

        TradeItemModel* playerModel() const;
        void readEntries();
        std::vector<Row> buildRows() const;
        std::int32_t focusedEntry() const;
        std::int32_t unitPrice(const MWWorld::Ptr& item) const;

        void drawList(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::vector<Row>& rows);
        void drawDetails(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t entry);

        /// Moves count of the entry into the deal, or out of it when count is negative.
        void changeDeal(std::int32_t entry, std::int32_t count);
        /// Changes how many of the focused item are in the deal as a finger slides along it. mm is how far the finger
        /// has moved since it went down.
        void slide(float mm, bool started);
        void haggle(std::int32_t direction);
        void nextGroup();
        void switchTab();
    };
}
