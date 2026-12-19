#include <string>
#include <vector>

#include "raylib.h"
#define RAYGUI_IMPLEMENTATION
#include "third_party/raygui/src/raygui.h"

#include "core/RNG.hpp"

#include "simulation/Play.hpp"
#include "simulation/PlayTypes.hpp"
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
        Play play{};

        bool stepMode = false;

        std::string statusText = "Ready.";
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

    void printGenerationSteps(const HarnessState& state)
    {
        if (!state.stepMode)
        {
            return;
        }

        for (const MazeStep& step : state.play.steps)
        {
            MazeStepPrinter::printStep(step);
        }
    }

    void applyGenerateStatus(HarnessState& state, const GenerateResult& result, bool escaped)
    {
        if (!result.ok)
        {
            state.statusText = std::string("Generation failed: ") + result.error;
            return;
        }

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

        printGenerationSteps(state);
    }

    void tryRegenerate(HarnessState& state, minotaur::RNG& rng)
    {
        std::string validationError;
        if (!validateDraftConfig(state.draftConfig, validationError))
        {
            state.statusText = validationError;
            return;
        }

        const GenerateResult result = state.play.generate(state.draftConfig, rng, false);
        applyGenerateStatus(state, result, false);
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

    SightRadii sightFromLantern(const LanternConfig& lantern)
    {
        SightRadii sight;
        sight.clearRadius = lantern.clearRadius;
        sight.dimRadius = lantern.dimRadius;
        return sight;
    }

    LanternConfig playerLantern(const Play& play, const LanternConfig& base)
    {
        LanternConfig lantern = base;
        lantern.clearRadius += play.lanternClearBonus();
        lantern.dimRadius += play.lanternDimBonus();
        return lantern;
    }

    std::string minotaurGridStatus(const Play& play)
    {
        CellPos pos;
        if (!play.tryGetMinotaurPos(pos))
        {
            return "The Seer's Mirror finds no Minotaur.";
        }

        return "Minotaur at ("
            + std::to_string(pos.x)
            + ", "
            + std::to_string(pos.y)
            + ").";
    }

    std::string exitGridStatus(const Play& play)
    {
        CellPos pos;
        if (!play.tryGetExitPos(pos))
        {
            return "The Compass finds no exit.";
        }

        return "Exit at ("
            + std::to_string(pos.x)
            + ", "
            + std::to_string(pos.y)
            + ").";
    }

    std::string revealStatus(const Play& play)
    {
        std::string text;
        if (play.seerActive())
        {
            text = minotaurGridStatus(play);
        }

        if (play.compassActive())
        {
            if (!text.empty())
            {
                text += "\n";
            }
            text += exitGridStatus(play);
        }

        return text;
    }

    const char* pickupStatus(minotaur::EntityKind kind)
    {
        switch (kind)
        {
            case minotaur::EntityKind::Potion:
                return "You picked up a Potion. Press 1 to drink it.";
            case minotaur::EntityKind::PhaseStone:
                return "You picked up a Phase Stone. Press 2 to ready it.";
            case minotaur::EntityKind::EnchantedHammer:
                return "You picked up an Enchanted Hammer. Press 3 to use it.";
            case minotaur::EntityKind::JerichoHorn:
                return "You picked up a Jericho Horn. Press 4 to use it.";
            case minotaur::EntityKind::CuriousLamp:
                return "You picked up a Curious Lamp. Press 5 to use it.";
            case minotaur::EntityKind::SeersMirror:
                return "You picked up a Seer's Mirror. Press 6 to use it.";
            case minotaur::EntityKind::TeleportCharm:
                return "You picked up a Teleport Charm. Press 7 to arm it.";
            case minotaur::EntityKind::HasteAmulet:
                return "You picked up a Haste Amulet. Press 8 to use it.";
            case minotaur::EntityKind::Compass:
                return "You picked up a Compass. Press 9 to use it.";
            default:
                return nullptr;
        }
    }

    void applyAftermathStatus(HarnessState& state, const AftermathResult& after)
    {
        if (after.lost)
        {
            state.statusText = "The Minotaur caught you.";
            return;
        }

        if (after.potionFaded)
        {
            state.statusText = "The potion fades. The Minotaur takes one step.";
            return;
        }

        if (after.potionTicked)
        {
            state.statusText = "Potion: " + std::to_string(after.potionStepsRemaining)
                + " steps before the Minotaur moves.";
            return;
        }

        if (after.hasteWaiting)
        {
            state.statusText = "Haste: one more step before the Minotaur moves.";
            return;
        }

        if (after.hasteMinotaurStep)
        {
            state.statusText = "The Minotaur takes one step.";
        }
    }

    void applyMoveStatus(HarnessState& state, const MoveResult& result)
    {
        if (!result.attempted)
        {
            return;
        }

        if (result.teleportFailed)
        {
            state.statusText = "The Teleport Charm finds no open cell that way.";
            return;
        }

        if (result.blocked)
        {
            return;
        }

        if (result.seerEnded)
        {
            state.statusText = "The mirror goes dark.";
        }

        if (result.compassEnded)
        {
            state.statusText = result.seerEnded
                ? "The mirror goes dark. The compass goes dark."
                : "The compass goes dark.";
        }

        if (result.phaseSpent)
        {
            state.statusText = "The Phase Stone is spent. The wall stays closed.";
        }

        if (result.teleported)
        {
            state.statusText = "You teleported "
                + std::to_string(result.teleportMoved)
                + (result.teleportMoved == 1 ? " cell " : " cells ")
                + directionName(result.direction)
                + ".";
        }

        if (result.pickup.granted)
        {
            const char* pickup = pickupStatus(result.pickup.kind);
            if (pickup != nullptr)
            {
                state.statusText = pickup;
            }
        }

        if (result.escaped || result.generateFailed)
        {
            GenerateResult generated;
            generated.ok = result.escaped;
            generated.error = result.generateError;
            applyGenerateStatus(state, generated, true);
            return;
        }

        applyAftermathStatus(state, result.after);
    }

    void tryPlayerTurn(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.play.isLost() || !state.play.hasGeneratedMaze || state.play.currentWallPick() != WallPick::None)
        {
            return;
        }

        Direction direction = Direction::South;
        if (!readMoveDirection(direction))
        {
            return;
        }

        const MoveResult result = state.play.tryPlayerMove(direction, rng, sightFromLantern(lantern));
        applyMoveStatus(state, result);
    }

    void applyWallPickStatus(HarnessState& state, const WallPickResult& result)
    {
        if (result.outcome == WallPickOutcome::RejectedClosed)
        {
            state.statusText = "That side is already closed. Choose an open side.";
            return;
        }

        if (result.outcome == WallPickOutcome::RejectedOpen)
        {
            state.statusText = "That side is already open. Choose a closed wall.";
            return;
        }

        if (result.outcome != WallPickOutcome::Applied)
        {
            return;
        }

        if (result.pick == WallPick::Hammer)
        {
            state.statusText = std::string("You placed a wall to the ") + directionName(result.direction) + ".";
        }
        else if (result.pick == WallPick::Horn)
        {
            state.statusText = std::string("You removed the wall to the ") + directionName(result.direction) + ".";
        }

        if (result.after.lost)
        {
            state.statusText = "The Minotaur caught you.";
        }
    }

    void tryWallPick(HarnessState& state, minotaur::RNG& rng, const LanternConfig& lantern)
    {
        if (state.play.isLost() || !state.play.hasGeneratedMaze || state.play.currentWallPick() == WallPick::None)
        {
            return;
        }

        if (IsKeyPressed(KEY_ESCAPE))
        {
            state.play.cancelWallPick();
            state.statusText = "Wall choice cancelled.";
            return;
        }

        Direction direction = Direction::South;
        if (!readMoveDirection(direction))
        {
            return;
        }

        const WallPickResult result = state.play.applyWallPick(direction, rng, sightFromLantern(lantern));
        applyWallPickStatus(state, result);
    }

    bool readHeldItem(HeldItem& outItem)
    {
        if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1))
        {
            outItem = HeldItem::Potion;
            return true;
        }

        if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2))
        {
            outItem = HeldItem::PhaseStone;
            return true;
        }

        if (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3))
        {
            outItem = HeldItem::Hammer;
            return true;
        }

        if (IsKeyPressed(KEY_FOUR) || IsKeyPressed(KEY_KP_4))
        {
            outItem = HeldItem::Horn;
            return true;
        }

        if (IsKeyPressed(KEY_FIVE) || IsKeyPressed(KEY_KP_5))
        {
            outItem = HeldItem::Lamp;
            return true;
        }

        if (IsKeyPressed(KEY_SIX) || IsKeyPressed(KEY_KP_6))
        {
            outItem = HeldItem::Mirror;
            return true;
        }

        if (IsKeyPressed(KEY_SEVEN) || IsKeyPressed(KEY_KP_7))
        {
            outItem = HeldItem::Teleport;
            return true;
        }

        if (IsKeyPressed(KEY_EIGHT) || IsKeyPressed(KEY_KP_8))
        {
            outItem = HeldItem::Haste;
            return true;
        }

        if (IsKeyPressed(KEY_NINE) || IsKeyPressed(KEY_KP_9))
        {
            outItem = HeldItem::Compass;
            return true;
        }

        return false;
    }

    void applyUseItemStatus(HarnessState& state, const UseItemResult& result)
    {
        if (result.outcome == UseItemOutcome::Ignored)
        {
            return;
        }

        if (result.outcome == UseItemOutcome::NotHolding)
        {
            switch (result.item)
            {
                case HeldItem::Potion:
                    state.statusText = "You are not holding a Potion.";
                    return;
                case HeldItem::PhaseStone:
                    state.statusText = "You are not holding a Phase Stone.";
                    return;
                case HeldItem::Hammer:
                    state.statusText = "You are not holding an Enchanted Hammer.";
                    return;
                case HeldItem::Horn:
                    state.statusText = "You are not holding a Jericho Horn.";
                    return;
                case HeldItem::Lamp:
                    state.statusText = "You are not holding a Curious Lamp.";
                    return;
                case HeldItem::Mirror:
                    state.statusText = "You are not holding a Seer's Mirror.";
                    return;
                case HeldItem::Teleport:
                    state.statusText = "You are not holding a Teleport Charm.";
                    return;
                case HeldItem::Haste:
                    state.statusText = "You are not holding a Haste Amulet.";
                    return;
                case HeldItem::Compass:
                    state.statusText = "You are not holding a Compass.";
                    return;
            }

            return;
        }

        if (result.outcome == UseItemOutcome::BeganWallPick)
        {
            state.statusText = (result.item == HeldItem::Hammer)
                ? "Hammer: choose an open side with arrows or WASD. Esc cancels."
                : "Horn: choose a closed wall with arrows or WASD. Esc cancels.";
            return;
        }

        if (result.outcome == UseItemOutcome::HasteAlreadyActive)
        {
            state.statusText = "Haste is already set. Turns stay two steps, then one Minotaur step.";
            return;
        }

        switch (result.item)
        {
            case HeldItem::Potion:
                state.statusText = "You drank the Potion. Take four steps before the Minotaur moves.";
                return;
            case HeldItem::PhaseStone:
                state.statusText = "Phase Stone ready. The next step may cross one closed wall.";
                return;
            case HeldItem::Lamp:
                state.statusText = "The Curious Lamp burns brighter for the rest of this maze.";
                return;
            case HeldItem::Mirror:
                state.statusText = minotaurGridStatus(state.play);
                return;
            case HeldItem::Teleport:
                state.statusText = result.teleportAfterPhase
                    ? "Teleport Charm ready. It follows the Phase Stone step."
                    : "Teleport Charm ready. The next arrow or WASD chooses a direction.";
                return;
            case HeldItem::Haste:
                state.statusText = result.hasteDuringPotion
                    ? "Haste is set. After the potion, you take two steps for each Minotaur step."
                    : "Haste is set for this maze. Take two steps, then the Minotaur takes one.";
                return;
            case HeldItem::Compass:
                state.statusText = exitGridStatus(state.play);
                return;
            default:
                return;
        }
    }

    void tryUseItem(HarnessState& state)
    {
        if (state.play.isLost() || !state.play.hasGeneratedMaze || state.play.currentWallPick() != WallPick::None)
        {
            return;
        }

        HeldItem item = HeldItem::Potion;
        if (!readHeldItem(item))
        {
            return;
        }

        const UseItemResult result = state.play.tryUseItem(item);
        applyUseItemStatus(state, result);
    }

    void drawHeldItems(const HarnessState& state)
    {
        const Entity* player = state.play.playerEntity();
        const Inventory* inventory = (player != nullptr && player->hasInventory)
            ? &player->inventory
            : nullptr;
        const PlayerState* playerState = (player != nullptr && player->hasPlayerState)
            ? &player->playerState
            : nullptr;
        const int x = MAZE_ORIGIN_X;
        const int y = MAZE_ORIGIN_Y + state.play.sim.maze.height() * MazeRenderer::CELL_SIZE + 12;

        std::string line = "Held:";
        if (inventory != nullptr && inventory->hasPotion)
        {
            line += "  [1] Potion";
        }
        if (inventory != nullptr && inventory->hasPhaseStone)
        {
            line += "  [2] Phase Stone";
        }
        if (inventory != nullptr && inventory->hasHammer)
        {
            line += "  [3] Enchanted Hammer";
        }
        if (inventory != nullptr && inventory->hasHorn)
        {
            line += "  [4] Jericho Horn";
        }

        std::string more;
        if (inventory != nullptr && inventory->hasLamp)
        {
            more += "  [5] Curious Lamp";
        }
        if (inventory != nullptr && inventory->hasMirror)
        {
            more += "  [6] Seer's Mirror";
        }
        if (inventory != nullptr && inventory->hasTeleport)
        {
            more += "  [7] Teleport Charm";
        }
        if (inventory != nullptr && inventory->hasHaste)
        {
            more += "  [8] Haste Amulet";
        }
        if (inventory != nullptr && inventory->hasCompass)
        {
            more += "  [9] Compass";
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

        if (playerState != nullptr && playerState->phaseArmed)
        {
            DrawText("Phase Stone ready.", x, hintY, 20, Color{70, 170, 210, 255});
        }
        else if (playerState != nullptr && playerState->potionStepsRemaining > 0)
        {
            const std::string potionLine =
                "Potion steps left: " + std::to_string(playerState->potionStepsRemaining);
            DrawText(potionLine.c_str(), x, hintY, 20, Color{180, 40, 40, 255});
        }
        else if (playerState != nullptr && playerState->wallPick != WallPick::None)
        {
            DrawText("Choose a wall side with arrows or WASD.", x, hintY, 20, Color{210, 175, 55, 255});
        }
        else if (playerState != nullptr && playerState->hasteActive)
        {
            DrawText("Haste: two steps, then the Minotaur.", x, hintY, 20, Color{50, 170, 90, 255});
        }
        else if (playerState != nullptr && playerState->teleportArmed)
        {
            DrawText("Teleport Charm ready.", x, hintY, 20, Color{140, 90, 200, 255});
        }
        else if (playerState != nullptr && playerState->lanternClearBonus > 0)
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

        if (state.play.hasGeneratedMaze)
        {
            mazeRenderer.drawMaze(state.play.sim.maze, MAZE_ORIGIN_X, MAZE_ORIGIN_Y);

            CellPos playerPos;
            if (state.play.tryGetPlayerPos(playerPos))
            {
                const LanternConfig sight = playerLantern(state.play, lanternConfig);
                entityRenderer.drawEntities(
                    state.play.sim.entities,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    playerPos,
                    sight
                );
                shaderRenderer.draw(
                    state.play.sim.maze,
                    playerPos,
                    MAZE_ORIGIN_X,
                    MAZE_ORIGIN_Y,
                    sight
                );
            }

            drawHeldItems(state);
        }

        const std::string revealed = revealStatus(state.play);
        const std::string panelStatus = revealed.empty()
            ? state.statusText
            : revealed;

        const MazePanel::Result panelResult =
            panel.draw(state.draftConfig, state.play.activeConfig, panelStatus, state.stepMode);

        if (panelResult.generatePressed)
        {
            tryRegenerate(state, rng);
        }

        if (state.play.hasGeneratedMaze && state.play.isLost())
        {
            drawLossBanner(state.play.sim);
        }

        EndDrawing();
    }

    CloseWindow();
    return 0;
}
