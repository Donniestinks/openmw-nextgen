#include "pausemenu.hpp"

#include <cstdint>

#include <MyGUI_Gui.h>
#include <MyGUI_ILayer.h>
#include <MyGUI_LayerManager.h>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/windowmanager.hpp>
#include <apps/openmw/mwbase/world.hpp>
#include <apps/openmw/mwmechanics/actorutil.hpp>
#include <apps/openmw/mwmechanics/creaturestats.hpp>
#include <apps/openmw/mwworld/class.hpp>

namespace MWGui
{
    namespace
    {
        using namespace ControllerUi;

        constexpr std::int32_t sPanelWidth = 420;
        constexpr std::int32_t sRowHeight = 52;
        constexpr std::int32_t sTitleHeight = 96;
        constexpr std::int32_t sHintsHeight = 56;

        const MyGUI::Colour sPanelBackColour = MyGUI::Colour::parse("#0d0b08");

        std::string itemLabel(const std::string& item)
        {
            if (item == "savegame")
                return "#{Interface:PauseSave}";
            if (item == "loadgame")
                return "#{Interface:PauseLoad}";
            if (item == "newgame")
                return "#{Interface:PauseNewGame}";
            if (item == "options")
                return "#{Interface:PauseOptions}";
            return "#{Interface:PauseExit}";
        }
    }

    void PauseMenu::show(const std::vector<std::string>& items)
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
        if (!mRoot->getVisible() || items != mItems)
            mFocus = 0;
        mItems = items;
        mRoot->setSize(mRoot->getLayer()->getSize());
        mRoot->setVisible(true);
        mHeldDirection.reset();
        redraw();
    }

    void PauseMenu::hide()
    {
        if (mRoot != nullptr)
            mRoot->setVisible(false);
    }

    bool PauseMenu::isVisible() const
    {
        return mRoot != nullptr && mRoot->getVisible();
    }

    void PauseMenu::redraw()
    {
        while (mRoot->getChildCount() > 0)
            MyGUI::Gui::getInstance().destroyWidget(mRoot->getChildAt(0));
        const MyGUI::IntSize size = mRoot->getSize();

        // The game stays faintly visible behind the menu, but too dark to get in the way of reading it.
        addRect(mRoot, 0, 0, size.width, size.height, MyGUI::Colour::Black, 0.85f);

        const std::int32_t panelH = sTitleHeight + static_cast<std::int32_t>(mItems.size()) * sRowHeight + sHintsHeight;
        const std::int32_t x = (size.width - sPanelWidth) / 2;
        const std::int32_t y = (size.height - panelH) / 2;
        addRect(mRoot, x, y, sPanelWidth, panelH, sPanelBackColour);
        addRect(mRoot, x, y, sPanelWidth, 1, sAccentColour, 0.6f);

        // The character and where they are, so the player knows which game they're in.
        addText(mRoot, x + 28, y + 16, sPanelWidth - 56, 36, "#{Interface:PausePaused}", sFontTitle, sBrightColour);
        const MWWorld::Ptr player = MWMechanics::getPlayer();
        if (!player.isEmpty())
        {
            std::string subtitle = escaped(player.getClass().getName(player)) + ",  #{sLevel} "
                + std::to_string(player.getClass().getCreatureStats(player).getLevel());
            const std::string_view cell = MWBase::Environment::get().getWorld()->getCellName();
            if (!cell.empty())
                subtitle += ",  " + escaped(cell);
            addText(mRoot, x + 28, y + 52, sPanelWidth - 56, 26, subtitle, sFontSmall, sDimColour);
        }
        addRect(mRoot, x + 28, y + sTitleHeight - 12, sPanelWidth - 56, 1, sAccentColour, 0.2f);

        std::int32_t rowY = y + sTitleHeight;
        for (std::int32_t i = 0; i < static_cast<std::int32_t>(mItems.size()); ++i)
        {
            const bool focused = i == mFocus;
            if (focused)
            {
                addRect(mRoot, x + 16, rowY + 4, sPanelWidth - 32, sRowHeight - 8, sAccentColour, 0.16f);
                addRect(mRoot, x + 16, rowY + 4, 3, sRowHeight - 8, sAccentColour);
            }
            addText(mRoot, x + 36, rowY, sPanelWidth - 72, sRowHeight, itemLabel(mItems[static_cast<std::size_t>(i)]),
                sFontLarge, focused ? sActiveColour : sBrightColour);
            // Pointing at an item focuses it, and clicking it chooses it, as A does.
            addPointerTarget(
                mRoot, x + 16, rowY + 4, sPanelWidth - 32, sRowHeight - 8,
                [this, i] {
                    if (mFocus == i)
                        return;
                    mFocus = i;
                    redraw();
                },
                [this, i] {
                    mFocus = i;
                    redraw();
                    pressButton(SDL_GAMEPAD_BUTTON_SOUTH);
                });
            rowY += sRowHeight;
        }

        // What the buttons do.
        drawHints(mRoot, x + 28, sPanelWidth - 56, y + panelH - 1,
            { { SDL_GAMEPAD_BUTTON_SOUTH, "#{Interface:PauseSelect}" } });
    }

    std::string PauseMenu::onControllerButtonEvent(const SDL_GamepadButtonEvent& arg)
    {
        if (arg.button == SDL_GAMEPAD_BUTTON_SOUTH && mFocus < static_cast<std::int32_t>(mItems.size()))
            return mItems[static_cast<std::size_t>(mFocus)];
        if (arg.button == SDL_GAMEPAD_BUTTON_EAST || arg.button == SDL_GAMEPAD_BUTTON_START)
            return "return";
        // The d-pad is read every frame in onFrame, so it can repeat while held.
        return {};
    }

    void PauseMenu::onFrame(float duration)
    {
        if (!isVisible() || mItems.empty())
            return;
        std::int32_t dx = 0;
        std::int32_t dy = 0;
        if (!mHeldDirection.update(duration, dx, dy) || dy == 0)
            return;
        // The list wraps around, so Exit, at the bottom, is one press up from the top.
        const std::int32_t count = static_cast<std::int32_t>(mItems.size());
        const std::int32_t focus = ((mFocus + dy) % count + count) % count;
        if (focus == mFocus)
            return;
        mFocus = focus;
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
        redraw();
    }
}
