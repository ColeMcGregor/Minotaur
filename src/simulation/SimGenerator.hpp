#pragma once

#include <vector>

#include "entities/entity.hpp"
#include "core/RNG.hpp"

#include "simulation/CellPos.hpp"
#include "simulation/EntityRecord.hpp"
#include "simulation/SimBuildConfig.hpp"
#include "simulation/SimState.hpp"

#include "world/MazeStep.hpp"

namespace minotaur::simulation {

/**
 * @brief Builds a SimState from maze generation plus initial entity placement.
 *
 * Places an entrance stair, an exit stair, the player on the entrance,
 * one Minotaur, and chests that hold a subset of the item kinds.
 * Other enemies are not placed.
 */
class SimGenerator
{
public:
    static SimState generate(
        const SimBuildConfig& config,
        RNG& rng,
        std::vector<world::MazeStep>& steps
    );

private:
    static CellPos placeEnterStair(SimState& sim, RNG& rng);
    static void placePlayerAtEnterStair(SimState& sim, const CellPos& enterPos);
    static CellPos placeExitStair(SimState& sim, const CellPos& enterPos, const SimBuildConfig& config, RNG& rng);
    static void placeMinotaur(SimState& sim, const CellPos& enterPos, const CellPos& exitPos, RNG& rng);
    static void placeChests(SimState& sim, RNG& rng);

    static CellPos randomActiveCell(const world::MazeState& maze, RNG& rng);

    static EntityRecord& addEntity(
        SimState& sim,
        EntityKind kind,
        const std::string& label,
        const CellPos& pos,
        bool canAct,
        bool blocksMovement
    );

    static EntityRecord::Id nextEntityId(SimState& sim);
};

} // namespace minotaur::simulation