/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ShopPricing.h"

#include "../Context.h"
#include "../GameState.h"
#include "../localisation/StringIds.h"
#include "../management/ResearchTreeLayout.h"
#include "../object/ClimateObject.h"
#include "../object/ObjectManager.h"
#include "../world/Map.h"
#include "../world/Park.h"
#include "../world/TileElementsView.h"
#include "../world/Weather.h"
#include "../world/tile_element/TrackElement.h"
#include "RideData.h"
#include "RideEntry.h"
#include "RideManager.hpp"
#include "RidePricing.h"

#include <algorithm>
#include <array>
#include <set>

namespace OpenRCT2
{
    // The weather and the attractions around change slowly. The ticks are the same for everyone in a network game.
    static constexpr uint32_t kUpdateInterval = 32;
    static constexpr money64 kRainyDayUmbrella = 5.00_GBP;

    // It sells the same as the Fried Chicken Stall.
    static constexpr std::string_view kNuggetsStall = "rct2.ride.chknug";

    static constexpr auto kNearCinemaCircus = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.c3d", RIDE_TYPE_3D_CINEMA },
        { "rct2.ride.circus1", RIDE_TYPE_CIRCUS },
    });
    static constexpr auto kNearSplashRapidsFlume = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.spboat", RIDE_TYPE_SPLASH_BOATS },
        { "rct2.ride.rapboat", RIDE_TYPE_RIVER_RAPIDS },
        { "rct2.ride.lfb1", RIDE_TYPE_LOG_FLUME },
    });
    static constexpr auto kNearGiga = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.intst", RIDE_TYPE_GIGA_COASTER },
    });
    static constexpr auto kNearBoats = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.rboat", RIDE_TYPE_BOAT_HIRE },
    });
    static constexpr auto kNearTowerFerrisChairlift = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.obs1", RIDE_TYPE_OBSERVATION_TOWER },
        { "rct2.ride.fwh1", RIDE_TYPE_FERRIS_WHEEL },
        { "rct2.ride.clift1", RIDE_TYPE_CHAIRLIFT },
    });
    static constexpr auto kNearKartsCars = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.kart1", RIDE_TYPE_GO_KARTS },
        { "rct2.ride.spcar", RIDE_TYPE_CAR_RIDE },
    });
    static constexpr auto kNearMaze = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.hmaze", RIDE_TYPE_MAZE },
    });
    static constexpr auto kNearHauntedGhost = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.hhbuild", RIDE_TYPE_HAUNTED_HOUSE },
        { "rct2.ride.gtc", RIDE_TYPE_GHOST_TRAIN },
    });
    static constexpr auto kNearSubmarine = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.submar", RIDE_TYPE_SUBMARINE_RIDE },
    });
    static constexpr auto kNearCircus = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.circus1", RIDE_TYPE_CIRCUS },
    });
    static constexpr auto kNearBobsleighAlpine = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.bob1", RIDE_TYPE_BOBSLEIGH_COASTER },
        { "openrct2.ride.alpine_coaster", RIDE_TYPE_ALPINE_COASTER },
    });
    static constexpr auto kNearPopcornChipsPretzel = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.popcs", RIDE_TYPE_FOOD_STALL, ShopItem::popcorn },
        { "rct2.ride.chpsh", RIDE_TYPE_FOOD_STALL, ShopItem::chips },
        { "rct2.ride.pretst", RIDE_TYPE_FOOD_STALL, ShopItem::pretzel },
    });
    static constexpr auto kNearCarpet = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.mcarpet1", RIDE_TYPE_MAGIC_CARPET },
    });
    static constexpr auto kNearCyclesSteeple = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.monbk", RIDE_TYPE_MONORAIL_CYCLES },
        { "rct2.ride.steep1", RIDE_TYPE_STEEPLECHASE },
    });
    static constexpr auto kNearEnterpriseTopspinTwist = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.enterp", RIDE_TYPE_ENTERPRISE },
        { "rct2.ride.topsp1", RIDE_TYPE_TOP_SPIN },
        { "rct2.ride.twist1", RIDE_TYPE_TWIST },
    });
    static constexpr auto kNearSaucers = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.fsauc", RIDE_TYPE_FLYING_SAUCERS },
    });
    static constexpr auto kNearChips = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.chpsh", RIDE_TYPE_FOOD_STALL, ShopItem::chips },
    });
    static constexpr auto kNearDrinksLemonadeIcedtea = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.drnks", RIDE_TYPE_DRINK_STALL, ShopItem::drink },
        { "rct2.ride.lemst", RIDE_TYPE_DRINK_STALL, ShopItem::lemonade },
        { "rct2.ride.icetst", RIDE_TYPE_DRINK_STALL, ShopItem::icedTea },
    });
    static constexpr auto kNearRowing = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.rboat", RIDE_TYPE_BOAT_HIRE, ShopItem::none, STR_SHOP_PARTNER_ROWING_BOATS },
    });
    static constexpr auto kNearIcedtea = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.icetst", RIDE_TYPE_DRINK_STALL, ShopItem::icedTea },
    });
    static constexpr auto kNearFlume = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.lfb1", RIDE_TYPE_LOG_FLUME },
    });
    static constexpr auto kNearMonster = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.4x4", RIDE_TYPE_MONSTER_TRUCKS },
    });
    static constexpr auto kNearKartsSteeple = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.kart1", RIDE_TYPE_GO_KARTS },
        { "rct2.ride.steep1", RIDE_TYPE_STEEPLECHASE },
    });
    static constexpr auto kNearRailwayChairlift = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.nrl", RIDE_TYPE_MINIATURE_RAILWAY },
        { "rct2.ride.clift1", RIDE_TYPE_CHAIRLIFT },
    });
    static constexpr auto kNearJetskiSubmarine = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.jski", RIDE_TYPE_BOAT_HIRE, ShopItem::none, STR_SHOP_PARTNER_JET_SKIS },
        { "rct2.ride.submar", RIDE_TYPE_SUBMARINE_RIDE },
    });
    static constexpr auto kNearRaftsRapids = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.rftboat", RIDE_TYPE_RIVER_RAFTS },
        { "rct2.ride.rapboat", RIDE_TYPE_RIVER_RAPIDS },
    });
    static constexpr auto kNearMinetrainMineride = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.amt1", RIDE_TYPE_MINE_TRAIN_COASTER },
        { "rct2.ride.pmt1", RIDE_TYPE_MINE_RIDE },
    });
    static constexpr auto kNearSoymilk = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.soybean", RIDE_TYPE_DRINK_STALL, ShopItem::soybeanMilk },
    });
    static constexpr auto kNearStarfruit = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.starfrdr", RIDE_TYPE_DRINK_STALL, ShopItem::fruitJuice },
    });
    static constexpr auto kNearFerrisTower = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.fwh1", RIDE_TYPE_FERRIS_WHEEL },
        { "rct2.ride.obs1", RIDE_TYPE_OBSERVATION_TOWER },
    });
    static constexpr auto kNearCarouselCircus = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.mgr1", RIDE_TYPE_MERRY_GO_ROUND },
        { "rct2.ride.circus1", RIDE_TYPE_CIRCUS },
    });
    static constexpr auto kNearCoffee = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.coffs", RIDE_TYPE_DRINK_STALL, ShopItem::coffee },
    });
    static constexpr auto kNearRailwayMonorail = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.nrl", RIDE_TYPE_MINIATURE_RAILWAY },
        { "rct2.ride.mono1", RIDE_TYPE_MONORAIL },
    });
    static constexpr auto kNearCorkscrew = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.arrt1", RIDE_TYPE_CORKSCREW_ROLLER_COASTER },
    });

    // At least 0.20, as less can be lost in rounding what the difficulty leaves of it.
    static constexpr auto kPartnerGroups = std::to_array<ShopPartnerGroup>({
        { ShopItem::popcorn, 0.20_GBP, STR_SHOP_PARTNERS_POPCORN_SHOWS, kNearCinemaCircus },
        { ShopItem::tShirt, 0.50_GBP, STR_SHOP_PARTNERS_TSHIRT_SPLASH, kNearSplashRapidsFlume },
        { ShopItem::tShirt, 0.20_GBP, STR_SHOP_PARTNERS_TSHIRT_GIGA, kNearGiga },
        { ShopItem::hat, 0.30_GBP, STR_SHOP_PARTNERS_HAT_BOATS, kNearBoats },
        { ShopItem::sunglasses, 0.20_GBP, STR_SHOP_PARTNERS_SUNGLASSES_TOWER, kNearTowerFerrisChairlift },
        { ShopItem::sunglasses, 0.20_GBP, STR_SHOP_PARTNERS_SUNGLASSES_KARTS, kNearKartsCars },
        { ShopItem::map, 0.20_GBP, STR_SHOP_PARTNERS_MAP_MAZE, kNearMaze },
        { ShopItem::toy, 0.40_GBP, STR_SHOP_PARTNERS_TOY_HAUNTED, kNearHauntedGhost },
        { ShopItem::toy, 0.30_GBP, STR_SHOP_PARTNERS_TOY_SUBMARINE, kNearSubmarine },
        { ShopItem::balloon, 0.20_GBP, STR_SHOP_PARTNERS_BALLOON_CIRCUS, kNearCircus },
        { ShopItem::coffee, 0.20_GBP, STR_SHOP_PARTNERS_COFFEE_SPLASH, kNearSplashRapidsFlume },
        { ShopItem::chocolate, 0.30_GBP, STR_SHOP_PARTNERS_HOTCHOC_BOBSLEIGH, kNearBobsleighAlpine },
        { ShopItem::drink, 0.20_GBP, STR_SHOP_PARTNERS_DRINKS_POPCORN, kNearPopcornChipsPretzel },
        { ShopItem::fruitJuice, 0.20_GBP, STR_SHOP_PARTNERS_STARFRUIT_CARPET, kNearCarpet },
        { ShopItem::lemonade, 0.20_GBP, STR_SHOP_PARTNERS_LEMONADE_CYCLES, kNearCyclesSteeple },
        { ShopItem::lemonade, 0.20_GBP, STR_SHOP_PARTNERS_LEMONADE_ENTERPRISE, kNearEnterpriseTopspinTwist },
        { ShopItem::icedTea, 0.20_GBP, STR_SHOP_PARTNERS_ICEDTEA_SAUCERS, kNearSaucers },
        { ShopItem::burger, 0.20_GBP, STR_SHOP_PARTNERS_BURGER_CHIPS, kNearChips },
        { ShopItem::burger, 0.20_GBP, STR_SHOP_PARTNERS_BURGER_DRINKS, kNearDrinksLemonadeIcedtea },
        { ShopItem::chicken, 0.20_GBP, STR_SHOP_PARTNERS_CHICKEN_CHIPS, kNearChips },
        { ShopItem::chicken, 0.20_GBP, STR_SHOP_PARTNERS_NUGGETS_CHIPS, kNearChips, kNuggetsStall },
        { ShopItem::pizza, 0.20_GBP, STR_SHOP_PARTNERS_PIZZA_ROWING, kNearRowing },
        { ShopItem::pizza, 0.20_GBP, STR_SHOP_PARTNERS_PIZZA_ICEDTEA, kNearIcedtea },
        { ShopItem::roastSausage, 0.20_GBP, STR_SHOP_PARTNERS_SAUSAGE_FLUME, kNearFlume },
        { ShopItem::roastSausage, 0.20_GBP, STR_SHOP_PARTNERS_SAUSAGE_MONSTER, kNearMonster },
        { ShopItem::hotDog, 0.20_GBP, STR_SHOP_PARTNERS_HOTDOG_KARTS, kNearKartsSteeple },
        { ShopItem::subSandwich, 0.20_GBP, STR_SHOP_PARTNERS_SUB_RAILWAY, kNearRailwayChairlift },
        { ShopItem::tentacle, 0.30_GBP, STR_SHOP_PARTNERS_SEAFOOD_JETSKI, kNearJetskiSubmarine },
        { ShopItem::wontonSoup, 0.20_GBP, STR_SHOP_PARTNERS_WONTON_RAFTS, kNearRaftsRapids },
        { ShopItem::meatballSoup, 0.20_GBP, STR_SHOP_PARTNERS_MEATBALL_MINETRAIN, kNearMinetrainMineride },
        { ShopItem::beefNoodles, 0.20_GBP, STR_SHOP_PARTNERS_BEEFNOOD_SOYMILK, kNearSoymilk },
        { ShopItem::friedRiceNoodles, 0.20_GBP, STR_SHOP_PARTNERS_FRIEDNOOD_STARFRUIT, kNearStarfruit },
        { ShopItem::candyfloss, 0.20_GBP, STR_SHOP_PARTNERS_FLOSS_FERRIS, kNearFerrisTower },
        { ShopItem::toffeeApple, 0.20_GBP, STR_SHOP_PARTNERS_TOFFEE_HAUNTED, kNearHauntedGhost },
        { ShopItem::funnelCake, 0.20_GBP, STR_SHOP_PARTNERS_FUNNEL_CAROUSEL, kNearCarouselCircus },
        { ShopItem::doughnut, 0.20_GBP, STR_SHOP_PARTNERS_DOUGHNUT_COFFEE, kNearCoffee },
        { ShopItem::cookie, 0.20_GBP, STR_SHOP_PARTNERS_COOKIE_RAILWAY, kNearRailwayMonorail },
        { ShopItem::pretzel, 0.20_GBP, STR_SHOP_PARTNERS_PRETZEL_CORKSCREW, kNearCorkscrew },
    });

    bool ShopPartners::isMet() const
    {
        return std::find(isNear.begin(), isNear.end(), true) != isNear.end();
    }

    std::vector<ShopItem> ShopGetItems(const Ride& ride)
    {
        std::vector<ShopItem> items;
        if (const auto* entry = ride.getRideEntry(); entry != nullptr)
        {
            for (const auto item : entry->shop_item)
            {
                if (item != ShopItem::none)
                    items.push_back(item);
            }
        }
        return items;
    }

    bool ShopHasAutomaticPrice(const Ride& ride)
    {
        if (!gAutomaticRidePrices || ride.isRide())
            return false;
        const auto* entry = ride.getRideEntry();
        return entry != nullptr && entry->shop_item[0] != ShopItem::none;
    }

    static std::string_view getObjectId(const Ride& ride)
    {
        const auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::ride, ride.subtype);
        return object == nullptr ? std::string_view{} : object->GetIdentifier();
    }

    // The open rides and shops around this one.
    static std::vector<const Ride*> getOpenRidesNearby(const Ride& shop)
    {
        std::vector<const Ride*> rides;
        if (shop.overallView.isNull())
            return rides;

        std::set<RideId> seen = { shop.id };
        const auto centre = TileCoordsXY(shop.overallView);
        for (int32_t y = centre.y - kShopPartnerDistance; y <= centre.y + kShopPartnerDistance; y++)
        {
            for (int32_t x = centre.x - kShopPartnerDistance; x <= centre.x + kShopPartnerDistance; x++)
            {
                const TileCoordsXY tile{ x, y };
                if (!MapIsLocationValid(tile.toCoordsXY()))
                    continue;
                for (const auto* element : TileElementsView<TrackElement>(tile))
                {
                    if (element->isGhost() || !seen.insert(element->getRideIndex()).second)
                        continue;
                    const auto* ride = GetRide(element->getRideIndex());
                    if (ride != nullptr && ride->status == RideStatus::open)
                        rides.push_back(ride);
                }
            }
        }
        return rides;
    }

    static bool isAttraction(const Ride& ride, const ShopPartnerAttraction& attraction)
    {
        if (attraction.sells != ShopItem::none)
        {
            const auto items = ShopGetItems(ride);
            return std::find(items.begin(), items.end(), attraction.sells) != items.end();
        }
        const auto object = getObjectId(ride);
        if (attraction.needsVehicles())
            return object == attraction.object;
        // By their place in the research trees.
        const auto slot = ResearchLayoutFindSlot(Research::EntryType::ride, ride.type, object);
        return slot != kResearchSlotNone
            && slot == ResearchLayoutFindSlot(Research::EntryType::ride, attraction.rideType, attraction.object);
    }

    static bool isForShop(const ShopPartnerGroup& group, const std::vector<ShopItem>& items, std::string_view object)
    {
        if (std::find(items.begin(), items.end(), group.item) == items.end())
            return false;
        if (!group.stall.empty())
            return group.stall == object;
        return std::none_of(kPartnerGroups.begin(), kPartnerGroups.end(), [&](const ShopPartnerGroup& other) {
            return other.item == group.item && !other.stall.empty() && other.stall == object;
        });
    }

    std::vector<ShopPartners> ShopGetPartners(const Ride& ride)
    {
        std::vector<ShopPartners> result;
        const auto items = ShopGetItems(ride);
        if (items.empty())
            return result;
        const auto object = getObjectId(ride);
        for (const auto& group : kPartnerGroups)
        {
            if (isForShop(group, items, object))
                result.push_back({ &group, {} });
        }
        if (result.empty())
            return result;

        const auto rides = getOpenRidesNearby(ride);
        for (auto& partners : result)
        {
            for (const auto& attraction : partners.group->attractions)
            {
                partners.isNear.push_back(std::any_of(rides.begin(), rides.end(), [&attraction](const Ride* other) {
                    return isAttraction(*other, attraction);
                }));
            }
        }
        return result;
    }

    money64 ShopGetPartnerAmount(const std::vector<ShopPartners>& partners, ShopItem item)
    {
        money64 amount = 0;
        for (const auto& entry : partners)
        {
            if (entry.group->item == item && entry.isMet())
                amount += entry.group->amount;
        }
        return amount;
    }

    ShopPrice ShopCalculatePrice(ShopItem item, money64 partnerAmount, int32_t percent)
    {
        const auto& descriptor = GetShopItemDescriptor(item);
        ShopPrice price;
        price.base = descriptor.BaseValue;
        price.hot = descriptor.HotValue - descriptor.BaseValue;
        price.cold = descriptor.ColdValue - descriptor.BaseValue;
        price.rain = item == ShopItem::umbrella ? kRainyDayUmbrella : 0;
        price.partners = partnerAmount;
        price.cost = descriptor.Cost;

        const auto* climate = GetContext()->GetObjectManager().GetLoadedObject<ClimateObject>(0);
        if (climate != nullptr)
        {
            const auto& thresholds = climate->getItemThresholds();
            const auto temperature = getGameState().weatherCurrent.temperature;
            price.isHot = temperature >= thresholds.warm;
            price.isCold = !price.isHot && temperature <= thresholds.cold;
        }
        price.isRaining = Weather::isPrecipitating();

        price.most = price.base + (price.isHot ? price.hot : 0) + (price.isCold ? price.cold : 0)
            + (price.isRaining ? price.rain : 0) + price.partners;
        price.maxProfit = price.most - price.cost;
        // Never sold at a loss.
        price.profit = (std::max<money64>(price.maxProfit, 0) * percent + 50) / 100;
        price.total = price.cost + price.profit;
        return price;
    }

    ShopPrice ShopCalculatePrice(ShopItem item, money64 partnerAmount)
    {
        return ShopCalculatePrice(item, partnerAmount, GetPriceDifficultyPercent());
    }

    money64 ShopGetHighestAcceptedPrice(const Ride& ride, ShopItem item)
    {
        return ShopCalculatePrice(item, ShopGetPartnerAmount(ShopGetPartners(ride), item)).most;
    }

    void ShopUpdatePrices(Ride& ride)
    {
        if (!ShopHasAutomaticPrice(ride))
            return;

        const bool isFree = getGameState().park.flags.has(ParkFlag::noMoney);
        const auto partners = ShopGetPartners(ride);
        const auto* entry = ride.getRideEntry();
        for (size_t i = 0; i < std::size(entry->shop_item); i++)
        {
            const auto item = entry->shop_item[i];
            if (item == ShopItem::none)
                continue;
            const auto price = isFree ? 0 : ShopCalculatePrice(item, ShopGetPartnerAmount(partners, item)).total;
            if (ride.price[i] == price)
                continue;
            ride.price[i] = price;
            ride.windowInvalidateFlags.set(RideInvalidateFlag::income);
        }
    }

    void ShopUpdateAllPrices(GameState_t& gameState)
    {
        if (gameState.currentTicks % kUpdateInterval != 0)
            return;
        for (auto& ride : RideManager(gameState))
            ShopUpdatePrices(ride);
    }
} // namespace OpenRCT2
