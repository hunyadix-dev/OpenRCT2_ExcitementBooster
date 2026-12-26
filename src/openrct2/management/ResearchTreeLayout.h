/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../ride/RideTypes.h"
#include "ResearchTree.h"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

// The default research trees: one fixed place (slot) for every ride, stall and scenery set the game ships, the same in
// every park. A park's items are put on their slots; slots without an item are rides the park does not have.

// Raise when the slots change: saved parks then move to the new trees, keeping progress, payments and the queue.
constexpr uint16_t kResearchLayoutVersion = 1;

// Tabs with a submenu have several groups, each with a tree of its own.
constexpr size_t kResearchMaxGroups = 7;

struct ResearchSlot
{
    ResearchTab tab;
    uint8_t group;  // index into the tab's submenu
    uint8_t tier;   // sets the price
    uint8_t column; // in half cards: neighbours are two apart
    std::array<int16_t, kResearchTreeMaxParents> parents; // slot indices, always in the same group and an earlier tier

    // What belongs here: these objects, and any other object of these ride types. The first object is the slot's face.
    std::array<std::string_view, 3> objects;
    std::array<ride_type_t, 3> rideTypes{ kRideTypeNull, kRideTypeNull, kRideTypeNull };
};

std::span<const ResearchSlot> ResearchLayoutSlots();

// Groups in a tab's submenu; 1 for tabs without one.
uint8_t ResearchLayoutGroupCount(ResearchTab tab);

// The slot an item belongs to: by its object, otherwise by its ride type. kResearchSlotNone when nothing fits (custom
// scenery), kResearchSlotAlwaysOwned for the basic scenery sets, which are never research choices.
int16_t ResearchLayoutFindSlot(OpenRCT2::Research::EntryType type, ride_type_t rideType, std::string_view objectId);
