/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <cstdint>

namespace OpenRCT2::Scenario
{
    // Chosen once, when a scenario starts. So far it only changes prices: see kPriceDifficultyPercent.
    enum class Difficulty : uint8_t
    {
        casual,
        easy,
        normal,
        hard,
    };
    constexpr uint8_t kNumDifficulties = 4;

    // The awards of a scenario are a set with a bit for each difficulty it was won on.
    constexpr uint8_t AwardBit(Difficulty difficulty)
    {
        return 1 << static_cast<uint8_t>(difficulty);
    }

    // For the next scenario to begin; those after it are normal again.
    void SetNextDifficulty(Difficulty difficulty);
} // namespace OpenRCT2::Scenario
