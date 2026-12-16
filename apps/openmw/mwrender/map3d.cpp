#include "map3d.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

#include <MyGUI_ITexture.h>
#include <osg/Math>
#include <osg/Matrixd>
#include <osg/Vec3d>
#include <osg/Vec4d>
#include <osg/Vec4f>

#include <components/myguiplatform/guirendermanager.hpp>
#include <components/sceneutil/offscreenframing.hpp>
#include <components/sceneutil/paintedtexture.hpp>

#include "offscreenview.hpp"
#include "renderer.hpp"
#include "vismask.hpp"

namespace MWRender
{
    namespace
    {
        // The camera's vertical field of view, and how far it tilts down from level outdoors, in degrees: Modern
        // Morrow's.
        constexpr double sFieldOfView = 45.0;
        constexpr double sPitch = 55.0;

        // How long the picture may go undrawn while the view stands still, so what moves in it still moves.
        constexpr float sRedrawInterval = 0.25f;

        // The fog of war is worked out once for a square of this many of the picture's pixels a side, at most this
        // many a side across.
        constexpr std::int32_t sFogStep = 8;
        constexpr std::int32_t sFogMaxSize = 256;

        // The colour of the empty space around the land, which the fog takes too, so unexplored land and nothing
        // look alike: Modern Morrow's.
        const osg::Vec4f sFogColour(0.03f, 0.03f, 0.04f, 1.f);

        // A trace has no depth buffer to keep precise, so outdoors one near plane and one far plane serve every zoom,
        // and the view is described once.
        constexpr float sOutdoorNear = 10.f;
        constexpr float sOutdoorFar = 1.0e6f;

        // How far the eye sits indoors under the ceiling it looks down from, so the near plane stays in front of it.
        constexpr float sCeilingGap = 1.f;

        // Rises smoothly from 0 at edge0 to 1 at edge1, as GLSL's smoothstep does.
        float smoothstep(float edge0, float edge1, float x)
        {
            const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        }

        // How unexplored a place is, 0 to 1, from the fog image, filtered across its pixels as the texture was. Places
        // outside the image are unexplored.
        float sampleFog(const osg::Image& fog, float u, float v)
        {
            const float x = u * static_cast<float>(fog.s()) - 0.5f;
            const float y = v * static_cast<float>(fog.t()) - 0.5f;
            const float x0 = std::floor(x);
            const float y0 = std::floor(y);
            const float fx = x - x0;
            const float fy = y - y0;
            const auto at = [&](float px, float py) -> float {
                if (px < 0.f || py < 0.f || px >= static_cast<float>(fog.s()) || py >= static_cast<float>(fog.t()))
                    return 1.f;
                return static_cast<float>(*fog.data(static_cast<std::uint32_t>(px), static_cast<std::uint32_t>(py)))
                    / 255.f;
            };
            const float top = at(x0, y0) * (1.f - fx) + at(x0 + 1.f, y0) * fx;
            const float bottom = at(x0, y0 + 1.f) * (1.f - fx) + at(x0 + 1.f, y0 + 1.f) * fx;
            return top * (1.f - fy) + bottom * fy;
        }
    }

    Map3D::Map3D(Renderer& renderer, osg::Node& sceneRoot, std::int32_t width, std::int32_t height)
        : mRenderer(renderer)
        , mSceneRoot(sceneRoot)
        , mWidth(width)
        , mHeight(height)
        , mAspect(static_cast<double>(width) / static_cast<double>(height))
    {
        const std::int32_t fogWidth = std::clamp(width / sFogStep, 1, sFogMaxSize);
        const std::int32_t fogHeight = std::clamp(height / sFogStep, 1, sFogMaxSize);
        mFogPicture = new osg::Image;
        mFogPicture->allocateImage(fogWidth, fogHeight, 1, GL_RGBA, GL_UNSIGNED_BYTE);
        std::fill(mFogPicture->data(), mFogPicture->data() + mFogPicture->getTotalSizeInBytes(), 0);
        mFogTexture = new SceneUtil::PaintedTexture(mFogPicture.get());
        mFogGuiTexture = MyGUIPlatform::shareTexture(*mFogTexture);
        makeView();
    }

    Map3D::~Map3D() = default;

    void Map3D::makeView()
    {
        const float nearPlane
            = mCeiling.has_value() ? std::max(sCeilingGap, mDistance - (*mCeiling - mFocus.z())) : sOutdoorNear;
        if (mView != nullptr && nearPlane == mViewNear)
            return;

        OffscreenViewSpec spec{ mSceneRoot };
        spec.mWidth = mWidth;
        spec.mHeight = mHeight;
        // The ground and what stands on it, as the local map's tiles have, without the people, whom markers show.
        spec.mMask = Mask_Scene | Mask_SimpleWater | Mask_Terrain | Mask_Object | Mask_Static | Mask_Billboard;
        spec.mFraming.mProjection = SceneUtil::Perspective{ .mFieldOfView = static_cast<float>(sFieldOfView) };
        spec.mFraming.mNear = nearPlane;
        spec.mFraming.mFar = sOutdoorFar;
        spec.mClearColour = sFogColour;
        // The same fixed light as the local map's tiles, so the time of day doesn't matter.
        spec.mSun.mDirection = osg::Vec3f(-0.3f, -0.3f, 0.7f);
        spec.mSun.mDiffuse = osg::Vec4f(0.7f, 0.7f, 0.7f, 1.f);
        spec.mSun.mAmbient = osg::Vec4f(0.35f, 0.35f, 0.35f, 1.f);
        mView = mRenderer.createWorldView(spec);
        mViewNear = nearPlane;
        mViewChanged = true;
    }

    void Map3D::setShown(bool shown)
    {
        if (shown && !mShown)
            mViewChanged = true;
        mShown = shown;
    }

    void Map3D::setView(const osg::Vec3f& focus, float distance)
    {
        if (focus == mFocus && distance == mDistance && !mViewMatrix.isIdentity())
            return;
        mFocus = focus;
        mDistance = distance;

        if (mCeiling.has_value())
        {
            // Straight down, north at the top, from the distance away.
            const osg::Vec3d eye = osg::Vec3d(focus) + osg::Vec3d(0.0, 0.0, distance);
            mViewMatrix.makeLookAt(eye, osg::Vec3d(focus), osg::Vec3d(0.0, 1.0, 0.0));
        }
        else
        {
            const double pitch = osg::DegreesToRadians(sPitch);
            const osg::Vec3d eye
                = osg::Vec3d(focus) + osg::Vec3d(0.0, -std::cos(pitch) * distance, std::sin(pitch) * distance);
            mViewMatrix.makeLookAt(eye, osg::Vec3d(focus), osg::Vec3d(0.0, 0.0, 1.0));
        }

        // Where things show and which line a point looks along: Modern Morrow's planes, which its pin placing measures
        // its steps by.
        makeView();
        mNear = mCeiling.has_value() ? mViewNear : std::max(10.f, distance * 0.05f);
        mFar = distance * 6.f + 16384.f;
        mProjection.makePerspective(sFieldOfView, mAspect, mNear, mFar);
        mViewChanged = true;
    }

    void Map3D::setFog(osg::Image* image, const osg::Vec3f& toU, const osg::Vec3f& toV)
    {
        mFog = image;
        mFogToU = toU;
        mFogToV = toV;
        mFogChanged = true;
    }

    void Map3D::setGroundHeight(std::function<float(float x, float y)> groundHeight)
    {
        mGroundHeight = std::move(groundHeight);
        mFogChanged = true;
    }

    void Map3D::setIndoors(std::optional<float> ceiling)
    {
        if (ceiling == mCeiling)
            return;
        mCeiling = ceiling;
        // The view and the planes are worked out again for the new place by the next setView.
        mViewMatrix.makeIdentity();
    }

    void Map3D::update(float dt)
    {
        if (!mShown)
            return;
        if (mViewChanged || mFogChanged)
            updateFog();
        mSinceDrawn += dt;
        if (!mViewChanged && mSinceDrawn < sRedrawInterval)
            return;
        mView->setView(mViewMatrix);
        mView->redraw();
        mSinceDrawn = 0.f;
        mViewChanged = false;
    }

    MyGUI::ITexture& Map3D::getTexture() const
    {
        return mView->getTexture();
    }

    void Map3D::updateFog()
    {
        mFogChanged = false;
        const std::int32_t columns = mFogPicture->s();
        const std::int32_t rows = mFogPicture->t();
        for (std::int32_t row = 0; row < rows; ++row)
        {
            std::uint8_t* out = mFogPicture->data(0, static_cast<std::uint32_t>(row));
            for (std::int32_t column = 0; column < columns; ++column)
            {
                float hidden = 0.f;
                if (mFog != nullptr)
                {
                    const osg::Vec2f picture((static_cast<float>(column) + 0.5f) / static_cast<float>(columns),
                        (static_cast<float>(row) + 0.5f) / static_cast<float>(rows));
                    // Where the line through the point meets the ground: met with a level plane at the height of the
                    // ground found, a few times over, which settles on the land wherever it slopes gently. Lines that
                    // meet no ground look at nothing, which the fog hides, as Modern Morrow's hides the background.
                    hidden = 1.f;
                    osg::Vec3f ground;
                    float height = mFocus.z();
                    bool found = pictureToGround(picture, height, ground);
                    for (std::int32_t pass = 0; found && mGroundHeight && pass < 4; ++pass)
                    {
                        height = mGroundHeight(ground.x(), ground.y());
                        found = pictureToGround(picture, height, ground);
                    }
                    if (found)
                    {
                        const osg::Vec3f place(ground.x(), ground.y(), 1.f);
                        hidden = smoothstep(0.35f, 0.75f, sampleFog(*mFog, mFogToU * place, mFogToV * place));
                    }
                }
                out[column * 4 + 0] = static_cast<std::uint8_t>(std::lround(sFogColour.r() * 255.f));
                out[column * 4 + 1] = static_cast<std::uint8_t>(std::lround(sFogColour.g() * 255.f));
                out[column * 4 + 2] = static_cast<std::uint8_t>(std::lround(sFogColour.b() * 255.f));
                out[column * 4 + 3] = static_cast<std::uint8_t>(std::lround(hidden * 255.f));
            }
        }
        mFogTexture->paintAll();
    }

    bool Map3D::worldToPicture(const osg::Vec3f& position, osg::Vec2f& picture) const
    {
        const osg::Vec4d clip = osg::Vec4d(osg::Vec3d(position), 1.0) * mViewMatrix * mProjection;
        if (clip.w() <= 0.0)
            return false;
        picture.x() = static_cast<float>((clip.x() / clip.w() + 1.0) / 2.0);
        picture.y() = static_cast<float>(1.0 - (clip.y() / clip.w() + 1.0) / 2.0);
        return true;
    }

    void Map3D::pictureToLine(const osg::Vec2f& picture, osg::Vec3f& nearPoint, osg::Vec3f& farPoint) const
    {
        const osg::Matrixd toWorld = osg::Matrixd::inverse(mViewMatrix * mProjection);
        const double x = picture.x() * 2.0 - 1.0;
        const double y = 1.0 - picture.y() * 2.0;
        nearPoint = osg::Vec3f(osg::Vec3d(x, y, -1.0) * toWorld);
        farPoint = osg::Vec3f(osg::Vec3d(x, y, 1.0) * toWorld);
    }

    bool Map3D::pictureToGround(const osg::Vec2f& picture, float height, osg::Vec3f& ground) const
    {
        // A line from the near plane to the far plane through the point, met with the level ground.
        osg::Vec3f nearPoint;
        osg::Vec3f farPoint;
        pictureToLine(picture, nearPoint, farPoint);
        const osg::Vec3d direction = osg::Vec3d(farPoint - nearPoint);
        if (std::abs(direction.z()) < 1e-6)
            return false;
        const double along = (height - nearPoint.z()) / direction.z();
        if (along < 0.0)
            return false;
        ground = osg::Vec3f(osg::Vec3d(nearPoint) + direction * along);
        return true;
    }
}
