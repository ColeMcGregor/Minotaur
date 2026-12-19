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
        bool hasMinotaurPrevious = false;
        CellPos minotaurPrevious{};
        std::vector<unsigned char> minotaurVisited{};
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

    void resetRun(HarnessState& state)
    {
        state.lost = false;
        state.minotaurChasing = false;
        state.hasMinotaurPrevious = false;
        state.minotaurPrevious = {};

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
                state.minotaurChasing = false;
                state.hasMinotaurPrevious = false;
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

    // Shortest-path step. Direction order breaks ties; search is the only RNG user.
    bool chooseChaseStep(
        const MazeState& maze,
        const CellPos& from,
        const CellPos& playerPos,
        CellPos& outPos
    )
    {
        const std::vector<int> distances = MazeTraversal::distancesFrom(maze, playerPos.x, playerPos.y);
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
        state.statusText = "The Minotaur caught you.";
    }

    void stepMinotaur(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        EntityRecord* minotaur = findActiveKind(state.activeSim, minotaur::EntityKind::Minotaur);
        EntityRecord* player = findActiveKind(state.activeSim, minotaur::EntityKind::Player);

        if (minotaur == nullptr || player == nullptr)
        {
            return;
        }

        if (!state.minotaurChasing && minotaurSeesPlayer(minotaur->pos, player->pos, lantern))
        {
            state.minotaurChasing = true;
        }

        if (minotaur->pos == player->pos)
        {
            loseRun(state);
            return;
        }

        CellPos next{};
        const bool hasStep = state.minotaurChasing
            ? chooseChaseStep(state.activeSim.maze, minotaur->pos, player->pos, next)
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

        if (minotaur->pos == player->pos)
        {
            loseRun(state);
        }
    }

    void tryPlayerTurn(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.lost || !state.hasGeneratedMaze)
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

        int nextX = 0;
        int nextY = 0;

        if (!MazeTraversal::tryStep(
                state.activeSim.maze,
                player->pos.x,
                player->pos.y,
                direction,
                nextX,
                nextY))
        {
            return;
        }

        player->facing = direction;
        player->pos = CellPos{nextX, nextY};

        if (cellHasActiveKind(state.activeSim, player->pos, minotaur::EntityKind::ExitStair))
        {
            generateMaze(state, rng, state.activeConfig, true, true);
            return;
        }

        stepMinotaur(state, rng, lantern);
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
        tryPlayerTurn(state, rng, lanternConfig);

        BeginDrawing();
        ClearBackground(Color{20, 20, 20, 255});

        if (state.hasGeneratedMaze)
        {
            mazeRenderer.drawMaze(state.activeSim.maze, MAZE_ORIGIN_X, MAZE_ORIGIN_Y);

            CellPos playerPos;
            if (tryGetPlayerPos(state.activeSim, playerPos))
            {
                entityRenderer.drawEntities(
                    state.activeSim.entities,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    playerPos,
                    lanternConfig
                );
                shaderRenderer.draw(
                    state.activeSim.maze,
                    playerPos,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    lanternConfig
                );
            }
        }

        const MazePanel::Result panelResult =
            panel.draw(state.draftConfig, state.activeConfig, state.statusText, state.stepMode);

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