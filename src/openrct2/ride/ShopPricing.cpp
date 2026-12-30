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

    static constexpr auto kShowsToWatch = std::to_array<ShopPartnerAttraction>({
        { "rct2.ride.c3d", RIDE_TYPE_3D_CINEMA },
        { "rct2.ride.circus1", RIDE_TYPE_CIRCUS },
    });

    static constexpr auto kPartnerGroups = std::to_array<ShopPartnerGroup>({
        { ShopItem::popcorn, 0.20_GBP, STR_SHOP_PARTNERS_POPCORN_SHOWS, kShowsToWatch },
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

    // The open rides and shops around this one, by their place in the research trees.
    static std::set<int16_t> getSlotsNearby(const Ride& shop)
    {
        std::set<int16_t> slots;
        if (shop.overallView.isNull())
            return slots;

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
                    if (ride == nullptr || ride->status != RideStatus::open)
                        continue;
                    const auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::ride, ride->subtype);
                    slots.insert(ResearchLayoutFindSlot(
                        Research::EntryType::ride, ride->type,
                        object == nullptr ? std::string_view{} : object->GetIdentifier()));
                }
            }
        }
        slots.erase(-1);
        return slots;
    }

    std::vector<ShopPartners> ShopGetPartners(const Ride& ride)
    {
        std::vector<ShopPartners> result;
        const auto items = ShopGetItems(ride);
        if (items.empty())
            return result;
        for (const auto& group : kPartnerGroups)
        {
            if (group.shop == items.front())
                result.push_back({ &group, {} });
        }
        if (result.empty())
            return result;

        const auto slots = getSlotsNearby(ride);
        for (auto& partners : result)
        {
            for (const auto& attraction : partners.group->attractions)
            {
                partners.isNear.push_back(
                    slots.contains(ResearchLayoutFindSlot(Research::EntryType::ride, attraction.rideType, attraction.object)));
            }
        }
        return result;
    }

    money64 ShopGetPartnerAmount(const std::vector<ShopPartners>& partners)
    {
        money64 amount = 0;
        for (const auto& entry : partners)
        {
            if (entry.isMet())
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
        return ShopCalculatePrice(item, partnerAmount, kPriceDifficultyPercent[static_cast<size_t>(GetPriceDifficulty())]);
    }

    money64 ShopGetHighestAcceptedPrice(const Ride& ride, ShopItem item)
    {
        return ShopCalculatePrice(item, ShopGetPartnerAmount(ShopGetPartners(ride))).most;
    }

    void ShopUpdatePrices(Ride& ride)
    {
        if (!ShopHasAutomaticPrice(ride))
            return;

        const bool isFree = getGameState().park.flags.has(ParkFlag::noMoney);
        const auto partnerAmount = ShopGetPartnerAmount(ShopGetPartners(ride));
        const auto* entry = ride.getRideEntry();
        for (size_t i = 0; i < std::size(entry->shop_item); i++)
        {
            if (entry->shop_item[i] == ShopItem::none)
                continue;
            const auto price = isFree ? 0 : ShopCalculatePrice(entry->shop_item[i], partnerAmount).total;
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
