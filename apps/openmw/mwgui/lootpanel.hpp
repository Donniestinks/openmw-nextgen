#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <SDL3/SDL_events.h>

#include "controllerscreen.hpp"

namespace MyGUI
{
    class Widget;
}

namespace MWGui
{
    class ContainerWindow;
    struct ItemStack;

    /// The loot window's look in controller menus mode: an opaque panel on the right side of the screen, over the
    /// world, listing what a container or body holds, with the highlighted item's details beside the list. The
    /// container window still owns the container's items, and the panel reads them from there. See
    /// ui-rework/design/loot.md.
    class LootPanel
    {
    public:
        explicit LootPanel(ContainerWindow& window);
        ~LootPanel();
        LootPanel(const LootPanel&) = delete;
        LootPanel& operator=(const LootPanel&) = delete;

        void show();
        void hide();
        void update();

        void onFrame(float duration);
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg);

    private:
        // A line in the list: a group header, or an index into the items.
        struct Row
        {
            std::string mHeader{};
            std::int32_t mItem = -1;
        };

        ContainerWindow& mWindow;
        MyGUI::Widget* mRoot = nullptr;
        std::vector<ItemStack> mItems;
        ControllerList mList{};

        // Whether the panel shows the player's own items, to put into the container, under one of the inventory
        // screen's tabs. The container's tab and the selection in its items are kept for when the player comes back.
        bool mYourItems = false;
        std::int32_t mYourTab = 0;
        std::int32_t mContainerTab = 0;
        std::int32_t mContainerFocus = 0;
        std::string mShownState{};
        float mRefreshTimer = 0.f;

        void readItems();
        std::vector<bool> containerTabsWithItems() const;
        void selectTab(std::int32_t tab);
        void stepTab(std::int32_t delta);
        std::string currentState() const;
        std::vector<Row> buildRows() const;
        std::int32_t focusedItem() const;
        bool isStealing() const;
        bool isPickpocketing() const;
        bool canTakeAndEquip(const ItemStack& item) const;

        void drawList(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::vector<Row>& rows);
        void drawDetails(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item);

        void take(bool equip);
        void takeAll();
        void onTakeAllConfirmed();
        void takeTab();
        void putIn();
        void switchView();
        bool canPutIn() const;
    };
}
