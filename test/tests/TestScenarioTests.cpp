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
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/management/Research.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/scenario/ScenarioSources.h>

using namespace OpenRCT2;

// The scenario for trying things out: five rides, each a few pieces away from winning an opportunity, a cinema and a stall.
TEST(TestScenarioTests, five_rides_with_nearly_fulfilled_opportunities)
{
    const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
    gOpenRCT2Headless = true;
    gOpenRCT2NoGraphics = true;
    auto context = CreateContext();
    ASSERT_TRUE(context->Initialise());
    ASSERT_TRUE(context->LoadParkFromFile(path.string(), false, true));
    auto& gameState = getGameState();
    EXPECT_EQ(gameState.scenarioOptions.name, "Test Scenario");

    const auto rides = RideManager(gameState);
    EXPECT_EQ(rides.size(), 7u); // with the cinema and the popcorn stall
    for (const auto& ride : rides)
        EXPECT_EQ(ride.status, RideStatus::open) << ride.getName();

    for (const std::string_view key : { "horse", "samhain", "lamplight", "woods", "chariot" })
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

    // These can be built from the start.
    for (const std::string_view id : { "rct2.ride.c3d", "rct2.ride.popcs" })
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
