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
// moment, and earns a reward for having one of the named rides open with the right things around it. The rewards last four
// months: more guests, stacking with the awards, and a sponsor who adds to what the ride earns.
//
// Requirements are checked once a day until they are met. From then on the opportunity is won, whatever happens to the scenery.

constexpr int32_t kOpportunityDistance = 8;       // tiles, from any tile of the ride
constexpr size_t kOpportunityMaxOpen = 3;         // opportunities on offer at a time
constexpr size_t kOpportunityMaxRewards = 2;      // rewards running at a time; further ones wait for a free place
constexpr uint16_t kOpportunityDaysOpen = 91;     // three months, so that a place is free for each new one
constexpr uint16_t kOpportunityDaysReward = 122;  // four months
constexpr int32_t kOpportunityOfferDay = 15;      // of each month, from 0: half a month from the awards on day 0
constexpr int32_t kOpportunityIncomePercent = 50; // of the ride's ticket price
constexpr size_t kOpportunityHistorySize = 12;    // opportunities this recent are not offered again

// In order of how particular they are. Something that fits several requirements of an opportunity counts for the first of them
// that still needs it, so nothing is counted twice.
enum class OpportunityRequirementKind : uint8_t
{
    item,           // one of the named things
    groundPlanting, // one of the named things, standing directly on the ground
    tree,           // one of the named things, optionally of several different kinds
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
    uint8_t kinds; // trees: how many different ones there have to be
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
    bool fulfilled{};                   // won, and waiting for a free reward place
    RideId rideId{ RideId::GetNull() }; // the ride it was won with
    std::string rideType{};             // of that ride: which of the rides of the definition it is
};

struct MarketingOpportunityReward
{
    std::string key;
    RideId rideId{ RideId::GetNull() }; // null once the ride is demolished: the guests still come
    uint16_t daysLeft{};
    money64 earned{};
    std::string rideType{}; // as above, also when the ride is gone: no other of its type can win until the reward ends
};

struct MarketingOpportunityState
{
    std::vector<MarketingOpportunity> open;
    std::vector<MarketingOpportunityReward> rewards;
    std::vector<std::string> history; // offered before, oldest first
};

// How far a ride is with an opportunity.
struct MarketingOpportunityProgress
{
    RideId rideId{ RideId::GetNull() }; // null: the park has no suitable ride yet
    bool rideOpen{};
    bool rideTypeRewarded{};      // no ride counts, but there is one of a type that already has a reward
    std::vector<uint16_t> counts; // per requirement, not above the amount asked for (except for trees)
    std::vector<uint8_t> kinds;   // per requirement: different kinds of tree

    bool isMet(const OpportunityDefinition& definition, const MarketingOpportunity& opportunity, size_t requirement) const;
    bool isComplete(const OpportunityDefinition& definition, const MarketingOpportunity& opportunity) const;
};

std::span<const OpportunityDefinition> MarketingOpportunityDefinitions();
const OpportunityDefinition* MarketingOpportunityFind(std::string_view key);

// The progress of each opportunity with the ride that is furthest along. Never changes the game state.
std::vector<MarketingOpportunityProgress> MarketingOpportunityMeasure(
    const OpenRCT2::GameState_t& gameState, std::span<const MarketingOpportunity> opportunities);

// The tiles that count for a ride.
std::vector<TileCoordsXY> MarketingOpportunityArea(const OpenRCT2::GameState_t& gameState, RideId rideId);

// Whether the park has everything an opportunity needs, or can still research it. Ride types with a reward do not count.
bool MarketingOpportunityIsPossible(const OpenRCT2::GameState_t& gameState, const OpportunityDefinition& definition);

void MarketingOpportunityDayUpdate(OpenRCT2::GameState_t& gameState);

// Puts an opportunity on offer, replacing the oldest one when all places are taken.
void MarketingOpportunityOffer(OpenRCT2::GameState_t& gameState, const OpportunityDefinition& definition);

// Marks an open opportunity as won with a ride; the reward starts at once if there is a place.
void MarketingOpportunityFulfil(OpenRCT2::GameState_t& gameState, size_t index, RideId rideId);

// The guest generation probability with the running rewards, each as strong as a positive award.
uint32_t MarketingOpportunityApplyGuestBoost(const OpenRCT2::Park::ParkData& park, uint32_t probability);

// A guest got on a ride and paid this price: the sponsors add their share.
void MarketingOpportunityGuestEnteredRide(OpenRCT2::Ride& ride, money64 paid);

void MarketingOpportunityRideDemolished(OpenRCT2::Park::ParkData& park, RideId rideId);

// Drops opportunities that no longer exist or have changed since the park was saved.
void MarketingOpportunityValidate(MarketingOpportunityState& state);

// The area drawn on the land while the opportunity page shows it. Not part of the game state.
void MarketingOpportunitySetHighlight(std::vector<TileCoordsXY>&& tiles);
bool MarketingOpportunityIsHighlighted(const CoordsXY& pos);
