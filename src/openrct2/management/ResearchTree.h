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
#include "Research.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

// The research tree: research items laid out per tab in tiers, each depending on up to two items in earlier tiers,
// chosen by the player instead of researched in list order. Every node takes the same research time; deeper tiers
// cost more, paid in four parts as research progresses.
//
// The invented / uninvented item lists in the game state stay the source of truth for what is invented. The tree only
// adds what can be researched next, in which order, and at what price.

enum class ResearchTab : uint8_t
{
    transport,
    rollerCoasters,
    gentle,
    thrill,
    water,
    shops,
    scenery,
    perks, // placeholder: no nodes yet
    count,
};

enum class ResearchNodeState : uint8_t
{
    owned,       // invented
    available,   // every parent owned, can be researched
    researching, // the current node
    locked,      // something it requires is not owned yet
    absent,      // the park does not have this ride: it can never be researched here
};

constexpr int16_t kResearchNodeNone = -1;
constexpr int16_t kResearchSlotNone = -1;
constexpr int16_t kResearchSlotAlwaysOwned = -2;
constexpr size_t kResearchTreeMaxParents = 2;
constexpr size_t kResearchQueueMax = 64;
constexpr uint8_t kResearchPriceParts = 4;

// Every node takes the same research time: today's three stages of 65 536 progress.
constexpr uint32_t kResearchNodeDuration = 3 * 65536;

// Progress added every 32 ticks; the same for every node (the funding level no longer changes it).
constexpr uint32_t kResearchNodeStep = 250;

struct ResearchNode
{
    ResearchNode()
    {
        item.setNull();
    }

    ResearchItem item{}; // null when the park does not have the slot's ride
    ResearchTab tab{};
    uint8_t group{};                 // which tree of the tab's submenu
    int16_t slot{ kResearchSlotNone }; // place in the default layout; extra vehicles share their ride's
    uint8_t tier{};
    uint8_t column{}; // layout position in half cards, from the left of its group
    std::array<int16_t, kResearchTreeMaxParents> parents{ kResearchNodeNone, kResearchNodeNone };
    uint32_t progress{}; // banked progress, 0 .. kResearchNodeDuration
    uint8_t partsPaid{}; // price quarters paid so far, at 20, 40, 60 and 80 % progress
};

struct ResearchTree
{
    std::vector<ResearchNode> nodes;
    std::optional<uint16_t> current; // node being researched
    std::vector<uint16_t> queue;     // up to kResearchQueueMax nodes, researched in order after the current one
    uint16_t layoutVersion{};        // kResearchLayoutVersion the nodes were laid out with
    bool authored{};                 // edited in the scenario editor: never regenerated
};

using ResearchIsInventedFunc = std::function<bool(const ResearchItem&)>;

// The default layout's slot for an item (ResearchLayoutFindSlot, given the item's object).
using ResearchSlotFunc = std::function<int16_t(const ResearchItem&)>;

ResearchTab ResearchTabFromCategory(ResearchCategory category);

// Price of a node, from its tier alone. Placeholder values until balancing.
money64 ResearchNodePrice(uint8_t tier);

// The amount charged for one of the price's four parts (0-based); the last part takes any rounding remainder.
money64 ResearchNodePricePart(uint8_t tier, uint8_t part);

// Progress at which a price part (0-based) falls due: 20, 40, 60 and 80 % of the research time.
uint32_t ResearchNodePartThreshold(uint8_t part);

// Puts the items of both lists on the default layout, deterministically: the same lists give the same tree. The first
// item of a slot takes its place, further ones (extra vehicles) hang under it, one tier down.
ResearchTree ResearchTreeGenerate(
    const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented, const ResearchSlotFunc& slotOf);

// Whether the tree is laid out with the current layout and holds exactly the items of both lists (in any order).
bool ResearchTreeMatches(
    const ResearchTree& tree, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchSlotFunc& slotOf);

// Regenerates the tree from the lists, carrying over banked progress, paid parts, the current node and the queue for
// items that are still present.
ResearchTree ResearchTreeRegenerate(
    const ResearchTree& previous, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchSlotFunc& slotOf);

// What a node needs: its parents, and in place of a parent the park does not have, what that one needs.
std::vector<uint16_t> ResearchTreeRequirements(const ResearchTree& tree, uint16_t index);

std::optional<uint16_t> ResearchTreeFind(const ResearchTree& tree, const ResearchItem& item);

ResearchNodeState ResearchTreeGetState(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented);

// In the park, not invented, and everything it requires invented.
bool ResearchTreeIsAvailable(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented);

// Position in the queue, 1-based, or 0 when the node is not queued.
size_t ResearchTreeQueuePosition(const ResearchTree& tree, uint16_t index);

// Drops queued nodes that can no longer be reached: a node stays only while everything it requires is owned, being
// researched, or queued before it. Removing a node from the queue so takes everything queued under it along.
void ResearchTreePruneQueue(ResearchTree& tree, const ResearchIsInventedFunc& isInvented);

// The node auto-pick would start: the shallowest available node in an allowed tab, in tree (scenario) order.
std::optional<uint16_t> ResearchTreeAutoPick(
    const ResearchTree& tree, const ResearchIsInventedFunc& isInvented, const std::function<bool(ResearchTab)>& tabAllowed);
