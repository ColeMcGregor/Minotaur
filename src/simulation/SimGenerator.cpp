#include "simulation/SimGenerator.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "world/MazeGenerator.hpp"
#include "world/MazeTraversal.hpp"

namespace minotaur::simulation {

using namespace minotaur::world;

namespace
{
    bool isWallClosed(const Cell& cell, Direction direction)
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

    bool isDeadEndCell(const Cell& cell)
    {
        if (!cell.active)
        {
            return false;
        }

        int closedCount = 0;

        if (cell.north) ++closedCount;
        if (cell.east)  ++closedCount;
        if (cell.south) ++closedCount;
        if (cell.west)  ++closedCount;

        return closedCount == 3;
    }

    Direction openDirectionForDeadEnd(const Cell& cell)
    {
        const Direction directions[] = {
            Direction::North,
            Direction::East,
            Direction::South,
            Direction::West
        };

        for (Direction direction : directions)
        {
            if (!isWallClosed(cell, direction))
            {
                return direction;
            }
        }

        return Direction::South;
    }

    struct MinotaurCandidate
    {
        CellPos pos{};
        int playerDistance = 0;
        int exitDistance = 0;
    };
}

SimState SimGenerator::generate(
    const SimBuildConfig& config,
    RNG& rng,
    std::vector<MazeStep>& steps
)
{
    SimState sim;

    sim.maze = MazeGenerator::generate(config.maze, steps);

    const CellPos enterPos = placeEnterStair(sim, rng);
    const CellPos exitPos = placeExitStair(sim, enterPos, config, rng);
    placePlayerAtEnterStair(sim, enterPos);
    placeMinotaur(sim, enterPos, exitPos, rng);
    placeChests(sim, rng);

    return sim;
}

CellPos SimGenerator::placeEnterStair(SimState& sim, RNG& rng)
{
    std::vector<CellPos> candidates;

    for (int y = 0; y < sim.maze.height(); ++y)
    {
        for (int x = 0; x < sim.maze.width(); ++x)
        {
            const Cell& cell = sim.maze.cellAt(x, y);

            if (isDeadEndCell(cell))
            {
                candidates.push_back(CellPos{x, y});
            }
        }
    }

    if (candidates.empty())
    {
        throw std::runtime_error("No dead-end cells available for EnterStair placement.");
    }

    const int idx = rng.uniformInt(0, static_cast<int>(candidates.size()) - 1);
    const CellPos pos = candidates[idx];

    const Cell& cell = sim.maze.cellAt(pos.x, pos.y);
    const Direction openDirection = openDirectionForDeadEnd(cell);

    Entity& stair = addEntity(
        sim,
        EntityKind::EnterStair,
        "Enter Stair",
        pos,
        false,
        false
    );

    stair.position.facing = openDirection;

    return pos;
}

void SimGenerator::placePlayerAtEnterStair(SimState& sim, const CellPos& enterPos)
{
    Entity& player = addEntity(
        sim,
        EntityKind::Player,
        "Player",
        enterPos,
        true,   // canAct
        true    // blocksMovement
    );

    player.position.facing = minotaur::world::Direction::South;
    player.hasInventory = true;
    player.hasPlayerState = true;
}

void SimGenerator::placeMinotaur(
    SimState& sim,
    const CellPos& enterPos,
    const CellPos& exitPos,
    RNG& rng
)
{
    CellPos playerPos = enterPos;

    for (const Entity& entity : sim.entities)
    {
        if (entity.active && entity.kind == EntityKind::Player)
        {
            playerPos = entity.position.cell;
            break;
        }
    }

    const int width = sim.maze.width();
    const int height = sim.maze.height();
    const std::vector<int> fromPlayer = MazeTraversal::distancesFrom(sim.maze, playerPos.x, playerPos.y);
    const std::vector<int> fromExit = MazeTraversal::distancesFrom(sim.maze, exitPos.x, exitPos.y);

    std::vector<MinotaurCandidate> candidates;

    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            if (!sim.maze.hasCell(x, y))
            {
                continue;
            }

            const CellPos pos{x, y};

            if (pos == playerPos || pos == enterPos || pos == exitPos)
            {
                continue;
            }

            if (sim.hasEntityAt(pos))
            {
                continue;
            }

            const int playerDistance = MazeTraversal::distanceAt(fromPlayer, width, height, x, y);

            if (playerDistance == MazeTraversal::Unreachable)
            {
                continue;
            }

            MinotaurCandidate candidate;
            candidate.pos = pos;
            candidate.playerDistance = playerDistance;
            candidate.exitDistance = MazeTraversal::distanceAt(fromExit, width, height, x, y);
            candidates.push_back(candidate);
        }
    }

    if (candidates.empty())
    {
        throw std::runtime_error("No valid cell available for Minotaur placement.");
    }

    int bestPlayerDistance = MazeTraversal::Unreachable;

    for (const MinotaurCandidate& candidate : candidates)
    {
        if (bestPlayerDistance == MazeTraversal::Unreachable
            || candidate.playerDistance > bestPlayerDistance)
        {
            bestPlayerDistance = candidate.playerDistance;
        }
    }

    int bestExitDistance = MazeTraversal::Unreachable;
    bool foundExitDistance = false;

    for (const MinotaurCandidate& candidate : candidates)
    {
        if (candidate.playerDistance != bestPlayerDistance)
        {
            continue;
        }

        if (candidate.exitDistance == MazeTraversal::Unreachable)
        {
            continue;
        }

        if (!foundExitDistance || candidate.exitDistance > bestExitDistance)
        {
            bestExitDistance = candidate.exitDistance;
            foundExitDistance = true;
        }
    }

    std::vector<CellPos> ties;

    for (const MinotaurCandidate& candidate : candidates)
    {
        if (candidate.playerDistance != bestPlayerDistance)
        {
            continue;
        }

        if (foundExitDistance && candidate.exitDistance != bestExitDistance)
        {
            continue;
        }

        ties.push_back(candidate.pos);
    }

    if (ties.empty())
    {
        throw std::runtime_error("No valid cell available for Minotaur placement.");
    }

    const int idx = rng.uniformInt(0, static_cast<int>(ties.size()) - 1);
    const CellPos pos = ties[idx];

    Entity& minotaur = addEntity(
        sim,
        EntityKind::Minotaur,
        "Minotaur",
        pos,
        true,   // canAct
        true    // blocksMovement
    );
    minotaur.hasChase = true;
}

CellPos SimGenerator::placeExitStair(
    SimState& sim,
    const CellPos& enterPos,
    const SimBuildConfig& config,
    RNG& rng
)
{
    std::vector<CellPos> candidates;

    for (int y = 0; y < sim.maze.height(); ++y)
    {
        for (int x = 0; x < sim.maze.width(); ++x)
        {
            const Cell& cell = sim.maze.cellAt(x, y);

            if (!isDeadEndCell(cell))
            {
                continue;
            }

            CellPos pos{x, y};

            if (sim.hasEntityAt(pos))
            {
                continue;
            }

            const int dx = std::abs(x - enterPos.x);
            const int dy = std::abs(y - enterPos.y);

            if (dx + dy < config.minExitManhattanDistance)
            {
                continue;
            }

            if (config.forbidExitSameAxis && (dx == 0 || dy == 0))
            {
                continue;
            }

            candidates.push_back(pos);
        }
    }

    if (candidates.empty())
    {
        throw std::runtime_error("No valid dead-end cells available for ExitStair placement.");
    }

    const int idx = rng.uniformInt(0, static_cast<int>(candidates.size()) - 1);
    const CellPos pos = candidates[idx];

    const Cell& cell = sim.maze.cellAt(pos.x, pos.y);
    const Direction openDirection = openDirectionForDeadEnd(cell);

    Entity& stair = addEntity(
        sim,
        EntityKind::ExitStair,
        "Exit Stair",
        pos,
        false,
        false
    );

    stair.position.facing = openDirection;

    return pos;
}

void SimGenerator::placeChests(SimState& sim, RNG& rng)
{
    EntityKind kinds[] = {
        EntityKind::Potion,
        EntityKind::PhaseStone,
        EntityKind::EnchantedHammer,
        EntityKind::JerichoHorn,
        EntityKind::CuriousLamp,
        EntityKind::SeersMirror,
        EntityKind::TeleportCharm,
        EntityKind::HasteAmulet,
        EntityKind::Compass
    };

    const int kindCount = 9;

    for (int i = kindCount - 1; i > 0; --i)
    {
        const int j = rng.uniformInt(0, i);
        std::swap(kinds[i], kinds[j]);
    }

    // 75% of the item-kind count, rounded up. Nine kinds means seven chests.
    const int chestCount = (kindCount * 3 + 3) / 4;

    for (int i = 0; i < chestCount; ++i)
    {
        std::vector<CellPos> candidates;

        for (int y = 0; y < sim.maze.height(); ++y)
        {
            for (int x = 0; x < sim.maze.width(); ++x)
            {
                if (!sim.maze.hasCell(x, y))
                {
                    continue;
                }

                const CellPos pos{x, y};

                if (sim.hasEntityAt(pos))
                {
                    continue;
                }

                candidates.push_back(pos);
            }
        }

        if (candidates.empty())
        {
            throw std::runtime_error("No valid cell available for chest placement.");
        }

        const int idx = rng.uniformInt(0, static_cast<int>(candidates.size()) - 1);
        Entity& chest = addEntity(
            sim,
            EntityKind::Chest,
            "Chest",
            candidates[idx],
            false,
            false
        );
        chest.hasItem = true;
        chest.item.kind = kinds[i];
    }
}

CellPos SimGenerator::randomActiveCell(const MazeState& maze, RNG& rng)
{
    std::vector<CellPos> candidates;

    for (int y = 0; y < maze.height(); ++y)
    {
        for (int x = 0; x < maze.width(); ++x)
        {
            const Cell& c = maze.cellAt(x, y);

            if (c.active)
            {
                candidates.push_back(CellPos{x, y});
            }
        }
    }

    if (candidates.empty())
    {
        throw std::runtime_error("No active cells available for placement.");
    }

    const int idx = rng.uniformInt(0, static_cast<int>(candidates.size()) - 1);
    return candidates[idx];
}

Entity& SimGenerator::addEntity(
    SimState& sim,
    EntityKind kind,
    const std::string& label,
    const CellPos& pos,
    bool canAct,
    bool blocksMovement
)
{
    Entity e;

    e.id = nextEntityId(sim);
    e.kind = kind;
    e.label = label;
    e.position.cell = pos;
    e.canAct = canAct;
    e.blocksMovement = blocksMovement;
    e.active = true;

    sim.entities.push_back(e);
    return sim.entities.back();
}

Entity::Id SimGenerator::nextEntityId(SimState& sim)
{
    return static_cast<Entity::Id>(sim.entities.size() + 1);
}

} // namespace minotaur::simulation