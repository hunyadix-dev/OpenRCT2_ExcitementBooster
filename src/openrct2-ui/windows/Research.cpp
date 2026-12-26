/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <iterator>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/widget/CheckboxWidget.h>
#include <openrct2-ui/widget/TabWidget.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/Game.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/park/ParkSetResearchFundingAction.h>
#include <openrct2/actions/park/ResearchSetNodeAction.h>
#include <openrct2/config/Config.h>
#include <openrct2/drawing/Drawing.Sprite.h>
#include <openrct2/drawing/Drawing.String.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Image.h>
#include <openrct2/drawing/Line.h>
#include <openrct2/drawing/Palette.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/drawing/UiTheme.h>
#include <openrct2/drawing/X8DrawingEngine.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Language.h>
#include <openrct2/localisation/LocalisationService.h>
#include <openrct2/localisation/Localisation.Date.h>
#include <openrct2/management/Finance.h>
#include <openrct2/management/NewsItem.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTree.h>
#include <openrct2/management/ResearchTreeLayout.h>
#include <openrct2/object/ObjectEntryManager.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/ObjectRepository.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/object/SceneryGroupEntry.h>
#include <openrct2/object/SceneryGroupObject.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/Scenery.h>

using namespace OpenRCT2::Drawing;

namespace OpenRCT2::Ui::Windows
{
    static constexpr ScreenSize kWindowSizeTree = { 1040, 640 };
    static constexpr ScreenSize kWindowSizeTreeMin = { 600, 440 };
    static constexpr ScreenSize kWindowSizeTreeMax = { 1600, 1200 };
    static constexpr ScreenSize kWindowSizeDevelopment = { 300, 196 };
    static constexpr ScreenSize kWindowSizeFunding = { 320, 207 };

    enum
    {
        WINDOW_RESEARCH_PAGE_TREE,
        WINDOW_RESEARCH_PAGE_DEVELOPMENT,
        WINDOW_RESEARCH_PAGE_FUNDING,
        WINDOW_RESEARCH_PAGE_COUNT
    };

    enum WindowResearchWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_PAGE_BACKGROUND,
        WIDX_TAB_1,
        WIDX_TAB_2,
        WIDX_TAB_3,

        WIDX_CURRENTLY_IN_DEVELOPMENT_GROUP,
        WIDX_LAST_DEVELOPMENT_GROUP,
        WIDX_LAST_DEVELOPMENT_BUTTON,

        // The funding page is the auto-pick page now. It keeps the funding widget slots (and names), as the finances
        // window used to show the same page: the dropdown slot holds the auto-pick checkbox.
        WIDX_RESEARCH_FUNDING_GROUP = WIDX_CURRENTLY_IN_DEVELOPMENT_GROUP,
        WIDX_RESEARCH_FUNDING,
        WIDX_RESEARCH_FUNDING_DROPDOWN_BUTTON,
        WIDX_PRIORITIES_GROUP,
        WIDX_TRANSPORT_RIDES,
        WIDX_GENTLE_RIDES,
        WIDX_ROLLER_COASTERS,
        WIDX_THRILL_RIDES,
        WIDX_WATER_RIDES,
        WIDX_SHOPS_AND_STALLS,
        WIDX_SCENERY_AND_THEMING,

        WIDX_TREE_TAB_1 = WIDX_CURRENTLY_IN_DEVELOPMENT_GROUP,
        WIDX_TREE_TAB_LAST = WIDX_TREE_TAB_1 + EnumValue(ResearchTab::count) - 1,
        WIDX_TREE_GROUP_1,
        WIDX_TREE_GROUP_LAST = WIDX_TREE_GROUP_1 + kResearchMaxGroups - 1,
        WIDX_TREE_LANES,
        WIDX_TREE_RESEARCH,
        WIDX_TREE_QUEUE,
        WIDX_TREE_SHOW_ABSENT,
    };

    // Tree page geometry.
    static constexpr int32_t kPageTabWidth = 31;
    static constexpr int32_t kTreeTabsLeft = 3 + kPageTabWidth * WINDOW_RESEARCH_PAGE_COUNT + 14;
    static constexpr int32_t kTreePageTop = 43;
    static constexpr int32_t kTreeLabelBand = 12;
    static constexpr int32_t kTreeContentTop = kTreePageTop + kTreeLabelBand + 3;
    static constexpr int32_t kDetailWidth = 224;
    static constexpr int32_t kGroupStripHeight = 28; // the submenu of tabs with several groups, and the gap below it

    static constexpr int32_t kLaneHeight = 120;
    static constexpr int32_t kGutterWidth = 50;
    static constexpr int32_t kHalfSlot = 47;
    static constexpr int32_t kCardSize = 76; // a 72 pixel picture (the build panel's, averaged down) in a 2 pixel frame
    static constexpr int32_t kBadgeRadius = 8;
    // Centred in the lane, but a little higher: the name below makes an exactly centred card look too low.
    static constexpr int32_t kCardTop = (kLaneHeight - kCardSize) / 2 - 2;
    static constexpr int32_t kElbowRise = 11; // from a card up to where the lines to it turn
    static constexpr int32_t kLanePadding = 10;

#pragma region Widgets

    // clang-format off
    static constexpr auto window_research_tree_widgets = makeWidgets(
        makeWindowShim(STR_RESEARCH_AND_DEVELOPMENT, kWindowSizeTree),
        makeWidget({  0,  43}, {kWindowSizeTree.width, kWindowSizeTree.height - 43}, WidgetType::resize, WindowColour::secondary),
        Widgets::Tab({  3,  17},                                                                                STR_RESEARCH_TREE_TIP           ),
        Widgets::Tab({ 34,  17},                                                                                STR_RESEARCH_AND_DEVELOPMENT_TIP),
        Widgets::Tab({ 65,  17},                                                                                STR_RESEARCH_AUTO_PICK_TAB_TIP  ),
        // Category tabs: drawn by the window, sized and positioned in onPrepareDraw.
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_TRANSPORT_TIP   ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_COASTERS_TIP    ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_GENTLE_TIP      ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_THRILL_TIP      ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_WATER_TIP       ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_SHOPS_TIP       ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_SCENERY_TIP     ),
        makeWidget({  0,  17}, { 31, 27}, WidgetType::custom, WindowColour::secondary, kWidgetContentEmpty, STR_RESEARCH_TAB_PERKS_TIP       ),
        // The submenu strip: as many buttons as the open tab has groups.
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  0, kTreeContentTop}, { 80, 24}, WidgetType::custom, WindowColour::secondary),
        makeWidget({  3, kTreeContentTop}, {400, 300}, WidgetType::scroll, WindowColour::secondary, SCROLL_BOTH),
        makeWidget({  0,   0}, { 98, 16}, WidgetType::custom, WindowColour::secondary, STR_RESEARCH_BUTTON,       STR_RESEARCH_BUTTON_TIP      ),
        makeWidget({  0,   0}, { 98, 16}, WidgetType::custom, WindowColour::secondary, STR_RESEARCH_QUEUE_BUTTON, STR_RESEARCH_QUEUE_BUTTON_TIP),
        Widgets::Checkbox({  0,   0}, {200, 12}, WindowColour::secondary, STR_RESEARCH_SHOW_ABSENT, STR_RESEARCH_SHOW_ABSENT_TIP)
    );
    static_assert(kResearchMaxGroups == 7, "One submenu widget per group.");

    static constexpr auto window_research_development_widgets = makeWidgets(
        makeWindowShim(STR_RESEARCH_AND_DEVELOPMENT, kWindowSizeDevelopment),
        makeWidget({  0,  43}, {     kWindowSizeDevelopment.width, 153}, WidgetType::resize,   WindowColour::secondary                                                                 ),
        Widgets::Tab({  3,  17},                                                                                          STR_RESEARCH_TREE_TIP                                          ),
        Widgets::Tab({ 34,  17},                                                                                          STR_RESEARCH_AND_DEVELOPMENT_TIP                               ),
        Widgets::Tab({ 65,  17},                                                                                          STR_RESEARCH_AUTO_PICK_TAB_TIP                                 ),
        makeWidget({  3,  47}, {kWindowSizeDevelopment.width - 10,  70}, WidgetType::groupbox, WindowColour::tertiary,  STR_CURRENTLY_IN_DEVELOPMENT                                   ),
        makeWidget({  3, 124}, {kWindowSizeDevelopment.width - 10,  65}, WidgetType::groupbox, WindowColour::tertiary,  STR_LAST_DEVELOPMENT                                           ),
        makeWidget({265, 161}, {                               24,  24}, WidgetType::flatBtn,  WindowColour::tertiary,  0xFFFFFFFF,                       STR_RESEARCH_SHOW_DETAILS_TIP)
    );

    static constexpr auto window_research_funding_widgets = makeWidgets(
        makeWindowShim(STR_RESEARCH_AUTO_PICK_GROUP, kWindowSizeFunding),
        makeWidget({  0,  43}, {     kWindowSizeFunding.width, 164}, WidgetType::resize,       WindowColour::secondary                                                                                   ),
        Widgets::Tab({  3,  17},                                                                                         STR_RESEARCH_TREE_TIP                                                             ),
        Widgets::Tab({ 34,  17},                                                                                         STR_RESEARCH_AND_DEVELOPMENT_TIP                                                  ),
        Widgets::Tab({ 65,  17},                                                                                         STR_RESEARCH_AUTO_PICK_TAB_TIP                                                    ),
        makeWidget({  3,  47}, { kWindowSizeFunding.width - 6,  45}, WidgetType::groupbox,     WindowColour::tertiary, STR_RESEARCH_AUTO_PICK_GROUP                                                      ),
        Widgets::Checkbox({  8,  62}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_AUTO_PICK,               STR_RESEARCH_AUTO_PICK_TIP                  ),
        makeWidget({  0,   0}, {                            1,   1}, WidgetType::empty,        WindowColour::tertiary                                                                                    ),
        makeWidget({  3,  96}, { kWindowSizeFunding.width - 6, 107}, WidgetType::groupbox,     WindowColour::tertiary, STR_RESEARCH_AUTO_PICK_FROM                                                       ),
        Widgets::Checkbox({  8, 108}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_TRANSPORT_RIDES,     STR_RESEARCH_NEW_TRANSPORT_RIDES_TIP        ),
        Widgets::Checkbox({  8, 121}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_GENTLE_RIDES,        STR_RESEARCH_NEW_GENTLE_RIDES_TIP           ),
        Widgets::Checkbox({  8, 134}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_ROLLER_COASTERS,     STR_RESEARCH_NEW_ROLLER_COASTERS_TIP        ),
        Widgets::Checkbox({  8, 147}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_THRILL_RIDES,        STR_RESEARCH_NEW_THRILL_RIDES_TIP           ),
        Widgets::Checkbox({  8, 160}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_WATER_RIDES,         STR_RESEARCH_NEW_WATER_RIDES_TIP            ),
        Widgets::Checkbox({  8, 173}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_SHOPS_AND_STALLS,    STR_RESEARCH_NEW_SHOPS_AND_STALLS_TIP       ),
        Widgets::Checkbox({  8, 186}, {kWindowSizeFunding.width - 16,  12}, WindowColour::tertiary, STR_RESEARCH_NEW_SCENERY_AND_THEMING, STR_RESEARCH_NEW_SCENERY_AND_THEMING_TIP    )
    );

    static constexpr std::span<const Widget> window_research_page_widgets[] = {
        window_research_tree_widgets,
        window_research_development_widgets,
        window_research_funding_widgets,
    };
    // clang-format on

#pragma endregion

    static constexpr int32_t window_research_tab_animation_loops[] = {
        16,
        16,
        16,
    };

    static constexpr StringId ResearchStageNames[] = {
        STR_RESEARCH_STAGE_INITIAL_RESEARCH,
        STR_RESEARCH_STAGE_DESIGNING,
        STR_RESEARCH_STAGE_COMPLETING_DESIGN,
        STR_RESEARCH_STAGE_UNKNOWN,
    };

    // The category tabs, in tree order, as the build panel draws them.
    struct TreeTabInfo
    {
        ImageIndex sprite;
        StringId label;
        int32_t animationLoops;
        int32_t animationDivisor;
        std::array<StringId, kResearchMaxGroups> groups{}; // the submenu, in layout order; empty for tabs without one
    };
    static constexpr TreeTabInfo kTreeTabs[] = {
        { SPR_TAB_RIDES_TRANSPORT_0, STR_RESEARCH_TAB_TRANSPORT, 20, 4 },
        { SPR_TAB_RIDES_ROLLER_COASTERS_0,
          STR_RESEARCH_TAB_COASTERS,
          10,
          2,
          { STR_RESEARCH_GROUP_COASTERS_0, STR_RESEARCH_GROUP_COASTERS_1, STR_RESEARCH_GROUP_COASTERS_2,
            STR_RESEARCH_GROUP_COASTERS_3, STR_RESEARCH_GROUP_COASTERS_4, STR_RESEARCH_GROUP_COASTERS_5 } },
        { SPR_TAB_RIDES_GENTLE_0, STR_RESEARCH_TAB_GENTLE, 32, 8 },
        { SPR_TAB_RIDES_THRILL_0, STR_RESEARCH_TAB_THRILL, 72, 4 },
        { SPR_TAB_RIDES_WATER_0, STR_RESEARCH_TAB_WATER, 24, 4 },
        { SPR_TAB_RIDES_SHOP_0,
          STR_RESEARCH_TAB_SHOPS,
          28,
          4,
          { STR_RESEARCH_GROUP_SHOPS_0, STR_RESEARCH_GROUP_SHOPS_1, STR_RESEARCH_GROUP_SHOPS_2, STR_RESEARCH_GROUP_SHOPS_3,
            STR_RESEARCH_GROUP_SHOPS_4, STR_RESEARCH_GROUP_SHOPS_5, STR_RESEARCH_GROUP_SHOPS_6 } },
        { SPR_TAB_SCENERY_TREES,
          STR_RESEARCH_TAB_SCENERY,
          1,
          1,
          { STR_RESEARCH_GROUP_SCENERY_0, STR_RESEARCH_GROUP_SCENERY_1, STR_RESEARCH_GROUP_SCENERY_2,
            STR_RESEARCH_GROUP_SCENERY_3, STR_RESEARCH_GROUP_SCENERY_4 } },
        { SPR_TAB_WRENCH_0, STR_RESEARCH_TAB_PERKS, 32, 2 },
    };
    static_assert(std::size(kTreeTabs) == EnumValue(ResearchTab::count));

    static constexpr int32_t kThrillTabAnimationSequence[] = {
        5, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 0, 0, 0,
    };

    // Queue badge fills: the next five run green to pale red, later ones are pale grey.
    static constexpr PaletteIndex kQueueBadgeColours[] = {
        static_cast<PaletteIndex>(102), static_cast<PaletteIndex>(81),  static_cast<PaletteIndex>(55),
        static_cast<PaletteIndex>(187), static_cast<PaletteIndex>(175),
    };
    static constexpr PaletteIndex kQueueBadgeLater = static_cast<PaletteIndex>(20);

    // The name on a node's card: the ride for a place in the default trees, the vehicle for an extra one under it.
    static std::string NodeName(const ResearchTree& tree, uint16_t index)
    {
        const auto& node = tree.nodes[index];
        const auto slots = ResearchLayoutSlots();
        if (index < slots.size())
        {
            const auto rideType = node.item.isNull() ? slots[index].rideTypes[0]
                : node.item.type == Research::EntryType::ride ? ride_type_t{ node.item.baseRideType }
                                                              : kRideTypeNull;
            if (RideTypeIsValid(rideType))
            {
                const auto& rtd = GetRideTypeDescriptor(rideType);
                if (!rtd.flags.has(RtdFlag::listVehiclesSeparately))
                    return LanguageGetString(rtd.Naming.Name);
            }
            if (node.item.isNull())
            {
                const auto* object = GetContext()->GetObjectRepository().FindObject(slots[index].objects[0]);
                return object == nullptr ? std::string{} : object->Name;
            }
        }
        return LanguageGetString(node.item.getName());
    }

    // The name as short as a card needs it: under Coasters, "Corkscrew" says as much as "Corkscrew Roller Coaster". Only
    // English names are shortened; other languages keep theirs.
    static std::string ShortName(const ResearchTree& tree, uint16_t index)
    {
        auto name = NodeName(tree, index);
        const auto tab = tree.nodes[index].tab;
        for (const auto& [suffixTab, suffix] : { std::pair{ ResearchTab::rollerCoasters, std::string_view{ " Roller Coaster" } },
                                                 std::pair{ ResearchTab::rollerCoasters, std::string_view{ " Coaster" } },
                                                 std::pair{ ResearchTab::scenery, std::string_view{ " Theming" } } })
        {
            if (tab == suffixTab && name.ends_with(suffix))
            {
                name.resize(name.size() - suffix.size());
                break;
            }
        }
        return name;
    }

    static StringId ResearchItemDescription(const ResearchItem& item)
    {
        if (item.isNull() || item.type != Research::EntryType::ride)
            return kStringIdNone;
        const auto* rideEntry = GetRideEntryByIndex(item.entryIndex);
        if (rideEntry == nullptr)
            return kStringIdNone;
        return GetRideNaming(item.baseRideType, rideEntry).Description;
    }

    static void DrawRect(RenderTarget& rt, int32_t l, int32_t t, int32_t r, int32_t b, PaletteIndex colour)
    {
        Rectangle::fill(rt, { { l, t }, { r, b } }, colour);
    }

    // A one pixel outline with its corners left out, as the ivory style draws its boxes.
    static void DrawCutOutline(RenderTarget& rt, int32_t l, int32_t t, int32_t r, int32_t b, PaletteIndex colour)
    {
        DrawRect(rt, l + 1, t, r - 1, t, colour);
        DrawRect(rt, l + 1, b, r - 1, b, colour);
        DrawRect(rt, l, t + 1, l, b - 1, colour);
        DrawRect(rt, r, t + 1, r, b - 1, colour);
    }

    // A small tick, 7 x 5 pixels, two pixels thick.
    static void DrawTick(RenderTarget& rt, const ScreenCoordsXY& pos, PaletteIndex colour)
    {
        for (int32_t dy = 0; dy < 2; dy++)
        {
            GfxDrawLine(rt, { pos + ScreenCoordsXY{ 0, 2 + dy }, pos + ScreenCoordsXY{ 2, 4 + dy } }, colour);
            GfxDrawLine(rt, { pos + ScreenCoordsXY{ 2, 4 + dy }, pos + ScreenCoordsXY{ 6, 0 + dy } }, colour);
        }
    }

    // A padlock, 7 x 8 pixels.
    static void DrawPadlock(RenderTarget& rt, const ScreenCoordsXY& pos, PaletteIndex colour)
    {
        static constexpr const char* kRows[] = {
            "..###..", ".#...#.", ".#...#.", "#######", "###.###", "###.###", "#######", "#######",
        };
        for (int32_t y = 0; y < 8; y++)
        {
            for (int32_t x = 0; x < 7; x++)
            {
                if (kRows[y][x] == '#')
                    DrawRect(rt, pos.x + x, pos.y + y, pos.x + x, pos.y + y, colour);
            }
        }
    }

    // Dashed lines, two pixels on and two off. The dashes sit on a fixed grid, so overlapping lines stay dashed.
    static void DrawDashedH(RenderTarget& rt, int32_t l, int32_t r, int32_t y, PaletteIndex colour)
    {
        for (int32_t x = l & ~3; x <= r; x += 4)
        {
            if (x + 1 >= l)
                DrawRect(rt, std::max(x, l), y, std::min(x + 1, r), y, colour);
        }
    }

    static void DrawDashedV(RenderTarget& rt, int32_t x, int32_t t, int32_t b, PaletteIndex colour)
    {
        for (int32_t y = t & ~3; y <= b; y += 4)
        {
            if (y + 1 >= t)
                DrawRect(rt, x, std::max(y, t), x, std::min(y + 1, b), colour);
        }
    }

    // A capsule: a box whose ends are rounded off, as the label pill and the buttons are.
    static void DrawCapsule(RenderTarget& rt, int32_t l, int32_t t, int32_t r, int32_t b, PaletteIndex colour)
    {
        DrawRect(rt, l + 2, t, r - 2, b, colour);
        DrawRect(rt, l + 1, t + 1, r - 1, b - 1, colour);
        DrawRect(rt, l, t + 2, r, b - 2, colour);
    }

    // Pictures and badges drawn smoothly, the way the design deck shows them: the game can only draw sprites at full
    // or half size, so these are rendered once, averaged down in RGB, matched back to the palette and registered as
    // images of their own.
    namespace ResearchArt
    {
        struct Rgb
        {
            int32_t r{};
            int32_t g{};
            int32_t b{};
        };

        static Rgb ToRgb(PaletteIndex index)
        {
            const auto& c = gPalette[EnumValue(index)];
            return { c.red, c.green, c.blue };
        }

        static Rgb Mix(const Rgb& a, const Rgb& b, int32_t percentB)
        {
            return { a.r + (b.r - a.r) * percentB / 100, a.g + (b.g - a.g) * percentB / 100, a.b + (b.b - a.b) * percentB / 100 };
        }

        // Nearest palette entry, from the fixed part of the palette (10-229: no water or other animated colours).
        static PaletteIndex Nearest(const Rgb& c)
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
        static std::map<std::string, Art> _art;

        static ImageId Register(const std::string& key, std::vector<PaletteIndex>&& pixels, int32_t width, int32_t height)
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

        static std::optional<ImageId> Find(const std::string& key)
        {
            auto it = _art.find(key);
            if (it == _art.end() || it->second.image == kImageIndexUndefined)
                return std::nullopt;
            return ImageId(it->second.image);
        }

        static void Clear()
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
            faded,  // locked: halfway to the page colour, still in colour
            grey,   // not in this park
        };

        // A square picture at its original size.
        struct Source
        {
            std::string key;
            int32_t size{};
            std::vector<PaletteIndex> pixels;
        };

        static constexpr int32_t kPreviewSize = 112;
        static constexpr int32_t kIconSize = 32;

        // The build panel's picture of a ride, through the panel's mask, which feathers its edge with a dither.
        static Source RidePreview(const std::string& key, ImageIndex image)
        {
            Source source{ key, kPreviewSize, std::vector<PaletteIndex>(kPreviewSize * kPreviewSize, PaletteIndex::transparent) };
            RenderTarget rt{ .bits = source.pixels.data(), .width = source.size, .height = source.size };
            GfxDrawSpriteRawMaskedSoftware(rt, { 0, 0 }, ImageId(SPR_NEW_RIDE_MASK), ImageId(image));
            return source;
        }

        // A scenery set's icon, centred.
        static Source SceneryIcon(const std::string& key, ImageIndex image)
        {
            Source source{ key, kIconSize, std::vector<PaletteIndex>(kIconSize * kIconSize, PaletteIndex::transparent) };
            RenderTarget rt{ .bits = source.pixels.data(), .width = source.size, .height = source.size };
            const auto* element = GfxGetG1Element(image);
            ScreenCoordsXY offset{};
            if (element != nullptr)
                offset = { (kIconSize - element->width) / 2 - element->xOffset, (kIconSize - element->height) / 2 - element->yOffset };
            GfxDrawSpriteSoftware(rt, ImageId(image, Colour::darkGreen), offset);
            return source;
        }

        static std::string PictureKey(const std::string& source, int32_t size, Look look, PaletteIndex page)
        {
            return source + "/" + std::to_string(size) + "/" + std::to_string(EnumValue(look)) + "/"
                + std::to_string(EnumValue(page));
        }

        // The picture averaged down to `size` pixels square (or as it is).
        static ImageId Picture(const Source& source, int32_t size, Look look, PaletteIndex page)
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
                    for (int32_t sy = static_cast<int32_t>(y0); sy < std::min<int32_t>(sourceSize, static_cast<int32_t>(std::ceil(y1))); sy++)
                    {
                        const double wy = std::min<double>(sy + 1, y1) - std::max<double>(sy, y0);
                        for (int32_t sx = static_cast<int32_t>(x0); sx < std::min<int32_t>(sourceSize, static_cast<int32_t>(std::ceil(x1))); sx++)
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
                    Rgb colour{ static_cast<int32_t>(r / opaque), static_cast<int32_t>(g / opaque), static_cast<int32_t>(b / opaque) };
                    if (look == Look::faded)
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

        enum class Glyph : uint8_t
        {
            none,
            tick,
            play,
            pause,
            prohibit,
        };

        static double SegmentDistance(double px, double py, double ax, double ay, double bx, double by)
        {
            const double dx = bx - ax, dy = by - ay;
            const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
            const double cx = ax + t * dx - px, cy = ay + t * dy - py;
            return std::sqrt(cx * cx + cy * cy);
        }

        // A round badge: a disc with a ring, an optional halo (transparent for none), and an optional symbol,
        // anti-aliased at four by four samples per pixel. The image is (radius + 2) * 2 + 1 pixels square.
        static ImageId Badge(int32_t radius, PaletteIndex fill, PaletteIndex ring, PaletteIndex halo, Glyph glyph, PaletteIndex ink)
        {
            const auto key = "b" + std::to_string(radius) + "/" + std::to_string(EnumValue(fill)) + "/"
                + std::to_string(EnumValue(ring)) + "/" + std::to_string(EnumValue(halo)) + "/"
                + std::to_string(EnumValue(glyph)) + "/" + std::to_string(EnumValue(ink));
            if (auto found = Find(key))
                return *found;

            const int32_t size = (radius + 2) * 2 + 1;
            const double centre = size / 2.0;
            const double rFill = radius - 0.6;
            const double rRing = radius + 0.5;
            const double rHalo = radius + 1.6;
            const auto fillRgb = ToRgb(fill), ringRgb = ToRgb(ring), inkRgb = ToRgb(ink);
            const auto haloRgb = halo == PaletteIndex::transparent ? ringRgb : ToRgb(halo);
            const double s = radius / 6.0; // symbols are drawn for a radius of 6

            const auto inGlyph = [&](double px, double py) {
                const double x = (px - centre) / s, y = (py - centre) / s;
                switch (glyph)
                {
                    case Glyph::tick:
                        return SegmentDistance(x, y, -2.8, 0.2, -0.9, 2.2) < 0.95 || SegmentDistance(x, y, -0.9, 2.2, 3.0, -2.4) < 0.95;
                    case Glyph::play:
                        return x > -1.8 && x - 0.5 < 2.6 - std::abs(y) * 1.2 && std::abs(y) < 3.0;
                    case Glyph::pause:
                        return std::abs(y) < 2.6 && ((x > -2.4 && x < -0.6) || (x > 0.6 && x < 2.4));
                    case Glyph::prohibit:
                    {
                        const double d = std::hypot(x, y);
                        return (d > 2.7 && d < 3.9) || (d <= 2.7 && std::abs(x - y) < 0.85);
                    }
                    case Glyph::none:
                        break;
                }
                return false;
            };

            std::vector<PaletteIndex> pixels(size * size, PaletteIndex::transparent);
            for (int32_t y = 0; y < size; y++)
            {
                for (int32_t x = 0; x < size; x++)
                {
                    int32_t r = 0, g = 0, b = 0, count = 0;
                    for (int32_t sy = 0; sy < 4; sy++)
                    {
                        for (int32_t sx = 0; sx < 4; sx++)
                        {
                            const double px = x + (sx + 0.5) / 4, py = y + (sy + 0.5) / 4;
                            const double d = std::hypot(px - centre, py - centre);
                            Rgb c;
                            if (d > (halo == PaletteIndex::transparent ? rRing : rHalo))
                                continue;
                            if (d > rRing)
                                c = haloRgb;
                            else if (d > rFill)
                                c = ringRgb;
                            else
                                c = inGlyph(px, py) ? inkRgb : fillRgb;
                            r += c.r;
                            g += c.g;
                            b += c.b;
                            count++;
                        }
                    }
                    if (count >= 7)
                        pixels[y * size + x] = Nearest({ r / count, g / count, b / count });
                }
            }
            return Register(key, std::move(pixels), size, size);
        }

        // Where to draw a short text so that its ink, not its line box, is centred on a point. Fonts place digits
        // differently (the sprite font sits them high, Inter lower), so each text is drawn off screen once and measured.
        static ScreenCoordsXY CentredTextOrigin(const std::string& text, FontStyle style, const ScreenCoordsXY& centre)
        {
            static std::map<std::string, ScreenCoordsXY> offsets;
            const auto key = text + "/" + std::to_string(EnumValue(style)) + (LocalisationService_UseTrueTypeFont() ? "/ttf" : "/sprite");
            auto it = offsets.find(key);
            if (it == offsets.end())
            {
                constexpr int32_t kWidth = 64;
                constexpr int32_t kHeight = 32;
                constexpr ScreenCoordsXY kOrigin{ 8, 8 };
                std::vector<PaletteIndex> bits(kWidth * kHeight, PaletteIndex::transparent);
                auto engine = std::make_unique<X8DrawingEngine>(GetContext()->GetUiContext());
                engine->BeginDraw();
                RenderTarget rt{
                    .bits = bits.data(),
                    .x = 0,
                    .y = 0,
                    .width = kWidth,
                    .height = kHeight,
                    .pitch = 0,
                    .zoom_level = ZoomLevel{ 0 },
                    .DrawingEngine = engine.get(),
                };
                drawText(rt, kOrigin, text, { ColourWithFlags{ Colour::black }, style });
                engine->EndDraw();

                int32_t minX = kWidth, minY = kHeight, maxX = -1, maxY = -1;
                for (int32_t y = 0; y < kHeight; y++)
                {
                    for (int32_t x = 0; x < kWidth; x++)
                    {
                        if (bits[y * kWidth + x] == PaletteIndex::transparent)
                            continue;
                        minX = std::min(minX, x);
                        maxX = std::max(maxX, x);
                        minY = std::min(minY, y);
                        maxY = std::max(maxY, y);
                    }
                }
                ScreenCoordsXY offset{ -3, -5 };
                if (maxX >= 0)
                    offset = { kOrigin.x - (minX + maxX + 1) / 2, kOrigin.y - (minY + maxY + 1) / 2 };
                it = offsets.emplace(key, offset).first;
            }
            return centre + it->second;
        }

        static void DrawBadge(RenderTarget& rt, const ScreenCoordsXY& centre, ImageId badge, int32_t radius)
        {
            GfxDrawSprite(rt, badge, centre - ScreenCoordsXY{ radius + 2, radius + 2 });
        }

        // Pictures of rides the park does not have. Their objects are not loaded, so each is loaded once, for a moment,
        // to copy its picture: one per window update, as cards come into view.
        static std::map<int16_t, Source> _absent;
        static std::vector<int16_t> _wanted;

        static const Source* AbsentSource(int16_t slot)
        {
            const auto found = _absent.find(slot);
            if (found != _absent.end())
                return found->second.size == 0 ? nullptr : &found->second;
            if (std::find(_wanted.begin(), _wanted.end(), slot) == _wanted.end())
                _wanted.push_back(slot);
            return nullptr;
        }

        static void LoadNextAbsent()
        {
            if (_wanted.empty())
                return;
            const auto slot = _wanted.front();
            _wanted.erase(_wanted.begin());
            auto& source = _absent[slot];

            auto& repository = GetContext()->GetObjectRepository();
            const auto* item = repository.FindObject(ResearchLayoutSlots()[slot].objects[0]);
            auto object = item == nullptr ? nullptr : repository.LoadObject(item, true);
            if (object == nullptr)
                return;
            object->Load();
            const auto key = "a" + std::to_string(slot);
            if (item->Type == ObjectType::ride)
            {
                auto& ride = static_cast<RideObject&>(*object);
                const auto image = ride.GetPreviewImage(ride.GetEntry().GetFirstNonNullRideType());
                if (image != kImageIndexUndefined)
                    source = RidePreview(key, image);
            }
            else if (item->Type == ObjectType::sceneryGroup)
            {
                const auto* entry = static_cast<const SceneryGroupEntry*>(object->GetLegacyData());
                source = SceneryIcon(key, entry->image);
            }
            object->Unload();
        }

        static void ClearAll()
        {
            Clear();
            _absent.clear();
            _wanted.clear();
        }
    } // namespace ResearchArt

    static void WindowResearchDevelopmentMouseUp(WidgetIndex widgetIndex);
    static void WindowResearchDevelopmentPrepareDraw(WindowBase* w);
    static void WindowResearchDevelopmentDraw(WindowBase* w, RenderTarget& rt);
    static void WindowResearchFundingMouseUp(WidgetIndex widgetIndex);
    static void WindowResearchFundingPrepareDraw(WindowBase* w);

    class ResearchWindow final : public Window
    {
    private:
        ResearchTab _treeTab = ResearchTab::transport;
        std::optional<uint16_t> _selectedNode;
        int32_t _treeTabFrame = 0;
        bool _treeTabChosen = false;
        std::array<uint8_t, EnumValue(ResearchTab::count)> _treeGroups{}; // the open group of each tab

    public:
        void onClose() override
        {
            ResearchArt::ClearAll();
        }

        void onOpen() override
        {
            setPage(WINDOW_RESEARCH_PAGE_TREE);
            ResearchUpdateUncompletedTypes();
        }

        void setPage(int32_t newPageIndex)
        {
            if (page == newPageIndex && !widgets.empty())
                return;

            page = newPageIndex;
            currentFrame = 0;

            invalidate();
            ScreenSize size = kWindowSizeFunding;
            if (newPageIndex == WINDOW_RESEARCH_PAGE_TREE)
                size = kWindowSizeTree;
            else if (newPageIndex == WINDOW_RESEARCH_PAGE_DEVELOPMENT)
                size = kWindowSizeDevelopment;
            // The tree page is large: keep it within small screens.
            width = std::min<int32_t>(size.width, std::max<int32_t>(ContextGetWidth(), kWindowSizeTreeMin.width));
            height = std::min<int32_t>(size.height, std::max<int32_t>(ContextGetHeight() - 60, kWindowSizeTreeMin.height));

            setWidgets(window_research_page_widgets[newPageIndex]);
            if (newPageIndex == WINDOW_RESEARCH_PAGE_TREE)
            {
                WindowSetResize(*this, kWindowSizeTreeMin, kWindowSizeTreeMax);
                initScrollWidgets();
                if (!_treeTabChosen)
                    ShowCurrentNodeTab();
            }
            else
            {
                WindowSetResize(*this, size, size);
            }
            invalidate();
        }

    private:
        void ShowCurrentNodeTab()
        {
            const auto& tree = ResearchTreeView(getGameState());
            if (tree.current && *tree.current < tree.nodes.size())
            {
                _treeTab = tree.nodes[*tree.current].tab;
                _treeGroups[EnumValue(_treeTab)] = tree.nodes[*tree.current].group;
                _selectedNode = tree.current;
            }
        }

        void onUpdate() override
        {
            // Tab animation
            if (++currentFrame >= window_research_tab_animation_loops[page])
                currentFrame = 0;
            invalidateWidget(WIDX_TAB_1 + page);

            if (page == WINDOW_RESEARCH_PAGE_TREE)
            {
                // Until the player picks a tab, follow what is being researched (it may only be chosen after opening).
                if (!_treeTabChosen && !_selectedNode)
                    ShowCurrentNodeTab();

                const auto& info = kTreeTabs[EnumValue(_treeTab)];
                if (++_treeTabFrame >= info.animationLoops)
                    _treeTabFrame = 0;
                ResearchArt::LoadNextAbsent();
                // Progress, payments and the queue change as the game runs.
                invalidate();
            }
        }

        void onResize() override
        {
            if (page == WINDOW_RESEARCH_PAGE_TREE)
                WindowSetResize(*this, kWindowSizeTreeMin, kWindowSizeTreeMax);
        }

        void onMouseDown(WidgetIndex widgetIndex) override
        {
            if (page == WINDOW_RESEARCH_PAGE_TREE && widgetIndex >= WIDX_TREE_TAB_1 && widgetIndex <= WIDX_TREE_TAB_LAST)
            {
                const auto tab = static_cast<ResearchTab>(widgetIndex - WIDX_TREE_TAB_1);
                if (tab != _treeTab)
                {
                    _treeTab = tab;
                    _treeTabChosen = true;
                    _treeTabFrame = 0;
                    ShowTreeFromTop();
                }
            }
            else if (page == WINDOW_RESEARCH_PAGE_TREE && widgetIndex >= WIDX_TREE_GROUP_1 && widgetIndex <= WIDX_TREE_GROUP_LAST)
            {
                auto& open = _treeGroups[EnumValue(_treeTab)];
                const auto group = static_cast<uint8_t>(widgetIndex - WIDX_TREE_GROUP_1);
                if (group != open)
                {
                    open = group;
                    _treeTabChosen = true;
                    ShowTreeFromTop();
                }
            }
        }

        void ShowTreeFromTop()
        {
            _selectedNode.reset();
            scrolls[0].contentOffsetX = 0;
            scrolls[0].contentOffsetY = 0;
            invalidate();
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            // Switch tab or close
            switch (widgetIndex)
            {
                case WIDX_CLOSE:
                {
                    close();
                    return;
                }
                case WIDX_TAB_1:
                case WIDX_TAB_2:
                case WIDX_TAB_3:
                {
                    setPage(widgetIndex - WIDX_TAB_1);
                    return;
                }
            }

            // Process mouse up for specific tab
            switch (page)
            {
                case WINDOW_RESEARCH_PAGE_TREE:
                {
                    TreeMouseUp(widgetIndex);
                    break;
                }
                case WINDOW_RESEARCH_PAGE_DEVELOPMENT:
                {
                    WindowResearchDevelopmentMouseUp(widgetIndex);
                    break;
                }
                case WINDOW_RESEARCH_PAGE_FUNDING:
                {
                    WindowResearchFundingMouseUp(widgetIndex);
                    break;
                }
            }
        }

        void onPrepareDraw() override
        {
            for (auto i = 0; i < WINDOW_RESEARCH_PAGE_COUNT; i++)
            {
                setWidgetPressed(WIDX_TAB_1 + i, false);
            }

            setWidgetPressed(WIDX_TAB_1 + page, true);

            switch (page)
            {
                case WINDOW_RESEARCH_PAGE_TREE:
                {
                    TreePrepareDraw();
                    break;
                }
                case WINDOW_RESEARCH_PAGE_DEVELOPMENT:
                {
                    WindowResearchDevelopmentPrepareDraw(this);
                    break;
                }
                case WINDOW_RESEARCH_PAGE_FUNDING:
                {
                    WindowResearchFundingPrepareDraw(this);
                    break;
                }
            }
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);
            DrawTabImages(rt);

            switch (page)
            {
                case WINDOW_RESEARCH_PAGE_TREE:
                {
                    TreeDraw(rt);
                    break;
                }
                case WINDOW_RESEARCH_PAGE_DEVELOPMENT:
                {
                    WindowResearchDevelopmentDraw(this, rt);
                    break;
                }
            }
        }

        ScreenSize onScrollGetSize(int32_t scrollIndex) override
        {
            const auto layout = TreeLayout();
            return { layout.contentWidth, layout.contentHeight };
        }

        void onScrollMouseDown(int32_t scrollIndex, const ScreenCoordsXY& screenCoords) override
        {
            const auto layout = TreeLayout();
            const auto& tree = ResearchTreeView(getGameState());
            for (auto index : layout.nodes)
            {
                const auto card = CardPosition(layout, tree.nodes[index]);
                if (screenCoords.x >= card.x - 4 && screenCoords.x < card.x + kCardSize + 4 && screenCoords.y >= card.y - 2
                    && screenCoords.y < card.y + kCardSize + 18)
                {
                    _selectedNode = index;
                    invalidate();
                    return;
                }
            }
        }

        void onScrollDraw(int32_t scrollIndex, RenderTarget& rt) override
        {
            TreeDrawLanes(rt);
        }

        void DrawTabImage(RenderTarget& rt, int32_t tabPage, int32_t spriteIndex, int32_t frames)
        {
            WidgetIndex widgetIndex = WIDX_TAB_1 + tabPage;

            if (!isWidgetDisabled(widgetIndex))
            {
                if (page == tabPage)
                {
                    spriteIndex += (currentFrame / 2) % frames;
                }

                GfxDrawSprite(
                    rt, ImageId(spriteIndex),
                    windowPos + ScreenCoordsXY{ widgets[widgetIndex].left, widgets[widgetIndex].top });
            }
        }

        void DrawTabImages(RenderTarget& rt)
        {
            DrawTabImage(rt, WINDOW_RESEARCH_PAGE_TREE, SPR_TAB_FINANCES_RESEARCH_0, 8);
            DrawTabImage(rt, WINDOW_RESEARCH_PAGE_DEVELOPMENT, SPR_TAB_TIMER_0, 8);
            DrawTabImage(rt, WINDOW_RESEARCH_PAGE_FUNDING, SPR_TAB_GEARS_0, 4);
        }

#pragma region Tree page

        struct Layout
        {
            std::vector<uint16_t> nodes; // the open group's cards
            int32_t tiers{};             // lanes, including any without cards
            int32_t firstColumn{};       // half cards
            int32_t offsetX{};           // centring within the lanes
            int32_t contentWidth{};
            int32_t contentHeight{};
        };

        bool IsShown(const ResearchNode& node) const
        {
            return node.tab == _treeTab && node.group == _treeGroups[EnumValue(_treeTab)]
                && (!node.item.isNull() || Config::Get().interface.researchShowAbsent);
        }

        Layout TreeLayout() const
        {
            Layout layout;
            const auto& tree = ResearchTreeView(getGameState());
            int32_t firstColumn = std::numeric_limits<int32_t>::max();
            int32_t lastColumn = 0;
            for (size_t i = 0; i < tree.nodes.size(); i++)
            {
                const auto& node = tree.nodes[i];
                if (!IsShown(node))
                    continue;
                layout.nodes.push_back(static_cast<uint16_t>(i));
                layout.tiers = std::max<int32_t>(layout.tiers, node.tier + 1);
                firstColumn = std::min<int32_t>(firstColumn, node.column);
                lastColumn = std::max<int32_t>(lastColumn, node.column);
            }
            layout.firstColumn = layout.nodes.empty() ? 0 : firstColumn;

            const auto& lanes = widgets[WIDX_TREE_LANES];
            const int32_t viewWidth = lanes.width() - 1 - kScrollBarWidth;
            const int32_t viewHeight = lanes.height() - 1 - kScrollBarWidth;
            const int32_t treeWidth = (lastColumn - layout.firstColumn + 2) * kHalfSlot + kLanePadding * 2;
            layout.contentWidth = std::max(kGutterWidth + treeWidth, viewWidth);
            layout.offsetX = kGutterWidth + (layout.contentWidth - kGutterWidth - treeWidth) / 2 + kLanePadding;
            layout.contentHeight = std::max(layout.tiers * kLaneHeight, viewHeight);
            return layout;
        }

        static ScreenCoordsXY CardPosition(const Layout& layout, const ResearchNode& node)
        {
            const int32_t centreX = layout.offsetX + (node.column - layout.firstColumn + 1) * kHalfSlot;
            return { centreX - kCardSize / 2, node.tier * kLaneHeight + kCardTop };
        }

        void TreePrepareDraw()
        {
            resizeFrame();

            // Category tabs: after the page tabs, touching, each as wide as its label (in the band just inside the page).
            int32_t x = kTreeTabsLeft;
            for (auto i = 0; i < EnumValue(ResearchTab::count); i++)
            {
                auto& widget = widgets[WIDX_TREE_TAB_1 + i];
                const int32_t labelWidth = getStringWidth(LanguageGetString(kTreeTabs[i].label), FontStyle::small);
                const int32_t tabWidth = std::max(kPageTabWidth, labelWidth + 9);
                widget.left = x;
                widget.right = x + tabWidth - 1;
                widget.top = 17;
                widget.bottom = 17 + 26;
                x += tabWidth;
            }

            const int32_t detailLeft = width - kDetailWidth - 6;
            auto& lanes = widgets[WIDX_TREE_LANES];
            lanes.left = 3;
            lanes.right = detailLeft - 8;
            lanes.bottom = height - 4;

            // The submenu strip, across the lanes, for tabs with several groups.
            const int32_t groups = ResearchLayoutGroupCount(_treeTab);
            const auto& groupNames = kTreeTabs[EnumValue(_treeTab)].groups;
            int32_t spare = lanes.right - lanes.left + 1;
            std::array<int32_t, kResearchMaxGroups> needed{};
            for (int32_t i = 0; i < groups && groups > 1; i++)
            {
                needed[i] = getStringWidth(LanguageGetString(groupNames[i]), FontStyle::small) + 38; // picture and margins
                spare -= needed[i];
            }
            int32_t groupLeft = lanes.left;
            for (int32_t i = 0; i < static_cast<int32_t>(kResearchMaxGroups); i++)
            {
                auto& widget = widgets[WIDX_TREE_GROUP_1 + i];
                widget.setVisible(groups > 1 && i < groups);
                if (groups <= 1 || i >= groups)
                    continue;
                const int32_t groupWidth = needed[i] + spare / groups;
                widget.left = groupLeft;
                widget.right = groupLeft + groupWidth - 4;
                widget.top = kTreeContentTop;
                widget.bottom = kTreeContentTop + 23;
                widget.tooltip = groupNames[i];
                groupLeft += groupWidth;
            }
            lanes.top = kTreeContentTop + (groups > 1 ? kGroupStripHeight : 0);

            auto& showAbsent = widgets[WIDX_TREE_SHOW_ABSENT];
            showAbsent.left = detailLeft;
            showAbsent.right = detailLeft + kDetailWidth - 14;
            showAbsent.top = height - 18;
            showAbsent.bottom = height - 7;
            widgetSetPressed(*this, WIDX_TREE_SHOW_ABSENT, Config::Get().interface.researchShowAbsent);

            // Queue and Research, one above the other across the column.
            // A taller window gives the description above them more room, up to a point.
            const int32_t buttonsTop = kTreeContentTop + 196 + std::clamp((height - 540) / 2, 0, 60);
            auto& queue = widgets[WIDX_TREE_QUEUE];
            queue.left = detailLeft;
            queue.right = detailLeft + kDetailWidth - 1;
            queue.top = buttonsTop;
            queue.bottom = buttonsTop + 19;
            auto& research = widgets[WIDX_TREE_RESEARCH];
            research.left = detailLeft;
            research.right = detailLeft + kDetailWidth - 1;
            research.top = buttonsTop + 24;
            research.bottom = buttonsTop + 43;

            // The buttons act on the selected node.
            auto& gameState = getGameState();
            const auto& tree = ResearchTreeView(gameState);
            if (_selectedNode && *_selectedNode >= tree.nodes.size())
                _selectedNode.reset();

            research.setVisible(_selectedNode.has_value());
            queue.setVisible(_selectedNode.has_value());
            queue.text = STR_RESEARCH_QUEUE_BUTTON;
            if (!_selectedNode)
                return;

            const auto isInvented = ResearchTreeInventedLookup(gameState);
            const auto state = ResearchTreeGetState(tree, *_selectedNode, isInvented);
            widgetSetDisabled(*this, WIDX_TREE_RESEARCH, state != ResearchNodeState::available);

            if (ResearchTreeQueuePosition(tree, *_selectedNode) != 0)
            {
                queue.text = STR_RESEARCH_DEQUEUE_BUTTON;
                widgetSetDisabled(*this, WIDX_TREE_QUEUE, false);
            }
            else
            {
                auto action = GameActions::ResearchSetNodeAction(
                    GameActions::ResearchSetNodeAction::Operation::enqueue, *_selectedNode);
                const auto result = GameActions::Query(&action, gameState);
                widgetSetDisabled(*this, WIDX_TREE_QUEUE, result.error != GameActions::Status::ok);
            }
        }

        void TreeMouseUp(WidgetIndex widgetIndex)
        {
            if (widgetIndex == WIDX_TREE_SHOW_ABSENT)
            {
                auto& show = Config::Get().interface.researchShowAbsent;
                show = !show;
                Config::Save();
                if (_selectedNode && ResearchTreeView(getGameState()).nodes[*_selectedNode].item.isNull())
                    _selectedNode.reset();
                invalidate();
                return;
            }
            if (!_selectedNode)
                return;

            using Operation = GameActions::ResearchSetNodeAction::Operation;
            auto& gameState = getGameState();
            if (widgetIndex == WIDX_TREE_RESEARCH)
            {
                auto action = GameActions::ResearchSetNodeAction(Operation::select, *_selectedNode);
                GameActions::Execute(&action, gameState);
            }
            else if (widgetIndex == WIDX_TREE_QUEUE)
            {
                const auto& tree = ResearchTreeView(gameState);
                const auto operation = ResearchTreeQueuePosition(tree, *_selectedNode) != 0 ? Operation::dequeue
                                                                                             : Operation::enqueue;
                auto action = GameActions::ResearchSetNodeAction(operation, *_selectedNode);
                GameActions::Execute(&action, gameState);
            }
        }

        void TreeDraw(RenderTarget& rt)
        {
            UiTheme::ScopedExactFills exactFills;
            DrawTreeTabs(rt);
            DrawGroupStrip(rt);
            DrawDetail(rt);
        }

        ImageId TabSpriteImage(ImageIndex index) const
        {
            const auto colour = UiTheme::isActive() ? UiTheme::spriteTint() : colours[1].colour;
            return ImageId(index).WithPrimary(colour);
        }

        // The game's tab sprite, stretched to the tab's width: its ends as drawn, its middle repeated.
        void DrawTabBackground(RenderTarget& rt, const ScreenCoordsXY& pos, int32_t tabWidth, bool active)
        {
            const auto image = TabSpriteImage(active ? SPR_TAB_ACTIVE : SPR_TAB);
            if (tabWidth <= 31)
            {
                GfxDrawSprite(rt, image, pos);
                return;
            }

            const auto drawPart = [&](int32_t spriteX, int32_t clipLeft, int32_t clipRight) {
                RenderTarget clipRT;
                if (ClipRenderTarget(clipRT, rt, pos + ScreenCoordsXY{ clipLeft, 0 }, clipRight - clipLeft, 28))
                    GfxDrawSprite(clipRT, image, { spriteX - clipLeft, 0 });
            };
            drawPart(0, 0, 15);
            for (int32_t x = 15; x < tabWidth - 15; x += 15)
                drawPart(x - 8, x, std::min(x + 15, tabWidth - 15));
            drawPart(tabWidth - 31, tabWidth - 15, tabWidth);
        }

        void DrawTreeTabs(RenderTarget& rt)
        {
            const auto palette = UiTheme::contentPalette();
            for (auto i = 0; i < EnumValue(ResearchTab::count); i++)
            {
                const auto& widget = widgets[WIDX_TREE_TAB_1 + i];
                const auto tab = static_cast<ResearchTab>(i);
                const auto& info = kTreeTabs[i];
                const bool active = EnumValue(_treeTab) == i;
                const auto pos = windowPos + ScreenCoordsXY{ widget.left, widget.top };
                const int32_t tabWidth = widget.width() + 1;

                DrawTabBackground(rt, pos, tabWidth, active);
                if (active)
                {
                    // The selected tab opens into the page: no page edge under it.
                    DrawRect(rt, pos.x + 1, windowPos.y + kTreePageTop, pos.x + tabWidth - 2, windowPos.y + kTreePageTop, palette.canvas);
                }

                int32_t frame = 0;
                if (active)
                    frame = _treeTabFrame / info.animationDivisor;
                if (tab == ResearchTab::thrill)
                    frame = kThrillTabAnimationSequence[std::min<size_t>(frame, std::size(kThrillTabAnimationSequence) - 1)];
                GfxDrawSprite(rt, TabSpriteImage(info.sprite + frame), pos + ScreenCoordsXY{ (tabWidth - kPageTabWidth) / 2, 0 });

                // The label, in the band just inside the page; the selected one sits on a gold pill.
                const auto labelCentre = windowPos
                    + ScreenCoordsXY{ widget.left + tabWidth / 2, kTreePageTop + 2 };
                if (active)
                {
                    const auto labelWidth = getStringWidth(LanguageGetString(info.label), FontStyle::small);
                    const int32_t l = labelCentre.x - labelWidth / 2 - 4;
                    const int32_t r = labelCentre.x + (labelWidth + 1) / 2 + 3;
                    DrawCapsule(rt, l - 1, labelCentre.y - 1, r + 1, labelCentre.y + 8, palette.accent);
                }
                drawText(
                    rt, labelCentre, info.label, Formatter(),
                    { ColourWithFlags{ active ? Colour::black : Colour::grey }, FontStyle::small, TextAlignment::centre });
            }
        }

        // The submenu: a button with a picture for each group, the open one in gold like the tab above it.
        void DrawGroupStrip(RenderTarget& rt)
        {
            const int32_t groups = ResearchLayoutGroupCount(_treeTab);
            if (groups <= 1)
                return;
            const auto palette = UiTheme::contentPalette();
            const auto& gameState = getGameState();
            const auto& tree = ResearchTreeView(gameState);
            const auto slots = ResearchLayoutSlots();
            for (int32_t i = 0; i < groups; i++)
            {
                const auto widgetIndex = static_cast<WidgetIndex>(WIDX_TREE_GROUP_1 + i);
                const auto& widget = widgets[widgetIndex];
                const auto l = windowPos.x + widget.left;
                const auto t = windowPos.y + widget.top;
                const auto r = windowPos.x + widget.right;
                const auto b = windowPos.y + widget.bottom;
                const bool open = _treeGroups[EnumValue(_treeTab)] == i;
                const bool hover = !open && widgetIsHighlighted(*this, widgetIndex);
                DrawCapsule(rt, l, t, r, b, open ? palette.accentDeep : palette.hairline);
                DrawCapsule(rt, l + 1, t + 1, r - 1, b - 1, open ? palette.accent : hover ? palette.stripe : palette.canvas);

                // The group's face: its first slot.
                const auto face = std::find_if(slots.begin(), slots.end(), [&](const ResearchSlot& slot) {
                    return slot.tab == _treeTab && slot.group == i;
                });
                const auto picture = ScreenCoordsXY{ l + 3, t + 2 };
                if (face != slots.end())
                    DrawPicture(rt, tree.nodes[face - slots.begin()], picture, 20, ResearchArt::Look::normal);

                auto ft = Formatter();
                ft.Add<StringId>(kTreeTabs[EnumValue(_treeTab)].groups[i]);
                drawTextEllipsised(
                    rt, { l + 27, t + 7 }, r - l - 29, open ? StringId{ STR_STRINGID } : StringId{ STR_RESEARCH_SOFT_STRINGID }, ft,
                    { ColourWithFlags{ Colour::black }, FontStyle::small });

                if (tree.current && tree.nodes[*tree.current].tab == _treeTab && tree.nodes[*tree.current].group == i)
                    DrawNowBadge(
                        rt, picture + ScreenCoordsXY{ 16, 15 }, WaitingForMoney(gameState, tree.nodes[*tree.current]).has_value(), 5);
            }
        }

        // The badge in a card's top right corner, and in front of each queue entry.
        static void DrawQueueBadge(
            RenderTarget& rt, const ScreenCoordsXY& centre, size_t position, int32_t baseRadius = kBadgeRadius)
        {
            const auto palette = UiTheme::contentPalette();
            const auto fill = position <= std::size(kQueueBadgeColours) ? kQueueBadgeColours[position - 1] : kQueueBadgeLater;
            const int32_t radius = position >= 10 ? baseRadius + 1 : baseRadius;
            ResearchArt::DrawBadge(
                rt, centre, ResearchArt::Badge(radius, fill, palette.ink, PaletteIndex::transparent, ResearchArt::Glyph::none, palette.ink),
                radius);
            const auto text = std::to_string(position);
            const auto style = radius >= 7 ? FontStyle::medium : FontStyle::small;
            drawText(
                rt, ResearchArt::CentredTextOrigin(text, style, centre), text, { ColourWithFlags{ Colour::black }, style });
        }

        // The item being researched: a gold badge with a play symbol, or a pale red pause while it waits for money.
        static void DrawNowBadge(RenderTarget& rt, const ScreenCoordsXY& centre, bool waiting, int32_t radius = kBadgeRadius)
        {
            const auto palette = UiTheme::contentPalette();
            const auto badge = waiting
                ? ResearchArt::Badge(radius, kQueueBadgeColours[4], palette.ink, PaletteIndex::transparent, ResearchArt::Glyph::pause, palette.ink)
                : ResearchArt::Badge(radius, palette.accent, palette.accentDeep, PaletteIndex::transparent, ResearchArt::Glyph::play, palette.ink);
            ResearchArt::DrawBadge(rt, centre, badge, radius);
        }

        // A node's picture: the build panel's for rides, the icon for scenery sets.
        static void DrawPicture(
            RenderTarget& rt, const ResearchNode& node, const ScreenCoordsXY& pos, int32_t size, ResearchArt::Look look)
        {
            const auto page = UiTheme::contentPalette().canvas;
            DrawRect(rt, pos.x, pos.y, pos.x + size - 1, pos.y + size - 1, page);

            // Icons are much smaller than a card: enlarged by a whole number, which keeps their pixels sharp, and centred.
            const auto draw = [&](int32_t sourceSize, const std::string& key, const auto& makeSource) {
                const auto shown = std::min(size, std::max(1, size / sourceSize) * sourceSize);
                const auto cached = ResearchArt::Find(ResearchArt::PictureKey(key, shown, look, page));
                const auto image = cached ? *cached : ResearchArt::Picture(makeSource(), shown, look, page);
                GfxDrawSprite(rt, image, pos + ScreenCoordsXY{ (size - shown) / 2, (size - shown) / 2 });
            };

            if (node.item.isNull())
            {
                if (const auto* source = ResearchArt::AbsentSource(node.slot))
                    draw(source->size, source->key, [&]() -> const auto& { return *source; });
            }
            else if (node.item.type == Research::EntryType::ride)
            {
                auto* rideObj = GetContext()->GetObjectManager().GetLoadedObject<RideObject>(node.item.entryIndex);
                const auto image = rideObj == nullptr ? kImageIndexUndefined : rideObj->GetPreviewImage(node.item.baseRideType);
                const auto key = "r" + std::to_string(image);
                if (image != kImageIndexUndefined)
                    draw(ResearchArt::kPreviewSize, key, [&]() { return ResearchArt::RidePreview(key, image); });
            }
            else if (const auto* entry = ObjectEntryManager::GetObjectEntry<SceneryGroupEntry>(node.item.entryIndex))
            {
                const auto key = "s" + std::to_string(entry->image);
                draw(ResearchArt::kIconSize, key, [&]() { return ResearchArt::SceneryIcon(key, entry->image); });
            }
        }

        static ResearchArt::Look LookOf(ResearchNodeState state)
        {
            if (state == ResearchNodeState::absent)
                return ResearchArt::Look::grey;
            return state == ResearchNodeState::locked ? ResearchArt::Look::faded : ResearchArt::Look::normal;
        }

        static bool IsQuiet(ResearchNodeState state)
        {
            return state == ResearchNodeState::locked || state == ResearchNodeState::absent;
        }

        void DrawCard(
            RenderTarget& rt, const ScreenCoordsXY& pos, const ResearchTree& tree, uint16_t index, ResearchNodeState state)
        {
            const auto palette = UiTheme::contentPalette();
            const auto& gameState = getGameState();
            const auto& node = tree.nodes[index];
            const int32_t l = pos.x;
            const int32_t t = pos.y;
            const int32_t r = l + kCardSize - 1;
            const int32_t b = t + kCardSize - 1;

            // Frame, two pixels: gold with a deep gold edge when owned or being researched, gold when it can be
            // researched, pale when locked.
            PaletteIndex frame = palette.accent;
            PaletteIndex edge = palette.accent;
            if (state == ResearchNodeState::owned || state == ResearchNodeState::researching)
                edge = palette.accentDeep;
            else if (IsQuiet(state))
                frame = edge = palette.hairline;
            DrawRect(rt, l + 1, t + 1, r - 1, b - 1, frame);
            DrawCutOutline(rt, l, t, r, b, edge);

            const auto picture = ScreenCoordsXY{ l + 2, t + 2 };
            const int32_t pictureSize = kCardSize - 4;
            DrawPicture(rt, node, picture, pictureSize, LookOf(state));

            if (state == ResearchNodeState::locked)
            {
                const auto centre = picture + ScreenCoordsXY{ pictureSize / 2, pictureSize / 2 };
                ResearchArt::DrawBadge(
                    rt, centre,
                    ResearchArt::Badge(9, palette.canvas, palette.hairline, palette.canvas, ResearchArt::Glyph::none, palette.ink),
                    9);
                DrawPadlock(rt, centre + ScreenCoordsXY{ -3, -4 }, palette.ink);
            }

            if (state == ResearchNodeState::researching)
            {
                // Progress, along the bottom of the picture.
                const int32_t barL = picture.x + 4;
                const int32_t barR = picture.x + pictureSize - 5;
                const int32_t barB = picture.y + pictureSize - 4;
                DrawCapsule(rt, barL - 1, barB - 6, barR + 1, barB, palette.accentDeep);
                DrawCapsule(rt, barL, barB - 5, barR, barB - 1, palette.canvas);
                const int32_t filled = std::max<int32_t>(2, (barR - barL + 1) * static_cast<int32_t>(node.progress) / static_cast<int32_t>(kResearchNodeDuration));
                DrawRect(rt, barL + 1, barB - 4, barL + filled - 1, barB - 2, palette.accent);
            }

            // Top right corner: a tick when owned, play while researched, the position when queued.
            const auto corner = ScreenCoordsXY{ r - kBadgeRadius - 3, t + kBadgeRadius + 3 };
            if (state == ResearchNodeState::owned)
            {
                ResearchArt::DrawBadge(
                    rt, corner,
                    ResearchArt::Badge(
                        kBadgeRadius, palette.accent, palette.accentDeep, PaletteIndex::transparent, ResearchArt::Glyph::tick, palette.ink),
                    kBadgeRadius);
            }
            else if (state == ResearchNodeState::absent)
            {
                ResearchArt::DrawBadge(
                    rt, corner,
                    ResearchArt::Badge(
                        kBadgeRadius, palette.canvas, palette.inkSoft, PaletteIndex::transparent, ResearchArt::Glyph::prohibit,
                        palette.inkSoft),
                    kBadgeRadius);
            }
            else if (state == ResearchNodeState::researching)
            {
                DrawNowBadge(rt, corner, WaitingForMoney(gameState, node).has_value());
            }
            if (const auto position = ResearchTreeQueuePosition(tree, index); position != 0)
            {
                DrawQueueBadge(rt, corner, position);
            }

            if (_selectedNode == index)
            {
                // Two pixel dashes, a little outside the card.
                for (int32_t i = 3; i <= 4; i++)
                {
                    DrawDashedH(rt, l - 4, r + 4, t - i, palette.ink);
                    DrawDashedH(rt, l - 4, r + 4, b + i, palette.ink);
                    DrawDashedV(rt, l - i, t - 4, b + 4, palette.ink);
                    DrawDashedV(rt, r + i, t - 4, b + 4, palette.ink);
                }
            }

            auto ft = Formatter();
            const auto name = ShortName(tree, index);
            ft.Add<const char*>(name.c_str());
            constexpr int32_t kNameWidth = kHalfSlot * 2 - 4;
            const auto nameStyle = getStringWidth(name, FontStyle::medium) <= kNameWidth ? FontStyle::medium : FontStyle::small;
            drawTextEllipsised(
                rt, { l + kCardSize / 2, b + 6 }, kNameWidth,
                IsQuiet(state) ? StringId{ STR_RESEARCH_SOFT_STRING } : StringId{ STR_STRING }, ft,
                { ColourWithFlags{ Colour::black }, nameStyle, TextAlignment::centre });
        }

        void TreeDrawLanes(RenderTarget& rt)
        {
            UiTheme::ScopedExactFills exactFills;
            const auto palette = UiTheme::contentPalette();
            auto& gameState = getGameState();
            const auto& tree = ResearchTreeView(gameState);
            const auto isInvented = ResearchTreeInventedLookup(gameState);
            const auto layout = TreeLayout();

            DrawRect(rt, rt.x, rt.y, rt.x + rt.width - 1, rt.y + rt.height - 1, palette.canvas);

            if (layout.nodes.empty())
            {
                const auto message = _treeTab == ResearchTab::perks ? STR_RESEARCH_PERKS_COMING : STR_RESEARCH_TAB_EMPTY;
                drawTextWrapped(
                    rt, { layout.contentWidth / 2, 40 }, std::max(layout.contentWidth - 40, 100), message, Formatter(),
                    { ColourWithFlags{ Colour::black }, TextAlignment::centre });
                return;
            }

            // Tier lanes: alternating bands with the tier and its price in a gutter on the left. The colours are counted from
            // the bottom, so the last lane never has the colour of the page below it.
            const bool showPrices = !gameState.park.flags.has(ParkFlag::noMoney);
            const int32_t viewRight = rt.x + rt.width - 1;
            for (int32_t tier = 0; tier < layout.tiers; tier++)
            {
                const int32_t top = tier * kLaneHeight;
                if ((layout.tiers - tier) % 2 == 1)
                    DrawRect(rt, 0, top, viewRight, top + kLaneHeight - 1, palette.stripe);

                auto ft = Formatter();
                ft.Add<int16_t>(static_cast<int16_t>(tier));
                drawText(
                    rt, { 7, top + kLaneHeight / 2 - (showPrices ? 11 : 5) }, STR_RESEARCH_TIER, ft,
                    { ColourWithFlags{ Colour::grey }, FontStyle::small });
                if (showPrices)
                {
                    ft = Formatter();
                    ft.Add<money64>(ResearchNodePrice(static_cast<uint8_t>(tier)));
                    drawText(
                        rt, { 7, top + kLaneHeight / 2 - 1 }, STR_RESEARCH_TIER_PRICE, ft, { ColourWithFlags{ Colour::darkYellow } });
                }
            }

            const int32_t treeBottom = layout.tiers * kLaneHeight;
            DrawRect(rt, kGutterWidth - 1, 0, kGutterWidth - 1, treeBottom - 1, palette.hairline);
            DrawRect(rt, 0, treeBottom, viewRight, treeBottom, palette.hairline);

            DrawEdges(rt, layout, tree, isInvented);

            for (auto index : layout.nodes)
            {
                DrawCard(rt, CardPosition(layout, tree.nodes[index]), tree, index, ResearchTreeGetState(tree, index, isInvented));
            }
        }

        // The lines from a node: from its parents, or, with absent rides hidden, from what those parents need.
        static std::vector<uint16_t> LineParents(const ResearchTree& tree, uint16_t index)
        {
            if (!Config::Get().interface.researchShowAbsent)
                return ResearchTreeRequirements(tree, index);
            std::vector<uint16_t> parents;
            for (auto parent : tree.nodes[index].parents)
            {
                if (parent != kResearchNodeNone)
                    parents.push_back(static_cast<uint16_t>(parent));
            }
            return parents;
        }

        // Lines run from below a parent's name straight down, then across just above the child: solid gold once the
        // parent is owned, dashed until then.
        static void DrawEdges(
            RenderTarget& rt, const Layout& layout, const ResearchTree& tree, const ResearchIsInventedFunc& isInvented)
        {
            const auto palette = UiTheme::contentPalette();
            const auto centreOf = [&](uint16_t index) { return CardPosition(layout, tree.nodes[index]).x + kCardSize / 2; };

            // Children that share a parent share the line across. Unrelated ones above the same tier get their own
            // height where they would overlap.
            struct Family
            {
                std::vector<uint16_t> children;
                std::vector<uint16_t> parents;
                int32_t left;
                int32_t right;
                int32_t track{};
            };
            for (int32_t tier = 0; tier < layout.tiers; tier++)
            {
                std::vector<Family> families;
                for (auto index : layout.nodes)
                {
                    if (tree.nodes[index].tier != tier)
                        continue;
                    Family family{ { index }, LineParents(tree, index), centreOf(index), centreOf(index) };
                    if (family.parents.empty())
                        continue;
                    for (auto parent : family.parents)
                    {
                        family.left = std::min(family.left, centreOf(parent));
                        family.right = std::max(family.right, centreOf(parent));
                    }
                    for (auto it = families.begin(); it != families.end();)
                    {
                        const bool related = std::any_of(it->parents.begin(), it->parents.end(), [&](uint16_t parent) {
                            return std::find(family.parents.begin(), family.parents.end(), parent) != family.parents.end();
                        });
                        if (!related)
                        {
                            it++;
                            continue;
                        }
                        family.children.insert(family.children.end(), it->children.begin(), it->children.end());
                        family.parents.insert(family.parents.end(), it->parents.begin(), it->parents.end());
                        family.left = std::min(family.left, it->left);
                        family.right = std::max(family.right, it->right);
                        it = families.erase(it);
                    }
                    families.push_back(std::move(family));
                }

                for (size_t i = 0; i < families.size(); i++)
                {
                    auto& family = families[i];
                    for (size_t j = 0; j < i; j++)
                    {
                        const auto& other = families[j];
                        if (other.left <= family.right && family.left <= other.right)
                            family.track = std::min(3, std::max(family.track, other.track + 1));
                    }
                    for (auto child : family.children)
                        DrawEdgesTo(rt, layout, tree, isInvented, child, family.track, palette);
                }
            }
        }

        static void DrawEdgesTo(
            RenderTarget& rt, const Layout& layout, const ResearchTree& tree, const ResearchIsInventedFunc& isInvented,
            uint16_t child, int32_t track, const UiTheme::ContentPalette& palette)
        {
            const auto at = CardPosition(layout, tree.nodes[child]);
            const int32_t elbowY = at.y - kElbowRise - track * 4;
            auto parents = LineParents(tree, child);
            std::sort(parents.begin(), parents.end(), [&](uint16_t a, uint16_t b) {
                return tree.nodes[a].column < tree.nodes[b].column;
            });
            for (size_t i = 0; i < parents.size(); i++)
            {
                const auto& parent = tree.nodes[parents[i]];
                const auto from = CardPosition(layout, parent);
                const int32_t parentX = from.x + kCardSize / 2;
                // Several requirements arrive at separate points, so a line shared with a neighbour can't be misread.
                const int32_t childX = at.x + kCardSize / 2
                    + (static_cast<int32_t>(i) * 2 - static_cast<int32_t>(parents.size()) + 1) * 9;
                const int32_t startY = from.y + kCardSize + 18;
                const int32_t endY = at.y - 4;
                const int32_t left = std::min(parentX, childX);
                const int32_t right = std::max(parentX, childX);
                if (!parent.item.isNull() && isInvented(parent.item))
                {
                    DrawRect(rt, parentX, startY, parentX, elbowY, palette.accentDeep);
                    DrawRect(rt, left, elbowY, right, elbowY, palette.accentDeep);
                    DrawRect(rt, childX, elbowY, childX, endY, palette.accentDeep);
                }
                else
                {
                    DrawDashedV(rt, parentX, startY, elbowY, palette.border);
                    DrawDashedH(rt, left, right, elbowY, palette.border);
                    DrawDashedV(rt, childX, elbowY, endY, palette.border);
                }
            }
        }

        // Research waits at a price part it can't pay: the amount it is waiting for.
        static std::optional<money64> WaitingForMoney(const GameState_t& gameState, const ResearchNode& node)
        {
            if (gameState.park.flags.has(ParkFlag::noMoney) || node.partsPaid >= kResearchPriceParts)
                return std::nullopt;
            if (node.progress + 1 < ResearchNodePartThreshold(node.partsPaid))
                return std::nullopt;
            const auto amount = ResearchNodePricePart(node.tier, node.partsPaid);
            if (gameState.park.cash >= amount)
                return std::nullopt;
            return amount;
        }

        // The detail column's two buttons: Research filled gold, Queue outlined.
        void DrawButton(RenderTarget& rt, WidgetIndex widgetIndex, bool primary)
        {
            const auto& widget = widgets[widgetIndex];
            if (!widget.isVisible())
                return;
            const auto palette = UiTheme::contentPalette();
            const int32_t l = windowPos.x + widget.left;
            const int32_t t = windowPos.y + widget.top;
            const int32_t r = windowPos.x + widget.right;
            const int32_t b = windowPos.y + widget.bottom;
            const bool disabled = widgetIsDisabled(*this, widgetIndex);
            const bool hover = !disabled && widgetIsHighlighted(*this, widgetIndex);

            if (disabled)
            {
                DrawCapsule(rt, l, t, r, b, palette.hairline);
                DrawCapsule(rt, l + 1, t + 1, r - 1, b - 1, palette.canvas);
            }
            else if (primary)
            {
                DrawCapsule(rt, l, t, r, b, palette.accentDeep);
                DrawCapsule(rt, l + 1, t + 1, r - 1, b - 1, hover ? palette.select : palette.accent);
            }
            else
            {
                DrawCapsule(rt, l, t, r, b, palette.accent);
                DrawCapsule(rt, l + 1, t + 1, r - 1, b - 1, hover ? palette.select : palette.canvas);
            }
            auto ft = Formatter();
            ft.Add<StringId>(widget.text);
            drawText(
                rt, { (l + r) / 2 + 1, t + (b - t) / 2 - 5 }, disabled ? StringId{ STR_RESEARCH_SOFT_STRINGID } : StringId{ STR_STRINGID }, ft,
                { ColourWithFlags{ Colour::black }, TextAlignment::centre });
        }

        void DrawDetail(RenderTarget& rt)
        {
            const auto palette = UiTheme::contentPalette();
            auto& gameState = getGameState();
            const auto& tree = ResearchTreeView(gameState);
            const auto isInvented = ResearchTreeInventedLookup(gameState);
            const int32_t left = width - kDetailWidth - 6;
            auto pos = windowPos + ScreenCoordsXY{ left, kTreeContentTop + 2 };
            const auto ink = TextPaint{ ColourWithFlags{ Colour::black } };
            const auto soft = TextPaint{ ColourWithFlags{ Colour::grey }, FontStyle::small };
            const auto body = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };

            DrawRect(
                rt, windowPos.x + left - 5, windowPos.y + kTreeContentTop, windowPos.x + left - 5, windowPos.y + height - 5,
                palette.hairline);

            if (!_selectedNode)
            {
                drawTextWrapped(rt, pos + ScreenCoordsXY{ 0, 40 }, kDetailWidth, STR_RESEARCH_SELECT_A_NODE, Formatter(), ink);
            }
            else
            {
                const auto index = *_selectedNode;
                const auto& node = tree.nodes[index];
                const auto state = ResearchTreeGetState(tree, index, isInvented);

                // The large picture, the build panel's preview at full size, in a gold frame.
                const auto frameColour = IsQuiet(state) ? palette.hairline : palette.accent;
                DrawCutOutline(rt, pos.x, pos.y, pos.x + 117, pos.y + 117, frameColour);
                DrawRect(rt, pos.x + 1, pos.y + 1, pos.x + 116, pos.y + 1, frameColour);
                DrawRect(rt, pos.x + 1, pos.y + 116, pos.x + 116, pos.y + 116, frameColour);
                DrawRect(rt, pos.x + 1, pos.y + 2, pos.x + 1, pos.y + 115, frameColour);
                DrawRect(rt, pos.x + 116, pos.y + 2, pos.x + 116, pos.y + 115, frameColour);
                DrawPicture(rt, node, pos + ScreenCoordsXY{ 3, 3 }, 112, LookOf(state));

                // Beside it: name, tab and tier, price, and what it requires.
                auto side = pos + ScreenCoordsXY{ 125, 0 };
                const int32_t sideWidth = kDetailWidth - 125;
                auto ft = Formatter();
                const auto name = NodeName(tree, index);
                ft.Add<const char*>(name.c_str());
                side.y += drawTextWrapped(rt, side, sideWidth, STR_STRING, ft, ink) + 1;
                ft = Formatter();
                const auto& tabInfo = kTreeTabs[EnumValue(node.tab)];
                const auto groupName = tabInfo.groups[node.group];
                ft.Add<StringId>(groupName == 0 ? tabInfo.label : groupName);
                ft.Add<int16_t>(node.tier);
                drawTextEllipsised(rt, side, sideWidth, STR_RESEARCH_NODE_SUBTITLE, ft, soft);
                side.y += 14;

                if (!gameState.park.flags.has(ParkFlag::noMoney) && state != ResearchNodeState::owned
                    && state != ResearchNodeState::absent)
                {
                    ft = Formatter();
                    ft.Add<money64>(ResearchNodePrice(node.tier));
                    drawText(rt, side, STR_RESEARCH_NODE_PRICE, ft, body);
                    side.y += 13;
                }

                // What it really needs here: rides the park does not have pass their own requirements on.
                const auto requirements = ResearchTreeRequirements(tree, index);
                if (state != ResearchNodeState::absent)
                {
                    drawText(
                        rt, side, requirements.empty() ? STR_RESEARCH_NODE_REQUIRES_NOTHING : STR_RESEARCH_NODE_REQUIRES, Formatter(),
                        body);
                    side.y += 11;
                    for (auto required : requirements)
                    {
                        ft = Formatter();
                        const auto requiredName = NodeName(tree, required);
                        ft.Add<const char*>(requiredName.c_str());
                        drawTextEllipsised(rt, side, sideWidth - 10, STR_STRING, ft, body);
                        if (isInvented(tree.nodes[required].item))
                            DrawTick(rt, { side.x + sideWidth - 7, side.y + 1 }, kQueueBadgeColours[0]);
                        side.y += 10;
                    }
                }

                // Below: state, description and what it opens up.
                pos.y += 122;
                StringId stateText = STR_RESEARCH_NODE_AVAILABLE;
                ft = Formatter();
                switch (state)
                {
                    case ResearchNodeState::owned:
                        stateText = STR_RESEARCH_NODE_OWNED;
                        break;
                    case ResearchNodeState::researching:
                        stateText = STR_RESEARCH_NODE_RESEARCHING;
                        break;
                    case ResearchNodeState::locked:
                        stateText = STR_RESEARCH_NODE_LOCKED;
                        break;
                    case ResearchNodeState::absent:
                        stateText = STR_RESEARCH_NODE_ABSENT;
                        break;
                    case ResearchNodeState::available:
                        break;
                }
                if (const auto position = ResearchTreeQueuePosition(tree, index); position != 0)
                {
                    stateText = STR_RESEARCH_NODE_QUEUED;
                    ft.Add<int16_t>(static_cast<int16_t>(position));
                }
                drawTextEllipsised(rt, pos, kDetailWidth, stateText, ft, body);
                pos.y += 13;

                const int32_t textBottom = windowPos.y + widgets[WIDX_TREE_QUEUE].top - 4;
                RenderTarget clipRT;
                if (ClipRenderTarget(clipRT, rt, pos, kDetailWidth, std::max(1, textBottom - pos.y)))
                {
                    int32_t y = 0;
                    if (const auto description = ResearchItemDescription(node.item); description != kStringIdNone)
                    {
                        auto descriptionFt = Formatter();
                        descriptionFt.Add<StringId>(description);
                        y += drawTextWrapped(clipRT, { 0, y }, kDetailWidth, STR_RESEARCH_SOFT_STRINGID, descriptionFt, soft) + 3;
                    }

                    std::string unlocks;
                    for (uint16_t other = 0; other < tree.nodes.size() && !node.item.isNull(); other++)
                    {
                        const auto& otherNode = tree.nodes[other];
                        if (otherNode.tab != node.tab || otherNode.group != node.group || otherNode.item.isNull())
                            continue;
                        const auto needs = ResearchTreeRequirements(tree, other);
                        if (std::find(needs.begin(), needs.end(), index) == needs.end())
                            continue;
                        if (!unlocks.empty())
                            unlocks += ", ";
                        unlocks += NodeName(tree, other);
                    }
                    if (!unlocks.empty())
                    {
                        ft = Formatter();
                        ft.Add<const char*>(unlocks.c_str());
                        drawTextWrapped(clipRT, { 0, y }, kDetailWidth, STR_RESEARCH_UNLOCKS, ft, soft);
                    }
                }

                DrawButton(rt, WIDX_TREE_RESEARCH, true);
                DrawButton(rt, WIDX_TREE_QUEUE, false);
            }

            // Below the buttons: what is being researched now, and the queue.
            pos = windowPos + ScreenCoordsXY{ left, widgets[WIDX_TREE_RESEARCH].bottom + 10 };
            DrawRect(rt, pos.x, pos.y - 4, pos.x + kDetailWidth - 1, pos.y - 4, palette.hairline);
            if (!tree.current || *tree.current >= tree.nodes.size())
            {
                drawText(rt, pos, STR_RESEARCH_NOW_NOTHING, Formatter(), ink);
                pos.y += 14;
            }
            else
            {
                const auto& current = tree.nodes[*tree.current];
                auto ft = Formatter();
                const auto name = NodeName(tree, *tree.current);
                ft.Add<const char*>(name.c_str());
                drawTextEllipsised(rt, pos, kDetailWidth, STR_RESEARCH_NOW, ft, ink);
                pos.y += 13;

                // A rounded gold bar on a white track, as in the design.
                const int32_t barR = pos.x + kDetailWidth - 1;
                DrawCapsule(rt, pos.x, pos.y, barR, pos.y + 8, palette.accent);
                DrawCapsule(rt, pos.x + 1, pos.y + 1, barR - 1, pos.y + 7, palette.canvas);
                const int32_t filled = (kDetailWidth - 2) * static_cast<int32_t>(current.progress) / static_cast<int32_t>(kResearchNodeDuration);
                if (filled >= 5)
                    DrawCapsule(rt, pos.x + 1, pos.y + 1, pos.x + filled, pos.y + 7, palette.accent);
                else if (filled > 0)
                    DrawRect(rt, pos.x + 2, pos.y + 3, pos.x + 1 + filled, pos.y + 5, palette.accent);
                pos.y += 13;

                // The next price part and the day it falls due; once all are paid, the day research finishes.
                ft = Formatter();
                StringId paymentText = STR_RESEARCH_FULLY_PAID;
                ResearchDate due{};
                if (current.partsPaid < kResearchPriceParts && !gameState.park.flags.has(ParkFlag::noMoney))
                {
                    paymentText = STR_RESEARCH_NEXT_PAYMENT;
                    ft.Add<money64>(ResearchNodePricePart(current.tier, current.partsPaid));
                    due = ResearchDateAtProgress(current, ResearchNodePartThreshold(current.partsPaid));
                }
                else
                {
                    due = ResearchDateAtProgress(current, kResearchNodeDuration);
                }
                ft.Add<StringId>(DateDayNames[due.day]);
                ft.Add<StringId>(DateGameMonthNames[due.month]);
                drawTextEllipsised(rt, pos, kDetailWidth, paymentText, ft, soft);
                pos.y += 11;

                if (const auto waiting = WaitingForMoney(gameState, current))
                {
                    ft = Formatter();
                    ft.Add<money64>(*waiting);
                    drawText(rt, pos, STR_RESEARCH_WAITING_FOR_MONEY, ft, ink);
                    pos.y += 11;
                }
                pos.y += 4;
            }

            auto ft = Formatter();
            ft.Add<int16_t>(static_cast<int16_t>(tree.queue.size()));
            drawText(rt, pos, STR_RESEARCH_QUEUE_HEADING, ft, ink);
            pos.y += 13;

            // The queue: what is being researched first (unnumbered), then each entry behind its position badge.
            const int32_t bottom = windowPos.y + widgets[WIDX_TREE_SHOW_ABSENT].top - 4;
            if (tree.current && *tree.current < tree.nodes.size())
            {
                const auto& current = tree.nodes[*tree.current];
                DrawNowBadge(rt, pos + ScreenCoordsXY{ 8, 6 }, WaitingForMoney(gameState, current).has_value(), 6);
                ft = Formatter();
                const auto name = NodeName(tree, *tree.current);
                ft.Add<const char*>(name.c_str());
                drawTextEllipsised(
                    rt, pos + ScreenCoordsXY{ 20, 1 }, kDetailWidth - 20, STR_STRING, ft, body);
                pos.y += 17;
            }
            for (size_t i = 0; i < tree.queue.size(); i++)
            {
                if (tree.queue[i] >= tree.nodes.size())
                    continue;
                if (pos.y + 28 > bottom && i + 1 < tree.queue.size())
                {
                    ft = Formatter();
                    ft.Add<int16_t>(static_cast<int16_t>(tree.queue.size() - i));
                    drawText(rt, pos, STR_RESEARCH_QUEUE_MORE, ft, soft);
                    break;
                }
                DrawQueueBadge(rt, pos + ScreenCoordsXY{ 8, 6 }, i + 1, 6);
                ft = Formatter();
                const auto name = NodeName(tree, tree.queue[i]);
                ft.Add<const char*>(name.c_str());
                drawTextEllipsised(
                    rt, pos + ScreenCoordsXY{ 20, 1 }, kDetailWidth - 20, STR_STRING, ft, body);
                pos.y += 17;
            }
        }

#pragma endregion
    };

    WindowBase* ResearchOpen()
    {
        auto* windowMgr = GetWindowManager();
        auto* window = windowMgr->FocusOrCreate<ResearchWindow>(
            WindowClass::research, kWindowSizeTree, { WindowFlag::higherContrastOnPress, WindowFlag::resizable });
        window->setPage(WINDOW_RESEARCH_PAGE_TREE);
        return window;
    }

#pragma region Development page

    static void WindowResearchDevelopmentMouseUp(WidgetIndex widgetIndex)
    {
        const auto& gameState = getGameState();
        if (widgetIndex == WIDX_LAST_DEVELOPMENT_BUTTON)
        {
            News::OpenSubject(News::ItemType::research, gameState.researchLastItem->rawValue);
        }
    }

    static void WindowResearchDevelopmentPrepareDraw(WindowBase* w)
    {
        w->widgets[WIDX_LAST_DEVELOPMENT_BUTTON].setHidden();

        // Display button to link to the last development, if there is one
        const auto& gameState = getGameState();
        if (gameState.researchLastItem.has_value())
        {
            auto type = gameState.researchLastItem->type;
            w->widgets[WIDX_LAST_DEVELOPMENT_BUTTON].setVisible();
            const auto image = type == Research::EntryType::ride ? SPR_NEW_RIDE : SPR_NEW_SCENERY;
            w->widgets[WIDX_LAST_DEVELOPMENT_BUTTON].image = ImageId(image);
        }
    }

    static void WindowResearchDevelopmentDraw(WindowBase* w, RenderTarget& rt)
    {
        const auto& gameState = getGameState();

        auto screenCoords = w->windowPos
            + ScreenCoordsXY{ 10, w->widgets[WIDX_CURRENTLY_IN_DEVELOPMENT_GROUP].top + 12 };

        if (gameState.researchProgressStage == RESEARCH_STAGE_FINISHED_ALL)
        {
            // Research type
            auto ft = Formatter();
            ft.Add<StringId>(STR_RESEARCH_UNKNOWN);
            drawTextWrapped(rt, screenCoords, 296, STR_RESEARCH_TYPE_LABEL, ft);
            screenCoords.y += 25;

            // Progress
            ft = Formatter();
            ft.Add<StringId>(STR_RESEARCH_COMPLETED_AL);
            drawTextWrapped(rt, screenCoords, 296, STR_RESEARCH_PROGRESS_LABEL, ft);
            screenCoords.y += 15;

            // Expected
            ft = Formatter();
            ft.Add<StringId>(STR_RESEARCH_STAGE_UNKNOWN);
            drawText(rt, screenCoords, STR_RESEARCH_EXPECTED_LABEL, ft);
        }
        else
        {
            // Research type
            auto ft = Formatter();
            StringId label = STR_RESEARCH_TYPE_LABEL;
            if (gameState.researchProgressStage == RESEARCH_STAGE_INITIAL_RESEARCH)
            {
                ft.Add<StringId>(STR_RESEARCH_UNKNOWN);
            }
            // The research tree: the player chose the item, so it is named from the start.
            else if (gameState.researchNextItem->type == Research::EntryType::ride)
            {
                const auto& rtd = GetRideTypeDescriptor(gameState.researchNextItem->baseRideType);
                if (rtd.flags.has(RtdFlag::listVehiclesSeparately))
                {
                    ft.Add<StringId>(gameState.researchNextItem->getName());
                }
                else if (gameState.researchNextItem->flags & RESEARCH_ENTRY_FLAG_FIRST_OF_TYPE)
                {
                    ft.Add<StringId>(rtd.Naming.Name);
                }
                else
                {
                    ft.Add<StringId>(gameState.researchNextItem->getName());
                    ft.Add<StringId>(rtd.Naming.Name);
                    label = STR_RESEARCH_TYPE_LABEL_VEHICLE;
                }
            }
            else
            {
                ft.Add<StringId>(gameState.researchNextItem->getName());
            }
            drawTextWrapped(rt, screenCoords, 296, label, ft);
            screenCoords.y += 25;

            // Progress
            ft = Formatter();
            ft.Add<StringId>(ResearchStageNames[gameState.researchProgressStage]);
            drawTextWrapped(rt, screenCoords, 296, STR_RESEARCH_PROGRESS_LABEL, ft);
            screenCoords.y += 15;

            // Expected
            ft = Formatter();
            if (gameState.researchProgressStage != RESEARCH_STAGE_INITIAL_RESEARCH && gameState.researchExpectedDay != 255)
            {
                // TODO: Should probably use game date format setting
                ft.Add<StringId>(STR_RESEARCH_EXPECTED_FORMAT);
                ft.Add<StringId>(DateDayNames[gameState.researchExpectedDay]);
                ft.Add<StringId>(DateGameMonthNames[gameState.researchExpectedMonth]);
            }
            else
            {
                ft.Add<StringId>(STR_RESEARCH_STAGE_UNKNOWN);
            }
            drawText(rt, screenCoords, STR_RESEARCH_EXPECTED_LABEL, ft);
        }

        // Last development
        screenCoords = w->windowPos + ScreenCoordsXY{ 10, w->widgets[WIDX_LAST_DEVELOPMENT_GROUP].top + 12 };

        if (gameState.researchLastItem.has_value())
        {
            StringId lastDevelopmentFormat = kStringIdEmpty;
            auto ft = Formatter();
            if (gameState.researchLastItem->type == Research::EntryType::scenery)
            {
                lastDevelopmentFormat = STR_RESEARCH_SCENERY_LABEL;
                ft.Add<StringId>(gameState.researchLastItem->getName());
            }
            else
            {
                lastDevelopmentFormat = STR_RESEARCH_RIDE_LABEL;
                const auto& rtd = GetRideTypeDescriptor(gameState.researchLastItem->baseRideType);
                if (rtd.flags.has(RtdFlag::listVehiclesSeparately))
                {
                    ft.Add<StringId>(gameState.researchLastItem->getName());
                }
                else if (gameState.researchLastItem->flags & RESEARCH_ENTRY_FLAG_FIRST_OF_TYPE)
                {
                    ft.Add<StringId>(rtd.Naming.Name);
                }
                else
                {
                    ft.Add<StringId>(gameState.researchLastItem->getName());
                    ft.Add<StringId>(rtd.Naming.Name);
                    lastDevelopmentFormat = STR_RESEARCH_VEHICLE_LABEL;
                }
            }

            drawTextWrapped(rt, screenCoords, 266, lastDevelopmentFormat, ft);
        }
    }

#pragma endregion

#pragma region Auto-pick page (the former funding page)

    static void WindowResearchFundingMouseUp(WidgetIndex widgetIndex)
    {
        const auto& gameState = getGameState();
        switch (widgetIndex)
        {
            case WIDX_RESEARCH_FUNDING:
            {
                auto gameAction = GameActions::ResearchSetNodeAction(
                    GameActions::ResearchSetNodeAction::Operation::setAutoPick, 0, gameState.researchAutoPick ? 0 : 1);
                GameActions::Execute(&gameAction, getGameState());
                break;
            }
            case WIDX_TRANSPORT_RIDES:
            case WIDX_GENTLE_RIDES:
            case WIDX_ROLLER_COASTERS:
            case WIDX_THRILL_RIDES:
            case WIDX_WATER_RIDES:
            case WIDX_SHOPS_AND_STALLS:
            case WIDX_SCENERY_AND_THEMING:
            {
                auto activeResearchTypes = gameState.researchPriorities;
                activeResearchTypes.flip(static_cast<ResearchCategory>(widgetIndex - WIDX_TRANSPORT_RIDES));
                auto gameAction = GameActions::ParkSetResearchFundingAction(
                    activeResearchTypes, gameState.researchFundingLevel);
                GameActions::Execute(&gameAction, getGameState());
                break;
            }
        }
    }

    static void WindowResearchFundingPrepareDraw(WindowBase* w)
    {
        const auto& gameState = getGameState();
        widgetSetPressed(*w, WIDX_RESEARCH_FUNDING, gameState.researchAutoPick);

        // Checkboxes: the categories auto-pick chooses from.
        const auto activeResearchTypes = gameState.researchPriorities;
        int32_t uncompletedResearchTypes = gameState.researchUncompletedCategories;
        for (int32_t i = 0; i < 7; i++)
        {
            int32_t mask = 1 << i;
            const WidgetIndex widgetIdx = static_cast<WidgetIndex>(i + WIDX_TRANSPORT_RIDES);
            const bool uncompleted = (uncompletedResearchTypes & mask) != 0;
            widgetSetDisabled(*w, widgetIdx, !uncompleted || !gameState.researchAutoPick);
            widgetSetPressed(*w, widgetIdx, uncompleted && activeResearchTypes.has(static_cast<ResearchCategory>(i)));
        }
    }

#pragma endregion
} // namespace OpenRCT2::Ui::Windows
