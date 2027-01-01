/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ScenarioAward.h"

#include <array>
#include <openrct2/Context.h>
#include <openrct2/PlatformEnvironment.h>
#include <openrct2/core/EnumUtils.hpp>
#include <openrct2/core/Path.hpp>
#include <openrct2/drawing/FullColour.h>
#include <string>
#include <vector>

namespace OpenRCT2::Ui
{
    struct PictureKind
    {
        const char* name;
        ScreenSize size;
    };

    // As in data/awards
    static constexpr std::array<PictureKind, EnumValue(AwardPicture::count)> kPictures = { {
        { "list", { 96, 93 } },
        { "card", { 160, 154 } },
        { "pale", { 160, 154 } },
        { "result", { 160, 160 } },
    } };
    static constexpr std::array<const char*, Scenario::kNumDifficulties> kFiles = { "casual", "easy", "normal", "hard" };

    using Frames = std::vector<Drawing::FullColourImage>;

    static const Frames& GetFrames(Scenario::Difficulty difficulty, AwardPicture picture)
    {
        // Loaded when they are first needed. Empty if the file is missing.
        static std::array<std::optional<Frames>, EnumValue(AwardPicture::count) * Scenario::kNumDifficulties> cache;
        auto& frames = cache[EnumValue(difficulty) * EnumValue(AwardPicture::count) + EnumValue(picture)];
        if (!frames.has_value())
        {
            const auto& kind = kPictures[EnumValue(picture)];
            const auto file = std::string(kFiles[EnumValue(difficulty)]) + "-" + kind.name + ".png";
            const auto folder = GetContext()->GetPlatformEnvironment().GetDirectoryPath(DirBase::openrct2);
            frames = Drawing::LoadFullColourFrames(Path::Combine(folder, u8"awards", file), kind.size.width).value_or(Frames{});
        }
        return *frames;
    }

    ScreenSize GetAwardSize(AwardPicture picture)
    {
        return kPictures[EnumValue(picture)].size;
    }

    void DrawAward(
        Drawing::RenderTarget& rt, Scenario::Difficulty difficulty, AwardPicture picture, const ScreenCoordsXY& pos,
        uint32_t ticks)
    {
        const auto& frames = GetFrames(difficulty, picture);
        if (!frames.empty())
            Drawing::DrawFullColourImage(rt, frames[(ticks / kAwardFrameTicks) % frames.size()], pos);
    }
} // namespace OpenRCT2::Ui
