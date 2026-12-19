#pragma once

#include <string>
#include <vector>

#include "core/RNG.hpp"
#include "simulation/RunState.hpp"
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

struct PickupResult
{
    bool granted = false;
    EntityKind kind = EntityKind::Other;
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

struct WallPickResult
{
    WallPickOutcome outcome = WallPickOutcome::Ignored;
    WallPick pick = WallPick::None;
    world::Direction direction = world::Direction::South;
    AftermathResult after{};
};

/**
 * @brief Owns live play: generation, turns, items, chase, win, and loss.
 *
 * Mutates SimState and MazeState. The harness supplies input and reads the
 * result to choose status text.
 */
class Play
{
public:
    SimState sim{};
    RunState run{};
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

private:
    void resetRun();
    void clearHeldItems();
    void resetMinotaurSearch();
    void loseRun();

    void grantItem(EntityKind kind, PickupResult& pickup);
    void pickupItemsAt(const CellPos& pos, PickupResult& pickup);
    AftermathResult afterPlayerAction(RNG& rng, const SightRadii& sight);
    void stepMinotaur(RNG& rng, const SightRadii& sight);
};

} // namespace minotaur::simulation
