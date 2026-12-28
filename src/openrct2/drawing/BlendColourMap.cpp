/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "BlendColourMap.h"

#include "PaletteIndex.h"

#ifndef DISABLE_TTF

    #include "../core/EnumUtils.hpp"
    #include "Drawing.h"
    #include "Palette.h"
    #include "PaletteType.h"

    #include <cmath>
    #include <unordered_map>

namespace OpenRCT2::Drawing
{
    static BlendColourMapType _blendColourMap = {};

    static bool _blendColourMapInitialised = false;

    static PaletteIndex FindClosestPaletteIndex(uint8_t red, uint8_t green, uint8_t blue, int32_t hueWeight = 0)
    {
        PaletteIndex closest = PaletteIndex::pi255;
        int32_t closestDistance = INT32_MAX;

        for (auto i = PaletteIndex::transparent; i < PaletteIndex::waterWaves0; i = static_cast<PaletteIndex>(EnumValue(i) + 1))
        {
            const auto& paletteEntry = gPalette[EnumValue(i)];
            const int32_t dr = paletteEntry.red - red, dg = paletteEntry.green - green, db = paletteEntry.blue - blue;
            const int32_t hue = (dr - dg) * (dr - dg) + (dg - db) * (dg - db);
            const int32_t distance = dr * dr + dg * dg + db * db + hueWeight * hue;

            if (distance < closestDistance)
            {
                closest = i;
                closestDistance = distance;
            }
        }

        return closest;
    }

    static void InitBlendColourMap()
    {
        for (size_t i = 0; i < kGamePaletteSize; i++)
        {
            for (size_t j = i; j < kGamePaletteSize; j++)
            {
                uint8_t red = (gPalette[i].red + gPalette[j].red) / 2;
                uint8_t green = (gPalette[i].green + gPalette[j].green) / 2;
                uint8_t blue = (gPalette[i].blue + gPalette[j].blue) / 2;

                auto colour = FindClosestPaletteIndex(red, green, blue);
                _blendColourMap[i][j] = colour;
                _blendColourMap[j][i] = colour;
            }
        }
        _blendColourMapInitialised = true;
    }

    BlendColourMapType* GetBlendColourMap()
    {
        if (!_blendColourMapInitialised)
        {
            InitBlendColourMap();
        }
        return &_blendColourMap;
    }

    PaletteIndex BlendColours(const PaletteIndex paletteIndex1, const PaletteIndex paletteIndex2)
    {
        if (!_blendColourMapInitialised)
        {
            InitBlendColourMap();
        }
        return _blendColourMap[EnumValue(paletteIndex1)][EnumValue(paletteIndex2)];
    }

    PaletteIndex BlendColours(const PaletteIndex colour, const PaletteIndex background, const uint8_t coverage)
    {
        constexpr int32_t kSteps = 8;
        const int32_t step = std::lround(std::pow(coverage / 255.0, 0.75) * kSteps);
        if (step == 0)
            return background;
        if (step == kSteps)
            return colour;

        // Worked out when first needed: only a few pairs of colours ever meet in text.
        static std::unordered_map<uint32_t, PaletteIndex> _cache;
        const uint32_t key = (EnumValue(colour) << 16) | (EnumValue(background) << 8) | step;
        const auto [it, isNew] = _cache.try_emplace(key, colour);
        if (isNew)
        {
            const auto& front = gPalette[EnumValue(colour)];
            const auto& back = gPalette[EnumValue(background)];
            constexpr int32_t kHueWeight = 3;
            const auto mix = [step](int32_t a, int32_t b) {
                return static_cast<uint8_t>((a * step + b * (kSteps - step)) / kSteps);
            };
            it->second = FindClosestPaletteIndex(
                mix(front.red, back.red), mix(front.green, back.green), mix(front.blue, back.blue), kHueWeight);
        }
        return it->second;
    }
} // namespace OpenRCT2::Drawing
#else
namespace OpenRCT2::Drawing
{
    BlendColourMapType* GetBlendColourMap()
    {
        return nullptr;
    }
} // namespace OpenRCT2::Drawing
#endif
