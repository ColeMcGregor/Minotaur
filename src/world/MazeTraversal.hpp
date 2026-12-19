#pragma once

#include <vector>

#include "world/Cell.hpp"
#include "world/MazeState.hpp"

namespace minotaur::world {

/**
 * @brief Breadth-first distances through open cardinal walls.
 *
 * Inactive cells and out-of-bounds cells are not traversable. A closed wall
 * blocks the step in that direction. The start cell is distance 0. Every cell
 * that cannot be reached stays Unreachable, which is distinct from any distance.
 *
 * Coordinates only: this type does not know about simulation entities.
 *
 * @author @Cole_McGregor
 * @date 2026-12-16
 * @version 1.0.0
 * @copyright Copyright (c) 2025 Cole McGregor
 */
class MazeTraversal
{
public:
    static constexpr int Unreachable = -1;

    // One cardinal step through an open wall onto an active in-bounds cell.
    static bool tryStep(
        const MazeState& maze,
        int x,
        int y,
        Direction direction,
        int& outX,
        int& outY
    );

    // One cardinal step onto an active in-bounds cell. Closed walls do not block.
    static bool tryPhaseStep(
        const MazeState& maze,
        int x,
        int y,
        Direction direction,
        int& outX,
        int& outY
    );

    // distances[y * width + x] is the step count from (startX, startY),
    // or Unreachable when that cell cannot be reached.
    static std::vector<int> distancesFrom(const MazeState& maze, int startX, int startY);

    static int distanceAt(
        const std::vector<int>& distances,
        int width,
        int height,
        int x,
        int y
    );
};

} // namespace minotaur::world
