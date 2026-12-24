/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "UiTheme.h"

#include "../config/Config.h"
#include "../core/EnumUtils.hpp"
#include "../interface/ColourWithFlags.h"
#include "Colour.h"
#include "ColourMap.h"
#include "Rectangle.h"
#include "RenderTarget.h"
#include "TextColour.h"

#include <algorithm>
#include <array>

namespace OpenRCT2::Drawing::UiTheme
{
    // Paper: the sepia ramp, darkest to lightest (the ramp Colour::darkBrown remaps to).
    constexpr PaletteIndex kInk = static_cast<PaletteIndex>(214);       // (39, 19, 0)
    constexpr PaletteIndex kUmber = static_cast<PaletteIndex>(215);     // (55, 31, 7)
    constexpr PaletteIndex kBark = static_cast<PaletteIndex>(216);      // (71, 47, 15)
    constexpr PaletteIndex kLeather = static_cast<PaletteIndex>(217);   // (91, 63, 31)
    constexpr PaletteIndex kSaddle = static_cast<PaletteIndex>(218);    // (107, 83, 51)
    constexpr PaletteIndex kTaupe = static_cast<PaletteIndex>(219);     // (123, 103, 75)
    constexpr PaletteIndex kDust = static_cast<PaletteIndex>(220);      // (143, 127, 107)
    constexpr PaletteIndex kStone = static_cast<PaletteIndex>(221);     // (163, 147, 127)
    constexpr PaletteIndex kShade = static_cast<PaletteIndex>(222);     // (187, 171, 147)
    constexpr PaletteIndex kParchment = static_cast<PaletteIndex>(223); // (207, 195, 171)
    constexpr PaletteIndex kVellum = static_cast<PaletteIndex>(224);    // (231, 219, 195)
    constexpr PaletteIndex kCream = static_cast<PaletteIndex>(225);     // (255, 243, 223)
    constexpr PaletteIndex kGilt = static_cast<PaletteIndex>(42);       // (203, 175, 111)

    // Gilded Ivory, one constant per role of the "ivory" scheme in the catalogue's schemes.json.
    namespace Ivory
    {
        constexpr PaletteIndex kCanvas = static_cast<PaletteIndex>(225);    // (255, 243, 223) ivory
        constexpr PaletteIndex kBorder = static_cast<PaletteIndex>(41);     // (191, 151, 87) window outline
        constexpr PaletteIndex kHairline = static_cast<PaletteIndex>(43);   // (219, 199, 135) control outlines
        constexpr PaletteIndex kDivider = static_cast<PaletteIndex>(44);    // (231, 219, 163) pressed fill, trough
        constexpr PaletteIndex kStripe = static_cast<PaletteIndex>(45);     // (247, 239, 195) list stripes
        constexpr PaletteIndex kAccent = static_cast<PaletteIndex>(52);     // (215, 167, 19) gold
        constexpr PaletteIndex kAccentDeep = static_cast<PaletteIndex>(50); // (167, 111, 7) gold outline
        constexpr PaletteIndex kSelect = static_cast<PaletteIndex>(55);     // (255, 243, 95) selected row
        constexpr PaletteIndex kInkSoft = static_cast<PaletteIndex>(218);   // (107, 83, 51)
        constexpr PaletteIndex kMuted = static_cast<PaletteIndex>(221);     // (163, 147, 127) disabled
    } // namespace Ivory

    static UiStyle style()
    {
        return Config::Get().interface.uiStyle;
    }

    static bool _active = false;

    // Shade translation for fills made while a paper window draws its own content.
    static std::array<PaletteIndex, 256> _shadeRemap{};
    static bool _shadeRemapEnabled = false;

    // Paper drawing itself uses the sepia ramp, which is also the ramp of Colour::darkBrown windows; it must
    // never go through the translation.
    static int32_t _bypassRemap = 0;

    struct BypassRemap
    {
        BypassRemap()
        {
            _bypassRemap++;
        }
        ~BypassRemap()
        {
            _bypassRemap--;
        }
    };

    static void buildShadeRemap(const Colour (&windowColours)[3])
    {
        for (size_t i = 0; i < _shadeRemap.size(); i++)
            _shadeRemap[i] = static_cast<PaletteIndex>(i);

        // Later writes win, so the content colour (the second) takes priority where ramps overlap.
        for (const auto colourIndex : { 2, 0, 1 })
        {
            const auto colour = windowColours[colourIndex];
            if (!colourIsValid(colour))
                continue;

            const auto map = getColourMap(colour);
            const auto set = [](PaletteIndex from, PaletteIndex to) { _shadeRemap[EnumValue(from)] = to; };
            if (style() == UiStyle::ivory)
            {
                set(map.colour11, Ivory::kCanvas);
                set(map.colour10, Ivory::kCanvas);
                set(map.lightest, Ivory::kCanvas);
                set(map.lighter, Ivory::kStripe);
                set(map.light, Ivory::kCanvas);
                set(map.midLight, Ivory::kCanvas);
                set(map.midDark, Ivory::kHairline);
                set(map.dark, Ivory::kInkSoft);
                set(map.darker, kBark);
                set(map.darkest, kInk);
                continue;
            }
            set(map.colour11, kCream);
            set(map.colour10, kCream);
            set(map.lightest, kCream);
            set(map.lighter, kCream);
            set(map.light, kVellum);
            set(map.midLight, kVellum);
            set(map.midDark, kDust);
            set(map.dark, kTaupe);
            set(map.darker, kBark);
            set(map.darkest, kInk);
        }
    }

    ContentPalette contentPalette()
    {
        if (style() == UiStyle::paper)
            return { kCream, kVellum, kShade, kDust, kGilt, static_cast<PaletteIndex>(40), static_cast<PaletteIndex>(55),
                     kInk,   kSaddle, kStone };
        return { Ivory::kCanvas, Ivory::kStripe, Ivory::kHairline, Ivory::kBorder, Ivory::kAccent, Ivory::kAccentDeep,
                 Ivory::kSelect, kInk,           Ivory::kInkSoft,  Ivory::kMuted };
    }

    ScopedExactFills::ScopedExactFills()
    {
        _bypassRemap++;
    }

    ScopedExactFills::~ScopedExactFills()
    {
        _bypassRemap--;
    }

    Colour spriteTint()
    {
        // Sprites take a colour's remap ramp: darkBrown is the sepia ramp, tan the antique gold one (36-45).
        return style() == UiStyle::ivory ? Colour::tan : Colour::darkBrown;
    }

    bool isEnabled()
    {
        return style() != UiStyle::classic;
    }

    DisabledInk disabledInk(bool faint)
    {
        if (style() == UiStyle::ivory)
            return { faint ? Ivory::kHairline : Ivory::kMuted, PaletteIndex::transparent };
        // Faded ink pressed into the page.
        return { faint ? kStone : kDust, kCream };
    }

    PaletteIndex caretColour()
    {
        return kInk;
    }

    ColourWithFlags captionTextColour()
    {
        // Paper: cream lettering on leather (darkBrown's lightest shade). Ivory: plain ink on the white bar.
        if (style() == UiStyle::ivory)
            return ColourWithFlags{ Colour::black };
        return ColourWithFlags{ Colour::darkBrown }.withFlag(ColourFlag::withOutline, true);
    }

    ColourWithFlags titleButtonTextColour()
    {
        return captionTextColour();
    }

    ColourWithFlags selectionTextColour()
    {
        return captionTextColour();
    }

    ColourWithFlags hoverTextColour()
    {
        // Plain colours are inked over; outlined gold reads as a highlight on both surfaces.
        return ColourWithFlags{ Colour::yellow }.withFlag(ColourFlag::withOutline, true);
    }

    ColourWithFlags infoPanelTextColour(Colour normal, bool hovered)
    {
        if (!hovered)
            return ColourWithFlags{ normal };
        // Plain white would be inked over on the light surfaces.
        return isActive() ? hoverTextColour() : ColourWithFlags{ Colour::white };
    }

    void drawInfoPanel(
        RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin, ColourWithFlags classicColour)
    {
        if (isActive())
        {
            drawPanel(rt, rect, surfaceOrigin);
            return;
        }

        Rectangle::fillInset(
            rt, { rect.point1 + ScreenCoordsXY{ 1, 1 }, rect.point2 - ScreenCoordsXY{ 1, 1 } }, classicColour,
            Rectangle::BorderStyle::inset, Rectangle::FillBrightness::light, Rectangle::FillMode::none);
    }

    bool isActive()
    {
        return _active;
    }

    ScopedActive::ScopedActive(bool active)
        : _previousActive(_active)
        , _previousRemap(_shadeRemapEnabled)
        , _remapSaved(false)
    {
        _active = active;
    }

    ScopedActive::ScopedActive(bool active, const Colour (&windowColours)[3])
        : _previousActive(_active)
        , _previousRemap(_shadeRemapEnabled)
        , _remapSaved(true)
    {
        _active = active;
        _shadeRemapEnabled = active;
        if (active)
            buildShadeRemap(windowColours);
    }

    ScopedActive::~ScopedActive()
    {
        _active = _previousActive;
        if (_remapSaved)
            _shadeRemapEnabled = _previousRemap;
    }

    PaletteIndex remapFill(PaletteIndex colour)
    {
        if (!_active || !_shadeRemapEnabled || _bypassRemap > 0)
            return colour;
        return _shadeRemap[EnumValue(colour)];
    }

    PaletteIndex windowTextInk()
    {
        return kInk;
    }

    PaletteIndex textColourInk(TextColour colour)
    {
        // Darker members of each hue, picked from the standard palette so they read on parchment
        // (luminance ~200) while keeping the meaning of the colour code.
        switch (colour)
        {
            case TextColour::black:
            case TextColour::white:
                return kInk;
            case TextColour::grey:
                return kSaddle;
            case TextColour::paleSilver:
                return kLeather;
            case TextColour::red:
                return static_cast<PaletteIndex>(170); // (171, 0, 0)
            case TextColour::green:
                return static_cast<PaletteIndex>(145); // (35, 83, 43)
            case TextColour::yellow:
                return static_cast<PaletteIndex>(37); // (127, 87, 31)
            case TextColour::topaz:
                return static_cast<PaletteIndex>(180); // (147, 63, 0)
            case TextColour::celadon:
                return static_cast<PaletteIndex>(146); // (47, 99, 59)
            case TextColour::babyBlue:
                return static_cast<PaletteIndex>(132); // (7, 51, 167)
            case TextColour::paleLavender:
                return static_cast<PaletteIndex>(157); // (95, 31, 143)
            case TextColour::paleGold:
                return static_cast<PaletteIndex>(36); // (111, 75, 23)
            case TextColour::lightPink:
                return static_cast<PaletteIndex>(205); // (143, 23, 79)
            case TextColour::pearlAqua:
                return static_cast<PaletteIndex>(194); // (7, 107, 99)
        }
        return kInk;
    }

    // Cheap integer hash for procedural grain; only needs to look random, not be good.
    static uint32_t hash(int32_t x, int32_t y, uint32_t seed)
    {
        uint32_t h = seed ^ (static_cast<uint32_t>(x) * 0x27d4eb2dU) ^ (static_cast<uint32_t>(y) * 0x165667b1U);
        h ^= h >> 15;
        h *= 0x85ebca6bU;
        h ^= h >> 13;
        h *= 0xc2b2ae35U;
        h ^= h >> 16;
        return h;
    }

    // The grain repeats every kTileSize pixels; large enough that the repeat is not noticeable on screen.
    constexpr int32_t kTileSize = 256;

    // Smoothly interpolated value noise in the range 0-255, with cells of (1 << shift) pixels. The lattice
    // wraps at kTileSize so the tile built from it is seamless.
    static int32_t valueNoise(int32_t x, int32_t y, int32_t shift, uint32_t seed)
    {
        const int32_t size = 1 << shift;
        const int32_t cells = kTileSize >> shift;
        const int32_t cx = x >> shift;
        const int32_t cy = y >> shift;

        // Smoothstep weight in the range 0-256.
        const auto smooth = [size](int32_t t) {
            const int32_t u = (t << 8) / size;
            return (u * u * (768 - 2 * u)) >> 16;
        };
        const int32_t wx = smooth(x & (size - 1));
        const int32_t wy = smooth(y & (size - 1));

        const auto lattice = [&](int32_t lx, int32_t ly) {
            return static_cast<int32_t>(hash(lx % cells, ly % cells, seed) & 0xFF);
        };
        const int32_t a = lattice(cx, cy);
        const int32_t b = lattice(cx + 1, cy);
        const int32_t c = lattice(cx, cy + 1);
        const int32_t d = lattice(cx + 1, cy + 1);

        const int32_t top = a * 256 + (b - a) * wx;
        const int32_t bottom = c * 256 + (d - c) * wx;
        return (top * 256 + (bottom - top) * wy) >> 16;
    }

    struct GrainStyle
    {
        uint32_t seed;
        PaletteIndex dark;
        PaletteIndex base;
        PaletteIndex light;
        PaletteIndex fleck;
        int32_t darkDensity;  // Baseline chance, out of 256, of a pixel taking the dark tone.
        int32_t lightDensity; // Baseline chance, out of 256, of a pixel taking the light tone.
        int32_t cloudiness;   // How much the broad noise swings those chances.
        int32_t edgeWidth;    // Pixels over which the edges are aged.
    };

    static constexpr GrainStyle kParchmentGrain{ 0x5eed1e55U, kShade, kParchment, kVellum, kStone, 12, 14, 44, 9 };
    static constexpr GrainStyle kLeatherGrain{ 0x1ea7e500U, kBark, kLeather, kSaddle, kUmber, 30, 22, 30, 0 };

    using GrainTile = std::array<PaletteIndex, kTileSize * kTileSize>;

    // Paper tone is a scatter of single pixels whose density drifts in soft clouds: that reads as fibrous,
    // slightly uneven paper at 1x zoom, where solid blotches would read as camouflage.
    static GrainTile buildTile(const GrainStyle& style)
    {
        GrainTile tile{};
        for (int32_t y = 0; y < kTileSize; y++)
        {
            for (int32_t x = 0; x < kTileSize; x++)
            {
                auto& texel = tile[y * kTileSize + x];
                const uint32_t h = hash(x, y, style.seed);
                if ((h >> 20) % 1601 == 0)
                {
                    texel = style.fleck;
                    continue;
                }

                // Broad clouds (32px) set the overall tone; a fine layer (4px) clumps the tooth a little.
                const int32_t cloud = valueNoise(x, y, 5, style.seed + 1) - 128;
                const int32_t tooth = valueNoise(x, y, 2, style.seed + 2) - 128;
                const int32_t darkChance = style.darkDensity - (cloud * style.cloudiness) / 128 - tooth / 6;
                const int32_t lightChance = style.lightDensity + (cloud * style.cloudiness) / 128 + tooth / 6;

                const int32_t roll = static_cast<int32_t>(h & 0xFF);
                if (roll < darkChance)
                    texel = style.dark;
                else if (roll >= 256 - lightChance)
                    texel = style.light;
                else
                    texel = style.base;
            }
        }
        return tile;
    }

    static const GrainTile& tileFor(const GrainStyle& style)
    {
        static const GrainTile parchment = buildTile(kParchmentGrain);
        static const GrainTile leather = buildTile(kLeatherGrain);
        return &style == &kLeatherGrain ? leather : parchment;
    }

    static PaletteIndex grainAt(
        const GrainStyle& style, const GrainTile& tile, int32_t x, int32_t y, int32_t edgeDistance,
        const ScreenCoordsXY& grainOrigin)
    {
        const int32_t gx = x - grainOrigin.x;
        const int32_t gy = y - grainOrigin.y;

        // Age the edges: more dark tooth toward the border, the way old paper browns.
        if (edgeDistance < style.edgeWidth)
        {
            const int32_t age = style.edgeWidth - edgeDistance;
            if (static_cast<int32_t>(hash(gx, gy, style.seed + 3) & 0xFF) < age * age)
                return style.dark;
        }
        return tile[(gy & (kTileSize - 1)) * kTileSize + (gx & (kTileSize - 1))];
    }

    static void drawGrain(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& grainOrigin, const GrainStyle& style)
    {
        // Only compute pixels inside the region being redrawn.
        const int32_t left = std::max(rect.getLeft(), rt.x);
        const int32_t right = std::min(rect.getRight(), rt.x + rt.width - 1);
        const int32_t top = std::max(rect.getTop(), rt.y);
        const int32_t bottom = std::min(rect.getBottom(), rt.y + rt.height - 1);
        if (left > right || top > bottom)
            return;

        const auto& tile = tileFor(style);
        for (int32_t y = top; y <= bottom; y++)
        {
            const int32_t edgeY = std::min(y - rect.getTop(), rect.getBottom() - y);

            // Emit runs of equal colour rather than single pixels.
            int32_t runStart = left;
            auto runColour = grainAt(
                style, tile, left, y, std::min(edgeY, std::min(left - rect.getLeft(), rect.getRight() - left)), grainOrigin);
            for (int32_t x = left + 1; x <= right + 1; x++)
            {
                PaletteIndex colour = runColour;
                if (x <= right)
                {
                    const int32_t edge = std::min(edgeY, std::min(x - rect.getLeft(), rect.getRight() - x));
                    colour = grainAt(style, tile, x, y, edge, grainOrigin);
                }
                if (x > right || colour != runColour)
                {
                    Rectangle::fill(rt, { { runStart, y }, { x - 1, y } }, runColour);
                    runStart = x;
                    runColour = colour;
                }
            }
        }
    }

    // Draws a one pixel border with separate colours for the lit (top, left) and shaded (bottom, right) sides.
    static void drawBevelEdge(RenderTarget& rt, const ScreenRect& rect, PaletteIndex lit, PaletteIndex shaded)
    {
        const int32_t l = rect.getLeft();
        const int32_t t = rect.getTop();
        const int32_t r = rect.getRight();
        const int32_t b = rect.getBottom();
        Rectangle::fill(rt, { { l, t }, { r - 1, t } }, lit);
        Rectangle::fill(rt, { { l, t + 1 }, { l, b - 1 } }, lit);
        Rectangle::fill(rt, { { r, t }, { r, b } }, shaded);
        Rectangle::fill(rt, { { l, b }, { r - 1, b } }, shaded);
    }

    static ScreenRect inflate(const ScreenRect& rect, int32_t amount)
    {
        return { { rect.getLeft() - amount, rect.getTop() - amount }, { rect.getRight() + amount, rect.getBottom() + amount } };
    }

    static bool isTooSmall(const ScreenRect& rect, int32_t border)
    {
        return rect.getRight() - rect.getLeft() < border * 2 || rect.getBottom() - rect.getTop() < border * 2;
    }

    // Ivory boxes: a one pixel outline with its corner pixels left out, the pixel-art way to round a corner.
    static void drawCutOutline(RenderTarget& rt, const ScreenRect& rect, PaletteIndex outline, PaletteIndex bottom)
    {
        const int32_t l = rect.getLeft();
        const int32_t t = rect.getTop();
        const int32_t r = rect.getRight();
        const int32_t b = rect.getBottom();
        Rectangle::fill(rt, { { l + 1, t }, { r - 1, t } }, outline);
        Rectangle::fill(rt, { { l, t + 1 }, { l, b - 1 } }, outline);
        Rectangle::fill(rt, { { r, t + 1 }, { r, b - 1 } }, outline);
        Rectangle::fill(rt, { { l + 1, b }, { r - 1, b } }, bottom);
    }

    static void drawCutBox(RenderTarget& rt, const ScreenRect& rect, PaletteIndex fill, PaletteIndex outline)
    {
        if (isTooSmall(rect, 1))
        {
            Rectangle::fill(rt, rect, fill);
            return;
        }
        drawCutOutline(rt, rect, outline, outline);
        Rectangle::fill(rt, inflate(rect, -1), fill);
    }

    static void drawParchment(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& grainOrigin)
    {
        BypassRemap bypass;
        drawGrain(rt, rect, grainOrigin, kParchmentGrain);
    }

    void drawPanel(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& grainOrigin)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            drawCutBox(rt, rect, Ivory::kCanvas, Ivory::kBorder);
            return;
        }

        if (isTooSmall(rect, 3))
        {
            Rectangle::fill(rt, rect, kParchment);
            return;
        }

        // Crisp dark outline so the panel separates cleanly from the park behind it.
        drawBevelEdge(rt, rect, kUmber, kUmber);
        // Raised frame.
        drawBevelEdge(rt, inflate(rect, -1), kStone, kSaddle);
        // The paper sits slightly recessed inside the frame.
        drawBevelEdge(rt, inflate(rect, -2), kTaupe, kVellum);
        drawParchment(rt, inflate(rect, -3), grainOrigin);
    }

    void drawSheet(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& grainOrigin)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            drawCutBox(rt, rect, Ivory::kCanvas, Ivory::kBorder);
            return;
        }

        if (isTooSmall(rect, 2))
        {
            Rectangle::fill(rt, rect, kParchment);
            return;
        }

        drawBevelEdge(rt, rect, kUmber, kUmber);
        drawBevelEdge(rt, inflate(rect, -1), kVellum, kDust);
        drawParchment(rt, inflate(rect, -2), grainOrigin);
    }

    void drawSelection(RenderTarget& rt, const ScreenRect& rect)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            const int32_t l = rect.getLeft();
            Rectangle::fill(rt, rect, Ivory::kSelect);
            Rectangle::fill(rt, { { l, rect.getTop() }, { l + 1, rect.getBottom() } }, Ivory::kAccent);
            return;
        }

        Rectangle::fill(rt, rect, kLeather);
        if (isTooSmall(rect, 1))
            return;
        Rectangle::fill(rt, { { rect.getLeft(), rect.getTop() }, { rect.getRight(), rect.getTop() } }, kSaddle);
        Rectangle::fill(rt, { { rect.getLeft(), rect.getBottom() }, { rect.getRight(), rect.getBottom() } }, kBark);
    }

    void drawTitleBand(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& grainOrigin)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // White bar with a two pixel gold rule along its bottom edge.
            const int32_t b = rect.getBottom();
            Rectangle::fill(rt, { { rect.getLeft(), rect.getTop() }, { rect.getRight(), b - 2 } }, Ivory::kCanvas);
            Rectangle::fill(rt, { { rect.getLeft(), b - 1 }, { rect.getRight(), b } }, Ivory::kAccent);
            return;
        }

        if (isTooSmall(rect, 1))
        {
            Rectangle::fill(rt, rect, kLeather);
            return;
        }

        const int32_t l = rect.getLeft();
        const int32_t t = rect.getTop();
        const int32_t r = rect.getRight();
        const int32_t b = rect.getBottom();

        drawGrain(rt, { { l + 1, t + 1 }, { r - 1, b - 1 } }, grainOrigin, kLeatherGrain);

        // Gilt top edge catching the light, dark stitched underside.
        Rectangle::fill(rt, { { l, t }, { r, t } }, kGilt);
        Rectangle::fill(rt, { { l, t + 1 }, { l, b } }, kUmber);
        Rectangle::fill(rt, { { r, t + 1 }, { r, b } }, kUmber);
        Rectangle::fill(rt, { { l + 1, b }, { r - 1, b } }, kInk);
    }

    void drawTitleButton(RenderTarget& rt, const ScreenRect& rect, bool pressed)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // A bare glyph on the bar; only a press shows a box.
            if (pressed)
                drawCutBox(rt, rect, Ivory::kDivider, Ivory::kHairline);
            return;
        }

        if (isTooSmall(rect, 2))
        {
            Rectangle::fill(rt, rect, kSaddle);
            return;
        }

        drawBevelEdge(rt, rect, kInk, kInk);
        const auto inner = inflate(rect, -1);
        if (pressed)
            drawBevelEdge(rt, inner, kBark, kTaupe);
        else
            drawBevelEdge(rt, inner, kTaupe, kBark);
        Rectangle::fill(rt, inflate(rect, -2), pressed ? kLeather : kSaddle);
    }

    void drawBox(RenderTarget& rt, const ScreenRect& rect, Bevel bevel)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            switch (bevel)
            {
                case Bevel::raised:
                    // Flat white with a hairline; a slightly darker bottom edge lifts it off the page.
                    if (isTooSmall(rect, 1))
                    {
                        Rectangle::fill(rt, rect, Ivory::kHairline);
                        break;
                    }
                    drawCutOutline(rt, rect, Ivory::kHairline, Ivory::kBorder);
                    Rectangle::fill(rt, inflate(rect, -1), Ivory::kCanvas);
                    break;
                case Bevel::pressed:
                    drawCutBox(rt, rect, Ivory::kDivider, Ivory::kAccentDeep);
                    break;
                case Bevel::sunken:
                    drawCutBox(rt, rect, Ivory::kCanvas, Ivory::kHairline);
                    break;
            }
            return;
        }

        if (isTooSmall(rect, 1))
        {
            Rectangle::fill(rt, rect, bevel == Bevel::sunken ? kVellum : kShade);
            return;
        }

        switch (bevel)
        {
            case Bevel::raised:
                // A slightly darker card resting on the page.
                if (isTooSmall(rect, 2))
                {
                    drawBevelEdge(rt, rect, kVellum, kTaupe);
                    Rectangle::fill(rt, inflate(rect, -1), kShade);
                    break;
                }
                drawBevelEdge(rt, rect, kTaupe, kTaupe);
                drawBevelEdge(rt, inflate(rect, -1), kVellum, kStone);
                Rectangle::fill(rt, inflate(rect, -2), kShade);
                break;

            case Bevel::pressed:
                if (isTooSmall(rect, 2))
                {
                    drawBevelEdge(rt, rect, kTaupe, kVellum);
                    Rectangle::fill(rt, inflate(rect, -1), kStone);
                    break;
                }
                drawBevelEdge(rt, rect, kTaupe, kTaupe);
                drawBevelEdge(rt, inflate(rect, -1), kDust, kShade);
                Rectangle::fill(rt, inflate(rect, -2), kStone);
                break;

            case Bevel::sunken:
                // Clean, brighter paper pressed into the page.
                drawBevelEdge(rt, rect, kDust, kCream);
                Rectangle::fill(rt, inflate(rect, -1), kVellum);
                break;
        }
    }

    void drawRuleH(RenderTarget& rt, int32_t left, int32_t right, int32_t y)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            if (right >= left)
                Rectangle::fill(rt, { { left, y }, { right, y } }, Ivory::kHairline);
            return;
        }

        if (right < left)
            return;
        Rectangle::fill(rt, { { left, y }, { right, y } }, kDust);
        Rectangle::fill(rt, { { left + 1, y + 1 }, { right + 1, y + 1 } }, kCream);
    }

    void drawRuleV(RenderTarget& rt, int32_t x, int32_t top, int32_t bottom)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            if (bottom >= top)
                Rectangle::fill(rt, { { x, top }, { x, bottom } }, Ivory::kHairline);
            return;
        }

        if (bottom < top)
            return;
        Rectangle::fill(rt, { { x, top }, { x, bottom } }, kDust);
        Rectangle::fill(rt, { { x + 1, top + 1 }, { x + 1, bottom + 1 } }, kCream);
    }

    void drawTrough(RenderTarget& rt, const ScreenRect& rect)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            Rectangle::fill(rt, rect, Ivory::kDivider);
            return;
        }

        Rectangle::fill(rt, rect, kShade);
        Rectangle::fill(rt, rect, kStone, true);
    }

    void drawPage(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // The page continues the window body; only a hairline under the tabs marks where it starts.
            const int32_t l = rect.getLeft();
            const int32_t t = rect.getTop();
            const int32_t r = rect.getRight();
            const int32_t b = rect.getBottom();
            Rectangle::fill(rt, rect, Ivory::kCanvas);
            Rectangle::fill(rt, { { l + 1, t }, { r - 1, t } }, Ivory::kHairline);
            Rectangle::fill(rt, { { l, t }, { l, b - 1 } }, Ivory::kBorder);
            Rectangle::fill(rt, { { r, t }, { r, b - 1 } }, Ivory::kBorder);
            Rectangle::fill(rt, { { l + 1, b }, { r - 1, b } }, Ivory::kBorder);
            return;
        }
        drawPanel(rt, rect, surfaceOrigin);
    }

    void drawCheckbox(RenderTarget& rt, const ScreenRect& rect, bool checked)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // Checked boxes fill with gold; the check mark is drawn on top in ink.
            if (checked)
                drawCutBox(rt, rect, Ivory::kAccent, Ivory::kAccentDeep);
            else
                drawCutBox(rt, rect, Ivory::kCanvas, Ivory::kHairline);
            return;
        }
        drawBox(rt, rect, Bevel::sunken);
    }

    void drawMenuCard(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // An ivory card crowned with the same gold rule as the window title bars.
            drawCutBox(rt, rect, Ivory::kCanvas, Ivory::kBorder);
            if (!isTooSmall(rect, 2))
            {
                const int32_t t = rect.getTop();
                Rectangle::fill(rt, { { rect.getLeft() + 1, t + 1 }, { rect.getRight() - 1, t + 2 } }, Ivory::kAccent);
            }
            return;
        }
        drawSheet(rt, rect, surfaceOrigin);
    }

    void drawIconHighlight(RenderTarget& rt, const ScreenRect& rect, bool pressed)
    {
        BypassRemap bypass;
        if (style() == UiStyle::ivory)
        {
            // A pale gold tile, inset so neighbouring tiles never touch.
            const auto tile = inflate(rect, -2);
            drawCutBox(rt, tile, Ivory::kDivider, pressed ? Ivory::kAccentDeep : Ivory::kAccent);
            return;
        }
        drawBox(rt, rect, pressed ? Bevel::pressed : Bevel::raised);
    }
} // namespace OpenRCT2::Drawing::UiTheme
