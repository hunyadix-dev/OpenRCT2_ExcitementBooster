/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "RideStats.h"

#include "../core/UnitConversion.h"
#include "../localisation/Formatting.h"
#include "../localisation/StringIds.h"
#include "Ride.h"
#include "RidePricing.h"

#include <algorithm>
#include <map>

namespace OpenRCT2
{
    using Type = RatingsModifierType;
    using Change = std::array<int32_t, 3>;

    static bool isNothing(const Change& change)
    {
        return change == Change{};
    }

    static void addTo(Change& sum, const Change& change)
    {
        for (size_t i = 0; i < sum.size(); i++)
            sum[i] += change[i];
    }

    static bool isRequirement(Type type)
    {
        return type >= Type::requirementLength && type <= Type::requirementSplashdown;
    }

    // These give the ride its ratings, rather than adding to them.
    static bool setsBase(Type type)
    {
        return type == Type::bonusMotionSimulatorMode || type == Type::bonus3DCinemaMode || type == Type::bonusTopSpinMode;
    }

    static bool isDroppedByInversions(Type type)
    {
        return type == Type::requirementDropHeight || type == Type::requirementNumDrops || type == Type::requirementNegativeGs;
    }

    static std::string formatHeight(int32_t dropHeight)
    {
        return FormatStringID(STR_RIDE_STATS_LENGTH, dropHeight * 3 / 4);
    }

    static std::string formatGs(int32_t gs)
    {
        return FormatStringID(STR_RIDE_STATS_GS, gs);
    }

    static std::string formatNumber(int32_t number)
    {
        return FormatStringID(STR_RIDE_STATS_NUMBER, number);
    }

    static std::string formatNeeded(Type type, int32_t threshold)
    {
        switch (type)
        {
            case Type::requirementLength:
                return FormatStringID(STR_RIDE_STATS_LENGTH, ToHumanReadableRideLength(threshold));
            case Type::requirementDropHeight:
                return formatHeight(threshold);
            case Type::requirementMaxSpeed:
                return FormatStringID(STR_RIDE_STATS_SPEED, ToHumanReadableSpeed(threshold));
            case Type::requirementNegativeGs:
                return FormatStringID(STR_RIDE_STATS_GS_OR_LOWER, threshold - 1);
            case Type::requirementLateralGs:
                return formatGs(threshold);
            case Type::requirementUnsheltered:
                return FormatStringID(STR_RIDE_STATS_LESS_THAN_EIGHTHS, threshold);
            case Type::requirementStations:
                return formatNumber(threshold + 1);
            case Type::requirementSplashdown:
                return FormatStringID(STR_RIDE_STATS_YES);
            default:
                return formatNumber(threshold);
        }
    }

    static StringId getLabel(Type type)
    {
        switch (type)
        {
            case Type::bonusLength:
                return STR_RIDE_STATS_RIDE_LENGTH;
            case Type::bonusSynchronisation:
                return STR_RIDE_STATS_SYNCHRONISED;
            case Type::bonusTrainLength:
                return STR_RIDE_STATS_TRAIN_LENGTH;
            case Type::bonusMaxSpeed:
                return STR_RIDE_STATS_MAX_SPEED;
            case Type::bonusAverageSpeed:
                return STR_RIDE_STATS_AVERAGE_SPEED;
            case Type::bonusDuration:
                return STR_RIDE_STATS_RIDE_TIME;
            case Type::bonusGForces:
                return STR_RIDE_STATS_POSITIVE_GS;
            case Type::bonusTurns:
                return STR_RIDE_STATS_TURNS;
            case Type::bonusDrops:
                return STR_RIDE_STATS_DROPS;
            case Type::bonusSheltered:
                return STR_RIDE_STATS_COVERED;
            case Type::bonusProximity:
                return STR_RIDE_STATS_PROXIMITY;
            case Type::bonusScenery:
                return STR_RIDE_STATS_SCENERY;
            case Type::bonusRotations:
                return STR_RIDE_STATS_ROTATIONS;
            case Type::bonusOperationOption:
                return STR_RIDE_STATS_SETTING;
            case Type::bonusReversedTrains:
                return STR_RIDE_STATS_REVERSED_TRAINS;
            case Type::bonusGoKartRace:
                return STR_RIDE_STATS_RACE;
            case Type::bonusTowerRide:
            case Type::bonusRotoDrop:
            case Type::bonusLaunchedFreefallSpecial:
                return STR_RIDE_STATS_TOWER_HEIGHT;
            case Type::bonusMazeSize:
                return STR_RIDE_STATS_MAZE_SIZE;
            case Type::bonusBoatHireNoCircuit:
                return STR_RIDE_STATS_NO_ROUTE;
            case Type::bonusSlideUnlimitedRides:
                return STR_RIDE_STATS_UNLIMITED_RIDES;
            case Type::bonusReversals:
                return STR_RIDE_STATS_REVERSALS;
            case Type::bonusHoles:
                return STR_RIDE_STATS_HOLES;
            case Type::bonusNumTrains:
                return STR_RIDE_STATS_NUMBER_OF_CARS;
            case Type::bonusDownwardLaunch:
                return STR_RIDE_STATS_DOWNWARD_LAUNCH;
            case Type::requirementInversions:
                return STR_RIDE_STATS_INVERSIONS;
            case Type::requirementStations:
                return STR_RIDE_STATS_STATIONS;
            case Type::requirementSplashdown:
                return STR_RIDE_STATS_SPLASHDOWN;
            case Type::penaltyLateralGs:
                return STR_RIDE_STATS_TOO_LATERAL;
            default:
                return kStringIdNone;
        }
    }

    // What the operating option of a ride is depends on its mode.
    static StringId getSettingLabel(const Ride& ride)
    {
        switch (ride.mode)
        {
            case RideMode::dodgems:
                return STR_RIDE_STATS_TIME_LIMIT;
            case RideMode::swing:
                return STR_RIDE_STATS_SWINGS;
            case RideMode::rotation:
            case RideMode::forwardRotation:
            case RideMode::backwardRotation:
                return STR_RIDE_STATS_ROTATIONS;
            default:
                return STR_RIDE_STATS_SETTING;
        }
    }

    static std::string formatResult(Type type, const Ride& ride, const RideRatingsBreakdown* breakdown)
    {
        const auto& rtd = ride.getRideTypeDescriptor();
        switch (type)
        {
            case Type::bonusLength:
            case Type::bonusTowerRide:
            case Type::bonusRotoDrop:
            case Type::bonusLaunchedFreefallSpecial:
                return FormatStringID(STR_RIDE_STATS_LENGTH, ToHumanReadableRideLength(ride.getTotalLength()));
            case Type::bonusTrainLength:
                return FormatStringID(
                    ride.numCarsPerTrain == 1 ? STR_RIDE_STATS_CAR : STR_RIDE_STATS_CARS,
                    static_cast<int32_t>(ride.numCarsPerTrain));
            case Type::bonusMaxSpeed:
                return FormatStringID(STR_RIDE_STATS_SPEED, ToHumanReadableSpeed(ride.maxSpeed));
            case Type::bonusAverageSpeed:
                return FormatStringID(STR_RIDE_STATS_SPEED, ToHumanReadableSpeed(ride.averageSpeed));
            case Type::bonusDuration:
                return FormatStringID(STR_RIDE_STATS_TIME, ride.getTotalTime());
            case Type::bonusGForces:
                return formatGs(ride.maxPositiveVerticalG);
            case Type::bonusDrops:
                return formatNumber(ride.numDrops);
            case Type::bonusRotations:
                return formatNumber(ride.rotations);
            case Type::bonusOperationOption:
                if (ride.mode == RideMode::dodgems)
                    return FormatStringID(STR_RIDE_STATS_TIME, static_cast<int32_t>(ride.operationOption));
                return formatNumber(ride.operationOption * rtd.OperatingSettings.OperatingSettingMultiplier);
            case Type::bonusMazeSize:
                return formatNumber(ride.mazeTiles);
            case Type::bonusHoles:
                return formatNumber(ride.numHoles);
            case Type::bonusNumTrains:
                return formatNumber(ride.numTrains);
            case Type::requirementInversions:
                return formatNumber(ride.numInversions);
            case Type::requirementStations:
                return formatNumber(ride.numStations);
            case Type::bonusScenery:
                if (breakdown != nullptr)
                    return FormatStringID(STR_RIDE_STATS_ITEMS, breakdown->sceneryItems, kRideMaxSceneryItems);
                return {};
            case Type::bonusReversals:
                return breakdown != nullptr ? formatNumber(breakdown->reversals) : std::string{};
            default:
                return {};
        }
    }

    // The line a requirement stands on; it may be one that adds nothing itself.
    static Type getLineOf(Type requirement)
    {
        switch (requirement)
        {
            case Type::requirementLength:
                return Type::bonusLength;
            case Type::requirementDropHeight:
            case Type::requirementNumDrops:
                return Type::bonusDrops;
            case Type::requirementMaxSpeed:
                return Type::bonusMaxSpeed;
            case Type::requirementNegativeGs:
            case Type::requirementLateralGs:
                return Type::bonusGForces;
            case Type::requirementUnsheltered:
                return Type::bonusSheltered;
            case Type::requirementReversals:
                return Type::bonusReversals;
            case Type::requirementHoles:
                return Type::bonusHoles;
            default:
                return requirement;
        }
    }

    namespace
    {
        class StatsBuilder
        {
            const Ride& _ride;
            const RideRatingsBreakdown* _breakdown;
            std::map<Type, RideStatsLine> _needs;
            RideStats _stats;

        public:
            StatsBuilder(const Ride& ride)
                : _ride(ride)
                , _breakdown(RideHasRatings(ride) ? ride.ratingsBreakdown.get() : nullptr)
            {
            }

            RideStats build()
            {
                const auto& rtd = _ride.getRideTypeDescriptor();
                _stats.hasRatings = RideHasRatings(_ride);
                collectNeeds(rtd.RatingsData);
                if (_breakdown != nullptr)
                    addBase();
                addLines(rtd.RatingsData);
                if (_breakdown != nullptr)
                    addChanges();
                if (_stats.hasRatings)
                    addPrice();
                return std::move(_stats);
            }

        private:
            void collectNeeds(const RideRatingsDescriptor& data)
            {
                for (size_t i = 0; i < std::size(data.Modifiers); i++)
                {
                    const auto& modifier = data.Modifiers[i];
                    if (!isRequirement(modifier.type))
                        continue;
                    auto& line = _needs[modifier.type];
                    line.needed = formatNeeded(modifier.type, modifier.threshold);
                    line.need = RideNeed::unknown;
                    _stats.needs++;
                    if (_breakdown == nullptr)
                        continue;
                    if (data.RelaxRequirementsIfInversions && _ride.numInversions != 0 && isDroppedByInversions(modifier.type))
                    {
                        line.need = RideNeed::notNeeded;
                        line.needed = FormatStringID(STR_RIDE_STATS_NOT_NEEDED);
                        _stats.needs--;
                        continue;
                    }
                    const auto isThis = [&modifier](const auto& step) { return step.type == modifier.type; };
                    const auto step = std::find_if(_breakdown->steps.begin(), _breakdown->steps.end(), isThis);
                    const bool missed = step != _breakdown->steps.end() && !isNothing(step->change);
                    line.need = missed ? RideNeed::missed : RideNeed::met;
                    if (missed)
                    {
                        _stats.needsMissed++;
                        for (size_t j = 0; j < step->change.size(); j++)
                            _stats.missedAmounts[j] += step->change[j];
                    }
                }
            }

            void addBase()
            {
                RideStatsLine line;
                line.isBase = true;
                auto base = _breakdown->base;
                for (const auto& step : _breakdown->steps)
                {
                    if (setsBase(step.type))
                        addTo(base, step.change);
                }
                std::copy(base.begin(), base.end(), line.amounts.begin());
                _stats.lines.push_back(std::move(line));
            }

            // Moves a need to the line, unless it has none.
            void takeNeed(RideStatsLine& line, Type requirement)
            {
                const auto need = _needs.find(requirement);
                if (need == _needs.end())
                    return;
                line.needed = need->second.needed;
                line.need = need->second.need;
                _needs.erase(need);
            }

            void addFollower(StringId label, std::string result, Type requirement)
            {
                RideStatsLine line;
                line.label = label;
                line.result = _stats.hasRatings ? std::move(result) : std::string{};
                line.belongsToPrevious = true;
                takeNeed(line, requirement);
                // Before the first test there is nothing to say but what is needed.
                if (_stats.hasRatings || line.need != RideNeed::none)
                    _stats.lines.push_back(std::move(line));
            }

            void addLine(Type type, const Change& change)
            {
                RideStatsLine line;
                line.label = type == Type::bonusOperationOption ? getSettingLabel(_ride) : getLabel(type);
                if (_stats.hasRatings)
                    line.result = formatResult(type, _ride, _breakdown);
                std::copy(change.begin(), change.end(), line.amounts.begin());

                const bool isLength = type == Type::bonusLength;
                const bool countsFirstStretch = isLength && _ride.numStations > 1 && _needs.contains(Type::requirementLength);
                if (isLength && !countsFirstStretch)
                    takeNeed(line, Type::requirementLength);
                else if (type == Type::bonusMaxSpeed)
                    takeNeed(line, Type::requirementMaxSpeed);
                else if (type == Type::bonusDrops)
                    takeNeed(line, Type::requirementNumDrops);
                else if (type == Type::bonusReversals)
                    takeNeed(line, Type::requirementReversals);
                else if (type == Type::bonusHoles)
                    takeNeed(line, Type::requirementHoles);
                else if (type == Type::bonusSheltered)
                {
                    if (_breakdown != nullptr && _needs.contains(Type::requirementUnsheltered))
                        line.result = FormatStringID(STR_RIDE_STATS_EIGHTHS, _breakdown->coveredEighths);
                    takeNeed(line, Type::requirementUnsheltered);
                }
                else if (isRequirement(type))
                    takeNeed(line, type);
                else if (type == Type::bonusScenery)
                {
                    for (const auto& modifier : _ride.getRideTypeDescriptor().RatingsData.Modifiers)
                    {
                        if (modifier.type == type)
                            line.most[0] = (kRideMaxSceneryItems * 5 * modifier.excitement) >> 16;
                    }
                }

                const bool isKnown = !line.result.empty() || line.need != RideNeed::none || !isNothing(change);
                const bool hasFollowers = countsFirstStretch || type == Type::bonusDrops || type == Type::bonusGForces;
                const auto before = _stats.lines.size();
                if (isKnown || hasFollowers)
                    _stats.lines.push_back(std::move(line));

                if (countsFirstStretch)
                    addFollower(
                        STR_RIDE_STATS_FIRST_STRETCH,
                        FormatStringID(STR_RIDE_STATS_LENGTH, ToHumanReadableRideLength(_ride.getStation().segmentLength)),
                        Type::requirementLength);
                if (type == Type::bonusDrops)
                    addFollower(
                        STR_RIDE_STATS_HIGHEST_DROP, formatHeight(_ride.highestDropHeight), Type::requirementDropHeight);
                if (type == Type::bonusGForces)
                {
                    addFollower(STR_RIDE_STATS_NEGATIVE_GS, formatGs(_ride.maxNegativeVerticalG), Type::requirementNegativeGs);
                    addFollower(STR_RIDE_STATS_LATERAL_GS, formatGs(_ride.maxLateralG), Type::requirementLateralGs);
                }

                // Without anything to say of its own, only what is needed below it stays.
                if (!isKnown && hasFollowers)
                {
                    _stats.lines.erase(_stats.lines.begin() + before);
                    if (before < _stats.lines.size())
                        _stats.lines[before].belongsToPrevious = false;
                }
            }

            void addLines(const RideRatingsDescriptor& data)
            {
                std::vector<Type> order;
                const auto add = [&order](Type type) {
                    if (std::find(order.begin(), order.end(), type) == order.end())
                        order.push_back(type);
                };
                for (const auto& modifier : data.Modifiers)
                {
                    if (modifier.type == Type::noModifier || modifier.type == Type::penaltyLateralGs || setsBase(modifier.type))
                        continue;
                    add(isRequirement(modifier.type) ? getLineOf(modifier.type) : modifier.type);
                }
                for (const auto type : order)
                {
                    Change change{};
                    if (_breakdown != nullptr)
                    {
                        for (const auto& step : _breakdown->steps)
                        {
                            if (step.type == type && !isRequirement(type))
                                addTo(change, step.change);
                        }
                    }
                    addLine(type, change);
                }
            }

            void addChange(StringId label, const Change& change)
            {
                if (isNothing(change))
                    return;
                RideStatsLine line;
                line.label = label;
                std::copy(change.begin(), change.end(), line.amounts.begin());
                _stats.changes.push_back(std::move(line));
            }

            void addChanges()
            {
                for (const auto& step : _breakdown->steps)
                {
                    if (step.type == Type::penaltyLateralGs)
                        addChange(STR_RIDE_STATS_TOO_LATERAL, step.change);
                }
                addChange(STR_RIDE_STATS_TOO_INTENSE, _breakdown->tooIntense);
                addChange(STR_RIDE_STATS_VEHICLE, _breakdown->vehicle);
                addChange(STR_RIDE_STATS_AIR_TIME, _breakdown->airTime);
                addChange(STR_RIDE_STATS_PLUGIN, _breakdown->plugin);
            }

            static Change ratingsOf(const std::array<int32_t, kRideStatCount>& amounts)
            {
                return { amounts[0], amounts[1], amounts[2] };
            }

            void addPrice()
            {
                const auto price = RideCalculateAdmissionPrice(_ride);
                _stats.totals = { _ride.ratings.excitement, _ride.ratings.intensity, _ride.ratings.nausea,
                                  static_cast<int32_t>(price.total * 10) };
                if (_breakdown == nullptr)
                    return;

                int32_t rest = 0;
                for (const auto amount : price.amounts)
                    rest += static_cast<int32_t>(amount * 10);
                const auto convert = [&price, &rest](RideStatsLine& line) {
                    line.amounts[kRideStatPrice] = price.worth(ratingsOf(line.amounts));
                    line.most[kRideStatPrice] = price.worth(ratingsOf(line.most));
                    rest -= line.amounts[kRideStatPrice];
                };
                for (auto& line : _stats.lines)
                    convert(line);
                for (auto& line : _stats.changes)
                    convert(line);
                _stats.missedAmounts[kRideStatPrice] = price.worth(ratingsOf(_stats.missedAmounts));
                rest -= _stats.missedAmounts[kRideStatPrice];
                // The few pence that rounding leaves go to the base, so that everything adds up.
                _stats.lines.front().amounts[kRideStatPrice] += rest;

                for (const auto& extra : price.extras)
                {
                    RideStatsLine line;
                    line.label = GetAdmissionExtraLabel(extra);
                    line.months = extra.months;
                    line.amounts[kRideStatPrice] = static_cast<int32_t>(extra.amount * 10);
                    _stats.changes.push_back(std::move(line));
                }
            }
        };
    } // namespace

    RideStats GetRideStats(const Ride& ride)
    {
        return StatsBuilder(ride).build();
    }

    StringId GetAdmissionExtraLabel(const AdmissionExtra& extra)
    {
        switch (extra.type)
        {
            case AdmissionExtraType::newRide:
                return extra.months == 1 ? STR_RIDE_PRICE_NEW_RIDE_ONE_MONTH : STR_RIDE_PRICE_NEW_RIDE;
            case AdmissionExtraType::age:
                return STR_RIDE_PRICE_AGE;
            case AdmissionExtraType::sameType:
                return STR_RIDE_PRICE_SAME_TYPE;
            case AdmissionExtraType::stunt:
                return STR_RIDE_PRICE_STUNT;
        }
        return kStringIdNone;
    }
} // namespace OpenRCT2
