/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ResearchTree.h"

#include "../core/EnumUtils.hpp"
#include "ResearchTreeLayout.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <map>

ResearchTab ResearchTabFromCategory(ResearchCategory category)
{
    switch (category)
    {
        case ResearchCategory::transport:
            return ResearchTab::transport;
        case ResearchCategory::rollercoaster:
            return ResearchTab::rollerCoasters;
        case ResearchCategory::gentle:
            return ResearchTab::gentle;
        case ResearchCategory::thrill:
            return ResearchTab::thrill;
        case ResearchCategory::water:
            return ResearchTab::water;
        case ResearchCategory::shop:
            return ResearchTab::shops;
        case ResearchCategory::sceneryGroup:
            return ResearchTab::scenery;
    }
    return ResearchTab::transport;
}

money64 ResearchNodePrice(uint8_t tier)
{
    // Placeholder until balancing: rises by the same step every tier.
    return 1000.00_GBP * (tier + 1);
}

money64 ResearchNodePricePart(uint8_t tier, uint8_t part)
{
    const auto price = ResearchNodePrice(tier);
    const auto quarter = price / kResearchPriceParts;
    if (part + 1 == kResearchPriceParts)
        return price - quarter * (kResearchPriceParts - 1);
    return quarter;
}

uint32_t ResearchNodePartThreshold(uint8_t part)
{
    // 20, 40, 60 and 80 % of the research time.
    return static_cast<uint32_t>(static_cast<uint64_t>(kResearchNodeDuration) * (part + 1) / (kResearchPriceParts + 1));
}

// Extra vehicles stand three abreast under their ride; more go into further tiers below those.
static constexpr int32_t kExtrasPerTier = 3;

// Positions of one group's cards while extra vehicles are fitted in between them.
struct Placement
{
    size_t node{};
    int32_t tier{};
    int32_t column{};
};

static bool IsFree(
    const std::vector<Placement>& placed, const std::vector<ResearchNode>& nodes, int32_t tier, int32_t column)
{
    for (const auto& other : placed)
    {
        if (other.tier == tier && std::abs(other.column - column) < 2)
            return false;

        // Lines from a parent run straight down through the tiers in between.
        for (auto parentIndex : nodes[other.node].parents)
        {
            if (parentIndex == kResearchNodeNone)
                continue;
            for (const auto& parent : placed)
            {
                if (parent.node == static_cast<size_t>(parentIndex) && parent.tier < tier && tier < other.tier
                    && parent.column == column)
                    return false;
            }
        }
    }
    return true;
}

// Finds room for a ride's extra vehicles in the tiers below it, as near as possible, and moves everything to the right
// of the ride along when there is none.
static void PlaceExtras(
    std::vector<Placement>& placed, std::vector<ResearchNode>& nodes, size_t base, const std::vector<size_t>& extras)
{
    const auto perTier = std::min(kExtrasPerTier, static_cast<int32_t>(extras.size()));
    const auto baseAt = *std::find_if(placed.begin(), placed.end(), [&](const auto& p) { return p.node == base; });
    const auto fits = [&](const std::vector<Placement>& cards, int32_t left) {
        for (int32_t i = 0; i < static_cast<int32_t>(extras.size()); i++)
        {
            if (!IsFree(cards, nodes, baseAt.tier + 1 + i / perTier, left + 2 * (i % perTier)))
                return false;
        }
        return true;
    };

    const int32_t centred = baseAt.column - (perTier - 1);
    for (int32_t shift = 0;; shift++)
    {
        auto cards = placed;
        for (auto& card : cards)
        {
            if (card.column > baseAt.column)
                card.column += shift;
        }
        for (int32_t distance = 0; distance <= perTier + 1; distance++)
        {
            for (auto left : { centred + distance, centred - distance })
            {
                if (!fits(cards, left))
                    continue;
                for (int32_t i = 0; i < static_cast<int32_t>(extras.size()); i++)
                {
                    const auto parent = i < perTier ? base : extras[i - perTier];
                    nodes[extras[i]].parents[0] = static_cast<int16_t>(parent);
                    cards.push_back({ extras[i], baseAt.tier + 1 + i / perTier, left + 2 * (i % perTier) });
                }
                placed = std::move(cards);
                return;
            }
        }
    }
}

ResearchTree ResearchTreeGenerate(
    const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented, const ResearchSlotFunc& slotOf)
{
    ResearchTree tree;
    tree.layoutVersion = kResearchLayoutVersion;

    // Every slot is a node, so node indices of the default layout equal slot indices.
    const auto slots = ResearchLayoutSlots();
    std::map<std::pair<ResearchTab, uint8_t>, std::vector<Placement>> groups;
    for (size_t i = 0; i < slots.size(); i++)
    {
        const auto& slot = slots[i];
        auto& node = tree.nodes.emplace_back();
        node.tab = slot.tab;
        node.group = slot.group;
        node.slot = static_cast<int16_t>(i);
        node.parents = slot.parents;
        groups[{ slot.tab, slot.group }].push_back({ i, slot.tier, slot.column });
    }

    std::map<size_t, std::vector<size_t>> extras; // by slot
    std::vector<size_t> loose;
    for (const auto* list : { &invented, &uninvented })
    {
        for (const auto& item : *list)
        {
            const auto slot = slotOf(item);
            if (slot == kResearchSlotAlwaysOwned)
                continue;
            if (slot >= 0 && tree.nodes[slot].item.isNull())
            {
                tree.nodes[slot].item = item;
                continue;
            }

            auto& node = tree.nodes.emplace_back();
            node.item = item;
            node.slot = slot;
            node.tab = slot >= 0 ? slots[slot].tab : ResearchTabFromCategory(item.category);
            // Items the layout has no place for (custom scenery) stand on their own in the tab's last group.
            node.group = slot >= 0 ? slots[slot].group : ResearchLayoutGroupCount(node.tab) - 1;
            if (slot >= 0)
                extras[slot].push_back(tree.nodes.size() - 1);
            else
                loose.push_back(tree.nodes.size() - 1);
        }
    }

    for (const auto& [slot, nodes] : extras)
    {
        const auto& node = tree.nodes[slot];
        PlaceExtras(groups[{ node.tab, node.group }], tree.nodes, slot, nodes);
    }
    for (auto index : loose)
    {
        auto& placed = groups[{ tree.nodes[index].tab, tree.nodes[index].group }];
        int32_t column = 0;
        while (!IsFree(placed, tree.nodes, 1, column))
            column++;
        placed.push_back({ index, 1, column });
    }

    for (const auto& [key, placed] : groups)
    {
        int32_t left = std::numeric_limits<int32_t>::max();
        for (const auto& card : placed)
            left = std::min(left, card.column);
        for (const auto& card : placed)
        {
            tree.nodes[card.node].tier = static_cast<uint8_t>(card.tier);
            tree.nodes[card.node].column = static_cast<uint8_t>(card.column - left);
        }
    }
    return tree;
}

std::optional<uint16_t> ResearchTreeFind(const ResearchTree& tree, const ResearchItem& item)
{
    for (size_t i = 0; i < tree.nodes.size(); i++)
    {
        if (tree.nodes[i].item == item)
            return static_cast<uint16_t>(i);
    }
    return std::nullopt;
}

bool ResearchTreeMatches(
    const ResearchTree& tree, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchSlotFunc& slotOf)
{
    if (tree.layoutVersion != kResearchLayoutVersion)
        return false;

    size_t count = 0;
    for (const auto* list : { &invented, &uninvented })
    {
        for (const auto& item : *list)
        {
            if (slotOf(item) == kResearchSlotAlwaysOwned)
                continue;
            if (!ResearchTreeFind(tree, item).has_value())
                return false;
            count++;
        }
    }
    const auto present = std::count_if(
        tree.nodes.begin(), tree.nodes.end(), [](const ResearchNode& node) { return !node.item.isNull(); });
    return count == static_cast<size_t>(present);
}

ResearchTree ResearchTreeRegenerate(
    const ResearchTree& previous, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchSlotFunc& slotOf)
{
    auto tree = ResearchTreeGenerate(invented, uninvented, slotOf);
    for (auto& node : tree.nodes)
    {
        if (node.item.isNull())
            continue;
        if (auto old = ResearchTreeFind(previous, node.item))
        {
            node.progress = previous.nodes[*old].progress;
            node.partsPaid = previous.nodes[*old].partsPaid;
        }
    }
    const auto remap = [&](uint16_t oldIndex) -> std::optional<uint16_t> {
        if (oldIndex >= previous.nodes.size() || previous.nodes[oldIndex].item.isNull())
            return std::nullopt;
        return ResearchTreeFind(tree, previous.nodes[oldIndex].item);
    };
    if (previous.current)
        tree.current = remap(*previous.current);
    for (auto oldIndex : previous.queue)
    {
        if (auto index = remap(oldIndex))
            tree.queue.push_back(*index);
    }
    return tree;
}

static void AddRequirements(const ResearchTree& tree, uint16_t index, std::vector<uint16_t>& requirements)
{
    for (auto parent : tree.nodes[index].parents)
    {
        if (parent == kResearchNodeNone)
            continue;
        const auto parentIndex = static_cast<uint16_t>(parent);
        // Parents are always in an earlier tier (checked when loading), so this ends at the tree's first tiers.
        if (tree.nodes[parentIndex].item.isNull())
            AddRequirements(tree, parentIndex, requirements);
        else if (std::find(requirements.begin(), requirements.end(), parentIndex) == requirements.end())
            requirements.push_back(parentIndex);
    }
}

std::vector<uint16_t> ResearchTreeRequirements(const ResearchTree& tree, uint16_t index)
{
    std::vector<uint16_t> requirements;
    AddRequirements(tree, index, requirements);
    return requirements;
}

bool ResearchTreeIsAvailable(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented)
{
    if (index >= tree.nodes.size() || tree.nodes[index].item.isNull() || isInvented(tree.nodes[index].item))
        return false;
    const auto requirements = ResearchTreeRequirements(tree, index);
    return std::all_of(requirements.begin(), requirements.end(), [&](uint16_t r) { return isInvented(tree.nodes[r].item); });
}

ResearchNodeState ResearchTreeGetState(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented)
{
    if (tree.nodes[index].item.isNull())
        return ResearchNodeState::absent;
    if (isInvented(tree.nodes[index].item))
        return ResearchNodeState::owned;
    if (tree.current == index)
        return ResearchNodeState::researching;
    return ResearchTreeIsAvailable(tree, index, isInvented) ? ResearchNodeState::available : ResearchNodeState::locked;
}

size_t ResearchTreeQueuePosition(const ResearchTree& tree, uint16_t index)
{
    auto it = std::find(tree.queue.begin(), tree.queue.end(), index);
    return it == tree.queue.end() ? 0 : static_cast<size_t>(it - tree.queue.begin()) + 1;
}

void ResearchTreePruneQueue(ResearchTree& tree, const ResearchIsInventedFunc& isInvented)
{
    std::vector<uint16_t> kept;
    const auto isReached = [&](uint16_t index) {
        return isInvented(tree.nodes[index].item) || tree.current == index
            || std::find(kept.begin(), kept.end(), index) != kept.end();
    };
    for (auto index : tree.queue)
    {
        if (index >= tree.nodes.size() || tree.nodes[index].item.isNull() || isInvented(tree.nodes[index].item)
            || tree.current == index)
            continue;
        const auto requirements = ResearchTreeRequirements(tree, index);
        if (std::all_of(requirements.begin(), requirements.end(), isReached))
            kept.push_back(index);
    }
    tree.queue = std::move(kept);
}

std::optional<uint16_t> ResearchTreeAutoPick(
    const ResearchTree& tree, const ResearchIsInventedFunc& isInvented, const std::function<bool(ResearchTab)>& tabAllowed)
{
    std::optional<uint16_t> best;
    for (size_t i = 0; i < tree.nodes.size(); i++)
    {
        const auto index = static_cast<uint16_t>(i);
        if (!tabAllowed(tree.nodes[i].tab) || !ResearchTreeIsAvailable(tree, index, isInvented))
            continue;
        if (!best || tree.nodes[i].tier < tree.nodes[*best].tier)
            best = index;
    }
    return best;
}
