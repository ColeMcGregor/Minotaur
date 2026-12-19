#pragma once

#include <vector>

#include "world/MazeState.hpp"
#include "simulation/Entity.hpp"

namespace minotaur::simulation {

/**
 * @brief Holds the full runtime simulation state.
 */
class SimState
{
public:

    SimState() : maze(1, 1) {} // minimal valid placeholder
    explicit SimState(world::MazeState mazeState)  //constructor
        : maze(std::move(mazeState)) {}

    world::MazeState maze;
    std::vector<Entity> entities;

    // lookup by id
    Entity* findById(Entity::Id id)
    {
        for (auto& e : entities)
        {
            if (e.id == id) return &e;
        }
        return nullptr;
    }

    const Entity* findById(Entity::Id id) const
    {
        for (const auto& e : entities)
        {
            if (e.id == id) return &e;
        }
        return nullptr;
    }

    Entity* findActiveKind(EntityKind kind)
    {
        for (Entity& entity : entities)
        {
            if (entity.active && entity.kind == kind)
            {
                return &entity;
            }
        }

        return nullptr;
    }

    const Entity* findActiveKind(EntityKind kind) const
    {
        for (const Entity& entity : entities)
        {
            if (entity.active && entity.kind == kind)
            {
                return &entity;
            }
        }

        return nullptr;
    }

    bool cellHasActiveKind(const CellPos& pos, EntityKind kind) const
    {
        for (const Entity& entity : entities)
        {
            if (entity.active && entity.kind == kind && entity.position.cell == pos)
            {
                return true;
            }
        }

        return false;
    }

    // get all entities at a position
    std::vector<Entity*> entitiesAt(const CellPos& pos)
    {
        std::vector<Entity*> result;
        for (auto& e : entities)
        {
            if (e.active && e.position.cell == pos)
            {
                result.push_back(&e);
            }
        }
        return result;
    }

    // any entity present
    bool hasEntityAt(const CellPos& pos) const
    {
        for (const auto& e : entities)
        {
            if (e.active && e.position.cell == pos)
            {
                return true;
            }
        }
        return false;
    }

    // movement blocking check
    bool blocksMovementAt(const CellPos& pos) const
    {
        for (const auto& e : entities)
        {
            if (e.active && e.blocksMovement && e.position.cell == pos)
            {
                return true;
            }
        }
        return false;
    }
};

} // namespace minotaur::simulation
