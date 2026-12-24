/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include <algorithm>
#include <gtest/gtest.h>
#include <openrct2/management/ResearchTree.h>

using OpenRCT2::Research::EntryType;

namespace
{
    ResearchItem RideItem(uint16_t entry, uint8_t rideType, ResearchCategory category)
    {
        return ResearchItem(EntryType::ride, entry, rideType, category, 0);
    }

    ResearchItem SceneryItem(uint16_t entry)
    {
        return ResearchItem(EntryType::scenery, entry, 0, ResearchCategory::sceneryGroup, 0);
    }

    // Ride entries 100.. with distinct ride types 1.., all in one category.
    std::vector<ResearchItem> Rides(size_t count, ResearchCategory category, uint16_t firstEntry = 100, uint8_t firstType = 1)
    {
        std::vector<ResearchItem> items;
        for (size_t i = 0; i < count; i++)
            items.push_back(RideItem(static_cast<uint16_t>(firstEntry + i), static_cast<uint8_t>(firstType + i), category));
        return items;
    }

    ResearchIsInventedFunc InventedFrom(const std::vector<ResearchItem>& invented)
    {
        return [invented](const ResearchItem& item) {
            return std::find(invented.begin(), invented.end(), item) != invented.end();
        };
    }

    std::vector<size_t> NodesInTab(const ResearchTree& tree, ResearchTab tab)
    {
        std::vector<size_t> result;
        for (size_t i = 0; i < tree.nodes.size(); i++)
        {
            if (tree.nodes[i].tab == tab)
                result.push_back(i);
        }
        return result;
    }
} // namespace

TEST(ResearchTreeTest, TabsFollowCategories)
{
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::transport), ResearchTab::transport);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::rollercoaster), ResearchTab::rollerCoasters);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::gentle), ResearchTab::gentle);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::thrill), ResearchTab::thrillAndWater);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::water), ResearchTab::thrillAndWater);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::shop), ResearchTab::shops);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::sceneryGroup), ResearchTab::scenery);
}

TEST(ResearchTreeTest, GenerationIsDeterministic)
{
    auto invented = Rides(2, ResearchCategory::rollercoaster);
    auto uninvented = Rides(12, ResearchCategory::rollercoaster, 200, 50);
    auto more = Rides(5, ResearchCategory::thrill, 300, 90);
    uninvented.insert(uninvented.end(), more.begin(), more.end());

    const auto a = ResearchTreeGenerate(invented, uninvented);
    const auto b = ResearchTreeGenerate(invented, uninvented);
    ASSERT_EQ(a.nodes.size(), b.nodes.size());
    for (size_t i = 0; i < a.nodes.size(); i++)
    {
        EXPECT_EQ(a.nodes[i].item, b.nodes[i].item);
        EXPECT_EQ(a.nodes[i].tier, b.nodes[i].tier);
        EXPECT_EQ(a.nodes[i].column, b.nodes[i].column);
        EXPECT_EQ(a.nodes[i].parents, b.nodes[i].parents);
    }
}

TEST(ResearchTreeTest, EveryItemBecomesOneNode)
{
    const auto invented = Rides(3, ResearchCategory::transport);
    auto uninvented = Rides(4, ResearchCategory::shop, 200, 40);
    uninvented.push_back(SceneryItem(7));
    uninvented.push_back(SceneryItem(8));

    const auto tree = ResearchTreeGenerate(invented, uninvented);
    EXPECT_EQ(tree.nodes.size(), invented.size() + uninvented.size());
    EXPECT_TRUE(ResearchTreeMatches(tree, invented, uninvented));
    EXPECT_EQ(NodesInTab(tree, ResearchTab::scenery).size(), 2u);
    EXPECT_TRUE(NodesInTab(tree, ResearchTab::perks).empty());
}

TEST(ResearchTreeTest, OwnedItemsFormTierZero)
{
    const auto invented = Rides(2, ResearchCategory::gentle);
    const auto uninvented = Rides(5, ResearchCategory::gentle, 200, 40);
    const auto tree = ResearchTreeGenerate(invented, uninvented);
    for (const auto& node : tree.nodes)
    {
        const bool owned = std::find(invented.begin(), invented.end(), node.item) != invented.end();
        EXPECT_EQ(owned, node.tier == 0);
    }
}

TEST(ResearchTreeTest, TabWithNothingOwnedStartsWithTwoRoots)
{
    const auto uninvented = Rides(6, ResearchCategory::water);
    const auto tree = ResearchTreeGenerate({}, uninvented);
    const auto isInvented = InventedFrom({});
    size_t roots = 0;
    for (size_t i = 0; i < tree.nodes.size(); i++)
    {
        if (tree.nodes[i].tier == 0)
        {
            roots++;
            EXPECT_EQ(tree.nodes[i].parents[0], kResearchNodeNone);
            EXPECT_TRUE(ResearchTreeIsAvailable(tree, static_cast<uint16_t>(i), isInvented));
        }
    }
    EXPECT_EQ(roots, 2u);
}

TEST(ResearchTreeTest, ParentsStayInTheTabAndComeFromEarlierTiers)
{
    auto invented = Rides(2, ResearchCategory::rollercoaster);
    auto uninvented = Rides(20, ResearchCategory::rollercoaster, 200, 30);
    auto thrill = Rides(6, ResearchCategory::thrill, 300, 80);
    auto water = Rides(4, ResearchCategory::water, 400, 100);
    uninvented.insert(uninvented.end(), thrill.begin(), thrill.end());
    uninvented.insert(uninvented.end(), water.begin(), water.end());

    const auto tree = ResearchTreeGenerate(invented, uninvented);
    for (const auto& node : tree.nodes)
    {
        if (node.tier > 0)
        {
            EXPECT_NE(node.parents[0], kResearchNodeNone);
        }
        for (auto parent : node.parents)
        {
            if (parent == kResearchNodeNone)
                continue;
            const auto& parentNode = tree.nodes[parent];
            EXPECT_EQ(parentNode.tab, node.tab);   // self-sufficient trees
            EXPECT_LT(parentNode.tier, node.tier); // so there are no cycles
        }
    }
}

TEST(ResearchTreeTest, LongTabsTaperLikeADiamond)
{
    const auto invented = Rides(2, ResearchCategory::rollercoaster);
    const auto uninvented = Rides(22, ResearchCategory::rollercoaster, 200, 30);
    const auto tree = ResearchTreeGenerate(invented, uninvented);

    std::vector<int> widths;
    for (const auto& node : tree.nodes)
    {
        if (widths.size() <= node.tier)
            widths.resize(node.tier + 1, 0);
        widths[node.tier]++;
    }
    EXPECT_LE(*std::max_element(widths.begin() + 1, widths.end()), 4);
    EXPECT_EQ(widths[1], 2);
    EXPECT_LE(widths.back(), 2);
}

TEST(ResearchTreeTest, VehicleVariantHangsUnderItsRide)
{
    const auto invented = Rides(1, ResearchCategory::rollercoaster);
    std::vector<ResearchItem> uninvented = {
        RideItem(200, 40, ResearchCategory::rollercoaster),
        RideItem(201, 41, ResearchCategory::rollercoaster),
        RideItem(202, 42, ResearchCategory::rollercoaster),
        RideItem(203, 40, ResearchCategory::rollercoaster), // another vehicle for ride type 40
    };
    const auto tree = ResearchTreeGenerate(invented, uninvented);
    const auto base = ResearchTreeFind(tree, uninvented[0]);
    const auto variant = ResearchTreeFind(tree, uninvented[3]);
    ASSERT_TRUE(base && variant);
    EXPECT_EQ(tree.nodes[*variant].parents[0], static_cast<int16_t>(*base));
}

TEST(ResearchTreeTest, SeparatelyListedRidesDoNotGroupUnderTheirType)
{
    // Shops share one ride type across many different stalls: they must not all hang under the first one.
    const auto invented = std::vector<ResearchItem>{ RideItem(100, 30, ResearchCategory::shop) };
    std::vector<ResearchItem> uninvented;
    for (uint16_t i = 0; i < 6; i++)
        uninvented.push_back(RideItem(static_cast<uint16_t>(200 + i), 30, ResearchCategory::shop));

    const auto tree = ResearchTreeGenerate(invented, uninvented, [](const ResearchItem&) { return false; });
    for (const auto& node : tree.nodes)
    {
        for (auto parent : node.parents)
        {
            if (parent != kResearchNodeNone)
            {
                EXPECT_EQ(tree.nodes[parent].tier + 1, node.tier); // geometric parents: always the tier just above
            }
        }
    }
}

TEST(ResearchTreeTest, PriceRisesWithTierAndIsPaidInFourParts)
{
    for (uint8_t tier = 0; tier < 8; tier++)
    {
        EXPECT_LT(ResearchNodePrice(tier), ResearchNodePrice(tier + 1));
        money64 sum = 0;
        for (uint8_t part = 0; part < kResearchPriceParts; part++)
            sum += ResearchNodePricePart(tier, part);
        EXPECT_EQ(sum, ResearchNodePrice(tier));
    }
    EXPECT_EQ(ResearchNodePartThreshold(0), kResearchNodeDuration / 5);
    EXPECT_EQ(ResearchNodePartThreshold(3), kResearchNodeDuration * 4 / 5);
    for (uint8_t part = 0; part + 1 < kResearchPriceParts; part++)
        EXPECT_LT(ResearchNodePartThreshold(part), ResearchNodePartThreshold(part + 1));
}

TEST(ResearchTreeTest, ChildIsLockedUntilEveryParentIsOwned)
{
    const auto invented = Rides(2, ResearchCategory::rollercoaster);
    const auto uninvented = Rides(10, ResearchCategory::rollercoaster, 200, 30);
    const auto tree = ResearchTreeGenerate(invented, uninvented);

    std::vector<ResearchItem> owned = invented;
    for (size_t i = 0; i < tree.nodes.size(); i++)
    {
        const auto& node = tree.nodes[i];
        if (node.tier != 2)
            continue;
        EXPECT_EQ(ResearchTreeGetState(tree, static_cast<uint16_t>(i), InventedFrom(owned)), ResearchNodeState::locked);
        auto withParents = owned;
        for (auto parent : node.parents)
        {
            if (parent != kResearchNodeNone)
                withParents.push_back(tree.nodes[parent].item);
        }
        EXPECT_EQ(
            ResearchTreeGetState(tree, static_cast<uint16_t>(i), InventedFrom(withParents)), ResearchNodeState::available);
    }
}

TEST(ResearchTreeTest, RegenerationKeepsProgressAndChoices)
{
    const auto invented = Rides(2, ResearchCategory::transport);
    auto uninvented = Rides(6, ResearchCategory::transport, 200, 30);
    auto tree = ResearchTreeGenerate(invented, uninvented);

    const auto first = *ResearchTreeFind(tree, uninvented[0]);
    const auto second = *ResearchTreeFind(tree, uninvented[1]);
    tree.nodes[first].progress = 12345;
    tree.nodes[first].partsPaid = 1;
    tree.current = first;
    tree.queue = { second };

    // An object is added to the park: the tree is rebuilt, but nothing the player did is lost.
    uninvented.push_back(RideItem(300, 99, ResearchCategory::transport));
    EXPECT_FALSE(ResearchTreeMatches(tree, invented, uninvented));
    const auto rebuilt = ResearchTreeRegenerate(tree, invented, uninvented);
    EXPECT_TRUE(ResearchTreeMatches(rebuilt, invented, uninvented));

    const auto newFirst = *ResearchTreeFind(rebuilt, uninvented[0]);
    EXPECT_EQ(rebuilt.nodes[newFirst].progress, 12345u);
    EXPECT_EQ(rebuilt.nodes[newFirst].partsPaid, 1);
    EXPECT_EQ(rebuilt.current, newFirst);
    ASSERT_EQ(rebuilt.queue.size(), 1u);
    EXPECT_EQ(rebuilt.nodes[rebuilt.queue[0]].item, uninvented[1]);
}

TEST(ResearchTreeTest, AutoPickTakesTheShallowestNodeInAnAllowedTab)
{
    const auto invented = Rides(1, ResearchCategory::rollercoaster);
    auto uninvented = Rides(8, ResearchCategory::rollercoaster, 200, 30);
    auto shops = Rides(3, ResearchCategory::shop, 300, 80);
    uninvented.insert(uninvented.end(), shops.begin(), shops.end());
    const auto tree = ResearchTreeGenerate(invented, uninvented);
    const auto isInvented = InventedFrom(invented);

    const auto coasters = ResearchTreeAutoPick(
        tree, isInvented, [](ResearchTab tab) { return tab == ResearchTab::rollerCoasters; });
    ASSERT_TRUE(coasters.has_value());
    EXPECT_EQ(tree.nodes[*coasters].tab, ResearchTab::rollerCoasters);
    EXPECT_EQ(tree.nodes[*coasters].tier, 1);
    EXPECT_TRUE(ResearchTreeIsAvailable(tree, *coasters, isInvented));

    const auto nothing = ResearchTreeAutoPick(tree, isInvented, [](ResearchTab tab) { return tab == ResearchTab::perks; });
    EXPECT_FALSE(nothing.has_value());
}

TEST(ResearchTreeTest, PruningTheQueueDropsEverythingQueuedUnderARemovedNode)
{
    // A chain: root (owned) -> a -> b -> c, plus d, which needs only the root.
    ResearchTree tree;
    tree.nodes.resize(5);
    for (uint16_t i = 0; i < 5; i++)
        tree.nodes[i].item = RideItem(static_cast<uint16_t>(100 + i), static_cast<uint8_t>(1 + i), ResearchCategory::gentle);
    tree.nodes[1].parents[0] = 0;
    tree.nodes[2].parents[0] = 1;
    tree.nodes[3].parents[0] = 2;
    tree.nodes[4].parents[0] = 0;
    const auto isInvented = InventedFrom({ tree.nodes[0].item });

    tree.queue = { 1, 2, 4, 3 };
    ResearchTreePruneQueue(tree, isInvented);
    EXPECT_EQ(tree.queue, (std::vector<uint16_t>{ 1, 2, 4, 3 })); // all reachable: nothing changes

    std::erase(tree.queue, uint16_t{ 1 }); // unqueue a mid step
    ResearchTreePruneQueue(tree, isInvented);
    EXPECT_EQ(tree.queue, (std::vector<uint16_t>{ 4 }));

    // A node being researched counts as reached, so what is queued under it stays.
    tree.current = 1;
    tree.queue = { 2, 3 };
    ResearchTreePruneQueue(tree, isInvented);
    EXPECT_EQ(tree.queue, (std::vector<uint16_t>{ 2, 3 }));
}

TEST(ResearchTreeTest, QueuePositionIsOneBased)
{
    ResearchTree tree;
    tree.nodes.resize(5);
    tree.queue = { 3, 1, 4 };
    EXPECT_EQ(ResearchTreeQueuePosition(tree, 3), 1u);
    EXPECT_EQ(ResearchTreeQueuePosition(tree, 4), 3u);
    EXPECT_EQ(ResearchTreeQueuePosition(tree, 0), 0u);
}
