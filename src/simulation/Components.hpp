#pragma once

#include <vector>

#include "entities/entity.hpp"
#include "simulation/CellPos.hpp"
#include "simulation/PlayTypes.hpp"
#include "world/Cell.hpp"

namespace minotaur::simulation {

/**
 * @brief Grid cell and facing held by a placed entity.
 */
struct Position
{
    CellPos cell{};
    world::Direction facing = world::Direction::South;
};

/**
 * @brief Item kind held by a chest or a loose item entity.
 */
struct ItemKind
{
    EntityKind kind = EntityKind::Other;
};

/**
 * @brief One-use items the player is holding.
 */
struct Inventory
{
    bool hasPotion = false;
    bool hasPhaseStone = false;
    bool hasHammer = false;
    bool hasHorn = false;
    bool hasLamp = false;
    bool hasMirror = false;
    bool hasTeleport = false;
    bool hasHaste = false;
    bool hasCompass = false;

    bool holding(HeldItem item) const
    {
        switch (item)
        {
            case HeldItem::Potion:     return hasPotion;
            case HeldItem::PhaseStone: return hasPhaseStone;
            case HeldItem::Hammer:     return hasHammer;
            case HeldItem::Horn:       return hasHorn;
            case HeldItem::Lamp:       return hasLamp;
            case HeldItem::Mirror:     return hasMirror;
            case HeldItem::Teleport:   return hasTeleport;
            case HeldItem::Haste:      return hasHaste;
            case HeldItem::Compass:    return hasCompass;
        }

        return false;
    }

    bool grant(EntityKind kind)
    {
        switch (kind)
        {
            case EntityKind::Potion:
                hasPotion = true;
                return true;
            case EntityKind::PhaseStone:
                hasPhaseStone = true;
                return true;
            case EntityKind::EnchantedHammer:
                hasHammer = true;
                return true;
            case EntityKind::JerichoHorn:
                hasHorn = true;
                return true;
            case EntityKind::CuriousLamp:
                hasLamp = true;
                return true;
            case EntityKind::SeersMirror:
                hasMirror = true;
                return true;
            case EntityKind::TeleportCharm:
                hasTeleport = true;
                return true;
            case EntityKind::HasteAmulet:
                hasHaste = true;
                return true;
            case EntityKind::Compass:
                hasCompass = true;
                return true;
            default:
                return false;
        }
    }

    void spend(HeldItem item)
    {
        switch (item)
        {
            case HeldItem::Potion:     hasPotion = false; break;
            case HeldItem::PhaseStone: hasPhaseStone = false; break;
            case HeldItem::Hammer:     hasHammer = false; break;
            case HeldItem::Horn:       hasHorn = false; break;
            case HeldItem::Lamp:       hasLamp = false; break;
            case HeldItem::Mirror:     hasMirror = false; break;
            case HeldItem::Teleport:   hasTeleport = false; break;
            case HeldItem::Haste:      hasHaste = false; break;
            case HeldItem::Compass:    hasCompass = false; break;
        }
    }

    void clear()
    {
        hasPotion = false;
        hasPhaseStone = false;
        hasHammer = false;
        hasHorn = false;
        hasLamp = false;
        hasMirror = false;
        hasTeleport = false;
        hasHaste = false;
        hasCompass = false;
    }
};

/**
 * @brief Armed items, timed effects, lantern bonuses, and wall pick on the player.
 */
struct PlayerState
{
    bool phaseArmed = false;
    bool teleportArmed = false;
    bool seerActive = false;
    bool compassActive = false;
    bool hasteActive = false;
    int hasteStepsInPair = 0;
    int potionStepsRemaining = 0;
    int lanternClearBonus = 0;
    int lanternDimBonus = 0;
    WallPick wallPick = WallPick::None;

    void clear()
    {
        phaseArmed = false;
        teleportArmed = false;
        seerActive = false;
        compassActive = false;
        hasteActive = false;
        hasteStepsInPair = 0;
        potionStepsRemaining = 0;
        lanternClearBonus = 0;
        lanternDimBonus = 0;
        wallPick = WallPick::None;
    }
};

/**
 * @brief Chase, last-known cell, previous cell, and visited mask on the Minotaur.
 */
struct ChaseMemory
{
    bool chasing = false;
    bool hasLastKnown = false;
    CellPos lastKnown{};
    bool hasPrevious = false;
    CellPos previous{};
    std::vector<unsigned char> visited{};

    void resetSearch()
    {
        chasing = false;
        hasLastKnown = false;
        lastKnown = {};
        hasPrevious = false;
        previous = {};
    }
};

} // namespace minotaur::simulation
