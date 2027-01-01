/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../interface/ScreenCoords.hpp"
#include "PaletteType.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Pictures with all colours and soft edges, in a game that draws with 256 colours.
//
// Such a picture is drawn twice: with the nearest palette colours, as everything else, and with its true colours into a
// layer beside the screen. When the screen is shown, a true colour takes the place of its palette colour, but only where
// that palette colour is still there: whatever was drawn over the picture since stays over it.
namespace OpenRCT2::Drawing
{
    enum class PaletteIndex : uint8_t;
    struct RenderTarget;

    struct FullColourImage
    {
        int32_t width{};
        int32_t height{};
        std::vector<BGRAColour> pixels;
    };

    class FullColourLayer
    {
    private:
        struct Pixel
        {
            BGRAColour colour; // alpha is 0 where there is none
            PaletteIndex nearest{};
        };

        std::vector<Pixel> _pixels;
        int32_t _width{};
        int32_t _height{};
        ScreenRect _used{ 0, 0, 0, 0 }; // the end is exclusive

    public:
        void resize(int32_t width, int32_t height);
        void draw(RenderTarget& rt, const PaletteIndex* screen, const FullColourImage& image, const ScreenCoordsXY& pos);

        // Before this part of the screen is drawn again. The end is exclusive.
        void forget(int32_t left, int32_t top, int32_t right, int32_t bottom);

        bool isEmpty() const
        {
            return _used.getLeft() >= _used.getRight();
        }

        // Calls `put(x, y, colour)` for every true colour that is still to be seen.
        template<typename TPut>
        void show(const PaletteIndex* screen, TPut&& put)
        {
            bool any = false;
            for (int32_t y = _used.getTop(); y < _used.getBottom(); y++)
            {
                for (int32_t x = _used.getLeft(); x < _used.getRight(); x++)
                {
                    const auto& pixel = _pixels[y * _width + x];
                    if (pixel.colour.alpha != 0 && pixel.nearest == screen[y * _width + x])
                    {
                        put(x, y, pixel.colour);
                        any = true;
                    }
                }
            }
            if (!any)
                clear();
        }

    private:
        void clear();
    };

    // From a file with the frames side by side.
    std::optional<std::vector<FullColourImage>> LoadFullColourFrames(const std::string& path, int32_t frameWidth);

    // With an engine that has no such layer, the picture has the nearest palette colours only.
    void DrawFullColourImage(RenderTarget& rt, const FullColourImage& image, const ScreenCoordsXY& pos);
} // namespace OpenRCT2::Drawing
