/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <filesystem>
#include <gtest/gtest.h>
#include <openrct2/Context.h>
#include <openrct2/GameState.h>
#include <openrct2/OpenRCT2.h>
#include <openrct2/actions/GameActionResult.h>
#include <openrct2/actions/GameActionRunner.h>
#include <openrct2/actions/ride/RideCreateAction.h>
#include <openrct2/actions/ride/RideSetPriceAction.h>
#include <openrct2/actions/ride/RideSetStatusAction.h>
#include <openrct2/actions/track/TrackPlaceAction.h>
#include <openrct2/object/ObjectManager.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <openrct2/ride/RideManager.hpp>
#include <openrct2/ride/RidePricing.h>
#include <openrct2/ride/ShopPricing.h>
#include <openrct2/world/Park.h>
#include <openrct2/world/Weather.h>

using namespace OpenRCT2;

// In the test scenario, with a popcorn stall next to its 3D cinema.
class ShopPricingTests : public testing::Test
{
protected:
    std::unique_ptr<IContext> _context;

    void SetUp() override
    {
        gOpenRCT2Headless = true;
        gOpenRCT2NoGraphics = true;
        _context = CreateContext();
        ASSERT_TRUE(_context->Initialise());
        const auto path = std::filesystem::path(__FILE__).parent_path() / "../../data/scenario/test_scenario.park";
        ASSERT_TRUE(_context->LoadParkFromFile(path.string(), false, true));
        SetWeather(15, Weather::Type::sunny);
        BuildStall();
    }

    void BuildStall()
    {
        auto& gameState = getGameState();
        gameState.cheats.sandboxMode = true;
        const auto entry = _context->GetObjectManager().GetLoadedObjectEntryIndex("rct2.ride.popcs");
        auto create = GameActions::RideCreateAction(RIDE_TYPE_FOOD_STALL, entry, 0, 0, 0, RideInspection::every30Minutes);
        const auto created = GameActions::ExecuteNested(&create, gameState);
        ASSERT_EQ(created.error, GameActions::Status::ok);
        const auto id = created.getData<RideId>();
        const auto piece = GetRideTypeDescriptor(RIDE_TYPE_FOOD_STALL).StartTrackPiece;
        auto place = GameActions::TrackPlaceAction(
            id, piece, RIDE_TYPE_FOOD_STALL, { 26 * 32, 40 * 32, 14 * 8, 3 }, 0, 0, 0, {}, false);
        ASSERT_EQ(GameActions::ExecuteNested(&place, gameState).error, GameActions::Status::ok);
        auto open = GameActions::RideSetStatusAction(id, RideStatus::open);
        ASSERT_EQ(GameActions::ExecuteNested(&open, gameState).error, GameActions::Status::ok);
        gameState.cheats.sandboxMode = false;
    }

    static void SetWeather(int8_t celsius, Weather::Type type)
    {
        auto& weather = getGameState().weatherCurrent;
        weather.temperature = celsius;
        weather.weatherType = type;
    }

    static Ride& Find(ride_type_t type)
    {
        for (auto& ride : RideManager(getGameState()))
        {
            if (ride.type == type)
                return ride;
        }
        throw std::runtime_error("no such ride");
    }
};

TEST_F(ShopPricingTests, difficulty_leaves_part_of_the_profit)
{
    const auto price = ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP, 75);
    EXPECT_EQ(price.base, 1.30_GBP);
    EXPECT_EQ(price.hot, 0);
    EXPECT_EQ(price.cold, -0.20_GBP);
    EXPECT_EQ(price.rain, 0);
    EXPECT_EQ(price.cost, 0.50_GBP);
    EXPECT_EQ(price.most, 1.50_GBP);
    EXPECT_EQ(price.maxProfit, 1.00_GBP);
    EXPECT_EQ(price.profit, 0.80_GBP);
    EXPECT_EQ(price.total, 1.30_GBP);
    EXPECT_EQ(ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP, 65).total, 1.20_GBP);
    EXPECT_EQ(ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP, 55).total, 1.10_GBP);
    EXPECT_EQ(ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP, 50).total, 1.00_GBP);
    EXPECT_EQ(ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP).total, 1.10_GBP); // plays as normal
}

TEST_F(ShopPricingTests, weather)
{
    const auto total = [](ShopItem item) { return ShopCalculatePrice(item, 0, 75).total; };
    EXPECT_EQ(total(ShopItem::drink), 1.00_GBP);
    EXPECT_EQ(total(ShopItem::umbrella), 3.10_GBP);
    SetWeather(21, Weather::Type::sunny);
    EXPECT_EQ(total(ShopItem::drink), 1.60_GBP);
    SetWeather(11, Weather::Type::cloudy);
    EXPECT_EQ(total(ShopItem::popcorn), 1.00_GBP);

    // Neither maps nor umbrellas care about the temperature, but umbrellas do about rain.
    EXPECT_EQ(total(ShopItem::map), 0.60_GBP);
    EXPECT_EQ(total(ShopItem::umbrella), 3.10_GBP);
    SetWeather(11, Weather::Type::rain);
    EXPECT_EQ(total(ShopItem::map), 0.60_GBP);
    EXPECT_EQ(total(ShopItem::umbrella), 6.90_GBP);
}

TEST_F(ShopPricingTests, never_a_loss_nor_too_much)
{
    for (const int8_t celsius : { 0, 15, 30 })
    {
        for (const auto type : { Weather::Type::sunny, Weather::Type::rain })
        {
            SetWeather(celsius, type);
            for (int32_t i = 0; i < EnumValue(ShopItem::count); i++)
            {
                const auto item = static_cast<ShopItem>(i);
                if (GetShopItemDescriptor(item).BaseValue == 0)
                    continue;
                for (const auto percent : kPriceDifficultyPercent)
                {
                    const auto price = ShopCalculatePrice(item, 0, percent);
                    EXPECT_GT(price.total, price.cost) << i;
                    EXPECT_LE(price.total, price.most) << i;
                }
            }
        }
    }
}

TEST_F(ShopPricingTests, partner_attractions)
{
    auto& stall = Find(RIDE_TYPE_FOOD_STALL);
    auto& cinema = Find(RIDE_TYPE_3D_CINEMA);
    auto partners = ShopGetPartners(stall);
    ASSERT_EQ(partners.size(), 1u);
    EXPECT_EQ(partners[0].isNear, (std::vector<bool>{ true, false })); // there is no circus
    EXPECT_EQ(ShopGetPartnerAmount(partners), 0.20_GBP);
    EXPECT_EQ(ShopGetHighestAcceptedPrice(stall, ShopItem::popcorn), 1.50_GBP);
    stall.price[0] = 0;
    ShopUpdatePrices(stall);
    EXPECT_EQ(stall.price[0], 1.10_GBP);

    // Only while it is open.
    cinema.status = RideStatus::closed;
    EXPECT_EQ(ShopGetPartnerAmount(ShopGetPartners(stall)), 0);
    ShopUpdatePrices(stall);
    EXPECT_EQ(stall.price[0], 0.90_GBP);
    cinema.status = RideStatus::open;

    // Five tiles from its edge, not six. It covers three by three.
    const auto isNearAt = [&stall](const TileCoordsXY& tile) {
        stall.overallView = tile.toCoordsXY();
        return ShopGetPartners(stall)[0].isMet();
    };
    const auto tiles = [&] {
        std::vector<TileCoordsXY> found;
        const auto centre = TileCoordsXY(cinema.overallView);
        for (int32_t x = centre.x - 12; x <= centre.x + 12; x++)
        {
            if (isNearAt({ x, centre.y }))
                found.push_back({ x, centre.y });
        }
        return found;
    }();
    EXPECT_EQ(tiles.size(), 13u);

    // Other shops have none yet.
    EXPECT_TRUE(ShopGetPartners(cinema).empty());
}

TEST_F(ShopPricingTests, the_game_sets_the_price)
{
    auto& gameState = getGameState();
    auto& stall = Find(RIDE_TYPE_FOOD_STALL);
    ASSERT_TRUE(ShopHasAutomaticPrice(stall));
    EXPECT_FALSE(ShopHasAutomaticPrice(Find(RIDE_TYPE_3D_CINEMA)));
    EXPECT_EQ(
        GameActions::RideSetPriceAction(stall.id, 1.00_GBP, true).Query(gameState, gameState.park).error,
        GameActions::Status::disallowed);

    stall.price[0] = 9.00_GBP;
    for (int32_t i = 0; i < 32; i++)
        gameStateUpdateLogic();
    EXPECT_EQ(stall.price[0], ShopCalculatePrice(ShopItem::popcorn, 0.20_GBP).total);

    gameState.park.flags.set(ParkFlag::noMoney);
    ShopUpdatePrices(stall);
    EXPECT_EQ(stall.price[0], 0);
}
