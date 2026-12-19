#include "visualization/EntityRenderer.hpp"

#include "raylib.h"
#include "world/Cell.hpp"

namespace minotaur::visualization {

using namespace minotaur::simulation;

namespace
{
    float rotationForFacing(world::Direction direction)
    {
        // Assumes the source sprite's default/open-facing direction is South.
        switch (direction)
        {
            case world::Direction::South: return 0.0f;
            case world::Direction::West:  return 90.0f;
            case world::Direction::North: return 180.0f;
            case world::Direction::East:  return 270.0f;
        }

        return 0.0f;
    }

    bool shouldRotateEntity(const Entity& entity)
    {
        return entity.kind == EntityKind::EnterStair
            || entity.kind == EntityKind::ExitStair;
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

    Color itemColor(EntityKind kind)
    {
        switch (kind)
        {
            case EntityKind::Potion:
                return Color{180, 40, 40, 255};
            case EntityKind::PhaseStone:
                return Color{70, 170, 210, 255};
            case EntityKind::EnchantedHammer:
                return Color{150, 100, 45, 255};
            case EntityKind::JerichoHorn:
                return Color{210, 175, 55, 255};
            case EntityKind::CuriousLamp:
                return Color{240, 220, 120, 255};
            case EntityKind::SeersMirror:
                return Color{170, 190, 210, 255};
            case EntityKind::TeleportCharm:
                return Color{140, 90, 200, 255};
            case EntityKind::HasteAmulet:
                return Color{50, 170, 90, 255};
            case EntityKind::Compass:
                return Color{90, 140, 200, 255};
            default:
                return Color{200, 200, 200, 255};
        }
    }

    const char* itemMark(EntityKind kind)
    {
        switch (kind)
        {
            case EntityKind::Potion:
                return "P";
            case EntityKind::PhaseStone:
                return "S";
            case EntityKind::EnchantedHammer:
                return "H";
            case EntityKind::JerichoHorn:
                return "J";
            case EntityKind::CuriousLamp:
                return "L";
            case EntityKind::SeersMirror:
                return "M";
            case EntityKind::TeleportCharm:
                return "T";
            case EntityKind::HasteAmulet:
                return "A";
            case EntityKind::Compass:
                return "C";
            default:
                return "?";
        }
    }

    void drawFloorItem(const Entity& entity, int originX, int originY)
    {
        const int cellSize = MazeRenderer::CELL_SIZE;
        const int baseX = originX + entity.position.cell.x * cellSize;
        const int baseY = originY + entity.position.cell.y * cellSize;
        const int inset = 10;
        const int size = cellSize - inset * 2;

        DrawRectangle(baseX + inset, baseY + inset, size, size, itemColor(entity.kind));
        DrawText(itemMark(entity.kind), baseX + inset + 8, baseY + inset + 4, 20, RAYWHITE);
    }

    void drawTextureScaled(
        const Texture2D& texture,
        int x,
        int y,
        int width,
        int height,
        float rotationDegrees = 0.0f
    )
    {
        Rectangle src{
            0.0f,
            0.0f,
            static_cast<float>(texture.width),
            static_cast<float>(texture.height)
        };

        Rectangle dst{
            static_cast<float>(x + width / 2),
            static_cast<float>(y + height / 2),
            static_cast<float>(width),
            static_cast<float>(height)
        };

        Vector2 origin{
            static_cast<float>(width) / 2.0f,
            static_cast<float>(height) / 2.0f
        };

        DrawTexturePro(texture, src, dst, origin, rotationDegrees, WHITE);
    }
}

EntityRenderer::EntityRenderer()
{
    playerTexture_ = LoadTexture("src/assets/Rogue.png");
    minotaurTexture_ = LoadTexture("src/assets/Minotuar.png");
    chestTexture_ = LoadTexture("src/assets/Chest.png");
    enterStairTexture_ = LoadTexture("src/assets/Stairs_Entrance.png");
    exitStairTexture_ = LoadTexture("src/assets/Stairs_Exit.png");
    knightTexture_ = LoadTexture("src/assets/DarkKnight.png");

    SetTextureFilter(playerTexture_, TEXTURE_FILTER_POINT);
    SetTextureFilter(minotaurTexture_, TEXTURE_FILTER_POINT);
    SetTextureFilter(chestTexture_, TEXTURE_FILTER_POINT);
    SetTextureFilter(enterStairTexture_, TEXTURE_FILTER_POINT);
    SetTextureFilter(exitStairTexture_, TEXTURE_FILTER_POINT);
    SetTextureFilter(knightTexture_, TEXTURE_FILTER_POINT);
}

EntityRenderer::~EntityRenderer()
{
    UnloadTexture(playerTexture_);
    UnloadTexture(minotaurTexture_);
    UnloadTexture(chestTexture_);
    UnloadTexture(enterStairTexture_);
    UnloadTexture(exitStairTexture_);
    UnloadTexture(knightTexture_);
}

void EntityRenderer::drawEntities(
    const std::vector<Entity>& entities,
    int originX,
    int originY,
    const CellPos& viewPos,
    const LanternConfig& lantern
) const
{
    for (const Entity& entity : entities)
    {
        if (!entity.active)
        {
            continue;
        }

        if (entity.kind != EntityKind::Player)
        {
            const int dx = entity.position.cell.x - viewPos.x;
            const int dy = entity.position.cell.y - viewPos.y;

            if (lanternShade(dx, dy, lantern) == LanternShade::Dark)
            {
                continue;
            }
        }

        drawEntity(entity, originX, originY);
    }
}

void EntityRenderer::drawEntity(
        const Entity& entity,
        int originX,
        int originY
    ) const
    {
        if (isFloorItem(entity.kind))
        {
            drawFloorItem(entity, originX, originY);
            return;
        }

        const Texture2D* texture = textureFor(entity);

        if (texture == nullptr)
        {
            return;
        }

        const int baseX = originX + entity.position.cell.x * CELL_SIZE;
        const int baseY = originY + entity.position.cell.y * CELL_SIZE;

        const int drawWidth = texture->width * MazeRenderer::TILE_SCALE;
        const int drawHeight = texture->height * MazeRenderer::TILE_SCALE;

        const int px = baseX + (CELL_SIZE - drawWidth) / 2;
        const int py = baseY + (CELL_SIZE - drawHeight) / 2;

        const float rotation = shouldRotateEntity(entity)
            ? rotationForFacing(entity.position.facing)
            : 0.0f;

        drawTextureScaled(*texture, px, py, drawWidth, drawHeight, rotation);
    }

const Texture2D* EntityRenderer::textureFor(const Entity& entity) const
{
    switch (entity.kind)
    {
        case EntityKind::Player:
            return &playerTexture_;

        case EntityKind::Minotaur:
            return &minotaurTexture_;

        case EntityKind::Chest:
            return &chestTexture_;

        case EntityKind::EnterStair:
            return &enterStairTexture_;

        case EntityKind::ExitStair:
            return &exitStairTexture_;

        case EntityKind::Enemy:
            return &knightTexture_;

        default:
            return nullptr;
    }
}

} // namespace minotaur::visualization