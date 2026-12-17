#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <set>
#include <string>

#include <components/sdlutil/events.hpp>
#include <components/settings/settings.hpp>

namespace MWInput
{
    class BindingsManager;
    class MouseManager;
    class TouchManager;

    class ControllerManager : public SDLUtil::ControllerListener
    {
    public:
        ControllerManager(BindingsManager* bindingsManager, MouseManager* mouseManager, SDL_Window* window,
            const std::filesystem::path& userControllerBindingsFile,
            const std::filesystem::path& controllerBindingsFile);

        ~ControllerManager() override = default;

        void update(float dt);

        void buttonPressed(std::int32_t deviceID, const SDL_GamepadButtonEvent& arg) override;
        void buttonReleased(std::int32_t deviceID, const SDL_GamepadButtonEvent& arg) override;
        void axisMoved(std::int32_t deviceID, const SDL_GamepadAxisEvent& arg) override;
        void controllerAdded(std::int32_t deviceID, const SDL_GamepadDeviceEvent& arg) override;
        void controllerRemoved(const SDL_GamepadDeviceEvent& arg) override;

        void touchpadMoved(std::int32_t deviceId, const SDLUtil::TouchEvent& arg) override;
        void touchpadPressed(std::int32_t deviceId, const SDLUtil::TouchEvent& arg) override;
        void touchpadReleased(std::int32_t deviceId, const SDLUtil::TouchEvent& arg) override;

        /// The touch controls' tutorial, whose pages A and B turn.
        void setTouchManager(TouchManager* touchManager) { mTouchManager = touchManager; }

        void setJoystickLastUsed(bool enabled) { mJoystickLastUsed = enabled; }
        bool joystickLastUsed() const { return mJoystickLastUsed; }

        void setGuiCursorEnabled(bool enabled) { mGuiCursorEnabled = enabled; }

        void setGamepadGuiCursorEnabled(bool enabled) { mGamepadGuiCursorEnabled = enabled; }
        bool gamepadGuiCursorEnabled() const { return mGamepadGuiCursorEnabled; }

        /// Returns a value from -1 to 1. While a controller menu shows, keys can stand in for the right stick.
        float getAxisValue(SDL_GamepadAxis axis) const;

        /// Tells the controls where the controller's axes stand, once a menu that kept their events is gone
        /// (`BindingsManager::catchUpControllerAxes`); nothing with no controller.
        void catchUpAxes();
        /// While a controller menu shows, a key that stands in for the button counts too.
        bool isButtonPressed(SDL_GamepadButton button) const;

        /// In controller menus mode, the menus only respond to controller buttons. While one shows, this turns a key
        /// into the button it stands for, and sends that to the menu, so the menus still work without a controller,
        /// such as when its battery runs out. Returns true when the key was used.
        bool keyToMenuButton(const SDL_KeyboardEvent& arg);

        /// Records that a key is up again, for isButtonPressed and getAxisValue.
        void keyReleased(const SDL_KeyboardEvent& arg);

        /// Presses a button for the controller menu that shows, and counts it as held until the next frame starts.
        void pressMenuButton(SDL_GamepadButton button);
        /// Forgets the buttons that pressMenuButton held, at the start of a frame.
        void clearPressedMenuButtons() { mPressedMenuButtons.clear(); }

        bool isGyroAvailable() const;
        std::array<float, 3> getGyroValues() const;

        std::string getControllerButtonIcon(std::int32_t button);
        std::string getControllerAxisIcon(std::int32_t axis);

    private:
        TouchManager* mTouchManager = nullptr;
        /// Buttons whose press turned a page of the touch tutorial, so that their release does nothing either.
        std::set<std::int32_t> mTutorialButtons;

        // Return true if GUI consumes input.
        bool gamepadToGuiControl(const SDL_GamepadButtonEvent& arg);
        bool gamepadToGuiControl(const SDL_GamepadAxisEvent& arg);

        void enableGyroSensor();

        /// Whether keys stand in for controller buttons now: a controller menu shows, and it isn't taking typing.
        bool keysStandInForButtons() const;
        bool isKeyHeld(SDL_Scancode key) const { return mHeldKeys.contains(key); }

        std::int32_t getControllerType();

        BindingsManager* mBindingsManager;
        MouseManager* mMouseManager;
        SDL_Window* mWindow;

        bool mGyroAvailable;
        bool mGamepadGuiCursorEnabled;
        bool mGuiCursorEnabled;
        bool mJoystickLastUsed;
        bool mGamepadMousePressed;
        bool mLeftTriggerGuiPressed;
        bool mRightTriggerGuiPressed;

        // The keys that are down. They come from the key events, rather than from SDL's keyboard state, so keys sent
        // as events, such as by the automation harness, count too.
        std::set<SDL_Scancode> mHeldKeys;
        // The buttons pressMenuButton pressed in this frame.
        std::set<SDL_GamepadButton> mPressedMenuButtons;
    };
}
