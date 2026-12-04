#pragma once

#include "shared/MeshData.h"

#include <array>
#include <cstdint>
#include <vector>

namespace prince {

inline constexpr float CellSize = 3.0f;
inline constexpr float WallThickness = 0.20f;
inline constexpr float WallHeight = 2.40f;
inline constexpr float PlayerRadius = 0.25f;
inline constexpr float EyeHeight = 1.55f;
inline constexpr float PickupRadius = 0.45f;
inline constexpr float LampCollisionRadius = 0.30f;
inline constexpr float LampLightHeight = 1.65f;

enum Wall : std::uint8_t { North = 1, East = 2, South = 4, West = 8 };

struct Cell {
    int row = 0;
    int col = 0;
};

struct MazeGrid {
    int rows = 0;
    int cols = 0;
    // walls[row * cols + col]에 네 방향 벽 비트를 저장한다.
    std::vector<std::uint8_t> walls;
};

inline Vec3 CellCenter(Cell cell)
{
    return {(cell.col + 0.5f) * CellSize, 0.0f, (cell.row + 0.5f) * CellSize};
}

struct Transform {
    // 월드 위치는 오브젝트 로컬 밑면 중심에 대응한다.
    Vec3 position;
    float yawDegrees = 0.0f;
    float scale = 1.0f;
};

enum class ModelId { Rose, Star, Hat, LampPost };
enum class ObjectRole { Rose, Star, Hat, LampObstacle };

struct ObjectInstance {
    std::uint32_t id = 0;
    ModelId model = ModelId::Rose;
    ObjectRole role = ObjectRole::Rose;
    Transform transform;
    // LampObstacle에만 배치 스케일이 반영된 원형 충돌 반경을 지정한다.
    float solidRadius = 0.0f;
};

struct MazeLayout {
    MazeGrid grid;
    Cell entrance;
    Cell exitCell;
    Wall exitSide = East;
    std::vector<ObjectInstance> objects;
};

struct PlayerPose {
    Vec3 feet;
    float yawDegrees = 0.0f;
    float pitchDegrees = 0.0f;
    float verticalVelocity = 0.0f; // 점프 중 Y축 속도(m/s)다. 착지하면 높이와 함께 0이 된다.
};

struct SceneView {
    const MazeLayout& layout;
    PlayerPose player;
    std::uint8_t collectedMask = 0;
    bool exitUnlocked = false;
};

inline constexpr std::uint8_t RoseBit = 1;
inline constexpr std::uint8_t StarBit = 2;
inline constexpr std::uint8_t HatBit = 4;
inline constexpr std::uint8_t AllItems = RoseBit | StarBit | HatBit;

struct CameraMatrices {
    std::array<float, 16> view{};
    std::array<float, 16> projection{};
};

}
