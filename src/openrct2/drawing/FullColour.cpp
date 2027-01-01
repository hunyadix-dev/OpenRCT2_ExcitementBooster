/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "FullColour.h"

#include "../Diagnostic.h"
#include "../core/Imaging.h"
#include "Drawing.h"
#include "IDrawingEngine.h"
#include "ImageImporter.h"
#include "Palette.h"
#include "PaletteIndex.h"
#include "Rectangle.h"
#include "RenderTarget.h"

#include <algorithm>
#include <limits>

namespace OpenRCT2::Drawing
{
    // From the fixed part of the palette (10-229: no water or other animated colours).
    static PaletteIndex NearestPaletteIndex(const BGRAColour& colour)
    {
        static const auto lookup = []() {
            std::vector<PaletteIndex> result(32 * 32 * 32);
            for (int32_t key = 0; key < 32 * 32 * 32; key++)
            {
                const int32_t r = ((key >> 10) & 31) * 255 / 31;
                const int32_t g = ((key >> 5) & 31) * 255 / 31;
                const int32_t b = (key & 31) * 255 / 31;
                int32_t bestDistance = std::numeric_limits<int32_t>::max();
                for (int32_t i = 10; i < 230; i++)
                {
                    const auto& p = StandardPalette[i];
                    const int32_t dr = r - p.red;
                    const int32_t dg = g - p.green;
                    const int32_t db = b - p.blue;
                    const int32_t distance = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
                    if (distance < bestDistance)
                    {
                        bestDistance = distance;
                        result[key] = static_cast<PaletteIndex>(i);
                    }
                }
            }
            return result;
        }();
        return lookup[((colour.red >> 3) << 10) | ((colour.green >> 3) << 5) | (colour.blue >> 3)];
    }

    static uint8_t Mix(uint8_t below, uint8_t above, uint8_t alpha)
    {
        return static_cast<uint8_t>((below * (255 - alpha) + above * alpha + 127) / 255);
    }

    void FullColourLayer::resize(int32_t width, int32_t height)
    {
        _width = width;
        _height = height;
        _pixels.assign(static_cast<size_t>(width) * height, {});
        _used = { 0, 0, 0, 0 };
    }

    void FullColourLayer::forget(int32_t left, int32_t top, int32_t right, int32_t bottom)
    {
        left = std::max(left, _used.getLeft());
        right = std::min(right, _used.getRight());
        if (left >= right)
            return;
        for (int32_t y = std::max(top, _used.getTop()); y < std::min(bottom, _used.getBottom()); y++)
            std::fill_n(_pixels.begin() + y * _width + left, right - left, Pixel{});
    }

    void FullColourLayer::clear()
    {
        forget(_used.getLeft(), _used.getTop(), _used.getRight(), _used.getBottom());
        _used = { 0, 0, 0, 0 };
    }

    void FullColourLayer::draw(
        RenderTarget& rt, const PaletteIndex* screen, const FullColourImage& image, const ScreenCoordsXY& pos)
    {
        const int32_t left = std::max(pos.x, rt.x);
        const int32_t top = std::max(pos.y, rt.y);
        const int32_t right = std::min(pos.x + image.width, rt.x + rt.width);
        const int32_t bottom = std::min(pos.y + image.height, rt.y + rt.height);
        if (left >= right || top >= bottom)
            return;

        for (int32_t y = top; y < bottom; y++)
        {
            auto* bits = rt.bits + (y - rt.y) * rt.LineStride() + (left - rt.x);
            auto* layer = _pixels.data() + (bits - screen);
            const auto* source = image.pixels.data() + (y - pos.y) * image.width + (left - pos.x);
            for (int32_t x = left; x < right; x++, bits++, layer++, source++)
            {
                if (source->alpha == 0)
                {
                    *layer = {};
                    continue;
                }
                const auto& below = gPalette[EnumValue(*bits)];
                const BGRAColour colour = { Mix(below.blue, source->blue, source->alpha),
                                            Mix(below.green, source->green, source->alpha),
                                            Mix(below.red, source->red, source->alpha), 255 };
                *bits = NearestPaletteIndex(colour);
                *layer = { colour, *bits };
            }
        }

        // Where that is on the screen: a scrolled target has coordinates of its own.
        const auto offset = static_cast<int32_t>(rt.bits - screen);
        const ScreenCoordsXY start{ offset % _width + left - rt.x, offset / _width + top - rt.y };
        const ScreenCoordsXY end = start + ScreenCoordsXY{ right - left, bottom - top };
        if (isEmpty())
            _used = { start, end };
        else
            _used = { { std::min(_used.getLeft(), start.x), std::min(_used.getTop(), start.y) },
                      { std::max(_used.getRight(), end.x), std::max(_used.getBottom(), end.y) } };
    }

    std::optional<std::vector<FullColourImage>> LoadFullColourFrames(const std::string& path, int32_t frameWidth)
    {
        try
        {
            const auto file = Imaging::ReadFromFile(path, ImageFormat::png32);
            const auto height = static_cast<int32_t>(file.Height);
            std::vector<FullColourImage> frames(file.Width / frameWidth);
            for (size_t i = 0; i < frames.size(); i++)
            {
                frames[i] = { frameWidth, height, {} };
                frames[i].pixels.reserve(static_cast<size_t>(frameWidth) * height);
                for (int32_t y = 0; y < height; y++)
                {
                    const auto* rgba = file.Pixels.data() + y * file.Stride + i * frameWidth * 4;
                    for (int32_t x = 0; x < frameWidth; x++, rgba += 4)
                        frames[i].pixels.push_back({ rgba[2], rgba[1], rgba[0], rgba[3] });
                }
            }
            if (!frames.empty())
                return frames;
        }
        catch (const std::exception& e)
        {
            LOG_ERROR("Unable to load %s: %s", path.c_str(), e.what());
        }
        return std::nullopt;
    }

    void DrawFullColourImage(RenderTarget& rt, const FullColourImage& image, const ScreenCoordsXY& pos)
    {
        if (rt.DrawingEngine != nullptr && rt.DrawingEngine->DrawFullColour(rt, image, pos))
            return;

        // Runs of the same colour
        for (int32_t y = 0; y < image.height; y++)
        {
            const auto* row = image.pixels.data() + y * image.width;
            for (int32_t x = 0; x < image.width;)
            {
                const auto start = x;
                const bool isVisible = row[x].alpha >= 128;
                const auto colour = NearestPaletteIndex(row[x]);
                do
                    x++;
                while (x < image.width && (row[x].alpha >= 128) == isVisible
                       && (!isVisible || NearestPaletteIndex(row[x]) == colour));
                if (isVisible)
                    Rectangle::fill(rt, { pos + ScreenCoordsXY{ start, y }, pos + ScreenCoordsXY{ x - 1, y } }, colour);
            }
        }
    }
} // namespace OpenRCT2::Drawing
