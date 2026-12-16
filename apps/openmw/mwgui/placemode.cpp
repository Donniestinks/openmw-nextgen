#include "placemode.hpp"

#include <cstdint>

#include <apps/openmw/mwbase/environment.hpp>
#include <apps/openmw/mwbase/world.hpp>
#include <apps/openmw/mwrender/camera.hpp>
#include <apps/openmw/mwrender/placingpreview.hpp>
#include <apps/openmw/mwrender/renderingmanager.hpp>
#include <apps/openmw/mwworld/cellref.hpp>
#include <apps/openmw/mwworld/class.hpp>
#include <components/sceneutil/lightmanager.hpp>

#include "placingrules.hpp"

namespace MWGui
{
    PlaceMode::PlaceMode() = default;

    PlaceMode::~PlaceMode() = default;

    void PlaceMode::start(const MWWorld::Ptr& item)
    {
        MWBase::World* world = MWBase::Environment::get().getWorld();
        MWRender::RenderingManager* rendering = world->getRenderingManager();
        mItem = item;
        // The preview stands under a root of its own, outside the scene: the ray tracer draws no ghost of the item
        // yet, and the preview still measures the item's bounds for where it comes to rest.
        mPreviewRoot = new osg::Group;
        mPreview = std::make_unique<MWRender::PlacingPreview>(
            mPreviewRoot.get(), rendering->getResourceSystem(), item.getClass().getCorrectedModel(item));
        mYaw = world->getPlayerPtr().getRefData().getPosition().rot[2];
        mScale = item.getCellRef().getScale();
        mHit = false;
        mAllowed = false;
        mPreview->setVisible(false);
    }

    void PlaceMode::stop()
    {
        mPreview.reset();
        mItem = MWWorld::Ptr();
    }

    void PlaceMode::look(const osg::Vec2f& turn)
    {
        if (turn.x() == 0.f && turn.y() == 0.f)
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        // Turning the player directly turns the camera too, even with the game paused, which the player's usual
        // turning would wait for.
        world->rotateObject(world->getPlayerPtr(), osg::Vec3f(turn.y(), 0.f, turn.x()), MWBase::RotationFlag_adjust);
    }

    void PlaceMode::turn(std::int32_t steps)
    {
        mYaw = Placing::turned(mYaw, steps);
        // The mouse can turn the item without moving, so the copy turns now rather than at the next aim.
        updatePose();
    }

    void PlaceMode::aim(float x, float y)
    {
        if (!mPreview)
            return;
        MWBase::World* world = MWBase::Environment::get().getWorld();
        MWRender::Camera* camera = world->getCamera();
        const float cameraDistance = camera->getCameraDistance();
        const MWRender::RenderingManager::RayResult result = world->getRenderingManager()->castCameraToViewportRay(
            x, y, Placing::reachFromCamera(cameraDistance) * Placing::sSearchFactor, true, true, false);

        mHit = result.mHit;
        if (mHit)
            mSpot = result.mHitPointWorld;
        const float distance = (mSpot - osg::Vec3f(camera->getPosition())).length();
        mAllowed
            = mHit && Placing::isFlatEnough(result.mHitNormalWorld) && Placing::isInReach(distance, cameraDistance);

        mPreview->setVisible(mHit);
        mPreview->setAllowed(mAllowed);
        updatePose();
    }

    void PlaceMode::updatePose()
    {
        if (!mPreview || !mHit)
            return;
        const osg::Vec3f offset = Placing::restingOffset(mPreview->getBounds(mYaw, mScale));
        mPreview->setPose(mSpot + offset, mYaw, mScale);
    }

    std::optional<ESM::Position> PlaceMode::getPlace() const
    {
        if (!mPreview || !mAllowed)
            return std::nullopt;
        ESM::Position place{};
        for (std::int32_t i = 0; i < 3; ++i)
            place.pos[i] = mSpot[i];
        place.rot[2] = mYaw;
        return place;
    }
}
