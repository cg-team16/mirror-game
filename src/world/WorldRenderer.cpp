#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <gl/GL.h>

#include "world/WorldRenderer.h"

#include <cstdint>
#include <utility>

namespace prince {
namespace {

void DrawFloor(float width, float depth)
{
    glColor3f(0.42f, 0.25f, 0.16f);
    glNormal3f(0.0f, 1.0f, 0.0f);
    glBegin(GL_QUADS);
    glVertex3f(0.0f, 0.0f, 0.0f);
    glVertex3f(0.0f, 0.0f, depth);
    glVertex3f(width, 0.0f, depth);
    glVertex3f(width, 0.0f, 0.0f);
    glEnd();
}

void DrawWallBox(float minX, float maxX, float minZ, float maxZ)
{
    const float top = WallHeight;
    glColor3f(0.23f, 0.38f, 0.25f);
    glBegin(GL_QUADS);

    glNormal3f(0.0f, 1.0f, 0.0f);
    glVertex3f(minX, top, maxZ);
    glVertex3f(maxX, top, maxZ);
    glVertex3f(maxX, top, minZ);
    glVertex3f(minX, top, minZ);

    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(minX, 0.0f, minZ);
    glVertex3f(minX, top, minZ);
    glVertex3f(minX, top, maxZ);
    glVertex3f(minX, 0.0f, maxZ);

    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f(maxX, 0.0f, maxZ);
    glVertex3f(maxX, top, maxZ);
    glVertex3f(maxX, top, minZ);
    glVertex3f(maxX, 0.0f, minZ);

    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(minX, 0.0f, minZ);
    glVertex3f(maxX, 0.0f, minZ);
    glVertex3f(maxX, top, minZ);
    glVertex3f(minX, top, minZ);

    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(maxX, 0.0f, maxZ);
    glVertex3f(minX, 0.0f, maxZ);
    glVertex3f(minX, top, maxZ);
    glVertex3f(maxX, top, maxZ);

    glEnd();
}

void DrawNorthWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x, x + CellSize, z - halfThickness, z + halfThickness);
}

void DrawWestWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x - halfThickness, x + halfThickness, z, z + CellSize);
}

void DrawSouthBoundaryWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row + 1) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x, x + CellSize, z - halfThickness, z + halfThickness);
}

void DrawEastBoundaryWall(int row, int col)
{
    const float x = static_cast<float>(col + 1) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x - halfThickness, x + halfThickness, z, z + CellSize);
}

}

bool WorldRenderer::LoadModels(const std::filesystem::path& assetFolder,
                               ModelLoadFailure& failure)
{
    static const std::array<std::filesystem::path, 4> files = {
        "models/rose.dat", "models/star.dat", "models/hat.dat", "models/lamp.dat"};

    std::array<MeshData, 4> loaded;
    for (std::size_t i = 0; i < files.size(); ++i) {
        failure = {};
        failure.file = files[i];
        if (!LoadMeshFile(assetFolder / files[i], loaded[i], failure.meshError)) {
            return false;
        }
    }

    models_ = std::move(loaded);
    failure = {};
    return true;
}

void WorldRenderer::Draw(const SceneView& scene,
                         const CameraMatrices& camera,
                         int width, int height) const
{
    if (width <= 0 || height <= 0) {
        return;
    }

    glViewport(0, 0, width, height);
    glClearColor(0.025f, 0.035f, 0.09f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(camera.projection.data());
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(camera.view.data());

    const MazeGrid& grid = scene.layout.grid;
    if (grid.rows <= 0 || grid.cols <= 0) {
        return;
    }

    const std::size_t rows = static_cast<std::size_t>(grid.rows);
    const std::size_t cols = static_cast<std::size_t>(grid.cols);
    if (grid.walls.size() != rows * cols) {
        return;
    }

    DrawFloor(static_cast<float>(grid.cols) * CellSize,
              static_cast<float>(grid.rows) * CellSize);

    for (int row = 0; row < grid.rows; ++row) {
        for (int col = 0; col < grid.cols; ++col) {
            const std::uint8_t walls =
                grid.walls[static_cast<std::size_t>(row) * cols + static_cast<std::size_t>(col)];

            if ((walls & North) != 0) {
                DrawNorthWall(row, col);
            }
            if ((walls & West) != 0) {
                DrawWestWall(row, col);
            }
            if (row == grid.rows - 1 && (walls & South) != 0) {
                DrawSouthBoundaryWall(row, col);
            }
            if (col == grid.cols - 1 && (walls & East) != 0) {
                DrawEastBoundaryWall(row, col);
            }
        }
    }
}

}