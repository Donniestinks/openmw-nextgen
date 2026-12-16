#include "listscroll.hpp"

#include <algorithm>
#include <cstdint>

namespace MWGui::ListScroll
{
    std::int32_t itemCount(const std::vector<Row>& rows)
    {
        std::int32_t count = 0;
        for (const Row& row : rows)
            count += row.mItem ? 1 : 0;
        return count;
    }

    std::int32_t rowOfItem(const std::vector<Row>& rows, std::int32_t item)
    {
        for (std::int32_t i = 0, seen = 0; i < static_cast<std::int32_t>(rows.size()); ++i)
        {
            if (!rows[static_cast<std::size_t>(i)].mItem)
                continue;
            if (seen++ == item)
                return i;
        }
        return 0;
    }

    std::int32_t itemsBefore(const std::vector<Row>& rows, std::int32_t row)
    {
        std::int32_t item = 0;
        for (std::int32_t i = 0; i < row; ++i)
            item += rows[static_cast<std::size_t>(i)].mItem ? 1 : 0;
        return item;
    }

    std::int32_t scrollToShow(
        const std::vector<Row>& rows, std::int32_t scroll, std::int32_t focusRow, std::int32_t height)
    {
        scroll = std::clamp(scroll, 0, static_cast<std::int32_t>(rows.size()) - 1);
        if (focusRow < scroll)
            scroll = focusRow > 0 && !rows[static_cast<std::size_t>(focusRow - 1)].mItem ? focusRow - 1 : focusRow;
        while (scroll < focusRow)
        {
            std::int32_t bottomOfFocus = 0;
            for (std::int32_t i = scroll; i <= focusRow; ++i)
                bottomOfFocus += rows[static_cast<std::size_t>(i)].mHeight;
            if (bottomOfFocus <= height)
                break;
            ++scroll;
        }
        return scroll;
    }

    std::int32_t maxScroll(const std::vector<Row>& rows, std::int32_t height)
    {
        std::int32_t result = static_cast<std::int32_t>(rows.size()) - 1;
        for (std::int32_t below = rows.back().mHeight;
            result > 0 && below + rows[static_cast<std::size_t>(result - 1)].mHeight <= height;)
            below += rows[static_cast<std::size_t>(--result)].mHeight;
        return result;
    }

    std::int32_t itemRowAt(const std::vector<Row>& rows, std::int32_t scroll, std::int32_t height, std::int32_t pointY)
    {
        std::int32_t focusRow = -1;
        std::int32_t lastItemRow = -1;
        std::int32_t rowTop = 0;
        for (std::int32_t i = scroll;
            i < static_cast<std::int32_t>(rows.size()) && rowTop + rows[static_cast<std::size_t>(i)].mHeight <= height;
            ++i)
        {
            rowTop += rows[static_cast<std::size_t>(i)].mHeight;
            if (!rows[static_cast<std::size_t>(i)].mItem)
                continue;
            lastItemRow = i;
            if (focusRow < 0 && pointY < rowTop)
                focusRow = i;
        }
        return focusRow >= 0 ? focusRow : lastItemRow;
    }
}
