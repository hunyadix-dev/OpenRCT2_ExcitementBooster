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

#include <algorithm>
#include <cstdlib>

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
        case ResearchCategory::water:
            return ResearchTab::thrillAndWater;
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

// Tier widths after tier 0: grow 2, 3, 4, stay at 4, and taper 3, 2 at the end of long tabs, like a diamond.
static std::vector<uint8_t> DiamondWidths(size_t count)
{
    std::vector<uint8_t> widths;
    if (count == 0)
        return widths;

    const bool taper = count >= 14;
    size_t body = taper ? count - 5 : count;
    uint8_t width = 2;
    while (body > 0)
    {
        const auto take = static_cast<uint8_t>(std::min<size_t>(width, body));
        widths.push_back(take);
        body -= take;
        width = std::min<uint8_t>(width + 1, 4);
    }
    if (taper)
    {
        widths.push_back(3);
        widths.push_back(2);
    }
    return widths;
}

static void AssignColumns(std::vector<ResearchNode>& nodes, const std::vector<size_t>& tabNodes)
{
    // Centre every tier within the tab's widest tier; columns are in half slots so merges can sit between parents.
    std::vector<uint8_t> widths;
    for (auto index : tabNodes)
    {
        const auto tier = nodes[index].tier;
        if (widths.size() <= tier)
            widths.resize(tier + 1, 0);
        widths[tier]++;
    }
    const uint8_t maxWidth = widths.empty() ? 0 : *std::max_element(widths.begin(), widths.end());
    std::vector<uint8_t> placed(widths.size(), 0);
    for (auto index : tabNodes)
    {
        auto& node = nodes[index];
        node.column = static_cast<uint8_t>((maxWidth - widths[node.tier]) + 2 * placed[node.tier]);
        placed[node.tier]++;
    }
}

static void ConnectParents(std::vector<ResearchNode>& nodes, const std::vector<size_t>& tabNodes)
{
    for (auto index : tabNodes)
    {
        auto& node = nodes[index];
        if (node.tier == 0 || node.parents[0] != kResearchNodeNone)
            continue;

        // Candidates: the tier above, nearest column first.
        std::vector<size_t> above;
        for (auto other : tabNodes)
        {
            if (nodes[other].tier + 1 == node.tier)
                above.push_back(other);
        }
        std::stable_sort(above.begin(), above.end(), [&](size_t a, size_t b) {
            return std::abs(nodes[a].column - node.column) < std::abs(nodes[b].column - node.column);
        });
        if (above.empty())
            continue;

        node.parents[0] = static_cast<int16_t>(above[0]);
        // Within half a slot on both sides: a merge of the two nodes above.
        if (above.size() > 1 && std::abs(nodes[above[1]].column - node.column) <= 1
            && std::abs(nodes[above[0]].column - node.column) <= 1)
        {
            node.parents[1] = static_cast<int16_t>(above[1]);
            if (node.parents[1] < node.parents[0])
                std::swap(node.parents[0], node.parents[1]);
        }
    }
}

ResearchTree ResearchTreeGenerate(
    const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchGroupsWithBaseFunc& groupsWithBase)
{
    ResearchTree tree;
    for (auto tabValue = 0; tabValue < EnumValue(ResearchTab::count); tabValue++)
    {
        const auto tab = static_cast<ResearchTab>(tabValue);
        std::vector<size_t> tabNodes;

        // Tier 0: what the scenario starts with.
        for (const auto& item : invented)
        {
            if (ResearchTabFromCategory(item.category) != tab)
                continue;
            ResearchNode node;
            node.item = item;
            node.tab = tab;
            node.tier = 0;
            tabNodes.push_back(tree.nodes.size());
            tree.nodes.push_back(node);
        }

        std::vector<ResearchItem> open;
        for (const auto& item : uninvented)
        {
            if (ResearchTabFromCategory(item.category) == tab)
                open.push_back(item);
        }

        // A tab with nothing owned starts with its first one or two items as roots.
        size_t next = 0;
        if (tabNodes.empty())
        {
            for (; next < std::min<size_t>(2, open.size()); next++)
            {
                ResearchNode node;
                node.item = open[next];
                node.tab = tab;
                node.tier = 0;
                tabNodes.push_back(tree.nodes.size());
                tree.nodes.push_back(node);
            }
        }

        const auto widths = DiamondWidths(open.size() - next);
        uint8_t tier = 1;
        size_t inTier = 0;
        for (; next < open.size(); next++)
        {
            ResearchNode node;
            node.item = open[next];
            node.tab = tab;
            node.tier = tier;

            // A vehicle of a ride that already has a node in an earlier tier hangs directly under it.
            if (node.item.type == OpenRCT2::Research::EntryType::ride && (!groupsWithBase || groupsWithBase(node.item)))
            {
                for (auto other : tabNodes)
                {
                    const auto& base = tree.nodes[other];
                    if (base.tier < tier && base.item.type == OpenRCT2::Research::EntryType::ride
                        && base.item.baseRideType == node.item.baseRideType && (!groupsWithBase || groupsWithBase(base.item)))
                    {
                        node.parents[0] = static_cast<int16_t>(other);
                        break;
                    }
                }
            }

            tabNodes.push_back(tree.nodes.size());
            tree.nodes.push_back(node);
            if (++inTier >= widths[tier - 1])
            {
                inTier = 0;
                tier++;
            }
        }

        AssignColumns(tree.nodes, tabNodes);
        ConnectParents(tree.nodes, tabNodes);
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
    const ResearchTree& tree, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented)
{
    if (tree.nodes.size() != invented.size() + uninvented.size())
        return false;
    for (const auto* list : { &invented, &uninvented })
    {
        for (const auto& item : *list)
        {
            if (!ResearchTreeFind(tree, item).has_value())
                return false;
        }
    }
    return true;
}

ResearchTree ResearchTreeRegenerate(
    const ResearchTree& previous, const std::vector<ResearchItem>& invented, const std::vector<ResearchItem>& uninvented,
    const ResearchGroupsWithBaseFunc& groupsWithBase)
{
    auto tree = ResearchTreeGenerate(invented, uninvented, groupsWithBase);
    for (auto& node : tree.nodes)
    {
        if (auto old = ResearchTreeFind(previous, node.item))
        {
            node.progress = previous.nodes[*old].progress;
            node.partsPaid = previous.nodes[*old].partsPaid;
        }
    }
    const auto remap = [&](uint16_t oldIndex) -> std::optional<uint16_t> {
        if (oldIndex >= previous.nodes.size())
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

bool ResearchTreeIsAvailable(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented)
{
    if (index >= tree.nodes.size())
        return false;
    const auto& node = tree.nodes[index];
    if (isInvented(node.item))
        return false;
    for (auto parent : node.parents)
    {
        if (parent != kResearchNodeNone && !isInvented(tree.nodes[parent].item))
            return false;
    }
    return true;
}

ResearchNodeState ResearchTreeGetState(const ResearchTree& tree, uint16_t index, const ResearchIsInventedFunc& isInvented)
{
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
        if (index >= tree.nodes.size() || isInvented(tree.nodes[index].item) || tree.current == index)
            continue;
        bool reachable = true;
        for (auto parent : tree.nodes[index].parents)
        {
            if (parent != kResearchNodeNone && !isReached(static_cast<uint16_t>(parent)))
                reachable = false;
        }
        if (reachable)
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
