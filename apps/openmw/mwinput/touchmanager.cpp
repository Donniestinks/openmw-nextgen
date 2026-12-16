#include "touchmanager.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <set>
#include <string>

#include <MyGUI_InputManager.h>
#include <MyGUI_LayerManager.h>
#include <MyGUI_ScrollBar.h>
#include <MyGUI_ScrollView.h>
#include <SDL3/SDL_gamepad.h>
#include <SDL3/SDL_timer.h>
#include <SDL3/SDL_video.h>
#include <osg/Math>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/inputmanager.hpp>
#include <apps/openmw/mwbase/statemanager.hpp>
#include <apps/openmw/mwbase/windowmanager.hpp>
#include <apps/openmw/mwbase/world.hpp>
#include <apps/openmw/mwgui/controllerscreen.hpp>
#include <apps/openmw/mwgui/mapwindow.hpp>
#include <apps/openmw/mwgui/mode.hpp>
#include <apps/openmw/mwgui/touchoverlay.hpp>
#include <apps/openmw/mwgui/touchtrace.hpp>
#include <apps/openmw/mwmechanics/actorutil.hpp>
#include <apps/openmw/mwmechanics/creaturestats.hpp>
#include <apps/openmw/mwmechanics/drawstate.hpp>
#include <apps/openmw/mwstate/character.hpp>
#include <apps/openmw/mwworld/class.hpp>
#include <apps/openmw/mwworld/datetimemanager.hpp>
#include <apps/openmw/mwworld/player.hpp>
#include <components/debug/debuglog.hpp>
#include <components/files/conversion.hpp>
#include <components/settings/values.hpp>

#include "actions.hpp"
#include "bindingsmanager.hpp"
#include "mousemanager.hpp"
#include "touchgestures.hpp"
#include "touchtutorial.hpp"

namespace MWInput
{
    namespace
    {
        // The gestures' distances and times are in touchgestures.hpp. These are starting values too, to tune on a
        // phone.
        using namespace TouchGestures;

        // The right thumb starts charging the attack when it stays still this long in attack mode.
        constexpr Uint32 sChargeDelay = 180;
        // On the map, two fingers that touch down this close together in time are a pinch, which zooms.
        constexpr Uint32 sPinchWindow = 150;
        // How long the quickload corner is held.
        constexpr Uint32 sQuickLoadTime = 1000;
        // The mode picker's items.
        constexpr float sPickerItemWidthMm = 16.f;
        constexpr float sPickerItemHeightMm = 9.f;
        // The quick keys radial: the press slots' ring, the hold slots' ring, and each slot's icon.
        constexpr float sRadialInnerMm = 16.f;
        constexpr float sRadialOuterMm = 30.f;
        constexpr float sRadialIconMm = 10.f;
        // How many frames a tap holds the attack, so the game sees it.
        constexpr std::int32_t sUseFrames = 3;
        // How far in from a side edge the tutorial draws the edge swipes' bands, wider than they are so they show.
        constexpr float sTutorialEdgeMm = 8.f;

        std::int64_t secondsNow()
        {
            return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
                .count();
        }

        // The current character's folder of saves, or nothing for a new game's character, which has none yet.
        std::string currentCharacterFolder()
        {
            const MWState::Character* character = MWBase::Environment::get().getStateManager()->getCurrentCharacter();
            return character != nullptr ? Files::pathToUnicodeString(character->getPath().filename()) : std::string();
        }

        float distance(const MyGUI::FloatPoint& a, const MyGUI::FloatPoint& b)
        {
            return std::hypot(a.left - b.left, a.top - b.top);
        }

        bool contains(const MyGUI::IntCoord& box, const MyGUI::FloatPoint& point, float margin)
        {
            return point.left >= static_cast<float>(box.left) - margin
                && point.left <= static_cast<float>(box.right()) + margin
                && point.top >= static_cast<float>(box.top) - margin
                && point.top <= static_cast<float>(box.bottom()) + margin;
        }

        // The page that scrolls under a point in GUI units, such as the script settings, or none. A scroll bar is
        // dragged on its own, so there is no page under it.
        MyGUI::ScrollView* scrollViewAt(const MyGUI::IntPoint& point)
        {
            MyGUI::Widget* widget = MyGUI::LayerManager::getInstance().getWidgetFromPoint(point.left, point.top);
            for (; widget != nullptr; widget = widget->getParent())
            {
                if (widget->isType<MyGUI::ScrollBar>())
                    return nullptr;
                if (MyGUI::ScrollView* view = widget->castType<MyGUI::ScrollView>(false))
                    return view;
            }
            return nullptr;
        }
    }

    TouchManager::TouchManager(BindingsManager* bindingsManager, MouseManager* mouseManager, SDL_Window* window,
        const std::filesystem::path& tutorialFile)
        : mBindingsManager(bindingsManager)
        , mMouseManager(mouseManager)
        , mWindow(window)
        , mOverlay(std::make_unique<MWGui::TouchOverlay>())
        , mTrace(std::make_unique<MWGui::TouchTrace>())
        , mTutorialFile(tutorialFile)
    {
    }

    TouchManager::~TouchManager() = default;

    TouchManager::Finger* TouchManager::find(SDL_FingerID id)
    {
        for (Finger& finger : mFingers)
            if (finger.mId == id)
                return &finger;
        return nullptr;
    }

    MyGUI::IntSize TouchManager::screenSize() const
    {
        std::int32_t width = 0;
        std::int32_t height = 0;
        SDL_GetWindowSizeInPixels(mWindow, &width, &height);
        return { std::max(1, width), std::max(1, height) };
    }

    MyGUI::FloatPoint TouchManager::toPixels(const SDL_TouchFingerEvent& arg) const
    {
        const MyGUI::IntSize size = screenSize();
        return { arg.x * static_cast<float>(size.width), arg.y * static_cast<float>(size.height) };
    }

    float TouchManager::pixelsPerMm() const
    {
        // SDL3 gives a display's scale rather than its DPI: 1 is the platform's 96 points an inch.
        const SDL_DisplayID display = SDL_GetDisplayForWindow(mWindow);
        const float dpi = display == 0 ? 0.f : 96.f * SDL_GetDisplayContentScale(display);
        std::int32_t windowWidth = 0;
        SDL_GetWindowSize(mWindow, &windowWidth, nullptr);
        return TouchGestures::pixelsPerMm(dpi, screenSize().width, windowWidth);
    }

    MyGUI::FloatPoint TouchManager::toTrace(const SDL_TouchFingerEvent& arg) const
    {
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        const MyGUI::FloatPoint pixels = toPixels(arg);
        return { pixels.left / scale, pixels.top / scale };
    }

    bool TouchManager::isTap(const Finger& finger, Uint32 upTime) const
    {
        return TouchGestures::isTap(finger.mDownTime, upTime, finger.mFarthest, pixelsPerMm());
    }

    bool TouchManager::inGame() const
    {
        const MWBase::Environment& env = MWBase::Environment::get();
        return env.getStateManager()->getState() == MWBase::StateManager::State_Running
            && !env.getWindowManager()->isGuiMode() && !env.getInputManager()->controlsDisabled();
    }

    std::int32_t TouchManager::currentMode() const
    {
        return mJumpMode ? Mode_Jump : drawnMode();
    }

    std::int32_t TouchManager::drawnMode() const
    {
        const MWWorld::Ptr player = MWMechanics::getPlayer();
        switch (player.getClass().getCreatureStats(player).getDrawState())
        {
            case MWMechanics::DrawState::Weapon:
                return Mode_Attack;
            case MWMechanics::DrawState::Spell:
                return Mode_Magic;
            default:
                return Mode_Use;
        }
    }

    TouchManager::Role TouchManager::roleForGame(const MyGUI::FloatPoint& point) const
    {
        switch (zoneAt(point, screenSize(), pixelsPerMm()))
        {
            case Zone::QuickSave:
                return Role::QuickSave;
            case Zone::QuickLoad:
                return Role::QuickLoad;
            case Zone::Sneak:
                return Role::Sneak;
            case Zone::Move:
                return Role::Move;
            default:
                return Role::Look;
        }
    }

    std::int32_t TouchManager::edgeAt(const MyGUI::FloatPoint& point) const
    {
        return TouchGestures::edgeAt(point, screenSize(), pixelsPerMm());
    }

    void TouchManager::fingerPressed(const SDL_TouchFingerEvent& arg)
    {
        if (Settings::input().mShowTouches)
            mTrace->press(
                static_cast<std::int64_t>(arg.fingerID), toTrace(arg), static_cast<std::uint32_t>(arg.timestamp));
        MWBase::Environment::get().getInputManager()->resetIdleTime();
        Finger finger;
        finger.mId = arg.fingerID;
        finger.mStart = finger.mPosition = toPixels(arg);
        finger.mDownTime = static_cast<Uint32>(arg.timestamp);

        if (mTutorialPage != TutorialPage::None)
        {
            finger.mRole = Role::Tutorial;
            mFingers.push_back(finger);
            return;
        }

        if (MWBase::Environment::get().getWindowManager()->isGuiMode())
        {
            finger.mRole = Role::Menu;
            menuPointer(finger.mPosition);
            const MyGUI::IntPoint gui = toGui(finger.mPosition);
            finger.mMouse
                = !mMouseManager->usesControllerMenus() || !MWGui::ControllerUi::pointerTargetAt(gui.left, gui.top);
            // A slider is dragged sideways, so a finger on one never switches tabs.
            MyGUI::Widget* widget = MyGUI::InputManager::getInstance().getMouseFocusWidget();
            for (; widget != nullptr && !finger.mOnSlider; widget = widget->getParent())
                finger.mOnSlider = widget->isType<MyGUI::ScrollBar>();
        }
        else if (!inGame())
            finger.mRole = Role::Ignored;
        else if (mRadialOpen)
            finger.mRole = Role::Radial;
        else if (mPickerOpen)
            finger.mRole = Role::Ignored;
        else
        {
            finger.mRole = roleForGame(finger.mPosition);
            // One thumb per half of the screen. Another finger on the same half waits for the first to lift.
            for (const Finger& other : mFingers)
            {
                const Role otherRole = other.mRole == Role::Edge ? other.mFallback : other.mRole;
                if ((finger.mRole == Role::Move || finger.mRole == Role::Look) && otherRole == finger.mRole)
                    finger.mRole = Role::Ignored;
            }
        }

        // Either thumb can go down by its edge and swipe in. Until it does, it waits to see.
        finger.mEdge = edgeAt(finger.mPosition);
        if (finger.mEdge != 0
            && (finger.mRole == Role::Menu || finger.mRole == Role::Move || finger.mRole == Role::Look))
        {
            finger.mFallback = finger.mRole;
            finger.mRole = Role::Edge;
        }

        // The left thumb going down again stops auto-run, and then moves as usual.
        if (mAutoRun && (finger.mRole == Role::Move || (finger.mRole == Role::Edge && finger.mFallback == Role::Move)))
            stopMovement();

        if (finger.mRole == Role::QuickLoad)
            mOverlay->showProgress("#{Interface:TouchQuickLoad}", 0.f);

        mFingers.push_back(finger);
        startPinch(mFingers.back());
    }

    void TouchManager::updateEdge(Finger& finger)
    {
        switch (edgeSwipe(finger.mStart, finger.mPosition, finger.mEdge, finger.mFarthest, pixelsPerMm()))
        {
            case EdgeSwipe::Undecided:
                return;
            case EdgeSwipe::NotASwipe:
                finger.mRole = finger.mFallback;
                return;
            case EdgeSwipe::SwipedIn:
                break;
        }

        if (MWBase::Environment::get().getWindowManager()->isGuiMode())
        {
            finger.mRole = Role::Ignored;
            menuBack();
        }
        else if (!inGame())
            finger.mRole = Role::Ignored;
        else if (finger.mEdge < 0)
        {
            finger.mRole = Role::Ignored;
            queueAction(A_Inventory);
        }
        else
        {
            finger.mRole = Role::Select;
            openPicker(finger);
        }
    }

    bool TouchManager::startPinch(Finger& finger)
    {
        if (finger.mRole != Role::Menu)
            return false;
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        if (dynamic_cast<MWGui::MapWindow*>(winMgr->getActiveControllerWindow()) == nullptr)
            return false;
        const float slop = sSlopMm * pixelsPerMm();
        for (Finger& other : mFingers)
        {
            if (&other == &finger || finger.mDownTime - other.mDownTime > sPinchWindow)
                continue;
            const bool fresh
                = other.mRole == Role::Menu && other.mScrolled == 0 && !other.mPressed && other.mFarthest < slop;
            if (!fresh)
                continue;
            finger.mRole = Role::Pinch;
            other.mRole = Role::Pinch;
            mPinchZoomedAt = distance(finger.mStart, other.mStart);
            mTwoFingers = TwoFingers::Undecided;
            mFloorsDragged = 0;
            return true;
        }
        return false;
    }

    void TouchManager::fingerMoved(const SDL_TouchFingerEvent& arg)
    {
        if (Settings::input().mShowTouches)
            mTrace->move(
                static_cast<std::int64_t>(arg.fingerID), toTrace(arg), static_cast<std::uint32_t>(arg.timestamp));
        Finger* finger = find(arg.fingerID);
        if (finger == nullptr)
            return;
        MWBase::Environment::get().getInputManager()->resetIdleTime();
        const MyGUI::FloatPoint position = toPixels(arg);
        const MyGUI::FloatPoint delta(position.left - finger->mPosition.left, position.top - finger->mPosition.top);
        finger->mPosition = position;
        finger->mFarthest = std::max(finger->mFarthest, distance(finger->mStart, position));
        const float slop = sSlopMm * pixelsPerMm();

        // An edge finger that turns out not to swipe in carries on as its fallback from here.
        if (finger->mRole == Role::Edge)
            updateEdge(*finger);

        switch (finger->mRole)
        {
            case Role::Look:
                if (inGame())
                    look(*finger, MyGUI::FloatPoint(position.left - delta.left, position.top - delta.top));
                break;
            case Role::Move:
                if (inGame())
                    setMovement(*finger);
                break;
            case Role::Select:
                updatePicker(*finger);
                break;
            case Role::Pinch:
                updatePinch();
                break;
            case Role::Menu:
                if (finger->mHeldRow)
                    MWGui::ControllerUi::pointerHoldMove(arg.x, arg.y);
                if (finger->mHeld || finger->mFarthest < slop)
                    break;
                if (!finger->mDecided)
                {
                    finger->mDecided = true;
                    const bool sideways
                        = std::abs(position.left - finger->mStart.left) > std::abs(position.top - finger->mStart.top);
                    const MyGUI::IntPoint start = toGui(finger->mStart);
                    finger->mSliding = sideways && mMouseManager->usesControllerMenus()
                        && MWGui::ControllerUi::pointerSlideStart(start.left, start.top);
                    finger->mTabSwipe = sideways && !finger->mSliding && canSwipeTabs(*finger);
                    finger->mDraggingPage = !sideways && finger->mMouse
                        && MWBase::Environment::get().getWindowManager()->isSettingsWindowVisible()
                        && scrollViewAt(start) != nullptr;
                }
                if (finger->mSliding)
                {
                    const MyGUI::IntPoint now = toGui(position);
                    MWGui::ControllerUi::pointerSlide(
                        now.left, now.top, (position.left - finger->mStart.left) / pixelsPerMm());
                }
                else if (finger->mDraggingPage)
                    menuDragPage(*finger, MyGUI::FloatPoint(position.left - delta.left, position.top - delta.top));
                else if (finger->mTabSwipe)
                    menuSwipeTabs(*finger);
                else if (!finger->mMouse)
                    menuScroll(*finger);
                else
                {
                    const MyGUI::IntPoint start = toGui(finger->mStart);
                    const MyGUI::IntPoint now = toGui(position);
                    if (!finger->mPressed)
                    {
                        MyGUI::InputManager::getInstance().injectMouseMove(start.left, start.top, 0);
                        MyGUI::InputManager::getInstance().injectMousePress(
                            start.left, start.top, MyGUI::MouseButton::Left);
                        finger->mPressed = true;
                    }
                    MyGUI::InputManager::getInstance().injectMouseMove(now.left, now.top, 0);
                }
                break;
            default:
                break;
        }
    }

    void TouchManager::fingerReleased(const SDL_TouchFingerEvent& arg)
    {
        if (Settings::input().mShowTouches)
            mTrace->release(
                static_cast<std::int64_t>(arg.fingerID), toTrace(arg), static_cast<std::uint32_t>(arg.timestamp));
        Finger* found = find(arg.fingerID);
        if (found == nullptr)
            return;
        Finger finger = *found;
        mFingers.erase(mFingers.begin() + (found - mFingers.data()));
        MWBase::Environment::get().getInputManager()->resetIdleTime();

        // An edge finger that lifts without swiping in, such as a tap, does what its fallback would have.
        if (finger.mRole == Role::Edge)
            finger.mRole = finger.mFallback;

        const bool tap = isTap(finger, static_cast<Uint32>(arg.timestamp));
        // A tap skips a video that can be skipped, such as the logos at startup, as A does on a gamepad.
        if (tap && MWBase::Environment::get().getWindowManager()->skipVideo())
            return;
        const bool still = finger.mFarthest < sSlopMm * pixelsPerMm();
        switch (finger.mRole)
        {
            case Role::Look:
                if (finger.mHolding)
                    pressUse(false);
                else if (tap && inGame())
                    act();
                break;
            case Role::Move:
                stopMovement();
                // A flick up turns on auto-run, so the player doesn't have to hold the thumb up to run forward.
                if (inGame()
                    && isFlickUp(finger.mStart, toPixels(arg), finger.mDownTime,
                        static_cast<std::uint32_t>(arg.timestamp), pixelsPerMm()))
                    startAutoRun();
                break;
            case Role::Select:
                closePicker(true);
                break;
            case Role::QuickSave:
                if (still && inGame())
                    queueAction(A_QuickSave);
                break;
            case Role::QuickLoad:
                mOverlay->hide();
                break;
            case Role::Sneak:
                if (still && inGame())
                    queueAction(A_Sneak);
                break;
            case Role::Radial:
                if (still)
                    tapRadial(finger.mPosition);
                break;
            case Role::Tutorial:
                if (still)
                    nextTutorialPage();
                break;
            case Role::Menu:
                if (finger.mHeldRow)
                    MWGui::ControllerUi::pointerHoldEnd(arg.x, arg.y);
                if (finger.mHeld)
                    break;
                if (finger.mSliding)
                    MWGui::ControllerUi::pointerSlideEnd();
                else if (finger.mPressed)
                {
                    const MyGUI::IntPoint at = toGui(finger.mPosition);
                    MyGUI::InputManager::getInstance().injectMouseRelease(at.left, at.top, MyGUI::MouseButton::Left);
                }
                else if (tap || (still && finger.mScrolled == 0))
                    menuTap(finger.mPosition);
                break;
            default:
                break;
        }
    }

    void TouchManager::updatePinch()
    {
        std::vector<Finger*> pinch;
        for (Finger& finger : mFingers)
            if (finger.mRole == Role::Pinch)
                pinch.push_back(&finger);
        if (pinch.size() != 2)
            return;

        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        auto* map
            = winMgr->isGuiMode() ? dynamic_cast<MWGui::MapWindow*>(winMgr->getActiveControllerWindow()) : nullptr;

        // On an indoor map with floors to see, the fingers can drag up or down together instead, which moves the map
        // a floor at a time. Until the fingers show which they do, the map waits. Elsewhere they only pinch.
        if (mTwoFingers == TwoFingers::Undecided)
        {
            mTwoFingers = map != nullptr && map->hasMap3DFloors()
                ? twoFingers(
                      pinch[0]->mStart, pinch[0]->mPosition, pinch[1]->mStart, pinch[1]->mPosition, pixelsPerMm())
                : TwoFingers::Pinch;
            if (mTwoFingers == TwoFingers::Undecided)
                return;
        }
        if (mTwoFingers == TwoFingers::Drag)
        {
            const float startY = (pinch[0]->mStart.top + pinch[1]->mStart.top) / 2;
            const float nowY = (pinch[0]->mPosition.top + pinch[1]->mPosition.top) / 2;
            const std::int32_t floors = floorDragSteps(startY, nowY, pixelsPerMm());
            while (map != nullptr && mFloorsDragged != floors)
            {
                const std::int32_t step = floors > mFloorsDragged ? 1 : -1;
                map->stepMap3DFloor(step);
                mFloorsDragged += step;
            }
            return;
        }

        // A pinch zooms the map for as long as the fingers stay down, as on a phone's own maps.
        const float now = distance(pinch[0]->mPosition, pinch[1]->mPosition);
        if (map != nullptr && now > 0 && mPinchZoomedAt > 0)
        {
            const MyGUI::FloatPoint middle((pinch[0]->mPosition.left + pinch[1]->mPosition.left) / 2,
                (pinch[0]->mPosition.top + pinch[1]->mPosition.top) / 2);
            map->zoomAtPoint(now / mPinchZoomedAt, toGui(middle));
        }
        mPinchZoomedAt = now;
    }

    void TouchManager::look(const Finger& finger, const MyGUI::FloatPoint& previous)
    {
        // Past the circle's edge, update() keeps turning instead.
        const Turn turned = lookTurn(finger.mStart, previous, finger.mPosition, pixelsPerMm());
        turn(turned.mYaw, turned.mPitch);
    }

    void TouchManager::keepTurning(const Finger& finger, float dt)
    {
        const float speed = turnSpeed(finger.mStart.left, finger.mPosition.left, pixelsPerMm());
        if (speed == 0)
            return;
        turn(speed * dt, 0.f);
    }

    void TouchManager::turn(float yaw, float pitch)
    {
        MWBase::InputManager* input = MWBase::Environment::get().getInputManager();
        const float sensitivity = Settings::input().mCameraSensitivity;
        const float x = yaw * sensitivity * (Settings::input().mInvertXAxis ? -1 : 1);
        const float y
            = pitch * sensitivity * (Settings::input().mInvertYAxis ? -1 : 1) * Settings::input().mCameraYMultiplier;

        // As the mouse turns the camera: only the player turns, outside of vanity mode.
        float rotation[3] = { -y, 0.f, -x };
        MWBase::World* world = MWBase::Environment::get().getWorld();
        if (!world->vanityRotateCamera(rotation) && input->getControlSwitch("playerlooking"))
        {
            MWWorld::Player& player = world->getPlayer();
            player.yaw(x);
            player.pitch(y);
        }
        else if (!input->getControlSwitch("playerlooking"))
            world->disableDeferredPreviewRotation();
    }

    void TouchManager::act()
    {
        const std::int32_t mode = currentMode();
        if (mode == Mode_Use)
            queueAction(A_Activate);
        else if (mode == Mode_Jump)
            queueAction(A_Jump);
        else
        {
            // Attacking and casting are the Use action, which a tap holds for a few frames.
            pressUse(true);
            mUseFrames = sUseFrames;
        }
    }

    void TouchManager::setMovement(const Finger& finger)
    {
        const Movement moved = movement(finger.mStart, finger.mPosition, pixelsPerMm());
        mBindingsManager->setTouchActionValue(A_MoveForwardBackward, moved.mForwardBackward);
        mBindingsManager->setTouchActionValue(A_MoveLeftRight, moved.mLeftRight);
        mMoving = true;
    }

    void TouchManager::startAutoRun()
    {
        mBindingsManager->setTouchActionValue(A_MoveForwardBackward, 0.f);
        mBindingsManager->setTouchActionValue(A_MoveLeftRight, 0.5f);
        mMoving = true;
        mAutoRun = true;
    }

    void TouchManager::stopMovement()
    {
        mAutoRun = false;
        if (!mMoving)
            return;
        mBindingsManager->clearTouchActionValue(A_MoveForwardBackward);
        mBindingsManager->clearTouchActionValue(A_MoveLeftRight);
        mMoving = false;
    }

    void TouchManager::pressUse(bool pressed)
    {
        if (pressed == mUseHeld)
            return;
        if (pressed)
            mBindingsManager->setTouchActionValue(A_Use, 1.f);
        else
            mBindingsManager->clearTouchActionValue(A_Use);
        mUseHeld = pressed;
        mUseFrames = 0;
    }

    void TouchManager::openPicker(const Finger& finger)
    {
        mPickerOpen = true;
        mPickerCurrent = currentMode();
        mPickerOrigin = finger.mPosition;
        pause(true);

        // Use sits under the thumb, as far as the screen allows the others to fit around it.
        const MyGUI::IntSize size = screenSize();
        const float mm = pixelsPerMm();
        const float width = sPickerItemWidthMm * mm;
        const float height = sPickerItemHeightMm * mm;
        const float across = sPickerAcrossMm * mm;
        const float upDown = sPickerUpDownMm * mm;
        const float margin = 2 * mm;
        const float minX = margin + 2 * across + width / 2;
        const float minY = margin + upDown + height / 2;
        mPickerCentre.left = std::clamp(
            finger.mPosition.left, minX, std::max(minX, static_cast<float>(size.width) - margin - width / 2));
        mPickerCentre.top
            = std::clamp(finger.mPosition.top, minY, std::max(minY, static_cast<float>(size.height) - minY));
        mPickerBoxes.clear();
        for (const auto& offset : sPickerOffsets)
        {
            const float x = mPickerCentre.left + offset[0] * across;
            const float y = mPickerCentre.top + offset[1] * upDown;
            mPickerBoxes.emplace_back(static_cast<std::int32_t>(x - width / 2),
                static_cast<std::int32_t>(y - height / 2), static_cast<std::int32_t>(width),
                static_cast<std::int32_t>(height));
        }

        mPickerHighlight = -1;
        updatePicker(finger);
    }

    void TouchManager::updatePicker(const Finger& finger)
    {
        if (!mPickerOpen || mPickerBoxes.empty())
            return;
        // The picker's items are in the order of the modes.
        static_assert(Mode_Count == sPickerItems);
        const std::int32_t highlight = pickerItem(mPickerOrigin, finger.mPosition, pixelsPerMm());
        if (highlight == mPickerHighlight)
            return;
        mPickerHighlight = highlight;
        static const std::vector<std::string> captions = { "#{Interface:TouchModeUse}", "#{Interface:TouchModeAttack}",
            "#{Interface:TouchQuickKeys}", "#{Interface:TouchModeMagic}", "#{Interface:TouchModeJump}" };
        mOverlay->showModes(mPickerBoxes, captions, mPickerCurrent, mPickerHighlight, screenSize());
    }

    void TouchManager::closePicker(bool commit)
    {
        if (!mPickerOpen)
            return;
        mPickerOpen = false;
        mOverlay->hide();
        const std::int32_t target = mPickerHighlight;
        if (commit && target == Mode_QuickKeys)
        {
            openRadial();
            return;
        }
        pause(false);
        if (!commit || target < 0)
            return;
        mJumpMode = target == Mode_Jump;
        const std::int32_t drawn = drawnMode();
        if (mJumpMode || target == drawn)
            return;
        // Readying the weapon or the spell puts the other away, and readying the one that's out puts it away.
        const bool weapon = target == Mode_Attack || (drawn == Mode_Attack && target == Mode_Use);
        queueAction(weapon ? A_ToggleWeapon : A_ToggleSpell, 2);
    }

    void TouchManager::openRadial()
    {
        mRadialOpen = true;
        pause(true);

        // The slots go in the d-pad's directions around where the thumb went down: the press slots on the inner
        // ring, the hold slots on the outer one. A small screen shrinks the rings to fit.
        const MyGUI::IntSize size = screenSize();
        const float mm = pixelsPerMm();
        const float icon = sRadialIconMm * mm;
        const float label = 4 * mm;
        const float room
            = std::min(static_cast<float>(size.width) / 2.f, static_cast<float>(size.height) / 2.f) - icon / 2 - label;
        const float scale = std::min(1.f, room / (sRadialOuterMm * mm));
        const float inner = sRadialInnerMm * mm * scale;
        const float outer = sRadialOuterMm * mm * scale;
        const float reach = outer + icon / 2;
        const float x = std::clamp(mPickerCentre.left, reach, std::max(reach, static_cast<float>(size.width) - reach));
        const float y
            = std::clamp(mPickerCentre.top, reach, std::max(reach, static_cast<float>(size.height) - reach - label));

        constexpr float directions[4][2] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
        mRadialSlots.clear();
        for (std::int32_t i = 0; i < 8; ++i)
        {
            const float radius = i < 4 ? inner : outer;
            const float cx = x + directions[i % 4][0] * radius;
            const float cy = y + directions[i % 4][1] * radius;
            mRadialSlots.emplace_back(static_cast<std::int32_t>(cx - icon / 2),
                static_cast<std::int32_t>(cy - icon / 2), static_cast<std::int32_t>(icon),
                static_cast<std::int32_t>(icon));
        }
        mRadialCentre
            = MyGUI::IntCoord(static_cast<std::int32_t>(x - icon / 2), static_cast<std::int32_t>(y - icon / 4),
                static_cast<std::int32_t>(icon), static_cast<std::int32_t>(icon / 2));
        mOverlay->showRadial(mRadialSlots, mRadialCentre, size);
    }

    void TouchManager::tapRadial(const MyGUI::FloatPoint& point)
    {
        const float margin = 2 * pixelsPerMm();
        std::int32_t slot = -1;
        for (std::size_t i = 0; i < mRadialSlots.size(); ++i)
            if (contains(mRadialSlots[i], point, margin))
                slot = static_cast<std::int32_t>(i) + 1;
        closeRadial();
        if (slot > 0)
            queueAction(A_QuickKey1 + slot - 1, 2);
    }

    void TouchManager::closeRadial()
    {
        if (!mRadialOpen)
            return;
        mRadialOpen = false;
        mOverlay->hide();
        pause(false);
    }

    MyGUI::IntPoint TouchManager::toGui(const MyGUI::FloatPoint& point) const
    {
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        return { static_cast<std::int32_t>(point.left / scale), static_cast<std::int32_t>(point.top / scale) };
    }

    void TouchManager::menuPointer(const MyGUI::FloatPoint& point)
    {
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        const std::int32_t x = static_cast<std::int32_t>(point.left / scale);
        const std::int32_t y = static_cast<std::int32_t>(point.top / scale);
        MyGUI::InputManager::getInstance().injectMouseMove(x, y, 0);
    }

    void TouchManager::menuTap(const MyGUI::FloatPoint& point)
    {
        menuPointer(point);
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        const std::int32_t x = static_cast<std::int32_t>(point.left / scale);
        const std::int32_t y = static_cast<std::int32_t>(point.top / scale);
        if (mMouseManager->usesControllerMenus())
        {
            if (MWGui::ControllerUi::pointerTapped(x, y))
                return;
            // A tap on the map names the marker under it, rather than clicking.
            auto* map = dynamic_cast<MWGui::MapWindow*>(
                MWBase::Environment::get().getWindowManager()->getActiveControllerWindow());
            if (map != nullptr && map->touchTapped(MyGUI::IntPoint(x, y)))
                return;
            // Tapping the game beside a conversation's panel, such as the speaker above it, ends the conversation.
            if (!MWGui::ControllerUi::pointerOnPanel(x, y) && leaveConversation())
                return;
        }
        MyGUI::InputManager::getInstance().injectMousePress(x, y, MyGUI::MouseButton::Left);
        MyGUI::InputManager::getInstance().injectMouseRelease(x, y, MyGUI::MouseButton::Left);
    }

    void TouchManager::menuScroll(Finger& finger)
    {
        // Dragging up moves the list up, which shows the rows below, as turning the wheel towards the player does.
        const std::int32_t steps = scrollSteps(finger.mStart.top, finger.mPosition.top, pixelsPerMm())
            - static_cast<std::int32_t>(finger.mScrolled);
        if (steps == 0)
            return;
        finger.mScrolled += static_cast<float>(steps);
        if (!mMouseManager->usesControllerMenus())
            return;
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        const std::int32_t x = static_cast<std::int32_t>(finger.mStart.left / scale);
        const std::int32_t y = static_cast<std::int32_t>(finger.mStart.top / scale);
        // The list scrolled is the one where the finger went down. The focus goes to the row under the finger now,
        // so it moves with the rows the finger drags rather than staying where the finger started, or where the last
        // tap was.
        const MyGUI::IntPoint now = toGui(finger.mPosition);
        MWGui::ControllerUi::fingerAt(now.left, now.top);
        MWBase::InputManager* input = MWBase::Environment::get().getInputManager();
        for (std::int32_t i = 0; i < std::abs(steps); ++i)
        {
            const std::int32_t wheel = steps > 0 ? -1 : 1;
            if (!MWGui::ControllerUi::pointerWheel(x, y, wheel))
                input->pressControllerMenuButton(wheel > 0 ? SDL_GAMEPAD_BUTTON_DPAD_UP : SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        }
    }

    void TouchManager::menuDragPage(const Finger& finger, const MyGUI::FloatPoint& previous)
    {
        MyGUI::ScrollView* view = scrollViewAt(toGui(finger.mStart));
        if (view == nullptr)
            return;
        // The page follows the finger, so dragging up shows what is below. The view keeps the page within its ends.
        const std::int32_t moved = toGui(finger.mPosition).top - toGui(previous).top;
        const MyGUI::IntPoint offset = view->getViewOffset();
        view->setViewOffset(MyGUI::IntPoint(offset.left, offset.top + moved));
    }

    bool TouchManager::canSwipeTabs(const Finger& finger) const
    {
        // The map pans when dragged, and its tabs can be tapped instead. The settings are mostly sliders and choices
        // that a finger can miss, so their tabs are only tapped too.
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        return mMouseManager->usesControllerMenus() && !finger.mOnSlider && !winMgr->isSettingsWindowVisible()
            && dynamic_cast<MWGui::MapWindow*>(winMgr->getActiveControllerWindow()) == nullptr;
    }

    void TouchManager::menuSwipeTabs(Finger& finger)
    {
        // Dragging right goes to the tabs on the right. The tab follows the finger, so overshooting is undone by
        // pulling back. On the left half of the screen, the drag switches the big tabs, as the triggers do, and on
        // the right half the screen's own tabs, as the shoulder buttons do.
        const std::int32_t tabs = tabsSwiped(finger.mStart.left, finger.mPosition.left, pixelsPerMm());
        const bool big = finger.mStart.left < static_cast<float>(screenSize().width) / 2.f;
        for (; finger.mTabsMoved != tabs; finger.mTabsMoved += tabs > finger.mTabsMoved ? 1 : -1)
        {
            const bool right = tabs > finger.mTabsMoved;
            if (big)
                MWBase::Environment::get().getWindowManager()->controllerTriggerPressed(right);
            else
                MWBase::Environment::get().getInputManager()->pressControllerMenuButton(
                    right ? SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER : SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        }
    }

    void TouchManager::menuBack()
    {
        if (mMouseManager->usesControllerMenus())
            MWBase::Environment::get().getInputManager()->pressControllerMenuButton(SDL_GAMEPAD_BUTTON_EAST);
    }

    bool TouchManager::leaveConversation()
    {
        using namespace MWGui;
        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        const auto& modes = winMgr->getGuiModeStack();
        if (std::find(modes.begin(), modes.end(), GM_Dialogue) == modes.end())
            return false;
        // The services a conversation opens close first, then the conversation says goodbye, unless the speaker
        // waits for an answer.
        constexpr GuiMode conversation[] = { GM_Dialogue, GM_Barter, GM_Companion, GM_SpellBuying, GM_Travel,
            GM_SpellCreation, GM_Enchanting, GM_Training, GM_MerchantRepair };
        for (std::int32_t i = 0; i < 5 && winMgr->isGuiMode(); ++i)
        {
            const GuiMode top = winMgr->getMode();
            if (std::find(std::begin(conversation), std::end(conversation), top) == std::end(conversation))
                break;
            winMgr->exitCurrentGuiMode();
            if (winMgr->isGuiMode() && winMgr->getMode() == top)
                break;
        }
        return true;
    }

    void TouchManager::queueAction(std::int32_t action, std::int32_t frames)
    {
        mPending.push_back({ action, frames });
    }

    void TouchManager::pause(bool paused)
    {
        if (paused == mPaused)
            return;
        mPaused = paused;
        MWWorld::DateTimeManager* time = MWBase::Environment::get().getWorld()->getTimeManager();
        if (paused)
            time->pause("touch");
        else
            time->unpause("touch");
    }

    void TouchManager::update(float dt)
    {
        std::vector<PendingAction> due;
        for (auto it = mPending.begin(); it != mPending.end();)
        {
            if (it->mFrames <= 0)
            {
                due.push_back(*it);
                it = mPending.erase(it);
            }
            else
            {
                --it->mFrames;
                ++it;
            }
        }
        for (const PendingAction& pending : due)
            MWBase::Environment::get().getInputManager()->executeAction(pending.mAction);

        if (mUseFrames > 0 && --mUseFrames == 0)
            pressUse(false);

        // The tutorial is for touch controls, so it waits until they're on.
        if (!Settings::input().mTouchControls)
            return;
        const bool running
            = MWBase::Environment::get().getStateManager()->getState() == MWBase::StateManager::State_Running;
        if (running && !mWasRunning)
            mTutorialCheck = true;
        mWasRunning = running;
        if (mTutorialCharacterDue)
            recordTutorialCharacter();

        MWBase::WindowManager* winMgr = MWBase::Environment::get().getWindowManager();
        const bool inventoryOpen
            = winMgr->isGuiMode() && winMgr->getMode() == MWGui::GM_Inventory && mMouseManager->usesControllerMenus();

        // A finger held still on the map drops a pin under it, as on a phone's own maps.
        auto* map
            = winMgr->isGuiMode() ? dynamic_cast<MWGui::MapWindow*>(winMgr->getActiveControllerWindow()) : nullptr;
        if (map != nullptr)
        {
            const Uint32 now = static_cast<Uint32>(SDL_GetTicks());
            for (Finger& finger : mFingers)
            {
                if (finger.mRole != Role::Menu || !finger.mMouse || finger.mHoldTried || finger.mPressed
                    || !isHold(finger.mDownTime, now, finger.mFarthest, pixelsPerMm()))
                    continue;
                finger.mHoldTried = true;
                finger.mHeld = map->touchHeld(toGui(finger.mPosition));
            }
        }
        // A finger held still on a row that takes a hold, such as an inventory item, hands the finger to the row.
        if (winMgr->isGuiMode() && mMouseManager->usesControllerMenus())
        {
            const Uint32 now = static_cast<Uint32>(SDL_GetTicks());
            const MyGUI::IntSize size = screenSize();
            for (Finger& finger : mFingers)
            {
                if (finger.mRole != Role::Menu || finger.mMouse || finger.mHoldTried || finger.mDecided
                    || !isHold(finger.mDownTime, now, finger.mFarthest, pixelsPerMm()))
                    continue;
                finger.mHoldTried = true;
                const MyGUI::IntPoint at = toGui(finger.mPosition);
                finger.mHeldRow = MWGui::ControllerUi::pointerHoldStart(at.left, at.top,
                    finger.mPosition.left / static_cast<float>(size.width),
                    finger.mPosition.top / static_cast<float>(size.height));
                finger.mHeld = finger.mHeldRow;
            }
        }
        if (mTutorialPage == TutorialPage::Menus)
        {
            // The page closes with the inventory screens, such as when a gamepad closes them.
            if (!inventoryOpen)
            {
                mOverlay->hide();
                mTutorialPage = TutorialPage::None;
            }
            return;
        }
        if (mMenusTutorialDue && inventoryOpen && mFingers.empty())
        {
            mMenusTutorialDue = false;
            showTutorial(TutorialPage::Menus);
            return;
        }

        // A menu that opens, such as from talking to someone, ends whatever the thumbs were doing in the game.
        if (!inGame())
        {
            // A menu that a script opens over the play page, such as a message, hides it until the menu closes.
            if (mTutorialPage == TutorialPage::Play)
            {
                mTutorialPage = TutorialPage::None;
                mPlayTutorialDue = true;
            }
            stopMovement();
            pressUse(false);
            mPickerOpen = false;
            mRadialOpen = false;
            mOverlay->hide();
            pause(false);
            for (Finger& finger : mFingers)
            {
                const bool menu = finger.mRole == Role::Menu || finger.mRole == Role::Pinch
                    || (finger.mRole == Role::Edge && finger.mFallback == Role::Menu);
                if (!menu)
                    finger.mRole = Role::Ignored;
            }
            return;
        }

        if (mTutorialPage == TutorialPage::Play)
            return;
        // The play page waits until the player can move and look, such as after a new game's opening scene, whose
        // scripts and voices go on whether the game is paused or not.
        MWBase::InputManager* input = MWBase::Environment::get().getInputManager();
        if (mFingers.empty() && input->getControlSwitch("playercontrols") && input->getControlSwitch("playerlooking"))
        {
            if (mPlayTutorialDue)
            {
                mPlayTutorialDue = false;
                showTutorial(TutorialPage::Play);
                return;
            }
            if (mTutorialCheck)
                checkTutorial();
        }

        const Uint32 now = static_cast<Uint32>(SDL_GetTicks());
        for (Finger& finger : mFingers)
        {
            if (finger.mRole == Role::Look)
            {
                keepTurning(finger, dt);
                // A right thumb that stays still in attack mode charges the attack, and can then look around while
                // it charges. One that moves first only looks.
                if (!finger.mHolding && finger.mFarthest < sSlopMm * pixelsPerMm()
                    && now - finger.mDownTime >= sChargeDelay && currentMode() == Mode_Attack)
                {
                    finger.mHolding = true;
                    pressUse(true);
                }
            }
            else if (finger.mRole == Role::QuickLoad)
            {
                const float fraction = static_cast<float>(now - finger.mDownTime) / sQuickLoadTime;
                if (fraction >= 1.f)
                {
                    finger.mRole = Role::Ignored;
                    mOverlay->hide();
                    queueAction(A_QuickLoad);
                }
                else
                    mOverlay->showProgress("#{Interface:TouchQuickLoad}", fraction);
            }
        }
    }

    void TouchManager::drawTouches()
    {
        if (!Settings::input().mShowTouches)
        {
            mTrace->clear();
            return;
        }
        const float scale = MWBase::Environment::get().getWindowManager()->getScalingFactor();
        mTrace->draw(static_cast<std::uint32_t>(SDL_GetTicks()), pixelsPerMm() / scale);
    }

    void TouchManager::reset()
    {
        mFingers.clear();
        MWGui::ControllerUi::pointerSlideEnd();
        mPending.clear();
        stopMovement();
        pressUse(false);
        mPickerOpen = false;
        mRadialOpen = false;
        mOverlay->hide();
        pause(false);
        mTutorialPage = TutorialPage::None;
        mPlayTutorialDue = false;
        mMenusTutorialDue = false;
        mTutorialCheck = true;
    }

    void TouchManager::checkTutorial()
    {
        mTutorialCheck = false;
        TutorialRecord record = readTutorialRecord(mTutorialFile);
        const std::string character = currentCharacterFolder();
        const std::int64_t now = secondsNow();
        const bool due = tutorialDue(record, character, now);
        record.mLastPlayed = now;
        if (due)
        {
            showTutorial(TutorialPage::Play);
            if (character.empty())
                mTutorialCharacterDue = true;
            else
                record.mCharacters.insert(character);
        }
        writeTutorialRecord(mTutorialFile, record);
    }

    void TouchManager::recordTutorialCharacter()
    {
        const std::string character = currentCharacterFolder();
        if (character.empty())
            return;
        mTutorialCharacterDue = false;
        TutorialRecord record = readTutorialRecord(mTutorialFile);
        if (record.mCharacters.insert(character).second)
            writeTutorialRecord(mTutorialFile, record);
    }

    void TouchManager::showTutorial(TutorialPage page)
    {
        mTutorialPage = page;
        const MyGUI::IntSize size = screenSize();
        const float mm = pixelsPerMm();
        if (page == TutorialPage::Menus)
        {
            mOverlay->showTutorialMenus(size, mm);
            return;
        }

        // The zones are where the gestures start, as roleForGame() and edgeAt() find them.
        pause(true);
        MWGui::TouchTutorialZones zones;
        const std::int32_t corner = static_cast<std::int32_t>(sCornerMm * mm);
        zones.mQuickSave = MyGUI::IntCoord(0, 0, corner, corner);
        zones.mQuickLoad = MyGUI::IntCoord(size.width - corner, 0, corner, corner);
        zones.mSneak = MyGUI::IntCoord(size.width - corner, size.height - corner, corner, corner);
        const std::int32_t edge = static_cast<std::int32_t>(sTutorialEdgeMm * mm);
        zones.mLeftEdge = MyGUI::IntCoord(0, size.height / 4, edge, size.height / 2);
        zones.mRightEdge = MyGUI::IntCoord(size.width - edge, size.height / 4, edge, size.height / 2);
        mOverlay->showTutorialPlay(zones, size, mm);
    }

    void TouchManager::nextTutorialPage()
    {
        if (mTutorialPage == TutorialPage::None)
            return;
        mOverlay->hide();
        if (mTutorialPage == TutorialPage::Play)
        {
            pause(false);
            mMenusTutorialDue = true;
        }
        mTutorialPage = TutorialPage::None;
    }
}
