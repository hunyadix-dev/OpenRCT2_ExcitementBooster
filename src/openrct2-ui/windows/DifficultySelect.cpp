/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <SDL_keycode.h>
#include <openrct2-ui/interface/ScenarioAward.h>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/audio/Audio.h>
#include <openrct2/config/Config.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/drawing/UiTheme.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/ride/RidePricing.h>
#include <openrct2/scenario/Scenario.h>
#include <openrct2/scenario/ScenarioRepository.h>
#include <openrct2/ui/WindowManager.h>

using namespace OpenRCT2::Drawing;

namespace OpenRCT2::Ui::Windows
{
    static constexpr ScreenSize kWindowSize = { 740, 349 };
    static constexpr ScreenSize kCardSize = { 170, 251 };
    static constexpr int32_t kCardsLeft = 18;
    static constexpr int32_t kCardsTop = 48;
    static constexpr int32_t kCardGap = 8;
    static constexpr int32_t kNameTop = 22;
    static constexpr int32_t kButtonsTop = kWindowSize.height - 29;
    static constexpr PaletteIndex kSelected = static_cast<PaletteIndex>(45); // (247, 239, 195)

    enum WindowDifficultySelectWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_CARD_CASUAL,
        WIDX_CARD_EASY,
        WIDX_CARD_NORMAL,
        WIDX_CARD_HARD,
        WIDX_BACK,
        WIDX_START,
    };

    static constexpr ScreenCoordsXY cardPosition(int32_t index)
    {
        return { kCardsLeft + index * (kCardSize.width + kCardGap), kCardsTop };
    }

    // clang-format off
    static constexpr auto kWidgets = makeWidgets(
        makeWindowShim(STR_DIFFICULTY_CHOOSE, kWindowSize),
        makeWidget(cardPosition(0), kCardSize, WidgetType::flatBtn, WindowColour::secondary),
        makeWidget(cardPosition(1), kCardSize, WidgetType::flatBtn, WindowColour::secondary),
        makeWidget(cardPosition(2), kCardSize, WidgetType::flatBtn, WindowColour::secondary),
        makeWidget(cardPosition(3), kCardSize, WidgetType::flatBtn, WindowColour::secondary),
        makeWidget({ 10, kButtonsTop }, { 90, 20 }, WidgetType::button, WindowColour::secondary, STR_DIFFICULTY_BACK),
        makeWidget({ kWindowSize.width - 100, kButtonsTop }, { 90, 20 }, WidgetType::button, WindowColour::secondary, STR_DIFFICULTY_START)
    );
    // clang-format on

    class DifficultySelectWindow final : public Window
    {
    private:
        u8string _path;
        u8string _name;
        std::function<void(std::string_view)> _callback;

    public:
        DifficultySelectWindow(const ScenarioIndexEntry& scenario, std::function<void(std::string_view)> callback)
            : _path(scenario.Path)
            , _name(scenario.Name)
            , _callback(std::move(callback))
        {
        }

        void onOpen() override
        {
            setWidgets(kWidgets);
            const auto drawNothing = [](RenderTarget&, Widget&, WidgetIndex, const WindowBase&) {};
            for (WidgetIndex i = WIDX_CARD_CASUAL; i <= WIDX_CARD_HARD; i++)
                widgets[i].events.draw = drawNothing;
        }

        void onUpdate() override
        {
            currentFrame++;
            if (currentFrame % kAwardFrameTicks == 0)
                invalidate();
        }

        void onMouseDown(WidgetIndex widgetIndex) override
        {
            if (widgetIndex >= WIDX_CARD_CASUAL && widgetIndex <= WIDX_CARD_HARD)
                select(widgetIndex - WIDX_CARD_CASUAL);
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            switch (widgetIndex)
            {
                case WIDX_START:
                    start();
                    break;
                case WIDX_BACK:
                case WIDX_CLOSE:
                    close();
                    break;
            }
        }

        void onInputKey(uint32_t keycode)
        {
            switch (keycode)
            {
                case SDLK_LEFT:
                    select(std::max(selected() - 1, 0));
                    break;
                case SDLK_RIGHT:
                    select(std::min(selected() + 1, Scenario::kNumDifficulties - 1));
                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    start();
                    break;
                case SDLK_ESCAPE:
                    close();
                    break;
            }
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);

            const UiTheme::ScopedExactFills exactFills;
            const auto palette = UiTheme::contentPalette();
            const auto ink = ColourWithFlags{ Colour::black };

            drawTextEllipsised(
                rt, windowPos + ScreenCoordsXY{ width / 2, kNameTop }, width - 40, _name,
                { ink, TextAlignment::centre });

            for (int32_t i = 0; i < Scenario::kNumDifficulties; i++)
                drawCard(rt, i);

            // The button to go on with stands out.
            const auto& button = widgets[WIDX_START];
            drawFrame(
                rt,
                { windowPos + ScreenCoordsXY{ button.left, button.top },
                  windowPos + ScreenCoordsXY{ button.right, button.bottom } },
                palette.accentDeep, widgetIsHighlighted(*this, WIDX_START) ? palette.select : palette.accent);
            drawText(
                rt, windowPos + ScreenCoordsXY{ button.midX(), button.top + 4 }, STR_DIFFICULTY_START,
                { ink, TextAlignment::centre });

            drawText(
                rt, windowPos + ScreenCoordsXY{ width / 2, widgets[WIDX_BACK].top + 5 },
                "{GREY}" + FormatStringID(STR_DIFFICULTY_FIXED), { ink, TextAlignment::centre });
        }

    private:
        static int32_t selected()
        {
            return Config::Get().interface.lastDifficulty;
        }

        void select(int32_t difficulty)
        {
            if (difficulty == selected())
                return;
            Audio::Play(Audio::SoundId::click1, 0, windowPos.x + width / 2);
            Config::Get().interface.lastDifficulty = difficulty;
            invalidate();
        }

        void start()
        {
            // Loading the park closes every window, this one too.
            const auto path = _path;
            const auto callback = _callback;
            Config::Save();
            gFirstTimeSaving = true;
            close();
            Scenario::SetNextDifficulty(static_cast<Scenario::Difficulty>(selected()));
            callback(path);
            Scenario::SetNextDifficulty(Scenario::Difficulty::normal); // in case it could not be loaded
        }

        static void drawFrame(RenderTarget& rt, const ScreenRect& rect, PaletteIndex edge, PaletteIndex fill)
        {
            Rectangle::fill(rt, rect, edge);
            Rectangle::fill(rt, { rect.point1 + ScreenCoordsXY{ 1, 1 }, rect.point2 - ScreenCoordsXY{ 1, 1 } }, fill);
        }

        void drawCard(RenderTarget& rt, int32_t index)
        {
            const auto palette = UiTheme::contentPalette();
            const auto ink = ColourWithFlags{ Colour::black };
            const auto difficulty = static_cast<Scenario::Difficulty>(index);
            const bool isSelected = index == selected();
            const auto widgetIndex = static_cast<WidgetIndex>(WIDX_CARD_CASUAL + index);
            const auto& widget = widgets[widgetIndex];
            const ScreenRect rect{ windowPos + ScreenCoordsXY{ widget.left, widget.top },
                                   windowPos + ScreenCoordsXY{ widget.right, widget.bottom } };

            const auto fill = isSelected ? kSelected : palette.canvas;
            const bool isStrong = isSelected || widgetIsHighlighted(*this, widgetIndex);
            drawFrame(rt, rect, isStrong ? palette.accentDeep : palette.hairline, fill);
            if (isSelected)
                drawFrame(rt, { rect.point1 + ScreenCoordsXY{ 1, 1 }, rect.point2 - ScreenCoordsXY{ 1, 1 } }, palette.accentDeep, fill);

            const int32_t top = rect.point1.y;
            const int32_t centre = (rect.point1.x + rect.point2.x + 1) / 2;
            drawText(rt, { centre, top + 7 }, GetDifficultyName(difficulty), { ink, TextAlignment::centre });
            const auto picture = isSelected ? AwardPicture::card : AwardPicture::pale;
            const auto pictureSize = GetAwardSize(picture);
            DrawAward(rt, difficulty, picture, { centre - pictureSize.width / 2, top + 21 }, currentFrame);
            drawTextWrapped(
                rt, { centre, top + 192 }, kCardSize.width - 12, STR_DIFFICULTY_CASUAL_TEXT + index,
                { ink, TextAlignment::centre });

            const int32_t line = rect.point2.y - 21;
            Rectangle::fill(rt, { { rect.point1.x + 8, line }, { rect.point2.x - 8, line } }, palette.hairline);
            auto ft = Formatter();
            ft.Add<int32_t>(kPriceDifficultyPercent[index]);
            drawText(rt, { rect.point1.x + 10, line + 5 }, STR_DIFFICULTY_PROFITS, { ink });
            drawText(rt, { rect.point2.x - 10, line + 5 }, STR_DIFFICULTY_PERCENT, ft, { ink, TextAlignment::right });
        }
    };

    WindowBase* DifficultySelectOpen(const ScenarioIndexEntry& scenario, std::function<void(std::string_view)> callback)
    {
        auto* windowMgr = GetWindowManager();
        windowMgr->CloseByClass(WindowClass::difficultySelect);
        return windowMgr->Create<DifficultySelectWindow>(
            WindowClass::difficultySelect, kWindowSize, { WindowFlag::stickToFront, WindowFlag::centreScreen }, scenario,
            std::move(callback));
    }

    void DifficultySelectInputKey(WindowBase* w, uint32_t keycode)
    {
        static_cast<DifficultySelectWindow*>(w)->onInputKey(keycode);
    }
} // namespace OpenRCT2::Ui::Windows
