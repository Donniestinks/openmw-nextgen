#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>

#include <components/misc/notnullptr.hpp>

#include "itemmodel.hpp"
#include "referenceinterface.hpp"
#include "windowbase.hpp"

namespace MyGUI
{
    class Gui;
    class Widget;
}

namespace MWGui
{
    class ContainerWindow;
    class ItemView;
    class SortFilterItemModel;
    class ItemTransfer;
    class LootPanel;

    class ContainerWindow : public WindowBase, public ReferenceInterface
    {
    public:
        explicit ContainerWindow(DragAndDrop& dragAndDrop, ItemTransfer& itemTransfer);
        ~ContainerWindow() override;

        void setPtr(const MWWorld::Ptr& container) override;

        void onOpen() override;

        void onClose() override;

        void clear() override { resetReference(); }

        void onFrame(float dt) override;

        void resetReference() override;

        void onDeleteCustomData(const MWWorld::Ptr& ptr) override;

        void treatNextOpenAsLoot() { mTreatNextOpenAsLoot = true; }

        void onInventoryUpdate(const MWWorld::Ptr& ptr) override;

        std::string_view getWindowIdForLua() const override { return "Container"; }

        ControllerButtons* getControllerButtons() override;
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg) override;
        bool onControllerThumbstickEvent(const SDL_GamepadAxisEvent& arg) override;
        void setActiveControllerWindow(bool active) override;

        MWGui::ItemView* getItemView() { return mItemView; }
        ItemModel* getModel() { return mModel; }

    private:
        Misc::NotNullPtr<DragAndDrop> mDragAndDrop;
        Misc::NotNullPtr<ItemTransfer> mItemTransfer;

        MWGui::ItemView* mItemView{};
        SortFilterItemModel* mSortModel;
        ItemModel* mModel;
        std::int32_t mSelectedItem;
        bool mUpdateNextFrame;
        bool mTreatNextOpenAsLoot;
        MyGUI::Button* mDisposeCorpseButton{};
        MyGUI::Button* mTakeButton{};
        MyGUI::Button* mCloseButton{};

        void onItemSelected(std::int32_t index);
        void onBackgroundSelected();
        void dragItem(MyGUI::Widget* sender, std::size_t count);
        void transferItem(MyGUI::Widget* sender, std::size_t count);
        void dropItem();
        void onCloseButtonClicked(MyGUI::Widget* sender);
        void onTakeAllButtonClicked(MyGUI::Widget* sender);
        /// Moves the items that `wanted` picks into the player's inventory, and leaves the window open.
        void takeItems(const std::function<bool(const ItemStack&)>& wanted);
        void onDisposeCorpseButtonClicked(MyGUI::Widget* sender);

        void onReferenceUnavailable() override;

        // In controller menus mode, a panel on the right side of the screen shows the container instead of this
        // window. It reads the items from here.
        friend class LootPanel;
        std::unique_ptr<LootPanel> mPanel;
    };
}
