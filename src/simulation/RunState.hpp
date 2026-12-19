#pragma once

#include <vector>

#include "entities/entity.hpp"
#include "simulation/CellPos.hpp"

namespace minotaur::simulation {

enum class WallPick
{
    None,
    Hammer,
    Horn
};

enum class HeldItem
{
    Potion,
    PhaseStone,
    Hammer,
    Horn,
    Lamp,
    Mirror,
    Teleport,
    Haste,
    Compass
};

/**
 * @brief Per-maze play state that does not belong on an EntityRecord.
 *
 * Chase, last-known cell, held items, potion steps, and haste live here.
 * EntityRecord stays a placement record.
 */
struct RunState
{
    bool lost = false;

    bool minotaurChasing = false;
    bool hasLastKnown = false;
    CellPos lastKnown{};
    bool hasMinotaurPrevious = false;
    CellPos minotaurPrevious{};
    std::vector<unsigned char> minotaurVisited{};

    bool hasPotion = false;
    bool hasPhaseStone = false;
    bool hasHammer = false;
    bool hasHorn = false;
    bool hasLamp = false;
    bool hasMirror = false;
    bool hasTeleport = false;
    bool hasHaste = false;
    bool hasCompass = false;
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
};

} // namespace minotaur::simulation
