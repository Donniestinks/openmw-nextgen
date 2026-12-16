#ifndef OPENMW_MWAUTOMATION_SCREENSHOT_H
#define OPENMW_MWAUTOMATION_SCREENSHOT_H

#include <cstdint>
#include <filesystem>
#include <optional>

#include <osg/ref_ptr>

namespace MWRender
{
    class Renderer;
}

namespace MWAutomation
{
    struct CropRect
    {
        std::int32_t mX = 0;
        std::int32_t mY = 0;
        std::int32_t mWidth = 0;
        std::int32_t mHeight = 0;
    };

    struct ScreenshotRequest
    {
        std::filesystem::path mPath{};
        // In window pixels, measured from the top left corner.
        std::optional<CropRect> mCrop{};
        // Applied after cropping. 1 keeps the full size.
        float mScale = 1;
    };

    struct ScreenshotResult
    {
        std::filesystem::path mPath{};
        std::int32_t mWidth{};
        std::int32_t mHeight{};
    };

    // Captures the frame the renderer last drew and writes it to a chosen file. The ray tracer's capture is the frame
    // without the interface (`MWRender::Renderer::capture`), so a screenshot shows the world and not the menus over
    // it; the UI tree dump is what shows the menus.
    class Screenshotter
    {
    public:
        explicit Screenshotter(MWRender::Renderer& renderer);
        ~Screenshotter();

        bool isBusy() const { return mRequest.has_value(); }

        void start(ScreenshotRequest request);

        // Returns the result once the frame has been captured and written. Throws std::runtime_error if writing
        // fails.
        std::optional<ScreenshotResult> poll();

        // Gives up on the pending capture.
        void cancel();

    private:
        MWRender::Renderer& mRenderer;
        std::optional<ScreenshotRequest> mRequest{};
    };
}

#endif
