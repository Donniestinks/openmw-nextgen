#include "scalinglayer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include <MyGUI_RenderManager.h>
#include <MyGUI_StringUtility.h>

namespace MyGUIPlatform
{

    namespace
    {
        /// @brief the ProxyRenderTarget allows to adjust the pixel scale and offset for a "source" render target.
        class ProxyRenderTarget : public MyGUI::IRenderTarget
        {
        public:
            /// @param target The target to render to.
            /// @param viewSize The size of the underlying layer node to render.
            /// @param hoffset The horizontal rendering offset, specified as an offset from the left screen edge in
            /// range 0-1.
            /// @param voffset The vertical rendering offset, specified as an offset from the top screen edge in range
            /// 0-1.
            ProxyRenderTarget(MyGUI::IRenderTarget* target, MyGUI::IntSize viewSize, float hoffset, float voffset)
                : mTarget(target)
                , mViewSize(viewSize)
                , mHOffset(hoffset)
                , mVOffset(voffset)
            {
            }

            void begin() override { mTarget->begin(); }

            void end() override { mTarget->end(); }

            void doRender(MyGUI::IVertexBuffer* buffer, MyGUI::ITexture* texture, std::size_t count) override
            {
                mTarget->doRender(buffer, texture, count);
            }

            const MyGUI::RenderTargetInfo& getInfo() const override
            {
                mInfo = mTarget->getInfo();
                mInfo.hOffset = mHOffset;
                mInfo.vOffset = mVOffset;
                mInfo.pixScaleX = 1.f / static_cast<float>(mViewSize.width);
                mInfo.pixScaleY = 1.f / static_cast<float>(mViewSize.height);
                return mInfo;
            }

        private:
            MyGUI::IRenderTarget* mTarget;
            MyGUI::IntSize mViewSize;
            float mHOffset, mVOffset;
            mutable MyGUI::RenderTargetInfo mInfo;
        };
    }

    MyGUI::ILayerItem* ScalingLayer::getLayerItemByPoint(std::int32_t left, std::int32_t top) const
    {
        screenToLayerCoords(left, top);

        return OverlappedLayer::getLayerItemByPoint(left, top);
    }

    void ScalingLayer::screenToLayerCoords(std::int32_t& left, std::int32_t& top) const
    {
        float scale = getScaleFactor(mViewSize);
        if (scale <= 0.f)
            return;

        MyGUI::IntSize globalViewSize = MyGUI::RenderManager::getInstance().getViewSize();

        left -= globalViewSize.width / 2;
        top -= globalViewSize.height / 2;

        left = static_cast<std::int32_t>(static_cast<float>(left) / scale);
        top = static_cast<std::int32_t>(static_cast<float>(top) / scale);

        left += mViewSize.width / 2;
        top += mViewSize.height / 2;
    }

    float ScalingLayer::getScaleFactor(const MyGUI::IntSize& layerViewSize)
    {
        return getScaleFactor(MyGUI::RenderManager::getInstance().getViewSize(), layerViewSize);
    }

    float ScalingLayer::getScaleFactor(const MyGUI::IntSize& viewSize, const MyGUI::IntSize& layerViewSize)
    {
        auto w = static_cast<float>(viewSize.width);
        auto h = static_cast<float>(viewSize.height);

        float heightScale = (h / static_cast<float>(layerViewSize.height));
        float widthScale = (w / static_cast<float>(layerViewSize.width));
        return std::min(widthScale, heightScale);
    }

    MyGUI::IntPoint ScalingLayer::getPosition(std::int32_t left, std::int32_t top) const
    {
        screenToLayerCoords(left, top);
        return MyGUI::IntPoint(left, top);
    }

    void ScalingLayer::renderToTarget(MyGUI::IRenderTarget* target, bool update)
    {
        MyGUI::IntSize globalViewSize = MyGUI::RenderManager::getInstance().getViewSize();
        MyGUI::IntSize viewSize = globalViewSize;
        float scale = getScaleFactor(mViewSize);
        viewSize.width = static_cast<std::int32_t>(static_cast<float>(viewSize.width) / scale);
        viewSize.height = static_cast<std::int32_t>(static_cast<float>(viewSize.height) / scale);

        float hoffset = (static_cast<float>(globalViewSize.width)
                            - static_cast<float>(mViewSize.width) * getScaleFactor(mViewSize))
            / 2.f / static_cast<float>(globalViewSize.width);
        float voffset = (static_cast<float>(globalViewSize.height)
                            - static_cast<float>(mViewSize.height) * getScaleFactor(mViewSize))
            / 2.f / static_cast<float>(globalViewSize.height);

        ProxyRenderTarget proxy(target, viewSize, hoffset, voffset);

        MyGUI::OverlappedLayer::renderToTarget(&proxy, update);
    }

    void ScalingLayer::resizeView(const MyGUI::IntSize& /*viewSize*/)
    {
        // A fixed-size layer keeps its size. A fixed-height layer follows the screen's aspect ratio.
        if (mFixedHeight > 0)
            updateFixedHeightViewSize();
    }

    void ScalingLayer::setFixedHeight(std::int32_t height)
    {
        mFixedHeight = height;
        if (mFixedHeight > 0)
            updateFixedHeightViewSize();
    }

    void ScalingLayer::updateFixedHeightViewSize()
    {
        const MyGUI::IntSize globalViewSize = MyGUI::RenderManager::getInstance().getViewSize();
        if (globalViewSize.height <= 0)
            return;
        mViewSize = fixedHeightViewSize(globalViewSize, mFixedHeight);
    }

    MyGUI::IntCoord ScalingLayer::layerToScreenCoords(const MyGUI::IntCoord& coord) const
    {
        return layerToScreen(
            coord, mViewSize, MyGUI::RenderManager::getInstance().getViewSize(), getScaleFactor(mViewSize));
    }

    MyGUI::IntSize fixedHeightViewSize(const MyGUI::IntSize& screen, std::int32_t height)
    {
        return MyGUI::IntSize(
            static_cast<std::int32_t>(std::lround(screen.width * static_cast<double>(height) / screen.height)), height);
    }

    MyGUI::IntCoord layerToScreen(
        const MyGUI::IntCoord& coord, const MyGUI::IntSize& layer, const MyGUI::IntSize& screen, float scale)
    {
        const auto toScreen = [scale](std::int32_t value, std::int32_t layerSize, std::int32_t screenSize) {
            return static_cast<std::int32_t>(
                std::lround((static_cast<float>(value) - static_cast<float>(layerSize) / 2.f) * scale
                    + static_cast<float>(screenSize) / 2.f));
        };
        const std::int32_t left = toScreen(coord.left, layer.width, screen.width);
        const std::int32_t top = toScreen(coord.top, layer.height, screen.height);
        const std::int32_t right = toScreen(coord.right(), layer.width, screen.width);
        const std::int32_t bottom = toScreen(coord.bottom(), layer.height, screen.height);
        return MyGUI::IntCoord(left, top, right - left, bottom - top);
    }

    void ScalingLayer::deserialization(MyGUI::xml::ElementPtr node, MyGUI::Version version)
    {
        MyGUI::OverlappedLayer::deserialization(node, version);

        MyGUI::xml::ElementEnumerator info = node->getElementEnumerator();
        while (info.next())
        {
            if (info->getName() == "Property")
            {
                auto key = info->findAttribute("key");
                auto value = info->findAttribute("value");

                if (key == "Size")
                {
                    mViewSize = MyGUI::IntSize::parse(value);
                }
                else if (key == "Height")
                {
                    setFixedHeight(MyGUI::utility::parseInt(value));
                }
            }
        }
    }

}
