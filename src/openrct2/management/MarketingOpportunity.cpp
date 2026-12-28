/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "MarketingOpportunity.h"

#include "../Cheats.h"
#include "../Context.h"
#include "../Date.h"
#include "../GameState.h"
#include "../config/Config.h"
#include "../core/EnumUtils.hpp"
#include "../drawing/Drawing.Screen.h"
#include "../drawing/Drawing.h"
#include "../localisation/Formatter.h"
#include "../localisation/StringIds.h"
#include "../object/LargeSceneryEntry.h"
#include "../object/ObjectList.h"
#include "../object/ObjectManager.h"
#include "../object/PathAdditionEntry.h"
#include "../profiling/Profiling.h"
#include "../ride/Ride.h"
#include "../ride/RideManager.hpp"
#include "../scenario/Scenario.h"
#include "../ui/WindowManager.h"
#include "../util/Util.h"
#include "../world/Map.h"
#include "../world/Park.h"
#include "../world/Scenery.h"
#include "../world/ScenerySelection.h"
#include "../world/TileElementsView.h"
#include "../world/tile_element/LargeSceneryElement.h"
#include "../world/tile_element/PathElement.h"
#include "../world/tile_element/SmallSceneryElement.h"
#include "../world/tile_element/SurfaceElement.h"
#include "../world/tile_element/TileElement.h"
#include "../world/tile_element/TrackElement.h"
#include "../world/tile_element/WallElement.h"
#include "NewsItem.h"
#include "Research.h"
#include "ResearchTreeLayout.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

using namespace OpenRCT2;

namespace
{
    // Loaded scenery, as tile elements refer to it.
    using SceneryKey = std::pair<ObjectType, ObjectEntryIndex>;

    int16_t RideSlot(ride_type_t rideType, ObjectEntryIndex entryIndex)
    {
        const auto* object = GetContext()->GetObjectManager().GetLoadedObject(ObjectType::ride, entryIndex);
        return ResearchLayoutFindSlot(
            Research::EntryType::ride, rideType, object == nullptr ? std::string_view{} : object->GetIdentifier());
    }

    // Rides and stalls are told apart by their place in the default research trees, so every vehicle of a ride counts.
    bool IsOneOf(int16_t slot, std::span<const std::string_view> objects)
    {
        return slot >= 0 && std::any_of(objects.begin(), objects.end(), [slot](std::string_view id) {
                   return ResearchLayoutFindSlot(Research::EntryType::ride, kRideTypeNull, id) == slot;
               });
    }

    // The ride types that have a reward.
    std::set<int16_t> RewardedSlots(const MarketingOpportunityState& state)
    {
        std::set<int16_t> slots;
        for (const auto& reward : state.rewards)
        {
            if (!reward.rideType.empty())
                slots.insert(ResearchLayoutFindSlot(Research::EntryType::ride, kRideTypeNull, reward.rideType));
            else if (const auto* ride = GetRide(reward.rideId); ride != nullptr) // from a park saved before the type was
                slots.insert(RideSlot(ride->type, ride->subtype));
        }
        return slots;
    }

    std::map<std::string_view, SceneryKey> LoadedScenery()
    {
        std::map<std::string_view, SceneryKey> result;
        auto& objectManager = GetContext()->GetObjectManager();
        for (const auto type : { ObjectType::smallScenery, ObjectType::largeScenery, ObjectType::walls })
        {
            for (size_t i = 0; i < getObjectEntryGroupCount(type); i++)
            {
                if (const auto* object = objectManager.GetLoadedObject(type, i); object != nullptr)
                    result.emplace(object->GetIdentifier(), SceneryKey{ type, static_cast<ObjectEntryIndex>(i) });
            }
        }
        return result;
    }

    bool CoversTwoTiles(const LargeSceneryEntry* entry)
    {
        return entry != nullptr && entry->tiles.size() >= 2;
    }

    // The requirements of an opportunity with their objects looked up, in the order things are counted for them.
    struct RequirementTally
    {
        size_t index;
        const OpportunityRequirement* definition;
        uint8_t amount;
        std::set<SceneryKey> scenery;
        uint16_t count{};

        bool isFull() const
        {
            return count >= amount;
        }
    };

    std::vector<RequirementTally> PrepareTallies(
        const OpportunityDefinition& definition, const MarketingOpportunity& opportunity,
        const std::map<std::string_view, SceneryKey>& loaded)
    {
        std::vector<RequirementTally> tallies;
        for (size_t i = 0; i < definition.requirements.size(); i++)
        {
            const auto& requirement = definition.requirements[i];
            RequirementTally tally{ i, &requirement, opportunity.amounts[i], {}, {} };
            if (requirement.kind != OpportunityRequirementKind::stall)
            {
                for (const auto id : requirement.objects)
                {
                    if (const auto it = loaded.find(id); it != loaded.end())
                        tally.scenery.insert(it->second);
                }
            }
            tallies.push_back(std::move(tally));
        }
        std::stable_sort(tallies.begin(), tallies.end(), [](const auto& a, const auto& b) {
            return a.definition->kind < b.definition->kind;
        });
        return tallies;
    }

    // Counts a thing for the first requirement that wants it and is not full.
    template<typename TMatches>
    void Count(std::vector<RequirementTally>& tallies, TMatches&& matches)
    {
        for (auto& tally : tallies)
        {
            if (tally.isFull() || !matches(tally))
                continue;
            tally.count++;
            return;
        }
    }

    void CountScenery(std::vector<RequirementTally>& tallies, const SceneryKey& key, bool onGround, bool isTwoTiles)
    {
        Count(tallies, [&](const RequirementTally& tally) {
            switch (tally.definition->kind)
            {
                case OpportunityRequirementKind::groundPlanting:
                    return onGround && tally.scenery.contains(key);
                case OpportunityRequirementKind::large:
                    return isTwoTiles && (tally.definition->objects.empty() || tally.scenery.contains(key));
                case OpportunityRequirementKind::item:
                case OpportunityRequirementKind::tree:
                case OpportunityRequirementKind::theme:
                    return tally.scenery.contains(key);
                default:
                    return false;
            }
        });
    }

    // The tiles within the opportunity distance of some others, over their bounding box.
    struct Area
    {
        TileCoordsXY origin{};
        int32_t width{};
        int32_t height{};
        std::vector<bool> tiles;

        Area(const std::vector<TileCoordsXY>& footprint, const TileCoordsXY& mapSize)
        {
            if (footprint.empty())
                return;
            TileCoordsXY low = footprint[0], high = footprint[0];
            for (const auto& tile : footprint)
            {
                low = { std::min(low.x, tile.x), std::min(low.y, tile.y) };
                high = { std::max(high.x, tile.x), std::max(high.y, tile.y) };
            }
            origin = { std::max(low.x - kOpportunityDistance, 0), std::max(low.y - kOpportunityDistance, 0) };
            width = std::min(high.x + kOpportunityDistance, mapSize.x - 1) - origin.x + 1;
            height = std::min(high.y + kOpportunityDistance, mapSize.y - 1) - origin.y + 1;
            if (width <= 0 || height <= 0)
            {
                width = height = 0;
                return;
            }
            tiles.resize(static_cast<size_t>(width) * height);
            for (const auto& tile : footprint)
            {
                for (int32_t y = tile.y - kOpportunityDistance; y <= tile.y + kOpportunityDistance; y++)
                {
                    for (int32_t x = tile.x - kOpportunityDistance; x <= tile.x + kOpportunityDistance; x++)
                    {
                        const auto dx = x - origin.x, dy = y - origin.y;
                        if (dx >= 0 && dy >= 0 && dx < width && dy < height)
                            tiles[static_cast<size_t>(dy) * width + dx] = true;
                    }
                }
            }
        }

        template<typename TFunc>
        void forEach(TFunc&& func) const
        {
            for (int32_t y = 0; y < height; y++)
            {
                for (int32_t x = 0; x < width; x++)
                {
                    if (tiles[static_cast<size_t>(y) * width + x])
                        func(TileCoordsXY{ origin.x + x, origin.y + y });
                }
            }
        }
    };

    // The tiles each of the wanted rides stands on.
    std::map<RideId, std::vector<TileCoordsXY>> RideFootprints(const GameState_t& gameState, const std::set<RideId>& wanted)
    {
        std::map<RideId, std::vector<TileCoordsXY>> result;
        if (wanted.empty())
            return result;
        for (int32_t y = 0; y < gameState.mapSize.y; y++)
        {
            for (int32_t x = 0; x < gameState.mapSize.x; x++)
            {
                const TileCoordsXY tile{ x, y };
                for (const auto* track : TileElementsView<TrackElement>(tile))
                {
                    if (track->isGhost() || !wanted.contains(track->getRideIndex()))
                        continue;
                    auto& tiles = result[track->getRideIndex()];
                    if (tiles.empty() || tiles.back() != tile)
                        tiles.push_back(tile);
                }
            }
        }
        return result;
    }

    void CountTile(
        std::vector<RequirementTally>& tallies, const TileCoordsXY& tile,
        std::set<std::tuple<int32_t, int32_t, int32_t>>& seenLarge, std::set<RideId>& stalls)
    {
        const auto* surface = MapGetSurfaceElementAt(tile);
        for (const auto* element : TileElementsView(tile))
        {
            if (element->isGhost())
                continue;
            switch (element->getType())
            {
                case TileElementType::smallScenery:
                {
                    // On a slope, the base is that of the slope's foot, or of its raised part.
                    const bool onGround = surface != nullptr && element->baseHeight >= surface->baseHeight
                        && element->baseHeight <= surface->baseHeight + (surface->getSlope() == 0 ? 0 : 4);
                    CountScenery(
                        tallies, { ObjectType::smallScenery, element->asSmallScenery()->getEntryIndex() }, onGround, false);
                    break;
                }
                case TileElementType::wall:
                    CountScenery(tallies, { ObjectType::walls, element->asWall()->getEntryIndex() }, false, false);
                    break;
                case TileElementType::largeScenery:
                {
                    // Each tile of a large piece has its own element: count the piece once, by where its first tile is.
                    const auto* large = element->asLargeScenery();
                    const auto* entry = large->getEntry();
                    if (entry == nullptr || large->getSequenceIndex() >= entry->tiles.size())
                        break;
                    const auto& part = entry->tiles[large->getSequenceIndex()];
                    const auto offset = CoordsXY{ part.offset.x, part.offset.y }.rotate(large->getDirection());
                    const auto position = tile.toCoordsXY() - offset;
                    if (seenLarge.emplace(position.x, position.y, large->getBaseZ() - part.offset.z).second)
                        CountScenery(
                            tallies, { ObjectType::largeScenery, large->getEntryIndex() }, false, CoversTwoTiles(entry));
                    break;
                }
                case TileElementType::path:
                {
                    const auto* path = element->asPath();
                    if (!path->hasAddition() || path->additionIsGhost() || path->isBroken())
                        break;
                    const auto* addition = path->getAdditionEntry();
                    if (addition == nullptr)
                        break;
                    Count(tallies, [addition](const RequirementTally& tally) {
                        return (tally.definition->kind == OpportunityRequirementKind::bench
                                && addition->flags.has(PathAdditionFlag::isBench))
                            || (tally.definition->kind == OpportunityRequirementKind::lamp
                                && addition->flags.has(PathAdditionFlag::lamp));
                    });
                    break;
                }
                case TileElementType::track:
                {
                    const auto* ride = GetRide(element->asTrack()->getRideIndex());
                    if (ride == nullptr || ride->isRide() || ride->status != RideStatus::open
                        || !stalls.insert(ride->id).second)
                        break;
                    const auto slot = RideSlot(ride->type, ride->subtype);
                    Count(tallies, [slot](const RequirementTally& tally) {
                        return tally.definition->kind == OpportunityRequirementKind::stall
                            && IsOneOf(slot, tally.definition->objects);
                    });
                    break;
                }
                default:
                    break;
            }
        }
    }

    MarketingOpportunityProgress MeasureRide(const std::vector<RequirementTally>& prepared, const Ride& ride, const Area& area)
    {
        auto tallies = prepared;
        std::set<std::tuple<int32_t, int32_t, int32_t>> seenLarge;
        std::set<RideId> stalls;
        area.forEach([&](const TileCoordsXY& tile) { CountTile(tallies, tile, seenLarge, stalls); });

        MarketingOpportunityProgress progress{ ride.id, ride.status == RideStatus::open, false, {} };
        progress.counts.resize(tallies.size());
        for (const auto& tally : tallies)
            progress.counts[tally.index] = tally.count;
        return progress;
    }

    // Comparable between rides: how much of what an opportunity asks for is there.
    uint32_t Score(const MarketingOpportunity& opportunity, const MarketingOpportunityProgress& progress)
    {
        uint32_t score = progress.rideOpen ? 1 : 0;
        for (size_t i = 0; i < progress.counts.size(); i++)
        {
            score += std::min<uint32_t>(progress.counts[i], opportunity.amounts[i]) * 1000 / opportunity.amounts[i];
            if (progress.isMet(opportunity, i))
                score += 10;
        }
        return score;
    }

    void Notify(StringId text, const Formatter& ft)
    {
        if (Config::Get().notifications.parkMarketingCampaignFinished)
            getGameState().park.newsItems.addItemToQueue(News::ItemType::campaign, text, 0, ft);
    }

    void InvalidateWindow()
    {
        Ui::GetWindowManager()->InvalidateByClass(WindowClass::finances);
    }

    Formatter TitleFormatter(std::string_view key)
    {
        const auto* definition = MarketingOpportunityFind(key);
        Formatter ft;
        ft.Add<StringId>(STR_STRING);
        // The titles are string literals, so they end with a null.
        ft.Add<const char*>(definition == nullptr ? "" : definition->title.data());
        return ft;
    }

    // Random numbers from a copy of the game's generator: the same for every player, without disturbing the sequence the
    // rest of the game draws from.
    class OpportunityRandom
    {
        random_engine_t _engine;

    public:
        explicit OpportunityRandom(GameState_t& gameState)
            : _engine(gameState.scenarioRand)
        {
        }

        uint32_t below(size_t max)
        {
            return _engine() % static_cast<uint32_t>(max);
        }
    };

    MarketingOpportunity RollOpportunity(GameState_t& gameState, const OpportunityDefinition& definition)
    {
        MarketingOpportunity opportunity{ std::string(definition.key), {}, kOpportunityDaysOpen };
        opportunity.month = static_cast<uint8_t>(gameState.date.GetMonth());
        OpportunityRandom random(gameState);
        for (const auto& requirement : definition.requirements)
            opportunity.amounts.push_back(
                static_cast<uint8_t>(requirement.min + random.below(requirement.max - requirement.min + 1)));
        return opportunity;
    }

    std::set<std::pair<int32_t, int32_t>> _highlight;
} // namespace

bool MarketingOpportunityProgress::isMet(const MarketingOpportunity& opportunity, size_t requirement) const
{
    return !rideId.IsNull() && counts[requirement] >= opportunity.amounts[requirement];
}

bool MarketingOpportunityProgress::isComplete(const MarketingOpportunity& opportunity) const
{
    if (rideId.IsNull() || !rideOpen)
        return false;
    for (size_t i = 0; i < counts.size(); i++)
    {
        if (!isMet(opportunity, i))
            return false;
    }
    return true;
}

const OpportunityDefinition* MarketingOpportunityFind(std::string_view key)
{
    for (const auto& definition : MarketingOpportunityDefinitions())
    {
        if (definition.key == key)
            return &definition;
    }
    return nullptr;
}

static std::vector<std::vector<MarketingOpportunityProgress>> MeasureWithout(
    const GameState_t& gameState, std::span<const MarketingOpportunity> opportunities, const std::set<int16_t>& excludedRides)
{
    PROFILED_FUNCTION();

    // The rides each opportunity could be won with.
    std::vector<std::vector<const Ride*>> candidates(opportunities.size());
    std::vector<bool> isTypeRewarded(opportunities.size());
    std::set<RideId> wanted;
    for (const auto& ride : RideManager(gameState))
    {
        if (!ride.isRide())
            continue;
        const auto slot = RideSlot(ride.type, ride.subtype);
        for (size_t i = 0; i < opportunities.size(); i++)
        {
            const auto* definition = MarketingOpportunityFind(opportunities[i].key);
            if (definition != nullptr && IsOneOf(slot, definition->rides))
            {
                if (excludedRides.contains(slot))
                {
                    isTypeRewarded[i] = true;
                    continue;
                }
                candidates[i].push_back(&ride);
                wanted.insert(ride.id);
            }
        }
    }

    std::map<RideId, Area> areas;
    for (const auto& [rideId, footprint] : RideFootprints(gameState, wanted))
        areas.emplace(rideId, Area(footprint, gameState.mapSize));

    const auto loaded = LoadedScenery();
    std::vector<std::vector<MarketingOpportunityProgress>> result(opportunities.size());
    for (size_t i = 0; i < opportunities.size(); i++)
    {
        const auto* definition = MarketingOpportunityFind(opportunities[i].key);
        if (definition == nullptr)
        {
            result[i].emplace_back();
            continue;
        }

        const auto tallies = PrepareTallies(*definition, opportunities[i], loaded);
        for (const auto* ride : candidates[i])
        {
            const auto area = areas.find(ride->id);
            if (area == areas.end())
                continue; // nothing built yet
            result[i].push_back(MeasureRide(tallies, *ride, area->second));
        }
        // A complete ride always comes before one that has everything but is closed.
        std::stable_sort(result[i].begin(), result[i].end(), [&](const auto& a, const auto& b) {
            return Score(opportunities[i], a) > Score(opportunities[i], b);
        });
        if (result[i].empty())
        {
            auto& none = result[i].emplace_back();
            none.counts.resize(definition->requirements.size());
            none.rideTypeRewarded = isTypeRewarded[i];
        }
    }
    return result;
}

std::vector<std::vector<MarketingOpportunityProgress>> MarketingOpportunityMeasureRides(
    const GameState_t& gameState, std::span<const MarketingOpportunity> opportunities)
{
    return MeasureWithout(gameState, opportunities, RewardedSlots(gameState.park.marketingOpportunities));
}

std::vector<MarketingOpportunityProgress> MarketingOpportunityMeasure(
    const GameState_t& gameState, std::span<const MarketingOpportunity> opportunities)
{
    std::vector<MarketingOpportunityProgress> result;
    for (auto& rides : MarketingOpportunityMeasureRides(gameState, opportunities))
        result.push_back(std::move(rides.front()));
    return result;
}

static void OfferRandomOpportunity(GameState_t& gameState)
{
    auto& state = gameState.park.marketingOpportunities;
    std::vector<const OpportunityDefinition*> possible, fresh, seen;
    std::vector<MarketingOpportunity> rolled;
    for (const auto& definition : MarketingOpportunityDefinitions())
    {
        const auto isThis = [&definition](const auto& other) { return other.key == definition.key; };
        if (std::any_of(state.open.begin(), state.open.end(), isThis)
            || std::any_of(state.rewards.begin(), state.rewards.end(), isThis)
            || !MarketingOpportunityIsPossible(gameState, definition))
            continue;
        possible.push_back(&definition);
        rolled.push_back(RollOpportunity(gameState, definition));
    }

    // One the park already fulfils would be won without doing anything, if need be when the reward of that ride ends.
    const auto progress = MeasureWithout(gameState, rolled, {});
    for (size_t i = 0; i < possible.size(); i++)
    {
        if (progress[i].front().isComplete(rolled[i]))
            continue;
        const bool isRecent = std::find(state.history.begin(), state.history.end(), possible[i]->key) != state.history.end();
        (isRecent ? seen : fresh).push_back(possible[i]);
    }
    const auto& choices = fresh.empty() ? seen : fresh;
    if (!choices.empty())
        MarketingOpportunityOffer(gameState, *choices[OpportunityRandom(gameState).below(choices.size())]);
}

std::vector<TileCoordsXY> MarketingOpportunityArea(const GameState_t& gameState, RideId rideId)
{
    std::vector<TileCoordsXY> tiles;
    for (const auto& [id, footprint] : RideFootprints(gameState, { rideId }))
        Area(footprint, gameState.mapSize).forEach([&tiles](const TileCoordsXY& tile) { tiles.push_back(tile); });
    return tiles;
}

static bool IsPossibleWithout(
    const GameState_t& gameState, const OpportunityDefinition& definition, const std::set<int16_t>& excludedRides)
{
    // The rides and stalls the park has or can research, by their place in the research trees.
    std::set<int16_t> slots;
    for (const auto* items : { &gameState.researchItemsInvented, &gameState.researchItemsUninvented })
    {
        for (const auto& item : *items)
        {
            if (item.exists() && item.type == Research::EntryType::ride)
                slots.insert(RideSlot(item.baseRideType, item.entryIndex));
        }
    }
    const auto hasAny = [&slots](std::span<const std::string_view> objects) {
        return std::any_of(slots.begin(), slots.end(), [&](int16_t slot) { return IsOneOf(slot, objects); });
    };
    if (std::none_of(slots.begin(), slots.end(), [&](int16_t slot) {
            return !excludedRides.contains(slot) && IsOneOf(slot, definition.rides);
        }))
        return false;

    // Scenery in the park's object list is either there from the start or belongs to a set that can be researched, but a
    // scenario can forbid single pieces.
    auto loaded = LoadedScenery();
    std::erase_if(loaded, [](const auto& item) {
        const auto& [type, index] = item.second;
        const uint8_t sceneryType = type == ObjectType::smallScenery ? SCENERY_TYPE_SMALL
            : type == ObjectType::walls                              ? SCENERY_TYPE_WALL
                                                                     : SCENERY_TYPE_LARGE;
        return IsSceneryItemRestricted({ sceneryType, index });
    });
    auto& objectManager = GetContext()->GetObjectManager();
    const auto hasPathItem = [&objectManager](PathAdditionFlag flag) {
        for (size_t i = 0; i < getObjectEntryGroupCount(ObjectType::pathAdditions); i++)
        {
            auto* object = objectManager.GetLoadedObject(ObjectType::pathAdditions, i);
            if (object != nullptr && static_cast<const PathAdditionEntry*>(object->GetLegacyData())->flags.has(flag))
                return true;
        }
        return false;
    };
    return std::all_of(
        definition.requirements.begin(), definition.requirements.end(), [&](const OpportunityRequirement& requirement) {
            switch (requirement.kind)
            {
                case OpportunityRequirementKind::stall:
                    return hasAny(requirement.objects);
                case OpportunityRequirementKind::bench:
                    return hasPathItem(PathAdditionFlag::isBench);
                case OpportunityRequirementKind::lamp:
                    return hasPathItem(PathAdditionFlag::lamp);
                default:
                    break;
            }
            if (requirement.objects.empty())
            {
                return std::any_of(loaded.begin(), loaded.end(), [&objectManager](const auto& item) {
                    const auto& [type, index] = item.second;
                    return type == ObjectType::largeScenery
                        && CoversTwoTiles(
                               static_cast<const LargeSceneryEntry*>(
                                   objectManager.GetLoadedObject(type, index)->GetLegacyData()));
                });
            }
            return std::any_of(requirement.objects.begin(), requirement.objects.end(), [&loaded](std::string_view id) {
                return loaded.contains(id);
            });
        });
}

bool MarketingOpportunityIsPossible(const GameState_t& gameState, const OpportunityDefinition& definition)
{
    return IsPossibleWithout(gameState, definition, RewardedSlots(gameState.park.marketingOpportunities));
}

void MarketingOpportunityOffer(GameState_t& gameState, const OpportunityDefinition& definition)
{
    auto& state = gameState.park.marketingOpportunities;
    auto opportunity = RollOpportunity(gameState, definition);
    if (state.nextSource >= kOpportunitySources)
        state.nextSource = static_cast<uint8_t>(OpportunityRandom(gameState).below(kOpportunitySources));
    opportunity.source = state.nextSource;
    state.nextSource = (state.nextSource + 1) % kOpportunitySources;

    std::erase_if(state.open, [&definition](const MarketingOpportunity& other) { return other.key == definition.key; });
    if (state.open.size() >= kOpportunityMaxOpen)
        state.open.erase(state.open.begin());
    state.open.push_back(std::move(opportunity));

    std::erase(state.history, definition.key);
    state.history.emplace_back(definition.key);
    if (state.history.size() > kOpportunityHistorySize)
        state.history.erase(state.history.begin());

    Notify(STR_NEWS_OPPORTUNITY_OFFERED, TitleFormatter(definition.key));
    InvalidateWindow();
}

// The tickets cost more while guests find the ride worth more, or the reward would only be for who thinks of it.
static void RaiseTicketPrice(const Park::ParkData& park, MarketingOpportunityReward& reward, Ride& ride)
{
    if (!ride.isRide() || ride.price[0] <= 0 || !Park::RidePricesUnlocked(park))
        return;
    const auto raised = std::min<money64>((ride.price[0] * kOpportunityRideWorthPercent + 50) / 100, kRideMaxPrice);
    if (raised <= ride.price[0])
        return;
    reward.priceBefore = ride.price[0];
    reward.priceRaised = raised;
    ride.price[0] = raised;
    Ui::GetWindowManager()->InvalidateByNumber(WindowClass::ride, ride.id.ToUnderlying());
}

// Back to what it was. If the player has changed the price meanwhile, by as much as it went up, but not below that.
static bool LowerTicketPrice(const MarketingOpportunityReward& reward)
{
    auto* ride = GetRide(reward.rideId);
    if (ride == nullptr || reward.priceRaised == 0 || ride->price[0] <= reward.priceBefore)
        return false;
    ride->price[0] = ride->price[0] == reward.priceRaised
        ? reward.priceBefore
        : std::max(reward.priceBefore, ride->price[0] * 100 / kOpportunityRideWorthPercent);
    Ui::GetWindowManager()->InvalidateByNumber(WindowClass::ride, ride->id.ToUnderlying());
    return true;
}

static void NotifyEnded(const MarketingOpportunityReward& reward, bool isPriceLowered)
{
    auto ft = TitleFormatter(reward.key);
    if (const auto* ride = GetRide(reward.rideId); isPriceLowered && ride != nullptr)
    {
        ride->formatNameTo(ft);
        ft.Add<money64>(ride->price[0]);
        Notify(STR_NEWS_OPPORTUNITY_ENDED_PRICE, ft);
        return;
    }
    Notify(STR_NEWS_OPPORTUNITY_ENDED, ft);
}

void MarketingOpportunityFulfil(GameState_t& gameState, size_t index, RideId rideId)
{
    auto& state = gameState.park.marketingOpportunities;
    const bool hasMoney = !(gameState.park.flags.has(ParkFlag::noMoney));
    const auto& opportunity = state.open[index];
    MarketingOpportunityReward reward{ opportunity.key, rideId, kOpportunityDaysGuests };
    reward.incomeDaysLeft = hasMoney ? kOpportunityDaysIncome : 0;
    reward.source = opportunity.source;
    reward.month = opportunity.month;
    state.open.erase(state.open.begin() + index);

    auto ft = TitleFormatter(reward.key);
    if (auto* ride = GetRide(rideId); ride != nullptr)
    {
        ride->formatNameTo(ft);
        if (hasMoney)
            RaiseTicketPrice(gameState.park, reward, *ride);
        ft.Add<money64>(ride->price[0]);
        const auto slot = RideSlot(ride->type, ride->subtype);
        if (const auto* definition = MarketingOpportunityFind(reward.key); definition != nullptr)
        {
            for (const auto id : definition->rides)
            {
                if (ResearchLayoutFindSlot(Research::EntryType::ride, kRideTypeNull, id) == slot)
                    reward.rideType = id;
            }
        }
    }
    Notify(reward.priceRaised != 0 ? STR_NEWS_OPPORTUNITY_FULFILLED_PRICE : STR_NEWS_OPPORTUNITY_FULFILLED, ft);
    state.rewards.push_back(std::move(reward));
    InvalidateWindow();
}

void MarketingOpportunityDayUpdate(GameState_t& gameState)
{
    PROFILED_FUNCTION();

    auto& state = gameState.park.marketingOpportunities;

    // The cheat that kept campaigns running keeps the rewards running.
    if (!gameState.cheats.neverendingMarketing)
    {
        const auto bringsGuests = MarketingOpportunityBringsGuests(state);
        for (size_t i = 0; i < state.rewards.size(); i++)
        {
            auto& reward = state.rewards[i];
            if (bringsGuests[i])
                reward.guestDaysLeft--;
            const bool hadIncome = reward.incomeDaysLeft > 0;
            if (hadIncome)
                reward.incomeDaysLeft--;
            if (reward.incomeDaysLeft == 0 && (hadIncome || reward.guestDaysLeft == 0))
                NotifyEnded(reward, hadIncome && LowerTicketPrice(reward));
        }
        std::erase_if(
            state.rewards, [](const auto& reward) { return reward.guestDaysLeft == 0 && reward.incomeDaysLeft == 0; });
    }

    // The oldest first, and counted again after each: a win rules out other rides of its type.
    const auto winNext = [&gameState, &state] {
        const auto progress = MarketingOpportunityMeasure(gameState, state.open);
        for (size_t i = 0; i < state.open.size(); i++)
        {
            if (progress[i].isComplete(state.open[i]))
            {
                MarketingOpportunityFulfil(gameState, i, progress[i].rideId);
                return true;
            }
        }
        return false;
    };
    while (winNext())
    {
    }

    std::erase_if(state.open, [](MarketingOpportunity& opportunity) { return --opportunity.daysLeft == 0; });

    const auto& date = gameState.date;
    if (date.GetMonth() % kOpportunityOfferMonths == 0 && date.GetDay() == kOpportunityOfferDay
        && state.open.size() < kOpportunityMaxOpen)
        OfferRandomOpportunity(gameState);
    InvalidateWindow();
}

int32_t MarketingOpportunityDaysUntilOffer(const GameState_t& gameState)
{
    int32_t month = gameState.date.GetMonth(), day = gameState.date.GetDay(), days = 0;
    do
    {
        days++;
        if (++day >= Date::GetDaysInMonth(month))
        {
            day = 0;
            month = (month + 1) % MONTH_COUNT;
        }
    } while (month % kOpportunityOfferMonths != 0 || day != kOpportunityOfferDay);
    return days;
}

std::vector<bool> MarketingOpportunityBringsGuests(const MarketingOpportunityState& state)
{
    std::vector<bool> result;
    size_t count = 0;
    for (const auto& reward : state.rewards)
        result.push_back(reward.guestDaysLeft > 0 && ++count <= kOpportunityMaxGuestRewards);
    return result;
}

uint32_t MarketingOpportunityApplyGuestBoost(const Park::ParkData& park, uint32_t probability)
{
    for (const bool bringsGuests : MarketingOpportunityBringsGuests(park.marketingOpportunities))
    {
        if (bringsGuests)
            probability += probability / 4;
    }
    return probability;
}

money64 MarketingOpportunityRideWorth(const Ride& ride)
{
    if (ride.value == kRideValueUndefined)
        return ride.value;
    const auto& rewards = getGameState().park.marketingOpportunities.rewards;
    const bool isRewarded = std::any_of(rewards.begin(), rewards.end(), [&ride](const auto& reward) {
        return reward.rideId == ride.id && reward.incomeDaysLeft > 0;
    });
    return isRewarded ? ride.value * kOpportunityRideWorthPercent / 100 : ride.value;
}

void MarketingOpportunityRideDemolished(Park::ParkData& park, RideId rideId)
{
    for (auto& reward : park.marketingOpportunities.rewards)
    {
        if (reward.rideId == rideId)
            reward.rideId = RideId::GetNull();
    }
}

void MarketingOpportunityValidate(MarketingOpportunityState& state)
{
    std::erase_if(state.open, [](const MarketingOpportunity& opportunity) {
        const auto* definition = MarketingOpportunityFind(opportunity.key);
        return definition == nullptr || opportunity.amounts.size() != definition->requirements.size()
            || opportunity.daysLeft == 0
            || std::find(opportunity.amounts.begin(), opportunity.amounts.end(), 0) != opportunity.amounts.end();
    });
    std::erase_if(state.rewards, [](const MarketingOpportunityReward& reward) {
        return MarketingOpportunityFind(reward.key) == nullptr || (reward.guestDaysLeft == 0 && reward.incomeDaysLeft == 0);
    });

    // The times may have been longer when the park was saved. Left as they are, old offers would keep new ones out.
    for (auto& opportunity : state.open)
        opportunity.daysLeft = std::min(opportunity.daysLeft, kOpportunityDaysOpen);
    for (auto& reward : state.rewards)
    {
        reward.guestDaysLeft = std::min(reward.guestDaysLeft, kOpportunityDaysGuests);
        reward.incomeDaysLeft = std::min(reward.incomeDaysLeft, kOpportunityDaysIncome);
    }
}

void MarketingOpportunitySetHighlight(std::vector<TileCoordsXY>&& tiles)
{
    std::set<std::pair<int32_t, int32_t>> highlight;
    for (const auto& tile : tiles)
        highlight.emplace(tile.x, tile.y);
    if (highlight == _highlight)
        return;
    _highlight = std::move(highlight);
    Drawing::GfxInvalidateScreen();
}

bool MarketingOpportunityIsHighlighted(const CoordsXY& pos)
{
    if (_highlight.empty())
        return false;
    const TileCoordsXY tile{ pos };
    return _highlight.contains({ tile.x, tile.y });
}
