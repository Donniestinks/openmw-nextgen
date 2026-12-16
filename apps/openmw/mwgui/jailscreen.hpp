#pragma once

#include <cstdint>

#include "timeadvancer.hpp"
#include "windowbase.hpp"

namespace MWGui
{
    class JailScreen : public WindowBase
    {
    public:
        JailScreen();
        ~JailScreen() override;
        void goToJail(std::int32_t days);

        void onOpen() override;
        void onClose() override;

        void onFrame(float dt) override;

        bool exit() override { return false; }

        std::string_view getWindowIdForLua() const override { return "JailScreen"; }

    private:
        std::int32_t mDays;

        float mFadeTimeRemaining;

        MyGUI::ScrollBar* mProgressBar{};

        void onJailProgressChanged(std::int32_t cur, std::int32_t total);
        void onJailFinished();

        TimeAdvancer mTimeAdvancer;

        // In controller menus mode, the progress shows in a panel that scales with the screen instead.
        MyGUI::Widget* mPanel = nullptr;
        float mProgress = 0.f;
        void drawPanel();
    };
}
