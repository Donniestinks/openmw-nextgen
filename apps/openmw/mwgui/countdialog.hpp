#pragma once

#include <cstddef>
#include <cstdint>

#include "controllerscreen.hpp"
#include "windowbase.hpp"

namespace Gui
{
    class NumericEditBox;
}

namespace MWGui
{
    class CountDialog : public WindowModal
    {
    public:
        CountDialog();
        ~CountDialog() override;
        void openCountDialog(const std::string& item, const std::string& message, const std::int32_t maxCount);
        void onClose() override;
        void onFrame(float duration) override;
        void setCount(std::int32_t count);

        /** Event : Ok button was clicked.\n
            signature : void method(MyGUI::Widget* sender, std::size_t count)\n
        */
        MyGUI::delegates::MultiDelegate<MyGUI::Widget*, std::size_t> eventOkClicked;

    private:
        MyGUI::ScrollBar* mSlider{};
        Gui::NumericEditBox* mItemEdit{};
        MyGUI::TextBox* mItemText{};
        MyGUI::TextBox* mLabelText{};
        MyGUI::Button* mOkButton{};
        MyGUI::Button* mCancelButton{};

        void onCancelButtonClicked(MyGUI::Widget* sender);
        void onOkButtonClicked(MyGUI::Widget* sender);
        void onEditValueChanged(std::int32_t value);
        void onSliderMoved(MyGUI::ScrollBar* sender, std::size_t position);
        void onEnterKeyPressed(MyGUI::EditBox* sender);
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg) override;

        // In controller menus mode, a panel in the middle of the screen shows the count instead of this window.
        MyGUI::Widget* mPanel = nullptr;
        std::string mItem;
        std::string mMessage;
        HeldDirection mHeldDirection;
        void drawPanel();
    };

}
