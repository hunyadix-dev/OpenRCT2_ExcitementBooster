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
#include <map>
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
#include <openrct2/ride/RideEntry.h>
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

    // The one that sells popcorn, next to the cinema.
    static Ride& FindStall()
    {
        for (auto& ride : RideManager(getGameState()))
        {
            if (!ride.isRide() && ShopGetItems(ride) == std::vector{ ShopItem::popcorn })
                return ride;
        }
        throw std::runtime_error("no popcorn stall");
    }

    // Makes it another ride or shop, with the vehicles of this object.
    void Become(Ride& ride, std::string_view object)
    {
        auto& objectManager = _context->GetObjectManager();
        ASSERT_NE(objectManager.LoadObject(object), nullptr) << object;
        ride.subtype = objectManager.GetLoadedObjectEntryIndex(object);
        ride.type = ride.getRideEntry()->GetFirstNonNullRideType();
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
    auto& stall = FindStall();
    auto& cinema = Find(RIDE_TYPE_3D_CINEMA);
    auto partners = ShopGetPartners(stall);
    ASSERT_EQ(partners.size(), 1u);
    EXPECT_EQ(partners[0].isNear, (std::vector<bool>{ true, false })); // there is no circus
    EXPECT_EQ(ShopGetPartnerAmount(partners, ShopItem::popcorn), 0.20_GBP);
    EXPECT_EQ(ShopGetHighestAcceptedPrice(stall, ShopItem::popcorn), 1.50_GBP);
    stall.price[0] = 0;
    ShopUpdatePrices(stall);
    EXPECT_EQ(stall.price[0], 1.10_GBP);

    // Only while it is open.
    cinema.status = RideStatus::closed;
    EXPECT_EQ(ShopGetPartnerAmount(ShopGetPartners(stall), ShopItem::popcorn), 0);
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

    // Rides have none.
    EXPECT_TRUE(ShopGetPartners(cinema).empty());
}

TEST_F(ShopPricingTests, every_partner_attraction)
{
    struct Line
    {
        std::string_view stall;
        ShopItem item;
        money64 amount;
        std::vector<std::string_view> partners;
    };
    const std::vector<Line> lines = {
        { "rct2.ride.popcs", ShopItem::popcorn, 0.20_GBP, { "rct2.ride.c3d", "rct2.ride.circus1" } },
        { "rct2.ride.tshrt", ShopItem::tShirt, 0.50_GBP, { "rct2.ride.spboat", "rct2.ride.rapboat", "rct2.ride.lfb1" } },
        { "rct2.ride.tshrt", ShopItem::tShirt, 0.20_GBP, { "rct2.ride.intst" } },
        { "rct2.ride.hatst", ShopItem::hat, 0.30_GBP, { "rct2.ride.rboat" } },
        { "rct2.ride.sungst", ShopItem::sunglasses, 0.20_GBP, { "rct2.ride.obs1", "rct2.ride.fwh1", "rct2.ride.clift1" } },
        { "rct2.ride.sungst", ShopItem::sunglasses, 0.20_GBP, { "rct2.ride.kart1", "rct2.ride.spcar" } },
        { "rct2.ride.infok", ShopItem::map, 0.20_GBP, { "rct2.ride.hmaze" } },
        { "rct2.ride.souvs", ShopItem::toy, 0.40_GBP, { "rct2.ride.hhbuild", "rct2.ride.gtc" } },
        { "rct2.ride.souvs", ShopItem::toy, 0.30_GBP, { "rct2.ride.submar" } },
        { "rct2.ride.balln", ShopItem::balloon, 0.20_GBP, { "rct2.ride.circus1" } },
        { "rct2.ride.coffs", ShopItem::coffee, 0.20_GBP, { "rct2.ride.spboat", "rct2.ride.rapboat", "rct2.ride.lfb1" } },
        { "rct2.ride.hchoc", ShopItem::chocolate, 0.30_GBP, { "rct2.ride.bob1", "openrct2.ride.alpine_coaster" } },
        { "rct2.ride.drnks", ShopItem::drink, 0.20_GBP, { "rct2.ride.popcs", "rct2.ride.chpsh", "rct2.ride.pretst" } },
        { "rct2.ride.starfrdr", ShopItem::fruitJuice, 0.20_GBP, { "rct2.ride.mcarpet1" } },
        { "rct2.ride.lemst", ShopItem::lemonade, 0.20_GBP, { "rct2.ride.monbk", "rct2.ride.steep1" } },
        { "rct2.ride.lemst", ShopItem::lemonade, 0.20_GBP, { "rct2.ride.enterp", "rct2.ride.topsp1", "rct2.ride.twist1" } },
        { "rct2.ride.icetst", ShopItem::icedTea, 0.20_GBP, { "rct2.ride.fsauc" } },
        { "rct2.ride.burgb", ShopItem::burger, 0.20_GBP, { "rct2.ride.chpsh" } },
        { "rct2.ride.burgb", ShopItem::burger, 0.20_GBP, { "rct2.ride.drnks", "rct2.ride.lemst", "rct2.ride.icetst" } },
        { "rct2.ride.chcks", ShopItem::chicken, 0.20_GBP, { "rct2.ride.chpsh" } },
        { "rct2.ride.chknug", ShopItem::chicken, 0.20_GBP, { "rct2.ride.chpsh" } },
        { "rct2.ride.pizzs", ShopItem::pizza, 0.20_GBP, { "rct2.ride.rboat" } },
        { "rct2.ride.pizzs", ShopItem::pizza, 0.20_GBP, { "rct2.ride.icetst" } },
        { "rct2.ride.rsaus", ShopItem::roastSausage, 0.20_GBP, { "rct2.ride.lfb1" } },
        { "rct2.ride.rsaus", ShopItem::roastSausage, 0.20_GBP, { "rct2.ride.4x4" } },
        { "rct2.ride.hotds", ShopItem::hotDog, 0.20_GBP, { "rct2.ride.kart1", "rct2.ride.steep1" } },
        { "rct2.ride.substl", ShopItem::subSandwich, 0.20_GBP, { "rct2.ride.nrl", "rct2.ride.clift1" } },
        { "rct2.ride.sqdst", ShopItem::tentacle, 0.30_GBP, { "rct2.ride.jski", "rct2.ride.submar" } },
        { "rct2.ride.wonton", ShopItem::wontonSoup, 0.20_GBP, { "rct2.ride.rftboat", "rct2.ride.rapboat" } },
        { "rct2.ride.mbsoup", ShopItem::meatballSoup, 0.20_GBP, { "rct2.ride.amt1", "rct2.ride.pmt1" } },
        { "rct2.ride.bnoodles", ShopItem::beefNoodles, 0.20_GBP, { "rct2.ride.soybean" } },
        { "rct2.ride.frnood", ShopItem::friedRiceNoodles, 0.20_GBP, { "rct2.ride.starfrdr" } },
        { "rct2.ride.cndyf", ShopItem::candyfloss, 0.20_GBP, { "rct2.ride.fwh1", "rct2.ride.obs1" } },
        { "rct2.ride.toffs", ShopItem::toffeeApple, 0.20_GBP, { "rct2.ride.hhbuild", "rct2.ride.gtc" } },
        { "rct2.ride.funcake", ShopItem::funnelCake, 0.20_GBP, { "rct2.ride.mgr1", "rct2.ride.circus1" } },
        { "rct2.ride.dough", ShopItem::doughnut, 0.20_GBP, { "rct2.ride.coffs" } },
        { "rct2.ride.cookst", ShopItem::cookie, 0.20_GBP, { "rct2.ride.nrl", "rct2.ride.mono1" } },
        { "rct2.ride.pretst", ShopItem::pretzel, 0.20_GBP, { "rct2.ride.arrt1" } },
    };
    auto& stall = FindStall();
    auto& other = Find(RIDE_TYPE_3D_CINEMA);
    Find(RIDE_TYPE_LOG_FLUME).status = RideStatus::closed; // or it would be a partner too
    std::map<std::string_view, money64> sums;
    for (const auto& line : lines)
    {
        Become(stall, line.stall);
        sums[line.stall] += line.amount;
        // It shows in the price on every difficulty, whatever the weather.
        for (const int8_t celsius : { 0, 15, 30 })
        {
            SetWeather(celsius, Weather::Type::sunny);
            for (const auto percent : kPriceDifficultyPercent)
            {
                EXPECT_GT(
                    ShopCalculatePrice(line.item, line.amount, percent).total, ShopCalculatePrice(line.item, 0, percent).total)
                    << line.stall << " at " << static_cast<int>(celsius) << " degrees, " << percent << "%";
            }
        }
        for (const auto partner : line.partners)
        {
            Become(other, partner);
            const auto found = ShopGetPartners(stall);
            EXPECT_EQ(ShopGetPartnerAmount(found, line.item), line.amount) << line.stall << " near " << partner;
            EXPECT_EQ(ShopGetHighestAcceptedPrice(stall, line.item) - ShopCalculatePrice(line.item, 0).most, line.amount)
                << line.stall;
            other.status = RideStatus::closed;
            EXPECT_EQ(ShopGetPartnerAmount(ShopGetPartners(stall), line.item), 0) << line.stall;
            other.status = RideStatus::open;
        }
    }
    // No more lines than these, no more than the page shows, and never much of the price.
    for (const auto& [id, sum] : sums)
    {
        Become(stall, id);
        const auto found = ShopGetPartners(stall);
        const auto isIt = [&id](const Line& line) { return line.stall == id; };
        EXPECT_EQ(found.size(), static_cast<size_t>(std::count_if(lines.begin(), lines.end(), isIt))) << id;
        EXPECT_LE(found.size(), 3u) << id;
        const auto item = std::find_if(lines.begin(), lines.end(), isIt)->item;
        EXPECT_LE(sum * 100, GetShopItemDescriptor(item).BaseValue * 37) << id;
    }
}

TEST_F(ShopPricingTests, partners_of_some_vehicles_stalls_and_items_only)
{
    auto& stall = FindStall();
    auto& other = Find(RIDE_TYPE_3D_CINEMA);
    const auto amount = [&](std::string_view shop, ShopItem item, std::string_view partner) {
        Become(stall, shop);
        Become(other, partner);
        return ShopGetPartnerAmount(ShopGetPartners(stall), item);
    };
    // Any boats will do for hats, but not for pizza and sea food.
    for (const std::string_view boats : { "rct2.ride.rboat", "rct2.ride.jski", "rct2.ride.cboat", "rct2.ride.swans" })
    {
        EXPECT_EQ(amount("rct2.ride.hatst", ShopItem::hat, boats), 0.30_GBP) << boats;
        EXPECT_EQ(amount("rct2.ride.pizzs", ShopItem::pizza, boats), boats == "rct2.ride.rboat" ? 0.20_GBP : 0) << boats;
        EXPECT_EQ(amount("rct2.ride.sqdst", ShopItem::tentacle, boats), boats == "rct2.ride.jski" ? 0.30_GBP : 0) << boats;
    }
    // Vehicles do not matter otherwise.
    EXPECT_EQ(amount("rct2.ride.lemst", ShopItem::lemonade, "rct2.ride.steep2"), 0.20_GBP);

    // The umbrellas of the same shop cost what they did.
    EXPECT_EQ(amount("rct2.ride.souvs", ShopItem::toy, "rct2.ride.submar"), 0.30_GBP);
    EXPECT_EQ(amount("rct2.ride.souvs", ShopItem::umbrella, "rct2.ride.submar"), 0);
    ShopUpdatePrices(stall);
    EXPECT_EQ(stall.price[0], ShopCalculatePrice(ShopItem::toy, 0.30_GBP).total);
    EXPECT_EQ(stall.price[1], ShopCalculatePrice(ShopItem::umbrella, 0).total);
    EXPECT_EQ(amount("rct2.ride.infok", ShopItem::umbrella, "rct2.ride.hmaze"), 0);

    // Nuggets and fried chicken are the same item, with a text each.
    amount("rct2.ride.chcks", ShopItem::chicken, "rct2.ride.chpsh2");
    const auto chicken = ShopGetPartners(stall);
    amount("rct2.ride.chknug", ShopItem::chicken, "rct2.ride.chpsh2");
    const auto nuggets = ShopGetPartners(stall);
    ASSERT_EQ(chicken.size(), 1u);
    ASSERT_EQ(nuggets.size(), 1u);
    EXPECT_TRUE(chicken[0].isMet() && nuggets[0].isMet());
    EXPECT_NE(chicken[0].group->reason, nuggets[0].group->reason);
}

TEST_F(ShopPricingTests, the_game_sets_the_price)
{
    auto& gameState = getGameState();
    auto& stall = FindStall();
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
