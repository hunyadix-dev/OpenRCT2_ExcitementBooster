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
#include <gtest/gtest.h>
#include <limits>
#include <memory>
#include <openrct2/Context.h>
#include <openrct2/Date.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/ParkImporter.h>
#include <openrct2/core/MemoryStream.h>
#include <openrct2/entity/Guest.h>
#include <openrct2/management/Award.h>
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTreeLayout.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/park/ParkFile.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/world/Map.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/Scenery.h>
#include <openrct2/world/ScenerySelection.h>
#include <openrct2/world/tile_element/SmallSceneryElement.h>
#include <openrct2/world/tile_element/SurfaceElement.h>
#include <openrct2/world/tile_element/TileElement.h>
#include <set>

using namespace OpenRCT2;

// A small park with one ferris wheel. "tea" and "lamplight" are won with one;
// "woods" is not.
class MarketingOpportunityTests : public testing::Test
{
protected:
    std::unique_ptr<IContext> _context;

    void SetUp() override
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        ASSERT_TRUE(_context->Initialise());
        auto importer = ParkImporter::CreateS6(_context->GetObjectRepository());
        auto result = importer->LoadSavedGame(TestData::GetParkPath("small_park_with_ferris_wheel.sv6").c_str(), false);
        _context->GetObjectManager().LoadObjects(result.RequiredObjects);
        importer->Import(getGameState());
        state() = {};
        wheel().status = RideStatus::open;
        getGameState().date = Date::FromYMD(0, MONTH_MARCH, 0); // no offers on this day
    }

    static MarketingOpportunityState& state()
    {
        return getGameState().park.marketingOpportunities;
    }

    static Ride& wheel()
    {
        for (auto& ride : RideManager(getGameState()))
        {
            if (ride.type == RIDE_TYPE_FERRIS_WHEEL)
                return ride;
        }
        throw std::runtime_error("no ferris wheel");
    }

    static MarketingOpportunityProgress measure(size_t index = 0)
    {
        return MarketingOpportunityMeasure(getGameState(), state().open)[index];
    }

    static size_t requirement(std::string_view key, OpportunityRequirementKind kind)
    {
        const auto requirements = MarketingOpportunityFind(key)->requirements;
        return std::find_if(requirements.begin(), requirements.end(), [kind](const auto& r) { return r.kind == kind; })
            - requirements.begin();
    }

    // Any loaded scenery the requirement accepts.
    static ObjectEntryIndex acceptedScenery(const OpportunityRequirement& requirement)
    {
        for (const auto id : requirement.objects)
        {
            const auto index = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(id);
            if (index != kObjectEntryIndexNull)
                return index;
        }
        return kObjectEntryIndexNull;
    }

    static void place(const TileCoordsXY& tile, ObjectEntryIndex entry, int32_t raisedBy = 0, bool ghost = false)
    {
        const auto z = MapGetSurfaceElementAt(tile)->getBaseZ() + raisedBy;
        auto* scenery = TileElementInsert<SmallSceneryElement>({ tile.toCoordsXY(), z }, 0b1111);
        ASSERT_NE(scenery, nullptr);
        scenery->setEntryIndex(entry);
        scenery->setGhost(ghost);
        scenery->setClearanceZ(z + 16);
    }

    static TileCoordsXY wheelTile()
    {
        return TileCoordsXY(wheel().getStation().start);
    }
};

TEST_F(MarketingOpportunityTests, definitions_are_sound)
{
    std::set<std::string_view> keys;
    EXPECT_EQ(MarketingOpportunityDefinitions().size(), 40u);
    for (const auto& definition : MarketingOpportunityDefinitions())
    {
        EXPECT_TRUE(keys.insert(definition.key).second) << definition.key;
        EXPECT_FALSE(definition.story.empty());
        ASSERT_FALSE(definition.rides.empty()) << definition.key;
        for (const auto id : definition.rides)
            EXPECT_GE(ResearchLayoutFindSlot(Research::EntryType::ride, kRideTypeNull, id), 0) << definition.key << " " << id;
        ASSERT_FALSE(definition.requirements.empty()) << definition.key;
        for (const auto& requirement : definition.requirements)
        {
            EXPECT_GT(requirement.min, 0);
            EXPECT_LE(requirement.min, requirement.max);
            if (requirement.kind == OpportunityRequirementKind::stall)
            {
                for (const auto id : requirement.objects)
                    EXPECT_GE(ResearchLayoutFindSlot(Research::EntryType::ride, kRideTypeNull, id), 0) << id;
            }
        }
    }
}

TEST_F(MarketingOpportunityTests, offer_picks_amounts_and_keeps_the_limit)
{
    const auto definitions = MarketingOpportunityDefinitions();
    for (size_t i = 0; i < 5; i++)
        MarketingOpportunityOffer(getGameState(), definitions[i]);
    ASSERT_EQ(state().open.size(), kOpportunityMaxOpen);
    EXPECT_EQ(state().open.back().key, definitions[4].key);
    for (const auto& opportunity : state().open)
    {
        const auto* definition = MarketingOpportunityFind(opportunity.key);
        ASSERT_EQ(opportunity.amounts.size(), definition->requirements.size());
        for (size_t i = 0; i < opportunity.amounts.size(); i++)
        {
            EXPECT_GE(opportunity.amounts[i], definition->requirements[i].min);
            EXPECT_LE(opportunity.amounts[i], definition->requirements[i].max);
        }
    }
}

TEST_F(MarketingOpportunityTests, only_suitable_rides_count)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("woods"));
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("lamplight"));
    EXPECT_TRUE(measure(0).rideId.IsNull());
    EXPECT_EQ(measure(1).rideId, wheel().id);
}

TEST_F(MarketingOpportunityTests, counts_scenery_within_reach)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("lamplight"));
    const auto trees = requirement("lamplight", OpportunityRequirementKind::tree);
    state().open[0].amounts[trees] = 200;
    const auto entry = acceptedScenery(MarketingOpportunityFind("lamplight")->requirements[trees]);
    ASSERT_NE(entry, kObjectEntryIndexNull);
    const auto before = measure().counts[trees];

    const auto area = MarketingOpportunityArea(getGameState(), wheel().id);
    int32_t minX = std::numeric_limits<int32_t>::max();
    for (const auto& tile : area)
        minX = std::min(minX, tile.x);
    const TileCoordsXY edge{ minX, wheelTile().y };
    ASSERT_GT(minX, 1); // otherwise the map ends before the reach does

    place(edge, entry);
    EXPECT_EQ(measure().counts[trees], before + 1);
    place({ edge.x - 1, edge.y }, entry); // one tile too far
    EXPECT_EQ(measure().counts[trees], before + 1);
    place(edge, entry, 0, true); // not built yet
    EXPECT_EQ(measure().counts[trees], before + 1);
}

TEST_F(MarketingOpportunityTests, planting_has_to_stand_on_the_ground)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    const auto planting = requirement("tea", OpportunityRequirementKind::groundPlanting);
    state().open[0].amounts[planting] = 200;
    const auto entry = acceptedScenery(MarketingOpportunityFind("tea")->requirements[planting]);
    ASSERT_NE(entry, kObjectEntryIndexNull);
    const auto before = measure().counts[planting];
    const TileCoordsXY tile{ wheelTile().x - 5, wheelTile().y };
    place(tile, entry, 64);
    EXPECT_EQ(measure().counts[planting], before);
    place(tile, entry);
    EXPECT_EQ(measure().counts[planting], before + 1);
}

TEST_F(MarketingOpportunityTests, won_only_with_an_open_ride_and_stays_won)
{
    // Ask for nothing but the ride, and see that the ride has to be open.
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("lamplight"));
    auto progress = measure();
    for (size_t i = 0; i < progress.counts.size(); i++)
        progress.counts[i] = state().open[0].amounts[i];
    EXPECT_TRUE(progress.isComplete(state().open[0]));
    progress.rideOpen = false;
    EXPECT_FALSE(progress.isComplete(state().open[0]));

    // Nothing of what it needs is there, but once won that no longer matters.
    MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
    ASSERT_EQ(state().rewards.size(), 1u);
    // The guests come for four months, the income lasts a park year.
    auto& park = getGameState().park;
    wheel().value = 2.00_GBP;
    for (int32_t day = 1; day <= kOpportunityDaysIncome; day++)
    {
        EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), day <= kOpportunityDaysGuests ? 800u : 640u);
        EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), 3.00_GBP);
        ASSERT_EQ(state().rewards.size(), 1u);
        MarketingOpportunityDayUpdate(getGameState());
    }
    EXPECT_TRUE(state().rewards.empty());
    EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), 2.00_GBP);
}

TEST_F(MarketingOpportunityTests, a_waiting_guest_bonus_keeps_its_days)
{
    for (const auto* key : { "tea", "lamplight", "pumpkin", "woods" })
    {
        MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind(key));
        MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
    }
    EXPECT_EQ(MarketingOpportunityBringsGuests(state()), (std::vector<bool>{ true, true, true, false }));
    for (int32_t day = 0; day < kOpportunityDaysGuests; day++)
    {
        EXPECT_EQ(state().rewards[3].guestDaysLeft, kOpportunityDaysGuests);
        MarketingOpportunityDayUpdate(getGameState());
    }
    EXPECT_EQ(MarketingOpportunityBringsGuests(state()), (std::vector<bool>{ false, false, false, true }));
    EXPECT_EQ(state().rewards[3].incomeDaysLeft, kOpportunityDaysIncome - kOpportunityDaysGuests);
}

TEST_F(MarketingOpportunityTests, the_ticket_price_goes_up_and_down_again)
{
    auto& park = getGameState().park;
    park.flags.unset(ParkFlag::noMoney);
    park.flags.set(ParkFlag::unlockAllPrices);
    // Wins at a price, changes it to another meanwhile, and returns what the
    // end makes of it.
    const auto after = [&](money64 price, money64 raised, money64 changedTo) {
        state() = {};
        wheel().price[0] = price;
        MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
        MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
        EXPECT_EQ(wheel().price[0], raised);
        wheel().price[0] = changedTo;
        state().rewards[0].incomeDaysLeft = 1;
        MarketingOpportunityDayUpdate(getGameState());
        return wheel().price[0];
    };
    EXPECT_EQ(after(2.00_GBP, 3.00_GBP, 3.00_GBP), 2.00_GBP);
    EXPECT_EQ(after(2.00_GBP, 3.00_GBP, 6.00_GBP), 4.00_GBP);     // raised further
    EXPECT_EQ(after(2.00_GBP, 3.00_GBP, 2.50_GBP), 2.00_GBP);     // not below before
    EXPECT_EQ(after(2.00_GBP, 3.00_GBP, 1.00_GBP), 1.00_GBP);     // lowered: kept
    EXPECT_EQ(after(0.00_GBP, 0.00_GBP, 0.00_GBP), 0.00_GBP);     // stays free
    EXPECT_EQ(after(18.00_GBP, 20.00_GBP, 20.00_GBP), 18.00_GBP); // the most

    // Where rides are free because the entrance is paid, there is no price.
    park.flags.unset(ParkFlag::unlockAllPrices, ParkFlag::freeEntry);
    EXPECT_EQ(after(2.00_GBP, 2.00_GBP, 2.00_GBP), 2.00_GBP);

    // Without money, only the guests are left.
    park.flags.set(ParkFlag::noMoney);
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
    EXPECT_EQ(state().rewards.back().incomeDaysLeft, 0);
    EXPECT_EQ(state().rewards.back().guestDaysLeft, kOpportunityDaysGuests);
}

TEST_F(MarketingOpportunityTests, counts_for_rides_that_are_not_open)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("lamplight"));
    const auto open = MarketingOpportunityMeasureRides(getGameState(), state().open)[0];
    ASSERT_EQ(open.size(), 1u);
    EXPECT_TRUE(open[0].rideOpen);
    for (const auto status : { RideStatus::closed, RideStatus::testing })
    {
        wheel().status = status;
        const auto rides = MarketingOpportunityMeasureRides(getGameState(), state().open)[0];
        ASSERT_EQ(rides.size(), 1u);
        EXPECT_EQ(rides[0].rideId, wheel().id);
        EXPECT_FALSE(rides[0].rideOpen);
        EXPECT_EQ(rides[0].counts, open[0].counts);
    }

    // Without any ride there is still something to show.
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("woods"));
    const auto none = MarketingOpportunityMeasureRides(getGameState(), state().open)[1];
    ASSERT_EQ(none.size(), 1u);
    EXPECT_TRUE(none[0].rideId.IsNull());
    EXPECT_EQ(none[0].counts.size(), state().open[1].amounts.size());
}

TEST_F(MarketingOpportunityTests, sources_take_turns)
{
    const auto definitions = MarketingOpportunityDefinitions();
    MarketingOpportunityOffer(getGameState(), definitions[0]);
    auto source = state().open.back().source;
    EXPECT_LT(source, kOpportunitySources);
    EXPECT_EQ(state().open.back().month, MONTH_MARCH);
    for (size_t i = 1; i < 10; i++)
    {
        MarketingOpportunityOffer(getGameState(), definitions[i]);
        source = (source + 1) % kOpportunitySources;
        EXPECT_EQ(state().open.back().source, source);
    }
    MarketingOpportunityFulfil(getGameState(), state().open.size() - 1, wheel().id);
    EXPECT_EQ(state().rewards[0].source, source);
    EXPECT_EQ(state().rewards[0].month, MONTH_MARCH);
}

TEST_F(MarketingOpportunityTests, tells_when_the_next_one_comes)
{
    auto& date = getGameState().date;
    date = Date::FromYMD(0, MONTH_MARCH, kOpportunityOfferDay - 1);
    EXPECT_EQ(MarketingOpportunityDaysUntilOffer(getGameState()), 1);
    date = Date::FromYMD(0, MONTH_MARCH, kOpportunityOfferDay); // came today
    EXPECT_EQ(
        MarketingOpportunityDaysUntilOffer(getGameState()),
        Date::GetDaysInMonth(MONTH_MARCH) + Date::GetDaysInMonth(MONTH_APRIL));
    date = Date::FromYMD(0, MONTH_OCTOBER, 0); // over the end of the year
    EXPECT_EQ(MarketingOpportunityDaysUntilOffer(getGameState()), Date::GetDaysInMonth(MONTH_OCTOBER) + kOpportunityOfferDay);
}

TEST_F(MarketingOpportunityTests, every_win_starts_its_reward)
{
    for (const auto* key : { "tea", "lamplight", "pumpkin", "woods" })
    {
        MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind(key));
        MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
    }
    EXPECT_TRUE(state().open.empty());
    ASSERT_EQ(state().rewards.size(), 4u);
    EXPECT_EQ(state().rewards[3].key, "woods");
    EXPECT_EQ(state().rewards[3].guestDaysLeft, kOpportunityDaysGuests);
    EXPECT_EQ(state().rewards[3].incomeDaysLeft, kOpportunityDaysIncome);
}

TEST_F(MarketingOpportunityTests, guest_boosts_multiply)
{
    auto& park = getGameState().park;
    EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), 640u);
    state().rewards.push_back({ "tea", wheel().id, 10, 10, {} });
    EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), 800u);
    state().rewards.push_back({ "lamplight", wheel().id, 10, 10, {} });
    EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), 1000u);
    state().rewards.push_back({ "pumpkin", wheel().id, 10, 10, {} });
    EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), 1250u);

    // Three is the most.
    state().rewards.push_back({ "woods", wheel().id, 10, 10, {} });
    EXPECT_EQ(MarketingOpportunityApplyGuestBoost(park, 640), 1250u);
}

TEST_F(MarketingOpportunityTests, guests_find_the_ride_worth_more)
{
    auto& park = getGameState().park;
    park.flags.unset(ParkFlag::noMoney);
    park.flags.set(ParkFlag::unlockAllPrices);
    wheel().value = 2.00_GBP;
    EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), 2.00_GBP);
    state().rewards.push_back({ "tea", wheel().id, 10, 10, {} });
    EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), 3.00_GBP);

    // A ride without a value yet has none to raise.
    wheel().value = kRideValueUndefined;
    EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), kRideValueUndefined);
    wheel().value = 2.00_GBP;

    // Guests turn away above twice the worth: 4.00 normally, 6.00 with the
    // reward.
    if (getGameState().peepSpawns.empty())
        getGameState().peepSpawns.push_back({ CoordsXYZD{ wheelTile().toCoordsXY(), 112, 0 } });
    auto* guest = Park::GenerateGuest();
    ASSERT_NE(guest, nullptr);
    guest->outsideOfPark = false;
    guest->peepFlags = {};
    guest->cashInPocket = 100.00_GBP;
    guest->intensity = IntensityRange(0, 15);
    guest->nauseaTolerance = PeepNauseaTolerance::high;
    guest->previousRide = RideId::GetNull();
    getGameState().cheats.ignoreRideIntensity = true;
    const auto goesAt = [&](money64 price) {
        wheel().price[0] = price;
        for (int32_t i = 0; i < 50; i++)
        {
            if (guest->shouldGoOnRide(wheel(), StationIndex::FromUnderlying(0), false, true))
                return true;
        }
        return false;
    };
    EXPECT_TRUE(goesAt(5.90_GBP));
    EXPECT_FALSE(goesAt(6.10_GBP));

    // A demolished ride's number may be given to a new ride, which must not
    // inherit the bonus.
    MarketingOpportunityRideDemolished(park, wheel().id);
    EXPECT_EQ(MarketingOpportunityRideWorth(wheel()), 2.00_GBP);
    EXPECT_FALSE(goesAt(5.90_GBP));
    EXPECT_TRUE(goesAt(3.90_GBP));
    getGameState().cheats.ignoreRideIntensity = false;
}

TEST_F(MarketingOpportunityTests, a_new_one_every_second_month)
{
    // Two park years, day by day. None are won, so the oldest has to be gone in
    // time.
    size_t offers = 0;
    for (int32_t month = 0; month < 2 * MONTH_COUNT; month++)
    {
        for (int32_t day = 0; day < Date::GetDaysInMonth(month % MONTH_COUNT); day++)
        {
            getGameState().date = Date::FromYMD(month / MONTH_COUNT, month % MONTH_COUNT, day);
            ASSERT_EQ(getGameState().date.GetDay(), day);
            const auto newest = state().history;
            MarketingOpportunityDayUpdate(getGameState());
            EXPECT_LE(state().open.size(), kOpportunityMaxOpen);
            if (state().history == newest)
                continue;
            EXPECT_EQ(day, kOpportunityOfferDay);
            EXPECT_EQ(month % 2, 0);
            EXPECT_TRUE(MarketingOpportunityIsPossible(getGameState(), *MarketingOpportunityFind(state().open.back().key)));
            offers++;
        }
    }
    EXPECT_EQ(offers, 1u * MONTH_COUNT);
}

TEST_F(MarketingOpportunityTests, awards_have_no_limit)
{
    auto& park = getGameState().park;
    park.flags.set(ParkFlag::parkOpen);

    // Four that are there to stay do not keep others away.
    park.currentAwards = { { 5000, AwardType::mostTidy },
                           { 5000, AwardType::bestFood },
                           { 5000, AwardType::bestToilets },
                           { 5000, AwardType::bestStaff } };
    size_t most = 0;
    for (int32_t month = 0; month < 500; month++)
    {
        AwardUpdateAll();
        most = std::max(most, park.currentAwards.size());
    }
    EXPECT_GT(most, 4u);

    // Normally there is one a month at most, for five months.
    park.currentAwards.clear();
    for (int32_t month = 0; month < 500; month++)
    {
        AwardUpdateAll();
        ASSERT_LE(park.currentAwards.size(), 5u);
    }
}

TEST_F(MarketingOpportunityTests, needs_nothing_the_scenario_forbids)
{
    const auto& definition = *MarketingOpportunityFind("lamplight");
    ASSERT_TRUE(MarketingOpportunityIsPossible(getGameState(), definition));
    for (const auto id : definition.requirements[requirement("lamplight", OpportunityRequirementKind::tree)].objects)
    {
        const auto index = GetContext()->GetObjectManager().GetLoadedObjectEntryIndex(id);
        if (index != kObjectEntryIndexNull)
            SetSceneryItemRestricted({ SCENERY_TYPE_SMALL, index }, true);
    }
    EXPECT_FALSE(MarketingOpportunityIsPossible(getGameState(), definition));
    ClearRestrictedScenery();
}

TEST_F(MarketingOpportunityTests, adapts_what_older_versions_saved)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    state().open[0].daysLeft = 400;
    state().rewards.push_back({ "renamed since", wheel().id, 50, 100, {} });
    state().rewards.push_back({ "lamplight", wheel().id, 50, 100, {} });
    MarketingOpportunityValidate(state());
    ASSERT_EQ(state().open.size(), 1u);
    EXPECT_EQ(state().open[0].daysLeft, kOpportunityDaysOpen);
    ASSERT_EQ(state().rewards.size(), 1u);
    EXPECT_EQ(state().rewards[0].key, "lamplight");
    EXPECT_EQ(state().rewards[0].guestDaysLeft, 50);
}

TEST_F(MarketingOpportunityTests, one_reward_per_ride_type)
{
    const auto& lamplight = *MarketingOpportunityFind("lamplight");
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    MarketingOpportunityFulfil(getGameState(), 0, wheel().id);
    ASSERT_EQ(state().rewards.size(), 1u);
    ASSERT_FALSE(state().rewards[0].rideType.empty());

    // The wheel no longer counts, and the page can say why.
    MarketingOpportunityOffer(getGameState(), lamplight);
    EXPECT_TRUE(measure().rideId.IsNull());
    EXPECT_TRUE(measure().rideTypeRewarded);

    // Nor would a new wheel in its place.
    MarketingOpportunityRideDemolished(getGameState().park, wheel().id);
    EXPECT_TRUE(measure().rideId.IsNull());

    // Until the reward ends.
    state().rewards.clear();
    EXPECT_EQ(measure().rideId, wheel().id);
    EXPECT_FALSE(measure().rideTypeRewarded);

    // Parks saved before the type was have only the ride to go by.
    state().rewards.push_back({ "tea", wheel().id, 10, 10, {} });
    EXPECT_TRUE(measure().rideId.IsNull());
}

TEST_F(MarketingOpportunityTests, not_offered_when_only_a_rewarded_type_could_win)
{
    // Leave the wheel as the only ride the park can have.
    for (auto* items : { &getGameState().researchItemsInvented, &getGameState().researchItemsUninvented })
    {
        std::erase_if(*items, [](const ResearchItem& item) {
            return item.type == Research::EntryType::ride && item.baseRideType != RIDE_TYPE_FERRIS_WHEEL;
        });
    }
    const auto& lamplight = *MarketingOpportunityFind("lamplight");
    ASSERT_TRUE(MarketingOpportunityIsPossible(getGameState(), lamplight));

    MarketingOpportunityOffer(getGameState(), lamplight);
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    MarketingOpportunityFulfil(getGameState(), 1, wheel().id);
    EXPECT_FALSE(MarketingOpportunityIsPossible(getGameState(), lamplight));
    EXPECT_EQ(state().open.size(),
              1u); // what is already on offer stays, for when the reward ends
    EXPECT_EQ(state().rewards.size(), 1u);
}

TEST_F(MarketingOpportunityTests, saved_and_loaded)
{
    MarketingOpportunityOffer(getGameState(), *MarketingOpportunityFind("tea"));
    state().open[0].daysLeft = 77;
    state().open.push_back({ "an opportunity that was removed", { 1, 2 }, 5, 0, 0 });
    state().rewards.push_back({ "lamplight", wheel().id, 33, 144, "some ride", 5, MONTH_JULY, 2.00_GBP, 3.00_GBP });
    const auto nextSource = state().nextSource;
    const auto source = state().open[0].source;
    const auto amounts = state().open[0].amounts;
    const auto rideId = wheel().id;

    MemoryStream stream;
    ParkFileExporter exporter;
    exporter.Export(getGameState(), stream, kParkFileSaveCompressionLevel);
    state() = {};
    stream.SetPosition(0);
    auto importer = ParkImporter::CreateParkFile(_context->GetObjectRepository());
    auto result = importer->LoadFromStream(&stream, false);
    _context->GetObjectManager().LoadObjects(result.RequiredObjects);
    importer->Import(getGameState());

    ASSERT_EQ(state().open.size(), 1u);
    EXPECT_EQ(state().open[0].key, "tea");
    EXPECT_EQ(state().open[0].amounts, amounts);
    EXPECT_EQ(state().open[0].daysLeft, 77);
    ASSERT_EQ(state().rewards.size(), 1u);
    EXPECT_EQ(state().rewards[0].rideId, rideId);
    EXPECT_EQ(state().rewards[0].guestDaysLeft, 33);
    EXPECT_EQ(state().rewards[0].incomeDaysLeft, 144);
    EXPECT_EQ(state().rewards[0].source, 5);
    EXPECT_EQ(state().rewards[0].month, MONTH_JULY);
    EXPECT_EQ(state().rewards[0].priceBefore, 2.00_GBP);
    EXPECT_EQ(state().rewards[0].priceRaised, 3.00_GBP);
    EXPECT_EQ(state().open[0].source, source);
    EXPECT_EQ(state().open[0].month, MONTH_MARCH);
    EXPECT_EQ(state().nextSource, nextSource);
    EXPECT_EQ(state().rewards[0].rideType, "some ride");
    ASSERT_EQ(state().history.size(), 1u);
}
