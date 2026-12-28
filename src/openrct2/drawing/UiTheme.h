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
#include "PaletteIndex.h"

#include <cstdint>

namespace OpenRCT2
{
    struct ColourWithFlags;
}

namespace OpenRCT2::Drawing
{
    struct RenderTarget;
    enum class Colour : uint8_t;
    enum class TextColour : uint8_t;
} // namespace OpenRCT2::Drawing

// Restyled window drawing, selected with the ui_style setting:
//  - paper: textured parchment, bevelled sepia frame, leather title band (the sepia ramp, indices 214-225).
//  - ivory: "Gilded Ivory", flat ivory surfaces, gold hairlines and a white title bar with a gold rule.
// Both draw only real palette entries, use dark ink for every text role, and translate the window's own colours
// to matching tones, so windows that paint their own content fit in without knowing about the style.
// The palette choices for ivory are documented in the ui-theme-catalogue deck (schemes.json, "ivory").
namespace OpenRCT2::Drawing::UiTheme
{
    // True when a restyled look is selected (anything but the classic one).
    bool isEnabled();

    // True while a window that uses the style is being drawn. Text drawn in this state is remapped to ink
    // colours that stay legible on the light surfaces.
    bool isActive();

    // Marks a window as being drawn in the style for a scope, restoring the previous state afterwards.
    // While active, plain fills in the shades of the window's colours are translated to the style's tones.
    class ScopedActive
    {
    public:
        explicit ScopedActive(bool active);
        ScopedActive(bool active, const Colour (&windowColours)[3]);
        ~ScopedActive();
        ScopedActive(const ScopedActive&) = delete;
        ScopedActive& operator=(const ScopedActive&) = delete;

    private:
        bool _previousActive;
        bool _previousRemap;
        bool _remapSaved;
    };

    // Applies the shade translation to a fill colour; returns the colour unchanged when not active.
    PaletteIndex remapFill(PaletteIndex colour);

    // Ink for text drawn in a window colour.
    PaletteIndex windowTextInk();

    // Dark counterpart of a text colour code, keeping its hue but readable on the light surfaces.
    PaletteIndex textColourInk(TextColour colour);

    // Disabled text: fill and the shadow drawn below-right of it (transparent for none).
    struct DisabledInk
    {
        PaletteIndex fill;
        PaletteIndex shadow;
    };
    DisabledInk disabledInk(bool faint);

    // Text caret in text boxes.
    PaletteIndex caretColour();

    // Colour that tab and button sprites are recoloured with, so they match the surfaces.
    Colour spriteTint();

    // Text colours for the places that sit on something other than the window surface.
    ColourWithFlags captionTextColour();
    ColourWithFlags titleButtonTextColour();
    ColourWithFlags selectionTextColour();
    ColourWithFlags hoverTextColour();

    enum class Bevel : uint8_t
    {
        raised,  // Buttons, scrollbar thumbs.
        pressed, // Pushed buttons, active tools.
        sunken,  // Text boxes, dropdowns, scroll views.
    };

    // A whole window body. surfaceOrigin anchors any texture so it moves with the window.
    void drawPanel(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin);

    // The panels along the bottom of the screen: their background, and the colour of text that reacts to the mouse.
    void drawInfoPanel(
        RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin, ColourWithFlags classicColour);
    ColourWithFlags infoPanelTextColour(Colour normal, bool hovered);

    // The page under a window's tabs (the resize panel). In ivory only its top edge shows, as a hairline.
    void drawPage(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin);

    // A popup sheet such as a dropdown menu: thinner edge than a window so items keep their room.
    void drawSheet(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin);

    // Highlight behind the selected item of a menu; draw selectionTextColour() text on it.
    void drawSelection(RenderTarget& rt, const ScreenRect& rect);

    // The title bar; draw captionTextColour() text on it.
    void drawTitleBand(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin);

    // Small button sitting on the title bar (close box and friends).
    void drawTitleButton(RenderTarget& rt, const ScreenRect& rect, bool pressed);

    // Box for controls placed on the surface.
    void drawBox(RenderTarget& rt, const ScreenRect& rect, Bevel bevel);

    // The square of a checkbox.
    void drawCheckbox(RenderTarget& rt, const ScreenRect& rect, bool checked);

    // The card behind a floating bar of icon buttons, such as the title screen menu.
    void drawMenuCard(RenderTarget& rt, const ScreenRect& rect, const ScreenCoordsXY& surfaceOrigin);

    // Highlight behind a flat icon button on such a card, when hovered or pressed.
    void drawIconHighlight(RenderTarget& rt, const ScreenRect& rect, bool pressed);

    // Rules, as used by group boxes and separators.
    void drawRuleH(RenderTarget& rt, int32_t left, int32_t right, int32_t y);
    void drawRuleV(RenderTarget& rt, int32_t x, int32_t top, int32_t bottom);

    // Scrollbar trough.
    void drawTrough(RenderTarget& rt, const ScreenRect& rect);

    // Colours for content a window paints itself (such as the research tree's lanes and cards), in the selected
    // style's tones. The classic look has no light surfaces of its own, so it shares Gilded Ivory's.
    struct ContentPalette
    {
        PaletteIndex canvas;     // the surface
        PaletteIndex stripe;     // alternate bands
        PaletteIndex hairline;   // quiet outlines and rules
        PaletteIndex border;     // stronger outlines
        PaletteIndex accent;     // gold
        PaletteIndex accentDeep; // gold outline
        PaletteIndex select;     // selection highlight
        PaletteIndex ink;        // text and strong lines
        PaletteIndex inkSoft;    // secondary text
        PaletteIndex muted;      // disabled
    };
    ContentPalette contentPalette();

    // Small triangles to go through a choice with: quiet, and a little stronger under the mouse.
    constexpr PaletteIndex kTriangle = static_cast<PaletteIndex>(44);      // (231, 219, 163)
    constexpr PaletteIndex kTriangleHover = static_cast<PaletteIndex>(42); // (203, 175, 111)

    // Fills made in this scope keep their exact palette index, even in a window whose own colours are being
    // translated to the style's tones (where a content colour can share a ramp with the window's colours).
    class ScopedExactFills
    {
    public:
        ScopedExactFills();
        ~ScopedExactFills();
        ScopedExactFills(const ScopedExactFills&) = delete;
        ScopedExactFills& operator=(const ScopedExactFills&) = delete;
    };
} // namespace OpenRCT2::Drawing::UiTheme
