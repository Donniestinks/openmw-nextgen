#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

#include <osg/Image>
#include <osg/Matrixd>
#include <osg/Vec2f>
#include <osg/Vec3f>
#include <osg/ref_ptr>

namespace osg
{
    class Node;
}

namespace MyGUI
{
    class ITexture;
}

namespace SceneUtil
{
    class PaintedTexture;
}

namespace MWRender
{
    class OffscreenView;
    class Renderer;

    /// Draws the world around a point on the ground, seen from above at an angle, as Modern Morrow's 3D map does, but
    /// through the renderer's own picture of the world: a world view, which the ray tracer traces. It shows what the
    /// renderer holds of the world, the loaded cells and the distant ground it builds.
    ///
    /// Three things differ from Modern Morrow's, where its way needs the rasterizer:
    /// - It draws again when the view moves, and otherwise a few times a second, not every frame, because each
    ///   picture is a second trace.
    /// - Indoors it looks straight down from just under the ceiling, rather than at an angle with the ceiling clipped
    ///   off, because the start of the rays is the only cut a trace has, and it is level only looking straight down.
    /// - The fog of war is a picture of its own, worked out in main memory against the land's height at a fraction of
    ///   the picture's size and laid over it, because a world view hands back no depth to find each pixel's place by.
    class Map3D
    {
    public:
        /// The picture is width by height pixels.
        Map3D(Renderer& renderer, osg::Node& sceneRoot, std::int32_t width, std::int32_t height);
        ~Map3D();

        Map3D(const Map3D&) = delete;
        Map3D& operator=(const Map3D&) = delete;

        /// Starts or stops drawing.
        void setShown(bool shown);

        /// Looks at a point on the ground from a distance, in world units.
        void setView(const osg::Vec3f& focus, float distance);

        /// Hides the parts of the view that the player hasn't explored. The image has one channel, 255 where
        /// unexplored and 0 where explored. A place's texture coordinates come from its world position x, y as
        /// dot(toU, (x, y, 1)) and dot(toV, (x, y, 1)). Places outside the image count as unexplored. With nullptr,
        /// everything shows.
        void setFog(osg::Image* image, const osg::Vec3f& toU, const osg::Vec3f& toV);

        /// The height of the ground at a place, which the fog of war is worked out against.
        void setGroundHeight(std::function<float(float x, float y)> groundHeight);

        /// Indoors, the view cuts away everything above a height, so the rooms show from above. Without a height,
        /// the view is outdoors.
        void setIndoors(std::optional<float> ceiling);

        /// Draws again where the view moved or enough time has passed, and works the fog out again where the view or
        /// the fog moved. Every frame while shown.
        void update(float dt);

        std::int32_t getWidth() const { return mWidth; }
        std::int32_t getHeight() const { return mHeight; }

        /// The picture, for a MyGUI widget, which the view owns. Y-up, so the widget flips it.
        MyGUI::ITexture& getTexture() const;

        /// The fog of war, to lay over the picture: the fog's colour, with the alpha hiding what is unexplored. Rows
        /// from the top, as the widget shows them.
        MyGUI::ITexture& getFogTexture() const { return *mFogGuiTexture; }

        /// Returns where a world position shows in the picture, from 0 to 1 across and down. Returns false when it is
        /// behind the camera.
        bool worldToPicture(const osg::Vec3f& position, osg::Vec2f& picture) const;

        /// Returns where a point of the picture, from 0 to 1 across and down, meets level ground at a height. Returns
        /// false when the point looks at the sky.
        bool pictureToGround(const osg::Vec2f& picture, float height, osg::Vec3f& ground) const;

        /// Returns the line the camera looks along through a point of the picture, from 0 to 1 across and down. It
        /// runs from the near plane to the far plane.
        void pictureToLine(const osg::Vec2f& picture, osg::Vec3f& nearPoint, osg::Vec3f& farPoint) const;

    private:
        /// Makes the view again for the framing the place calls for: the near plane indoors sits at the ceiling.
        void makeView();
        void updateFog();

        Renderer& mRenderer;
        osg::Node& mSceneRoot;
        std::int32_t mWidth;
        std::int32_t mHeight;
        double mAspect;

        std::unique_ptr<OffscreenView> mView;
        /// The near plane the view was made with.
        float mViewNear = 0.f;
        bool mShown = false;
        /// Something the picture shows moved since it was last drawn.
        bool mViewChanged = true;
        float mSinceDrawn = 0.f;

        osg::Vec3f mFocus;
        float mDistance = 0.f;
        std::optional<float> mCeiling;
        osg::Matrixd mViewMatrix;
        osg::Matrixd mProjection;
        float mNear = 1.f;
        float mFar = 1.f;

        osg::ref_ptr<osg::Image> mFog;
        osg::Vec3f mFogToU;
        osg::Vec3f mFogToV;
        std::function<float(float, float)> mGroundHeight;
        bool mFogChanged = true;
        osg::ref_ptr<osg::Image> mFogPicture;
        osg::ref_ptr<SceneUtil::PaintedTexture> mFogTexture;
        std::unique_ptr<MyGUI::ITexture> mFogGuiTexture;
    };
}
