/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "SmoothArt.h"

#include <map>
#include <openrct2-ui/interface/Graph.h>
#include <openrct2-ui/interface/Widget.h>
#include <openrct2-ui/interface/Window.h>
#include <openrct2-ui/widget/CheckboxWidget.h>
#include <openrct2-ui/widget/TabWidget.h>
#include <openrct2-ui/windows/Windows.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/SpriteIds.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/park/ParkSetLoanAction.h>
#include <openrct2/drawing/ColourMap.h>
#include <openrct2/drawing/Drawing.String.h>
#include <openrct2/drawing/Drawing.h>
#include <openrct2/drawing/Line.h>
#include <openrct2/drawing/Rectangle.h>
#include <openrct2/drawing/Text.h>
#include <openrct2/drawing/UiTheme.h>
#include <openrct2/localisation/Formatter.h>
#include <openrct2/localisation/Formatting.h>
#include <openrct2/management/Finance.h>
#include <openrct2/management/MarketingOpportunity.h>
#include <openrct2/management/Research.h>
#include <openrct2/management/ResearchTreeLayout.h>
#include <openrct2/object/LargeSceneryEntry.h>
#include <openrct2/object/ObjectList.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/object/PathAdditionEntry.h>
#include <openrct2/object/RideObject.h>
#include <openrct2/object/SmallSceneryEntry.h>
#include <openrct2/object/WallSceneryEntry.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/ShopItem.h>
#include <openrct2/ui/WindowManager.h>
#include <openrct2/world/Park.h>

namespace OpenRCT2::Ui::Windows
{
    using namespace OpenRCT2::Drawing;

    using Park::ParkData;

    // There can be more rewards than offers: those won at once, and those offered while they run.
    static constexpr size_t kOpportunityRewardCards = 8; // more than can run at a time

    enum
    {
        WINDOW_FINANCES_PAGE_SUMMARY,
        WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH,
        WINDOW_FINANCES_PAGE_VALUE_GRAPH,
        WINDOW_FINANCES_PAGE_PROFIT_GRAPH,
        WINDOW_FINANCES_PAGE_MARKETING,
        WINDOW_FINANCES_PAGE_COUNT
    };

    enum WindowFinancesWidgetIdx : WidgetIndex
    {
        WIDX_BACKGROUND,
        WIDX_TITLE,
        WIDX_CLOSE,
        WIDX_PAGE_BACKGROUND,
        WIDX_TAB_1,
        WIDX_TAB_2,
        WIDX_TAB_3,
        WIDX_TAB_4,
        WIDX_TAB_5,

        WIDX_TAB_CONTENT,

        WIDX_SUMMARY_SCROLL = WIDX_TAB_CONTENT,
        WIDX_LOAN,
        WIDX_LOAN_INCREASE,
        WIDX_LOAN_DECREASE,

        WIDX_OPPORTUNITY_1 = WIDX_TAB_CONTENT,
        WIDX_OPPORTUNITY_LAST = WIDX_OPPORTUNITY_1 + kOpportunityMaxOpen - 1,
        WIDX_OPPORTUNITY_REWARD_1,
        WIDX_OPPORTUNITY_REWARD_LAST = WIDX_OPPORTUNITY_REWARD_1 + kOpportunityRewardCards - 1,
        WIDX_OPPORTUNITY_SHOW_AREA,
        WIDX_OPPORTUNITY_PREVIOUS_RIDE,
        WIDX_OPPORTUNITY_NEXT_RIDE,
    };

#pragma region Measurements

    static constexpr ScreenSize kWindowSizeSummary = { 530, 309 };
    static constexpr ScreenSize kTabContentSizeSummary = kWindowSizeSummary - ScreenSize(0, kTabBarHeight);

    static constexpr ScreenSize kWindowSizeGraphs = { 530, 257 };
    static constexpr ScreenSize kTabContentSizeGraphs = kWindowSizeGraphs - ScreenSize(0, kTabBarHeight);

    static constexpr ScreenSize kWindowSizeOpportunities = { 640, 420 };
    static constexpr ScreenSize kTabContentSizeOpportunities = kWindowSizeOpportunities - ScreenSize(0, kTabBarHeight);

    // Opportunity page: a list of cards on the left, the selected one in full on a white panel on the right.
    static constexpr int32_t kOpportunityListLeft = 8;
    static constexpr int32_t kOpportunityListWidth = 214;
    static constexpr int32_t kOpportunityListTop = 67;
    static constexpr int32_t kOpportunityCardHeight = 48;
    static constexpr int32_t kOpportunityCardStride = kOpportunityCardHeight + 4;
    static constexpr int32_t kOpportunityRewardsTop = kOpportunityListTop
        + static_cast<int32_t>(kOpportunityMaxOpen) * kOpportunityCardStride + 23;
    static constexpr int32_t kOpportunityRewardHeight = 30;
    static constexpr int32_t kOpportunityRewardStride = kOpportunityRewardHeight + 3;
    static constexpr int32_t kOpportunityBonusesHeight = 27; // the line below both lists
    static constexpr int32_t kOpportunityPanelLeft = kOpportunityListLeft + kOpportunityListWidth + 8;
    static constexpr int32_t kOpportunityPanelTop = 52;
    static constexpr int32_t kOpportunityPanelMargin = 8;
    static constexpr int32_t kOpportunityDetailLeft = kOpportunityPanelLeft + 11;
    static constexpr int32_t kOpportunityDetailRight = kWindowSizeOpportunities.width - kOpportunityPanelMargin - 12;
    static constexpr int32_t kOpportunityDetailWidth = kOpportunityDetailRight - kOpportunityDetailLeft;
    static constexpr int32_t kOpportunityTextLeft = kOpportunityDetailLeft + 19; // beside the tick boxes
    static constexpr int32_t kOpportunityLineHeight = 11;                        // of the small font
    static constexpr int32_t kOpportunityNameHeight = 12;                        // of the medium font
    static constexpr int32_t kOpportunityPictureSize = 28;
    static constexpr int32_t kOpportunityPictureStride = kOpportunityPictureSize + 6;
    static constexpr size_t kOpportunityPicturesPerRow = 3; // of rides
    static constexpr size_t kOpportunityExamplesPerRow = 2; // of what to place
    static constexpr int32_t kOpportunityExamplesLeft = kOpportunityDetailRight
        - static_cast<int32_t>(kOpportunityExamplesPerRow) * kOpportunityPictureStride;
    static constexpr int32_t kOpportunityBarWidth = kOpportunityExamplesLeft - kOpportunityTextLeft - 52; // room for "12 / 12"
    static constexpr ScreenSize kOpportunityButtonSize = { 88, 15 };
    static constexpr PaletteIndex kOpportunityPaper = static_cast<PaletteIndex>(255); // white

#pragma endregion

    // clang-format off
#pragma region Widgets

    static constexpr auto makeFinancesWidgets = [](StringId title, ScreenSize resizeSize, ScreenSize frameSize) {
        return makeWidgets(
            makeWindowShim(title, frameSize),
            makeWidget({   0, 43 }, resizeSize, WidgetType::resize, WindowColour::secondary),
            Widgets::Tab({   3, 17 }, STR_FINANCES_SHOW_SUMMARY_TAB_TIP),
            Widgets::Tab({  34, 17 }, STR_FINANCES_SHOW_CASH_TAB_TIP),
            Widgets::Tab({  65, 17 }, STR_FINANCES_SHOW_PARK_VALUE_TAB_TIP),
            Widgets::Tab({  96, 17 }, STR_FINANCES_SHOW_WEEKLY_PROFIT_TAB_TIP),
            Widgets::Tab({ 127, 17 }, STR_FINANCES_SHOW_MARKETING_TAB_TIP)
        );
    };

    static constexpr auto _windowFinancesSummaryWidgets = makeWidgets(
        makeFinancesWidgets(STR_FINANCIAL_SUMMARY, kTabContentSizeSummary, kWindowSizeSummary),
        makeWidget                ({130,  50}, {391, 211}, WidgetType::scroll,  WindowColour::secondary, SCROLL_HORIZONTAL              ),
        makeHoldableSpinnerWidgets({ 64, 277}, { 97,  14}, WidgetType::spinner, WindowColour::secondary                                 ) // NB: 3 widgets
    );

    static constexpr auto _windowFinancesCashWidgets = makeWidgets(
        makeFinancesWidgets(STR_FINANCIAL_GRAPH, kTabContentSizeGraphs, kWindowSizeGraphs)
    );

    static constexpr auto _windowFinancesParkValueWidgets = makeWidgets(
        makeFinancesWidgets(STR_PARK_VALUE_GRAPH, kTabContentSizeGraphs, kWindowSizeGraphs)
    );

    static constexpr auto _windowFinancesProfitWidgets = makeWidgets(
        makeFinancesWidgets(STR_PROFIT_GRAPH, kTabContentSizeGraphs, kWindowSizeGraphs)
    );

    static constexpr auto _windowFinancesMarketingWidgets = makeWidgets(
        makeFinancesWidgets(STR_OPPORTUNITIES_WINDOW_TITLE, kTabContentSizeOpportunities, kWindowSizeOpportunities),
        makeWidget({kOpportunityListLeft, kOpportunityListTop + 0 * kOpportunityCardStride}, {kOpportunityListWidth, kOpportunityCardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityListTop + 1 * kOpportunityCardStride}, {kOpportunityListWidth, kOpportunityCardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityListTop + 2 * kOpportunityCardStride}, {kOpportunityListWidth, kOpportunityCardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 0 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 1 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 2 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 3 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 4 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 5 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 6 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 7 * kOpportunityRewardStride}, {kOpportunityListWidth, kOpportunityRewardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityDetailRight - kOpportunityButtonSize.width, 0}, kOpportunityButtonSize, WidgetType::custom, WindowColour::secondary, kStringIdNone, STR_OPPORTUNITIES_SHOW_AREA_TIP),
        makeWidget({kOpportunityTextLeft, 0}, {11, 12}, WidgetType::custom, WindowColour::secondary, kStringIdNone, STR_OPPORTUNITIES_PREVIOUS_RIDE_TIP),
        makeWidget({kOpportunityTextLeft, 0}, {11, 12}, WidgetType::custom, WindowColour::secondary, kStringIdNone, STR_OPPORTUNITIES_NEXT_RIDE_TIP)
    );
    static_assert(kOpportunityMaxOpen == 3 && kOpportunityRewardCards == 8, "One widget per card.");
    // clang-format on

    static constexpr std::span<const Widget> _windowFinancesPageWidgets[] = {
        _windowFinancesSummaryWidgets,   // WINDOW_FINANCES_PAGE_SUMMARY
        _windowFinancesCashWidgets,      // WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH
        _windowFinancesParkValueWidgets, // WINDOW_FINANCES_PAGE_VALUE_GRAPH
        _windowFinancesProfitWidgets,    // WINDOW_FINANCES_PAGE_PROFIT_GRAPH
        _windowFinancesMarketingWidgets, // WINDOW_FINANCES_PAGE_MARKETING
    };
    static_assert(std::size(_windowFinancesPageWidgets) == WINDOW_FINANCES_PAGE_COUNT);

#pragma endregion

#pragma region Constants

    static constexpr StringId _windowFinancesSummaryRowLabels[EnumValue(ExpenditureType::count)] = {
        STR_FINANCES_SUMMARY_RIDE_CONSTRUCTION,
        STR_FINANCES_SUMMARY_RIDE_RUNNING_COSTS,
        STR_FINANCES_SUMMARY_LAND_PURCHASE,
        STR_FINANCES_SUMMARY_LANDSCAPING,
        STR_FINANCES_SUMMARY_PARK_ENTRANCE_TICKETS,
        STR_FINANCES_SUMMARY_RIDE_TICKETS,
        STR_FINANCES_SUMMARY_SHOP_SALES,
        STR_FINANCES_SUMMARY_SHOP_STOCK,
        STR_FINANCES_SUMMARY_FOOD_DRINK_SALES,
        STR_FINANCES_SUMMARY_FOOD_DRINK_STOCK,
        STR_FINANCES_SUMMARY_STAFF_WAGES,
        STR_FINANCES_SUMMARY_MARKETING,
        STR_FINANCES_SUMMARY_RESEARCH,
        STR_FINANCES_SUMMARY_LOAN_INTEREST,
    };

    static constexpr int32_t _windowFinancesTabAnimationFrames[] = {
        8,  // WINDOW_FINANCES_PAGE_SUMMARY
        16, // WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH
        16, // WINDOW_FINANCES_PAGE_VALUE_GRAPH
        16, // WINDOW_FINANCES_PAGE_PROFIT_GRAPH
        19, // WINDOW_FINANCES_PAGE_MARKETING
    };
    static_assert(std::size(_windowFinancesTabAnimationFrames) == WINDOW_FINANCES_PAGE_COUNT);

    static constexpr int32_t kExpenditureColumnWidth = 80;

    static constexpr ScreenCoordsXY kGraphTopLeftPadding{ 88, 20 };
    static constexpr ScreenCoordsXY kGraphBottomRightPadding{ 15, 18 };
    static constexpr uint8_t kGraphNumYLabels = 5;
    static constexpr int32_t kGraphNumPoints = 64;

#pragma endregion

    class FinancesWindow final : public Window
    {
    private:
        uint32_t _lastPaintedMonth = std::numeric_limits<uint32_t>::max();
        ScreenRect _graphBounds;
        Graph::GraphProperties<money64> _graphProps{};
        u8string _loanSpinnerText{};
        ParkData& _parkData;

        // Opportunity page
        std::string _opportunityKey; // of the selected opportunity or reward
        std::vector<std::vector<MarketingOpportunityProgress>> _opportunityProgress; // of the open ones, for every ride
        std::vector<std::string> _opportunityMeasured;                               // their keys
        std::map<std::string, RideId> _opportunityRides;                             // the ones chosen to count around
        int32_t _opportunityTicks = 0;
        bool _opportunityShowArea = false;

    public:
        FinancesWindow(ParkData& parkData)
            : _parkData(parkData) {};

        void onOpen() override
        {
            setPage(WINDOW_FINANCES_PAGE_SUMMARY);
            _lastPaintedMonth = std::numeric_limits<uint32_t>::max();
            ResearchUpdateUncompletedTypes();
            _graphProps.hoverIdx = -1;
        }

        void onClose() override
        {
            MarketingOpportunitySetHighlight({});
        }

        void onUpdate() override
        {
            currentFrame++;
            invalidateWidget(WIDX_TAB_1 + page);

            // Counting the scenery is too much for every frame, but often enough to follow what is being built.
            if (page == WINDOW_FINANCES_PAGE_MARKETING && ++_opportunityTicks >= 20)
                refreshOpportunities();

            if (page == WINDOW_FINANCES_PAGE_VALUE_GRAPH || page == WINDOW_FINANCES_PAGE_PROFIT_GRAPH
                || page == WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH)
            {
                if (_graphProps.UpdateHoverIndex())
                {
                    invalidateWidget(WIDX_BACKGROUND);
                }
            }
        }

        void onMouseDown(WidgetIndex widgetIndex) override
        {
            switch (page)
            {
                case WINDOW_FINANCES_PAGE_SUMMARY:
                    onMouseDownSummary(widgetIndex);
                    break;
            }
        }

        void onMouseUp(WidgetIndex widgetIndex) override
        {
            switch (widgetIndex)
            {
                case WIDX_CLOSE:
                    close();
                    break;
                case WIDX_TAB_1:
                case WIDX_TAB_2:
                case WIDX_TAB_3:
                case WIDX_TAB_4:
                case WIDX_TAB_5:
                    setPage(widgetIndex - WIDX_TAB_1);
                    break;
                default:
                    switch (page)
                    {
                        case WINDOW_FINANCES_PAGE_MARKETING:
                            onMouseUpMarketing(widgetIndex);
                            break;
                    }
                    break;
            }
        }

        void onPrepareDraw() override
        {
            WindowAlignTabs(this, WIDX_TAB_1, WIDX_TAB_5);

            for (auto i = 0; i < WINDOW_FINANCES_PAGE_COUNT; i++)
                setWidgetPressed(WIDX_TAB_1 + i, false);
            setWidgetPressed(WIDX_TAB_1 + page, true);

            Widget* graphPageWidget;
            bool centredGraph;
            switch (page)
            {
                case WINDOW_FINANCES_PAGE_SUMMARY:
                    onPrepareDrawSummary();
                    return;
                case WINDOW_FINANCES_PAGE_MARKETING:
                    onPrepareDrawMarketing();
                    return;
                case WINDOW_FINANCES_PAGE_VALUE_GRAPH:
                    graphPageWidget = &widgets[WIDX_PAGE_BACKGROUND];
                    centredGraph = false;
                    _graphProps.series = _parkData.valueHistory;
                    break;
                case WINDOW_FINANCES_PAGE_PROFIT_GRAPH:
                    graphPageWidget = &widgets[WIDX_PAGE_BACKGROUND];
                    centredGraph = true;
                    _graphProps.series = _parkData.weeklyProfitHistory;
                    break;
                case WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH:
                    graphPageWidget = &widgets[WIDX_PAGE_BACKGROUND];
                    centredGraph = true;
                    _graphProps.series = _parkData.cashHistory;
                    break;
                default:
                    return;
            }
            onPrepareDrawGraph(graphPageWidget, centredGraph);
        }

        void onDraw(RenderTarget& rt) override
        {
            drawWidgets(rt);
            DrawTabImages(rt);

            switch (page)
            {
                case WINDOW_FINANCES_PAGE_SUMMARY:
                    onDrawSummary(rt);
                    break;
                case WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH:
                {
                    const auto cashLessLoan = _parkData.cash - _parkData.bankLoan;
                    const auto fmt = cashLessLoan >= 0 ? STR_FINANCES_FINANCIAL_GRAPH_CASH_LESS_LOAN_POSITIVE
                                                       : STR_FINANCES_FINANCIAL_GRAPH_CASH_LESS_LOAN_NEGATIVE;
                    onDrawGraph(rt, cashLessLoan, fmt);
                    break;
                }
                case WINDOW_FINANCES_PAGE_VALUE_GRAPH:
                    onDrawGraph(rt, getGameState().park.value, STR_FINANCES_PARK_VALUE);
                    break;
                case WINDOW_FINANCES_PAGE_PROFIT_GRAPH:
                {
                    const auto fmt = _parkData.currentProfit >= 0 ? STR_FINANCES_WEEKLY_PROFIT_POSITIVE
                                                                  : STR_FINANCES_WEEKLY_PROFIT_LOSS;
                    onDrawGraph(rt, _parkData.currentProfit, fmt);
                    break;
                }
                case WINDOW_FINANCES_PAGE_MARKETING:
                    onDrawMarketing(rt);
                    break;
            }
        }

        ScreenSize onScrollGetSize(int32_t scrollIndex) override
        {
            if (page == WINDOW_FINANCES_PAGE_SUMMARY)
            {
                return { kExpenditureColumnWidth * (SummaryMaxAvailableMonth() + 1), 0 };
            }

            return {};
        }

        void onScrollDraw(int32_t scrollIndex, RenderTarget& rt) override
        {
            if (page != WINDOW_FINANCES_PAGE_SUMMARY)
                return;

            auto screenCoords = ScreenCoordsXY{ 0, kTableCellHeight + 2 };

            auto& self = widgets[WIDX_SUMMARY_SCROLL];
            int32_t row_width = std::max<uint16_t>(scrolls[0].contentWidth, self.width() - 1);

            // Expenditure / Income row labels
            for (int32_t i = 0; i < static_cast<int32_t>(ExpenditureType::count); i++)
            {
                // Darken every even row
                if (i % 2 == 0)
                    Rectangle::fill(
                        rt,
                        { screenCoords - ScreenCoordsXY{ 0, 1 },
                          screenCoords + ScreenCoordsXY{ row_width, (kTableCellHeight - 2) } },
                        getColourMap(colours[1].colour).lighter, true);

                screenCoords.y += kTableCellHeight;
            }

            // Expenditure / Income values for each month
            auto currentMonthYear = GetDate().GetMonthsElapsed();
            for (int32_t i = SummaryMaxAvailableMonth(); i >= 0; i--)
            {
                screenCoords.y = 0;

                uint16_t monthyear = currentMonthYear - i;

                // Month heading
                auto ft = Formatter();
                ft.Add<StringId>(STR_FINANCES_SUMMARY_MONTH_HEADING);
                ft.Add<uint16_t>(monthyear);
                drawText(
                    rt, screenCoords + ScreenCoordsXY{ kExpenditureColumnWidth, 0 },
                    monthyear == currentMonthYear ? STR_WINDOW_COLOUR_2_STRINGID : STR_BLACK_STRING, ft,
                    { { TextPaintFlag::underline }, TextAlignment::right });
                screenCoords.y += 14;

                // Month expenditures
                money64 profit = 0;
                for (int32_t j = 0; j < static_cast<int32_t>(ExpenditureType::count); j++)
                {
                    auto expenditure = _parkData.expenditureTable[i][j];
                    if (expenditure != 0)
                    {
                        profit += expenditure;
                        const StringId format = expenditure >= 0 ? STR_FINANCES_SUMMARY_INCOME_VALUE
                                                                 : STR_FINANCES_SUMMARY_EXPENDITURE_VALUE;
                        ft = Formatter();
                        ft.Add<money64>(expenditure);
                        drawText(
                            rt, screenCoords + ScreenCoordsXY{ kExpenditureColumnWidth, 0 }, format, ft,
                            { TextAlignment::right });
                    }
                    screenCoords.y += kTableCellHeight;
                }
                screenCoords.y += 4;

                // Month profit
                const StringId format = profit >= 0 ? STR_FINANCES_SUMMARY_INCOME_VALUE : STR_FINANCES_SUMMARY_LOSS_VALUE;
                ft = Formatter();
                ft.Add<money64>(profit);
                drawText(rt, screenCoords + ScreenCoordsXY{ kExpenditureColumnWidth, 0 }, format, ft, { TextAlignment::right });

                Rectangle::fill(
                    rt,
                    { screenCoords + ScreenCoordsXY{ 10, -2 }, screenCoords + ScreenCoordsXY{ kExpenditureColumnWidth, -2 } },
                    PaletteIndex::pi10);

                screenCoords.x += kExpenditureColumnWidth;
            }

            _lastPaintedMonth = currentMonthYear;
        }

        void setPage(int32_t p)
        {
            // Skip setting page if we're already on this page, unless we're initialising the window
            if (page == p && !widgets.empty())
                return;

            page = p;
            currentFrame = 0;
            if (p == WINDOW_FINANCES_PAGE_MARKETING)
                refreshOpportunities();
            else
                MarketingOpportunitySetHighlight({});

            invalidate();
            if (p == WINDOW_FINANCES_PAGE_SUMMARY)
            {
                width = kWindowSizeSummary.width;
                height = kWindowSizeSummary.height;
                flags.unset(WindowFlag::resizable);
            }
            else if (
                p == WINDOW_FINANCES_PAGE_VALUE_GRAPH || p == WINDOW_FINANCES_PAGE_PROFIT_GRAPH
                || p == WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH)
            {
                flags |= WindowFlag::resizable;

                // We need to compensate for the enlarged title bar for windows that do not
                // constrain the window height between tabs (e.g. chart tabs)
                height -= getTitleBarDiffNormal();

                WindowSetResize(*this, kWindowSizeGraphs, kMaxWindowSize);
            }
            else
            {
                width = kWindowSizeOpportunities.width;
                height = kWindowSizeOpportunities.height;
                flags.unset(WindowFlag::resizable);

                // Wider than the other pages: keep it on the screen.
                windowPos.x = std::max(std::min<int32_t>(windowPos.x, ContextGetWidth() - width), 0);
                windowPos.y = std::max(std::min<int32_t>(windowPos.y, ContextGetHeight() - height - 32), 0);
            }

            setWidgets(_windowFinancesPageWidgets[p]);

            widgetSetPressedExclusive(
                *this, { WIDX_TAB_1, WIDX_TAB_2, WIDX_TAB_3, WIDX_TAB_4, WIDX_TAB_5 }, WIDX_TAB_1 + p);

            resizeFrame();
            onPrepareDraw();
            initScrollWidgets();

            // Scroll summary all the way to the right, initially.
            if (p == WINDOW_FINANCES_PAGE_SUMMARY)
                initialiseScrollPosition(WIDX_SUMMARY_SCROLL, 0);

            invalidate();
        }

#pragma region Summary Events

        void onMouseDownSummary(WidgetIndex widgetIndex)
        {
            switch (widgetIndex)
            {
                case WIDX_LOAN_INCREASE:
                {
                    // If loan can be increased, do so.
                    // If not, action shows error message.
                    auto newLoan = _parkData.bankLoan + 1000.00_GBP;
                    if (_parkData.bankLoan < _parkData.maxBankLoan)
                    {
                        newLoan = std::min(_parkData.maxBankLoan, newLoan);
                    }
                    auto gameAction = GameActions::ParkSetLoanAction(newLoan);
                    GameActions::Execute(&gameAction, getGameState());
                    break;
                }
                case WIDX_LOAN_DECREASE:
                {
                    // If loan is positive, decrease it.
                    // If loan is negative, action shows error message.
                    // If loan is exactly 0, prevent error message.
                    if (_parkData.bankLoan != 0)
                    {
                        auto newLoan = _parkData.bankLoan - 1000.00_GBP;
                        if (_parkData.bankLoan > 0)
                        {
                            newLoan = std::max(0.00_GBP, newLoan);
                        }
                        auto gameAction = GameActions::ParkSetLoanAction(newLoan);
                        GameActions::Execute(&gameAction, getGameState());
                    }
                    break;
                }
            }
        }

        void onPrepareDrawSummary()
        {
            _loanSpinnerText = FormatStringID(STR_CURRENCY_FORMAT, getGameState().park.bankLoan);
            widgets[WIDX_LOAN].setString(_loanSpinnerText.c_str());

            // Keep up with new months being added in the first two years.
            if (GetDate().GetMonthsElapsed() != _lastPaintedMonth)
                initialiseScrollPosition(WIDX_SUMMARY_SCROLL, 0);
        }

        void onDrawSummary(RenderTarget& rt)
        {
            auto titleBarBottom = widgets[WIDX_TITLE].bottom;
            auto screenCoords = windowPos + ScreenCoordsXY{ 8, titleBarBottom + 37 };
            auto& gameState = getGameState();

            // Expenditure / Income heading
            drawText(
                rt, screenCoords, STR_FINANCES_SUMMARY_EXPENDITURE_INCOME,
                { Drawing::Colour::black, { TextPaintFlag::underline }, TextAlignment::left });
            screenCoords.y += 14;

            // Expenditure / Income row labels
            for (int32_t i = 0; i < static_cast<int32_t>(ExpenditureType::count); i++)
            {
                // Darken every even row
                if (i % 2 == 0)
                    Rectangle::fill(
                        rt,
                        { screenCoords - ScreenCoordsXY{ 0, 1 }, screenCoords + ScreenCoordsXY{ 121, (kTableCellHeight - 2) } },
                        getColourMap(colours[1].colour).lighter, true);

                drawText(rt, screenCoords - ScreenCoordsXY{ 0, 1 }, _windowFinancesSummaryRowLabels[i]);
                screenCoords.y += kTableCellHeight;
            }

            // Horizontal rule below expenditure / income table
            Rectangle::fillInset(
                rt,
                { windowPos + ScreenCoordsXY{ 8, titleBarBottom + 258 },
                  windowPos + ScreenCoordsXY{ 8 + 513, titleBarBottom + 258 + 1 } },
                colours[1], Rectangle::BorderStyle::inset);

            // Loan and interest rate
            drawText(rt, windowPos + ScreenCoordsXY{ 8, titleBarBottom + 265 }, STR_FINANCES_SUMMARY_LOAN);
            if (!_parkData.flags.has(ParkFlag::rct1Interest))
            {
                auto ft = Formatter();
                ft.Add<uint16_t>(_parkData.bankLoanInterestRate);
                drawText(rt, windowPos + ScreenCoordsXY{ 167, titleBarBottom + 265 }, STR_FINANCES_SUMMARY_AT_X_PER_YEAR, ft);
            }

            // Current cash
            auto ft = Formatter();
            ft.Add<money64>(_parkData.cash);
            StringId stringId = _parkData.cash >= 0 ? STR_CASH_LABEL : STR_CASH_NEGATIVE_LABEL;
            drawText(rt, windowPos + ScreenCoordsXY{ 8, titleBarBottom + 280 }, stringId, ft);

            // Objective related financial information
            if (gameState.scenarioOptions.objective.Type == Scenario::ObjectiveType::monthlyFoodIncome)
            {
                auto lastMonthProfit = FinanceGetLastMonthShopProfit();
                ft = Formatter();
                ft.Add<money64>(lastMonthProfit);
                drawText(
                    rt, windowPos + ScreenCoordsXY{ 280, titleBarBottom + 265 },
                    STR_LAST_MONTH_PROFIT_FROM_FOOD_DRINK_MERCHANDISE_SALES_LABEL, ft);
            }
            else
            {
                // Park value and company value
                ft = Formatter();
                ft.Add<money64>(_parkData.value);
                drawText(rt, windowPos + ScreenCoordsXY{ 280, titleBarBottom + 265 }, STR_PARK_VALUE_LABEL, ft);
                ft = Formatter();
                ft.Add<money64>(_parkData.companyValue);
                drawText(rt, windowPos + ScreenCoordsXY{ 280, titleBarBottom + 280 }, STR_COMPANY_VALUE_LABEL, ft);
            }
        }

        uint16_t SummaryMaxAvailableMonth()
        {
            return std::min<uint16_t>(GetDate().GetMonthsElapsed(), kExpenditureTableMonthCount - 1);
        }

#pragma endregion

#pragma region Marketing Events

        const MarketingOpportunity* selectedOpportunity() const
        {
            const auto& opportunities = _parkData.marketingOpportunities.open;
            const auto it = std::find_if(
                opportunities.begin(), opportunities.end(), [this](const auto& q) { return q.key == _opportunityKey; });
            return it == opportunities.end() ? nullptr : &*it;
        }

        const MarketingOpportunityReward* selectedReward() const
        {
            const auto& rewards = _parkData.marketingOpportunities.rewards;
            const auto it = std::find_if(
                rewards.begin(), rewards.end(), [this](const auto& q) { return q.key == _opportunityKey; });
            return it == rewards.end() ? nullptr : &*it;
        }

        // How far an open opportunity is with the ride chosen for it, or else with the one that is furthest along.
        const MarketingOpportunityProgress* opportunityProgress(const MarketingOpportunity& opportunity) const
        {
            const auto index = static_cast<size_t>(&opportunity - _parkData.marketingOpportunities.open.data());
            if (index >= _opportunityProgress.size()
                || _opportunityProgress[index].front().counts.size() != opportunity.amounts.size())
                return nullptr;
            const auto& rides = _opportunityProgress[index];
            if (const auto chosen = _opportunityRides.find(opportunity.key); chosen != _opportunityRides.end())
            {
                for (const auto& progress : rides)
                {
                    if (progress.rideId == chosen->second)
                        return &progress;
                }
            }
            return &rides.front();
        }

        const MarketingOpportunityProgress* selectedProgress() const
        {
            const auto* opportunity = selectedOpportunity();
            return opportunity == nullptr ? nullptr : opportunityProgress(*opportunity);
        }

        void refreshOpportunities()
        {
            _opportunityTicks = 0;
            const auto& state = _parkData.marketingOpportunities;
            _opportunityProgress = MarketingOpportunityMeasureRides(getGameState(), state.open);
            _opportunityMeasured.clear();
            for (const auto& opportunity : state.open)
                _opportunityMeasured.push_back(opportunity.key);
            if (selectedOpportunity() == nullptr && selectedReward() == nullptr)
            {
                _opportunityKey = !state.open.empty() ? state.open.front().key
                    : !state.rewards.empty()          ? state.rewards.front().key
                                                      : std::string{};
            }

            const auto* progress = selectedProgress();
            if (_opportunityShowArea && progress != nullptr && !progress->rideId.IsNull())
                MarketingOpportunitySetHighlight(MarketingOpportunityArea(getGameState(), progress->rideId));
            else
                MarketingOpportunitySetHighlight({});
            invalidate();
        }

        // Rides are gone through in the order they were built, whichever is furthest along.
        void chooseOpportunityRide(int32_t step)
        {
            const auto* opportunity = selectedOpportunity();
            const auto* progress = selectedProgress();
            if (progress == nullptr)
                return;
            std::vector<RideId> rides;
            for (const auto& other : _opportunityProgress[opportunity - _parkData.marketingOpportunities.open.data()])
                rides.push_back(other.rideId);
            std::sort(rides.begin(), rides.end());
            const auto count = static_cast<int32_t>(rides.size());
            const auto current = static_cast<int32_t>(std::find(rides.begin(), rides.end(), progress->rideId) - rides.begin());
            _opportunityRides[opportunity->key] = rides[(current + step + count) % count];
        }

        void onMouseUpMarketing(WidgetIndex widgetIndex)
        {
            const auto& state = _parkData.marketingOpportunities;
            if (widgetIndex == WIDX_OPPORTUNITY_SHOW_AREA)
            {
                _opportunityShowArea = !_opportunityShowArea;
            }
            else if (widgetIndex == WIDX_OPPORTUNITY_PREVIOUS_RIDE || widgetIndex == WIDX_OPPORTUNITY_NEXT_RIDE)
            {
                chooseOpportunityRide(widgetIndex == WIDX_OPPORTUNITY_NEXT_RIDE ? 1 : -1);
            }
            else if (widgetIndex >= WIDX_OPPORTUNITY_1 && widgetIndex <= WIDX_OPPORTUNITY_LAST)
            {
                const size_t index = widgetIndex - WIDX_OPPORTUNITY_1;
                if (index < state.open.size())
                    _opportunityKey = state.open[index].key;
            }
            else if (widgetIndex >= WIDX_OPPORTUNITY_REWARD_1 && widgetIndex <= WIDX_OPPORTUNITY_REWARD_LAST)
            {
                const size_t index = widgetIndex - WIDX_OPPORTUNITY_REWARD_1;
                if (index < state.rewards.size())
                    _opportunityKey = state.rewards[index].key;
            }
            refreshOpportunities();
        }

        void onPrepareDrawMarketing()
        {
            // One may have come or gone since the last count, and the drawing relies on the two lists matching.
            const auto& state = _parkData.marketingOpportunities;
            if (!std::equal(
                    state.open.begin(), state.open.end(), _opportunityMeasured.begin(), _opportunityMeasured.end(),
                    [](const auto& opportunity, const auto& key) { return opportunity.key == key; }))
                refreshOpportunities();

            for (size_t i = 0; i < kOpportunityMaxOpen; i++)
                setWidgetEnabled(WIDX_OPPORTUNITY_1 + i, i < state.open.size());
            for (size_t i = 0; i < kOpportunityRewardCards; i++)
                setWidgetEnabled(WIDX_OPPORTUNITY_REWARD_1 + i, i < state.rewards.size());

            const auto layout = opportunityLayout();
            const int32_t rewardCards = std::min(state.rewards.size(), kOpportunityRewardCards);
            const int32_t newHeight = std::max(
                                          { kWindowSizeOpportunities.height, layout.bottom + kOpportunityPanelMargin,
                                            kOpportunityRewardsTop + rewardCards * kOpportunityRewardStride
                                                + kOpportunityBonusesHeight + 4 })
                + opportunityOffset();
            if (height != newHeight)
            {
                invalidate();
                height = newHeight;
                resizeFrame();
                windowPos.y = std::max(std::min<int32_t>(windowPos.y, ContextGetHeight() - height - 32), 0);
                invalidate();
            }

            const auto place = [this](WidgetIndex widgetIndex, bool isShown, int32_t left, int32_t top) {
                auto& widget = widgets[widgetIndex];
                const auto w = widget.right - widget.left, h = widget.bottom - widget.top;
                widget.type = isShown ? WidgetType::custom : WidgetType::empty;
                widget.left = left;
                widget.right = left + w;
                widget.top = top + opportunityOffset();
                widget.bottom = widget.top + h;
            };
            const auto* progress = selectedProgress();
            const bool hasRide = progress != nullptr && !progress->rideId.IsNull();
            place(
                WIDX_OPPORTUNITY_SHOW_AREA, progress != nullptr, kOpportunityDetailRight - kOpportunityButtonSize.width,
                layout.within);
            setWidgetDisabled(WIDX_OPPORTUNITY_SHOW_AREA, !hasRide);

            const bool canChoose = hasRide && _opportunityProgress[selectedOpportunity() - state.open.data()].size() > 1;
            const int32_t before = kOpportunityTextLeft
                + (hasRide ? opportunityTextWidth(STR_OPPORTUNITIES_COUNTING_AROUND, {}, FontStyle::small) : 0);
            const int32_t nameWidth = hasRide ? opportunityRideNameWidth(*progress, canChoose) : 0;
            const int32_t top = layout.rideStatus - 1;
            place(WIDX_OPPORTUNITY_PREVIOUS_RIDE, canChoose, before + 1, top);
            place(WIDX_OPPORTUNITY_NEXT_RIDE, canChoose, before + 13 + nameWidth, top);
        }

        // Widgets move down when the title bar is enlarged, and what is drawn moves along.
        int32_t opportunityOffset() const
        {
            return widgets[WIDX_OPPORTUNITY_1].top - kOpportunityListTop;
        }

        // Text in the softer ink.
        static u8string opportunitySoft(StringId text, const Formatter& ft = {})
        {
            return "{GREY}" + FormatStringIDLegacy(text, ft.Data());
        }

        static int32_t opportunityTextWidth(StringId text, const Formatter& ft, FontStyle style)
        {
            return getStringWidth(FormatStringIDLegacy(text, ft.Data()), style);
        }

        static int32_t opportunityLines(StringId text, const Formatter& ft, int32_t width, FontStyle style)
        {
            u8string wrapped;
            int32_t lines = 0;
            wrapString(FormatStringIDLegacy(text, ft.Data()), width, style, &wrapped, &lines);
            return lines + 1;
        }

        // "A Miniature Railway or Chairlift", but "Go-Karts or Mini Golf".
        static StringId opportunityRidesText(const OpportunityDefinition& definition)
        {
            const auto first = definition.rideLabel.substr(
                0, std::min(definition.rideLabel.find(", "), definition.rideLabel.find(" or ")));
            if (first.ends_with('s') || first == "Boat Hire" || first == "Mini Golf")
                return STR_OPPORTUNITIES_RIDES;
            return std::string_view("AEIOU").find(first.front()) != std::string_view::npos ? STR_OPPORTUNITIES_AN_RIDE
                                                                                           : STR_OPPORTUNITIES_A_RIDE;
        }

        static Formatter opportunityRidesFormatter(const OpportunityDefinition& definition)
        {
            Formatter ft;
            ft.Add<const char*>(definition.rideLabel.data());
            return ft;
        }

        static int32_t opportunityRideTextWidth(const OpportunityDefinition& definition)
        {
            const auto pictures = static_cast<int32_t>(opportunityRidePictures(definition.rides).size());
            return kOpportunityDetailRight - kOpportunityTextLeft - pictures * kOpportunityPictureStride - 4;
        }

        // Of the ride that is counted around, as wide as its line has room for.
        int32_t opportunityRideNameWidth(const MarketingOpportunityProgress& progress, bool canChoose) const
        {
            const auto* ride = GetRide(progress.rideId);
            const auto* definition = MarketingOpportunityFind(_opportunityKey);
            if (ride == nullptr || definition == nullptr)
                return 0;
            Formatter ft;
            ride->formatNameTo(ft);
            int32_t room = opportunityRideTextWidth(*definition)
                - opportunityTextWidth(STR_OPPORTUNITIES_COUNTING_AROUND, {}, FontStyle::small) - (canChoose ? 26 : 4);
            if (!progress.rideOpen)
                room -= opportunityTextWidth(STR_OPPORTUNITIES_NOT_OPEN, {}, FontStyle::small) + 8;
            return std::min(room, opportunityTextWidth(STR_STRINGID, ft, FontStyle::small));
        }

        // Where the parts of the right side go, from the top of the window.
        struct OpportunityLayout
        {
            int32_t title{};
            int32_t story{};
            int32_t rewards{};
            int32_t rewardsHeight{};
            int32_t ride{};
            int32_t rideStatus{}; // the second line of the ride
            int32_t rideHeight{};
            int32_t within{};
            std::vector<int32_t> rows; // where each starts, and where the last one ends
            int32_t bottom{};
        };

        OpportunityLayout opportunityLayout() const
        {
            OpportunityLayout layout;
            const auto* definition = MarketingOpportunityFind(_opportunityKey);
            if (definition == nullptr)
                return layout;
            const bool isRunning = selectedReward() != nullptr;
            layout.title = kOpportunityPanelTop + 32;
            layout.story = layout.title + 14;
            layout.rewards = layout.story
                + opportunityLines(
                      STR_OPPORTUNITIES_NAME, opportunityString(definition->story), kOpportunityDetailWidth, FontStyle::small)
                    * kOpportunityLineHeight
                + 7;
            layout.rewardsHeight = isRunning ? 53 : 35;
            layout.ride = layout.rewards + layout.rewardsHeight + 4;
            const int32_t names = isRunning ? 1
                                            : opportunityLines(
                                                  opportunityRidesText(*definition), opportunityRidesFormatter(*definition),
                                                  opportunityRideTextWidth(*definition), FontStyle::medium);
            const int32_t textHeight = names * kOpportunityNameHeight + kOpportunityLineHeight;
            layout.rideHeight = std::max(kOpportunityPictureSize, textHeight) + 8;
            layout.rideStatus = layout.ride + (layout.rideHeight - textHeight) / 2 + names * kOpportunityNameHeight;
            layout.within = layout.ride + layout.rideHeight + 4;
            int32_t y = layout.within + kOpportunityButtonSize.height + 2;
            layout.rows.push_back(y);
            for (const auto& requirement : definition->requirements)
            {
                const auto lines = opportunityLines(
                    STR_OPPORTUNITIES_NAME, opportunityString(requirement.label), kOpportunityBarWidth, FontStyle::small);
                y += std::max(33, lines * kOpportunityLineHeight + 15);
                layout.rows.push_back(y);
            }
            layout.bottom = (isRunning ? layout.ride + layout.rideHeight + 60 : y) + 4;
            return layout;
        }

        static void drawOpportunityRect(RenderTarget& rt, int32_t l, int32_t t, int32_t r, int32_t b, PaletteIndex colour)
        {
            Rectangle::fill(rt, { { l, t }, { r, b } }, colour);
        }

        static std::optional<ImageId> opportunityObjectPicture(Object& object, PaletteIndex background)
        {
            const auto key = "opportunity-" + std::string(object.GetIdentifier());
            constexpr auto look = SmoothArt::Look::normal;
            if (const auto found = SmoothArt::Find(SmoothArt::PictureKey(key, kOpportunityPictureSize, look, background)))
                return found;
            ImageId image;
            switch (object.GetObjectType())
            {
                case ObjectType::smallScenery:
                    image = ImageId(static_cast<const SmallSceneryEntry*>(object.GetLegacyData())->image);
                    break;
                case ObjectType::largeScenery:
                    image = ImageId(static_cast<const LargeSceneryEntry*>(object.GetLegacyData())->image);
                    break;
                case ObjectType::walls:
                    image = ImageId(static_cast<const WallSceneryEntry*>(object.GetLegacyData())->image);
                    break;
                case ObjectType::pathAdditions:
                    image = ImageId(static_cast<const PathAdditionEntry*>(object.GetLegacyData())->image);
                    break;
                default:
                    return std::nullopt;
            }
            image = image.WithPrimary(Colour::brightRed).WithSecondary(Colour::yellow);
            return SmoothArt::Picture(SmoothArt::TrimmedSprite(key, image), kOpportunityPictureSize, look, background);
        }

        // Examples of what a requirement accepts, from what the park has.
        static std::vector<ImageId> opportunityPictures(const OpportunityRequirement& requirement, PaletteIndex background)
        {
            std::vector<ImageId> pictures;
            const auto add = [&pictures](std::optional<ImageId> image) {
                if (image && pictures.size() < kOpportunityExamplesPerRow)
                    pictures.push_back(*image);
            };
            auto& objectManager = GetContext()->GetObjectManager();
            const auto loaded = [&objectManager](ObjectType type) {
                std::vector<Object*> objects;
                for (size_t i = 0; i < getObjectEntryGroupCount(type); i++)
                {
                    if (auto* object = objectManager.GetLoadedObject(type, i); object != nullptr)
                        objects.push_back(object);
                }
                return objects;
            };

            std::vector<Object*> choices;
            switch (requirement.kind)
            {
                case OpportunityRequirementKind::stall:
                    for (const auto id : requirement.objects)
                        add(SmoothArt::BuildPanelPicture(id, kOpportunityPictureSize, background));
                    return pictures;
                case OpportunityRequirementKind::bench:
                case OpportunityRequirementKind::lamp:
                    for (auto* object : loaded(ObjectType::pathAdditions))
                    {
                        const auto flag = requirement.kind == OpportunityRequirementKind::bench ? PathAdditionFlag::isBench
                                                                                                : PathAdditionFlag::lamp;
                        if (static_cast<const PathAdditionEntry*>(object->GetLegacyData())->flags.has(flag))
                            choices.push_back(object);
                    }
                    break;
                default:
                    for (const auto type : { ObjectType::smallScenery, ObjectType::walls, ObjectType::largeScenery })
                    {
                        for (auto* object : loaded(type))
                        {
                            const auto& ids = requirement.objects;
                            if (std::find(ids.begin(), ids.end(), object->GetIdentifier()) != ids.end()
                                || (ids.empty() && type == ObjectType::largeScenery
                                    && static_cast<const LargeSceneryEntry*>(object->GetLegacyData())->tiles.size() >= 2))
                                choices.push_back(object);
                        }
                    }
                    break;
            }
            // Spread over the choices, as neighbours in the list tend to look alike.
            const auto count = std::min(choices.size(), kOpportunityExamplesPerRow);
            for (size_t i = 0; i < count; i++)
                add(opportunityObjectPicture(*choices[i * choices.size() / count], background));
            return pictures;
        }

        static Formatter opportunityString(std::string_view text)
        {
            Formatter ft;
            ft.Add<StringId>(STR_STRING);
            ft.Add<const char*>(text.data()); // opportunity texts are literals, so they end with a null
            return ft;
        }

        static size_t opportunityRequirementsMet(
            const MarketingOpportunity& opportunity, const MarketingOpportunityProgress& progress)
        {
            size_t met = progress.rideId.IsNull() || !progress.rideOpen ? 0 : 1;
            for (size_t i = 0; i < opportunity.amounts.size(); i++)
                met += progress.isMet(opportunity, i);
            return met;
        }

        // The frame, picture and title every card has. Returns where its other line goes.
        ScreenCoordsXY drawOpportunityCard(
            RenderTarget& rt, WidgetIndex widgetIndex, const std::string& key, int32_t pictureSize,
            std::string_view rideType = {})
        {
            const auto palette = UiTheme::contentPalette();
            const auto& widget = widgets[widgetIndex];
            const auto topLeft = windowPos + ScreenCoordsXY{ widget.left, widget.top };
            const auto bottomRight = windowPos + ScreenCoordsXY{ widget.right, widget.bottom };
            const bool selected = key == _opportunityKey;
            drawOpportunityRect(
                rt, topLeft.x, topLeft.y, bottomRight.x, bottomRight.y, selected ? palette.accentDeep : palette.hairline);
            const int32_t edge = selected ? 2 : 1;
            const auto background = selected ? palette.stripe : palette.canvas;
            drawOpportunityRect(rt, topLeft.x + edge, topLeft.y + edge, bottomRight.x - edge, bottomRight.y - edge, background);

            const auto* definition = MarketingOpportunityFind(key);
            if (definition == nullptr)
                return topLeft;
            auto rides = std::vector(definition->rides.begin(), definition->rides.end());
            if (!rideType.empty())
                rides.insert(rides.begin(), rideType);
            for (const auto id : rides)
            {
                if (const auto picture = SmoothArt::BuildPanelPicture(id, pictureSize, background))
                {
                    GfxDrawSprite(
                        rt, *picture,
                        topLeft
                            + ScreenCoordsXY{ (widget.height() + 1 - pictureSize) / 2,
                                              (widget.height() + 1 - pictureSize) / 2 });
                    break;
                }
            }
            const auto text = topLeft + ScreenCoordsXY{ pictureSize + 10, pictureSize > 30 ? 5 : 4 };
            drawTextEllipsised(
                rt, text, kOpportunityListWidth - pictureSize - 16, STR_OPPORTUNITIES_NAME,
                opportunityString(definition->title), { ColourWithFlags{ Colour::black } });
            return text + ScreenCoordsXY{ 0, pictureSize > 30 ? 14 : 12 };
        }

        static void drawOpportunityBar(
            RenderTarget& rt, int32_t left, int32_t top, int32_t barWidth, int32_t barHeight, int32_t value, int32_t total,
            bool isFramed)
        {
            const auto palette = UiTheme::contentPalette();
            const int32_t right = left + barWidth - 1, bottom = top + barHeight - 1;
            if (isFramed)
                drawOpportunityRect(rt, left, top, right, bottom, palette.accentDeep);
            const int32_t edge = isFramed ? 1 : 0;
            drawOpportunityRect(
                rt, left + edge, top + edge, right - edge, bottom - edge, isFramed ? palette.canvas : palette.hairline);
            const int32_t filled = (barWidth - 2 * edge) * std::clamp(value, 0, total) / total;
            if (filled > 0)
                drawOpportunityRect(rt, left + edge, top + edge, left + edge + filled - 1, bottom - edge, palette.accent);
        }

        // A place where a card can come.
        static void drawOpportunityPlace(RenderTarget& rt, const ScreenCoordsXY& pos, int32_t placeHeight)
        {
            const auto colour = UiTheme::contentPalette().hairline;
            const int32_t right = pos.x + kOpportunityListWidth - 1, bottom = pos.y + placeHeight - 1;
            for (int32_t x = pos.x; x <= right; x += 6)
            {
                drawOpportunityRect(rt, x, pos.y, std::min(x + 2, right), pos.y, colour);
                drawOpportunityRect(rt, x, bottom, std::min(x + 2, right), bottom, colour);
            }
            for (int32_t y = pos.y; y <= bottom; y += 6)
            {
                drawOpportunityRect(rt, pos.x, y, pos.x, std::min(y + 2, bottom), colour);
                drawOpportunityRect(rt, right, y, right, std::min(y + 2, bottom), colour);
            }
        }

        void drawOpportunityList(RenderTarget& rt)
        {
            const auto palette = UiTheme::contentPalette();
            const auto ink = TextPaint{ ColourWithFlags{ Colour::black } };
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const auto centred = TextPaint{ FontStyle::small, TextAlignment::centre };
            const auto& state = _parkData.marketingOpportunities;
            const auto origin = windowPos + ScreenCoordsXY{ kOpportunityListLeft, opportunityOffset() };
            const int32_t middle = kOpportunityListWidth / 2;

            drawText(rt, origin + ScreenCoordsXY{ 0, kOpportunityListTop - 14 }, STR_OPPORTUNITIES_FOUND, ink);
            for (size_t i = 0; i < kOpportunityMaxOpen; i++)
            {
                if (i >= state.open.size())
                {
                    const auto pos = origin
                        + ScreenCoordsXY{ 0, kOpportunityListTop + static_cast<int32_t>(i) * kOpportunityCardStride };
                    drawOpportunityPlace(rt, pos, kOpportunityCardHeight);
                    if (i == state.open.size())
                    {
                        Formatter ft;
                        ft.Add<uint16_t>(static_cast<uint16_t>(MarketingOpportunityDaysUntilOffer(getGameState())));
                        drawText(
                            rt, pos + ScreenCoordsXY{ middle, 19 }, opportunitySoft(STR_OPPORTUNITIES_NEXT_ONE, ft), centred);
                    }
                    continue;
                }
                const auto& opportunity = state.open[i];
                const auto pos = drawOpportunityCard(rt, WIDX_OPPORTUNITY_1 + i, opportunity.key, 40);
                const auto* progress = opportunityProgress(opportunity);
                if (progress == nullptr)
                    continue;

                const auto total = static_cast<int32_t>(opportunity.amounts.size()) + 1;
                const auto met = static_cast<int32_t>(opportunityRequirementsMet(opportunity, *progress));
                Formatter ft;
                ft.Add<uint16_t>(opportunity.daysLeft);
                ft.Add<uint16_t>(static_cast<uint16_t>(met));
                ft.Add<uint16_t>(static_cast<uint16_t>(total));
                drawText(rt, pos, STR_OPPORTUNITIES_DAYS_AND_DONE, ft, small);
                drawOpportunityBar(rt, pos.x, pos.y + 14, kOpportunityListWidth - 60, 6, met, total, true);
            }

            drawText(rt, origin + ScreenCoordsXY{ 0, kOpportunityRewardsTop - 14 }, STR_OPPORTUNITIES_STUNTS, ink);
            for (size_t i = 0; i < state.rewards.size() && i < kOpportunityRewardCards; i++)
            {
                const auto& reward = state.rewards[i];
                const auto pos = drawOpportunityCard(rt, WIDX_OPPORTUNITY_REWARD_1 + i, reward.key, 24, reward.rideType);
                const auto* ride = GetRide(reward.rideId);
                Formatter ft;
                ft.Add<uint16_t>(reward.incomeDaysLeft > 0 ? reward.incomeDaysLeft : reward.guestDaysLeft);
                if (ride != nullptr)
                    ride->formatNameTo(ft);
                drawTextEllipsised(
                    rt, pos, kOpportunityListWidth - 40,
                    ride != nullptr ? STR_OPPORTUNITIES_DAYS_AND_RIDE : STR_OPPORTUNITIES_DAYS_LEFT, ft, small);
            }
            if (state.rewards.empty())
            {
                const auto pos = origin + ScreenCoordsXY{ 0, kOpportunityRewardsTop };
                drawOpportunityPlace(rt, pos, kOpportunityRewardHeight);
                drawText(rt, pos + ScreenCoordsXY{ middle, 10 }, opportunitySoft(STR_OPPORTUNITIES_NONE_YET), centred);
            }

            const auto bringsGuests = MarketingOpportunityBringsGuests(state);
            const auto bonuses = static_cast<int32_t>(std::count(bringsGuests.begin(), bringsGuests.end(), true));
            const auto pos = windowPos + ScreenCoordsXY{ kOpportunityListLeft, height - kOpportunityBonusesHeight };
            const int32_t right = pos.x + kOpportunityListWidth - 1;
            drawOpportunityRect(rt, pos.x, pos.y, right, pos.y, palette.hairline);
            drawText(rt, pos + ScreenCoordsXY{ 0, 6 }, STR_OPPORTUNITIES_GUEST_BONUSES, small);
            Formatter ft;
            ft.Add<uint16_t>(static_cast<uint16_t>(bonuses));
            ft.Add<uint16_t>(static_cast<uint16_t>(kOpportunityMaxGuestRewards));
            drawText(
                rt, { right, pos.y + 5 }, STR_OPPORTUNITIES_NUMBER_OF, ft,
                { ColourWithFlags{ Colour::black }, TextAlignment::right });
            for (int32_t i = 0; i < static_cast<int32_t>(kOpportunityMaxGuestRewards); i++)
            {
                const int32_t x = right - 72 + i * 13, y = pos.y + 7;
                drawOpportunityRect(rt, x, y, x + 8, y + 8, palette.accentDeep);
                drawOpportunityRect(rt, x + 1, y + 1, x + 7, y + 7, i < bonuses ? palette.accent : palette.canvas);
            }
        }

        static void drawOpportunityTick(RenderTarget& rt, int32_t left, int32_t top, bool met)
        {
            const auto palette = UiTheme::contentPalette();
            drawOpportunityRect(rt, left, top, left + 10, top + 10, palette.accentDeep);
            drawOpportunityRect(rt, left + 1, top + 1, left + 9, top + 9, met ? palette.accent : kOpportunityPaper);
            if (!met)
                return;
            for (int32_t i = 0; i < 2; i++)
            {
                GfxDrawLine(rt, { { left + 2, top + 4 + i }, { left + 4, top + 6 + i } }, palette.ink);
                GfxDrawLine(rt, { { left + 4, top + 6 + i }, { left + 8, top + 2 + i } }, palette.ink);
            }
        }

        static void drawOpportunityPictures(RenderTarget& rt, const std::vector<ImageId>& pictures, int32_t right, int32_t top)
        {
            int32_t x = right - static_cast<int32_t>(pictures.size()) * kOpportunityPictureStride + kOpportunityPictureStride
                - kOpportunityPictureSize;
            for (const auto& picture : pictures)
            {
                GfxDrawSprite(rt, picture, { x, top });
                x += kOpportunityPictureStride;
            }
        }

        static std::vector<ImageId> opportunityRidePictures(std::span<const std::string_view> rides)
        {
            std::vector<ImageId> pictures;
            for (const auto id : rides)
            {
                const auto picture = SmoothArt::BuildPanelPicture(id, kOpportunityPictureSize, kOpportunityPaper);
                if (picture && pictures.size() < kOpportunityPicturesPerRow)
                    pictures.push_back(*picture);
            }
            return pictures;
        }

        // The bar above the story: where it comes from, who found it, and how long it lasts.
        void drawOpportunityBarAbove(
            RenderTarget& rt, StringId left, const Formatter& leftFt, StringId right, const Formatter& rightFt)
        {
            const auto palette = UiTheme::contentPalette();
            const auto pos = windowPos + ScreenCoordsXY{ kOpportunityDetailLeft, kOpportunityPanelTop + opportunityOffset() };
            drawText(rt, pos + ScreenCoordsXY{ 0, 9 }, opportunitySoft(left, leftFt), { FontStyle::small });
            drawText(
                rt, pos + ScreenCoordsXY{ kOpportunityDetailWidth / 2, 6 }, STR_OPPORTUNITIES_RESEARCH,
                { ColourWithFlags{ Colour::black }, FontStyle::large, TextAlignment::centre });
            if (right != kStringIdNone)
                drawText(
                    rt, pos + ScreenCoordsXY{ kOpportunityDetailWidth, 9 }, opportunitySoft(right, rightFt),
                    { FontStyle::small, TextAlignment::right });
            for (const int32_t y : { 24, 26 })
                drawOpportunityRect(rt, pos.x, pos.y + y, pos.x + kOpportunityDetailWidth - 1, pos.y + y, palette.accentDeep);
        }

        static std::pair<StringId, Formatter> opportunitySource(uint8_t source, uint8_t month)
        {
            Formatter ft;
            ft.Add<uint16_t>(month);
            StringId text = STR_OPPORTUNITIES_SOURCE_3;
            if (source < kOpportunitySources)
                text = STR_OPPORTUNITIES_SOURCE_1 + source;
            if (month >= MONTH_COUNT && (text == STR_OPPORTUNITIES_SOURCE_1 || text == STR_OPPORTUNITIES_SOURCE_4))
                text = STR_OPPORTUNITIES_SOURCE_3;
            return { text, ft };
        }

        // Half of the box with the two rewards. A running one has a bar for its time.
        void drawOpportunityReward(
            RenderTarget& rt, const ScreenCoordsXY& pos, int32_t rewardWidth, StringId what, StringId where,
            const Formatter& whereFt, int32_t daysLeft, int32_t days, StringId instead)
        {
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            drawTextEllipsised(rt, pos + ScreenCoordsXY{ 0, 5 }, rewardWidth, what, { ColourWithFlags{ Colour::black } });
            drawTextEllipsised(rt, pos + ScreenCoordsXY{ 0, 18 }, rewardWidth, where, whereFt, small);
            if (days == 0)
                return;
            drawOpportunityBar(rt, pos.x, pos.y + 31, rewardWidth, 6, daysLeft, days, true);
            Formatter ft;
            ft.Add<uint16_t>(static_cast<uint16_t>(daysLeft));
            drawTextEllipsised(
                rt, pos + ScreenCoordsXY{ 0, 39 }, rewardWidth,
                opportunitySoft(instead != kStringIdNone ? instead : StringId{ STR_OPPORTUNITIES_DAYS_LEFT }, ft),
                { FontStyle::small });
        }

        void drawOpportunityRewards(RenderTarget& rt, const OpportunityLayout& layout, const MarketingOpportunityReward* reward)
        {
            const auto palette = UiTheme::contentPalette();
            const auto pos = windowPos + ScreenCoordsXY{ kOpportunityDetailLeft, layout.rewards + opportunityOffset() };
            const int32_t right = pos.x + kOpportunityDetailWidth - 1, bottom = pos.y + layout.rewardsHeight - 1;
            drawOpportunityRect(rt, pos.x, pos.y, right, bottom, palette.stripe);
            drawOpportunityRect(rt, pos.x, pos.y, pos.x + 2, bottom, palette.accent);

            const int32_t half = kOpportunityDetailWidth / 2;
            StringId instead = kStringIdNone;
            if (reward != nullptr)
            {
                const auto& rewards = _parkData.marketingOpportunities.rewards;
                if (reward->guestDaysLeft == 0)
                    instead = STR_OPPORTUNITIES_OVER;
                else if (!MarketingOpportunityBringsGuests(_parkData.marketingOpportunities)[reward - rewards.data()])
                    instead = STR_OPPORTUNITIES_GUESTS_WAIT;
            }
            drawOpportunityReward(
                rt, pos + ScreenCoordsXY{ 11, 0 }, half - 22, STR_OPPORTUNITIES_GUESTS,
                reward == nullptr ? STR_OPPORTUNITIES_GUESTS_LENGTH : STR_OPPORTUNITIES_WHOLE_PARK, {},
                reward == nullptr ? 0 : reward->guestDaysLeft, reward == nullptr ? 0 : kOpportunityDaysGuests, instead);
            if (_parkData.flags.has(ParkFlag::noMoney))
                return;

            drawOpportunityRect(rt, pos.x + half, pos.y + 5, pos.x + half, bottom - 5, palette.hairline);
            Formatter ft;
            auto where = STR_OPPORTUNITIES_INCOME_LENGTH;
            if (reward != nullptr)
            {
                where = STR_OPPORTUNITIES_RIDE_GONE;
                if (const auto* ride = GetRide(reward->rideId); ride != nullptr)
                {
                    ride->formatNameTo(ft);
                    where = STR_OPPORTUNITIES_FOR_RIDE;
                }
            }
            drawOpportunityReward(
                rt, pos + ScreenCoordsXY{ half + 11, 0 }, half - 22,
                Park::RidePricesUnlocked(_parkData) ? STR_OPPORTUNITIES_INCOME : STR_OPPORTUNITIES_RIDE_VALUE, where, ft,
                reward == nullptr ? 0 : reward->incomeDaysLeft, reward == nullptr ? 0 : kOpportunityDaysIncome,
                reward != nullptr && reward->incomeDaysLeft == 0 ? StringId{ STR_OPPORTUNITIES_OVER } : kStringIdNone);
        }

        void drawOpportunityStunt(
            RenderTarget& rt, const OpportunityLayout& layout, const OpportunityDefinition& definition,
            const MarketingOpportunityReward& reward)
        {
            const auto palette = UiTheme::contentPalette();
            const auto ink = TextPaint{ ColourWithFlags{ Colour::black } };
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const auto origin = windowPos + ScreenCoordsXY{ 0, opportunityOffset() };
            const int32_t left = origin.x + kOpportunityDetailLeft, right = origin.x + kOpportunityDetailRight;
            int32_t y = origin.y + layout.ride;

            const auto* ride = GetRide(reward.rideId);
            if (ride == nullptr)
                return; // the box with the rewards says so
            Formatter ft;
            ride->formatNameTo(ft);
            drawOpportunityTick(rt, left, y + (layout.rideHeight - 11) / 2, true);
            drawTextEllipsised(
                rt, { origin.x + kOpportunityTextLeft, origin.y + layout.rideStatus - kOpportunityNameHeight },
                opportunityRideTextWidth(definition), STR_STRINGID, ft, ink);
            drawText(
                rt, { origin.x + kOpportunityTextLeft, origin.y + layout.rideStatus }, STR_OPPORTUNITIES_TALKED_ABOUT, small);
            const auto isOne = [&reward](std::string_view id) { return id == reward.rideType; };
            const auto found = std::find_if(definition.rides.begin(), definition.rides.end(), isOne);
            if (found != definition.rides.end())
                drawOpportunityPictures(
                    rt, opportunityRidePictures({ found, 1 }), right, y + (layout.rideHeight - kOpportunityPictureSize) / 2);
            y += layout.rideHeight;
            drawOpportunityRect(rt, left, y - 1, right - 1, y - 1, palette.hairline);

            if (_parkData.flags.has(ParkFlag::noMoney) || reward.incomeDaysLeft == 0)
                return;
            if (!Park::RidePricesUnlocked(_parkData))
            {
                drawText(rt, { left, y + 9 }, STR_OPPORTUNITIES_ENTRANCE_FEE, small);
                return;
            }
            const auto drawPrice = [&](StringId text, money64 price) {
                Formatter priceFt;
                priceFt.Add<money64>(price);
                drawText(rt, { left, y + 9 }, text, small);
                drawText(
                    rt, { right, y + 8 }, STR_CURRENCY2DP, priceFt,
                    { ColourWithFlags{ Colour::black }, TextAlignment::right });
                y += 28;
            };
            if (ride->value != kRideValueUndefined)
            {
                // As guests decide it: up to twice the worth, or a quarter of that after paying to get in.
                auto highest = MarketingOpportunityRideWorth(*ride);
                if (Park::GetEntranceFee(_parkData) > 0)
                    highest /= 4;
                drawPrice(STR_OPPORTUNITIES_HIGHEST_PRICE, highest * 2);
                drawOpportunityRect(rt, left, y - 1, right - 1, y - 1, palette.hairline);
            }
            drawPrice(STR_OPPORTUNITIES_YOUR_PRICE, RideGetPrice(*ride));
        }

        // The ride that is counted around, or what to do when there is none.
        void drawOpportunityRide(
            RenderTarget& rt, const OpportunityLayout& layout, const OpportunityDefinition& definition,
            const MarketingOpportunityProgress& progress)
        {
            const auto palette = UiTheme::contentPalette();
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const auto origin = windowPos + ScreenCoordsXY{ 0, opportunityOffset() };
            const int32_t left = origin.x + kOpportunityDetailLeft, right = origin.x + kOpportunityDetailRight;
            const int32_t top = origin.y + layout.ride, textLeft = origin.x + kOpportunityTextLeft;
            const int32_t textWidth = opportunityRideTextWidth(definition);
            const auto* ride = GetRide(progress.rideId);

            drawOpportunityTick(rt, left, top + (layout.rideHeight - 11) / 2, ride != nullptr && progress.rideOpen);
            const auto text = opportunityRidesText(definition);
            const auto textFt = opportunityRidesFormatter(definition);
            const auto lines = opportunityLines(text, textFt, textWidth, FontStyle::medium);
            drawTextWrapped(
                rt, { textLeft, origin.y + layout.rideStatus - lines * kOpportunityNameHeight }, textWidth, text, textFt,
                { ColourWithFlags{ Colour::black } });
            drawOpportunityPictures(
                rt, opportunityRidePictures(definition.rides), right, top + (layout.rideHeight - kOpportunityPictureSize) / 2);
            drawOpportunityRect(
                rt, left, top + layout.rideHeight - 1, right - 1, top + layout.rideHeight - 1, palette.hairline);

            ScreenCoordsXY pos{ textLeft, origin.y + layout.rideStatus };
            if (ride == nullptr)
            {
                drawTextEllipsised(
                    rt, pos, textWidth,
                    progress.rideTypeRewarded ? STR_OPPORTUNITIES_RIDE_TYPE_REWARDED : STR_OPPORTUNITIES_NO_RIDE, small);
                return;
            }
            const bool canChoose = widgets[WIDX_OPPORTUNITY_NEXT_RIDE].type != WidgetType::empty;
            const int32_t nameWidth = opportunityRideNameWidth(progress, canChoose);
            Formatter ft;
            ride->formatNameTo(ft);
            drawText(rt, pos, STR_OPPORTUNITIES_COUNTING_AROUND, small);
            pos.x += opportunityTextWidth(STR_OPPORTUNITIES_COUNTING_AROUND, {}, FontStyle::small) + (canChoose ? 13 : 4);
            drawTextEllipsised(rt, pos, nameWidth + 1, STR_STRINGID, ft, small);
            if (canChoose)
            {
                for (const auto widgetIndex : { WIDX_OPPORTUNITY_PREVIOUS_RIDE, WIDX_OPPORTUNITY_NEXT_RIDE })
                {
                    const auto& widget = widgets[widgetIndex];
                    const auto colour = widgetIsHighlighted(*this, widgetIndex) ? UiTheme::kTriangleHover : UiTheme::kTriangle;
                    const int32_t x = windowPos.x + widget.left + 3, y = windowPos.y + widget.top + 2;
                    for (int32_t i = 0; i < 4; i++)
                    {
                        const int32_t column = widgetIndex == WIDX_OPPORTUNITY_NEXT_RIDE ? x + i : x + 3 - i;
                        drawOpportunityRect(rt, column, y + i, column, y + 6 - i, colour);
                    }
                }
            }
            if (!progress.rideOpen)
                drawText(
                    rt, { pos.x + nameWidth + (canChoose ? 17 : 8), pos.y }, opportunitySoft(STR_OPPORTUNITIES_NOT_OPEN),
                    { FontStyle::small });
        }

        void drawOpportunityRequirements(
            RenderTarget& rt, const OpportunityLayout& layout, const OpportunityDefinition& definition,
            const MarketingOpportunity& opportunity, const MarketingOpportunityProgress& progress)
        {
            const auto palette = UiTheme::contentPalette();
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const auto origin = windowPos + ScreenCoordsXY{ 0, opportunityOffset() };
            const int32_t left = origin.x + kOpportunityDetailLeft, right = origin.x + kOpportunityDetailRight;

            Formatter ft;
            ft.Add<uint16_t>(static_cast<uint16_t>(kOpportunityDistance));
            drawText(rt, { left, origin.y + layout.within + 2 }, STR_OPPORTUNITIES_WITHIN, ft, small);
            const auto& button = widgets[WIDX_OPPORTUNITY_SHOW_AREA];
            const auto topLeft = windowPos + ScreenCoordsXY{ button.left, button.top };
            const auto bottomRight = windowPos + ScreenCoordsXY{ button.right, button.bottom };
            const bool hasRide = !progress.rideId.IsNull();
            const bool isLit = hasRide && (_opportunityShowArea || widgetIsHighlighted(*this, WIDX_OPPORTUNITY_SHOW_AREA));
            drawOpportunityRect(
                rt, topLeft.x, topLeft.y, bottomRight.x, bottomRight.y, hasRide ? palette.accentDeep : palette.hairline);
            drawOpportunityRect(
                rt, topLeft.x + 1, topLeft.y + 1, bottomRight.x - 1, bottomRight.y - 1,
                !hasRide                   ? kOpportunityPaper
                    : _opportunityShowArea ? palette.accent
                    : isLit                ? palette.hairline
                                           : palette.stripe);
            drawText(
                rt, { (topLeft.x + bottomRight.x) / 2, topLeft.y + 2 },
                (hasRide ? "" : "{GREY}") + FormatStringID(STR_OPPORTUNITIES_SHOW_AREA), { TextAlignment::centre });

            for (size_t i = 0; i < definition.requirements.size(); i++)
            {
                const auto& requirement = definition.requirements[i];
                const int32_t top = origin.y + layout.rows[i], bottom = origin.y + layout.rows[i + 1];
                const int32_t middle = (top + bottom) / 2, textLeft = origin.x + kOpportunityTextLeft;
                const auto label = opportunityString(requirement.label);
                const auto lines = opportunityLines(STR_OPPORTUNITIES_NAME, label, kOpportunityBarWidth, FontStyle::small);
                const int32_t textTop = middle - (lines * kOpportunityLineHeight + 6) / 2;

                drawOpportunityTick(rt, left, middle - 6, progress.isMet(opportunity, i));
                drawTextWrapped(rt, { textLeft, textTop }, kOpportunityBarWidth, STR_OPPORTUNITIES_NAME, label, small);
                drawOpportunityBar(
                    rt, textLeft, textTop + lines * kOpportunityLineHeight + 3, kOpportunityBarWidth, 3, progress.counts[i],
                    opportunity.amounts[i], false);
                ft = Formatter();
                ft.Add<uint16_t>(progress.counts[i]);
                ft.Add<uint16_t>(opportunity.amounts[i]);
                drawText(
                    rt, { origin.x + kOpportunityExamplesLeft - 4, middle - 7 }, STR_OPPORTUNITIES_COUNT, ft,
                    { ColourWithFlags{ Colour::black }, TextAlignment::right });
                drawOpportunityPictures(
                    rt, opportunityPictures(requirement, kOpportunityPaper), right, middle - kOpportunityPictureSize / 2);
                if (i + 1 < definition.requirements.size())
                    drawOpportunityRect(rt, left, bottom - 1, right - 1, bottom - 1, palette.hairline);
            }
        }

        void onDrawMarketing(RenderTarget& rt)
        {
            const UiTheme::ScopedExactFills exactFills;
            const auto palette = UiTheme::contentPalette();
            drawOpportunityList(rt);

            const auto panelTop = kOpportunityPanelTop + opportunityOffset();
            const auto topLeft = windowPos + ScreenCoordsXY{ kOpportunityPanelLeft, panelTop };
            const auto bottomRight = windowPos
                + ScreenCoordsXY{ width - kOpportunityPanelMargin, height - kOpportunityPanelMargin };
            drawOpportunityRect(rt, topLeft.x, topLeft.y, bottomRight.x, bottomRight.y, palette.border);
            drawOpportunityRect(rt, topLeft.x + 1, topLeft.y + 1, bottomRight.x - 1, bottomRight.y - 1, kOpportunityPaper);

            const auto& state = _parkData.marketingOpportunities;
            const auto* definition = MarketingOpportunityFind(_opportunityKey);
            const auto* opportunity = selectedOpportunity();
            const auto* reward = selectedReward();
            if (definition == nullptr || (opportunity == nullptr && reward == nullptr))
            {
                drawOpportunityBarAbove(rt, STR_OPPORTUNITIES_NOTHING_SPOTTED, {}, kStringIdNone, {});
                const ScreenCoordsXY middle{ (topLeft.x + bottomRight.x) / 2, (topLeft.y + bottomRight.y) / 2 };
                drawText(
                    rt, middle - ScreenCoordsXY{ 0, 12 }, STR_OPPORTUNITIES_TEAM_IS_OUT,
                    { ColourWithFlags{ Colour::black }, TextAlignment::centre });
                Formatter ft;
                ft.Add<uint16_t>(static_cast<uint16_t>(MarketingOpportunityDaysUntilOffer(getGameState())));
                drawText(
                    rt, middle + ScreenCoordsXY{ 0, 3 },
                    opportunitySoft(
                        state.history.empty() ? STR_OPPORTUNITIES_FIRST_EXPECTED : STR_OPPORTUNITIES_NEXT_EXPECTED, ft),
                    { FontStyle::small, TextAlignment::centre });
                return;
            }

            const auto layout = opportunityLayout();
            const auto origin = windowPos + ScreenCoordsXY{ kOpportunityDetailLeft, opportunityOffset() };
            const auto [source, sourceFt] = reward != nullptr ? opportunitySource(reward->source, reward->month)
                                                              : opportunitySource(opportunity->source, opportunity->month);
            Formatter ft;
            ft.Add<uint16_t>(opportunity != nullptr ? opportunity->daysLeft : uint16_t{});
            drawOpportunityBarAbove(
                rt, source, sourceFt, reward != nullptr ? STR_OPPORTUNITIES_PROVEN_RIGHT : STR_OPPORTUNITIES_DAYS_LEFT, ft);
            drawText(
                rt, origin + ScreenCoordsXY{ 0, layout.title }, STR_OPPORTUNITIES_NAME, opportunityString(definition->title),
                { ColourWithFlags{ Colour::black } });
            drawTextWrapped(
                rt, origin + ScreenCoordsXY{ 0, layout.story }, kOpportunityDetailWidth, STR_OPPORTUNITIES_NAME,
                opportunityString(definition->story), { ColourWithFlags{ Colour::black }, FontStyle::small });
            drawOpportunityRewards(rt, layout, reward);
            if (reward != nullptr)
            {
                drawOpportunityStunt(rt, layout, *definition, *reward);
            }
            else if (const auto* progress = opportunityProgress(*opportunity); progress != nullptr)
            {
                drawOpportunityRide(rt, layout, *definition, *progress);
                drawOpportunityRequirements(rt, layout, *definition, *opportunity, *progress);
            }
        }
#pragma endregion

#pragma region Graph Events

        void onDrawGraph(RenderTarget& rt, const money64 currentValue, const StringId fmt) const
        {
            Formatter ft;
            ft.Add<money64>(currentValue);
            drawText(rt, _graphBounds.point1 - ScreenCoordsXY{ 0, 11 }, fmt, ft);

            // Graph
            Rectangle::fillInset(
                rt, _graphBounds, colours[1], Rectangle::BorderStyle::inset, Rectangle::FillBrightness::light,
                Rectangle::FillMode::none);
            // hide resize widget on graph area
            constexpr ScreenCoordsXY offset{ 1, 1 };
            constexpr ScreenCoordsXY bigOffset{ 5, 5 };
            Rectangle::fillInset(
                rt, { _graphBounds.point2 - bigOffset, _graphBounds.point2 - offset }, colours[1], Rectangle::BorderStyle::none,
                Rectangle::FillBrightness::light, Rectangle::FillMode::dontLightenWhenInset);

            Graph::DrawFinanceGraph(rt, _graphProps);
        }

        void onPrepareDrawGraph(const Widget* graphPageWidget, const bool centredGraph)
        {
            // Calculate Y axis max and min.
            money64 maxVal = 0;
            const auto series = _graphProps.series;
            for (int32_t i = 0; i < kGraphNumPoints; i++)
            {
                if (series[i] == kMoney64Undefined)
                    continue;
                auto val = std::abs(series[i]);
                if (val > maxVal)
                    maxVal = val;
            }
            // This algorithm increments the leading digit of the max and sets all other digits to zero.
            // e.g. 681 => 700.
            money64 oom = 10;
            while (maxVal / oom >= 10)
                oom *= 10;
            const money64 max = std::max(10.00_GBP, ((maxVal + oom - 1) / oom) * oom);

            _graphProps.min = centredGraph ? -max : 0.00_GBP;
            _graphProps.max = max;

            // dynamic padding for long axis labels:
            char buffer[64]{};
            FormatStringToBuffer(buffer, sizeof(buffer), "{BLACK}{CURRENCY2DP}", centredGraph ? -max : max);
            int32_t maxGraphWidth = getStringWidth(buffer, FontStyle::small) + Graph::kYTickMarkPadding + 1;
            const ScreenCoordsXY dynamicPadding{ std::max(maxGraphWidth, kGraphTopLeftPadding.x), kGraphTopLeftPadding.y };

            _graphBounds = { windowPos + ScreenCoordsXY{ graphPageWidget->left + 4, graphPageWidget->top + 15 },
                             windowPos + ScreenCoordsXY{ graphPageWidget->right - 4, graphPageWidget->bottom - 4 } };
            _graphProps.RecalculateLayout(
                { _graphBounds.point1 + dynamicPadding, _graphBounds.point2 - kGraphBottomRightPadding }, kGraphNumYLabels,
                kGraphNumPoints);
            _graphProps.lineCol = colours[2];
        }

#pragma endregion

        void initialiseScrollPosition(WidgetIndex widgetIndex, int32_t scrollId)
        {
            const auto& widget = this->widgets[widgetIndex];
            scrolls[scrollId].contentOffsetX = std::max(0, scrolls[scrollId].contentWidth - (widget.width() - 3));

            widgetScrollUpdateThumbs(*this, widgetIndex);
        }

        void DrawTabImage(RenderTarget& rt, int32_t tabPage, int32_t spriteIndex)
        {
            WidgetIndex widgetIndex = WIDX_TAB_1 + tabPage;

            if (!isWidgetDisabled(widgetIndex))
            {
                if (this->page == tabPage)
                {
                    int32_t frame = currentFrame / 2;
                    spriteIndex += (frame % _windowFinancesTabAnimationFrames[this->page]);
                }

                GfxDrawSprite(
                    rt, ImageId(spriteIndex),
                    windowPos + ScreenCoordsXY{ widgets[widgetIndex].left, widgets[widgetIndex].top });
            }
        }

        void DrawTabImages(RenderTarget& rt)
        {
            DrawTabImage(rt, WINDOW_FINANCES_PAGE_SUMMARY, SPR_TAB_FINANCES_SUMMARY_0);
            DrawTabImage(rt, WINDOW_FINANCES_PAGE_FINANCIAL_GRAPH, SPR_TAB_FINANCES_FINANCIAL_GRAPH_0);
            DrawTabImage(rt, WINDOW_FINANCES_PAGE_VALUE_GRAPH, SPR_TAB_FINANCES_VALUE_GRAPH_0);
            DrawTabImage(rt, WINDOW_FINANCES_PAGE_PROFIT_GRAPH, SPR_TAB_FINANCES_PROFIT_GRAPH_0);
            DrawTabImage(rt, WINDOW_FINANCES_PAGE_MARKETING, SPR_TAB_FINANCES_MARKETING_0);
        }
    };

    static FinancesWindow* FinancesWindowOpen(uint8_t page)
    {
        // TODO: find by class and number (park id)
        auto* windowMgr = GetWindowManager();
        auto* window = reinterpret_cast<FinancesWindow*>(windowMgr->BringToFrontByClass(WindowClass::finances));
        if (window == nullptr)
        {
            // TODO: get parkData from parameter (park id)
            auto& parkData = getGameState().park;
            window = windowMgr->Create<FinancesWindow>(
                WindowClass::finances, kWindowSizeSummary, WindowFlag::higherContrastOnPress, parkData);
        }

        if (window != nullptr && page != WINDOW_FINANCES_PAGE_SUMMARY)
            window->setPage(page);

        return window;
    }

    WindowBase* FinancesOpen()
    {
        return FinancesWindowOpen(WINDOW_FINANCES_PAGE_SUMMARY);
    }

    WindowBase* FinancesMarketingOpen()
    {
        return FinancesWindowOpen(WINDOW_FINANCES_PAGE_MARKETING);
    }
} // namespace OpenRCT2::Ui::Windows
