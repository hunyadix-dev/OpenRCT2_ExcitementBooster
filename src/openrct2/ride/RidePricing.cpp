/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RidePricing.h"

#include "../GameState.h"
#include "../management/MarketingOpportunity.h"
#include "../world/Park.h"
#include "Ride.h"
#include "RideData.h"
#include "RideManager.hpp"

#include <algorithm>

namespace OpenRCT2
{
    static constexpr int32_t kWeightUnit = 1024;       // the weights of a ride type are in these
    static constexpr int32_t kHundredthsPerMoney = 10; // money counts in ten pence
    static constexpr int32_t kAcceptedTimesWorth = 2;  // guests pay up to twice what a ride is worth

    static constexpr int64_t divideRounded(int64_t value, int64_t divisor)
    {
        return (value >= 0 ? value + divisor / 2 : value - divisor / 2) / divisor;
    }

    bool gAutomaticRidePrices = true;

    PriceDifficulty GetPriceDifficulty()
    {
        return PriceDifficulty::normal;
    }

    int32_t AdmissionPrice::worth(const std::array<int32_t, 3>& change) const
    {
        int64_t result = 0;
        for (size_t i = 0; i < change.size(); i++)
            result += static_cast<int64_t>(change[i]) * perPoint[i];
        return static_cast<int32_t>(divideRounded(result, 100));
    }

    RideAgeFactor GetRideAgeFactor(const Ride& ride)
    {
        // The summands are those of the official game.
        static constexpr auto kAgeTable = std::to_array<RideAgeFactor>({
            { 5, 1, 1, 30 },      // +30
            { 13, 1, 1, 10 },     // +10
            { 40, 1, 1, 0 },      // 1x
            { 64, 3, 4, 0 },      // 0.75x
            { 88, 9, 16, 0 },     // 0.56x
            { 104, 27, 64, 0 },   // 0.42x
            { 120, 81, 256, 0 },  // 0.32x
            { 128, 81, 512, 0 },  // 0.16x
            { 200, 81, 1024, 0 }, // 0.08x
            { 200, 9, 16, 0 },    // 0.56x "easter egg"
        });

        const int32_t monthsOld = getGameState().cheats.disableRideValueAging ? 0 : ride.getAge();
        const auto isYounger = [monthsOld](const RideAgeFactor& row) { return monthsOld < row.months; };
        const auto found = std::find_if(kAgeTable.begin(), kAgeTable.end(), isYounger);
        auto result = found != kAgeTable.end() ? *found : kAgeTable.back();
        if (gAutomaticRidePrices)
            result.summand /= 2;
        return result;
    }

    bool RideHasAutomaticPrice(const Ride& ride)
    {
        return gAutomaticRidePrices && ride.isRide();
    }

    bool RideIsFree(const Ride& ride)
    {
        const auto& park = getGameState().park;
        return park.flags.has(ParkFlag::noMoney) || !Park::RidePricesUnlocked(park) || Park::GetEntranceFee(park) > 0;
    }

    // Two or more rides of this type are open, which makes each of them worth less.
    static bool hasOpenSameType(const Ride& ride)
    {
        const auto rides = RideManager(getGameState());
        return std::count_if(
                   rides.begin(), rides.end(),
                   [&ride](const Ride& other) { return other.status == RideStatus::open && other.type == ride.type; })
            > 1;
    }

    static AdmissionPrice calculateAdmissionPrice(const Ride& ride, int32_t percent, bool hasSameType)
    {
        const auto& weights = ride.getRideTypeDescriptor().RatingsMultipliers;
        const std::array<int32_t, 3> weight = { weights.excitement, weights.intensity, weights.nausea };
        const std::array<int32_t, 3> points = { ride.ratings.excitement, ride.ratings.intensity, ride.ratings.nausea };
        // A weight is what a hundredth of a point is worth.
        constexpr int32_t kFull = kAcceptedTimesWorth * kHundredthsPerMoney * 100;

        AdmissionPrice result;
        for (size_t i = 0; i < points.size(); i++)
        {
            result.maxPerPoint[i] = static_cast<int32_t>(divideRounded(weight[i] * kFull, kWeightUnit));
            result.perPoint[i] = static_cast<int32_t>(
                divideRounded(static_cast<int64_t>(weight[i]) * kFull * percent, kWeightUnit * 100));
            // Points are in hundredths too.
            result.amounts[i] = divideRounded(static_cast<int64_t>(points[i]) * result.perPoint[i], 100 * kHundredthsPerMoney);
            result.total += result.amounts[i];
        }

        const auto add = [&result](AdmissionExtraType type, int32_t months, money64 amount) {
            if (amount == 0)
                return;
            result.extras.push_back({ type, months, amount });
            result.total += amount;
        };
        const auto age = GetRideAgeFactor(ride);
        const int32_t months = getGameState().cheats.disableRideValueAging ? 0 : ride.getAge();
        add(AdmissionExtraType::age, months, divideRounded(result.total * age.multiplier, age.divisor) - result.total);
        add(AdmissionExtraType::newRide, months, divideRounded(age.summand * kAcceptedTimesWorth * percent, 100));
        if (hasSameType)
            add(AdmissionExtraType::sameType, 0, -divideRounded(result.total, 4));
        if (MarketingOpportunityRideIsRewarded(ride))
            add(AdmissionExtraType::stunt, 0, divideRounded(result.total * (kOpportunityRideWorthPercent - 100), 100));
        return result;
    }

    AdmissionPrice RideCalculateAdmissionPrice(const Ride& ride, int32_t percent)
    {
        return calculateAdmissionPrice(ride, percent, hasOpenSameType(ride));
    }

    AdmissionPrice RideCalculateAdmissionPrice(const Ride& ride)
    {
        return RideCalculateAdmissionPrice(ride, kPriceDifficultyPercent[static_cast<size_t>(GetPriceDifficulty())]);
    }

    money64 RideGetHighestAcceptedPrice(const Ride& ride)
    {
        const auto worth = MarketingOpportunityRideWorth(ride);
        if (worth == kRideValueUndefined)
            return kMoney64Undefined;
        if (!RideHasAutomaticPrice(ride) || !RideHasRatings(ride))
            return worth * kAcceptedTimesWorth;
        // The worth is rounded down several times on its way, which would make guests refuse the price of a cheap ride.
        return RideCalculateAdmissionPrice(ride, 100).total;
    }

    static void updateAdmissionPrice(Ride& ride, bool hasSameType)
    {
        if (!RideHasAutomaticPrice(ride))
            return;

        // Who tests a new ride gets in for free.
        money64 price = 0;
        if (!RideIsFree(ride) && RideHasRatings(ride))
        {
            const auto percent = kPriceDifficultyPercent[static_cast<size_t>(GetPriceDifficulty())];
            price = calculateAdmissionPrice(ride, percent, hasSameType).total;
        }
        if (ride.price[0] == price)
            return;
        ride.price[0] = price;
        ride.windowInvalidateFlags.set(RideInvalidateFlag::income, RideInvalidateFlag::ratings);
    }

    void RideUpdateAdmissionPrices(GameState_t& gameState)
    {
        std::array<uint16_t, RIDE_TYPE_COUNT> open{};
        const auto rides = RideManager(gameState);
        for (const auto& ride : rides)
        {
            if (ride.status == RideStatus::open && ride.type < RIDE_TYPE_COUNT)
                open[ride.type]++;
        }
        for (auto& ride : rides)
        {
            if (ride.type < RIDE_TYPE_COUNT)
                updateAdmissionPrice(ride, open[ride.type] > 1);
        }
    }

    void RideUpdateAdmissionPrice(Ride& ride)
    {
        updateAdmissionPrice(ride, hasOpenSameType(ride));
    }
} // namespace OpenRCT2
