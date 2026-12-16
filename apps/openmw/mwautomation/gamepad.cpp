#include "gamepad.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>

#include <SDL3/SDL_error.h>
#include <SDL3/SDL_events.h>
#include <SDL3/SDL_hints.h>
#include <SDL3/SDL_version.h>

#include <components/debug/debuglog.hpp>

namespace MWAutomation
{
    namespace
    {
        // The buttons and axes the device reports, in SDL's order. SDL builds a gamepad mapping for a virtual
        // joystick from the masks below, matching joystick button N to the Nth set bit, so with these masks
        // joystick button N is gamepad button N.
        constexpr std::int32_t sNumButtons = SDL_GAMEPAD_BUTTON_DPAD_RIGHT + 1;
        constexpr std::int32_t sNumAxes = SDL_GAMEPAD_AXIS_COUNT;
    }

    VirtualGamepad::VirtualGamepad()
    {
        // Without this, SDL drops joystick events while the game window doesn't have focus.
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    }

    VirtualGamepad::~VirtualGamepad()
    {
        disconnect();
    }

    void VirtualGamepad::connect()
    {
        if (isConnected())
            return;
#if SDL_VERSION_ATLEAST(2, 24, 0)
        SDL_VirtualJoystickDesc desc{};
        desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
        desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        desc.naxes = sNumAxes;
        desc.nbuttons = sNumButtons;
        desc.button_mask = (1u << sNumButtons) - 1;
        desc.axis_mask = (1u << sNumAxes) - 1;
        desc.name = "OpenMW automation gamepad";

        const std::int32_t deviceIndex = static_cast<std::int32_t>(SDL_AttachVirtualJoystick(&desc));
        if (deviceIndex < 0)
            throw std::runtime_error(std::string("SDL_AttachVirtualJoystick failed: ") + SDL_GetError());
        mJoystick = SDL_OpenJoystick(static_cast<std::uint32_t>(deviceIndex));
        if (mJoystick == nullptr)
        {
            SDL_DetachVirtualJoystick(static_cast<std::uint32_t>(deviceIndex));
            throw std::runtime_error(std::string("SDL_OpenJoystick failed: ") + SDL_GetError());
        }
        mInstanceId = static_cast<std::int32_t>(SDL_GetJoystickID(mJoystick));
        // Triggers rest at their minimum, which is -32768 for a raw joystick axis.
        SDL_SetJoystickVirtualAxis(mJoystick, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        SDL_SetJoystickVirtualAxis(mJoystick, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, SDL_JOYSTICK_AXIS_MIN);
        Log(Debug::Info) << "Connected the automation virtual gamepad";
#else
        throw std::runtime_error("virtual gamepads need SDL 2.24 or later");
#endif
    }

    void VirtualGamepad::disconnect()
    {
        if (!isConnected())
            return;
        SDL_CloseJoystick(mJoystick);
        mJoystick = nullptr;
        for (std::int32_t i = 0; i < SDL_NumJoysticks(); ++i)
        {
            if (SDL_JoystickGetDeviceInstanceID(i) == mInstanceId)
            {
                SDL_DetachVirtualJoystick(static_cast<std::uint32_t>(i));
                break;
            }
        }
        mInstanceId = -1;
    }

    SDL_GamepadButton VirtualGamepad::parseButton(std::string_view name)
    {
        const std::string text(name);
        const SDL_GamepadButton button = SDL_GetGamepadButtonFromString(text.c_str());
        if (button == SDL_GAMEPAD_BUTTON_INVALID || button >= sNumButtons)
            throw std::runtime_error("unknown gamepad button '" + text
                + "'. Use a, b, x, y, back, guide, start, leftstick, rightstick, leftshoulder, rightshoulder, "
                  "dpup, dpdown, dpleft or dpright.");
        return button;
    }

    SDL_GamepadAxis VirtualGamepad::parseAxis(std::string_view name)
    {
        const std::string text(name);
        const SDL_GamepadAxis axis = SDL_GetGamepadAxisFromString(text.c_str());
        if (axis == SDL_GAMEPAD_AXIS_INVALID)
            throw std::runtime_error(
                "unknown gamepad axis '" + text + "'. Use leftx, lefty, rightx, righty, lefttrigger or righttrigger.");
        return axis;
    }

    void VirtualGamepad::setButton(SDL_GamepadButton button, bool pressed)
    {
        connect();
        SDL_SetJoystickVirtualButton(mJoystick, button, pressed ? true : false);
    }

    void VirtualGamepad::setAxis(SDL_GamepadAxis axis, float value)
    {
        connect();
        Sint16 raw;
        if (axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
        {
            // A gamepad trigger reads 0 to 32767, made from the full raw axis range.
            const float clamped = std::clamp(value, 0.f, 1.f);
            raw = static_cast<Sint16>(
                SDL_JOYSTICK_AXIS_MIN + clamped * (SDL_JOYSTICK_AXIS_MAX - SDL_JOYSTICK_AXIS_MIN));
        }
        else
            raw = static_cast<Sint16>(std::clamp(value, -1.f, 1.f) * SDL_JOYSTICK_AXIS_MAX);
        SDL_SetJoystickVirtualAxis(mJoystick, axis, raw);
    }
}
