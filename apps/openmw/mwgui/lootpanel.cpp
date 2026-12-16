#include "lootpanel.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <MyGUI_Button.h>
#include <MyGUI_Gui.h>
#include <MyGUI_ILayer.h>
#include <MyGUI_LayerManager.h>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/luamanager.hpp>
#include <apps/openmw/mwbase/mechanicsmanager.hpp>
#include <apps/openmw/mwbase/windowmanager.hpp>
#include <apps/openmw/mwbase/world.hpp>
#include <apps/openmw/mwmechanics/actorutil.hpp>
#include <apps/openmw/mwworld/class.hpp>
#include <apps/openmw/mwworld/containerstore.hpp>
#include <apps/openmw/mwworld/esmstore.hpp>
#include <apps/openmw/mwworld/inventorystore.hpp>
#include <apps/openmw/mwworld/player.hpp>
#include <components/esm3/loadfact.hpp>

#include "confirmationdialog.hpp"
#include "container.hpp"
#include "inventoryitemmodel.hpp"
#include "itemdetails.hpp"
#include "loothints.hpp"
#include "loottabs.hpp"
#include "pickpocketitemmodel.hpp"
#include "textfit.hpp"

namespace MWGui
{
    namespace
    {
        using namespace ControllerUi;
        using namespace ItemDetails;
        using Inventory = MWWorld::InventoryStore;

        // The panel's place on the canvas, which is 720 units tall. It covers the right side of the screen, so the
        // body or chest stays in view on the left.
        constexpr float sPanelLeft = 0.40f;
        constexpr std::int32_t sPanelTop = 40;
        constexpr std::int32_t sPanelBottom = 680;
        constexpr std::int32_t sPanelMargin = 40;
        constexpr std::int32_t sEntryHeight = 52;
        constexpr std::int32_t sHeaderRowHeight = 28;
        // The gap between a row's name or summary and the mark or weight at the right of the same line.
        constexpr std::int32_t sRowTextGap = 12;

        const MyGUI::Colour sPanelBackColour = MyGUI::Colour::parse("#0d0b08");

        MWWorld::Ptr player()
        {
            return MWMechanics::getPlayer();
        }

        Inventory& playerInventory()
        {
            const MWWorld::Ptr actor = player();
            return actor.getClass().getInventoryStore(actor);
        }

        // Who owns a container, for the warning that taking from it is stealing.
        std::string ownerName(const MWWorld::Ptr& container)
        {
            MWWorld::Ptr victim;
            MWBase::Environment::get().getMechanicsManager()->isAllowedToUse(player(), container, victim);
            if (!victim.isEmpty())
                return escaped(victim.getClass().getName(victim));
            const ESM::RefId& faction = container.getCellRef().getFaction();
            if (!faction.empty())
                if (const ESM::Faction* record
                    = MWBase::Environment::get().getESMStore()->get<ESM::Faction>().search(faction))
                    return escaped(record->mName);
            return {};
        }
    }

    LootPanel::LootPanel(ContainerWindow& window)
        : mWindow(window)
    {
    }

    LootPanel::~LootPanel()
    {
        if (mRoot != nullptr)
            MyGUI::Gui::getInstance().destroyWidget(mRoot);
    }

    void LootPanel::show()
    {
        if (mRoot == nullptr)
        {
            MyGUI::ILayer* layer = MyGUI::LayerManager::getInstance().getByName("ControllerMenus", false);
            if (layer == nullptr)
                return;
            mRoot = MyGUI::Gui::getInstance().createWidget<MyGUI::Widget>(
                "", MyGUI::IntCoord(MyGUI::IntPoint(), layer->getSize()), MyGUI::Align::Default, "ControllerMenus");
            mRoot->setNeedMouseFocus(false);
        }
        mRoot->setSize(mRoot->getLayer()->getSize());
        mRoot->setVisible(true);
        mList.reset();
        mList.resetHeld();
        mYourItems = false;
        mYourTab = 0;
        mContainerTab = sLootTabAll;
        mContainerFocus = 0;
        update();
    }

    void LootPanel::hide()
    {
        if (mRoot != nullptr)
            mRoot->setVisible(false);
        mItems.clear();
    }

    bool LootPanel::isStealing() const
    {
        return mWindow.mModel != nullptr && !mWindow.mModel->allowedToUseItems();
    }

    bool LootPanel::isPickpocketing() const
    {
        return dynamic_cast<const PickpocketItemModel*>(mWindow.mModel) != nullptr;
    }

    bool LootPanel::canPutIn() const
    {
        // The game doesn't let the player put items into an NPC's pockets.
        return mWindow.mModel != nullptr && !isPickpocketing();
    }

    void LootPanel::readItems()
    {
        mItems.clear();
        if (mWindow.mModel == nullptr)
            return;
        if (!mYourItems)
        {
            mWindow.mModel->update();
            for (std::size_t i = 0; i < mWindow.mModel->getItemCount(); ++i)
                mItems.push_back(mWindow.mModel->getItem(static_cast<ItemModel::ModelIndex>(i)));
            return;
        }

        InventoryItemModel model(player());
        model.update();
        std::vector<ItemStack> all;
        all.reserve(model.getItemCount());
        for (std::size_t i = 0; i < model.getItemCount(); ++i)
            all.push_back(model.getItem(static_cast<ItemModel::ModelIndex>(i)));
        if (mYourTab == 0)
        {
            // The Recent tab lists what the player picked up last, which is often what a quest asks them to leave.
            for (const auto& recent : MWBase::Environment::get().getWorld()->getPlayer().getRecentItems())
                for (const ItemStack& item : all)
                    if (item.mBase.getCellRef().getRefId() == recent.mItem
                        && mItems.size() < MWWorld::Player::sRecentItemsShown)
                        mItems.push_back(item);
            return;
        }
        for (const ItemStack& item : all)
            if (inventoryTab(item.mBase) == mYourTab)
                mItems.push_back(item);
    }

    std::vector<bool> LootPanel::containerTabsWithItems() const
    {
        std::vector<bool> hasItems(sInventoryTabCount, false);
        for (const ItemStack& item : mItems)
        {
            hasItems[sLootTabAll] = true;
            hasItems[static_cast<std::size_t>(inventoryTab(item.mBase))] = true;
        }
        return hasItems;
    }

    void LootPanel::selectTab(std::int32_t tab)
    {
        if (mYourItems)
            mYourTab = tab;
        else
            mContainerTab = tab;
        mList.reset();
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        update();
    }

    void LootPanel::stepTab(std::int32_t delta)
    {
        const std::int32_t tab = mYourItems ? (mYourTab + delta + sInventoryTabCount) % sInventoryTabCount
                                            : steppedLootTab(mContainerTab, delta, containerTabsWithItems());
        if (tab != (mYourItems ? mYourTab : mContainerTab))
            selectTab(tab);
    }

    std::string LootPanel::currentState() const
    {
        std::string state;
        for (const ItemStack& item : mItems)
            state += item.mBase.getCellRef().getRefId().toDebugString() + std::to_string(item.mCount) + ";";
        return state;
    }

    std::vector<LootPanel::Row> LootPanel::buildRows() const
    {
        // The player's own items keep the order readItems gave them: newest first on the Recent tab, and the most
        // valuable first on the others.
        if (mYourItems)
        {
            std::vector<std::int32_t> order(mItems.size());
            for (std::size_t i = 0; i < order.size(); ++i)
                order[i] = static_cast<std::int32_t>(i);
            if (mYourTab != 0)
                std::stable_sort(order.begin(), order.end(), [&](std::int32_t a, std::int32_t b) {
                    return mItems[static_cast<std::size_t>(a)].mBase.getClass().getValue(
                               mItems[static_cast<std::size_t>(a)].mBase)
                        > mItems[static_cast<std::size_t>(b)].mBase.getClass().getValue(
                            mItems[static_cast<std::size_t>(b)].mBase);
                });
            std::vector<Row> rows;
            rows.reserve(order.size());
            for (std::int32_t item : order)
                rows.push_back(Row{ {}, item });
            return rows;
        }

        // Gold comes first, then the items by kind, with the most valuable first in each group.
        std::vector<std::int32_t> order;
        for (std::size_t i = 0; i < mItems.size(); ++i)
            if (isInLootTab(mContainerTab, inventoryTab(mItems[i].mBase)))
                order.push_back(static_cast<std::int32_t>(i));
        std::stable_sort(order.begin(), order.end(), [&](std::int32_t a, std::int32_t b) {
            const MWWorld::Ptr& left = mItems[static_cast<std::size_t>(a)].mBase;
            const MWWorld::Ptr& right = mItems[static_cast<std::size_t>(b)].mBase;
            if (itemGroup(left) != itemGroup(right))
                return itemGroup(left) < itemGroup(right);
            return left.getClass().getValue(left) > right.getClass().getValue(right);
        });

        std::int32_t groups = 0;
        for (std::size_t i = 0; i < order.size(); ++i)
            if (itemGroup(mItems[static_cast<std::size_t>(order[i])].mBase) != ItemGroup::Gold
                && (i == 0
                    || itemGroup(mItems[static_cast<std::size_t>(order[i])].mBase)
                        != itemGroup(mItems[static_cast<std::size_t>(order[i - 1])].mBase)))
                ++groups;

        // Group headers only help when there is more than one group.
        std::vector<Row> rows;
        for (std::size_t i = 0; i < order.size(); ++i)
        {
            const ItemGroup group = itemGroup(mItems[static_cast<std::size_t>(order[i])].mBase);
            if (groups > 1 && group != ItemGroup::Gold
                && (i == 0 || group != itemGroup(mItems[static_cast<std::size_t>(order[i - 1])].mBase)))
                rows.push_back(Row{ itemGroupKey(group), -1 });
            rows.push_back(Row{ {}, order[i] });
        }
        return rows;
    }

    std::int32_t LootPanel::focusedItem() const
    {
        std::int32_t index = 0;
        for (const Row& row : buildRows())
        {
            if (row.mItem < 0)
                continue;
            if (index++ == mList.getFocus())
                return row.mItem;
        }
        return -1;
    }

    bool LootPanel::canTakeAndEquip(const ItemStack& item) const
    {
        if (isPickpocketing() || !isEquipment(item.mBase))
            return false;
        const std::vector<std::int32_t> slots = item.mBase.getClass().getEquipmentSlots(item.mBase).first;
        if (slots.empty())
            return false;
        if (slots.size() == 1)
            return true;
        // With more than one slot, such as for rings, it's only clear where the item goes when a slot is free.
        Inventory& inventory = playerInventory();
        return std::any_of(
            slots.begin(), slots.end(), [&](std::int32_t slot) { return inventory.getSlot(slot) == inventory.end(); });
    }

    void LootPanel::update()
    {
        if (mRoot == nullptr || !mRoot->getVisible())
            return;
        readItems();
        mShownState = currentState();
        if (!mYourItems)
        {
            const std::int32_t shown = shownLootTab(mContainerTab, containerTabsWithItems());
            if (shown != mContainerTab)
            {
                mContainerTab = shown;
                mList.reset();
            }
        }
        while (mRoot->getChildCount() > 0)
            MyGUI::Gui::getInstance().destroyWidget(mRoot->getChildAt(0));

        const MyGUI::IntSize size = mRoot->getSize();
        const auto x = static_cast<std::int32_t>(static_cast<float>(size.width) * sPanelLeft);
        const std::int32_t w = size.width - sPanelMargin - x;
        addRect(mRoot, x, sPanelTop, w, sPanelBottom - sPanelTop, sPanelBackColour);
        addRect(mRoot, x, sPanelTop, w, 1, sAccentColour, 0.6f);

        // The container's name, and a warning when taking from it is a crime.
        const MWWorld::Ptr& container = mWindow.mPtr;
        std::string name = container.isEmpty() ? std::string() : escaped(container.getClass().getName(container));
        if (mYourItems)
            name = "#{Interface:LootPutIn} " + name;
        addText(mRoot, x + 20, sPanelTop + 10, w - 40, 34, name, sFontTitle, sBrightColour);
        // The tabs, switched with the shoulder buttons. The player's own items have the inventory screen's tabs. The
        // container's items have All, then the inventory screen's categories. A category with none of the
        // container's items is fainter, and the shoulder buttons skip it.
        const std::int32_t selectedTab = mYourItems ? mYourTab : mContainerTab;
        const std::vector<bool> tabHasItems
            = mYourItems ? std::vector<bool>(sInventoryTabCount, true) : containerTabsWithItems();
        std::int32_t tx = x + 20;
        addGlyph(mRoot, tx, sPanelTop + 48, 20, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        addPointerTarget(
            mRoot, tx, sPanelTop + 44, 24, 28, nullptr, [] { pressButton(SDL_GAMEPAD_BUTTON_LEFT_SHOULDER); });
        tx += 28;
        for (std::int32_t tab = 0; tab < sInventoryTabCount; ++tab)
        {
            const bool selected = tab == selectedTab;
            const std::string key
                = !mYourItems && tab == sLootTabAll ? "#{Interface:LootTabAll}" : inventoryTabKey(tab);
            MyGUI::TextBox* label
                = addText(mRoot, tx, sPanelTop + 42, 200, 30, key, sFontSmall, selected ? sBrightColour : sDimColour);
            const std::int32_t labelW = label->getTextSize().width + 16;
            label->setCoord(tx, sPanelTop + 42, labelW, 30);
            label->setTextAlign(MyGUI::Align::Center);
            if (selected)
                addRect(mRoot, tx + 6, sPanelTop + 68, labelW - 12, 2, sAccentColour);
            else if (tabHasItems[static_cast<std::size_t>(tab)] || tab == sLootTabAll)
                addPointerTarget(mRoot, tx, sPanelTop + 42, labelW, 30, nullptr, [this, tab] { selectTab(tab); });
            else
                label->setAlpha(0.4f);
            tx += labelW + 2;
        }
        addGlyph(mRoot, tx + 4, sPanelTop + 48, 20, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        addPointerTarget(
            mRoot, tx + 4, sPanelTop + 44, 24, 28, nullptr, [] { pressButton(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER); });

        // The warning goes below the tabs, and the list moves down to make room for it.
        std::string warning;
        if (!mYourItems && isPickpocketing())
            warning = "#{Interface:LootPickpocketing}";
        else if (!mYourItems && isStealing())
        {
            const std::string owner = ownerName(container);
            warning = owner.empty() ? std::string("#{Interface:LootOwned}")
                                    : "#{Interface:LootOwnedBy} " + owner + ".  #{Interface:LootStealingWarning}";
        }
        std::int32_t contentTop = sPanelTop + 76;
        if (!warning.empty())
        {
            addText(mRoot, x + 20, contentTop - 2, w - 40, 24, warning, sFontSmall, sWorseColour);
            contentTop += 28;
        }
        // How much the player carries, since taking too much stops them moving.
        const MWWorld::Ptr actor = player();
        const std::string weight = "#{sEncumbrance}  "
            + formatNumber(std::floor(actor.getClass().getEncumbrance(actor))) + " / "
            + formatNumber(std::floor(actor.getClass().getCapacity(actor)));
        addText(mRoot, x + 20, sPanelTop + 14, w - 40, 30, weight, sFontSmall, sDimColour,
            MyGUI::Align::Right | MyGUI::Align::VCenter);
        addRect(mRoot, x + 20, contentTop - 6, w - 40, 1, sAccentColour, 0.2f);

        const auto listW = static_cast<std::int32_t>(static_cast<float>(w) * 0.54f);
        const std::vector<Row> rows = buildRows();
        drawList(x + 8, contentTop, listW - 8, sPanelBottom - 8 - contentTop, rows);
        // A faint line between the list and the details.
        addRect(mRoot, x + listW + 4, contentTop, 1, sPanelBottom - 16 - contentTop, sAccentColour, 0.15f);
        drawDetails(x + listW + 8, contentTop - 10, w - listW - 8, sPanelBottom - contentTop + 10, focusedItem());
    }

    void LootPanel::drawList(
        std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::vector<Row>& rows)
    {
        std::vector<ControllerList::Row> listRows;
        listRows.reserve(rows.size());
        for (const Row& row : rows)
            listRows.push_back({ row.mItem < 0 ? sHeaderRowHeight : sEntryHeight, row.mItem >= 0 });

        const MWWorld::Ptr actor = player();
        const float spare = actor.getClass().getCapacity(actor) - actor.getClass().getEncumbrance(actor);
        const bool stealing = isStealing();
        const auto drawRow = [&](std::size_t i, std::int32_t rowY, bool focused) {
            const Row& row = rows[i];
            if (row.mItem < 0)
            {
                addText(mRoot, x + 8, rowY, w - 16, 24, row.mHeader, sFontSmall, sBrightColour);
                addRect(mRoot, x + 8, rowY + 23, w - 16, 1, sAccentColour, 0.25f);
                return;
            }
            const ItemStack& item = mItems[static_cast<std::size_t>(row.mItem)];
            const MWWorld::Ptr& ptr = item.mBase;
            const std::int32_t rh = sEntryHeight - 2;
            if (focused)
            {
                addRect(mRoot, x, rowY, w, rh, sAccentColour, 0.16f);
                addRect(mRoot, x, rowY, 3, rh, sAccentColour);
            }
            addIcon(mRoot, x + 8, rowY + 6, rh - 12, ptr, false);
            const std::int32_t textX = x + 8 + rh - 12 + 10;
            const std::int32_t rightW = 110;
            const std::int32_t rightEdge = x + w - 8;

            // Markers: an upgrade over what's equipped, and items that would be stolen. The player's own items show
            // which are equipped.
            std::string marker;
            MyGUI::Colour markerColour = sBetterColour;
            if (mYourItems)
            {
                if (item.mType == ItemStack::Type_Equipped)
                {
                    marker = "#{Interface:InventoryEquipped}";
                    markerColour = sDimColour;
                }
            }
            else if (stealing && !isPickpocketing())
            {
                marker = "#{Interface:LootStealing}";
                markerColour = sWorseColour;
            }
            else if (isUpgrade(item.mBase))
                marker = "#{Interface:LootBetter}";
            const MyGUI::TextBox* mark = addText(mRoot, rightEdge - rightW, rowY + 3, rightW, 26, marker, sFontSmall,
                markerColour, MyGUI::Align::Right | MyGUI::Align::VCenter);
            // The weight is red when taking the item would go over what the player can carry.
            const float itemWeight = ptr.getClass().getWeight(ptr) * static_cast<float>(item.mCount);
            std::int32_t weightWidth = 0;
            if (itemWeight > 0.f)
                weightWidth = addText(mRoot, rightEdge - rightW, rowY + 27, rightW, 20,
                    "#{sWeight} " + formatNumber(itemWeight), sFontSmall,
                    !mYourItems && itemWeight > spare ? sWorseColour : sDimColour,
                    MyGUI::Align::Right | MyGUI::Align::VCenter)
                                  ->getTextSize()
                                  .width;

            // The name and the summary below it have the room the mark and the weight leave, and end in "..." when
            // they still don't fit.
            addFittedText(mRoot, textX, rowY + 3,
                TextFit::roomBeside(textX, rightEdge, mark->getTextSize().width, sRowTextGap), 26,
                ptr.getClass().getName(ptr), sFontNormal, focused ? sActiveColour : sBrightColour,
                MyGUI::Align::Left | MyGUI::Align::VCenter,
                item.mCount > 1 ? " (" + std::to_string(item.mCount) + ")" : "");
            if (!ptr.getClass().isGold(ptr))
                addFittedText(mRoot, textX, rowY + 27, TextFit::roomBeside(textX, rightEdge, weightWidth, sRowTextGap),
                    20, plainText(summary(ptr)), sFontSmall, sDimColour);
        };
        // Pointing at an item shows its details, and clicking it takes it, or puts it in, as A does.
        if (!mList.draw(
                mRoot, x, y, w, h, listRows, drawRow, [this] { update(); },
                [] { pressButton(SDL_GAMEPAD_BUTTON_SOUTH); }))
            addText(mRoot, x + 12, y + 4, w - 24, 30,
                mYourItems ? "#{Interface:InventoryNoItems}" : "#{Interface:LootEmpty}", sFontNormal, sDimColour);
    }

    void LootPanel::drawDetails(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, std::int32_t item)
    {
        // What the buttons do. They show with no item focused too, such as in an empty container, where the left
        // stick button still switches to the player's own items.
        const ItemStack* stack = item >= 0 ? &mItems[static_cast<std::size_t>(item)] : nullptr;
        LootHintState hintState;
        hintState.mYourItems = mYourItems;
        hintState.mHasItem = stack != nullptr;
        hintState.mStealing = isStealing() || isPickpocketing();
        hintState.mPickpocketing = isPickpocketing();
        hintState.mCanTakeAndEquip = stack != nullptr && canTakeAndEquip(*stack);
        hintState.mCanDisposeCorpse = mWindow.mDisposeCorpseButton->getVisible();
        hintState.mCanPutIn = canPutIn();
        const std::vector<std::pair<SDL_GamepadButton, std::string>> hints = lootHints(hintState);

        // The hints wrap onto as many rows as they need, and the rows end at the bottom of the panel.
        constexpr std::int32_t rowHeight = 34;
        std::vector<std::pair<MyGUI::TextBox*, std::int32_t>> placed;
        std::int32_t hx = x + 16;
        std::int32_t row = 0;
        for (const auto& [button, label] : hints)
        {
            MyGUI::TextBox* text = addText(mRoot, 0, 0, 220, 30, label, sFontNormal, sBrightColour);
            const std::int32_t hintW = 30 + text->getTextSize().width + 22;
            if (hx + hintW > x + w && hx > x + 16)
            {
                hx = x + 16;
                ++row;
            }
            text->setPosition(hx + 30, row);
            placed.emplace_back(text, hx);
            hx += hintW;
        }
        const std::int32_t firstRowY = y + h - 42 - row * rowHeight;
        for (std::size_t i = 0; i < placed.size(); ++i)
        {
            auto [text, textX] = placed[i];
            const std::int32_t hy = firstRowY + text->getTop() * rowHeight;
            text->setPosition(textX + 30, hy - 3);
            addGlyph(mRoot, textX, hy + 1, 22, hints[i].first);
        }

        if (stack == nullptr)
            return;
        const MWWorld::Ptr& ptr = stack->mBase;
        const std::int32_t headerBottom = drawHeader(mRoot, x, y, w, *stack, mYourItems);

        // What the item would replace: the item in each slot it fits that holds one. The player's own items aren't
        // compared, since they're already theirs.
        std::vector<Compared> compared;
        if (isEquipment(ptr) && !mYourItems)
        {
            const std::vector<std::int32_t> slots = ptr.getClass().getEquipmentSlots(ptr).first;
            Inventory& inventory = playerInventory();
            for (std::int32_t slot : slots)
            {
                const auto equipped = inventory.getSlot(slot);
                if (equipped == inventory.end())
                {
                    // A free slot means the item replaces nothing.
                    compared.clear();
                    break;
                }
                // Items that fit two slots, such as rings, are compared with both, labelled by hand.
                std::string label = "#{Interface:InventoryEquipped}";
                if (slot == Inventory::Slot_LeftRing || slot == Inventory::Slot_LeftGauntlet)
                    label = "#{Interface:LootLeft}";
                else if (slot == Inventory::Slot_RightRing || slot == Inventory::Slot_RightGauntlet)
                    label = "#{Interface:LootRight}";
                compared.push_back(Compared{ label, *equipped });
            }
        }
        drawStats(mRoot, x, headerBottom + 4, w, firstRowY - 12, ptr, compared);
    }

    // ---------------------------------------------------------------------------------------------------------------
    // Input

    void LootPanel::onFrame(float duration)
    {
        if (mRoot == nullptr || !mRoot->getVisible())
            return;

        // The container can change while the panel is open, such as when a script adds items.
        mRefreshTimer -= duration;
        if (mRefreshTimer <= 0.f)
        {
            mRefreshTimer = 0.25f;
            readItems();
            if (currentState() != mShownState)
                update();
        }

        if (MWBase::Environment::get().getWindowManager()->getActiveControllerWindow() != &mWindow)
        {
            mList.resetHeld();
            return;
        }
        std::int32_t itemCount = 0;
        for (const Row& row : buildRows())
            itemCount += row.mItem >= 0 ? 1 : 0;
        if (mList.updateHeld(duration, itemCount))
            update();
    }

    bool LootPanel::onControllerButtonEvent(const SDL_GamepadButtonEvent& arg)
    {
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        if (mYourItems)
        {
            switch (arg.button)
            {
                case SDL_GAMEPAD_BUTTON_SOUTH:
                    putIn();
                    break;
                case SDL_GAMEPAD_BUTTON_EAST:
                case SDL_GAMEPAD_BUTTON_LEFT_STICK:
                    switchView();
                    break;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                    stepTab(-1);
                    break;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                    stepTab(1);
                    break;
                default:
                    break;
            }
            return true;
        }
        switch (arg.button)
        {
            case SDL_GAMEPAD_BUTTON_SOUTH:
                take(false);
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_STICK:
                if (canPutIn())
                    switchView();
                break;
            case SDL_GAMEPAD_BUTTON_WEST:
                if (const std::int32_t item = focusedItem();
                    item >= 0 && canTakeAndEquip(mItems[static_cast<std::size_t>(item)]))
                    take(true);
                break;
            case SDL_GAMEPAD_BUTTON_NORTH:
                if (!isPickpocketing())
                    takeAll();
                break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                stepTab(-1);
                break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                stepTab(1);
                break;
            case SDL_GAMEPAD_BUTTON_BACK:
                if (mWindow.mDisposeCorpseButton->getVisible())
                    mWindow.onDisposeCorpseButtonClicked(mWindow.mDisposeCorpseButton);
                break;
            case SDL_GAMEPAD_BUTTON_EAST:
                winMgr->removeGuiMode(GM_Container);
                break;
            default:
                // The d-pad is read every frame in onFrame, so it can repeat while held.
                break;
        }
        return true;
    }

    void LootPanel::take(bool equip)
    {
        const std::int32_t index = focusedItem();
        ItemModel* model = mWindow.mModel;
        if (index < 0 || model == nullptr)
            return;
        const ItemStack item = mItems[static_cast<std::size_t>(index)];
        // Pickpocketing can fail here, which ends it and closes the window.
        if (!model->onTakeItem(item.mBase, static_cast<std::int32_t>(item.mCount)))
            return;
        const MWWorld::Ptr actor = player();
        InventoryItemModel playerModel(actor);
        MWBase::Environment::get().getWindowManager()->playSound(item.mBase.getClass().getUpSoundId(item.mBase));
        const MWWorld::Ptr taken = model->moveItem(item, item.mCount, &playerModel);
        if (equip && !taken.isEmpty())
            MWBase::Environment::get().getLuaManager()->useItem(taken, actor, false);

        // The window closes once the last item is taken.
        model->update();
        if (model->getItemCount() == 0)
        {
            MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_Container);
            return;
        }
        update();
    }

    void LootPanel::takeAll()
    {
        // Taking everything from an owned container is an easy way to a bounty, so it asks first.
        if (isStealing())
        {
            MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
            ConfirmationDialog* dialog = winMgr->getConfirmationDialog();
            dialog->askForConfirmation(mContainerTab == sLootTabAll ? "#{Interface:LootStealAllConfirmation}"
                                                                    : "#{Interface:LootStealTabConfirmation}");
            dialog->eventOkClicked.clear();
            dialog->eventOkClicked += MyGUI::newDelegate(this, &LootPanel::onTakeAllConfirmed);
            dialog->eventCancelClicked.clear();
            return;
        }
        onTakeAllConfirmed();
    }

    void LootPanel::onTakeAllConfirmed()
    {
        // On All, Take all takes everything and closes the window, as the container window's own button does.
        if (mContainerTab == sLootTabAll)
            mWindow.onTakeAllButtonClicked(mWindow.mTakeButton);
        else
            takeTab();
    }

    void LootPanel::takeTab()
    {
        // On a category, Take all takes the items on that tab only. The window stays open while the container
        // holds anything else, and the panel goes back to All to show it.
        ItemModel* model = mWindow.mModel;
        if (model == nullptr)
            return;
        const std::int32_t tab = mContainerTab;
        mWindow.takeItems([tab](const ItemStack& item) { return isInLootTab(tab, inventoryTab(item.mBase)); });
        model->update();
        if (model->getItemCount() == 0)
        {
            MWBase::Environment::get().getWindowManager()->removeGuiMode(GM_Container);
            return;
        }
        update();
    }

    void LootPanel::switchView()
    {
        if (mYourItems)
        {
            mYourItems = false;
            mList.reset();
            mList.setFocus(mContainerFocus);
        }
        else
        {
            mYourItems = true;
            mContainerFocus = mList.getFocus();
            mList.reset();
        }
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        update();
    }

    void LootPanel::putIn()
    {
        const std::int32_t index = focusedItem();
        ItemModel* model = mWindow.mModel;
        if (index < 0 || model == nullptr)
            return;
        const ItemStack item = mItems[static_cast<std::size_t>(index)];
        // The container can refuse, such as when it's full, and shows why.
        if (!model->onDropItem(item.mBase, static_cast<std::int32_t>(item.mCount)))
            return;
        InventoryItemModel playerModel(player());
        playerModel.update();
        MWBase::Environment::get().getWindowManager()->playSound(item.mBase.getClass().getDownSoundId(item.mBase));
        // Moving an equipped item out of the inventory takes it off first.
        playerModel.moveItem(item, item.mCount, model);
        update();
    }
}
