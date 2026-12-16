#ifndef MWGUI_CREATECLASSPANEL_H
#define MWGUI_CREATECLASSPANEL_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <SDL3/SDL_events.h>

#include <components/esm/refid.hpp>

#include "controllerscreen.hpp"

namespace MyGUI
{
    class Widget;
}

namespace MWGui
{
    class CreateClassDialog;
    class TextInputDialog;
    class WindowBase;

    /// Making a custom class in character creation, in controller menus mode, as a full screen. The class is on the
    /// left: its name, description, specialization, favorite attributes, and major and minor skills, one line each.
    /// The right side lists the choices for the highlighted line, with the current one marked, and describes the
    /// highlighted choice. The custom class window stays hidden and still holds the class.
    class CreateClassPanel
    {
    public:
        explicit CreateClassPanel(CreateClassDialog& window);
        ~CreateClassPanel();

        void show();
        void hide();
        void update();

        void onFrame(float duration);
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg);

    private:
        // A line of the class on the left.
        struct Line
        {
            enum class Kind
            {
                Name,
                Description,
                Specialization,
                Attribute,
                MajorSkill,
                MinorSkill,
            };
            Kind mKind{};
            // Which favorite attribute, or which major or minor skill
            std::int32_t mIndex = 0;
        };

        // A choice on the right: a group header, or something to pick.
        struct Choice
        {
            std::string mHeader{};
            ESM::RefId mId{};
            std::int32_t mSpecialization = -1;
            std::string mIcon{};
            std::string mName{};
            std::string mDetail{};
            std::string mDescription{};
            bool mCurrent = false;
            std::string mMarker{};
        };

        CreateClassDialog& mWindow;
        MyGUI::Widget* mRoot = nullptr;
        std::vector<Line> mLines{};
        std::vector<Choice> mChoices{};
        std::int32_t mLineFocus = 0;
        bool mChoicesFocused = false;
        ControllerList mChoiceList{};
        HeldDirection mHeldDirection{};
        std::unique_ptr<TextInputDialog> mTextDialog{};
        // Whether the open text dialog is for the description rather than the name
        bool mEditingDescription = false;

        void readChoices();
        std::int32_t choiceCount() const;
        const Choice* focusedChoice() const;
        ESM::RefId currentId(const Line& line) const;

        void drawLines(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);
        void drawChoices(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);

        void chooseLine();
        /// Moves the highlight to a line on the left, as up and down do there.
        void focusLine(std::int32_t line);
        void pick(const Choice& choice);
        void editText(bool description);
        void onTextDone(WindowBase* sender);
    };
}

#endif
