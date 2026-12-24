/*****************************************************************************
 * Copyright (c) 2014-2026 OpenRCT2 developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/OpenRCT2/OpenRCT2
 *
 * OpenRCT2 is licensed under the GNU General Public License version 3.
 *****************************************************************************/

#pragma once

#include "../GameAction.hpp"

namespace OpenRCT2::GameActions
{
    // Every player choice on the research tree: what to research now, the queue, and auto-pick.
    class ResearchSetNodeAction final : public GameActionBase<GameCommand::setResearchNode>
    {
    public:
        enum class Operation : uint8_t
        {
            select,      // research this node now; the previous current node goes back to the front of the queue
            enqueue,     // add to the end of the queue
            dequeue,     // remove from the queue
            clearQueue,  // empty the queue
            setAutoPick, // value: 0 off, 1 on
            count,
        };

    private:
        uint8_t _operation{};
        uint16_t _node{};
        uint8_t _value{};

    public:
        ResearchSetNodeAction() = default;
        ResearchSetNodeAction(Operation operation, uint16_t node, uint8_t value = 0);

        void AcceptParameters(GameActionParameterVisitor&) final;

        uint16_t GetActionFlags() const override;

        void Serialise(DataSerialiser& stream) override;
        Result Query(GameState_t& gameState, Park::ParkData& park) const override;
        Result Execute(GameState_t& gameState, Park::ParkData& park) const override;
    };
} // namespace OpenRCT2::GameActions
