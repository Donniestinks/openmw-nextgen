#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include <osg/ref_ptr>

namespace osg
{
    class Texture2D;
    class Image;
}

namespace MyGUI
{
    class ITexture;
}

namespace ESM
{
    struct GlobalMap;
}

namespace SceneUtil
{
    class WorkQueue;
}

namespace MWRender
{

    class CreateMapWorkItem;
    class LocalMap;
    class MapOverlay;
    class OffscreenView;
    class Renderer;
    class WorldMapTiles;

    /// The cells the world map covers, from minX to maxX and minY to maxY, and its image's size in pixels.
    struct GlobalMapBounds
    {
        std::int32_t mMinX = 0;
        std::int32_t mMaxX = 0;
        std::int32_t mMinY = 0;
        std::int32_t mMaxY = 0;
        std::int32_t mWidth = 0;
        std::int32_t mHeight = 0;
    };

    /// The place in the world, x and y, that shows at a point of the world map's image. The image's top shows the
    /// north of the map, which is the highest y.
    void globalMapImageToWorld(float imageX, float imageY, const GlobalMapBounds& bounds, float& worldX, float& worldY);

    class GlobalMap
    {
    public:
        /// @param renderer which makes the overlay the explored cells are painted into
        GlobalMap(Renderer& renderer, const std::shared_ptr<SceneUtil::WorkQueue>& workQueue);
        ~GlobalMap();

        void render();

        std::int32_t getWidth() const { return mWidth; }
        std::int32_t getHeight() const { return mHeight; }

        void worldPosToImageSpace(float x, float z, float& imageX, float& imageY);

        /// The place in the world that shows at a point of the map's image, the reverse of worldPosToImageSpace.
        void imageSpaceToWorldPos(float imageX, float imageY, float& x, float& z) const;

        /// Whether any of a cell's land shows explored on the overlay.
        bool isExplored(std::int32_t cellX, std::int32_t cellY);

        /// The cells the map covers.
        GlobalMapBounds getBounds() const { return { mMinX, mMaxX, mMinY, mMaxY, mWidth, mHeight }; }

        /// The sharp pictures of explored cells, which exploring a cell keeps.
        WorldMapTiles& getTiles() { return *mTiles; }

        /// Hands the tile pictures that have been drawn since the last call to the tiles, and lets go of those that
        /// never will be. Every frame, because each picture waiting holds a view of the renderer's.
        void collectTiles();

        /// Paints the local map's picture of a cell into the overlay, where the local map has one:
        /// a cell it has not been asked for paints nothing.
        void exploreCell(std::int32_t cellX, std::int32_t cellY, LocalMap& localMap);

        /// Clears the overlay
        void clear();

        void write(ESM::GlobalMap& map);
        void read(ESM::GlobalMap& map);

        /// The base map, for a widget to show.
        std::unique_ptr<MyGUI::ITexture> makeBaseGuiTexture();

        /// The overlay's picture, which the overlay owns: whichever renderer paints it hands it out.
        MyGUI::ITexture& getOverlayTexture();

        void ensureLoaded();

        void asyncWritePng();

    private:
        struct WritePng;

        Renderer& mRenderer;

        osg::ref_ptr<osg::Texture2D> mBaseTexture;

        // The explored cells over the base, as whichever renderer draws paints them
        std::unique_ptr<MapOverlay> mOverlay;

        std::shared_ptr<SceneUtil::WorkQueue> mWorkQueue;
        std::shared_ptr<CreateMapWorkItem> mWorkItem;
        std::shared_ptr<WritePng> mWritePng;

        std::int32_t mWidth;
        std::int32_t mHeight;

        std::int32_t mMinX, mMaxX, mMinY, mMaxY;

        std::unique_ptr<WorldMapTiles> mTiles;
        /// The local map's pictures of the cells explored since, by cell, until their copies arrive.
        std::map<std::pair<std::int32_t, std::int32_t>, std::shared_ptr<OffscreenView>> mTileViews;
        /// Which cells show explored, a byte each, row by row from the south, worked out again when the overlay's image
        /// has changed since: its modified count then.
        std::vector<std::uint8_t> mExplored;
        std::optional<std::uint32_t> mExploredCount;
    };

}
