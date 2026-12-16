#ifndef MWGUI_INVENTORYSCREEN_H
#define MWGUI_INVENTORYSCREEN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <MyGUI_Types.h>

#include <components/esm/refid.hpp>

#include "controllerscreen.hpp"
#include "itemmodel.hpp"
#include "placemode.hpp"
#include "quickkeyassigner.hpp"

namespace MyGUI
{
    class ITexture;
    class Widget;
}

namespace MWRender
{
    class InventoryPreview;
}

namespace MWGui
{
    class InventoryItemModel;

    /// The inventory in controller menus mode. Items are sorted into tabs and listed with the stats that matter
    /// for them, and a details panel compares the highlighted item with the equipped one, so the player never
    /// needs a tooltip. See ui-rework/design/inventory.md.
    class InventoryScreen : public ControllerScreen
    {
    public:
        InventoryScreen();
        ~InventoryScreen() override;

        void onOpen() override;
        void onClose() override;
        void onFrame(float duration) override;
        void onInventoryUpdate(const MWWorld::Ptr& ptr) override;
        void clear() override;

    protected:
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg) override;
        bool onControllerThumbstickEvent(const SDL_GamepadAxisEvent& arg) override;

    private:
        enum class Tab
        {
            Recent,
            Equipment,
            Consumables,
            Notes,
            Tools,
            Misc,
            // Every item, the heaviest stacks first, to find what weighs the player down.
            Weight,
        };
        static constexpr std::int32_t sTabCount = 7;
        static constexpr std::int32_t sAreaCount = 12;

        // Which part of the Equipment tab has the selection.
        enum class Focus
        {
            Areas,
            Slots,
            Items,
        };

        // A line in an item list: a group header, or an item.
        struct Row
        {
            std::string mHeader;
            std::int32_t mItem = -1;
        };

        std::unique_ptr<InventoryItemModel> mModel;
        std::vector<ItemStack> mItems;
        bool mNeedsUpdate = true;

        Tab mTab = Tab::Equipment;
        std::array<ControllerList, sTabCount> mLists;

        // Each list remembers its own sort order, as a position in the orders the sort button cycles through.
        std::array<std::int32_t, sTabCount> mTabSort{};
        std::array<std::int32_t, sAreaCount> mAreaSort{};

        // Equipment tab state
        Focus mFocus = Focus::Areas;
        std::int32_t mArea = 0;
        std::int32_t mSlotFocus = 0;
        std::int32_t mSlotFilter = -1;
        std::int32_t mPendingRing = -1;
        ControllerList mAreaList;

        // The paper doll on the Equipment tab: the player wearing what they have equipped, drawn into a texture.
        std::unique_ptr<MWRender::InventoryPreview> mPreview;
        std::unique_ptr<MyGUI::ITexture> mPreviewTexture;
        // What the player wore when the doll was last drawn.
        std::vector<MWWorld::Ptr> mDollWorn;

        // The item last highlighted, which is marked as seen once the selection moves off it.
        ESM::RefId mHighlighted;

        HeldDirection mHeldDirection;
        QuickKeyAssigner mQuickKeys;
        std::int32_t mPendingDropItem = -1;

        // Placing an item in the world. X held on an item for long enough starts it, and a shorter press drops the
        // item. A finger or the mouse button held on an item starts it too, and then the finger or the pointer aims.
        enum class Placer
        {
            Gamepad,
            Finger,
            Mouse,
        };
        PlaceMode mPlacing;
        Placer mPlacer = Placer::Gamepad;
        bool mPlacingShownAllowed = false;
        bool mPlaceHeld = false;
        float mPlaceHeldTime = 0.f;

        // The page that the right stick scrolls in the details panel, such as the book shown in the Notes tab, and
        // how far it is scrolled.
        ESM::RefId mPageItem;
        float mPageScroll = 0.f;
        std::int32_t mPageScrollMax = 0;
        MyGUI::Widget* mPagePaper = nullptr;
        MyGUI::Widget* mPageScrollThumb = nullptr;
        MyGUI::IntCoord mPageTrack;

        void updateItems();
        void updatePreview();
        void redraw() override;
        void setHighlighted(const ESM::RefId& item);

        std::vector<Row> buildRows();
        std::vector<std::int32_t> areaItems(std::int32_t area) const;
        std::int32_t areaTopItem(std::int32_t area) const;
        bool areaHasNew(std::int32_t area) const;

        void drawHeader(std::int32_t width);
        void drawEquipmentOverview(std::int32_t width);
        void drawArea(std::int32_t width);
        void drawList(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::vector<Row>& rows,
            ControllerList& list, bool focused);
        /// Returns the bottom of the header.
        std::int32_t drawDetailsHeader(
            std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item);
        std::vector<ControllerUi::Hint> buttonHints(std::int32_t item, const std::string& action, bool scroll);
        std::int32_t drawButtonHints(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item,
            const std::string& action, bool scroll = false);
        void drawDetails(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item,
            const std::string& action);
        void drawBook(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item);
        void placePage();
        void scrollPage(float stick, float duration);
        void drawEmptyDetails(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::string& text);

        void move(std::int32_t dx, std::int32_t dy);
        void moveInList(ControllerList& list, const std::vector<Row>& rows, std::int32_t delta);
        void changeTab(std::int32_t delta);
        void activate();
        void back();
        void dropFocused();
        bool canQuickKey(std::int32_t item) const;
        void startQuickKey();
        void cycleSort();

        std::int32_t& sortIndex();
        std::int32_t focusedItem();
        std::int32_t compareSlot(std::int32_t item) const;
        std::int32_t compareItem(std::int32_t item) const;
        std::string actionFor(std::int32_t item) const;
        void useItem(std::int32_t item);
        void equipInSlot(std::int32_t item, std::int32_t slot);
        void onDropCountChosen(MyGUI::Widget* sender, std::size_t count);
        void dropItem(std::int32_t item, std::int32_t count);

        bool canPlaceFocused();
        void startPlacing(std::int32_t item, Placer placer);
        void updatePlacing(float duration);
        void pointerPlace(float x, float y, bool lifted);
        void finishPlacing();
        void stopPlacing();
        void drawPlacing();
    };
}

#endif
