/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "TestData.h"

#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/actions/ride/RideSetPriceAction.h>
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/ride/RidePricing.h>
#include <openrct2/ride/RideStats.h>
#include <openrct2/world/Park.h>

using namespace OpenRCT2;

class RidePricingTests : public testing::Test
{
protected:
    std::unique_ptr<IContext> _context;

    void Load(const char* park)
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        ASSERT_TRUE(_context->Initialise());
        ASSERT_TRUE(_context->LoadParkFromFile(TestData::GetParkPath(park)));
    }

    void ChargeForRides()
    {
        auto& park = getGameState().park;
        park.flags.unset(ParkFlag::noMoney);
        park.flags.set(ParkFlag::freeEntry);
    }

    Ride& Find(std::string_view name)
    {
        for (auto& ride : RideManager(getGameState()))
        {
            if (ride.getName() == name)
                return ride;
        }
        throw std::runtime_error("no such ride");
    }

    // Everything the stats page shows adds up to what it says at the bottom.
    void CheckAllRides()
    {
        ChargeForRides();
        size_t measured = 0;
        for (auto& ride : RideManager(getGameState()))
        {
            RideRating::UpdateRide(ride);
            if (!ride.isRide() || !RideHasRatings(ride) || ride.ratingsBreakdown == nullptr)
                continue;
            measured++;
            const auto name = ride.getName();
            const auto stats = GetRideStats(ride);
            ASSERT_FALSE(stats.lines.empty()) << name;
            EXPECT_TRUE(stats.lines.front().isBase) << name;
            auto sum = stats.missedAmounts;
            int32_t missed = 0;
            for (const auto* part : { &stats.lines, &stats.changes })
            {
                for (const auto& line : *part)
                {
                    for (size_t i = 0; i < sum.size(); i++)
                        sum[i] += line.amounts[i];
                    missed += line.need == RideNeed::missed;
                    EXPECT_NE(line.need, RideNeed::unknown) << name;
                    EXPECT_TRUE(line.isBase || line.label != kStringIdNone) << name;
                }
            }
            EXPECT_EQ(sum, stats.totals) << name;
            EXPECT_EQ(missed, stats.needsMissed) << name;
            EXPECT_LE(stats.needsMissed, stats.needs) << name;

            RideUpdateAdmissionPrice(ride);
            EXPECT_EQ(ride.price[0] * 10, stats.totals[kRideStatPrice]) << name;

            // Guests accept the price at every difficulty.
            money64 last = kMoney64Undefined;
            for (const auto percent : kPriceDifficultyPercent)
            {
                const auto price = RideCalculateAdmissionPrice(ride, percent);
                money64 total = 0;
                for (size_t i = 0; i < price.amounts.size(); i++)
                    total += price.amounts[i];
                for (const auto& extra : price.extras)
                    total += extra.amount;
                EXPECT_EQ(total, price.total) << name;
                EXPECT_GE(price.total, 0) << name;
                EXPECT_LE(price.total, RideGetHighestAcceptedPrice(ride)) << name;
                if (last != kMoney64Undefined)
                {
                    EXPECT_LE(price.total, last) << name;
                }
                last = price.total;
            }

            // Working it out again after loading gives the same, and leaves the ride alone.
            const auto before = *ride.ratingsBreakdown;
            const auto ratings = ride.ratings;
            const auto value = ride.value;
            const auto status = ride.status;
            ride.ratingsBreakdown.reset();
            ride.ratings.excitement += 1;
            RideRating::EnsureBreakdown(ride);
            ASSERT_NE(ride.ratingsBreakdown, nullptr) << name;
            EXPECT_EQ(*ride.ratingsBreakdown, before) << name;
            EXPECT_EQ(ride.ratings.excitement, ratings.excitement + 1) << name;
            EXPECT_EQ(ride.value, value) << name;
            EXPECT_EQ(ride.status, status) << name;
            ride.ratings = ratings;
        }
        EXPECT_GT(measured, 50u);
    }
};

TEST_F(RidePricingTests, stats_add_up_bpb)
{
    Load("bpb.sv6");
    CheckAllRides();
}

TEST_F(RidePricingTests, stats_add_up_BigMap)
{
    Load("BigMapTest.sv6");
    CheckAllRides();
}

TEST_F(RidePricingTests, stats_add_up_EverythingPark)
{
    Load("EverythingPark.park");
    CheckAllRides();
}

TEST_F(RidePricingTests, price_is_points_times_price_per_point)
{
    Load("BigMapTest.sv6");
    ChargeForRides();
    auto& ride = Find("Microfobia");
    RideRating::UpdateRide(ride);
    ASSERT_EQ(ride.ratings, (RideRating::Tuple{ 626, 683, 382 }));

    const auto price = RideCalculateAdmissionPrice(ride, 75);
    EXPECT_EQ(price.maxPerPoint, (std::array<int32_t, 3>{ 102, 64, 16 }));
    EXPECT_EQ(price.perPoint, (std::array<int32_t, 3>{ 76, 48, 12 }));
    EXPECT_EQ(price.amounts, (std::array<money64, 3>{ 4.80_GBP, 3.30_GBP, 0.50_GBP }));
    ASSERT_EQ(price.extras.size(), 1u);
    EXPECT_EQ(price.extras[0].type, AdmissionExtraType::newRide);
    EXPECT_EQ(price.extras[0].amount, 0.80_GBP);
    EXPECT_EQ(price.total, 9.40_GBP);
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 65).total, 8.10_GBP);
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 55).total, 6.80_GBP);
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 50).total, 6.20_GBP);
    EXPECT_EQ(RideCalculateAdmissionPrice(ride).total, 6.80_GBP); // plays as normal

    // Older: the bonus goes, then a quarter of the price.
    ride.buildDate -= 20;
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 75).total, 8.60_GBP);
    ride.buildDate -= 20;
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 75).total, 6.50_GBP);
    ride.buildDate += 40;

    // A stunt adds half.
    getGameState().park.marketingOpportunities.rewards.push_back({ "tea", ride.id, 10, 10, {} });
    EXPECT_EQ(RideCalculateAdmissionPrice(ride, 75).total, 14.10_GBP);
}

// Half of what the official game gives, for as long.
TEST_F(RidePricingTests, new_ride_bonus)
{
    Load("BigMapTest.sv6");
    ChargeForRides();
    auto& ride = Find("Microfobia");
    ride.buildDate += ride.getAge();
    ASSERT_EQ(ride.getAge(), 0);
    for (int32_t month = 0; month < 16; month++)
    {
        RideRating::UpdateRide(ride);
        const auto full = month < 5 ? 3.00_GBP : (month < 13 ? 1.00_GBP : 0.00_GBP);
        const auto normal = month < 5 ? 1.70_GBP : (month < 13 ? 0.60_GBP : 0.00_GBP);
        const auto most = RideCalculateAdmissionPrice(ride, 100);
        const auto price = RideCalculateAdmissionPrice(ride);
        EXPECT_EQ(price.total, 6.20_GBP + normal) << month;
        ASSERT_EQ(price.extras.size(), full == 0 ? 0u : 1u) << month;
        if (full != 0)
        {
            EXPECT_EQ(price.extras[0].type, AdmissionExtraType::newRide);
            EXPECT_EQ(price.extras[0].months, month);
            EXPECT_EQ(price.extras[0].amount, normal) << month;
            EXPECT_EQ(most.extras[0].amount, full) << month;
        }
        EXPECT_LE(price.total, RideGetHighestAcceptedPrice(ride)) << month;
        ride.buildDate--;
    }
}

TEST_F(RidePricingTests, needs)
{
    Load("bpb.sv6");
    auto& ride = Find("Goldmine");
    RideRating::UpdateRide(ride);
    auto stats = GetRideStats(ride);
    EXPECT_EQ(stats.needs, 5);
    EXPECT_EQ(stats.needsMissed, 4);
    EXPECT_EQ(stats.missedAmounts[0], -536);
    EXPECT_EQ(stats.missedAmounts[1], -488);
    EXPECT_EQ(stats.missedAmounts[2], -343);
    const auto scenery = std::find_if(
        stats.lines.begin(), stats.lines.end(), [](const auto& line) { return line.most[0] != 0; });
    ASSERT_NE(scenery, stats.lines.end());
    EXPECT_EQ(scenery->amounts[0], 35);
    EXPECT_EQ(scenery->most[0], 59);

    // Before the first test only what is needed is known.
    ride.ratings.setNull();
    ride.flags.unset(RideFlag::tested);
    stats = GetRideStats(ride);
    EXPECT_FALSE(stats.hasRatings);
    EXPECT_EQ(stats.needs, 5);
    size_t unknown = 0;
    for (const auto& line : stats.lines)
    {
        unknown += line.need == RideNeed::unknown;
        EXPECT_TRUE(line.result.empty());
    }
    EXPECT_EQ(unknown, 5u);
}

TEST_F(RidePricingTests, the_game_sets_the_price)
{
    Load("BigMapTest.sv6");
    ChargeForRides();
    auto& gameState = getGameState();
    auto& ride = Find("Microfobia");
    RideRating::UpdateRide(ride);
    ride.price[0] = 0.10_GBP;
    RideUpdateAdmissionPrices(gameState);
    EXPECT_EQ(RideGetPrice(ride), 6.80_GBP);

    // Players cannot change it, but they can that of a photo.
    EXPECT_EQ(
        GameActions::RideSetPriceAction(ride.id, 1.00_GBP, true).Query(gameState, gameState.park).error,
        GameActions::Status::disallowed);
    EXPECT_EQ(
        GameActions::RideSetPriceAction(ride.id, 1.00_GBP, false).Query(gameState, gameState.park).error,
        GameActions::Status::ok);
    // Free until it has been tested.
    ride.ratings.setNull();
    RideUpdateAdmissionPrices(gameState);
    EXPECT_EQ(RideGetPrice(ride), 0);

    // Free where guests pay at the entrance.
    gameState.park.flags.unset(ParkFlag::freeEntry);
    gameState.park.flags.set(ParkFlag::unlockAllPrices);
    gameState.park.entranceFee = 10.00_GBP;
    RideUpdateAdmissionPrices(gameState);
    EXPECT_EQ(RideGetPrice(ride), 0);
}
