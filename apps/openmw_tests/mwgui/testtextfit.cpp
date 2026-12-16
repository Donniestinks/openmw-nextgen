#include <cstdint>

#include <gtest/gtest.h>

#include <apps/openmw/mwgui/textfit.hpp>

namespace
{
    using namespace MWGui::TextFit;

    // Each byte is ten pixels wide.
    std::int32_t tenEach(std::string_view text)
    {
        return static_cast<std::int32_t>(text.size()) * 10;
    }

    TEST(MWGuiTextFitTest, aTextShouldHaveTheRoomUpToTheTextBesideItAndAGap)
    {
        EXPECT_EQ(roomBeside(100, 400, 50, 12), 238);
    }

    TEST(MWGuiTextFitTest, aTextWithNothingBesideItShouldHaveTheWholeLine)
    {
        EXPECT_EQ(roomBeside(100, 400, 0, 12), 300);
    }

    TEST(MWGuiTextFitTest, aLineTooShortShouldLeaveNoRoomRatherThanLess)
    {
        EXPECT_EQ(roomBeside(100, 150, 80, 12), 0);
    }

    TEST(MWGuiTextFitTest, aTextThatFitsShouldBeKept)
    {
        EXPECT_EQ(shorten("Stronghold", 100, tenEach), "Stronghold");
    }

    TEST(MWGuiTextFitTest, aTextTooWideShouldEndInAnEllipsisThatFits)
    {
        EXPECT_EQ(shorten("Find Mathis Dalobar", 100, tenEach), "Find Ma...");
    }

    TEST(MWGuiTextFitTest, theSpacesBeforeTheEllipsisShouldBeLeftOut)
    {
        EXPECT_EQ(shorten("Find Mathis Dalobar", 80, tenEach), "Find...");
    }

    TEST(MWGuiTextFitTest, aCutShouldNotSplitACharacter)
    {
        // "é" is two bytes, so cutting after its first byte would leave half a character.
        EXPECT_EQ(shorten("Caf\xC3\xA9 Noir", 70, tenEach), "Caf...");
        EXPECT_EQ(shorten("Caf\xC3\xA9 Noir", 80, tenEach), "Caf\xC3\xA9...");
    }

    TEST(MWGuiTextFitTest, noRoomForAnyCharacterShouldLeaveTheEllipsisAlone)
    {
        EXPECT_EQ(shorten("Stronghold", 20, tenEach), "...");
    }

    TEST(MWGuiTextFitTest, aKeptEndShouldStayWholeAndTheStartBeShortened)
    {
        EXPECT_EQ(shortenKeepingEnd("Caius says one, Elone", 6, 150, tenEach), "Caius... Elone");
    }

    TEST(MWGuiTextFitTest, aTextThatFitsShouldBeKeptWithItsEnd)
    {
        EXPECT_EQ(shortenKeepingEnd("Caius says one, Elone", 6, 210, tenEach), "Caius says one, Elone");
    }

    TEST(MWGuiTextFitTest, nothingKeptShouldShortenTheEndAsUsual)
    {
        EXPECT_EQ(shortenKeepingEnd("Find Mathis Dalobar", 0, 100, tenEach), "Find Ma...");
    }

    TEST(MWGuiTextFitTest, aKeptEndTooWideShouldLoseTheStartAndBeShortenedItself)
    {
        // "... Master-at-Arms" is 180 wide, so the start goes, and "Master-at-Arms" is shortened.
        EXPECT_EQ(shortenKeepingEnd("Caius says, Master-at-Arms", 15, 120, tenEach), "Master-at...");
    }
}
