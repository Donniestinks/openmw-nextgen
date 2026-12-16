#include "input.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>

#include <components/misc/strings/lower.hpp>

namespace MWAutomation
{
    namespace
    {
        void push(SDL_Event& event)
        {
            if (!SDL_PushEvent(&event))
                throw std::runtime_error(std::string("SDL_PushEvent failed: ") + SDL_GetError());
        }
    }

    InputInjector::InputInjector(SDL_Window* window)
        : mWindow(window)
    {
    }

    SDL_Scancode InputInjector::parseKey(std::string_view name)
    {
        const std::string text(name);
        const SDL_Scancode scancode = SDL_GetScancodeFromName(text.c_str());
        if (scancode == SDL_SCANCODE_UNKNOWN)
            throw std::runtime_error("unknown key '" + text + "'. Use SDL key names such as Escape, Return or A.");
        return scancode;
    }

    std::uint8_t InputInjector::parseMouseButton(std::string_view name)
    {
        const std::string lower = Misc::StringUtils::lowerCase(name);
        if (lower.empty() || lower == "left")
            return SDL_BUTTON_LEFT;
        if (lower == "middle")
            return SDL_BUTTON_MIDDLE;
        if (lower == "right")
            return SDL_BUTTON_RIGHT;
        if (lower == "x1")
            return SDL_BUTTON_X1;
        if (lower == "x2")
            return SDL_BUTTON_X2;
        throw std::runtime_error("unknown mouse button '" + std::string(name) + "'");
    }

    void InputInjector::key(SDL_Scancode scancode, bool pressed, SDL_Keymod modifiers)
    {
        SDL_Event event{};
        event.key.type = pressed ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
        event.key.timestamp = SDL_GetTicksNS();
        event.key.windowID = SDL_GetWindowID(mWindow);
        event.key.down = pressed;
        event.key.repeat = 0;
        event.key.scancode = scancode;
        event.key.key = SDL_GetKeyFromScancode(scancode, modifiers, false);
        event.key.mod = static_cast<Uint16>(modifiers);
        push(event);
    }

    void InputInjector::text(std::string_view utf8)
    {
        // SDL3's text event points at its text rather than holding it, so the injector keeps the last few texts it
        // sent alive until the game has read them, a frame or two later.
        constexpr std::size_t keptTexts = 16;
        mTexts.emplace_back(utf8);
        if (mTexts.size() > keptTexts)
            mTexts.pop_front();
        SDL_Event event{};
        event.text.type = SDL_EVENT_TEXT_INPUT;
        event.text.timestamp = SDL_GetTicksNS();
        event.text.windowID = SDL_GetWindowID(mWindow);
        event.text.text = mTexts.back().c_str();
        push(event);
    }

    void InputInjector::mouseMove(std::int32_t x, std::int32_t y)
    {
        SDL_Event event{};
        event.motion.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.timestamp = SDL_GetTicksNS();
        event.motion.windowID = SDL_GetWindowID(mWindow);
        event.motion.which = 0;
        event.motion.state = mMouseButtons;
        event.motion.x = static_cast<float>(x);
        event.motion.y = static_cast<float>(y);
        event.motion.xrel = static_cast<float>(x - mMouseX);
        event.motion.yrel = static_cast<float>(y - mMouseY);
        mMouseX = x;
        mMouseY = y;
        push(event);
    }

    void InputInjector::mouseButton(std::uint8_t button, bool pressed)
    {
        if (pressed)
            mMouseButtons |= SDL_BUTTON_MASK(button);
        else
            mMouseButtons &= ~SDL_BUTTON_MASK(button);

        SDL_Event event{};
        event.button.type = pressed ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        event.button.timestamp = SDL_GetTicksNS();
        event.button.windowID = SDL_GetWindowID(mWindow);
        event.button.which = 0;
        event.button.button = button;
        event.button.down = pressed;
        event.button.clicks = 1;
        event.button.x = static_cast<float>(mMouseX);
        event.button.y = static_cast<float>(mMouseY);
        push(event);
    }

    void InputInjector::mouseWheel(float x, float y)
    {
        SDL_Event event{};
        event.wheel.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.timestamp = SDL_GetTicksNS();
        event.wheel.windowID = SDL_GetWindowID(mWindow);
        event.wheel.which = 0;
        event.wheel.x = x;
        event.wheel.y = y;
        event.wheel.integer_x = static_cast<Sint32>(x);
        event.wheel.integer_y = static_cast<Sint32>(y);
        event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
        event.wheel.mouse_x = static_cast<float>(mMouseX);
        event.wheel.mouse_y = static_cast<float>(mMouseY);
        push(event);
    }

    void InputInjector::finger(std::uint32_t type, std::int64_t id, float x, float y)
    {
        std::int32_t width = 0;
        std::int32_t height = 0;
        SDL_GetWindowSize(mWindow, &width, &height);
        const float fx = x / static_cast<float>(std::max(1, width));
        const float fy = y / static_cast<float>(std::max(1, height));
        const std::size_t slot = static_cast<std::size_t>(std::clamp<std::int64_t>(id, 0, 9));

        SDL_Event event{};
        event.tfinger.type = static_cast<SDL_EventType>(type);
        event.tfinger.timestamp = SDL_GetTicksNS();
        // Any touch device ID other than the mouse's own stands for the screen.
        event.tfinger.touchID = 1;
        event.tfinger.fingerID = static_cast<std::size_t>(id);
        event.tfinger.x = fx;
        event.tfinger.y = fy;
        event.tfinger.dx = type == SDL_EVENT_FINGER_DOWN ? 0.0f : fx - mFingerX[slot];
        event.tfinger.dy = type == SDL_EVENT_FINGER_DOWN ? 0.0f : fy - mFingerY[slot];
        event.tfinger.pressure = type == SDL_EVENT_FINGER_UP ? 0.0f : 1.0f;
        event.tfinger.windowID = SDL_GetWindowID(mWindow);
        mFingerX[slot] = fx;
        mFingerY[slot] = fy;
        push(event);
    }
}
