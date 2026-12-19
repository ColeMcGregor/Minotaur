#pragma once

#include <cstdint>
#include <string>

#include "entities/entity.hpp"
#include "simulation/Components.hpp"

namespace minotaur::simulation {

/**
 * @brief A placed object that holds the components it uses.
 *
 * Every entity has a position. Chests and items also hold an item kind.
 * The player holds inventory and player state. The Minotaur holds chase memory.
 * There is no component registry and no archetype table.
 */
struct Entity
{
    using Id = std::uint32_t;

    Id id = 0;
    EntityKind kind = EntityKind::Other;
    std::string label;

    bool canAct = false;
    bool blocksMovement = false;
    bool active = true;

    Position position{};

    bool hasItem = false;
    ItemKind item{};

    bool hasInventory = false;
    Inventory inventory{};

    bool hasPlayerState = false;
    PlayerState playerState{};

    bool hasChase = false;
    ChaseMemory chase{};
};

} // namespace minotaur::simulation
