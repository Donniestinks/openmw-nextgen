#include <gtest/gtest.h>

#include <apps/openmw/mwgui/loothints.hpp>

namespace
{
    using namespace MWGui;

    std::vector<SDL_GamepadButton> buttons(const LootHintState& state)
    {
        std::vector<SDL_GamepadButton> result;
        for (const auto& [button, label] : lootHints(state))
            result.push_back(button);
        return result;
    }

    TEST(MWGuiLootHintsTest, aChestShouldOfferTakingAndSwitchingToYourItems)
    {
        LootHintState chest;
        chest.mHasItem = true;
        chest.mCanPutIn = true;
        EXPECT_EQ(buttons(chest),
            (std::vector{ SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_LEFT_STICK }));
        chest.mCanTakeAndEquip = true;
        EXPECT_EQ(buttons(chest),
            (std::vector{ SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST,
                SDL_GAMEPAD_BUTTON_LEFT_STICK }));
    }

    TEST(MWGuiLootHintsTest, aBodyShouldOfferDisposingOfIt)
    {
        LootHintState body;
        body.mHasItem = true;
        body.mCanPutIn = true;
        body.mCanDisposeCorpse = true;
        EXPECT_EQ(buttons(body),
            (std::vector{ SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_BACK,
                SDL_GAMEPAD_BUTTON_LEFT_STICK }));
    }

    TEST(MWGuiLootHintsTest, stealingShouldBeLabelledAsStealing)
    {
        LootHintState owned;
        owned.mHasItem = true;
        owned.mStealing = true;
        owned.mCanTakeAndEquip = true;
        const auto hints = lootHints(owned);
        ASSERT_EQ(hints.size(), 3u);
        EXPECT_EQ(hints[0].second, "#{Interface:LootSteal}");
        EXPECT_EQ(hints[1].second, "#{Interface:LootStealAll}");
        EXPECT_EQ(hints[2].second, "#{Interface:LootStealAndEquip}");
    }

    TEST(MWGuiLootHintsTest, pickpocketingShouldNotOfferTakingEverything)
    {
        LootHintState pockets;
        pockets.mHasItem = true;
        pockets.mStealing = true;
        pockets.mPickpocketing = true;
        EXPECT_EQ(buttons(pockets), std::vector{ SDL_GAMEPAD_BUTTON_SOUTH });
    }

    TEST(MWGuiLootHintsTest, yourItemsShouldOnlyOfferPuttingIn)
    {
        LootHintState yours;
        yours.mHasItem = true;
        yours.mYourItems = true;
        yours.mCanPutIn = true;
        yours.mCanTakeAndEquip = true;
        yours.mCanDisposeCorpse = true;
        const auto hints = lootHints(yours);
        ASSERT_EQ(hints.size(), 1u);
        EXPECT_EQ(hints[0].first, SDL_GAMEPAD_BUTTON_SOUTH);
        EXPECT_EQ(hints[0].second, "#{Interface:LootPutInAction}");
    }

    TEST(MWGuiLootHintsTest, anEmptyContainerShouldStillOfferSwitchingToYourItems)
    {
        LootHintState chest;
        chest.mCanPutIn = true;
        EXPECT_EQ(buttons(chest), std::vector{ SDL_GAMEPAD_BUTTON_LEFT_STICK });
        LootHintState body = chest;
        body.mCanDisposeCorpse = true;
        EXPECT_EQ(buttons(body), (std::vector{ SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_LEFT_STICK }));
    }

    TEST(MWGuiLootHintsTest, yourItemsWithNothingToPutInShouldOfferNoButtons)
    {
        LootHintState yours;
        yours.mYourItems = true;
        yours.mCanPutIn = true;
        EXPECT_TRUE(lootHints(yours).empty());
    }
}
