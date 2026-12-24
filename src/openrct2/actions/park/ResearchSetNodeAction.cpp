/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#include "ResearchSetNodeAction.h"

#include "../../GameState.h"
#include "../../localisation/StringIds.h"
#include "../../management/Research.h"
#include "../../management/ResearchTree.h"
#include "../../ui/WindowManager.h"
#include "../../windows/Intent.h"

#include <algorithm>

namespace OpenRCT2::GameActions
{
    ResearchSetNodeAction::ResearchSetNodeAction(Operation operation, uint16_t node, uint8_t value)
        : _operation(static_cast<uint8_t>(operation))
        , _node(node)
        , _value(value)
    {
    }

    void ResearchSetNodeAction::AcceptParameters(GameActionParameterVisitor& visitor)
    {
        visitor.Visit("operation", _operation);
        visitor.Visit("node", _node);
        visitor.Visit("value", _value);
    }

    uint16_t ResearchSetNodeAction::GetActionFlags() const
    {
        return GameAction::GetActionFlags() | Flags::AllowWhilePaused;
    }

    void ResearchSetNodeAction::Serialise(DataSerialiser& stream)
    {
        GameAction::Serialise(stream);
        stream << DS_TAG(_operation) << DS_TAG(_node) << DS_TAG(_value);
    }

    static bool IsInvented(const GameState_t& gameState, const ResearchItem& item)
    {
        return std::find(gameState.researchItemsInvented.begin(), gameState.researchItemsInvented.end(), item)
            != gameState.researchItemsInvented.end();
    }

    // A node can be queued when each parent is owned, being researched, or queued before it.
    static bool CanQueue(const GameState_t& gameState, const ResearchTree& tree, uint16_t index)
    {
        const auto& node = tree.nodes[index];
        if (IsInvented(gameState, node.item) || tree.current == index || ResearchTreeQueuePosition(tree, index) != 0)
            return false;
        for (auto parent : node.parents)
        {
            if (parent == kResearchNodeNone)
                continue;
            const auto parentIndex = static_cast<uint16_t>(parent);
            if (!IsInvented(gameState, tree.nodes[parentIndex].item) && tree.current != parentIndex
                && ResearchTreeQueuePosition(tree, parentIndex) == 0)
                return false;
        }
        return true;
    }

    Result ResearchSetNodeAction::Query(GameState_t& gameState, Park::ParkData& park) const
    {
        if (_operation >= static_cast<uint8_t>(Operation::count))
            return Result(Status::invalidParameters, STR_ERR_INVALID_PARAMETER, STR_ERR_VALUE_OUT_OF_RANGE);

        const auto operation = static_cast<Operation>(_operation);
        if (operation == Operation::clearQueue || operation == Operation::setAutoPick)
            return Result();

        ResearchTreeEnsure(gameState);
        const auto& tree = gameState.researchTree;
        if (_node >= tree.nodes.size())
            return Result(Status::invalidParameters, STR_ERR_INVALID_PARAMETER, STR_ERR_VALUE_OUT_OF_RANGE);

        const auto isInvented = [&gameState](const ResearchItem& item) { return IsInvented(gameState, item); };
        switch (operation)
        {
            case Operation::select:
                if (tree.current != _node && !ResearchTreeIsAvailable(tree, _node, isInvented))
                    return Result(Status::disallowed, STR_ERR_INVALID_PARAMETER, kStringIdNone);
                break;
            case Operation::enqueue:
                if (tree.queue.size() >= kResearchQueueMax || !CanQueue(gameState, tree, _node))
                    return Result(Status::disallowed, STR_ERR_INVALID_PARAMETER, kStringIdNone);
                break;
            case Operation::dequeue:
                if (ResearchTreeQueuePosition(tree, _node) == 0)
                    return Result(Status::disallowed, STR_ERR_INVALID_PARAMETER, kStringIdNone);
                break;
            default:
                break;
        }
        return Result();
    }

    Result ResearchSetNodeAction::Execute(GameState_t& gameState, Park::ParkData& park) const
    {
        ResearchTreeEnsure(gameState);
        auto& tree = gameState.researchTree;
        switch (static_cast<Operation>(_operation))
        {
            case Operation::select:
                if (tree.current != _node)
                {
                    std::erase(tree.queue, _node);
                    // The node being replaced keeps its progress and goes back to the front of the queue.
                    if (tree.current.has_value())
                    {
                        tree.queue.insert(tree.queue.begin(), *tree.current);
                        if (tree.queue.size() > kResearchQueueMax)
                            tree.queue.resize(kResearchQueueMax);
                    }
                    tree.current = _node;
                }
                break;
            case Operation::enqueue:
                tree.queue.push_back(_node);
                break;
            case Operation::dequeue:
                // Everything queued under the node goes with it.
                std::erase(tree.queue, _node);
                ResearchTreePruneQueue(tree, [&gameState](const ResearchItem& item) { return IsInvented(gameState, item); });
                break;
            case Operation::clearQueue:
                tree.queue.clear();
                break;
            case Operation::setAutoPick:
                gameState.researchAutoPick = _value != 0;
                break;
            default:
                break;
        }

        auto windowManager = Ui::GetWindowManager();
        windowManager->BroadcastIntent(Intent(INTENT_ACTION_UPDATE_RESEARCH));
        return Result();
    }
} // namespace OpenRCT2::GameActions
