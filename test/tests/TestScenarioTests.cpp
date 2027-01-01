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
#include <openrct2/actions/cheats/CheatSetAction.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/entity/EntityList.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTree.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/ride/RidePricing.h>
#include <openrct2/ride/RideStats.h>
#include <openrct2/ride/ShopPricing.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/scenario/ScenarioSources.h>
#include <openrct2/world/Park.h>

using namespace OpenRCT2;

// The scenario for trying things out: two rides a few pieces away from winning an opportunity, some others, and a place for a
// Haunted House, which is nearly researched and has everything around it.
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
    EXPECT_EQ(rides.size(), 6u); // with the T-shirts
    for (const auto& ride : rides)
        EXPECT_EQ(ride.status, RideStatus::open) << ride.getName();

    // A Log Flume nearby makes T-shirts sell for more. It meets its requirement.
    auto shop = std::find_if(rides.begin(), rides.end(), [](const Ride& ride) { return !ride.isRide(); });
    ASSERT_NE(shop, rides.end());
    EXPECT_EQ(ShopGetItems(*shop), std::vector{ ShopItem::tShirt });
    EXPECT_EQ(ShopGetPartnerAmount(ShopGetPartners(*shop), ShopItem::tShirt), 0.50_GBP);
    auto flume = std::find_if(rides.begin(), rides.end(), [](const Ride& ride) { return ride.type == RIDE_TYPE_LOG_FLUME; });
    ASSERT_NE(flume, rides.end());
    EXPECT_EQ(GetRideStats(*flume).needs, 1);
    EXPECT_EQ(GetRideStats(*flume).needsMissed, 0);

    for (const std::string_view key : { "lamplight", "chariot" })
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
        // Even if the least is asked for, one thing is missing. With the most, it can be more.
        const auto progress = MarketingOpportunityMeasure(gameState, std::vector{ least, most });
        for (const size_t i : { 0, 1 })
        {
            const auto& opportunity = i == 0 ? least : most;
            size_t missing = 0;
            for (size_t j = 0; j < opportunity.amounts.size(); j++)
                missing += !progress[i].isMet(opportunity, j);
            if (i == 0)
                EXPECT_EQ(missing, 1u) << key;
            else
                EXPECT_GE(missing, 1u) << key;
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

// The path has to reach the edge of the map, or guests on their way home stay on it forever.
TEST(TestScenarioTests, guests_can_go_home)
{
    const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
    gOpenRCT2Headless = true;
    gOpenRCT2NoGraphics = true;
    auto context = CreateContext();
    ASSERT_TRUE(context->Initialise());
    ASSERT_TRUE(context->LoadParkFromFile(path.string(), false, true));
    const auto countLeaving = [] {
        int32_t count = 0;
        for (const auto* guest : EntityList<Guest>())
            count += guest->peepFlags.has(PeepFlag::leavingPark);
        return count;
    };
    for (auto* guest : EntityList<Guest>())
    {
        if (!guest->outsideOfPark)
            guest->peepFlags.set(PeepFlag::leavingPark);
    }
    const auto everyone = countLeaving();
    EXPECT_GE(everyone, 10);
    for (int32_t i = 0; i < 12000 && countLeaving() > 0; i++)
        gameStateUpdateLogic();
    // One or two can still be on their way.
    EXPECT_LE(countLeaving(), everyone / 10);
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

// A difficulty is chosen for one start, kept in the save, and changes the prices; winning earns its award.
class DifficultyTests : public testing::Test
{
protected:
    void SetUp() override
    {
        std::filesystem::remove_all(_userDir);
        std::filesystem::create_directories(_userDir);
        gCustomUserDataPath = _userDir;
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        ASSERT_TRUE(_context->Initialise());
    }

    void TearDown() override
    {
        _context.reset();
        gCustomUserDataPath = {};
        std::filesystem::remove_all(_userDir);
    }

    void start(Scenario::Difficulty difficulty)
    {
        const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
        Scenario::SetNextDifficulty(difficulty);
        ASSERT_TRUE(_context->LoadParkFromFile(path.string(), false, true));
        getGameState().scenarioFileName = "test_scenario.park";
        getGameState().park.companyValue = 1000.00_GBP;
    }

    int32_t awards()
    {
        ScenarioRepositoryScan();
        for (size_t i = 0; i < ScenarioRepositoryGetCount(); i++)
        {
            const auto* entry = ScenarioRepositoryGetByIndex(i);
            if (std::filesystem::path(entry->Path).filename() == "test_scenario.park")
                return entry->Awards;
        }
        return -1;
    }

    // One for each test, as they can run at the same time.
    std::string _userDir = (std::filesystem::temp_directory_path()
                            / (std::string("openrct2-difficulty-")
                               + testing::UnitTest::GetInstance()->current_test_info()->name()))
                               .string();
    std::unique_ptr<IContext> _context;
};

TEST_F(DifficultyTests, is_for_one_start_and_sets_prices)
{
    for (uint8_t i = 0; i < Scenario::kNumDifficulties; i++)
    {
        start(static_cast<Scenario::Difficulty>(i));
        EXPECT_EQ(static_cast<uint8_t>(getGameState().difficulty), i);
        EXPECT_EQ(GetPriceDifficultyPercent(), kPriceDifficultyPercent[i]);
    }
    const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
    ASSERT_TRUE(_context->LoadParkFromFile(path.string(), false, true));
    EXPECT_EQ(getGameState().difficulty, Scenario::Difficulty::normal);
}

TEST_F(DifficultyTests, is_kept_in_the_save)
{
    start(Scenario::Difficulty::hard);
    auto& gameState = getGameState();
    gameState.wereCheatsUsed = true;
    gameState.hasScenarioAward = true;
    const auto save = (std::filesystem::path(_userDir) / "saved.park").string();
    ParkFileExporter().Export(gameState, save, kParkFileSaveCompressionLevel);

    start(Scenario::Difficulty::casual);
    ASSERT_TRUE(_context->LoadParkFromFile(save));
    EXPECT_EQ(gameState.difficulty, Scenario::Difficulty::hard);
    EXPECT_TRUE(gameState.wereCheatsUsed);
    EXPECT_TRUE(gameState.hasScenarioAward);

    // A park from before there were difficulties
    start(Scenario::Difficulty::hard);
    const auto old = TestData::GetParkPath("bpb.sv6");
    ASSERT_TRUE(_context->LoadParkFromFile(old));
    EXPECT_EQ(gameState.difficulty, Scenario::Difficulty::normal);
    EXPECT_FALSE(gameState.wereCheatsUsed);
    EXPECT_FALSE(gameState.hasScenarioAward);
}

TEST_F(DifficultyTests, winning_earns_only_its_own_award)
{
    using enum Scenario::Difficulty;
    start(hard);
    EXPECT_EQ(awards(), 0);
    ScenarioSuccess(getGameState());
    EXPECT_TRUE(getGameState().hasScenarioAward);
    EXPECT_EQ(awards(), Scenario::AwardBit(hard));
    start(casual);
    EXPECT_FALSE(getGameState().hasScenarioAward);
    ScenarioSuccess(getGameState());
    EXPECT_EQ(awards(), Scenario::AwardBit(hard) | Scenario::AwardBit(casual));

    // Not with cheats, though the win still counts.
    start(easy);
    const auto cheat = GameActions::CheatSetAction(CheatType::winScenario);
    EXPECT_EQ(GameActions::ExecuteNested(&cheat, getGameState()).error, GameActions::Status::ok);
    EXPECT_NE(getGameState().scenarioCompletedCompanyValue, kMoney64Undefined);
    EXPECT_FALSE(getGameState().hasScenarioAward);
    EXPECT_EQ(awards(), Scenario::AwardBit(hard) | Scenario::AwardBit(casual));
}
