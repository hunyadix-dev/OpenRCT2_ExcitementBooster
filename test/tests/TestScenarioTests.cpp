/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TestData.h"

#include <algorithm>
#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTree.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/scenario/ScenarioSources.h>
#include <openrct2/world/Park.h>

using namespace OpenRCT2;

// The scenario for trying things out: four rides, each a few pieces away from winning an opportunity, a cinema, and a place
// for a Haunted House, which is nearly researched and has everything around it.
TEST(TestScenarioTests, rides_with_nearly_fulfilled_opportunities)
{
    const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
    gOpenRCT2Headless = true;
    gOpenRCT2NoGraphics = true;
    auto context = CreateContext();
    ASSERT_TRUE(context->Initialise());
    ASSERT_TRUE(context->LoadParkFromFile(path.string(), false, true));
    auto& gameState = getGameState();
    EXPECT_EQ(gameState.scenarioOptions.name, "Test Scenario");

    EXPECT_TRUE(gameState.park.flags.has(ParkFlag::parkOpen));
    EXPECT_GE(gameState.park.numGuestsInPark, 10u);
    EXPECT_LE(gameState.park.numGuestsInPark, 40u);
    EXPECT_EQ(gameState.park.cash, 8000.00_GBP);
    const auto& offers = gameState.park.marketingOpportunities.open;
    ASSERT_EQ(offers.size(), 2u);
    EXPECT_EQ(offers[0].key, "samhain");
    EXPECT_EQ(offers[1].key, "lake");
    EXPECT_TRUE(MarketingOpportunityIsPossible(gameState, *MarketingOpportunityFind("lake")));

    const auto rides = RideManager(gameState);
    EXPECT_EQ(rides.size(), 5u); // with the cinema
    for (const auto& ride : rides)
        EXPECT_EQ(ride.status, RideStatus::open) << ride.getName();

    for (const std::string_view key : { "horse", "lamplight", "woods", "chariot" })
    {
        const auto* definition = MarketingOpportunityFind(key);
        ASSERT_NE(definition, nullptr);
        EXPECT_TRUE(MarketingOpportunityIsPossible(gameState, *definition)) << key;
        MarketingOpportunity most{ std::string(key), {}, 1 };
        MarketingOpportunity least = most;
        for (const auto& requirement : definition->requirements)
        {
            least.amounts.push_back(requirement.min);
            most.amounts.push_back(requirement.max);
        }
        // Even if the most is asked for, one thing is missing; and even if the least is, it is.
        const auto progress = MarketingOpportunityMeasure(gameState, std::vector{ least, most });
        for (const size_t i : { 0, 1 })
        {
            const auto& opportunity = i == 0 ? least : most;
            size_t missing = 0;
            for (size_t j = 0; j < opportunity.amounts.size(); j++)
                missing += !progress[i].isMet(opportunity, j);
            EXPECT_EQ(missing, 1u) << key;
        }
    }

    // The research goes on where the scenario was saved.
    const auto& tree = gameState.researchTree;
    ASSERT_TRUE(tree.current.has_value());
    const auto& node = tree.nodes[*tree.current];
    EXPECT_EQ(node.item.baseRideType, RIDE_TYPE_HAUNTED_HOUSE);
    EXPECT_EQ(node.progress, kResearchNodeDuration * 9 / 10);
    EXPECT_EQ(node.partsPaid, kResearchPriceParts);
    const auto& invented = gameState.researchItemsInvented;
    EXPECT_EQ(std::find(invented.begin(), invented.end(), node.item), invented.end());

    // With a Haunted House in its place, Second Samhain is won.
    gameState.cheats.sandboxMode = true;
    gameState.cheats.ignoreResearchStatus = true;
    auto create = GameActions::RideCreateAction(
        RIDE_TYPE_HAUNTED_HOUSE, node.item.entryIndex, 0, 0, 0, RideInspection::every30Minutes);
    const auto created = GameActions::ExecuteNested(&create, gameState);
    ASSERT_EQ(created.error, GameActions::Status::ok);
    auto place = GameActions::TrackPlaceAction(
        created.getData<RideId>(), TrackElemType::flatTrack3x3, RIDE_TYPE_HAUNTED_HOUSE, { 51 * 32, 60 * 32, 14 * 8, 0 }, 0, 0,
        0, {}, false);
    ASSERT_EQ(GameActions::ExecuteNested(&place, gameState).error, GameActions::Status::ok);
    const auto samhain = MarketingOpportunityMeasure(gameState, offers)[0];
    for (size_t i = 0; i < offers[0].amounts.size(); i++)
        EXPECT_TRUE(samhain.isMet(offers[0], i)) << i;

    // These can be built from the start.
    for (const std::string_view id : { "rct2.ride.c3d", "rct2.ride.popcs", "rct2.ride.rboat" })
    {
        const auto index = context->GetObjectManager().GetLoadedObjectEntryIndex(id);
        const auto& items = gameState.researchItemsInvented;
        EXPECT_TRUE(std::any_of(items.begin(), items.end(), [index](const ResearchItem& item) {
            return item.type == Research::EntryType::ride && item.entryIndex == index;
        })) << id;
    }
}

TEST(TestScenarioTests, comes_before_forest_frontiers)
{
    SourceDescriptor test, forest;
    ASSERT_TRUE(ScenarioSources::TryGetByName("Test Scenario", &test));
    ASSERT_TRUE(ScenarioSources::TryGetByName("Forest Frontiers", &forest));
    EXPECT_EQ(test.source, forest.source);
    EXPECT_EQ(test.category, forest.category);
    EXPECT_LT(test.index, forest.index);
}
