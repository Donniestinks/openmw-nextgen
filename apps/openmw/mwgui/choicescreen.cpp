#include "choicescreen.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <MyGUI_ImageBox.h>
#include <SDL_gamecontroller.h>

#include "controllerscreen.hpp"

namespace MWGui
{
    MyGUI::IntCoord ChoiceScreen::draw(MyGUI::Widget* root, ControllerList& list) const
    {
        using namespace ControllerUi;
        clearPanel(root);
        const MyGUI::IntSize size = root->getSize();
        addRect(root, 0, 0, size.width, size.height, MyGUI::Colour::Black)->setNeedMouseFocus(true);

        addText(root, sMargin, 20, size.width - 2 * sMargin, 40, mTitle, sFontTitle, sBrightColour);
        addRect(root, sMargin, 66, size.width - 2 * sMargin, 1, sAccentColour, 0.2f);
        const std::int32_t top = 82;
        const std::int32_t bottom = size.height - 64;

        // The choices on the left.
        constexpr std::int32_t entryH = 40;
        constexpr std::int32_t listW = 230;
        const std::int32_t count = static_cast<std::int32_t>(mChoices.size());
        const std::int32_t visible = std::max(1, (bottom - top - 12) / entryH);
        addRect(root, sMargin, top, listW, bottom - top, sPanelColour, 0.9f);
        const std::vector<ControllerList::Row> rows(
            static_cast<std::size_t>(count), ControllerList::Row{ entryH, true });
        list.setFocus(mFocus);
        const auto drawRow = [&](std::size_t i, std::int32_t ry, bool focused) {
            if (focused)
            {
                addRect(root, sMargin + 4, ry, listW - 8, entryH - 4, sAccentColour, 0.16f);
                addRect(root, sMargin + 4, ry, 3, entryH - 4, sAccentColour);
            }
            addText(root, sMargin + 18, ry, listW - 30, entryH - 4, escaped(mChoices[i]), sFontNormal,
                focused ? sActiveColour : sBrightColour);
        };
        list.draw(root, sMargin + 4, top + 6, listW - 8, visible * entryH, rows, drawRow, mOnPoint, mOnClick);

        // The picture in the middle, above the description.
        const std::int32_t px = sMargin + listW + 20;
        const std::int32_t pictureW = std::min(380, (size.width - px - sMargin) / 2);
        const std::int32_t pictureH = pictureW / 2;
        const MyGUI::IntCoord picture(px, top, pictureW, pictureH);
        addRect(root, px, top, pictureW, pictureH, MyGUI::Colour::Black);
        std::int32_t ty = top + pictureH + 16;
        addText(root, px, ty, pictureW, 34, escaped(mName), sFontLarge, sBrightColour);
        ty += 34;
        if (!mSubtitle.empty())
        {
            addText(root, px, ty, pictureW, 24, mSubtitle, sFontSmall, sDimColour);
            ty += 30;
        }
        for (const std::string& line : wrapText(root, localised(mDescription), pictureW, sFontSmall, 12))
        {
            if (ty + 22 > bottom)
                break;
            addText(root, px, ty, pictureW, 22, escaped(line), sFontSmall, sTextColour);
            ty += 22;
        }

        // The facts and sections on the right.
        const std::int32_t dx = px + pictureW + 28;
        const std::int32_t dw = size.width - sMargin - dx;
        ty = top;
        for (const auto& [label, value] : mFacts)
        {
            addText(root, dx, ty, dw, 28, label, sFontNormal, sTextColour);
            addText(
                root, dx, ty, dw, 28, value, sFontNormal, sBrightColour, MyGUI::Align::Right | MyGUI::Align::VCenter);
            ty += 30;
        }
        for (const auto& [heading, lines] : mSections)
        {
            ty += 8;
            if (ty + 26 > bottom)
                break;
            addText(root, dx, ty, dw, 24, heading, sFontSmall, sDimColour);
            ty += 26;
            for (const std::string& line : lines)
            {
                if (ty + 26 > bottom)
                    break;
                addText(root, dx, ty, dw, 26, line, sFontNormal, sTextColour);
                ty += 26;
            }
        }

        // The button hints along the bottom.
        std::int32_t hx = sMargin;
        const std::int32_t hintY = size.height - 48;
        for (const auto& [button, label] : mHints)
        {
            const SDL_GamepadButton pressed = static_cast<SDL_GamepadButton>(button);
            addGlyph(root, hx, hintY + 4, 22, pressed);
            MyGUI::TextBox* text = addText(root, hx + 30, hintY, 220, 30, label, sFontNormal, sBrightColour);
            // Clicking a hint presses its button.
            addPointerTarget(
                root, hx, hintY, 30 + text->getTextSize().width, 30, nullptr, [pressed] { pressButton(pressed); });
            hx += 30 + text->getTextSize().width + 22;
        }
        return picture;
    }
}
