#pragma once

#include <cstdint>
#include <vector>

#include <SDL3/SDL_events.h>

#include <apps/openmw/mwworld/ptr.hpp>

#include "controllerscreen.hpp"

namespace MyGUI
{
    class Widget;
}

namespace MWGui
{
    class Recharge;
    class Repair;

    /// Repairing gear with the player's own repair tools, or recharging magic items with a soul gem, in controller
    /// menus mode, as a full screen. The items that need it are listed on the left with their condition or charge,
    /// and A uses the tool on the highlighted one. The tool is on the right, with what is left of it, and Y switches
    /// to the next tool of its kind. When a tool runs out, the next one takes its place. The repair or recharge
    /// window stays hidden and still does the work. See ui-rework/design/crafting.md.
    class ToolPanel
    {
    public:
        explicit ToolPanel(Repair& window);
        explicit ToolPanel(Recharge& window);
        ~ToolPanel();
        ToolPanel(const ToolPanel&) = delete;
        ToolPanel& operator=(const ToolPanel&) = delete;

        void show();
        void hide();
        void update();

        void onFrame(float duration);
        bool onControllerButtonEvent(const SDL_GamepadButtonEvent& arg);

    private:
        // The window the panel stands in for. One of the two is set.
        Repair* mRepair = nullptr;
        Recharge* mRecharge = nullptr;
        MyGUI::Widget* mRoot = nullptr;
        std::vector<MWWorld::Ptr> mItems{};
        ControllerList mList{};

        MWWorld::Ptr tool() const;
        std::vector<MWWorld::Ptr> tools() const;
        void setTool(const MWWorld::Ptr& item);
        // The item's condition or charge now, and at most.
        std::pair<std::int32_t, std::int32_t> itemValues(const MWWorld::Ptr& item) const;

        void drawList(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);
        void drawTool(std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);

        void useTool();
        void nextTool();
    };
}
