/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <openrct2/Context.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Image.h>
#include <openrct2/drawing/Line.h>
#include <openrct2/drawing/Palette.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/RenderTarget.h>
#include <openrct2/drawing/UiTheme.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTreeLayout.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/RideObject.h>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Pictures at any size: the game can only draw sprites at full or half size, so these are rendered once, averaged down in
// RGB, matched back to the palette and registered as images of their own.
namespace OpenRCT2::Ui::Windows::SmoothArt
{
    using namespace OpenRCT2::Drawing;

    struct Rgb
    {
        int32_t r{};
        int32_t g{};
        int32_t b{};
    };

    inline Rgb ToRgb(PaletteIndex index)
    {
        const auto& c = gPalette[EnumValue(index)];
        return { c.red, c.green, c.blue };
    }

    inline Rgb Mix(const Rgb& a, const Rgb& b, int32_t percentB)
    {
        return { a.r + (b.r - a.r) * percentB / 100, a.g + (b.g - a.g) * percentB / 100, a.b + (b.b - a.b) * percentB / 100 };
    }

    // Nearest palette entry, from the fixed part of the palette (10-229: no water or other animated colours).
    inline PaletteIndex Nearest(const Rgb& c)
    {
        static std::vector<uint8_t> lookup;
        if (lookup.empty())
        {
            lookup.resize(32 * 32 * 32);
            for (int32_t key = 0; key < 32 * 32 * 32; key++)
            {
                const int32_t r = ((key >> 10) & 31) * 255 / 31;
                const int32_t g = ((key >> 5) & 31) * 255 / 31;
                const int32_t b = (key & 31) * 255 / 31;
                int32_t best = 10;
                int32_t bestDistance = std::numeric_limits<int32_t>::max();
                for (int32_t i = 10; i < 230; i++)
                {
                    const auto& p = gPalette[i];
                    const int32_t dr = r - p.red;
                    const int32_t dg = g - p.green;
                    const int32_t db = b - p.blue;
                    const int32_t distance = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
                    if (distance < bestDistance)
                    {
                        bestDistance = distance;
                        best = i;
                    }
                }
                lookup[key] = static_cast<uint8_t>(best);
            }
        }
        const auto clamp = [](int32_t v) { return std::clamp(v, 0, 255) >> 3; };
        return static_cast<PaletteIndex>(lookup[(clamp(c.r) << 10) | (clamp(c.g) << 5) | clamp(c.b)]);
    }

    struct Art
    {
        std::vector<PaletteIndex> pixels;
        ImageIndex image{ kImageIndexUndefined };
    };
    inline std::map<std::string, Art> _art;

    inline ImageId Register(const std::string& key, std::vector<PaletteIndex>&& pixels, int32_t width, int32_t height)
    {
        auto& art = _art[key];
        art.pixels = std::move(pixels);
        G1Element element{};
        element.offset = reinterpret_cast<uint8_t*>(art.pixels.data());
        element.width = static_cast<int16_t>(width);
        element.height = static_cast<int16_t>(height);
        element.flags = { G1Flag::hasTransparency };
        art.image = GfxObjectAllocateImages(&element, 1);
        return ImageId(art.image);
    }

    inline std::optional<ImageId> Find(const std::string& key)
    {
        auto it = _art.find(key);
        if (it == _art.end() || it->second.image == kImageIndexUndefined)
            return std::nullopt;
        return ImageId(it->second.image);
    }

    inline void Clear()
    {
        for (auto& [key, art] : _art)
        {
            if (art.image != kImageIndexUndefined)
                GfxObjectFreeImages(art.image, 1);
        }
        _art.clear();
    }

    enum class Look : uint8_t
    {
        normal, // as it is, its edge feathered into the frame
        soft,   // locked: a little paler, clearly in colour
        faded,  // halfway to the page colour, still in colour
        grey,   // not in this park
    };

    // A square picture at its original size.
    struct Source
    {
        std::string key;
        int32_t size{};
        std::vector<PaletteIndex> pixels;
    };

    inline constexpr int32_t kPreviewSize = 112;
    inline constexpr int32_t kIconSize = 32;

    // The build panel's picture of a ride, through the panel's mask, which feathers its edge with a dither.
    inline Source RidePreview(const std::string& key, ImageIndex image)
    {
        Source source{ key, kPreviewSize, std::vector<PaletteIndex>(kPreviewSize * kPreviewSize, PaletteIndex::transparent) };
        RenderTarget rt{ .bits = source.pixels.data(), .width = source.size, .height = source.size };
        GfxDrawSpriteRawMaskedSoftware(rt, { 0, 0 }, ImageId(SPR_NEW_RIDE_MASK), ImageId(image));
        return source;
    }

    // A scenery set's icon, centred.
    inline Source SceneryIcon(const std::string& key, ImageIndex image)
    {
        Source source{ key, kIconSize, std::vector<PaletteIndex>(kIconSize * kIconSize, PaletteIndex::transparent) };
        RenderTarget rt{ .bits = source.pixels.data(), .width = source.size, .height = source.size };
        const auto* element = GfxGetG1Element(image);
        ScreenCoordsXY offset{};
        if (element != nullptr)
            offset = { (kIconSize - element->width) / 2 - element->xOffset,
                       (kIconSize - element->height) / 2 - element->yOffset };
        GfxDrawSpriteSoftware(rt, ImageId(image, Colour::darkGreen), offset);
        return source;
    }

    inline std::string PictureKey(const std::string& source, int32_t size, Look look, PaletteIndex page)
    {
        return source + "/" + std::to_string(size) + "/" + std::to_string(EnumValue(look)) + "/"
            + std::to_string(EnumValue(page));
    }

    // The picture averaged down to `size` pixels square (or as it is).
    inline ImageId Picture(const Source& source, int32_t size, Look look, PaletteIndex page)
    {
        const auto key = PictureKey(source.key, size, look, page);
        if (auto found = Find(key))
            return *found;

        const int32_t sourceSize = source.size;
        const auto& sourcePixels = source.pixels;
        const auto pageRgb = ToRgb(page);
        std::vector<PaletteIndex> pixels(size * size, PaletteIndex::transparent);
        const double scale = static_cast<double>(sourceSize) / size;
        for (int32_t y = 0; y < size; y++)
        {
            for (int32_t x = 0; x < size; x++)
            {
                // Box filter: every source pixel the destination pixel covers, weighted by how much it covers.
                const double x0 = x * scale, x1 = (x + 1) * scale, y0 = y * scale, y1 = (y + 1) * scale;
                double r = 0, g = 0, b = 0, opaque = 0, total = 0;
                for (int32_t sy = static_cast<int32_t>(y0);
                     sy < std::min<int32_t>(sourceSize, static_cast<int32_t>(std::ceil(y1))); sy++)
                {
                    const double wy = std::min<double>(sy + 1, y1) - std::max<double>(sy, y0);
                    for (int32_t sx = static_cast<int32_t>(x0);
                         sx < std::min<int32_t>(sourceSize, static_cast<int32_t>(std::ceil(x1))); sx++)
                    {
                        const double w = wy * (std::min<double>(sx + 1, x1) - std::max<double>(sx, x0));
                        total += w;
                        const auto index = sourcePixels[sy * sourceSize + sx];
                        if (index == PaletteIndex::transparent)
                            continue;
                        const auto c = ToRgb(index);
                        r += c.r * w;
                        g += c.g * w;
                        b += c.b * w;
                        opaque += w;
                    }
                }
                // As in the build panel, the masked edge lets the page show through: fully masked pixels stay
                // transparent, partly masked ones (from averaging the dither down) fade into the page colour.
                if (opaque <= 0)
                    continue;
                Rgb colour{ static_cast<int32_t>(r / opaque), static_cast<int32_t>(g / opaque),
                            static_cast<int32_t>(b / opaque) };
                if (look == Look::soft)
                    colour = Mix(colour, pageRgb, 30);
                else if (look == Look::faded)
                    colour = Mix(colour, pageRgb, 55);
                else if (look == Look::grey)
                {
                    const int32_t grey = (colour.r * 3 + colour.g * 6 + colour.b) / 10;
                    colour = Mix({ grey, grey, grey }, pageRgb, 50);
                }
                colour = Mix(pageRgb, colour, static_cast<int32_t>(opaque * 100 / total));

                pixels[y * size + x] = Nearest(colour);
            }
        }
        return Register(key, std::move(pixels), size, size);
    }

    // A sprite of any shape, trimmed to what is drawn and centred in a square.
    inline Source TrimmedSprite(const std::string& key, ImageId image)
    {
        constexpr int32_t kCanvas = 256;
        std::vector<PaletteIndex> canvas(kCanvas * kCanvas, PaletteIndex::transparent);
        RenderTarget rt{ .bits = canvas.data(), .width = kCanvas, .height = kCanvas };
        GfxDrawSpriteSoftware(rt, image, { kCanvas / 2, kCanvas * 2 / 3 });

        int32_t minX = kCanvas, minY = kCanvas, maxX = -1, maxY = -1;
        for (int32_t y = 0; y < kCanvas; y++)
        {
            for (int32_t x = 0; x < kCanvas; x++)
            {
                if (canvas[y * kCanvas + x] == PaletteIndex::transparent)
                    continue;
                minX = std::min(minX, x);
                maxX = std::max(maxX, x);
                minY = std::min(minY, y);
                maxY = std::max(maxY, y);
            }
        }
        if (maxX < 0)
            return Source{ key, 1, { PaletteIndex::transparent } };

        const int32_t width = maxX - minX + 1, height = maxY - minY + 1, size = std::max(width, height);
        Source source{ key, size, std::vector<PaletteIndex>(size * size, PaletteIndex::transparent) };
        const int32_t left = (size - width) / 2, top = (size - height) / 2;
        for (int32_t y = 0; y < height; y++)
        {
            for (int32_t x = 0; x < width; x++)
                source.pixels[(top + y) * size + left + x] = canvas[(minY + y) * kCanvas + minX + x];
        }
        return source;
    }

    // The build panel's picture of a ride or stall, by the object that stands for it in the research trees; of the
    // vehicles the park has for it, the first. Nothing when the park does not have it.
    inline std::optional<ImageId> BuildPanelPicture(
        std::string_view faceObject, int32_t size, PaletteIndex background, Look look = Look::normal, bool isExact = false)
    {
        const auto slot = ResearchLayoutFindSlot(OpenRCT2::Research::EntryType::ride, kRideTypeNull, faceObject);
        const auto key = (isExact ? "build-panel-exact-" : "build-panel-") + std::string(faceObject);
        if (const auto found = Find(PictureKey(key, size, look, background)))
            return found;
        auto& objectManager = GetContext()->GetObjectManager();
        for (size_t i = 0; i < getObjectEntryGroupCount(ObjectType::ride); i++)
        {
            auto* object = static_cast<RideObject*>(objectManager.GetLoadedObject(ObjectType::ride, i));
            if (object == nullptr)
                continue;
            const auto rideType = object->GetEntry().GetFirstNonNullRideType();
            const auto id = object->GetIdentifier();
            if (isExact ? id != faceObject : ResearchLayoutFindSlot(OpenRCT2::Research::EntryType::ride, rideType, id) != slot)
                continue;
            const auto image = object->GetPreviewImage(rideType);
            if (image != kImageIndexUndefined)
                return Picture(RidePreview(key, image), size, look, background);
        }
        return std::nullopt;
    }

    // Of rides the park does not have, by object. Their objects are not loaded, so LoadAbsentPicture loads each once, for a
    // moment, to copy its picture. Not to be called while drawing.
    inline std::map<std::string, Source, std::less<>> _absentRides;

    inline void LoadAbsentPicture(std::string_view faceObject)
    {
        if (_absentRides.contains(faceObject))
            return;
        auto& source = _absentRides[std::string(faceObject)];
        auto& repository = GetContext()->GetObjectRepository();
        const auto* item = repository.FindObject(faceObject);
        auto object = item == nullptr || item->Type != ObjectType::ride ? nullptr : repository.LoadObject(item, true);
        if (object == nullptr)
            return;
        object->Load();
        auto& ride = static_cast<RideObject&>(*object);
        const auto image = ride.GetPreviewImage(ride.GetEntry().GetFirstNonNullRideType());
        if (image != kImageIndexUndefined)
            source = RidePreview("absent-" + std::string(faceObject), image);
        object->Unload();
    }

    inline std::optional<ImageId> AbsentPicture(std::string_view faceObject, int32_t size, PaletteIndex background, Look look)
    {
        const auto found = _absentRides.find(faceObject);
        if (found == _absentRides.end() || found->second.size == 0)
            return std::nullopt;
        return Picture(found->second, size, look, background);
    }

    inline constexpr int32_t kInfoIconSize = 9;

    // A white i in a blue circle, for more to read under the mouse.
    inline ImageId InfoIcon(PaletteIndex background)
    {
        const auto key = "info-icon/" + std::to_string(EnumValue(background));
        if (const auto found = Find(key))
            return *found;
        constexpr Rgb kBlue = { 43, 108, 184 };
        constexpr int32_t kSamples = 8, kMiddle = kInfoIconSize / 2;
        std::vector<PaletteIndex> pixels(kInfoIconSize * kInfoIconSize, PaletteIndex::transparent);
        for (int32_t y = 0; y < kInfoIconSize; y++)
        {
            for (int32_t x = 0; x < kInfoIconSize; x++)
            {
                int32_t inside = 0;
                for (int32_t i = 0; i < kSamples * kSamples; i++)
                {
                    const double dx = x + (i % kSamples + 0.5) / kSamples - kInfoIconSize / 2.0;
                    const double dy = y + (i / kSamples + 0.5) / kSamples - kInfoIconSize / 2.0;
                    inside += dx * dx + dy * dy <= kInfoIconSize * kInfoIconSize / 4.0;
                }
                if (inside == 0)
                    continue;
                const bool isLetter = x == kMiddle && y >= kMiddle - 2 && y <= kMiddle + 2 && y != kMiddle - 1;
                pixels[y * kInfoIconSize + x] = isLetter
                    ? static_cast<PaletteIndex>(255)
                    : Nearest(Mix(ToRgb(background), kBlue, inside * 100 / (kSamples * kSamples)));
            }
        }
        return Register(key, std::move(pixels), kInfoIconSize, kInfoIconSize);
    }

    // A small box, ticked or not.
    inline constexpr int32_t kTickBoxSize = 11;
    inline void DrawTickBox(RenderTarget& rt, int32_t left, int32_t top, bool isTicked, PaletteIndex paper)
    {
        const auto palette = UiTheme::contentPalette();
        Rectangle::fill(rt, { { left, top }, { left + 10, top + 10 } }, palette.accentDeep);
        Rectangle::fill(rt, { { left + 1, top + 1 }, { left + 9, top + 9 } }, isTicked ? palette.accent : paper);
        if (!isTicked)
            return;
        for (int32_t i = 0; i < 2; i++)
        {
            GfxDrawLine(rt, { { left + 2, top + 4 + i }, { left + 4, top + 6 + i } }, palette.ink);
            GfxDrawLine(rt, { { left + 4, top + 6 + i }, { left + 8, top + 2 + i } }, palette.ink);
        }
    }
} // namespace OpenRCT2::Ui::Windows::SmoothArt
