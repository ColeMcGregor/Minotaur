#include "simulation/Play.hpp"

#include <cstddef>
#include <exception>
#include <utility>

#include "entities/entity.hpp"
#include "simulation/SimBuildConfig.hpp"
#include "simulation/SimGenerator.hpp"
#include "world/MazeTraversal.hpp"

namespace minotaur::simulation {

using namespace minotaur::world;

namespace
{
    constexpr int TELEPORT_RANGE = 3;

    // Same rounded-square lantern test the harness used for Minotaur sight.
    // Walls are not consulted. Lamp bonuses are not applied.
    bool minotaurSeesPlayer(
        const CellPos& minotaurPos,
        const CellPos& playerPos,
        const SightRadii& sight
    )
    {
        const int dx = playerPos.x - minotaurPos.x;
        const int dy = playerPos.y - minotaurPos.y;
        const int ax = dx < 0 ? -dx : dx;
        const int ay = dy < 0 ? -dy : dy;

        if (ax <= sight.clearRadius && ay <= sight.clearRadius)
        {
            return true;
        }

        if (ax > sight.dimRadius || ay > sight.dimRadius)
        {
            return false;
        }

        if (ax > sight.clearRadius && ay > sight.clearRadius)
        {
            return false;
        }

        return true;
    }

    bool minotaurHasVisited(const ChaseMemory& chase, const MazeState& maze, const CellPos& pos)
    {
        const int width = maze.width();
        const int height = maze.height();

        if (pos.x < 0 || pos.y < 0 || pos.x >= width || pos.y >= height)
        {
            return true;
        }

        const std::size_t index =
            static_cast<std::size_t>(pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(pos.x);

        if (index >= chase.visited.size())
        {
            return false;
        }

        return chase.visited[index] != 0;
    }

    void markMinotaurVisited(ChaseMemory& chase, const MazeState& maze, const CellPos& pos)
    {
        const int width = maze.width();
        const std::size_t index =
            static_cast<std::size_t>(pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(pos.x);

        if (index < chase.visited.size())
        {
            chase.visited[index] = 1;
        }
    }

    void rememberIfSeen(
        ChaseMemory& chase,
        const CellPos& minotaurPos,
        const CellPos& playerPos,
        const SightRadii& sight
    )
    {
        if (!minotaurSeesPlayer(minotaurPos, playerPos, sight))
        {
            return;
        }

        chase.chasing = true;
        chase.hasLastKnown = true;
        chase.lastKnown = playerPos;
    }

    bool chooseChaseStep(
        const MazeState& maze,
        const CellPos& from,
        const CellPos& targetPos,
        CellPos& outPos
    )
    {
        const std::vector<int> distances = MazeTraversal::distancesFrom(maze, targetPos.x, targetPos.y);
        const int here = MazeTraversal::distanceAt(distances, maze.width(), maze.height(), from.x, from.y);

        if (here == MazeTraversal::Unreachable || here <= 0)
        {
            return false;
        }

        const Direction directions[] = {
            Direction::North,
            Direction::East,
            Direction::South,
            Direction::West
        };

        for (Direction direction : directions)
        {
            int nextX = 0;
            int nextY = 0;

            if (!MazeTraversal::tryStep(maze, from.x, from.y, direction, nextX, nextY))
            {
                continue;
            }

            const int nextDistance = MazeTraversal::distanceAt(
                distances,
                maze.width(),
                maze.height(),
                nextX,
                nextY
            );

            if (nextDistance == here - 1)
            {
                outPos = CellPos{nextX, nextY};
                return true;
            }
        }

        return false;
    }

    bool chooseSearchStep(
        const MazeState& maze,
        const CellPos& from,
        const ChaseMemory& chase,
        RNG& rng,
        CellPos& outPos
    )
    {
        const Direction directions[] = {
            Direction::North,
            Direction::East,
            Direction::South,
            Direction::West
        };

        std::vector<CellPos> open;
        std::vector<CellPos> unvisited;

        for (Direction direction : directions)
        {
            int nextX = 0;
            int nextY = 0;

            if (!MazeTraversal::tryStep(maze, from.x, from.y, direction, nextX, nextY))
            {
                continue;
            }

            const CellPos next{nextX, nextY};
            open.push_back(next);

            if (!minotaurHasVisited(chase, maze, next))
            {
                unvisited.push_back(next);
            }
        }

        std::vector<CellPos> choices;

        if (!unvisited.empty())
        {
            choices = unvisited;
        }
        else if (open.size() == 1)
        {
            choices = open;
        }
        else if (!open.empty())
        {
            for (const CellPos& next : open)
            {
                if (!chase.hasPrevious || next != chase.previous)
                {
                    choices.push_back(next);
                }
            }

            if (choices.empty())
            {
                choices = open;
            }
        }
        else
        {
            return false;
        }

        if (choices.size() == 1)
        {
            outPos = choices[0];
            return true;
        }

        const int idx = rng.uniformInt(0, static_cast<int>(choices.size()) - 1);
        outPos = choices[static_cast<std::size_t>(idx)];
        return true;
    }

    Direction facingToward(const CellPos& from, const CellPos& to)
    {
        if (to.y < from.y)
        {
            return Direction::North;
        }

        if (to.x > from.x)
        {
            return Direction::East;
        }

        if (to.y > from.y)
        {
            return Direction::South;
        }

        return Direction::West;
    }

    void finishChaseIfArrived(ChaseMemory& chase, const CellPos& minotaurPos, const CellPos& playerPos)
    {
        if (!chase.chasing || !chase.hasLastKnown)
        {
            return;
        }

        if (minotaurPos != chase.lastKnown)
        {
            return;
        }

        if (minotaurPos == playerPos)
        {
            return;
        }

        chase.chasing = false;
        chase.hasLastKnown = false;
        chase.lastKnown = {};
    }

    int teleportDistance(
        const SimState& sim,
        const CellPos& from,
        Direction direction,
        CellPos& outPos
    )
    {
        int x = from.x;
        int y = from.y;
        int moved = 0;

        for (int step = 0; step < TELEPORT_RANGE; ++step)
        {
            int nextX = 0;
            int nextY = 0;

            if (!MazeTraversal::tryStep(sim.maze, x, y, direction, nextX, nextY))
            {
                break;
            }

            if (sim.cellHasActiveKind(CellPos{nextX, nextY}, EntityKind::Minotaur))
            {
                break;
            }

            x = nextX;
            y = nextY;
            ++moved;
        }

        outPos = CellPos{x, y};
        return moved;
    }

    PlayerState* playerStateOf(SimState& sim)
    {
        Entity* player = sim.findActiveKind(EntityKind::Player);
        if (player == nullptr || !player->hasPlayerState)
        {
            return nullptr;
        }

        return &player->playerState;
    }

    const PlayerState* playerStateOf(const SimState& sim)
    {
        const Entity* player = sim.findActiveKind(EntityKind::Player);
        if (player == nullptr || !player->hasPlayerState)
        {
            return nullptr;
        }

        return &player->playerState;
    }

    ChaseMemory* chaseOf(SimState& sim)
    {
        Entity* minotaur = sim.findActiveKind(EntityKind::Minotaur);
        if (minotaur == nullptr || !minotaur->hasChase)
        {
            return nullptr;
        }

        return &minotaur->chase;
    }
}

GenerateResult Play::generate(
    const MazeBuildConfig& mazeConfig,
    RNG& rng,
    bool discardOnFailure
)
{
    GenerateResult result;

    try
    {
        std::vector<MazeStep> nextSteps;
        SimBuildConfig simConfig;
        simConfig.maze = mazeConfig;

        SimState next = SimGenerator::generate(simConfig, rng, nextSteps);

        steps = std::move(nextSteps);
        sim = std::move(next);
        activeConfig = mazeConfig;
        hasGeneratedMaze = true;
        resetRun();
        result.ok = true;
    }
    catch (const std::exception& ex)
    {
        if (discardOnFailure)
        {
            steps.clear();
            sim = SimState{};
            hasGeneratedMaze = false;
            lost = false;
        }

        result.ok = false;
        result.error = ex.what();
    }

    return result;
}

MoveResult Play::tryPlayerMove(
    Direction direction,
    RNG& rng,
    const SightRadii& sight
)
{
    MoveResult result;
    result.direction = direction;

    PlayerState* state = playerStateOf(sim);
    if (lost || !hasGeneratedMaze || state == nullptr || state->wallPick != WallPick::None)
    {
        return result;
    }

    Entity* player = sim.findActiveKind(EntityKind::Player);
    if (player == nullptr)
    {
        return result;
    }

    result.attempted = true;

    if (state->teleportArmed && !state->phaseArmed)
    {
        state->teleportArmed = false;

        CellPos landing = player->position.cell;
        const int moved = teleportDistance(sim, player->position.cell, direction, landing);

        if (moved <= 0)
        {
            result.teleportFailed = true;
            return result;
        }

        if (state->seerActive)
        {
            state->seerActive = false;
            result.seerEnded = true;
        }

        if (state->compassActive)
        {
            state->compassActive = false;
            result.compassEnded = true;
        }

        player->position.facing = direction;
        player->position.cell = landing;
        result.teleported = true;
        result.teleportMoved = moved;
        ItemUse::pickupAt(sim, player->position.cell, result.pickup);

        if (sim.cellHasActiveKind(player->position.cell, EntityKind::ExitStair))
        {
            const GenerateResult generated = generate(activeConfig, rng, true);
            result.escaped = generated.ok;
            result.generateFailed = !generated.ok;
            result.generateError = generated.error;
            return result;
        }

        result.after = afterPlayerAction(rng, sight);
        return result;
    }

    int nextX = 0;
    int nextY = 0;
    const bool stepped = state->phaseArmed
        ? MazeTraversal::tryPhaseStep(
            sim.maze,
            player->position.cell.x,
            player->position.cell.y,
            direction,
            nextX,
            nextY)
        : MazeTraversal::tryStep(
            sim.maze,
            player->position.cell.x,
            player->position.cell.y,
            direction,
            nextX,
            nextY);

    if (!stepped)
    {
        result.blocked = true;
        return result;
    }

    if (state->seerActive)
    {
        state->seerActive = false;
        result.seerEnded = true;
    }

    if (state->compassActive)
    {
        state->compassActive = false;
        result.compassEnded = true;
    }

    if (state->phaseArmed)
    {
        state->phaseArmed = false;
        result.phaseSpent = true;
    }

    player->position.facing = direction;
    player->position.cell = CellPos{nextX, nextY};
    ItemUse::pickupAt(sim, player->position.cell, result.pickup);

    if (sim.cellHasActiveKind(player->position.cell, EntityKind::ExitStair))
    {
        const GenerateResult generated = generate(activeConfig, rng, true);
        result.escaped = generated.ok;
        result.generateFailed = !generated.ok;
        result.generateError = generated.error;
        return result;
    }

    result.after = afterPlayerAction(rng, sight);
    return result;
}

UseItemResult Play::tryUseItem(HeldItem item)
{
    UseItemResult result;
    result.item = item;

    if (lost || !hasGeneratedMaze || currentWallPick() != WallPick::None)
    {
        return result;
    }

    return ItemUse::tryUse(sim, item);
}

void Play::cancelWallPick()
{
    if (lost || !hasGeneratedMaze || currentWallPick() == WallPick::None)
    {
        return;
    }

    ItemUse::cancelWallPick(sim);
}

WallPickResult Play::applyWallPick(
    Direction direction,
    RNG& rng,
    const SightRadii& sight
)
{
    WallPickResult result;
    result.direction = direction;
    result.pick = currentWallPick();

    if (lost || !hasGeneratedMaze || result.pick == WallPick::None)
    {
        return result;
    }

    const WallApplyResult applied = ItemUse::applyWallPick(sim, direction);
    result.outcome = applied.outcome;
    result.pick = applied.pick;
    result.direction = applied.direction;

    if (applied.outcome != WallPickOutcome::Applied)
    {
        return result;
    }

    resetMinotaurSearch();

    const PlayerState* state = playerStateOf(sim);
    if (state != nullptr && state->potionStepsRemaining > 0)
    {
        return result;
    }

    stepMinotaur(rng, sight);
    result.after.lost = lost;
    return result;
}

bool Play::tryGetPlayerPos(CellPos& outPos) const
{
    const Entity* player = sim.findActiveKind(EntityKind::Player);
    if (player == nullptr)
    {
        return false;
    }

    outPos = player->position.cell;
    return true;
}

bool Play::tryGetMinotaurPos(CellPos& outPos) const
{
    const Entity* minotaur = sim.findActiveKind(EntityKind::Minotaur);
    if (minotaur == nullptr)
    {
        return false;
    }

    outPos = minotaur->position.cell;
    return true;
}

bool Play::tryGetExitPos(CellPos& outPos) const
{
    const Entity* exitStair = sim.findActiveKind(EntityKind::ExitStair);
    if (exitStair == nullptr)
    {
        return false;
    }

    outPos = exitStair->position.cell;
    return true;
}

bool Play::isLost() const
{
    return lost;
}

WallPick Play::currentWallPick() const
{
    const PlayerState* state = playerStateOf(sim);
    if (state == nullptr)
    {
        return WallPick::None;
    }

    return state->wallPick;
}

bool Play::seerActive() const
{
    const PlayerState* state = playerStateOf(sim);
    return state != nullptr && state->seerActive;
}

bool Play::compassActive() const
{
    const PlayerState* state = playerStateOf(sim);
    return state != nullptr && state->compassActive;
}

int Play::lanternClearBonus() const
{
    const PlayerState* state = playerStateOf(sim);
    return state == nullptr ? 0 : state->lanternClearBonus;
}

int Play::lanternDimBonus() const
{
    const PlayerState* state = playerStateOf(sim);
    return state == nullptr ? 0 : state->lanternDimBonus;
}

const Entity* Play::playerEntity() const
{
    return sim.findActiveKind(EntityKind::Player);
}

void Play::resetRun()
{
    lost = false;

    Entity* player = sim.findActiveKind(EntityKind::Player);
    if (player != nullptr)
    {
        if (player->hasInventory)
        {
            player->inventory.clear();
        }

        if (player->hasPlayerState)
        {
            player->playerState.clear();
        }
    }

    resetMinotaurSearch();

    Entity* minotaur = sim.findActiveKind(EntityKind::Minotaur);
    if (minotaur == nullptr || !minotaur->hasChase)
    {
        return;
    }

    const int width = sim.maze.width();
    const int height = sim.maze.height();
    minotaur->chase.visited.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
        0
    );

    const std::size_t index =
        static_cast<std::size_t>(minotaur->position.cell.y) * static_cast<std::size_t>(width)
        + static_cast<std::size_t>(minotaur->position.cell.x);

    if (index < minotaur->chase.visited.size())
    {
        minotaur->chase.visited[index] = 1;
    }
}

void Play::resetMinotaurSearch()
{
    ChaseMemory* chase = chaseOf(sim);
    if (chase == nullptr)
    {
        return;
    }

    chase->resetSearch();
}

void Play::loseRun()
{
    lost = true;

    PlayerState* state = playerStateOf(sim);
    if (state == nullptr)
    {
        return;
    }

    state->wallPick = WallPick::None;
    state->seerActive = false;
    state->compassActive = false;
}

AftermathResult Play::afterPlayerAction(RNG& rng, const SightRadii& sight)
{
    AftermathResult result;
    PlayerState* state = playerStateOf(sim);

    if (state != nullptr && state->potionStepsRemaining > 0)
    {
        --state->potionStepsRemaining;
        result.potionStepsRemaining = state->potionStepsRemaining;

        if (state->potionStepsRemaining > 0)
        {
            result.potionTicked = true;
            return result;
        }

        result.potionFaded = true;
    }
    else if (state != nullptr && state->hasteActive)
    {
        ++state->hasteStepsInPair;

        if (state->hasteStepsInPair < 2)
        {
            result.hasteWaiting = true;
            return result;
        }

        result.hasteMinotaurStep = true;
    }

    stepMinotaur(rng, sight);
    result.lost = lost;
    return result;
}

void Play::stepMinotaur(RNG& rng, const SightRadii& sight)
{
    PlayerState* state = playerStateOf(sim);
    if (state != nullptr)
    {
        state->hasteStepsInPair = 0;
    }

    Entity* minotaur = sim.findActiveKind(EntityKind::Minotaur);
    Entity* player = sim.findActiveKind(EntityKind::Player);

    if (minotaur == nullptr || player == nullptr || !minotaur->hasChase)
    {
        return;
    }

    ChaseMemory& chase = minotaur->chase;
    const CellPos playerPos = player->position.cell;

    rememberIfSeen(chase, minotaur->position.cell, playerPos, sight);

    if (minotaur->position.cell == playerPos)
    {
        loseRun();
        return;
    }

    finishChaseIfArrived(chase, minotaur->position.cell, playerPos);

    CellPos next{};
    const bool hasStep = chase.chasing && chase.hasLastKnown
        ? chooseChaseStep(sim.maze, minotaur->position.cell, chase.lastKnown, next)
        : chooseSearchStep(sim.maze, minotaur->position.cell, chase, rng, next);

    if (!hasStep)
    {
        return;
    }

    chase.previous = minotaur->position.cell;
    chase.hasPrevious = true;
    minotaur->position.facing = facingToward(minotaur->position.cell, next);
    minotaur->position.cell = next;
    markMinotaurVisited(chase, sim.maze, next);

    rememberIfSeen(chase, minotaur->position.cell, player->position.cell, sight);

    if (minotaur->position.cell == player->position.cell)
    {
        loseRun();
        return;
    }

    finishChaseIfArrived(chase, minotaur->position.cell, player->position.cell);
}

} // namespace minotaur::simulation
