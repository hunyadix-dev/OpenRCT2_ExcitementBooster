/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "SmoothArt.h"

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

namespace OpenRCT2::Ui::Windows
{
    using namespace OpenRCT2::Drawing;

    using Park::ParkData;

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
        WIDX_OPPORTUNITY_REWARD_LAST = WIDX_OPPORTUNITY_REWARD_1 + kOpportunityMaxRewards - 1,
        WIDX_OPPORTUNITY_SHOW_AREA,
    };

#pragma region Measurements

    static constexpr ScreenSize kWindowSizeSummary = { 530, 309 };
    static constexpr ScreenSize kTabContentSizeSummary = kWindowSizeSummary - ScreenSize(0, kTabBarHeight);

    static constexpr ScreenSize kWindowSizeGraphs = { 530, 257 };
    static constexpr ScreenSize kTabContentSizeGraphs = kWindowSizeGraphs - ScreenSize(0, kTabBarHeight);

    static constexpr ScreenSize kWindowSizeOpportunities = { 640, 376 };
    static constexpr ScreenSize kTabContentSizeOpportunities = kWindowSizeOpportunities - ScreenSize(0, kTabBarHeight);

    // Opportunity page: a list of cards on the left, the selected one in full on the right.
    static constexpr int32_t kOpportunityListLeft = 8;
    static constexpr int32_t kOpportunityListWidth = 214;
    static constexpr int32_t kOpportunityListTop = 64;
    static constexpr int32_t kOpportunityCardHeight = 48;
    static constexpr int32_t kOpportunityCardStride = kOpportunityCardHeight + 4;
    static constexpr int32_t kOpportunityRewardsTop = kOpportunityListTop
        + static_cast<int32_t>(kOpportunityMaxOpen) * kOpportunityCardStride + 22;
    static constexpr int32_t kOpportunityDetailLeft = kOpportunityListLeft + kOpportunityListWidth + 14;
    static constexpr int32_t kOpportunityDetailWidth = kWindowSizeOpportunities.width - kOpportunityDetailLeft - 10;
    static constexpr int32_t kOpportunityRowHeight = 36;
    static constexpr int32_t kOpportunityLineHeight = 11; // of the small font
    static constexpr int32_t kOpportunityPictureSize = 28;
    static constexpr size_t kOpportunityPicturesPerRow = 3;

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
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 0 * kOpportunityCardStride}, {kOpportunityListWidth, kOpportunityCardHeight}, WidgetType::custom, WindowColour::secondary),
        makeWidget({kOpportunityListLeft, kOpportunityRewardsTop + 1 * kOpportunityCardStride}, {kOpportunityListWidth, kOpportunityCardHeight}, WidgetType::custom, WindowColour::secondary),
        Widgets::Checkbox({kOpportunityDetailLeft, kWindowSizeOpportunities.height - 20}, {kOpportunityDetailWidth, 12}, WindowColour::secondary, STR_OPPORTUNITIES_SHOW_AREA, STR_OPPORTUNITIES_SHOW_AREA_TIP)
    );
    static_assert(kOpportunityMaxOpen == 3 && kOpportunityMaxRewards == 2, "One card widget per opportunity and reward.");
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
        std::vector<MarketingOpportunityProgress> _opportunityProgress; // of the open ones, in the same order
        std::vector<std::string> _opportunityMeasured;                  // their keys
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

        // The ride the selected opportunity is furthest along with, or the one a reward belongs to.
        RideId selectedOpportunityRide() const
        {
            if (const auto* reward = selectedReward(); reward != nullptr)
                return reward->rideId;
            const auto* opportunity = selectedOpportunity();
            if (opportunity == nullptr)
                return RideId::GetNull();
            const auto index = static_cast<size_t>(opportunity - _parkData.marketingOpportunities.open.data());
            return index < _opportunityProgress.size() ? _opportunityProgress[index].rideId : RideId::GetNull();
        }

        void refreshOpportunities()
        {
            _opportunityTicks = 0;
            const auto& state = _parkData.marketingOpportunities;
            _opportunityProgress = MarketingOpportunityMeasure(getGameState(), state.open);
            _opportunityMeasured.clear();
            for (const auto& opportunity : state.open)
                _opportunityMeasured.push_back(opportunity.key);
            if (selectedOpportunity() == nullptr && selectedReward() == nullptr)
            {
                _opportunityKey = !state.open.empty() ? state.open.front().key
                    : !state.rewards.empty()          ? state.rewards.front().key
                                                      : std::string{};
            }
            const auto opportunityRide = selectedOpportunityRide();
            if (_opportunityShowArea && !opportunityRide.IsNull())
                MarketingOpportunitySetHighlight(MarketingOpportunityArea(getGameState(), opportunityRide));
            else
                MarketingOpportunitySetHighlight({});
            invalidate();
        }

        void onMouseUpMarketing(WidgetIndex widgetIndex)
        {
            const auto& state = _parkData.marketingOpportunities;
            if (widgetIndex == WIDX_OPPORTUNITY_SHOW_AREA)
            {
                _opportunityShowArea = !_opportunityShowArea;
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
            for (size_t i = 0; i < kOpportunityMaxRewards; i++)
                setWidgetEnabled(WIDX_OPPORTUNITY_REWARD_1 + i, i < state.rewards.size());
            setWidgetPressed(WIDX_OPPORTUNITY_SHOW_AREA, _opportunityShowArea);
            setWidgetDisabled(WIDX_OPPORTUNITY_SHOW_AREA, selectedOpportunityRide().IsNull());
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

        // Up to three examples of what a requirement accepts, from what the park has.
        static std::vector<ImageId> opportunityPictures(const OpportunityRequirement& requirement, PaletteIndex background)
        {
            std::vector<ImageId> pictures;
            const auto add = [&pictures](std::optional<ImageId> image) {
                if (image && pictures.size() < kOpportunityPicturesPerRow)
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
            const auto count = std::min(choices.size(), kOpportunityPicturesPerRow);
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
            const OpportunityDefinition& definition, const MarketingOpportunity& opportunity,
            const MarketingOpportunityProgress& progress)
        {
            size_t met = progress.rideId.IsNull() || !progress.rideOpen ? 0 : 1;
            for (size_t i = 0; i < opportunity.amounts.size(); i++)
                met += progress.isMet(definition, opportunity, i);
            return met;
        }

        // The frame, picture and title every card has. Returns where its other lines go.
        ScreenCoordsXY drawOpportunityCard(RenderTarget& rt, WidgetIndex widgetIndex, const std::string& key)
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
            for (const auto id : definition->rides)
            {
                if (const auto picture = SmoothArt::BuildPanelPicture(id, 40, background))
                {
                    GfxDrawSprite(rt, *picture, topLeft + ScreenCoordsXY{ 4, 4 });
                    break;
                }
            }
            const auto text = topLeft + ScreenCoordsXY{ 50, 5 };
            drawTextEllipsised(
                rt, text, kOpportunityListWidth - 56, STR_OPPORTUNITIES_RIDE_NAME, opportunityString(definition->title),
                { ColourWithFlags{ Colour::black } });
            return text + ScreenCoordsXY{ 0, 14 };
        }

        void drawOpportunityList(RenderTarget& rt)
        {
            const auto palette = UiTheme::contentPalette();
            const auto soft = TextPaint{ ColourWithFlags{ Colour::grey }, FontStyle::small };
            const auto& state = _parkData.marketingOpportunities;

            drawText(
                rt, windowPos + ScreenCoordsXY{ kOpportunityListLeft, kOpportunityListTop - 13 }, STR_OPPORTUNITIES_ON_OFFER);
            for (size_t i = 0; i < state.open.size() && i < _opportunityProgress.size(); i++)
            {
                const auto& opportunity = state.open[i];
                const auto* definition = MarketingOpportunityFind(opportunity.key);
                auto pos = drawOpportunityCard(rt, WIDX_OPPORTUNITY_1 + i, opportunity.key);
                if (definition == nullptr)
                    continue;
                if (opportunity.fulfilled)
                {
                    drawTextWrapped(rt, pos, kOpportunityListWidth - 56, STR_OPPORTUNITIES_WAITING, Formatter(), soft);
                    continue;
                }
                Formatter ft;
                ft.Add<uint16_t>(opportunity.daysLeft);
                drawText(rt, pos, STR_OPPORTUNITIES_DAYS_LEFT, ft, soft);

                const auto total = static_cast<int32_t>(definition->requirements.size()) + 1;
                const auto met = static_cast<int32_t>(
                    opportunityRequirementsMet(*definition, opportunity, _opportunityProgress[i]));
                const int32_t barTop = pos.y + 15, barWidth = kOpportunityListWidth - 60;
                drawOpportunityRect(rt, pos.x, barTop, pos.x + barWidth, barTop + 5, palette.accentDeep);
                drawOpportunityRect(rt, pos.x + 1, barTop + 1, pos.x + barWidth - 1, barTop + 4, palette.canvas);
                if (met > 0)
                    drawOpportunityRect(
                        rt, pos.x + 1, barTop + 1, pos.x + (barWidth - 1) * met / total, barTop + 4, palette.accent);
            }
            if (state.open.empty())
            {
                drawTextWrapped(
                    rt, windowPos + ScreenCoordsXY{ kOpportunityListLeft, kOpportunityListTop + 4 }, kOpportunityListWidth,
                    STR_OPPORTUNITIES_NONE_ON_OFFER, Formatter(), soft);
            }

            Formatter ft;
            ft.Add<uint16_t>(static_cast<uint16_t>(state.rewards.size()));
            ft.Add<uint16_t>(static_cast<uint16_t>(kOpportunityMaxRewards));
            drawText(
                rt, windowPos + ScreenCoordsXY{ kOpportunityListLeft, kOpportunityRewardsTop - 13 }, STR_OPPORTUNITIES_REWARDS,
                ft);
            for (size_t i = 0; i < state.rewards.size() && i < kOpportunityMaxRewards; i++)
            {
                const auto& reward = state.rewards[i];
                auto pos = drawOpportunityCard(rt, WIDX_OPPORTUNITY_REWARD_1 + i, reward.key);
                ft = Formatter();
                ft.Add<uint16_t>(reward.daysLeft);
                drawText(rt, pos, STR_OPPORTUNITIES_DAYS_LEFT, ft, soft);
                if (const auto* ride = GetRide(reward.rideId); ride != nullptr)
                {
                    ft = Formatter();
                    ride->formatNameTo(ft);
                    drawTextEllipsised(
                        rt, pos + ScreenCoordsXY{ 0, 12 }, kOpportunityListWidth - 56, STR_OPPORTUNITIES_RIDE_NAME, ft, soft);
                }
            }
            if (state.rewards.empty())
            {
                drawTextWrapped(
                    rt, windowPos + ScreenCoordsXY{ kOpportunityListLeft, kOpportunityRewardsTop + 4 }, kOpportunityListWidth,
                    STR_OPPORTUNITIES_NO_REWARDS, Formatter(), soft);
            }
        }

        // One line of the checklist: a tick box, the text, how many there are, and examples.
        void drawOpportunityRow(
            RenderTarget& rt, const ScreenCoordsXY& pos, bool met, StringId text, const Formatter& textFt, StringId count,
            const Formatter& countFt, const std::vector<ImageId>& pictures)
        {
            const auto palette = UiTheme::contentPalette();
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const int32_t right = pos.x + kOpportunityDetailWidth;

            const int32_t boxTop = pos.y + (kOpportunityRowHeight - 11) / 2;
            drawOpportunityRect(rt, pos.x, boxTop, pos.x + 10, boxTop + 10, met ? palette.accentDeep : palette.border);
            drawOpportunityRect(rt, pos.x + 1, boxTop + 1, pos.x + 9, boxTop + 9, met ? palette.accent : palette.canvas);
            if (met)
            {
                for (int32_t i = 0; i < 2; i++)
                {
                    GfxDrawLine(rt, { { pos.x + 2, boxTop + 4 + i }, { pos.x + 4, boxTop + 6 + i } }, palette.ink);
                    GfxDrawLine(rt, { { pos.x + 4, boxTop + 6 + i }, { pos.x + 8, boxTop + 2 + i } }, palette.ink);
                }
            }

            const int32_t picturesLeft = right
                - static_cast<int32_t>(kOpportunityPicturesPerRow) * (kOpportunityPictureSize + 4);
            int32_t x = right - static_cast<int32_t>(pictures.size()) * (kOpportunityPictureSize + 4);
            for (const auto& picture : pictures)
            {
                GfxDrawSprite(rt, picture, { x + 2, pos.y + (kOpportunityRowHeight - kOpportunityPictureSize) / 2 });
                x += kOpportunityPictureSize + 4;
            }

            // Long texts take two lines.
            const int32_t textLeft = pos.x + 18, textWidth = picturesLeft - textLeft - 8;
            u8string buffer = FormatStringIDLegacy(text, textFt.Data()), wrapped;
            int32_t lines = 0;
            wrapString(buffer, textWidth, FontStyle::small, &wrapped, &lines);
            const int32_t textHeight = (std::min(lines, 1) + 2) * kOpportunityLineHeight;
            drawTextWrapped(
                rt, { textLeft, pos.y + (kOpportunityRowHeight - textHeight) / 2 + 1 }, textWidth, text, textFt, small);
            drawText(
                rt, { textLeft, pos.y + (kOpportunityRowHeight + textHeight) / 2 - kOpportunityLineHeight + 1 }, count, countFt,
                { ColourWithFlags{ met ? Colour::black : Colour::grey }, FontStyle::small });

            drawOpportunityRect(
                rt, pos.x, pos.y + kOpportunityRowHeight - 1, right, pos.y + kOpportunityRowHeight - 1, palette.hairline);
        }

        void onDrawMarketing(RenderTarget& rt)
        {
            const UiTheme::ScopedExactFills exactFills;
            const auto palette = UiTheme::contentPalette();
            drawOpportunityList(rt);

            const auto* definition = MarketingOpportunityFind(_opportunityKey);
            const auto* opportunity = selectedOpportunity();
            const auto* reward = selectedReward();
            if (definition == nullptr || (opportunity == nullptr && reward == nullptr))
                return;

            const auto ink = TextPaint{ ColourWithFlags{ Colour::black } };
            const auto soft = TextPaint{ ColourWithFlags{ Colour::grey }, FontStyle::small };
            const auto small = TextPaint{ ColourWithFlags{ Colour::black }, FontStyle::small };
            const bool noMoney = _parkData.flags.has(ParkFlag::noMoney);

            auto pos = windowPos + ScreenCoordsXY{ kOpportunityDetailLeft, kOpportunityListTop - 13 };
            drawOpportunityRect(rt, pos.x - 8, pos.y, pos.x - 8, windowPos.y + height - 10, palette.hairline);
            drawText(rt, pos, STR_OPPORTUNITIES_RIDE_NAME, opportunityString(definition->title), ink);
            pos.y += 15;
            pos.y += drawTextWrapped(
                         rt, pos, kOpportunityDetailWidth, STR_OPPORTUNITIES_RIDE_NAME, opportunityString(definition->story),
                         small)
                + 6;

            if (reward != nullptr)
            {
                drawText(rt, pos, STR_OPPORTUNITIES_MORE_GUESTS, Formatter(), ink);
                pos.y += 14;
                if (noMoney)
                    return;
                const auto* ride = GetRide(reward->rideId);
                if (ride == nullptr)
                {
                    drawText(rt, pos, STR_OPPORTUNITIES_RIDE_GONE, Formatter(), ink);
                }
                else
                {
                    Formatter ft;
                    ride->formatNameTo(ft);
                    drawTextEllipsised(rt, pos, kOpportunityDetailWidth, STR_OPPORTUNITIES_EXTRA_INCOME, ft, ink);
                }
                pos.y += 14;
                Formatter ft;
                ft.Add<money64>(reward->earned);
                drawText(rt, pos, STR_OPPORTUNITIES_EARNED, ft, ink);
                return;
            }

            const auto index = static_cast<size_t>(opportunity - _parkData.marketingOpportunities.open.data());
            if (index >= _opportunityProgress.size()
                || _opportunityProgress[index].counts.size() != opportunity->amounts.size())
                return;
            const auto& progress = _opportunityProgress[index];

            drawOpportunityRect(rt, pos.x, pos.y - 1, pos.x + kOpportunityDetailWidth, pos.y - 1, palette.hairline);
            {
                std::vector<ImageId> pictures;
                for (const auto id : definition->rides)
                {
                    const auto picture = SmoothArt::BuildPanelPicture(id, kOpportunityPictureSize, palette.canvas);
                    if (picture && pictures.size() < kOpportunityPicturesPerRow)
                        pictures.push_back(*picture);
                }
                Formatter ft, statusFt;
                ft.Add<const char*>(definition->rideLabel.data());
                auto status = progress.rideTypeRewarded ? STR_OPPORTUNITIES_RIDE_TYPE_REWARDED : STR_OPPORTUNITIES_NO_RIDE;
                if (const auto* ride = GetRide(progress.rideId); ride != nullptr)
                {
                    ride->formatNameTo(statusFt);
                    status = progress.rideOpen ? STR_OPPORTUNITIES_BEST_RIDE : STR_OPPORTUNITIES_BEST_RIDE_CLOSED;
                }
                drawOpportunityRow(
                    rt, pos, !progress.rideId.IsNull() && progress.rideOpen, STR_OPPORTUNITIES_RIDE, ft, status, statusFt,
                    pictures);
                pos.y += kOpportunityRowHeight;
            }
            for (size_t i = 0; i < definition->requirements.size(); i++)
            {
                const auto& requirement = definition->requirements[i];
                Formatter countFt;
                countFt.Add<uint16_t>(progress.counts[i]);
                countFt.Add<uint16_t>(opportunity->amounts[i]);
                if (requirement.kinds != 0)
                {
                    countFt.Add<uint16_t>(progress.kinds[i]);
                    countFt.Add<uint16_t>(requirement.kinds);
                }
                drawOpportunityRow(
                    rt, pos, progress.isMet(*definition, *opportunity, i), STR_OPPORTUNITIES_RIDE_NAME,
                    opportunityString(requirement.label),
                    requirement.kinds != 0 ? STR_OPPORTUNITIES_COUNT_KINDS : STR_OPPORTUNITIES_COUNT, countFt,
                    opportunityPictures(requirement, palette.canvas));
                pos.y += kOpportunityRowHeight;
            }
            pos.y += 4;
            Formatter ft;
            ft.Add<uint16_t>(static_cast<uint16_t>(kOpportunityDistance));
            drawText(rt, pos, STR_OPPORTUNITIES_WITHIN, ft, soft);
            drawText(
                rt, windowPos + ScreenCoordsXY{ kOpportunityDetailLeft, height - 34 },
                noMoney ? STR_OPPORTUNITIES_REWARD_NO_MONEY : STR_OPPORTUNITIES_REWARD, Formatter(), small);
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
