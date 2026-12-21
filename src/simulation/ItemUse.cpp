#include "simulation/ItemUse.hpp"

#include "entities/entity.hpp"
#include "simulation/Entity.hpp"
#include "world/MazeState.hpp"

namespace minotaur::simulation {

using namespace minotaur::world;

namespace
{
    constexpr int POTION_FREE_STEPS = 4;

    bool isFloorItem(EntityKind kind)
    {
        return kind == EntityKind::Potion
            || kind == EntityKind::PhaseStone
            || kind == EntityKind::EnchantedHammer
            || kind == EntityKind::JerichoHorn
            || kind == EntityKind::CuriousLamp
            || kind == EntityKind::SeersMirror
            || kind == EntityKind::TeleportCharm
            || kind == EntityKind::HasteAmulet
            || kind == EntityKind::Compass;
    }

    bool wallIsClosed(const Cell& cell, Direction direction)
    {
        switch (direction)
        {
            case Direction::North: return cell.north;
            case Direction::East:  return cell.east;
            case Direction::South: return cell.south;
            case Direction::West:  return cell.west;
        }

        return true;
    }

    Entity* findPlayer(SimState& sim)
    {
        return sim.findActiveKind(EntityKind::Player);
    }

    void grantItem(Inventory& inventory, EntityKind kind, PickupResult& pickup)
    {
        if (!inventory.grant(kind))
        {
            return;
        }

        pickup.granted = true;
        pickup.kind = kind;
    }
}

void ItemUse::pickupAt(SimState& sim, const CellPos& pos, PickupResult& pickup)
{
    Entity* player = findPlayer(sim);
    if (player == nullptr || !player->hasInventory)
    {
        return;
    }

    for (Entity& entity : sim.entities)
    {
        if (!entity.active || entity.position.cell != pos)
        {
            continue;
        }

        if (entity.kind == EntityKind::Chest)
        {
            const EntityKind contained = entity.hasItem
                ? entity.item.kind
                : EntityKind::Other;
            entity.active = false;
            entity.hasItem = false;
            entity.item.kind = EntityKind::Other;
            grantItem(player->inventory, contained, pickup);
            continue;
        }

        if (!entity.hasItem && !isFloorItem(entity.kind))
        {
            continue;
        }

        const EntityKind granted = entity.hasItem ? entity.item.kind : entity.kind;
        if (!isFloorItem(granted) && !isFloorItem(entity.kind))
        {
            continue;
        }

        entity.active = false;
        entity.hasItem = false;
        entity.item.kind = EntityKind::Other;
        grantItem(player->inventory, granted, pickup);
    }
}

UseItemResult ItemUse::tryUse(SimState& sim, HeldItem item)
{
    UseItemResult result;
    result.item = item;

    Entity* player = findPlayer(sim);
    if (player == nullptr || !player->hasInventory || !player->hasPlayerState)
    {
        return result;
    }

    if (!player->inventory.holding(item))
    {
        result.outcome = UseItemOutcome::NotHolding;
        return result;
    }

    Inventory& inventory = player->inventory;
    PlayerState& state = player->playerState;

    switch (item)
    {
        case HeldItem::Potion:
            inventory.spend(item);
            state.potionStepsRemaining = POTION_FREE_STEPS;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::PhaseStone:
            inventory.spend(item);
            state.phaseArmed = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Hammer:
            state.wallPick = WallPick::Hammer;
            result.outcome = UseItemOutcome::BeganWallPick;
            return result;

        case HeldItem::Horn:
            state.wallPick = WallPick::Horn;
            result.outcome = UseItemOutcome::BeganWallPick;
            return result;

        case HeldItem::Lamp:
            inventory.spend(item);
            state.lanternClearBonus += 1;
            state.lanternDimBonus += 1;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Mirror:
            inventory.spend(item);
            state.seerActive = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Teleport:
            inventory.spend(item);
            state.teleportArmed = true;
            result.teleportAfterPhase = state.phaseArmed;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Compass:
            inventory.spend(item);
            state.compassActive = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Haste:
            inventory.spend(item);

            if (state.hasteActive)
            {
                result.outcome = UseItemOutcome::HasteAlreadyActive;
                return result;
            }

            state.hasteActive = true;
            state.hasteStepsInPair = 0;
            result.hasteDuringPotion = state.potionStepsRemaining > 0;
            result.outcome = UseItemOutcome::Used;
            return result;
    }

    return result;
}

void ItemUse::cancelWallPick(SimState& sim)
{
    Entity* player = findPlayer(sim);
    if (player == nullptr || !player->hasPlayerState)
    {
        return;
    }

    player->playerState.wallPick = WallPick::None;
}

WallApplyResult ItemUse::applyWallPick(SimState& sim, Direction direction)
{
    WallApplyResult result;
    result.direction = direction;

    Entity* player = findPlayer(sim);
    if (player == nullptr || !player->hasInventory || !player->hasPlayerState)
    {
        if (player != nullptr && player->hasPlayerState)
        {
            player->playerState.wallPick = WallPick::None;
        }
        return result;
    }

    result.pick = player->playerState.wallPick;

    if (player->playerState.wallPick == WallPick::None)
    {
        return result;
    }

    if (!sim.maze.hasCell(player->position.cell.x, player->position.cell.y))
    {
        player->playerState.wallPick = WallPick::None;
        return result;
    }

    const Cell& cell = sim.maze.cellAt(player->position.cell.x, player->position.cell.y);
    const bool closed = wallIsClosed(cell, direction);

    if (player->playerState.wallPick == WallPick::Hammer)
    {
        if (closed)
        {
            result.outcome = WallPickOutcome::RejectedClosed;
            return result;
        }

        sim.maze.closeWall(player->position.cell.x, player->position.cell.y, direction);
        player->inventory.spend(HeldItem::Hammer);
        player->playerState.wallPick = WallPick::None;
        result.outcome = WallPickOutcome::Applied;
        return result;
    }

    if (player->playerState.wallPick == WallPick::Horn)
    {
        if (!closed)
        {
            result.outcome = WallPickOutcome::RejectedOpen;
            return result;
        }

        sim.maze.openWall(player->position.cell.x, player->position.cell.y, direction);
        player->inventory.spend(HeldItem::Horn);
        player->playerState.wallPick = WallPick::None;
        result.outcome = WallPickOutcome::Applied;
        return result;
    }

    player->playerState.wallPick = WallPick::None;
    return result;
}

} // namespace minotaur::simulation
