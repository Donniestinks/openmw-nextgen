#include "touchgestures.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>

namespace MWInput::TouchGestures
{
    float pixelsPerMm(float dpi, std::int32_t drawableWidth, std::int32_t windowWidth)
    {
        if (dpi <= 0)
            dpi = 160;
        const float pixelsPerPoint
            = windowWidth > 0 ? static_cast<float>(drawableWidth) / static_cast<float>(windowWidth) : 1.f;
        return dpi / 25.4f * pixelsPerPoint;
    }

    Zone zoneAt(const MyGUI::FloatPoint& point, const MyGUI::IntSize& screen, float pixelsPerMm)
    {
        const float corner = sCornerMm * pixelsPerMm;
        const bool top = point.top < corner;
        const bool left = point.left < corner;
        const bool right = point.left > static_cast<float>(screen.width) - corner;
        if (top && left)
            return Zone::QuickSave;
        if (top && right)
            return Zone::QuickLoad;
        if (right && point.top > static_cast<float>(screen.height) - corner)
            return Zone::Sneak;
        return point.left < static_cast<float>(screen.width) / 2.f ? Zone::Move : Zone::Look;
    }

    std::int32_t edgeAt(const MyGUI::FloatPoint& point, const MyGUI::IntSize& screen, float pixelsPerMm)
    {
        if (point.top < static_cast<float>(screen.height) / 4.f
            || point.top > static_cast<float>(screen.height * 3) / 4.f)
            return 0;
        const float edge = sEdgeMm * pixelsPerMm;
        if (point.left < edge)
            return -1;
        if (point.left > static_cast<float>(screen.width) - edge)
            return 1;
        return 0;
    }

    EdgeSwipe edgeSwipe(const MyGUI::FloatPoint& start, const MyGUI::FloatPoint& position, std::int32_t edge,
        float farthest, float pixelsPerMm)
    {
        if (farthest < sSlopMm * pixelsPerMm)
            return EdgeSwipe::Undecided;
        const float inwards = (position.left - start.left) * static_cast<float>(-edge);
        const float across = std::abs(position.top - start.top);
        if (inwards > across && inwards < sEdgeSwipeMm * pixelsPerMm)
            return EdgeSwipe::Undecided;
        if (inwards <= across)
            return EdgeSwipe::NotASwipe;
        return EdgeSwipe::SwipedIn;
    }

    bool isTap(std::uint32_t downTime, std::uint32_t upTime, float farthest, float pixelsPerMm)
    {
        return upTime - downTime <= sTapTime && farthest < sSlopMm * pixelsPerMm;
    }

    bool isHold(std::uint32_t downTime, std::uint32_t now, float farthest, float pixelsPerMm)
    {
        return now - downTime >= sHoldTime && farthest < sSlopMm * pixelsPerMm;
    }

    bool isFlickUp(const MyGUI::FloatPoint& start, const MyGUI::FloatPoint& end, std::uint32_t downTime,
        std::uint32_t upTime, float pixelsPerMm)
    {
        const float up = start.top - end.top;
        const float sideways = std::abs(end.left - start.left);
        return upTime - downTime <= sFlickTime && up >= sFlickMm * pixelsPerMm && up > sideways;
    }

    Movement movement(const MyGUI::FloatPoint& start, const MyGUI::FloatPoint& position, float pixelsPerMm)
    {
        const float right = (position.left - start.left) / pixelsPerMm;
        const float forward = (start.top - position.top) / pixelsPerMm;
        const float length = std::hypot(right, forward);
        const float amount = std::clamp((length - sMoveDeadZoneMm) / (sMoveFullMm - sMoveDeadZoneMm), 0.f, 1.f)
            / std::max(length, 1e-3f);
        return { 0.5f - forward * amount / 2.f, 0.5f + right * amount / 2.f };
    }

    Turn lookTurn(const MyGUI::FloatPoint& start, const MyGUI::FloatPoint& previous, const MyGUI::FloatPoint& position,
        float pixelsPerMm)
    {
        const float circle = sLookCircleMm * pixelsPerMm;
        const auto inside = [&](float x) { return std::clamp(x - start.left, -circle, circle); };
        return { (inside(position.left) - inside(previous.left)) / pixelsPerMm * sLookRadiansPerMm,
            (position.top - previous.top) / pixelsPerMm * sLookRadiansPerMm };
    }

    float turnSpeed(float startX, float currentX, float pixelsPerMm)
    {
        const float past = std::abs(currentX - startX) / pixelsPerMm - sLookCircleMm;
        if (past <= 0)
            return 0;
        const float speed = sLookFullSpeed * std::min(1.f, past / sLookRampMm);
        return std::copysign(speed, currentX - startX);
    }

    std::int32_t tabsSwiped(float startX, float currentX, float pixelsPerMm)
    {
        return static_cast<std::int32_t>((currentX - startX) / (sTabSwipeMm * pixelsPerMm));
    }

    std::int32_t scrollSteps(float startY, float currentY, float pixelsPerMm)
    {
        return static_cast<std::int32_t>((startY - currentY) / (sScrollStepMm * pixelsPerMm));
    }

    TwoFingers twoFingers(const MyGUI::FloatPoint& startA, const MyGUI::FloatPoint& a, const MyGUI::FloatPoint& startB,
        const MyGUI::FloatPoint& b, float pixelsPerMm)
    {
        const float slop = sSlopMm * pixelsPerMm;
        const float aX = a.left - startA.left;
        const float aY = a.top - startA.top;
        const float bX = b.left - startB.left;
        const float bY = b.top - startB.top;
        const float movedA = std::hypot(aX, aY);
        const float movedB = std::hypot(bX, bY);
        if (std::max(movedA, movedB) < slop)
            return TwoFingers::Undecided;
        // The fingers' moves arrive one at a time, so one can be ahead of the other. The rule waits for the other to
        // start moving, unless the first has gone twice the slop without it.
        if (std::min(movedA, movedB) < slop / 2 && std::max(movedA, movedB) < 2 * slop)
            return TwoFingers::Undecided;
        const bool together = (aY > 0) == (bY > 0) && std::abs(aY) >= slop / 2 && std::abs(bY) >= slop / 2;
        const float upDown = std::abs(aY + bY) / 2;
        const float sideways = std::abs(aX + bX) / 2;
        const float gapBefore = std::hypot(startA.left - startB.left, startA.top - startB.top);
        const float gapNow = std::hypot(a.left - b.left, a.top - b.top);
        if (together && upDown > sideways && std::abs(gapNow - gapBefore) < upDown / 2)
            return TwoFingers::Drag;
        return TwoFingers::Pinch;
    }

    std::int32_t floorDragSteps(float startY, float currentY, float pixelsPerMm)
    {
        return static_cast<std::int32_t>((startY - currentY) / (sFloorDragMm * pixelsPerMm));
    }

    std::int32_t pickerItem(const MyGUI::FloatPoint& origin, const MyGUI::FloatPoint& position, float pixelsPerMm)
    {
        const float dx = (position.left - origin.left) / (sPickerAcrossMm * pixelsPerMm);
        const float dy = (position.top - origin.top) / (sPickerUpDownMm * pixelsPerMm);
        std::int32_t nearestItem = 0;
        float nearest = std::numeric_limits<float>::max();
        for (std::int32_t i = 0; i < sPickerItems; ++i)
        {
            const float d = std::hypot(dx - sPickerOffsets[i][0], dy - sPickerOffsets[i][1]);
            if (d < nearest)
            {
                nearest = d;
                nearestItem = i;
            }
        }
        return nearestItem;
    }
}
