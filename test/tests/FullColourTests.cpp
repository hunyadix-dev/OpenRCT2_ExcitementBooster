/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <gtest/gtest.h>
#include <map>
#include <openrct2/drawing/FullColour.h>
#include <openrct2/drawing/ImageImporter.h>
#include <openrct2/drawing/Palette.h>
#include <openrct2/drawing/PaletteIndex.h>
#include <openrct2/drawing/RenderTarget.h>
#include <utility>
#include <vector>

using namespace OpenRCT2;
using namespace OpenRCT2::Drawing;

class FullColourTests : public testing::Test
{
protected:
    static constexpr int32_t kSize = 8;

    std::vector<PaletteIndex> _screen = std::vector<PaletteIndex>(kSize * kSize, PaletteIndex::pi10);
    FullColourLayer _layer;
    GamePalette _before = gPalette;

    void SetUp() override
    {
        gPalette = StandardPalette;
        _layer.resize(kSize, kSize);
    }

    void TearDown() override
    {
        gPalette = _before;
    }

    // A part of the screen that has been scrolled by 100.
    RenderTarget target(int32_t left, int32_t top, int32_t width, int32_t height)
    {
        RenderTarget rt{};
        rt.bits = _screen.data() + top * kSize + left;
        rt.x = 100;
        rt.y = 100;
        rt.width = width;
        rt.height = height;
        rt.pitch = kSize - width;
        return rt;
    }

    std::map<std::pair<int32_t, int32_t>, uint8_t> shownReds()
    {
        std::map<std::pair<int32_t, int32_t>, uint8_t> result;
        _layer.show(_screen.data(), [&](int32_t x, int32_t y, const BGRAColour& c) { result[{ x, y }] = c.red; });
        return result;
    }
};

TEST_F(FullColourTests, shows_true_colours_inside_the_target_only)
{
    const FullColourImage image{ 4, 4, std::vector<BGRAColour>(16, BGRAColour{ 33, 77, 201, 255 }) };
    auto rt = target(3, 2, 3, 2);
    _layer.draw(rt, _screen.data(), image, { 99, 99 });

    const auto shown = shownReds();
    ASSERT_EQ(shown.size(), 6u);
    for (const auto& [pos, red] : shown)
    {
        EXPECT_TRUE(pos.first >= 3 && pos.first < 6 && pos.second >= 2 && pos.second < 4);
        EXPECT_EQ(red, 201);
    }
}

TEST_F(FullColourTests, what_is_drawn_over_it_stays_over_it)
{
    const FullColourImage image{ 2, 2, std::vector<BGRAColour>(4, BGRAColour{ 33, 77, 201, 255 }) };
    auto rt = target(0, 0, kSize, kSize);
    _layer.draw(rt, _screen.data(), image, { 101, 101 });
    _screen[1 * kSize + 1] = PaletteIndex::pi10;
    EXPECT_EQ(shownReds().size(), 3u);

    std::fill(_screen.begin(), _screen.end(), PaletteIndex::pi10);
    EXPECT_TRUE(shownReds().empty());
    EXPECT_TRUE(_layer.isEmpty());
}

TEST_F(FullColourTests, soft_edges_do_not_grow_when_drawn_again)
{
    const FullColourImage image{ 1, 1, { BGRAColour{ 200, 200, 200, 100 } } };
    auto rt = target(0, 0, kSize, kSize);
    _layer.draw(rt, _screen.data(), image, { 100, 100 });
    const auto first = shownReds();
    _screen[0] = PaletteIndex::pi10; // the page is drawn again, then the picture
    _layer.draw(rt, _screen.data(), image, { 100, 100 });
    EXPECT_EQ(shownReds(), first);
}

TEST_F(FullColourTests, nothing_is_left_where_the_screen_is_drawn_again)
{
    // So faint that the nearest colour stays that of the page.
    const FullColourImage image{ 4, 1, std::vector<BGRAColour>(4, BGRAColour{ 0, 0, 0, 2 }) };
    auto rt = target(0, 0, kSize, kSize);
    _layer.draw(rt, _screen.data(), image, { 100, 100 });
    ASSERT_EQ(shownReds().size(), 4u);

    _layer.forget(1, 0, 3, 5);
    EXPECT_EQ(shownReds().size(), 2u);
    _layer.forget(0, 0, kSize, kSize);
    EXPECT_TRUE(shownReds().empty());
}
