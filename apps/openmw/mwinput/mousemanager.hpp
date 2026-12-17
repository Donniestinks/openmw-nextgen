#pragma once

#include <cstdint>
#include <optional>

#include <MyGUI_Types.h>
#include <osg/Vec2f>

#include <apps/openmw/mwbase/inputmanager.hpp>
#include <components/sdlutil/events.hpp>
#include <components/settings/settings.hpp>

namespace SDLUtil
{
    class InputWrapper;
}

namespace MWRender
{
    class Renderer;
}

namespace MWInput
{
    class BindingsManager;

    class MouseManager : public SDLUtil::MouseListener
    {
    public:
        /// `renderer` places the frame in the window, which a point of the pointer is mapped through.
        MouseManager(
            BindingsManager* bindingsManager, SDLUtil::InputWrapper* inputWrapper, const MWRender::Renderer& renderer);

        ~MouseManager() override = default;

        void updateCursorMode();
        /// **Takes the mouse's motion since the last input update as this frame's**, `getMouseMoveX` and
        /// `getMouseMoveY`, on every update: SDL sums every motion until it is read, and one read only while controls
        /// were on gave the motion over a loading screen, a movie or a blocking message box as one frame's at their
        /// end.
        void takeFrameMotion();
        void update(float dt);

        void setCursorMode(MWBase::CursorMode mode) { mCursorMode = mode; }
        MWBase::CursorMode getCursorMode() const { return mCursorMode; }
        /// In the interface's units, as MyGUI lays out.
        void setCursorPosition(const osg::Vec2f& position);
        osg::Vec2f getCursorPosition() const { return cursorInInterface(); }

        void mouseMoved(const SDLUtil::MouseMotionEvent& arg) override;
        void mousePressed(const SDL_MouseButtonEvent& arg, Uint8 id) override;
        void mouseReleased(const SDL_MouseButtonEvent& arg, Uint8 id) override;
        void mouseWheelMoved(const SDL_MouseWheelEvent& arg) override;

        bool injectMouseButtonPress(Uint8 button);
        bool injectMouseButtonRelease(Uint8 button);

        /// By `xMove` and `yMove` in the interface's units.
        /// Whether the mouse works a controller menu now: controller menus mode is on and one of its menus shows.
        bool usesControllerMenus() const;
        /// Whether the controller menus show the mouse pointer: only for a while after the mouse was used in them.
        bool menuPointerShown() const;
        void injectMouseMove(float xMove, float yMove, float mouseWheelMove);
        void warpMouse();
        void warpMouseToWidget(MyGUI::Widget* widget);

        void setMouseLookEnabled(bool enabled) { mMouseLookEnabled = enabled; }
        void setGuiCursorEnabled(bool enabled) { mGuiCursorEnabled = enabled; }

        float getMouseMoveX() const { return mMouseMoveX; }
        float getMouseMoveY() const { return mMouseMoveY; }

    private:
        // A left press in controller menus on a target that takes a hold, such as an item in the inventory. It waits
        // to see whether it becomes a hold before it clicks, since a click acts at once, such as equipping the
        // selected item, and the hold could no longer start. Positions are in window points.
        struct HeldPress
        {
            std::uint32_t mDownTime = 0;
            osg::Vec2f mStart;
            float mFarthest = 0.f;
            bool mHolding = false;
        };

        /// The pointer in window points.
        osg::Vec2f cursorInWindow() const;
        /// The pointer on the screen, from 0 to 1 with (0, 0) the top left corner.
        osg::Vec2f cursorOnScreen() const;
        float pointsPerMm() const;
        void updateHeldPress();

        /// The cursor in the interface's units, which the scale of the moment divides it into.
        osg::Vec2f cursorInInterface() const;
        MyGUI::IntPoint cursorPoint() const;

        /// `position`, in the interface's units, held inside the view and kept in the frame's.
        void placeCursor(osg::Vec2f position);

        BindingsManager* mBindingsManager;
        SDLUtil::InputWrapper* mInputWrapper;
        const MWRender::Renderer& mRenderer;
        std::optional<HeldPress> mHeldPress;

        /// **In the frame's pixels, which no scale moves**: a cursor kept in the interface's units
        /// would point at another widget after the interface is laid out at another scale, until
        /// the mouse moved.
        osg::Vec2f mGuiCursor;
        std::int32_t mMouseWheel;
        bool mMouseLookEnabled;
        bool mGuiCursorEnabled;
        MWBase::CursorMode mCursorMode;

        /// Where the last warp put the cursor, in the frame's pixels, or nothing since.
        std::optional<osg::Vec2f> mLastWarp;

        float mMouseMoveX;
        float mMouseMoveY;

        // How long ago the mouse was moved, clicked or turned in the controller menus, in seconds, or none since they
        // opened.
        std::optional<float> mMenuMouseIdle;
        void menuMouseUsed();
    };
}
