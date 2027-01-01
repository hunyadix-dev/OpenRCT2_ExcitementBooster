/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../core/Money.hpp"
#include "../localisation/StringIdType.h"
#include "Ride.h"
#include "ShopItem.h"

#include <span>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct GameState_t;

    // How near a partner attraction has to be, in tiles from the shop.
    constexpr int32_t kShopPartnerDistance = 5;

    struct ShopPartnerAttraction
    {
        std::string_view object; // stands for the ride in the default research trees, whatever its vehicles
        ride_type_t rideType;
        ShopItem sells = ShopItem::none;       // any shop that sells this, if it is a shop
        StringId withVehicles = kStringIdNone; // the name, if it has to have the vehicles of the object

        bool needsVehicles() const
        {
            return withVehicles != kStringIdNone;
        }
    };

    // Attractions that make guests pay more in a shop near them. One of them is enough, and more do not add to it.
    struct ShopPartnerGroup
    {
        ShopItem item; // only this one gets the amount, if the shop sells two
        money64 amount;
        StringId reason;
        std::span<const ShopPartnerAttraction> attractions;
        std::string_view stall = {}; // only this stall, and no other that sells the item; if empty, all the others
    };

    struct ShopPartners
    {
        const ShopPartnerGroup* group;
        std::vector<bool> isNear; // for each of its attractions
        bool isMet() const;
    };

    // What the price of an item is made of. The base price and what is added to it are the most a guest pays. Of the profit at
    // that price the difficulty leaves a part, and that and the cost are the price.
    struct ShopPrice
    {
        money64 base{};
        money64 hot{}; // the differences that the weather makes, whether it is like that now or not
        money64 cold{};
        money64 rain{};
        money64 partners{};
        money64 cost{};
        bool isHot{};
        bool isCold{};
        bool isRaining{};

        money64 most{};
        money64 maxProfit{};
        money64 profit{};
        money64 total{};
    };

    // The game sets the prices of everything that shops and stalls sell. Toilets and on-ride photos are up to the player.
    bool ShopHasAutomaticPrice(const Ride& ride);
    std::vector<ShopItem> ShopGetItems(const Ride& ride);

    std::vector<ShopPartners> ShopGetPartners(const Ride& ride);
    money64 ShopGetPartnerAmount(const std::vector<ShopPartners>& partners, ShopItem item);

    ShopPrice ShopCalculatePrice(ShopItem item, money64 partnerAmount, int32_t percent);
    ShopPrice ShopCalculatePrice(ShopItem item, money64 partnerAmount);

    // The most a guest pays for this item here and now.
    money64 ShopGetHighestAcceptedPrice(const Ride& ride, ShopItem item);

    void ShopUpdatePrices(Ride& ride);
    void ShopUpdateAllPrices(GameState_t& gameState);
} // namespace OpenRCT2
