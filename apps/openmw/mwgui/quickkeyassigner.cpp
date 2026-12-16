#include "quickkeyassigner.hpp"

#include <array>
#include <cstdint>
#include <utility>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/inputmanager.hpp>
#include <apps/openmw/mwbase/windowmanager.hpp>
#include <components/settings/values.hpp>

#include "controllerscreen.hpp"
#include "quickkeyslots.hpp"
#include "quickkeysmenu.hpp"

namespace MWGui
{
    namespace
    {
        using namespace ControllerUi;
        using namespace QuickKeySlots;

        QuickKeysMenu& quickKeys()
        {
            return *MWBase::Environment::get().getWindowManager()->getQuickKeysMenu();
        }

        bool isDown(std::int32_t direction)
        {
            return MWBase::Environment::get().getInputManager()->isControllerButtonPressed(
                sDirections[static_cast<std::size_t>(direction)]);
        }
    }

    void QuickKeyAssigner::start(const Target& target)
    {
        mTarget = target;
        mState = State::Choosing;
        mDirection = -1;
        mHeldTime = 0.f;
    }

    void QuickKeyAssigner::cancel()
    {
        mState = State::Idle;
        mTarget = {};
    }

    bool QuickKeyAssigner::onButton(std::int32_t button)
    {
        if (mState != State::Choosing)
            return false;
        if (const std::int32_t direction = directionOf(button); direction >= 0)
        {
            mState = State::Pressed;
            mDirection = direction;
            mHeldTime = 0.f;
            return true;
        }
        if (button == SDL_GAMEPAD_BUTTON_EAST || button == SDL_GAMEPAD_BUTTON_LEFT_STICK)
        {
            cancel();
            return true;
        }
        return false;
    }

    bool QuickKeyAssigner::update(float duration)
    {
        if (mClickedSlot >= 0)
        {
            const std::int32_t slot = mClickedSlot;
            mClickedSlot = -1;
            if (mState == State::Choosing)
            {
                assign(slot);
                cancel();
                return true;
            }
        }
        if (mState == State::Pressed)
        {
            if (!isDown(mDirection))
            {
                assign(slotFor(mDirection, false));
                cancel();
                return true;
            }
            mHeldTime += duration;
            if (mHeldTime >= sHoldTime)
            {
                assign(slotFor(mDirection, true));
                mState = State::WaitingForRelease;
                return true;
            }
        }
        else if (mState == State::WaitingForRelease && !isDown(mDirection))
            cancel();
        return false;
    }

    std::int32_t QuickKeyAssigner::targetSlot() const
    {
        return dpadSlotOf(mTarget.mItem, mTarget.mSpell);
    }

    void QuickKeyAssigner::assign(std::int32_t slot)
    {
        if (targetSlot() == slot)
            quickKeys().unassignSlot(slot);
        else
            quickKeys().assignSlot(slot, mTarget.mType, mTarget.mItem, mTarget.mSpell);
        MWBase::Environment::get().getWindowManager()->playSound(ESM::RefId::stringRefId("Menu Click"));
    }

    std::vector<ControllerUi::Hint> QuickKeyAssigner::hints()
    {
        if (Settings::input().mTouchControls)
            return { { SDL_GAMEPAD_BUTTON_EAST, "#{Interface:Cancel}" } };
        return { { SDL_GAMEPAD_BUTTON_DPAD_UP, "#{Interface:QuickKeyChoose}" } };
    }

    void QuickKeyAssigner::draw(MyGUI::Widget* parent, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h)
    {
        // The wheel works as the d-pad elsewhere, which here would choose a slot by accident. Its area goes behind the
        // rest, so the hints under the slots can still be clicked.
        addWheelTarget(parent, 0, 0, parent->getWidth(), parent->getHeight(), [](std::int32_t) {})->setDepth(1);

        std::int32_t ry = y;
        // With touch controls, the slots are tapped rather than chosen with the d-pad.
        const std::string instructions = Settings::input().mTouchControls ? "#{Interface:QuickKeyInstructionsTouch}"
                                                                          : "#{Interface:QuickKeyInstructions}";
        for (const std::string& line : wrapText(parent, localised(instructions), w, sFontSmall, 4))
        {
            addText(parent, x, ry, w, 22, escaped(line), sFontSmall, sTextColour);
            ry += 22;
        }
        ry += 12;

        // Each direction's press slot, with its hold slot below it.
        constexpr std::int32_t rowH = 32;
        constexpr std::int32_t labelW = 64;
        const std::int32_t current = targetSlot();
        for (std::int32_t direction = 0; direction < static_cast<std::int32_t>(sDirections.size()); ++direction)
        {
            if (ry + 2 * rowH > y + h)
                break;
            if (mState == State::Pressed && mDirection == direction)
                addRect(parent, x - 6, ry - 2, w + 12, 2 * rowH + 4, sAccentColour, 0.16f);
            for (const bool held : { false, true })
            {
                const std::int32_t slot = slotFor(direction, held);
                addPointerTarget(parent, x - 6, ry, w + 12, rowH, nullptr, [this, slot] { mClickedSlot = slot; });
                drawQuickKeyMarker(parent, x, ry + 6, 4, slot);
                addText(parent, x + 30, ry, labelW, rowH,
                    held ? "#{Interface:QuickKeyHold}" : "#{Interface:QuickKeyPress}", sFontSmall, sDimColour);
                const QuickKeysMenu::Slot contents = quickKeys().getSlot(slot);
                const std::int32_t ix = x + 30 + labelW;
                if (contents.mType == ESM::QuickKeys::Type::Unassigned)
                    addText(parent, ix, ry, x + w - ix, rowH, "#{Interface:QuickKeyEmpty}", sFontNormal, sDimColour);
                else
                {
                    if (!contents.mItem.isEmpty())
                        addIcon(parent, ix, ry + 3, rowH - 6, contents.mItem, false);
                    else
                        addImage(parent, ix, ry + 3, rowH - 6, contents.mIcon);
                    const std::int32_t tx = ix + rowH + 4;
                    addText(parent, tx, ry, x + w - tx, rowH, escaped(contents.mName), sFontNormal,
                        slot == current ? sActiveColour : sBrightColour);
                }
                ry += rowH;
            }
            ry += 8;
        }
    }

    std::int32_t dpadSlotOf(const MWWorld::Ptr& item, const ESM::RefId& spell)
    {
        QuickKeysMenu* menu = MWBase::Environment::get().getWindowManager()->getQuickKeysMenu();
        const std::int32_t slot = !item.isEmpty() ? menu->findItemSlot(item) : menu->findSpellSlot(spell);
        const std::int32_t dpadSlots = 2 * static_cast<std::int32_t>(sDirections.size());
        return slot >= 1 && slot <= dpadSlots ? slot : -1;
    }

    void drawQuickKeyMarker(MyGUI::Widget* parent, std::int32_t x, std::int32_t y, std::int32_t cell, std::int32_t slot)
    {
        // Steps from the middle cell toward each direction in sDirections: up, right, down and left.
        constexpr std::array<std::pair<std::int32_t, std::int32_t>, 4> steps
            = { { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } } };
        const std::int32_t litDirection = (slot - 1) % static_cast<std::int32_t>(sDirections.size());
        const bool held = slot > static_cast<std::int32_t>(sDirections.size());
        addRect(parent, x + 2 * cell, y + 2 * cell, cell, cell, sDimColour, 0.6f);
        for (std::int32_t direction = 0; direction < static_cast<std::int32_t>(steps.size()); ++direction)
        {
            for (std::int32_t distance = 1; distance <= 2; ++distance)
            {
                const bool lit = direction == litDirection && (distance == 1 || held);
                const std::int32_t cx = x + (2 + steps[static_cast<std::size_t>(direction)].first * distance) * cell;
                const std::int32_t cy = y + (2 + steps[static_cast<std::size_t>(direction)].second * distance) * cell;
                addRect(parent, cx, cy, cell, cell, lit ? sActiveColour : sDimColour, lit ? 1.f : 0.6f);
            }
        }
    }
}
