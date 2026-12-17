#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>

#include <MyGUI_ITexture.h>
#include <osg/Image>
#include <osg/Texture2D>
#include <osg/Vec2f>
#include <osg/Vec3f>

#include <components/esm3/custommarkerstate.hpp>
#include <components/misc/constants.hpp>

#include "map3dfloors.hpp"
#include "windowpinnablebase.hpp"

namespace MWRender
{
    class GlobalMap;
    class LocalMap;
    class Map3D;
    class OffscreenView;
}

namespace ESM
{
    class ESMReader;
    class ESMWriter;
}

namespace MWWorld
{
    class Cell;
    class CellStore;
}

namespace Loading
{
    class Listener;
}

namespace SceneUtil
{
    class WorkQueue;
}

namespace MWGui
{
    class MarkerWidget;

    class CustomMarkerCollection
    {
    public:
        void addMarker(const ESM::CustomMarker& marker, bool triggerEvent = true);
        void deleteMarker(const ESM::CustomMarker& marker);
        void updateMarker(const ESM::CustomMarker& marker, const std::string& newNote);

        void clear();

        std::size_t size() const;

        typedef std::multimap<ESM::RefId, ESM::CustomMarker> ContainerType;

        typedef std::pair<ContainerType::const_iterator, ContainerType::const_iterator> RangeType;

        ContainerType::const_iterator begin() const;
        ContainerType::const_iterator end() const;

        RangeType getMarkers(const ESM::RefId& cellId) const;

        typedef MyGUI::delegates::MultiDelegate<> EventHandle_Void;
        EventHandle_Void eventMarkersChanged;

    private:
        ContainerType mMarkers;
    };

    class LocalMapBase
    {
    public:
        LocalMapBase(CustomMarkerCollection& markers, MWRender::LocalMap* localMapRender, bool fogOfWarEnabled);
        virtual ~LocalMapBase();
        LocalMapBase(const LocalMapBase&) = delete;
        LocalMapBase& operator=(const LocalMapBase&) = delete;
        void init(
            MyGUI::ScrollView* widget, MyGUI::ImageBox* compass, std::int32_t cellDistance = Constants::CellGridRadius);

        void setActiveCell(const MWWorld::Cell& cell);
        void requestMapRender(const MWWorld::CellStore* cell);

        /// Lets go of every tile's picture after the interface's raster moved, so the next update
        /// asks the local map for each again: drawn again at the new raster (`LocalMap::requestMap`),
        /// and taken from it as it now stands.
        void dropMapViews();
        void setPlayerDir(const float x, const float y);
        void setPlayerPos(std::int32_t cellX, std::int32_t cellY, const float nx, const float ny);

        void onFrame(float dt);

        bool toggleFogOfWar();

        struct MarkerUserData
        {
            explicit MarkerUserData(MWRender::LocalMap* map)
                : mLocalMapRender(map)
                , cellX(0)
                , cellY(0)
                , nX(0.f)
                , nY(0.f)
            {
            }

            bool isPositionExplored() const;

            MWRender::LocalMap* mLocalMapRender;
            std::int32_t cellX;
            std::int32_t cellY;
            float nX;
            float nY;
            std::vector<std::string> notes;
            std::string caption;
        };

    protected:
        void updateLocalMap();

        MWRender::LocalMap* mLocalMapRender;
        const MWWorld::Cell* mActiveCell = nullptr;
        osg::Vec2f mCurPos; // the position of the player in the world (in cell coords)

        MyGUI::ScrollView* mLocalMap = nullptr;
        MyGUI::ImageBox* mCompass = nullptr;
        float mLocalMapZoom = 1.f;
        bool mFogOfWarToggled = true;
        bool mFogOfWarEnabled;
        bool mNeedDoorMarkersUpdate = false;

        // Stores markers that were placed by a player. May be shared between multiple map views.
        CustomMarkerCollection& mCustomMarkers;

        struct MapEntry
        {
            MapEntry(MyGUI::ImageBox* mapWidget, MyGUI::ImageBox* fogWidget)
                : mMapWidget(mapWidget)
                , mFogWidget(fogWidget)
                , mCellX(0)
                , mCellY(0)
            {
            }

            MyGUI::ImageBox* mMapWidget;
            MyGUI::ImageBox* mFogWidget;
            // Shared with the local map, so the picture outlives a segment dropped or redrawn under it
            std::shared_ptr<MWRender::OffscreenView> mMapView;
            // nullopt until asked; nullptr where the local map had no fog for this segment
            std::optional<std::unique_ptr<MyGUI::ITexture>> mFogTexture;
            std::int32_t mCellX;
            std::int32_t mCellY;
        };
        std::vector<MapEntry> mMaps;

        // Keep track of created marker widgets, just to easily remove them later.
        std::vector<MarkerWidget*> mExteriorDoorMarkerWidgets;
        std::map<std::pair<std::int32_t, std::int32_t>, std::vector<MarkerWidget*>> mExteriorDoorsByCell;
        std::vector<MarkerWidget*> mInteriorDoorMarkerWidgets;
        std::vector<MyGUI::Widget*> mMagicMarkerWidgets;
        // The quest markers, which are bigger than the magic ones, and the markers and cell they were made for.
        std::vector<MyGUI::Widget*> mQuestMarkerWidgets;
        std::optional<std::pair<std::uint32_t, const MWWorld::Cell*>> mQuestMarkersDrawn;
        std::vector<MyGUI::Widget*> mCustomMarkerWidgets;
        std::vector<MarkerWidget*> mDoorMarkersToRecycle;

        std::vector<MarkerWidget*>& currentDoorMarkersWidgets();

        virtual void updateCustomMarkers();

        void applyFogOfWar();

        MyGUI::IntPoint getPosition(std::int32_t cellX, std::int32_t cellY, float nx, float ny) const;
        MyGUI::IntPoint getMarkerPosition(float worldX, float worldY, MarkerUserData& markerPos) const;
        MyGUI::IntCoord getMarkerCoordinates(
            float worldX, float worldY, MarkerUserData& markerPos, std::uint16_t markerSize) const;
        MarkerWidget* createDoorMarker(const std::string& name, float x, float y) const;
        void updateMarkerCoordinates(MyGUI::Widget* widget, std::uint16_t markerSize) const;

        virtual void notifyPlayerUpdate() {}
        virtual void centerView();

        virtual void customMarkerCreated(MyGUI::Widget* marker) {}
        virtual void doorMarkerCreated(MyGUI::Widget* marker) {}
        /// Whether the quest markers are the map window's, which can be every quest's, rather than the tracked quests'
        /// that the HUD's map shows.
        virtual bool drawsMapQuestMarkers() const { return false; }

        void updateRequiredMaps();

        void updateMagicMarkers();
        /// Makes the quest markers again when they have changed.
        void updateQuestMarkers();
        void addDetectionMarkers(std::int32_t type);

        void redraw();
        float getWidgetSize() const;

        MWGui::LocalMapBase::MapEntry& addMapEntry();

        MyGUI::IntRect mGrid{ -1, -1, 1, 1 };
        float mMarkerUpdateTimer = 0.f;

        float mLastDirectionX = 0.f;
        float mLastDirectionY = 0.f;

    private:
        void updateDoorMarkers();
    };

    class EditNoteDialog : public MWGui::WindowModal
    {
    public:
        EditNoteDialog();

        void onOpen() override;

        void showDeleteButton(bool show);
        bool getDeleteButtonShown();
        void setText(const std::string& text);
        std::string getText();

        typedef MyGUI::delegates::MultiDelegate<> EventHandle_Void;

        EventHandle_Void eventDeleteClicked;
        EventHandle_Void eventOkClicked;

        ControllerButtons* getControllerButtons() override;

    private:
        void onCancelButtonClicked(MyGUI::Widget* sender);
        void onOkButtonClicked(MyGUI::Widget* sender);
        void onDeleteButtonClicked(MyGUI::Widget* sender);

        MyGUI::TextBox* mTextEdit{};
        MyGUI::Button* mOkButton{};
        MyGUI::Button* mCancelButton{};
        MyGUI::Button* mDeleteButton{};

        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg) override;
        std::size_t mControllerFocus = 0;
    };

    class MapWindow : public MWGui::WindowPinnableBase, public LocalMapBase, public NoDrop
    {
    public:
        /// The user data folder keeps the sharp pictures of explored cells that the global map shows when zoomed in.
        MapWindow(CustomMarkerCollection& customMarkers, DragAndDrop* drag, MWRender::LocalMap* localMapRender,
            const std::shared_ptr<SceneUtil::WorkQueue>& workQueue, const std::filesystem::path& userDataPath);
        ~MapWindow() override;

        void setCellName(const std::string& cellName);

        void setAlpha(float alpha) override;
        void setVisible(bool visible) override;

        void renderGlobalMap();

        /// adds the marker to the global map
        /// @param name The ESM::Cell::mName
        void addVisitedLocation(const std::string& name, std::int32_t x, std::int32_t y);

        // reveals this cell's map on the global map
        void cellExplored(std::int32_t x, std::int32_t y);

        void setGlobalMapPlayerPosition(float worldX, float worldY);
        /// The middle of the player's arrow on the World tab, from its top left corner.
        MyGUI::IntPoint globalMapArrowMiddle() const;
        void setGlobalMapPlayerDir(const float x, const float y);

        void ensureGlobalMapLoaded();

        void onOpen() override;
        void onClose() override;

        void onFrame(float dt) override;

        void updateCustomMarkers() override;

        /// Clear all savegame-specific data
        void clear() override;

        void write(ESM::ESMWriter& writer, Loading::Listener& progress);
        void readRecord(ESM::ESMReader& reader, std::uint32_t type);

        void asyncPrepareSaveMap();

        std::string_view getWindowIdForLua() const override { return "Map"; }

        /// Zooms the map that shows around a point, keeping the ground under it still, for a pinch on a touch screen
        /// or the mouse wheel. A factor above 1 zooms in. The point is in the view's coordinates, as the mouse's.
        void zoomAtPoint(float factor, MyGUI::IntPoint point);

        /// A tap on a touch screen, at a point in the view's coordinates, as the mouse's. On either map, it names the
        /// marker nearest the point within a finger's reach, as the crosshair does on the local map. Returns whether
        /// the tap was on the map.
        bool touchTapped(MyGUI::IntPoint point);

        /// Whether the 3D view shows, indoors, in an interior with more than the player's floor to see.
        bool hasMap3DFloors() const;
        /// Moves the 3D view up or down a floor indoors, within the interior's floors, as the d-pad does.
        void stepMap3DFloor(std::int32_t delta);

        /// A finger held still on a touch screen. On either map, it drops a pin under the finger, or removes the pin
        /// there. Returns whether the finger was on the map.
        bool touchHeld(MyGUI::IntPoint point);

    protected:
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg) override;
        bool onControllerThumbstickEvent(const SDL_GamepadAxisEvent& arg) override;
        void setActiveControllerWindow(bool active) override;

    private:
        void onDragStart(MyGUI::Widget* sender, std::int32_t left, std::int32_t top, MyGUI::MouseButton id);
        void onMouseDrag(MyGUI::Widget* sender, std::int32_t left, std::int32_t top, MyGUI::MouseButton id);
        void onWorldButtonClicked(MyGUI::Widget* sender);
        void onQuestsClicked(MyGUI::Widget* sender);
        void onMapDoubleClicked(MyGUI::Widget* sender);
        void onMapZoomed(MyGUI::Widget* sender, std::int32_t rel);
        /// Zooms the map that shows by a factor, within its limits, keeping a point of the view still. The point is
        /// from the view's top left corner. Returns false when the zoom was already at its limit.
        bool zoomMap(float factor, MyGUI::IntPoint focus);
        /// Zooms the 3D view by a factor, within its limits. A factor above 1 zooms in.
        void zoomMap3D(float factor);
        void zoomAround(float speedDiff, MyGUI::IntPoint cursor);
        void updateGlobalMap();
        void onCustomMarkerDoubleClicked(MyGUI::Widget* sender);
        void onNoteEditOk();
        void onNoteEditDelete();
        void onNoteEditDeleteConfirm();
        void onNoteDoubleClicked(MyGUI::Widget* sender);
        void onChangeScrollWindowCoord(MyGUI::Widget* sender);
        void globalMapUpdatePlayer();
        void setGlobalMapMarkerTooltip(MyGUI::Widget* widget, std::int32_t x, std::int32_t y);
        float getMarkerSize(std::size_t agregatedWeight) const;
        void resizeGlobalMap();
        void fitGlobalMapToView();
        void updateWorldToggleCaptions();
        bool drawsMapQuestMarkers() const override { return true; }
        /// Switches the map between showing the tracked quests' markers and every quest's.
        void toggleAllQuests();
        /// Tells the quest markers whether to work out every quest's markers, which they do while the map shows in a
        /// menu and the player asked for every quest's.
        void updateShowAllQuests();
        /// Sets the button's and the hint's text to what switching would show, and keeps the button beside the World
        /// button.
        void updateQuestsCaptions();
        void layoutControllerGuide();
        void drawControllerTabs();
        void worldPosToGlobalMapImageSpace(float x, float y, float& imageX, float& imageY) const;
        MyGUI::IntCoord createMarkerCoords(float x, float y, float agregatedWeight) const;
        MyGUI::Widget* createMarker(const std::string& name, float x, float y, float agregatedWeight);

        /// The marker that would go at a point on the local map, in screen coordinates, without a note.
        ESM::CustomMarker getMarkerAt(MyGUI::IntPoint point) const;
        /// Shows the crosshair and its button hint in the middle of the 3D view, and finds the pin under the crosshair.
        void updateCrosshair();
        /// Places a pin at the crosshair, or removes the pin under it.
        void togglePinAtCrosshair();
        /// Draws the pins that are in exterior cells on the global map, again.
        void createGlobalMapPins();
        /// Moves the global map's pins to where their positions are at the global map's zoom.
        void placeGlobalMapPins();
        /// Shows the 3D view and starts drawing it, pointed at the player, with the fog of war as it is now.
        void startMap3D();
        /// Hides the 3D view and stops drawing it, so it costs nothing while the map is closed or shows the World tab.
        void stopMap3D();
        /// Pans the 3D view with the left stick and zooms it with the right stick, and draws it from its new place.
        void updateMap3D(float dt);
        /// Points the 3D view at the player.
        void centerMap3D();
        /// Makes the 3D view's fog of war again when the view has moved far, or hides it when it is turned off.
        void updateMap3DFog(const MWWorld::CellStore& cell);
        /// A size on the screen, from a size on the canvas 720 units tall that the hints use, such as a marker's in
        /// the 3D view, or the size of either map's label.
        std::int32_t getMap3DMarkerSize(std::int32_t canvasSize) const;
        /// The height of the ground at a place outdoors, or the player's height indoors.
        float getMap3DGroundHeight(float x, float y) const;
        /// Draws the pins on the 3D view again, as when they change.
        void createMap3DPins();
        /// Draws the markers of detected creatures, keys and enchanted items, and of the Mark spell's place.
        void createMap3DMagicMarkers();
        /// Outdoors, adds the doors of a few more of the visited cells near the view, nearest first. Looking up a
        /// cell's doors can load it, so a few each frame keeps the view smooth. Indoors, adds the cell's doors.
        void addMap3DDoors();
        /// Moves the 3D view's markers to where their places show in the picture.
        void placeMap3DMarkers();
        /// A pin at a place in the 3D view, without a note.
        ESM::CustomMarker getMap3DPinAt(float x, float y) const;
        /// Places a pin, or removes the pin under it, at the point of the 3D view a widget's absolute point shows.
        void togglePinAtMap3DPoint(MyGUI::IntPoint point);
        /// Where a widget's absolute point is in the 3D view's picture, from 0 to 1 across and down.
        bool map3DPointToPicture(MyGUI::IntPoint point, osg::Vec2f& picture) const;
        /// Where a widget's absolute point shows on level ground at a height in the 3D view.
        bool map3DPointToGround(MyGUI::IntPoint point, float height, osg::Vec3f& ground) const;
        /// Where a widget's absolute point shows on the land in the 3D view.
        bool map3DPointToLand(MyGUI::IntPoint point, osg::Vec3f& land) const;
        void onMap3DMousePressed(MyGUI::Widget* sender, std::int32_t left, std::int32_t top, MyGUI::MouseButton id);
        void onMap3DMouseDrag(MyGUI::Widget* sender, std::int32_t left, std::int32_t top, MyGUI::MouseButton id);
        void onMap3DMouseReleased(MyGUI::Widget* sender, std::int32_t left, std::int32_t top, MyGUI::MouseButton id);
        void onMap3DMouseMove(MyGUI::Widget* sender, std::int32_t left, std::int32_t top);
        void onMap3DMouseLostFocus(MyGUI::Widget* sender, MyGUI::Widget* newFocus);
        /// Names the door or pin under the mouse pointer, or under the crosshair when the mouse isn't pointing at the
        /// view, as the flat map's tooltips do.
        void updateMap3DLabel();
        /// Whether the fog of war leaves a place in the 3D view to see.
        bool isMap3DExplored(const osg::Vec3f& position) const;

        MyGUI::ScrollView* mGlobalMap;
        std::unique_ptr<MyGUI::ITexture> mGlobalMapTexture;
        std::unique_ptr<MyGUI::ITexture> mGlobalMapOverlayTexture;

        // Where the sharp pictures of explored cells are kept, in a folder of their own for each set of content files.
        std::filesystem::path mGlobalMapTileRoot;
        // The sharp pictures shown over the overlay when the global map is zoomed in, for the explored cells in view.
        struct GlobalMapTile
        {
            MyGUI::ImageBox* mWidget = nullptr;
            std::unique_ptr<MyGUI::ITexture> mTexture;
            osg::ref_ptr<osg::Texture2D> mShown;
        };
        std::map<std::pair<std::int32_t, std::int32_t>, GlobalMapTile> mGlobalMapTiles;
        /// Shows the sharp pictures of the explored cells in view, at the size the zoom needs, and removes the others.
        void updateGlobalMapTiles();
        void clearGlobalMapTiles();
        /// With controller menus, the left stick pans the global map and the right stick zooms it, as on the local map.
        void moveGlobalMapWithSticks(float dt);
        // How far the stick has moved the global map, in parts of a pixel not yet moved.
        osg::Vec2f mGlobalMapPan;
        MyGUI::ImageBox* mGlobalMapImage;
        MyGUI::ImageBox* mGlobalMapOverlay;
        MyGUI::ImageBox* mPlayerArrowLocal{};
        MyGUI::ImageBox* mPlayerArrowGlobal{};
        MyGUI::Button* mButton{};
        MyGUI::Widget* mControllerGuide{};
        // Whether the map shows every quest's markers, rather than only the tracked quests'. It stays as the player
        // left it for as long as the game runs. Without controller menus, a button beside the World button switches
        // it. With them, the Back button does, and a hint above the others says so, which a click or a tap switches.
        bool mShowAllQuests = false;
        // Whether the map shows in a menu, rather than pinned over the game.
        bool mInMenu = false;
        MyGUI::Button* mQuestsButton = nullptr;
        MyGUI::Widget* mGuideQuests = nullptr;
        MyGUI::TextBox* mGuideQuestsText = nullptr;
        // The Local and World tabs in controller menus mode, below the tab bar
        MyGUI::Widget* mControllerTabs = nullptr;
        // Where the tabs end, on the canvas 720 units tall that the tab bar uses
        static constexpr std::int32_t sTabsBottom = 95;
        MyGUI::IntPoint mLastDragPos;

        // In controller menus mode, a crosshair in the middle of the 3D view or the global map. X places a pin there,
        // or removes the pin under it, and a hint above the others says which. The marker under it is named, as the
        // mouse pointer names the one it is over.
        MyGUI::Widget* mCrosshair = nullptr;
        /// The middle of the map the crosshair is over, as a widget's absolute point.
        MyGUI::IntPoint crosshairCenter() const;
        MyGUI::Widget* mGuideMark = nullptr;
        // The hint that the right stick zooms, on both maps.
        MyGUI::Widget* mGuideZoom = nullptr;
        // Indoors, the hint that the d-pad moves the 3D view up and down a floor. It says how many floors up or down
        // the view is.
        MyGUI::Widget* mGuideFloor = nullptr;
        MyGUI::TextBox* mGuideFloorText = nullptr;
        std::int32_t mGuideFloorShown = 0;
        void updateGuideFloor();
        MyGUI::TextBox* mGuideMarkText = nullptr;
        // Whether the pin hint says X removes a pin, rather than places one.
        bool mGuideMarkRemoves = false;
        // The pin under the crosshair, one of mMap3DPins or mGlobalMapPins, or nullptr.
        MyGUI::Widget* mPinAtCrosshair = nullptr;

        // In controller menus mode, the local map is a 3D view. The left stick pans it, the right stick zooms it and
        // Y points it at the player again.
        std::unique_ptr<MWRender::Map3D> mMap3D;
        MyGUI::ImageBox* mMap3DImage = nullptr;
        // The fog of war over the picture, a child of it.
        MyGUI::ImageBox* mMap3DFogWidget = nullptr;
        // The player's arrow, on top of the 3D view.
        MyGUI::ImageBox* mMap3DPlayer = nullptr;
        // Whether the 3D view is drawing, which it does while the Local tab shows.
        bool mMap3DStarted = false;
        // The point on the ground that the 3D view looks at, and how far away the camera is, in world units.
        osg::Vec3f mMap3DFocus;
        float mMap3DDistance = 11718.75f;
        // The mouse drags the 3D view: where the left button went down, where the drag last was, and whether it moved
        // far enough to count as a drag rather than a click.
        MyGUI::IntPoint mMap3DPressedAt;
        MyGUI::IntPoint mMap3DDraggedTo;
        bool mMap3DDragging = false;
        // The height of the land the drag started on.
        float mMap3DDragHeight = 0.f;
        // Where the mouse pointer is over the 3D view, until it leaves the view or the left stick pans it.
        std::optional<MyGUI::IntPoint> mMap3DPointer;
        // The label that names a door or pin, and the marker it names.
        MyGUI::Widget* mMap3DLabel = nullptr;
        MyGUI::TextBox* mMap3DLabelText = nullptr;
        MyGUI::Widget* mMap3DLabelled = nullptr;
        // Where a tap on the 3D view was, and the view then. The label names the marker the tap was on, instead of
        // the one at the crosshair, until the view moves.
        struct Map3DTap
        {
            MyGUI::IntPoint mPoint;
            osg::Vec2f mFocus;
            float mDistance = 0.f;
            float mInteriorDistance = 0.f;
        };
        std::optional<Map3DTap> mMap3DTap;
        // Rooms are small, so indoors the view has a zoom of its own.
        float mMap3DInteriorDistance = 2000.f;
        // A marker on the 3D view: its widget, a child of the view's image, and its place in the world.
        struct Map3DMarker
        {
            MyGUI::Widget* mWidget;
            osg::Vec3f mPosition;
            // What the label says about the marker, as plain text: where a door leads, a pin's note, or the quests a
            // quest marker is for.
            std::string mName;
        };
        std::vector<Map3DMarker> mMap3DPins;
        std::vector<Map3DMarker> mMap3DDoors;
        std::vector<Map3DMarker> mMap3DMagicMarkers;
        std::vector<Map3DMarker> mMap3DQuestMarkers;
        // The quest markers on the 3D view were made for this set of markers.
        std::uint32_t mMap3DQuestGeneration = 0;
        void createMap3DQuestMarkers();
        /// The quest marker, or else the door, or else the pin, that the label can name, nearest a widget's absolute
        /// point within reach of it. Quest markers come first, since a door often has one. Doors come before pins,
        /// since most pins have no note.
        const Map3DMarker* findMap3DMarker(MyGUI::IntPoint point, std::int32_t reach, bool& isDoor) const;
        // The cell, or the worldspace outdoors, that the door markers belong to, and the exterior cells whose doors
        // they include.
        ESM::RefId mMap3DDoorsSpace;
        std::set<std::pair<std::int32_t, std::int32_t>> mMap3DDoorCells;

        // Whether the 3D view shows the fog of war, and the cell in the middle of the square of cells it has the fog
        // of. Without a cell, the fog is made again on the next frame.
        bool mMap3DFogShown = false;
        std::optional<std::pair<std::int32_t, std::int32_t>> mMap3DFogCenter;
        // The fog of war the 3D view shows, as LocalMap::FogImage describes it.
        osg::ref_ptr<osg::Image> mMap3DFogImage;
        osg::Vec3f mMap3DFogToU;
        osg::Vec3f mMap3DFogToV;
        // Indoors, the height above which the 3D view cuts everything away.
        std::optional<float> mMap3DCeiling;
        // Indoors, how many floors the d-pad has moved the 3D view up or down from the player's feet, and the cell it
        // did so in. The view goes back to the player's floor in another cell, and when Y points it at the player.
        std::int32_t mMap3DFloor = 0;
        const MWWorld::CellStore* mMap3DFloorCell = nullptr;
        /// The floors the view can move to in the interior the player is in, or none outdoors.
        Map3DFloorSteps currentMap3DFloorSteps() const;

        // The pins in exterior cells and the quest markers, drawn on the global map, with their positions in the
        // world. A pin keeps the marker it is for, so a finger held on it can remove it. A quest marker keeps the
        // names of its quests, for a tap.
        struct GlobalMapPin
        {
            MyGUI::Widget* mWidget = nullptr;
            osg::Vec2f mPosition;
            std::optional<ESM::CustomMarker> mPin;
            std::string mLabel;
        };
        std::vector<GlobalMapPin> mGlobalMapPins;
        // The label that names the town or pin a tap on the global map was on. It is a child of the map, so it moves
        // with it, and goes away when the map zooms.
        MyGUI::Widget* mGlobalLabel = nullptr;
        MyGUI::TextBox* mGlobalLabelText = nullptr;
        /// Shows the label below a marker on the global map, or above it at the bottom of the map.
        void showGlobalMapLabel(const MyGUI::IntCoord& marker, const std::string& name);
        void hideGlobalMapLabel();
        /// Places a pin, or removes the pin under it, at a widget's absolute point on the global map.
        void toggleGlobalMapPinAt(MyGUI::IntPoint point);
        /// Places a pin without a note at a widget's absolute point on the global map.
        void addGlobalMapPinAt(MyGUI::IntPoint point);
        /// Removes a pin, asking first when it has a note.
        void removePin(const ESM::CustomMarker& pin);
        /// The quest marker nearest a widget's absolute point on the global map within reach of it, or else the town
        /// or pin with a note nearest it. `name` gets what the label says about it.
        const MyGUI::Widget* findGlobalMapMarker(MyGUI::IntPoint point, std::int32_t reach, std::string& name) const;
        /// Names the marker under the crosshair on the global map, unless a tap named another one and the map
        /// hasn't moved since.
        void updateGlobalMapCrosshairLabel();
        // Where the global map was, and its zoom, when a tap last named a marker, or found none to name.
        struct GlobalMapTap
        {
            MyGUI::IntPoint mOffset;
            float mZoom = 1.f;
        };
        std::optional<GlobalMapTap> mGlobalMapTap;
        // The marker the crosshair's label names, and where it was, so the label is only made again when either
        // changes.
        const MyGUI::Widget* mGlobalLabelled = nullptr;
        MyGUI::IntCoord mGlobalLabelledCoord;
        // The quest markers were last drawn for this set of markers.
        std::uint32_t mQuestMarkerGeneration = 0;

        MyGUI::IntCoord mLastScrollWindowCoordinates;

        // Markers on global map
        typedef std::pair<std::int32_t, std::int32_t> CellId;
        std::set<CellId> mMarkers;

        MyGUI::Button* mEventBoxGlobal;
        MyGUI::Button* mEventBoxLocal;

        float mGlobalMapZoom = 1.0f;
        // Whether the player has zoomed the world map. Until they have, the controller menus fit the whole map to the
        // screen each time the map shows. After, it keeps their zoom.
        bool mGlobalMapZoomed = false;
        std::unique_ptr<MWRender::GlobalMap> mGlobalMapRender;

        struct MapMarkerType
        {
            osg::Vec2f position;
            MyGUI::Widget* widget = nullptr;

            bool operator<(const MapMarkerType& right) const { return widget < right.widget; }
        };

        std::map<std::string, MapMarkerType> mGlobalMapMarkersByName;
        std::map<MapMarkerType, std::vector<MapMarkerType>> mGlobalMapMarkers;

        EditNoteDialog mEditNoteDialog;
        ESM::CustomMarker mEditingMarker;

        void onPinToggled() override;
        void onTitleDoubleClicked() override;

        void doorMarkerCreated(MyGUI::Widget* marker) override;
        void customMarkerCreated(MyGUI::Widget* marker) override;

        void notifyPlayerUpdate() override;

        void centerView() override;
    };
}
