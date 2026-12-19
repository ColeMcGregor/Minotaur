#include "world/MazeTraversal.hpp"

#include <cstddef>
#include <queue>

namespace minotaur::world {

bool MazeTraversal::tryStep(
    const MazeState& maze,
    int x,
    int y,
    Direction direction,
    int& outX,
    int& outY
)
{
    if (!maze.hasCell(x, y))
    {
        return false;
    }

    const Cell& cell = maze.cellAt(x, y);
    int nextX = x;
    int nextY = y;

    switch (direction)
    {
        case Direction::North:
            if (cell.north)
            {
                return false;
            }
            --nextY;
            break;

        case Direction::East:
            if (cell.east)
            {
                return false;
            }
            ++nextX;
            break;

        case Direction::South:
            if (cell.south)
            {
                return false;
            }
            ++nextY;
            break;

        case Direction::West:
            if (cell.west)
            {
                return false;
            }
            --nextX;
            break;

        default:
            return false;
    }

    if (!maze.hasCell(nextX, nextY))
    {
        return false;
    }

    const Cell& nextCell = maze.cellAt(nextX, nextY);
    const bool incomingClosed =
        (direction == Direction::North && nextCell.south)
        || (direction == Direction::East && nextCell.west)
        || (direction == Direction::South && nextCell.north)
        || (direction == Direction::West && nextCell.east);

    if (incomingClosed)
    {
        return false;
    }

    outX = nextX;
    outY = nextY;
    return true;
}

bool MazeTraversal::tryPhaseStep(
    const MazeState& maze,
    int x,
    int y,
    Direction direction,
    int& outX,
    int& outY
)
{
    if (!maze.hasCell(x, y))
    {
        return false;
    }

    int nextX = x;
    int nextY = y;

    switch (direction)
    {
        case Direction::North:
            --nextY;
            break;

        case Direction::East:
            ++nextX;
            break;

        case Direction::South:
            ++nextY;
            break;

        case Direction::West:
            --nextX;
            break;

        default:
            return false;
    }

    if (!maze.hasCell(nextX, nextY))
    {
        return false;
    }

    outX = nextX;
    outY = nextY;
    return true;
}

std::vector<int> MazeTraversal::distancesFrom(const MazeState& maze, int startX, int startY)
{
    const int width = maze.width();
    const int height = maze.height();
    const std::size_t cellCount =
        static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    std::vector<int> distances(cellCount, Unreachable);

    if (width <= 0 || height <= 0 || !maze.hasCell(startX, startY))
    {
        return distances;
    }

    struct Point
    {
        int x = 0;
        int y = 0;
    };

    std::queue<Point> pending;
    distances[static_cast<std::size_t>(startY) * static_cast<std::size_t>(width) + static_cast<std::size_t>(startX)] = 0;
    pending.push(Point{startX, startY});

    const Direction directions[] = {
        Direction::North,
        Direction::East,
        Direction::South,
        Direction::West
    };

    while (!pending.empty())
    {
        const Point current = pending.front();
        pending.pop();

        const std::size_t currentIndex =
            static_cast<std::size_t>(current.y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(current.x);
        const int base = distances[currentIndex];

        for (Direction direction : directions)
        {
            int nextX = 0;
            int nextY = 0;

            if (!tryStep(maze, current.x, current.y, direction, nextX, nextY))
            {
                continue;
            }

            const std::size_t nextIndex =
                static_cast<std::size_t>(nextY) * static_cast<std::size_t>(width) + static_cast<std::size_t>(nextX);

            if (distances[nextIndex] != Unreachable)
            {
                continue;
            }

            distances[nextIndex] = base + 1;
            pending.push(Point{nextX, nextY});
        }
    }

    return distances;
}

int MazeTraversal::distanceAt(
    const std::vector<int>& distances,
    int width,
    int height,
    int x,
    int y
)
{
    if (width <= 0 || height <= 0 || x < 0 || y < 0 || x >= width || y >= height)
    {
        return Unreachable;
    }

    const std::size_t index =
        static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);

    if (index >= distances.size())
    {
        return Unreachable;
    }

    return distances[index];
}

} // namespace minotaur::world
