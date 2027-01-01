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
#include <openrct2/interface/ScreenCoords.hpp>
#include <openrct2/localisation/StringIds.h>
#include <openrct2/scenario/ScenarioDifficulty.h>

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
}

// The awards for winning a scenario: a carousel horse, grander with each difficulty.
namespace OpenRCT2::Ui
{
    enum class AwardPicture : uint8_t
    {
        list,
        card,
        pale,
        result,
        count,
    };

    // The lights of an award twinkle: how long each of its pictures stays.
    constexpr int32_t kAwardFrameTicks = 2;

    ScreenSize GetAwardSize(AwardPicture picture);

    // `ticks`: the moment of its motion.
    void DrawAward(
        Drawing::RenderTarget& rt, Scenario::Difficulty difficulty, AwardPicture picture, const ScreenCoordsXY& pos,
        uint32_t ticks = 0);

    inline StringId GetDifficultyName(Scenario::Difficulty difficulty)
    {
        return STR_DIFFICULTY_CASUAL + static_cast<StringId>(difficulty);
    }
} // namespace OpenRCT2::Ui
