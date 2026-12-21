#pragma once

#include <string>
#include <vector>

#include "core/RNG.hpp"
#include "simulation/Entity.hpp"
#include "simulation/ItemUse.hpp"
#include "simulation/PlayTypes.hpp"
#include "simulation/SimState.hpp"
#include "world/Cell.hpp"
#include "world/MazeBuildConfig.hpp"
#include "world/MazeStep.hpp"

namespace minotaur::simulation {

struct SightRadii
{
    int clearRadius = 2;
    int dimRadius = 3;
};

struct GenerateResult
{
    bool ok = false;
    std::string error;
};

struct AftermathResult
{
    bool potionTicked = false;
    int potionStepsRemaining = 0;
    bool potionFaded = false;
    bool hasteWaiting = false;
    bool hasteMinotaurStep = false;
    bool lost = false;
};

struct MoveResult
{
    bool attempted = false;
    bool blocked = false;
    bool teleportFailed = false;
    bool teleported = false;
    int teleportMoved = 0;
    world::Direction direction = world::Direction::South;
    bool phaseSpent = false;
    bool seerEnded = false;
    bool compassEnded = false;
    PickupResult pickup{};
    bool escaped = false;
    bool generateFailed = false;
    std::string generateError;
    AftermathResult after{};
};

struct WallPickResult
{
    WallPickOutcome outcome = WallPickOutcome::Ignored;
    WallPick pick = WallPick::None;
    world::Direction direction = world::Direction::South;
    AftermathResult after{};
};

/**
 * @brief Owns live play: generation, player step, Minotaur step, and the order between them.
 *
 * Item pickup and use go through ItemUse. The harness supplies input and reads
 * queries plus result structs to choose status text and drawing.
 */
class Play
{
public:
    SimState sim{};
    std::vector<world::MazeStep> steps{};
    world::MazeBuildConfig activeConfig{};
    bool hasGeneratedMaze = false;

    GenerateResult generate(
        const world::MazeBuildConfig& mazeConfig,
        RNG& rng,
        bool discardOnFailure
    );

    MoveResult tryPlayerMove(
        world::Direction direction,
        RNG& rng,
        const SightRadii& sight
    );

    UseItemResult tryUseItem(HeldItem item);
    void cancelWallPick();
    WallPickResult applyWallPick(
        world::Direction direction,
        RNG& rng,
        const SightRadii& sight
    );

    bool tryGetPlayerPos(CellPos& outPos) const;
    bool tryGetMinotaurPos(CellPos& outPos) const;
    bool tryGetExitPos(CellPos& outPos) const;

    bool isLost() const;
    WallPick currentWallPick() const;
    bool seerActive() const;
    bool compassActive() const;
    int lanternClearBonus() const;
    int lanternDimBonus() const;
    const Entity* playerEntity() const;

private:
    bool lost = false;

    void resetRun();
    void loseRun();
    AftermathResult afterPlayerAction(RNG& rng, const SightRadii& sight);
    void stepMinotaur(RNG& rng, const SightRadii& sight);
    void resetMinotaurSearch();
};

} // namespace minotaur::simulation
