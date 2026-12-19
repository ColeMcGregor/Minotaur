#pragma once

#include "entities/entity.hpp"
#include "simulation/CellPos.hpp"
#include "simulation/PlayTypes.hpp"
#include "simulation/SimState.hpp"
#include "world/Cell.hpp"

namespace minotaur::simulation {

struct PickupResult
{
    bool granted = false;
    EntityKind kind = EntityKind::Other;
};

enum class UseItemOutcome
{
    Ignored,
    NotHolding,
    Used,
    BeganWallPick,
    HasteAlreadyActive
};

struct UseItemResult
{
    UseItemOutcome outcome = UseItemOutcome::Ignored;
    HeldItem item = HeldItem::Potion;
    bool hasteDuringPotion = false;
    bool teleportAfterPhase = false;
};

enum class WallPickOutcome
{
    Ignored,
    Cancelled,
    RejectedClosed,
    RejectedOpen,
    Applied
};

struct WallApplyResult
{
    WallPickOutcome outcome = WallPickOutcome::Ignored;
    WallPick pick = WallPick::None;
    world::Direction direction = world::Direction::South;
};

/**
 * @brief Pickup and use: reads inventory, applies the effect, and spends the item.
 *
 * Play calls this after a player step and when the harness asks to use an item.
 * Turn order stays in Play.
 */
class ItemUse
{
public:
    static void pickupAt(SimState& sim, const CellPos& pos, PickupResult& pickup);

    static UseItemResult tryUse(SimState& sim, HeldItem item);
    static void cancelWallPick(SimState& sim);
    static WallApplyResult applyWallPick(SimState& sim, world::Direction direction);
};

} // namespace minotaur::simulation
