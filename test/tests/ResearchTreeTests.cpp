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
#include <openrct2/management/ResearchTreeLayout.h>
#include <openrct2/ride/Ride.h>
#include <openrct2/ride/RideData.h>
#include <set>

using namespace OpenRCT2;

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

    // An item of a ride type, with the type's own place in the default layout.
    ResearchItem Of(ride_type_t rideType, uint16_t entry = 0)
    {
        return RideItem(entry + 1000, static_cast<uint8_t>(rideType), ResearchCategory::transport);
    }

    int16_t SlotOf(const ResearchItem& item)
    {
        if (item.type == EntryType::scenery)
            return item.entryIndex == 0 ? kResearchSlotAlwaysOwned : kResearchSlotNone;
        return ResearchLayoutFindSlot(item.type, item.baseRideType, {});
    }

    // One item for every slot that has a ride type.
    std::vector<ResearchItem> OneOfEach()
    {
        std::vector<ResearchItem> items;
        for (const auto& slot : ResearchLayoutSlots())
        {
            if (slot.rideTypes[0] != kRideTypeNull)
                items.push_back(Of(slot.rideTypes[0]));
        }
        return items;
    }

    ResearchIsInventedFunc InventedFrom(const std::vector<ResearchItem>& invented)
    {
        return [invented](const ResearchItem& item) {
            return std::find(invented.begin(), invented.end(), item) != invented.end();
        };
    }
} // namespace

TEST(ResearchTreeTest, TabsFollowCategories)
{
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::transport), ResearchTab::transport);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::rollercoaster), ResearchTab::rollerCoasters);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::gentle), ResearchTab::gentle);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::thrill), ResearchTab::thrill);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::water), ResearchTab::water);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::shop), ResearchTab::shops);
    EXPECT_EQ(ResearchTabFromCategory(ResearchCategory::sceneryGroup), ResearchTab::scenery);
}

TEST(ResearchTreeTest, LayoutIsSound)
{
    const auto slots = ResearchLayoutSlots();
    ASSERT_GT(slots.size(), 100u);
    std::set<std::string_view> objects;
    std::set<ride_type_t> types;
    for (size_t i = 0; i < slots.size(); i++)
    {
        const auto& slot = slots[i];
        EXPECT_LT(slot.group, kResearchMaxGroups);
        EXPECT_FALSE(slot.objects[0].empty());
        for (auto object : slot.objects)
        {
            if (!object.empty())
            {
                EXPECT_TRUE(objects.insert(object).second) << object;
            }
        }
        for (auto type : slot.rideTypes)
        {
            if (type != kRideTypeNull)
            {
                EXPECT_TRUE(types.insert(type).second) << type;
            }
        }
        for (auto parent : slot.parents)
        {
            if (parent == kResearchNodeNone)
                continue;
            ASSERT_LT(static_cast<size_t>(parent), slots.size());
            EXPECT_EQ(slots[parent].tab, slot.tab);
            EXPECT_EQ(slots[parent].group, slot.group);
            EXPECT_LT(slots[parent].tier, slot.tier);
        }
        for (size_t j = 0; j < i; j++)
        {
            if (slots[j].tab == slot.tab && slots[j].group == slot.group && slots[j].tier == slot.tier)
            {
                EXPECT_GE(std::abs(slots[j].column - slot.column), 2) << i << " and " << j;
            }
        }
    }
    EXPECT_EQ(ResearchLayoutGroupCount(ResearchTab::rollerCoasters), 6);
    EXPECT_EQ(ResearchLayoutGroupCount(ResearchTab::shops), 7);
    EXPECT_EQ(ResearchLayoutGroupCount(ResearchTab::scenery), 5);
    EXPECT_EQ(ResearchLayoutGroupCount(ResearchTab::gentle), 1);
}

TEST(ResearchTreeTest, SlotsAreFoundByObjectThenByRideType)
{
    const auto slotOf = [](ride_type_t type, std::string_view id) { return ResearchLayoutFindSlot(EntryType::ride, type, id); };
    // Every food stall has the same ride type: only the object tells them apart.
    EXPECT_NE(slotOf(RIDE_TYPE_FOOD_STALL, "rct2.ride.pizzs"), slotOf(RIDE_TYPE_FOOD_STALL, "rct2.ride.hotds"));
    // A custom stall or coaster goes with its type.
    EXPECT_GE(slotOf(RIDE_TYPE_FOOD_STALL, "custom.ride.kebab"), 0);
    EXPECT_EQ(slotOf(RIDE_TYPE_TWISTER_ROLLER_COASTER, "custom"), slotOf(RIDE_TYPE_TWISTER_ROLLER_COASTER, "rct2.ride.bmsd"));
    EXPECT_EQ(ResearchLayoutFindSlot(EntryType::scenery, kRideTypeNull, "rct2.scenery_group.scgtrees"), kResearchSlotAlwaysOwned);
    EXPECT_EQ(ResearchLayoutFindSlot(EntryType::scenery, kRideTypeNull, "custom.scenery_group.x"), kResearchSlotNone);
}

TEST(ResearchTreeTest, EveryRideTypeThatCanBeResearchedHasASlot)
{
    for (ride_type_t type = 0; type < RIDE_TYPE_COUNT; type++)
    {
        const auto& descriptor = GetRideTypeDescriptor(type);
        if (descriptor.Category == RideCategory::none || !RideTypeIsValid(type))
            continue;
        const auto slot = ResearchLayoutFindSlot(EntryType::ride, type, {});
        ASSERT_GE(slot, 0) << descriptor.Name;
        EXPECT_EQ(ResearchLayoutSlots()[slot].tab, ResearchTabFromCategory(descriptor.GetResearchCategory())) << descriptor.Name;
    }
}

TEST(ResearchTreeTest, GenerationPutsItemsOnTheirSlots)
{
    const std::vector<ResearchItem> invented = { Of(RIDE_TYPE_MONORAIL), SceneryItem(0) };
    const std::vector<ResearchItem> uninvented = { Of(RIDE_TYPE_LIFT), Of(RIDE_TYPE_MAZE), SceneryItem(5) };
    const auto a = ResearchTreeGenerate(invented, uninvented, SlotOf);
    const auto b = ResearchTreeGenerate(invented, uninvented, SlotOf);
    ASSERT_EQ(a.nodes.size(), ResearchLayoutSlots().size() + 1); // the custom scenery set stands on its own
    EXPECT_FALSE(ResearchTreeFind(a, SceneryItem(0)).has_value()); // always owned: not in the trees
    EXPECT_TRUE(ResearchTreeMatches(a, invented, uninvented, SlotOf));

    const auto maze = *ResearchTreeFind(a, Of(RIDE_TYPE_MAZE));
    EXPECT_EQ(a.nodes[maze].tier, ResearchLayoutSlots()[a.nodes[maze].slot].tier);
    for (size_t i = 0; i < a.nodes.size(); i++)
    {
        EXPECT_EQ(a.nodes[i].item, b.nodes[i].item);
        EXPECT_EQ(a.nodes[i].tier, b.nodes[i].tier);
        EXPECT_EQ(a.nodes[i].column, b.nodes[i].column);
        EXPECT_EQ(a.nodes[i].parents, b.nodes[i].parents);
    }
}

TEST(ResearchTreeTest, ExtraVehiclesHangUnderTheirRideWithoutOverlaps)
{
    // Up to seven vehicles of every single ride type at once.
    for (uint16_t vehicles : { 2, 3, 4, 7 })
    {
        std::vector<ResearchItem> items;
        for (uint16_t i = 0; i < vehicles; i++)
        {
            for (auto item : OneOfEach())
            {
                item.entryIndex += i;
                items.push_back(item);
            }
        }
        const auto tree = ResearchTreeGenerate({}, items, SlotOf);
        ASSERT_EQ(tree.nodes.size(), ResearchLayoutSlots().size() + (vehicles - 1) * OneOfEach().size());
        for (size_t i = 0; i < tree.nodes.size(); i++)
        {
            const auto& node = tree.nodes[i];
            if (i >= ResearchLayoutSlots().size())
            {
                ASSERT_NE(node.parents[0], kResearchNodeNone);
                EXPECT_EQ(tree.nodes[node.parents[0]].slot, node.slot);
                EXPECT_EQ(tree.nodes[node.parents[0]].tier + 1, node.tier);
            }
            for (size_t j = 0; j < i; j++)
            {
                const auto& other = tree.nodes[j];
                if (other.tab == node.tab && other.group == node.group && other.tier == node.tier)
                {
                    ASSERT_GE(std::abs(other.column - node.column), 2) << vehicles << ": " << i << " and " << j;
                }
            }
        }
    }
}

TEST(ResearchTreeTest, AbsentRidesPassTheirRequirementsOn)
{
    // Corkscrew needs Looping, Hypercoaster needs Corkscrew.
    const auto looping = Of(RIDE_TYPE_LOOPING_ROLLER_COASTER);
    const auto corkscrew = Of(RIDE_TYPE_CORKSCREW_ROLLER_COASTER);
    const auto hyper = Of(RIDE_TYPE_HYPERCOASTER);
    const auto find = [](const ResearchTree& tree, const ResearchItem& item) { return *ResearchTreeFind(tree, item); };

    const auto all = ResearchTreeGenerate({}, { looping, corkscrew, hyper }, SlotOf);
    EXPECT_EQ(ResearchTreeGetState(all, find(all, hyper), InventedFrom({ looping })), ResearchNodeState::locked);
    EXPECT_EQ(ResearchTreeGetState(all, find(all, hyper), InventedFrom({ corkscrew })), ResearchNodeState::available);

    // Without the Corkscrew, the Hypercoaster needs the Looping coaster instead.
    const auto gap = ResearchTreeGenerate({}, { looping, hyper }, SlotOf);
    const auto missing = static_cast<uint16_t>(gap.nodes[find(gap, hyper)].parents[0]);
    EXPECT_EQ(ResearchTreeGetState(gap, missing, InventedFrom({})), ResearchNodeState::absent);
    EXPECT_FALSE(ResearchTreeIsAvailable(gap, missing, InventedFrom({ looping })));
    EXPECT_EQ(ResearchTreeRequirements(gap, find(gap, hyper)), (std::vector<uint16_t>{ find(gap, looping) }));
    EXPECT_EQ(ResearchTreeGetState(gap, find(gap, hyper), InventedFrom({})), ResearchNodeState::locked);
    EXPECT_EQ(ResearchTreeGetState(gap, find(gap, hyper), InventedFrom({ looping })), ResearchNodeState::available);

    // On its own it needs nothing.
    const auto alone = ResearchTreeGenerate({}, { hyper }, SlotOf);
    EXPECT_EQ(ResearchTreeGetState(alone, find(alone, hyper), InventedFrom({})), ResearchNodeState::available);
}

TEST(ResearchTreeTest, EveryParkCanBeFinished)
{
    // Whatever rides a park has, researching what is available always ends with everything owned.
    const auto every = OneOfEach();
    for (uint32_t seed = 0; seed < 50; seed++)
    {
        std::vector<ResearchItem> items;
        for (size_t i = 0; i < every.size(); i++)
        {
            if (((i + 1) * 2654435761u * (seed + 1) >> 13) % 4 <= seed % 4)
                items.push_back(every[i]);
        }
        const auto tree = ResearchTreeGenerate({}, items, SlotOf);
        std::vector<ResearchItem> owned;
        while (const auto next = ResearchTreeAutoPick(tree, InventedFrom(owned), [](ResearchTab) { return true; }))
            owned.push_back(tree.nodes[*next].item);
        EXPECT_EQ(owned.size(), items.size()) << seed;
    }
}

TEST(ResearchTreeTest, RegenerationKeepsProgressAndChoices)
{
    const std::vector<ResearchItem> invented = { Of(RIDE_TYPE_MONORAIL) };
    std::vector<ResearchItem> uninvented = { Of(RIDE_TYPE_LIFT), Of(RIDE_TYPE_CHAIRLIFT) };
    // A tree from before the default layout: other indices, no layout version.
    ResearchTree old;
    for (const auto& item : { uninvented[1], invented[0], uninvented[0] })
        old.nodes.emplace_back().item = item;
    old.nodes[2].progress = 12345;
    old.nodes[2].partsPaid = 1;
    old.current = 2;
    old.queue = { 0 };
    EXPECT_FALSE(ResearchTreeMatches(old, invented, uninvented, SlotOf));

    uninvented.push_back(Of(RIDE_TYPE_MAZE)); // and a ride is added to the park
    const auto rebuilt = ResearchTreeRegenerate(old, invented, uninvented, SlotOf);
    EXPECT_TRUE(ResearchTreeMatches(rebuilt, invented, uninvented, SlotOf));

    const auto lift = *ResearchTreeFind(rebuilt, uninvented[0]);
    EXPECT_EQ(rebuilt.nodes[lift].progress, 12345u);
    EXPECT_EQ(rebuilt.nodes[lift].partsPaid, 1);
    EXPECT_EQ(rebuilt.current, lift);
    ASSERT_EQ(rebuilt.queue.size(), 1u);
    EXPECT_EQ(rebuilt.nodes[rebuilt.queue[0]].item, uninvented[1]);
}

TEST(ResearchTreeTest, AutoPickTakesTheShallowestNodeInAnAllowedTab)
{
    const std::vector<ResearchItem> uninvented = { Of(RIDE_TYPE_MONORAIL), Of(RIDE_TYPE_LIFT), Of(RIDE_TYPE_MERRY_GO_ROUND) };
    const auto tree = ResearchTreeGenerate({}, uninvented, SlotOf);
    const auto isInvented = InventedFrom({});
    const auto pick = ResearchTreeAutoPick(tree, isInvented, [](ResearchTab tab) { return tab == ResearchTab::transport; });
    ASSERT_TRUE(pick.has_value());
    EXPECT_EQ(tree.nodes[*pick].item, uninvented[1]); // Lift is in tier 0, Monorail in tier 1
    EXPECT_FALSE(ResearchTreeAutoPick(tree, isInvented, [](ResearchTab tab) { return tab == ResearchTab::perks; }).has_value());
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
