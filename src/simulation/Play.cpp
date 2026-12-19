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
    constexpr int POTION_FREE_STEPS = 4;
    constexpr int TELEPORT_RANGE = 3;

    EntityRecord* findActiveKind(SimState& sim, EntityKind kind)
    {
        for (EntityRecord& entity : sim.entities)
        {
            if (entity.active && entity.kind == kind)
            {
                return &entity;
            }
        }

        return nullptr;
    }

    const EntityRecord* findActiveKind(const SimState& sim, EntityKind kind)
    {
        for (const EntityRecord& entity : sim.entities)
        {
            if (entity.active && entity.kind == kind)
            {
                return &entity;
            }
        }

        return nullptr;
    }

    bool cellHasActiveKind(const SimState& sim, const CellPos& pos, EntityKind kind)
    {
        for (const EntityRecord& entity : sim.entities)
        {
            if (entity.active && entity.kind == kind && entity.pos == pos)
            {
                return true;
            }
        }

        return false;
    }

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

    bool minotaurHasVisited(const RunState& run, const MazeState& maze, const CellPos& pos)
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

        if (index >= run.minotaurVisited.size())
        {
            return false;
        }

        return run.minotaurVisited[index] != 0;
    }

    void markMinotaurVisited(RunState& run, const MazeState& maze, const CellPos& pos)
    {
        const int width = maze.width();
        const std::size_t index =
            static_cast<std::size_t>(pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(pos.x);

        if (index < run.minotaurVisited.size())
        {
            run.minotaurVisited[index] = 1;
        }
    }

    void rememberIfSeen(
        RunState& run,
        const CellPos& minotaurPos,
        const CellPos& playerPos,
        const SightRadii& sight
    )
    {
        if (!minotaurSeesPlayer(minotaurPos, playerPos, sight))
        {
            return;
        }

        run.minotaurChasing = true;
        run.hasLastKnown = true;
        run.lastKnown = playerPos;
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
        const RunState& run,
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

            if (!minotaurHasVisited(run, maze, next))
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
                if (!run.hasMinotaurPrevious || next != run.minotaurPrevious)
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

    void finishChaseIfArrived(RunState& run, const CellPos& minotaurPos, const CellPos& playerPos)
    {
        if (!run.minotaurChasing || !run.hasLastKnown)
        {
            return;
        }

        if (minotaurPos != run.lastKnown)
        {
            return;
        }

        if (minotaurPos == playerPos)
        {
            return;
        }

        run.minotaurChasing = false;
        run.hasLastKnown = false;
        run.lastKnown = {};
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

            if (cellHasActiveKind(sim, CellPos{nextX, nextY}, EntityKind::Minotaur))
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

    bool holdingItem(const RunState& run, HeldItem item)
    {
        switch (item)
        {
            case HeldItem::Potion:     return run.hasPotion;
            case HeldItem::PhaseStone: return run.hasPhaseStone;
            case HeldItem::Hammer:     return run.hasHammer;
            case HeldItem::Horn:       return run.hasHorn;
            case HeldItem::Lamp:       return run.hasLamp;
            case HeldItem::Mirror:     return run.hasMirror;
            case HeldItem::Teleport:   return run.hasTeleport;
            case HeldItem::Haste:      return run.hasHaste;
            case HeldItem::Compass:    return run.hasCompass;
        }

        return false;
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
            run.lost = false;
            resetMinotaurSearch();
            clearHeldItems();
            run.minotaurVisited.clear();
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

    if (run.lost || !hasGeneratedMaze || run.wallPick != WallPick::None)
    {
        return result;
    }

    EntityRecord* player = findActiveKind(sim, EntityKind::Player);
    if (player == nullptr)
    {
        return result;
    }

    result.attempted = true;

    if (run.teleportArmed && !run.phaseArmed)
    {
        run.teleportArmed = false;

        CellPos landing = player->pos;
        const int moved = teleportDistance(sim, player->pos, direction, landing);

        if (moved <= 0)
        {
            result.teleportFailed = true;
            return result;
        }

        if (run.seerActive)
        {
            run.seerActive = false;
            result.seerEnded = true;
        }

        if (run.compassActive)
        {
            run.compassActive = false;
            result.compassEnded = true;
        }

        player->facing = direction;
        player->pos = landing;
        result.teleported = true;
        result.teleportMoved = moved;
        pickupItemsAt(player->pos, result.pickup);

        if (cellHasActiveKind(sim, player->pos, EntityKind::ExitStair))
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
    const bool stepped = run.phaseArmed
        ? MazeTraversal::tryPhaseStep(
            sim.maze,
            player->pos.x,
            player->pos.y,
            direction,
            nextX,
            nextY)
        : MazeTraversal::tryStep(
            sim.maze,
            player->pos.x,
            player->pos.y,
            direction,
            nextX,
            nextY);

    if (!stepped)
    {
        result.blocked = true;
        return result;
    }

    if (run.seerActive)
    {
        run.seerActive = false;
        result.seerEnded = true;
    }

    if (run.compassActive)
    {
        run.compassActive = false;
        result.compassEnded = true;
    }

    if (run.phaseArmed)
    {
        run.phaseArmed = false;
        result.phaseSpent = true;
    }

    player->facing = direction;
    player->pos = CellPos{nextX, nextY};
    pickupItemsAt(player->pos, result.pickup);

    if (cellHasActiveKind(sim, player->pos, EntityKind::ExitStair))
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

    if (run.lost || !hasGeneratedMaze || run.wallPick != WallPick::None)
    {
        return result;
    }

    if (!holdingItem(run, item))
    {
        result.outcome = UseItemOutcome::NotHolding;
        return result;
    }

    switch (item)
    {
        case HeldItem::Potion:
            run.hasPotion = false;
            run.potionStepsRemaining = POTION_FREE_STEPS;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::PhaseStone:
            run.hasPhaseStone = false;
            run.phaseArmed = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Hammer:
            run.wallPick = WallPick::Hammer;
            result.outcome = UseItemOutcome::BeganWallPick;
            return result;

        case HeldItem::Horn:
            run.wallPick = WallPick::Horn;
            result.outcome = UseItemOutcome::BeganWallPick;
            return result;

        case HeldItem::Lamp:
            run.hasLamp = false;
            run.lanternClearBonus += 1;
            run.lanternDimBonus += 1;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Mirror:
            run.hasMirror = false;
            run.seerActive = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Teleport:
            run.hasTeleport = false;
            run.teleportArmed = true;
            result.teleportAfterPhase = run.phaseArmed;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Compass:
            run.hasCompass = false;
            run.compassActive = true;
            result.outcome = UseItemOutcome::Used;
            return result;

        case HeldItem::Haste:
            run.hasHaste = false;

            if (run.hasteActive)
            {
                result.outcome = UseItemOutcome::HasteAlreadyActive;
                return result;
            }

            run.hasteActive = true;
            run.hasteStepsInPair = 0;
            result.hasteDuringPotion = run.potionStepsRemaining > 0;
            result.outcome = UseItemOutcome::Used;
            return result;
    }

    return result;
}

void Play::cancelWallPick()
{
    if (run.lost || !hasGeneratedMaze || run.wallPick == WallPick::None)
    {
        return;
    }

    run.wallPick = WallPick::None;
}

WallPickResult Play::applyWallPick(
    Direction direction,
    RNG& rng,
    const SightRadii& sight
)
{
    WallPickResult result;
    result.direction = direction;
    result.pick = run.wallPick;

    if (run.lost || !hasGeneratedMaze || run.wallPick == WallPick::None)
    {
        return result;
    }

    EntityRecord* player = findActiveKind(sim, EntityKind::Player);
    if (player == nullptr)
    {
        run.wallPick = WallPick::None;
        return result;
    }

    if (!sim.maze.hasCell(player->pos.x, player->pos.y))
    {
        run.wallPick = WallPick::None;
        return result;
    }

    const Cell& cell = sim.maze.cellAt(player->pos.x, player->pos.y);
    const bool closed = wallIsClosed(cell, direction);

    if (run.wallPick == WallPick::Hammer)
    {
        if (closed)
        {
            result.outcome = WallPickOutcome::RejectedClosed;
            return result;
        }

        sim.maze.closeWall(player->pos.x, player->pos.y, direction);
        run.hasHammer = false;
        run.wallPick = WallPick::None;
        resetMinotaurSearch();
        result.outcome = WallPickOutcome::Applied;
    }
    else if (run.wallPick == WallPick::Horn)
    {
        if (!closed)
        {
            result.outcome = WallPickOutcome::RejectedOpen;
            return result;
        }

        sim.maze.openWall(player->pos.x, player->pos.y, direction);
        run.hasHorn = false;
        run.wallPick = WallPick::None;
        resetMinotaurSearch();
        result.outcome = WallPickOutcome::Applied;
    }
    else
    {
        run.wallPick = WallPick::None;
        return result;
    }

    if (run.potionStepsRemaining > 0)
    {
        return result;
    }

    stepMinotaur(rng, sight);
    result.after.lost = run.lost;
    return result;
}

bool Play::tryGetPlayerPos(CellPos& outPos) const
{
    const EntityRecord* player = findActiveKind(sim, EntityKind::Player);
    if (player == nullptr)
    {
        return false;
    }

    outPos = player->pos;
    return true;
}

bool Play::tryGetMinotaurPos(CellPos& outPos) const
{
    const EntityRecord* minotaur = findActiveKind(sim, EntityKind::Minotaur);
    if (minotaur == nullptr)
    {
        return false;
    }

    outPos = minotaur->pos;
    return true;
}

bool Play::tryGetExitPos(CellPos& outPos) const
{
    const EntityRecord* exitStair = findActiveKind(sim, EntityKind::ExitStair);
    if (exitStair == nullptr)
    {
        return false;
    }

    outPos = exitStair->pos;
    return true;
}

void Play::resetRun()
{
    run.lost = false;
    resetMinotaurSearch();
    clearHeldItems();

    const int width = sim.maze.width();
    const int height = sim.maze.height();
    run.minotaurVisited.assign(
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
        0
    );

    for (const EntityRecord& entity : sim.entities)
    {
        if (!entity.active || entity.kind != EntityKind::Minotaur)
        {
            continue;
        }

        const std::size_t index =
            static_cast<std::size_t>(entity.pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(entity.pos.x);

        if (index < run.minotaurVisited.size())
        {
            run.minotaurVisited[index] = 1;
        }

        break;
    }
}

void Play::clearHeldItems()
{
    run.hasPotion = false;
    run.hasPhaseStone = false;
    run.hasHammer = false;
    run.hasHorn = false;
    run.hasLamp = false;
    run.hasMirror = false;
    run.hasTeleport = false;
    run.hasHaste = false;
    run.hasCompass = false;
    run.phaseArmed = false;
    run.teleportArmed = false;
    run.seerActive = false;
    run.compassActive = false;
    run.potionStepsRemaining = 0;
    run.hasteActive = false;
    run.hasteStepsInPair = 0;
    run.lanternClearBonus = 0;
    run.lanternDimBonus = 0;
    run.wallPick = WallPick::None;
}

void Play::resetMinotaurSearch()
{
    run.minotaurChasing = false;
    run.hasLastKnown = false;
    run.lastKnown = {};
    run.hasMinotaurPrevious = false;
    run.minotaurPrevious = {};
}

void Play::loseRun()
{
    run.lost = true;
    run.wallPick = WallPick::None;
    run.seerActive = false;
    run.compassActive = false;
}

void Play::grantItem(EntityKind kind, PickupResult& pickup)
{
    switch (kind)
    {
        case EntityKind::Potion:
            run.hasPotion = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::PhaseStone:
            run.hasPhaseStone = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::EnchantedHammer:
            run.hasHammer = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::JerichoHorn:
            run.hasHorn = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::CuriousLamp:
            run.hasLamp = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::SeersMirror:
            run.hasMirror = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::TeleportCharm:
            run.hasTeleport = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::HasteAmulet:
            run.hasHaste = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        case EntityKind::Compass:
            run.hasCompass = true;
            pickup.granted = true;
            pickup.kind = kind;
            break;
        default:
            break;
    }
}

void Play::pickupItemsAt(const CellPos& pos, PickupResult& pickup)
{
    for (EntityRecord& entity : sim.entities)
    {
        if (!entity.active || entity.pos != pos)
        {
            continue;
        }

        if (entity.kind == EntityKind::Chest)
        {
            const EntityKind contained = entity.containedKind;
            entity.active = false;
            entity.containedKind = EntityKind::Other;
            grantItem(contained, pickup);
            continue;
        }

        if (!isFloorItem(entity.kind))
        {
            continue;
        }

        entity.active = false;
        grantItem(entity.kind, pickup);
    }
}

AftermathResult Play::afterPlayerAction(RNG& rng, const SightRadii& sight)
{
    AftermathResult result;

    if (run.potionStepsRemaining > 0)
    {
        --run.potionStepsRemaining;
        result.potionStepsRemaining = run.potionStepsRemaining;

        if (run.potionStepsRemaining > 0)
        {
            result.potionTicked = true;
            return result;
        }

        result.potionFaded = true;
    }
    else if (run.hasteActive)
    {
        ++run.hasteStepsInPair;

        if (run.hasteStepsInPair < 2)
        {
            result.hasteWaiting = true;
            return result;
        }

        result.hasteMinotaurStep = true;
    }

    stepMinotaur(rng, sight);
    result.lost = run.lost;
    return result;
}

void Play::stepMinotaur(RNG& rng, const SightRadii& sight)
{
    run.hasteStepsInPair = 0;

    EntityRecord* minotaur = findActiveKind(sim, EntityKind::Minotaur);
    EntityRecord* player = findActiveKind(sim, EntityKind::Player);

    if (minotaur == nullptr || player == nullptr)
    {
        return;
    }

    rememberIfSeen(run, minotaur->pos, player->pos, sight);

    if (minotaur->pos == player->pos)
    {
        loseRun();
        return;
    }

    finishChaseIfArrived(run, minotaur->pos, player->pos);

    CellPos next{};
    const bool hasStep = run.minotaurChasing && run.hasLastKnown
        ? chooseChaseStep(sim.maze, minotaur->pos, run.lastKnown, next)
        : chooseSearchStep(sim.maze, minotaur->pos, run, rng, next);

    if (!hasStep)
    {
        return;
    }

    run.minotaurPrevious = minotaur->pos;
    run.hasMinotaurPrevious = true;
    minotaur->facing = facingToward(minotaur->pos, next);
    minotaur->pos = next;
    markMinotaurVisited(run, sim.maze, next);

    rememberIfSeen(run, minotaur->pos, player->pos, sight);

    if (minotaur->pos == player->pos)
    {
        loseRun();
        return;
    }

    finishChaseIfArrived(run, minotaur->pos, player->pos);
}

} // namespace minotaur::simulation
