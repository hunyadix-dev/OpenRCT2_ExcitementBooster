/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../Identifiers.h"
#include "../core/Money.hpp"
#include "../ride/RideTypes.h"
#include "../world/Location.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace OpenRCT2
{
    struct Ride;
    struct GameState_t;
}

namespace OpenRCT2::Park
{
    struct ParkData;
}

// Marketing opportunities, the replacement for advertising campaigns: the park is told what the public is fond of at the
// moment, and earns two rewards for having one of the named rides open with the right things around it: for four months more
// guests, stacking with the awards, and for a park year more income from the tickets of that ride, which guests find worth
// more than usual. Its ticket price goes up with that, and down again afterwards.
//
// Requirements are checked once a day until they are met. From then on it is won, whatever happens to the scenery. A type
// of ride can only have one reward at a time.

constexpr int32_t kOpportunityDistance = 8;           // tiles, from any tile of the ride
constexpr size_t kOpportunityMaxOpen = 3;             // on offer at a time
constexpr size_t kOpportunityMaxGuestRewards = 3;     // how many rewards bring guests; what a ride is worth has no limit
constexpr int32_t kOpportunityOfferMonths = 2;        // a new one every second month, from the first month of the year
constexpr int32_t kOpportunityOfferDay = 15;          // and on this day, from 0: half a month from the awards on day 0
constexpr uint16_t kOpportunityDaysOpen = 183;        // six months: always gone when the third one after it comes
constexpr uint16_t kOpportunityDaysGuests = 122;      // four months
constexpr uint16_t kOpportunityDaysIncome = 245;      // a park year
constexpr int32_t kOpportunityRideWorthPercent = 150; // of what guests normally find the ride worth
constexpr size_t kOpportunityHistorySize = 12;        // those this recent are not offered again
constexpr uint8_t kOpportunitySources = 7;            // the texts that say where an opportunity comes from take turns
constexpr uint8_t kOpportunityUnknown = 0xFF;         // the month or source of one from before they were saved

// In order of how particular they are. Something that fits several requirements of an opportunity counts for the first of them
// that still needs it, so nothing is counted twice.
enum class OpportunityRequirementKind : uint8_t
{
    item,           // one of the named things
    groundPlanting, // one of the named things, standing directly on the ground
    tree,           // one of the named things
    bench,          // on a path
    lamp,           // on a path
    theme,          // any small scenery of a theme
    large,          // large scenery of a theme; without a list, any that covers two tiles or more
    stall,          // an open stall or facility of one of the named kinds
};

struct OpportunityRequirement
{
    OpportunityRequirementKind kind;
    uint8_t min; // the amount asked for is picked between these when the opportunity is offered
    uint8_t max;
    std::string_view label;
    std::span<const std::string_view> objects; // identifiers; for stalls, objects whose place in the research tree counts
};

struct OpportunityDefinition
{
    std::string_view key; // how saved parks refer to the opportunity: never reuse one for a different opportunity
    std::string_view title;
    std::string_view story;
    std::string_view rideLabel;
    std::span<const std::string_view> rides; // objects whose place in the research tree counts
    std::span<const OpportunityRequirement> requirements;
};

struct MarketingOpportunity
{
    std::string key;
    std::vector<uint8_t> amounts; // per requirement
    uint16_t daysLeft{};
    uint8_t source{ kOpportunityUnknown };
    uint8_t month{ kOpportunityUnknown }; // it was found in
};

struct MarketingOpportunityReward
{
    std::string key;
    RideId rideId{ RideId::GetNull() }; // the ride it was won with; null once that is demolished: the guests still come
    uint16_t guestDaysLeft{};           // stands still while three older rewards bring guests
    uint16_t incomeDaysLeft{};          // zero from the start in parks without money
    std::string rideType{};             // which of the rides of the definition it was, also when the ride is gone
    uint8_t source{ kOpportunityUnknown };
    uint8_t month{ kOpportunityUnknown };
    money64 priceBefore{}; // no longer used: the game sets the price of rides
    money64 priceRaised{}; // the same
};

struct MarketingOpportunityState
{
    std::vector<MarketingOpportunity> open;
    std::vector<MarketingOpportunityReward> rewards; // oldest first
    std::vector<std::string> history;                // offered before, oldest first
    uint8_t nextSource{ kOpportunityUnknown };       // starts at a random one with the first opportunity
};

// How far a ride is with an opportunity.
struct MarketingOpportunityProgress
{
    RideId rideId{ RideId::GetNull() }; // null: the park has no suitable ride yet
    bool rideOpen{};
    bool rideTypeRewarded{};      // no ride counts, but there is one of a type that already has a reward
    std::vector<uint16_t> counts; // per requirement, not above the amount asked for

    bool isMet(const MarketingOpportunity& opportunity, size_t requirement) const;
    bool isComplete(const MarketingOpportunity& opportunity) const;
};

std::span<const OpportunityDefinition> MarketingOpportunityDefinitions();
const OpportunityDefinition* MarketingOpportunityFind(std::string_view key);

// The progress of each opportunity with the ride that is furthest along. Never changes the game state.
std::vector<MarketingOpportunityProgress> MarketingOpportunityMeasure(
    const OpenRCT2::GameState_t& gameState, std::span<const MarketingOpportunity> opportunities);

// The same for every ride that counts, the furthest along first. Without any, there is one progress without a ride.
std::vector<std::vector<MarketingOpportunityProgress>> MarketingOpportunityMeasureRides(
    const OpenRCT2::GameState_t& gameState, std::span<const MarketingOpportunity> opportunities);

// The tiles that count for a ride.
std::vector<TileCoordsXY> MarketingOpportunityArea(const OpenRCT2::GameState_t& gameState, RideId rideId);

// Whether the park has everything an opportunity needs, or can still research it. Ride types with a reward do not count.
bool MarketingOpportunityIsPossible(const OpenRCT2::GameState_t& gameState, const OpportunityDefinition& definition);

void MarketingOpportunityDayUpdate(OpenRCT2::GameState_t& gameState);

// Until the next day opportunities come up on.
int32_t MarketingOpportunityDaysUntilOffer(const OpenRCT2::GameState_t& gameState);

// Puts an opportunity on offer, replacing the oldest one when all places are taken.
void MarketingOpportunityOffer(OpenRCT2::GameState_t& gameState, const OpportunityDefinition& definition);

// An open opportunity is won with a ride: it leaves the offers and its reward starts.
void MarketingOpportunityFulfil(OpenRCT2::GameState_t& gameState, size_t index, RideId rideId);

// Which rewards bring guests now, in the order of the rewards; the others have ended or wait for a place.
std::vector<bool> MarketingOpportunityBringsGuests(const MarketingOpportunityState& state);

// The guest generation probability with the running rewards, each that counts as strong as a positive award.
uint32_t MarketingOpportunityApplyGuestBoost(const OpenRCT2::Park::ParkData& park, uint32_t probability);

// Whether guests find a ride worth more, and its tickets cost more.
bool MarketingOpportunityRideIsRewarded(const OpenRCT2::Ride& ride);
// What guests find a ride worth: its value, or more while it has a reward.
money64 MarketingOpportunityRideWorth(const OpenRCT2::Ride& ride);

void MarketingOpportunityRideDemolished(OpenRCT2::Park::ParkData& park, RideId rideId);

// Drops opportunities that no longer exist or have changed since the park was saved.
void MarketingOpportunityValidate(MarketingOpportunityState& state);

// The area drawn on the land while the opportunity page shows it. Not part of the game state.
void MarketingOpportunitySetHighlight(std::vector<TileCoordsXY>&& tiles);
bool MarketingOpportunityIsHighlighted(const CoordsXY& pos);
