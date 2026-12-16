#include "screenshot.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <stdexcept>
#include <utility>

#include <osg/Image>
#include <osgDB/ReaderWriter>
#include <osgDB/Registry>
#include <osgViewer/Viewer>

#include <apps/openmw/mwrender/renderer.hpp>
#include <components/files/conversion.hpp>
#include <components/misc/strings/lower.hpp>

namespace MWAutomation
{
    // Keeps the most recently captured frame. The capture runs on the draw thread, so access is locked.

    namespace
    {
        // Captured images have their first row at the bottom, as OpenGL returns them. The crop rectangle is measured
        // from the top, as window coordinates are.
        osg::ref_ptr<osg::Image> crop(const osg::Image& image, const CropRect& rect)
        {
            const std::int32_t x = std::clamp(rect.mX, 0, image.s());
            const std::int32_t y = std::clamp(rect.mY, 0, image.t());
            const std::int32_t width = std::clamp(rect.mWidth, 0, image.s() - x);
            const std::int32_t height = std::clamp(rect.mHeight, 0, image.t() - y);
            if (width == 0 || height == 0)
                throw std::runtime_error("the crop rectangle is outside the window");

            const std::uint32_t pixelSize = image.getPixelSizeInBits() / 8;
            osg::ref_ptr<osg::Image> result = new osg::Image;
            result->allocateImage(width, height, 1, image.getPixelFormat(), image.getDataType());
            result->setOrigin(image.getOrigin());
            for (std::int32_t row = 0; row < height; ++row)
            {
                // Row 0 of the result is the bottom row of the cropped area.
                const std::int32_t sourceRow = image.t() - (y + height) + row;
                std::memcpy(result->data(0, static_cast<std::uint32_t>(row)),
                    image.data(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(sourceRow)),
                    static_cast<std::uint32_t>(width) * pixelSize);
            }
            return result;
        }

        void write(const osg::Image& image, const std::filesystem::path& path)
        {
            std::string extension = Misc::StringUtils::lowerCase(Files::pathToUnicodeString(path.extension()));
            if (!extension.empty())
                extension.erase(0, 1);
            if (extension.empty())
                throw std::runtime_error("the screenshot path needs an extension such as .png");

            osgDB::ReaderWriter* writer = osgDB::Registry::instance()->getReaderWriterForExtension(extension);
            if (writer == nullptr)
                throw std::runtime_error("no image writer for ." + extension);

            if (path.has_parent_path())
                std::filesystem::create_directories(path.parent_path());
            std::ofstream stream(path, std::ios::binary);
            if (!stream)
                throw std::runtime_error("can't open " + Files::pathToUnicodeString(path) + " for writing");
            const osgDB::ReaderWriter::WriteResult result = writer->writeImage(image, stream);
            if (!result.success())
                throw std::runtime_error("writing the image failed: " + result.message());
        }
    }

    Screenshotter::Screenshotter(MWRender::Renderer& renderer)
        : mRenderer(renderer)
    {
    }

    Screenshotter::~Screenshotter() = default;

    void Screenshotter::start(ScreenshotRequest request)
    {
        if (isBusy())
            throw std::runtime_error("another screenshot is still pending");
        mRequest = std::move(request);
    }

    std::optional<ScreenshotResult> Screenshotter::poll()
    {
        if (!mRequest)
            return std::nullopt;
        const ScreenshotRequest request = *std::exchange(mRequest, std::nullopt);

        const osg::Vec2i frame = mRenderer.getPresentation().mFrame;
        osg::ref_ptr<osg::Image> image = new osg::Image;
        mRenderer.capture(*image, frame.x(), frame.y());

        if (request.mCrop)
            image = crop(*image, *request.mCrop);
        if (request.mScale > 0 && request.mScale < 1)
        {
            const std::int32_t width
                = std::max(1, static_cast<std::int32_t>(static_cast<float>(image->s()) * request.mScale));
            const std::int32_t height
                = std::max(1, static_cast<std::int32_t>(static_cast<float>(image->t()) * request.mScale));
            image->scaleImage(width, height, 1);
        }
        write(*image, request.mPath);
        return ScreenshotResult{ request.mPath, image->s(), image->t() };
    }

    void Screenshotter::cancel()
    {
        mRequest.reset();
    }
}
