#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace prince {

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct MeshVertex {
    Vec3 position;
    Vec3 normal;
};

struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::array<std::uint32_t, 3>> triangles;
};

}
