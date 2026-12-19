#include <cstddef>
#include <exception>
#include <string>
#include <vector>

#include "raylib.h"
#define RAYGUI_IMPLEMENTATION
#include "third_party/raygui/src/raygui.h"

#include "core/RNG.hpp"

#include "simulation/SimBuildConfig.hpp"
#include "simulation/SimGenerator.hpp"
#include "simulation/SimState.hpp"

#include "simulation/CellPos.hpp"
#include "visualization/ShaderRenderer.hpp"

#include "visualization/EntityRenderer.hpp"
#include "visualization/MazePanel.hpp"
#include "visualization/MazeRenderer.hpp"

#include "world/Cell.hpp"
#include "world/MazeBuildConfig.hpp"
#include "world/MazeStep.hpp"
#include "world/MazeStepPrinter.hpp"
#include "world/MazeTraversal.hpp"

#include "entities/entity.hpp"

using namespace minotaur::world;
using namespace minotaur::visualization;
using namespace minotaur::simulation;

namespace
{
    constexpr int SCREEN_WIDTH = 1500;
    constexpr int SCREEN_HEIGHT = 950;

    constexpr int MAZE_ORIGIN_X = MazePanel::PANEL_X + MazePanel::PANEL_WIDTH + 24;
    constexpr int MAZE_ORIGIN_Y = 24;

    constexpr int POTION_FREE_STEPS = 4;
    constexpr int TELEPORT_RANGE = 3;

    enum class WallPick
    {
        None,
        Hammer,
        Horn
    };

    struct HarnessState
    {
        MazeBuildConfig draftConfig{};
        MazeBuildConfig activeConfig{};
        SimState activeSim{};

        std::vector<MazeStep> steps{};
        bool stepMode = false;

        std::string statusText = "Ready.";
        bool hasGeneratedMaze = false;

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
        bool phaseArmed = false;
        bool teleportArmed = false;
        bool seerActive = false;
        bool hasteActive = false;
        int hasteStepsInPair = 0;
        int potionStepsRemaining = 0;
        int lanternClearBonus = 0;
        int lanternDimBonus = 0;
        WallPick wallPick = WallPick::None;
    };

    bool validateDraftConfig(const MazeBuildConfig& config, std::string& outError)
    {
        if (config.backingWidth <= 0 || config.backingHeight <= 0)
        {
            outError = "Backing grid dimensions must be greater than 0.";
            return false;
        }

        if (config.mazeWidth <= 0 || config.mazeHeight <= 0)
        {
            outError = "Maze dimensions must be greater than 0.";
            return false;
        }

        if (config.mazeWidth > config.backingWidth || config.mazeHeight > config.backingHeight)
        {
            outError = "Maze dimensions cannot exceed backing grid dimensions.";
            return false;
        }

        if (((config.backingWidth - config.mazeWidth) % 2) != 0)
        {
            outError = "Backing width minus maze width must be even.";
            return false;
        }

        if (((config.backingHeight - config.mazeHeight) % 2) != 0)
        {
            outError = "Backing height minus maze height must be even.";
            return false;
        }

        outError.clear();
        return true;
    }

    bool tryGetPlayerPos(const SimState& sim, CellPos& outPos)
    {
        for (const EntityRecord& entity : sim.entities)
        {
            if (entity.active && entity.kind == minotaur::EntityKind::Player)
            {
                outPos = entity.pos;
                return true;
            }
        }

        return false;
    }

    EntityRecord* findActiveKind(SimState& sim, minotaur::EntityKind kind)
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

    bool cellHasActiveKind(const SimState& sim, const CellPos& pos, minotaur::EntityKind kind)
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

    bool isFloorItem(minotaur::EntityKind kind)
    {
        return kind == minotaur::EntityKind::Potion
            || kind == minotaur::EntityKind::PhaseStone
            || kind == minotaur::EntityKind::EnchantedHammer
            || kind == minotaur::EntityKind::JerichoHorn
            || kind == minotaur::EntityKind::CuriousLamp
            || kind == minotaur::EntityKind::SeersMirror
            || kind == minotaur::EntityKind::TeleportCharm
            || kind == minotaur::EntityKind::HasteAmulet;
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

    const char* directionName(Direction direction)
    {
        switch (direction)
        {
            case Direction::North: return "north";
            case Direction::East:  return "east";
            case Direction::South: return "south";
            case Direction::West:  return "west";
        }

        return "south";
    }

    void clearHeldItems(HarnessState& state)
    {
        state.hasPotion = false;
        state.hasPhaseStone = false;
        state.hasHammer = false;
        state.hasHorn = false;
        state.hasLamp = false;
        state.hasMirror = false;
        state.hasTeleport = false;
        state.hasHaste = false;
        state.phaseArmed = false;
        state.teleportArmed = false;
        state.seerActive = false;
        state.potionStepsRemaining = 0;
        state.hasteActive = false;
        state.hasteStepsInPair = 0;
        state.lanternClearBonus = 0;
        state.lanternDimBonus = 0;
        state.wallPick = WallPick::None;
    }

    void resetMinotaurSearch(HarnessState& state)
    {
        state.minotaurChasing = false;
        state.hasLastKnown = false;
        state.lastKnown = {};
        state.hasMinotaurPrevious = false;
        state.minotaurPrevious = {};
    }

    void resetRun(HarnessState& state)
    {
        state.lost = false;
        resetMinotaurSearch(state);
        clearHeldItems(state);

        const int width = state.activeSim.maze.width();
        const int height = state.activeSim.maze.height();
        state.minotaurVisited.assign(
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height),
            0
        );

        for (const EntityRecord& entity : state.activeSim.entities)
        {
            if (!entity.active || entity.kind != minotaur::EntityKind::Minotaur)
            {
                continue;
            }

            const std::size_t index =
                static_cast<std::size_t>(entity.pos.y) * static_cast<std::size_t>(width)
                + static_cast<std::size_t>(entity.pos.x);

            if (index < state.minotaurVisited.size())
            {
                state.minotaurVisited[index] = 1;
            }

            break;
        }
    }

    void generateMaze(
        HarnessState& state,
        minotaur::RNG& rng,
        const MazeBuildConfig& mazeConfig,
        bool escaped,
        bool discardOnFailure
    )
    {
        try
        {
            std::vector<MazeStep> steps;
            SimBuildConfig simConfig;
            simConfig.maze = mazeConfig;

            SimState next = SimGenerator::generate(simConfig, rng, steps);

            state.steps = std::move(steps);
            state.activeSim = std::move(next);
            state.activeConfig = mazeConfig;
            state.hasGeneratedMaze = true;
            resetRun(state);

            if (escaped)
            {
                state.statusText = "You reached the exit. A new maze has been generated.";
            }
            else
            {
                state.statusText = state.stepMode
                    ? "Generation successful. \n Step mode enabled."
                    : "Generation successful.\n  Instant mode enabled.";
            }

            if (state.stepMode)
            {
                for (const MazeStep& step : state.steps)
                {
                    MazeStepPrinter::printStep(step);
                }
            }
        }
        catch (const std::exception& ex)
        {
            if (discardOnFailure)
            {
                state.steps.clear();
                state.activeSim = SimState{};
                state.hasGeneratedMaze = false;
                state.lost = false;
                resetMinotaurSearch(state);
                clearHeldItems(state);
                state.minotaurVisited.clear();
            }

            state.statusText = std::string("Generation failed: ") + ex.what();
        }
    }

    void tryRegenerate(HarnessState& state, minotaur::RNG& rng)
    {
        std::string validationError;
        if (!validateDraftConfig(state.draftConfig, validationError))
        {
            state.statusText = validationError;
            return;
        }

        generateMaze(state, rng, state.draftConfig, false, false);
    }

    bool minotaurHasVisited(const HarnessState& state, const CellPos& pos)
    {
        const int width = state.activeSim.maze.width();
        const int height = state.activeSim.maze.height();

        if (pos.x < 0 || pos.y < 0 || pos.x >= width || pos.y >= height)
        {
            return true;
        }

        const std::size_t index =
            static_cast<std::size_t>(pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(pos.x);

        if (index >= state.minotaurVisited.size())
        {
            return false;
        }

        return state.minotaurVisited[index] != 0;
    }

    void markMinotaurVisited(HarnessState& state, const CellPos& pos)
    {
        const int width = state.activeSim.maze.width();
        const std::size_t index =
            static_cast<std::size_t>(pos.y) * static_cast<std::size_t>(width)
            + static_cast<std::size_t>(pos.x);

        if (index < state.minotaurVisited.size())
        {
            state.minotaurVisited[index] = 1;
        }
    }

    bool readMoveDirection(Direction& outDirection)
    {
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W))
        {
            outDirection = Direction::North;
            return true;
        }

        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_D))
        {
            outDirection = Direction::East;
            return true;
        }

        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S))
        {
            outDirection = Direction::South;
            return true;
        }

        if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_A))
        {
            outDirection = Direction::West;
            return true;
        }

        return false;
    }

    bool minotaurSeesPlayer(
        const CellPos& minotaurPos,
        const CellPos& playerPos,
        const LanternConfig& lantern
    )
    {
        return lanternShade(playerPos.x - minotaurPos.x, playerPos.y - minotaurPos.y, lantern)
            != LanternShade::Dark;
    }

    void rememberIfSeen(
        HarnessState& state,
        const CellPos& minotaurPos,
        const CellPos& playerPos,
        const LanternConfig& lantern
    )
    {
        if (!minotaurSeesPlayer(minotaurPos, playerPos, lantern))
        {
            return;
        }

        state.minotaurChasing = true;
        state.hasLastKnown = true;
        state.lastKnown = playerPos;
    }

    // Shortest-path step toward the stored cell. Direction order breaks ties.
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

    // Open corridors only. Does not read the player position.
    bool chooseSearchStep(
        const MazeState& maze,
        const CellPos& from,
        const HarnessState& state,
        minotaur::RNG& rng,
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

            if (!minotaurHasVisited(state, next))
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
                if (!state.hasMinotaurPrevious || next != state.minotaurPrevious)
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

    void loseRun(HarnessState& state)
    {
        state.lost = true;
        state.wallPick = WallPick::None;
        state.seerActive = false;
        state.statusText = "The Minotaur caught you.";
    }

    void finishChaseIfArrived(HarnessState& state, const CellPos& minotaurPos, const CellPos& playerPos)
    {
        if (!state.minotaurChasing || !state.hasLastKnown)
        {
            return;
        }

        if (minotaurPos != state.lastKnown)
        {
            return;
        }

        if (minotaurPos == playerPos)
        {
            return;
        }

        state.minotaurChasing = false;
        state.hasLastKnown = false;
        state.lastKnown = {};
    }

    void stepMinotaur(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        state.hasteStepsInPair = 0;

        EntityRecord* minotaur = findActiveKind(state.activeSim, minotaur::EntityKind::Minotaur);
        EntityRecord* player = findActiveKind(state.activeSim, minotaur::EntityKind::Player);

        if (minotaur == nullptr || player == nullptr)
        {
            return;
        }

        rememberIfSeen(state, minotaur->pos, player->pos, lantern);

        if (minotaur->pos == player->pos)
        {
            loseRun(state);
            return;
        }

        finishChaseIfArrived(state, minotaur->pos, player->pos);

        CellPos next{};
        const bool hasStep = state.minotaurChasing && state.hasLastKnown
            ? chooseChaseStep(state.activeSim.maze, minotaur->pos, state.lastKnown, next)
            : chooseSearchStep(state.activeSim.maze, minotaur->pos, state, rng, next);

        if (!hasStep)
        {
            return;
        }

        state.minotaurPrevious = minotaur->pos;
        state.hasMinotaurPrevious = true;
        minotaur->facing = facingToward(minotaur->pos, next);
        minotaur->pos = next;
        markMinotaurVisited(state, next);

        rememberIfSeen(state, minotaur->pos, player->pos, lantern);

        if (minotaur->pos == player->pos)
        {
            loseRun(state);
            return;
        }

        finishChaseIfArrived(state, minotaur->pos, player->pos);
    }

    void endSeerOnMove(HarnessState& state)
    {
        if (!state.seerActive)
        {
            return;
        }

        state.seerActive = false;
        state.statusText = "The mirror goes dark.";
    }

    std::string minotaurGridStatus(const HarnessState& state)
    {
        for (const EntityRecord& entity : state.activeSim.entities)
        {
            if (!entity.active || entity.kind != minotaur::EntityKind::Minotaur)
            {
                continue;
            }

            return "Minotaur at ("
                + std::to_string(entity.pos.x)
                + ", "
                + std::to_string(entity.pos.y)
                + ").";
        }

        return "The Seer's Mirror finds no Minotaur.";
    }

    // Open cells only, at most TELEPORT_RANGE. Stops before a closed wall,
    // an inactive cell, or the Minotaur. Does not enter those cells.
    int teleportDistance(
        const HarnessState& state,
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

            if (!MazeTraversal::tryStep(state.activeSim.maze, x, y, direction, nextX, nextY))
            {
                break;
            }

            if (cellHasActiveKind(state.activeSim, CellPos{nextX, nextY}, minotaur::EntityKind::Minotaur))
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

    LanternConfig playerLantern(const HarnessState& state, const LanternConfig& base)
    {
        LanternConfig lantern = base;
        lantern.clearRadius += state.lanternClearBonus;
        lantern.dimRadius += state.lanternDimBonus;
        return lantern;
    }

    void grantItem(HarnessState& state, minotaur::EntityKind kind)
    {
        switch (kind)
        {
            case minotaur::EntityKind::Potion:
                state.hasPotion = true;
                state.statusText = "You picked up a Potion. Press 1 to drink it.";
                break;
            case minotaur::EntityKind::PhaseStone:
                state.hasPhaseStone = true;
                state.statusText = "You picked up a Phase Stone. Press 2 to ready it.";
                break;
            case minotaur::EntityKind::EnchantedHammer:
                state.hasHammer = true;
                state.statusText = "You picked up an Enchanted Hammer. Press 3 to use it.";
                break;
            case minotaur::EntityKind::JerichoHorn:
                state.hasHorn = true;
                state.statusText = "You picked up a Jericho Horn. Press 4 to use it.";
                break;
            case minotaur::EntityKind::CuriousLamp:
                state.hasLamp = true;
                state.statusText = "You picked up a Curious Lamp. Press 5 to use it.";
                break;
            case minotaur::EntityKind::SeersMirror:
                state.hasMirror = true;
                state.statusText = "You picked up a Seer's Mirror. Press 6 to use it.";
                break;
            case minotaur::EntityKind::TeleportCharm:
                state.hasTeleport = true;
                state.statusText = "You picked up a Teleport Charm. Press 7 to arm it.";
                break;
            case minotaur::EntityKind::HasteAmulet:
                state.hasHaste = true;
                state.statusText = "You picked up a Haste Amulet. Press 8 to use it.";
                break;
            default:
                break;
        }
    }

    void pickupItemsAt(HarnessState& state, const CellPos& pos)
    {
        for (EntityRecord& entity : state.activeSim.entities)
        {
            if (!entity.active || entity.pos != pos)
            {
                continue;
            }

            if (entity.kind == minotaur::EntityKind::Chest)
            {
                const minotaur::EntityKind contained = entity.containedKind;
                entity.active = false;
                entity.containedKind = minotaur::EntityKind::Other;
                grantItem(state, contained);
                continue;
            }

            if (!isFloorItem(entity.kind))
            {
                continue;
            }

            entity.active = false;
            grantItem(state, entity.kind);
        }
    }

    void afterPlayerAction(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.potionStepsRemaining > 0)
        {
            --state.potionStepsRemaining;

            if (state.potionStepsRemaining > 0)
            {
                state.statusText = "Potion: " + std::to_string(state.potionStepsRemaining)
                    + " steps before the Minotaur moves.";
                return;
            }

            state.statusText = "The potion fades. The Minotaur takes one step.";
        }
        else if (state.hasteActive)
        {
            ++state.hasteStepsInPair;

            if (state.hasteStepsInPair < 2)
            {
                state.statusText = "Haste: one more step before the Minotaur moves.";
                return;
            }

            state.statusText = "The Minotaur takes one step.";
        }

        stepMinotaur(state, rng, lantern);
    }

    void tryPlayerTurn(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.lost || !state.hasGeneratedMaze || state.wallPick != WallPick::None)
        {
            return;
        }

        Direction direction = Direction::South;
        if (!readMoveDirection(direction))
        {
            return;
        }

        EntityRecord* player = findActiveKind(state.activeSim, minotaur::EntityKind::Player);
        if (player == nullptr)
        {
            return;
        }

        if (state.teleportArmed && !state.phaseArmed)
        {
            state.teleportArmed = false;

            CellPos landing = player->pos;
            const int moved = teleportDistance(state, player->pos, direction, landing);

            if (moved <= 0)
            {
                state.statusText = "The Teleport Charm finds no open cell that way.";
                return;
            }

            endSeerOnMove(state);
            player->facing = direction;
            player->pos = landing;
            state.statusText = "You teleported "
                + std::to_string(moved)
                + (moved == 1 ? " cell " : " cells ")
                + directionName(direction)
                + ".";
            pickupItemsAt(state, player->pos);

            if (cellHasActiveKind(state.activeSim, player->pos, minotaur::EntityKind::ExitStair))
            {
                generateMaze(state, rng, state.activeConfig, true, true);
                return;
            }

            afterPlayerAction(state, rng, lantern);
            return;
        }

        int nextX = 0;
        int nextY = 0;
        const bool stepped = state.phaseArmed
            ? MazeTraversal::tryPhaseStep(
                state.activeSim.maze,
                player->pos.x,
                player->pos.y,
                direction,
                nextX,
                nextY)
            : MazeTraversal::tryStep(
                state.activeSim.maze,
                player->pos.x,
                player->pos.y,
                direction,
                nextX,
                nextY);

        if (!stepped)
        {
            return;
        }

        endSeerOnMove(state);

        if (state.phaseArmed)
        {
            state.phaseArmed = false;
            state.statusText = "The Phase Stone is spent. The wall stays closed.";
        }

        player->facing = direction;
        player->pos = CellPos{nextX, nextY};
        pickupItemsAt(state, player->pos);

        if (cellHasActiveKind(state.activeSim, player->pos, minotaur::EntityKind::ExitStair))
        {
            generateMaze(state, rng, state.activeConfig, true, true);
            return;
        }

        afterPlayerAction(state, rng, lantern);
    }

    void beginWallPick(HarnessState& state, WallPick pick)
    {
        state.wallPick = pick;
        state.statusText = (pick == WallPick::Hammer)
            ? "Hammer: choose an open side with arrows or WASD. Esc cancels."
            : "Horn: choose a closed wall with arrows or WASD. Esc cancels.";
    }

    void applyWallPick(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern, Direction direction)
    {
        EntityRecord* player = findActiveKind(state.activeSim, minotaur::EntityKind::Player);
        if (player == nullptr)
        {
            state.wallPick = WallPick::None;
            return;
        }

        if (!state.activeSim.maze.hasCell(player->pos.x, player->pos.y))
        {
            state.wallPick = WallPick::None;
            return;
        }

        const Cell& cell = state.activeSim.maze.cellAt(player->pos.x, player->pos.y);
        const bool closed = wallIsClosed(cell, direction);

        if (state.wallPick == WallPick::Hammer)
        {
            if (closed)
            {
                state.statusText = "That side is already closed. Choose an open side.";
                return;
            }

            state.activeSim.maze.closeWall(player->pos.x, player->pos.y, direction);
            state.hasHammer = false;
            state.wallPick = WallPick::None;
            resetMinotaurSearch(state);
            state.statusText = std::string("You placed a wall to the ") + directionName(direction) + ".";
        }
        else if (state.wallPick == WallPick::Horn)
        {
            if (!closed)
            {
                state.statusText = "That side is already open. Choose a closed wall.";
                return;
            }

            state.activeSim.maze.openWall(player->pos.x, player->pos.y, direction);
            state.hasHorn = false;
            state.wallPick = WallPick::None;
            resetMinotaurSearch(state);
            state.statusText = std::string("You removed the wall to the ") + directionName(direction) + ".";
        }
        else
        {
            state.wallPick = WallPick::None;
            return;
        }

        if (state.potionStepsRemaining > 0)
        {
            return;
        }

        stepMinotaur(state, rng, lantern);
    }

    void tryWallPick(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.lost || !state.hasGeneratedMaze || state.wallPick == WallPick::None)
        {
            return;
        }

        if (IsKeyPressed(KEY_ESCAPE))
        {
            state.wallPick = WallPick::None;
            state.statusText = "Wall choice cancelled.";
            return;
        }

        Direction direction = Direction::South;
        if (!readMoveDirection(direction))
        {
            return;
        }

        applyWallPick(state, rng, lantern, direction);
    }

    void tryUseItem(HarnessState& state)
    {
        if (state.lost || !state.hasGeneratedMaze || state.wallPick != WallPick::None)
        {
            return;
        }

        if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1))
        {
            if (!state.hasPotion)
            {
                state.statusText = "You are not holding a Potion.";
                return;
            }

            state.hasPotion = false;
            state.potionStepsRemaining = POTION_FREE_STEPS;
            state.statusText = "You drank the Potion. Take four steps before the Minotaur moves.";
            return;
        }

        if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2))
        {
            if (!state.hasPhaseStone)
            {
                state.statusText = "You are not holding a Phase Stone.";
                return;
            }

            state.hasPhaseStone = false;
            state.phaseArmed = true;
            state.statusText = "Phase Stone ready. The next step may cross one closed wall.";
            return;
        }

        if (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3))
        {
            if (!state.hasHammer)
            {
                state.statusText = "You are not holding an Enchanted Hammer.";
                return;
            }

            beginWallPick(state, WallPick::Hammer);
            return;
        }

        if (IsKeyPressed(KEY_FOUR) || IsKeyPressed(KEY_KP_4))
        {
            if (!state.hasHorn)
            {
                state.statusText = "You are not holding a Jericho Horn.";
                return;
            }

            beginWallPick(state, WallPick::Horn);
            return;
        }

        if (IsKeyPressed(KEY_FIVE) || IsKeyPressed(KEY_KP_5))
        {
            if (!state.hasLamp)
            {
                state.statusText = "You are not holding a Curious Lamp.";
                return;
            }

            state.hasLamp = false;
            state.lanternClearBonus += 1;
            state.lanternDimBonus += 1;
            state.statusText = "The Curious Lamp burns brighter for the rest of this maze.";
            return;
        }

        if (IsKeyPressed(KEY_SIX) || IsKeyPressed(KEY_KP_6))
        {
            if (!state.hasMirror)
            {
                state.statusText = "You are not holding a Seer's Mirror.";
                return;
            }

            state.hasMirror = false;
            state.seerActive = true;
            state.statusText = minotaurGridStatus(state);
            return;
        }

        if (IsKeyPressed(KEY_SEVEN) || IsKeyPressed(KEY_KP_7))
        {
            if (!state.hasTeleport)
            {
                state.statusText = "You are not holding a Teleport Charm.";
                return;
            }

            state.hasTeleport = false;
            state.teleportArmed = true;
            state.statusText = state.phaseArmed
                ? "Teleport Charm ready. It follows the Phase Stone step."
                : "Teleport Charm ready. The next arrow or WASD chooses a direction.";
            return;
        }

        if (IsKeyPressed(KEY_EIGHT) || IsKeyPressed(KEY_KP_8))
        {
            if (!state.hasHaste)
            {
                state.statusText = "You are not holding a Haste Amulet.";
                return;
            }

            state.hasHaste = false;

            if (state.hasteActive)
            {
                state.statusText = "Haste is already set. Turns stay two steps, then one Minotaur step.";
                return;
            }

            state.hasteActive = true;
            state.hasteStepsInPair = 0;
            state.statusText = state.potionStepsRemaining > 0
                ? "Haste is set. After the potion, you take two steps for each Minotaur step."
                : "Haste is set for this maze. Take two steps, then the Minotaur takes one.";
            return;
        }
    }

    void drawHeldItems(const HarnessState& state)
    {
        const int x = MAZE_ORIGIN_X;
        const int y = MAZE_ORIGIN_Y + state.activeSim.maze.height() * MazeRenderer::CELL_SIZE + 12;

        std::string line = "Held:";
        if (state.hasPotion)
        {
            line += "  [1] Potion";
        }
        if (state.hasPhaseStone)
        {
            line += "  [2] Phase Stone";
        }
        if (state.hasHammer)
        {
            line += "  [3] Enchanted Hammer";
        }
        if (state.hasHorn)
        {
            line += "  [4] Jericho Horn";
        }

        std::string more;
        if (state.hasLamp)
        {
            more += "  [5] Curious Lamp";
        }
        if (state.hasMirror)
        {
            more += "  [6] Seer's Mirror";
        }
        if (state.hasTeleport)
        {
            more += "  [7] Teleport Charm";
        }
        if (state.hasHaste)
        {
            more += "  [8] Haste Amulet";
        }

        if (line == "Held:" && !more.empty())
        {
            line += more;
            more.clear();
        }
        else if (line == "Held:" && more.empty())
        {
            line += "  none";
        }

        DrawText(line.c_str(), x, y, 20, RAYWHITE);

        int hintY = y + 24;
        if (!more.empty())
        {
            DrawText(more.c_str(), x, y + 24, 20, RAYWHITE);
            hintY = y + 48;
        }

        if (state.phaseArmed)
        {
            DrawText("Phase Stone ready.", x, hintY, 20, Color{70, 170, 210, 255});
        }
        else if (state.potionStepsRemaining > 0)
        {
            const std::string potionLine =
                "Potion steps left: " + std::to_string(state.potionStepsRemaining);
            DrawText(potionLine.c_str(), x, hintY, 20, Color{180, 40, 40, 255});
        }
        else if (state.wallPick != WallPick::None)
        {
            DrawText("Choose a wall side with arrows or WASD.", x, hintY, 20, Color{210, 175, 55, 255});
        }
        else if (state.hasteActive)
        {
            DrawText("Haste: two steps, then the Minotaur.", x, hintY, 20, Color{50, 170, 90, 255});
        }
        else if (state.teleportArmed)
        {
            DrawText("Teleport Charm ready.", x, hintY, 20, Color{140, 90, 200, 255});
        }
        else if (state.lanternClearBonus > 0)
        {
            DrawText("Lantern widened for this maze.", x, hintY, 20, Color{240, 220, 120, 255});
        }
    }

    void drawLossBanner(const SimState& sim)
    {
        const char* message = "The Minotaur caught you.";
        const int fontSize = 28;
        const int textWidth = MeasureText(message, fontSize);
        const int barWidth = sim.maze.width() * MazeRenderer::CELL_SIZE;
        const int barHeight = 44;
        const int barX = MAZE_ORIGIN_X;
        const int barY = MAZE_ORIGIN_Y;

        DrawRectangle(barX, barY, barWidth, barHeight, Color{110, 16, 16, 230});

        int textX = barX + (barWidth - textWidth) / 2;
        if (textX < barX)
        {
            textX = barX;
        }

        DrawText(message, textX, barY + 8, fontSize, RAYWHITE);
    }

}

int main()
{
    HarnessState state;
    MazePanel panel;
    minotaur::RNG rng;

    state.draftConfig.backingWidth = 24;
    state.draftConfig.backingHeight = 19;
    state.draftConfig.mazeWidth = 12;
    state.draftConfig.mazeHeight = 9;
    state.draftConfig.shape = MazeShape::Rectangle;
    state.draftConfig.algorithm = MazeAlgorithm::Kruskal;

    panel.syncFromConfig(state.draftConfig);

    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Maze Harness");
    SetTargetFPS(60);

    MazeRenderer mazeRenderer;
    EntityRenderer entityRenderer;
    ShaderRenderer shaderRenderer;
    LanternConfig lanternConfig;

    tryRegenerate(state, rng);

    while (!WindowShouldClose())
    {
        tryWallPick(state, rng, lanternConfig);
        tryUseItem(state);
        tryPlayerTurn(state, rng, lanternConfig);

        BeginDrawing();
        ClearBackground(Color{20, 20, 20, 255});

        if (state.hasGeneratedMaze)
        {
            mazeRenderer.drawMaze(state.activeSim.maze, MAZE_ORIGIN_X, MAZE_ORIGIN_Y);

            CellPos playerPos;
            if (tryGetPlayerPos(state.activeSim, playerPos))
            {
                const LanternConfig sight = playerLantern(state, lanternConfig);
                entityRenderer.drawEntities(
                    state.activeSim.entities,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    playerPos,
                    sight
                );
                shaderRenderer.draw(
                    state.activeSim.maze,
                    playerPos,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    sight
                );
            }

            drawHeldItems(state);
        }

        const std::string panelStatus = state.seerActive
            ? minotaurGridStatus(state)
            : state.statusText;

        const MazePanel::Result panelResult =
            panel.draw(state.draftConfig, state.activeConfig, panelStatus, state.stepMode);

        if (panelResult.generatePressed)
        {
            tryRegenerate(state, rng);
        }

        if (state.hasGeneratedMaze && state.lost)
        {
            drawLossBanner(state.activeSim);
        }

        EndDrawing();
    }

    CloseWindow();
    return 0;
}
