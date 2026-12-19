#pragma once

#include <cstdlib>

#include "world/MazeState.hpp"
#include "simulation/CellPos.hpp"

namespace minotaur::visualization {

struct LanternConfig
{
    int clearRadius = 2;
    int dimRadius = 3;
    unsigned char dimAlpha = 120;
    unsigned char darkAlpha = 220;
};

enum class LanternShade
{
    Clear,
    Dim,
    Dark
};

// Rounded square from the lantern radii. The clear area is a square. The dim
// area is the larger square with corners trimmed where both axes exceed the
// clear radius. Walls are not consulted.
inline LanternShade lanternShade(int dx, int dy, const LanternConfig& config)
{
    const int ax = std::abs(dx);
    const int ay = std::abs(dy);

    if (ax <= config.clearRadius && ay <= config.clearRadius)
    {
        return LanternShade::Clear;
    }

    if (ax > config.dimRadius || ay > config.dimRadius)
    {
        return LanternShade::Dark;
    }

    if (ax > config.clearRadius && ay > config.clearRadius)
    {
        return LanternShade::Dark;
    }

    return LanternShade::Dim;
}

class ShaderRenderer
{
public:
    void draw(
        const minotaur::world::MazeState& maze,
        const minotaur::simulation::CellPos& playerPos,
        int originX,
        int originY,
        const LanternConfig& config
    ) const;
};

}