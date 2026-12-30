/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Money.hpp"
#include "RideRatings.h"

#include <array>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;
    struct Ride;

    // How much of the most guests accept a ticket costs, in percent. Choosing a difficulty for a scenario comes later; until
    // then every park plays as normal.
    enum class PriceDifficulty : uint8_t
    {
        casual,
        easy,
        normal,
        hard,
    };
    constexpr std::array<int32_t, 4> kPriceDifficultyPercent = { 75, 65, 55, 50 };
    PriceDifficulty GetPriceDifficulty();

    enum class AdmissionExtraType : uint8_t
    {
        newRide,
        age,
        sameType,
        stunt,
    };

    struct AdmissionExtra
    {
        AdmissionExtraType type;
        int32_t months; // the age, for the first two
        money64 amount;
    };

    // What a ticket is made of. The price per point is in hundredths of a pound and already holds the difficulty. Points times
    // price per point, to the nearest ten pence, are the amounts, and all amounts and extras together are the price.
    struct AdmissionPrice
    {
        std::array<int32_t, 3> maxPerPoint{};
        std::array<int32_t, 3> perPoint{};
        std::array<money64, 3> amounts{};
        std::vector<AdmissionExtra> extras;
        money64 total{};

        // What a change of the three ratings is worth, in hundredths of a pound.
        int32_t worth(const std::array<int32_t, 3>& change) const;
    };

    struct RideAgeFactor
    {
        int32_t months, multiplier, divisor, summand;
    };
    // How the age changes what a ride is worth. Being new is worth half as much as in the official game.
    RideAgeFactor GetRideAgeFactor(const Ride& ride);

    // Only switched off to play back recordings from the official game, where players set the price.
    extern bool gAutomaticRidePrices;

    // The game sets the price of rides; the player only that of shops, stalls, toilets and on-ride photos.
    bool RideHasAutomaticPrice(const Ride& ride);
    // Rides cost nothing where guests pay at the entrance.
    bool RideIsFree(const Ride& ride);

    // Only for a ride with ratings.
    AdmissionPrice RideCalculateAdmissionPrice(const Ride& ride, int32_t percent);
    AdmissionPrice RideCalculateAdmissionPrice(const Ride& ride);

    // The most a guest pays who did not pay for the entrance. Undefined while nobody knows what the ride is worth.
    money64 RideGetHighestAcceptedPrice(const Ride& ride);

    void RideUpdateAdmissionPrice(Ride& ride);
    void RideUpdateAdmissionPrices(GameState_t& gameState);
} // namespace OpenRCT2
