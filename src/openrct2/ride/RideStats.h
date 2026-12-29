/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "RideData.h"

#include <array>
#include <string>
#include <vector>

namespace OpenRCT2
{
    struct AdmissionExtra;
    struct Ride;

    // How the ratings of a ride came about, kept from the last time they were calculated. Not saved: the game works it out
    // again. All ratings are in hundredths.
    struct RideRatingsBreakdown
    {
        struct Step
        {
            RatingsModifierType type;
            int32_t threshold;
            std::array<int32_t, 3> change;

            bool operator==(const Step&) const = default;
        };
        std::array<int32_t, 3> base{};
        std::vector<Step> steps;
        std::array<int32_t, 3> tooIntense{};
        std::array<int32_t, 3> vehicle{};
        std::array<int32_t, 3> airTime{};
        std::array<int32_t, 3> plugin{};
        int32_t reversals{};
        int32_t coveredEighths{};
        int32_t sceneryItems{};

        bool operator==(const RideRatingsBreakdown&) const = default;
    };

    constexpr int32_t kRideMaxSceneryItems = 47;

    enum class RideNeed : uint8_t
    {
        none,
        unknown, // not tested yet
        met,
        missed,
        notNeeded, // some are dropped once the ride has an inversion
    };

    constexpr size_t kRideStatCount = 4;
    constexpr size_t kRideStatPrice = 3; // after excitement, intensity and nausea

    struct RideStatsLine
    {
        StringId label = kStringIdNone;
        std::string result;
        std::string needed;
        RideNeed need = RideNeed::none;
        // Hundredths of a rating, and of a pound for the price.
        std::array<int32_t, kRideStatCount> amounts{};
        // What scenery could add at most.
        std::array<int32_t, kRideStatCount> most{};
        // Counts together with the line before it, and has no amounts of its own.
        bool belongsToPrevious = false;
        bool isBase = false;
        // For the age of a ride.
        int32_t months = 0;
    };

    struct RideStats
    {
        bool hasRatings = false;
        std::vector<RideStatsLine> lines;
        // Below the lines: what failed requirements, too much intensity, the vehicle and so on change.
        std::vector<RideStatsLine> changes;
        int32_t needs = 0;
        int32_t needsMissed = 0;
        std::array<int32_t, kRideStatCount> missedAmounts{};
        std::array<int32_t, kRideStatCount> totals{};
    };

    // The lines and changes add up to the totals. For rides, not shops.
    RideStats GetRideStats(const Ride& ride);

    // Texts for the age take the number of months.
    StringId GetAdmissionExtraLabel(const AdmissionExtra& extra);
} // namespace OpenRCT2
