#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <gl/GL.h>

#include "world/WorldRenderer.h"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace prince {
namespace {

struct RgbImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

constexpr float SkyPi = 3.14159265358979323846f;
constexpr float SkyRadius = 40.0f;
constexpr int SkySlices = 48;
constexpr int SkyStacks = 24;

// 24-bit BMP 행 정렬과 BGR 순서를 처리해 OpenGL용 RGB 픽셀로 변환한다.
bool ReadBmp24(const std::filesystem::path& path,
               int maxTextureSize,
               RgbImage& image,
               std::string& error)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "파일을 열 수 없습니다.";
        return false;
    }

    BITMAPFILEHEADER fileHeader{};
    BITMAPINFOHEADER infoHeader{};
    file.read(reinterpret_cast<char*>(&fileHeader), sizeof(fileHeader));
    file.read(reinterpret_cast<char*>(&infoHeader), sizeof(infoHeader));
    if (!file || fileHeader.bfType != 0x4D42 || infoHeader.biSize < sizeof(BITMAPINFOHEADER)) {
        error = "유효한 BMP 파일 헤더가 아닙니다.";
        return false;
    }
    if (infoHeader.biWidth <= 0 || infoHeader.biHeight == 0 ||
        infoHeader.biHeight == (std::numeric_limits<LONG>::min)()) {
        error = "BMP 너비와 높이는 0보다 큰 유효한 값이어야 합니다.";
        return false;
    }
    if (infoHeader.biPlanes != 1 || infoHeader.biBitCount != 24 ||
        infoHeader.biCompression != BI_RGB) {
        error = "24-bit 비압축 BMP만 지원합니다.";
        return false;
    }

    const std::uint64_t width = static_cast<std::uint64_t>(infoHeader.biWidth);
    const std::int64_t signedHeight = infoHeader.biHeight;
    const bool topDown = signedHeight < 0;
    const std::uint64_t height = static_cast<std::uint64_t>(
        topDown ? -signedHeight : signedHeight);
    if (width > static_cast<std::uint64_t>(maxTextureSize) ||
        height > static_cast<std::uint64_t>(maxTextureSize)) {
        error = "BMP 크기가 OpenGL의 최대 텍스처 크기를 초과합니다.";
        return false;
    }

    const std::uint64_t rowBytes = width * 3;
    if (rowBytes > (std::numeric_limits<std::uint64_t>::max)() - 3) {
        error = "BMP 행 크기가 너무 큽니다.";
        return false;
    }
    const std::uint64_t rowStride = (rowBytes + 3) & ~std::uint64_t{3};
    if (height != 0 && rowBytes > (std::numeric_limits<std::uint64_t>::max)() / height) {
        error = "BMP 픽셀 데이터 크기가 너무 큽니다.";
        return false;
    }
    const std::uint64_t pixelBytes = rowBytes * height;
    if (pixelBytes > (std::numeric_limits<std::size_t>::max)() ||
        rowStride > static_cast<std::uint64_t>((std::numeric_limits<std::streamsize>::max)()) ||
        width > static_cast<std::uint64_t>((std::numeric_limits<int>::max)()) ||
        height > static_cast<std::uint64_t>((std::numeric_limits<int>::max)())) {
        error = "BMP 이미지 크기가 지원 범위를 벗어났습니다.";
        return false;
    }

    const std::uint64_t minimumPixelOffset =
        sizeof(BITMAPFILEHEADER) + static_cast<std::uint64_t>(infoHeader.biSize);
    if (fileHeader.bfOffBits < minimumPixelOffset) {
        error = "BMP 픽셀 데이터 위치가 헤더와 겹칩니다.";
        return false;
    }

    file.seekg(static_cast<std::streamoff>(fileHeader.bfOffBits), std::ios::beg);
    if (!file) {
        error = "BMP 픽셀 데이터 위치로 이동할 수 없습니다.";
        return false;
    }

    RgbImage loaded;
    loaded.width = static_cast<int>(width);
    loaded.height = static_cast<int>(height);
    loaded.pixels.resize(static_cast<std::size_t>(pixelBytes));
    std::vector<std::uint8_t> row(static_cast<std::size_t>(rowStride));

    for (std::uint64_t sourceY = 0; sourceY < height; ++sourceY) {
        file.read(reinterpret_cast<char*>(row.data()), static_cast<std::streamsize>(rowStride));
        if (!file) {
            error = "BMP 픽셀 데이터가 잘렸습니다.";
            return false;
        }

        // 양수 높이 BMP는 아래 행부터 저장되고, 음수 높이는 위아래를 뒤집어 저장한다.
        const std::uint64_t targetY = topDown ? height - 1 - sourceY : sourceY;
        for (std::uint64_t x = 0; x < width; ++x) {
            const std::size_t source = static_cast<std::size_t>(x * 3);
            const std::size_t target =
                static_cast<std::size_t>((targetY * width + x) * 3);
            // BMP의 BGR 채널 순서를 OpenGL 업로드용 RGB 순서로 바꾼다.
            loaded.pixels[target] = row[source + 2];
            loaded.pixels[target + 1] = row[source + 1];
            loaded.pixels[target + 2] = row[source];
        }
    }

    image = std::move(loaded);
    return true;
}

bool UploadBmpTexture(const std::filesystem::path& path,
                      GLuint& texture,
                      std::string& error,
                      bool repeatVertical = true)
{
    GLint maxTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
    if (maxTextureSize <= 0) {
        error = "현재 OpenGL 컨텍스트에서 최대 텍스처 크기를 확인하지 못했습니다.";
        return false;
    }

    RgbImage image;
    if (!ReadBmp24(path, maxTextureSize, image, error)) {
        return false;
    }

    GLint previousBinding = 0;
    GLint previousUnpackAlignment = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousBinding);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);

    GLuint uploadedTexture = 0;
    glGenTextures(1, &uploadedTexture);
    if (uploadedTexture == 0) {
        error = "OpenGL 텍스처 핸들을 만들지 못했습니다.";
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, uploadedTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    // 바닥·벽은 반복 타일링하고, 구형 하늘은 위아래가 이어지지 않게 고정한다.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                    repeatVertical ? GL_REPEAT : GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, image.width, image.height, 0,
                 GL_RGB, GL_UNSIGNED_BYTE, image.pixels.data());
    const GLenum uploadError = glGetError();
    // 텍스처 업로드가 다른 OpenGL 코드의 바인딩·픽셀 정렬 상태를 바꾸지 않게 복원한다.
    glPixelStorei(GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousBinding));

    if (uploadError != GL_NO_ERROR) {
        glDeleteTextures(1, &uploadedTexture);
        error = "OpenGL 텍스처 업로드에 실패했습니다. 오류 코드: " +
                std::to_string(uploadError);
        return false;
    }

    texture = uploadedTexture;
    return true;
}

void DrawTexturedVertex(float u, float v, float x, float y, float z)
{
    glTexCoord2f(u, v);
    glVertex3f(x, y, z);
}

void DrawSkyVertex(float polarAngle, float longitude)
{
    const float sinPolar = std::sin(polarAngle);
    const float u = longitude / (2.0f * SkyPi);
    // 등각사각형 UV에서 위쪽은 v=1, 아래쪽은 v=0에 대응한다.
    const float v = 0.001f + 0.998f * (1.0f - polarAngle / SkyPi);
    glTexCoord2f(u, v);
    glVertex3f(SkyRadius * sinPolar * std::cos(longitude),
               SkyRadius * std::cos(polarAngle),
               SkyRadius * sinPolar * std::sin(longitude));
}

void DrawSkyDome()
{
    glBegin(GL_QUADS);
    for (int stack = 0; stack < SkyStacks; ++stack) {
        const float polar0 = SkyPi * static_cast<float>(stack) / SkyStacks;
        const float polar1 = SkyPi * static_cast<float>(stack + 1) / SkyStacks;
        for (int slice = 0; slice < SkySlices; ++slice) {
            const float longitude0 = 2.0f * SkyPi * static_cast<float>(slice) / SkySlices;
            const float longitude1 = 2.0f * SkyPi * static_cast<float>(slice + 1) / SkySlices;

            // 안쪽을 향하는 정점 순서로 구를 만들어 카메라 안쪽 면만 보이게 한다.
            DrawSkyVertex(polar0, longitude0);
            DrawSkyVertex(polar1, longitude0);
            DrawSkyVertex(polar1, longitude1);
            DrawSkyVertex(polar0, longitude1);
        }
    }
    glEnd();
}

void ConfigureMoonLighting()
{
    const GLfloat ambient[] = {0.12f, 0.15f, 0.24f, 1.0f};
    const GLfloat moonAmbient[] = {0.0f, 0.0f, 0.0f, 1.0f};
    const GLfloat moonDiffuse[] = {0.28f, 0.33f, 0.48f, 1.0f};
    const GLfloat moonSpecular[] = {0.0f, 0.0f, 0.0f, 1.0f};
    const GLfloat moonDirection[] = {-0.35f, 0.82f, -0.45f, 0.0f};

    // 낮은 전역 주변광에 방향광을 더해 달빛 느낌을 내며, w=0은 방향광을 뜻한다.
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_AMBIENT, moonAmbient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, moonDiffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, moonSpecular);
    glLightfv(GL_LIGHT0, GL_POSITION, moonDirection);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
}

void DrawFloor(float width, float depth)
{
    constexpr float TileSizeMeters = 3.0f;
    const float uRepeat = width / TileSizeMeters;
    const float vRepeat = depth / TileSizeMeters;

    glNormal3f(0.0f, 1.0f, 0.0f);
    glBegin(GL_QUADS);
    DrawTexturedVertex(0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    DrawTexturedVertex(0.0f, vRepeat, 0.0f, 0.0f, depth);
    DrawTexturedVertex(uRepeat, vRepeat, width, 0.0f, depth);
    DrawTexturedVertex(uRepeat, 0.0f, width, 0.0f, 0.0f);
    glEnd();
}

void DrawWallBox(float minX, float maxX, float minZ, float maxZ)
{
    // 바닥 면적과 두께는 그대로 두고, 윗면만 6면 반원형으로 근사한다.
    const float top = WallHeight;
    const float width = maxX - minX;
    const float depth = maxZ - minZ;
    const bool runsAlongX = width >= depth;
    const float length = runsAlongX ? width : depth;
    const float thickness = runsAlongX ? depth : width;
    const float radius = thickness * 0.5f;
    const float springHeight = top - radius;
    constexpr int ArcSegments = 6;
    constexpr float Pi = 3.14159265358979323846f;

    if (runsAlongX) {
        const float centerZ = (minZ + maxZ) * 0.5f;

        glBegin(GL_QUADS);
        glNormal3f(0.0f, 0.0f, -1.0f);
        DrawTexturedVertex(0.0f, 0.0f, minX, 0.0f, minZ);
        DrawTexturedVertex(0.0f, springHeight, minX, springHeight, minZ);
        DrawTexturedVertex(length, springHeight, maxX, springHeight, minZ);
        DrawTexturedVertex(length, 0.0f, maxX, 0.0f, minZ);

        glNormal3f(0.0f, 0.0f, 1.0f);
        DrawTexturedVertex(0.0f, 0.0f, minX, 0.0f, maxZ);
        DrawTexturedVertex(length, 0.0f, maxX, 0.0f, maxZ);
        DrawTexturedVertex(length, springHeight, maxX, springHeight, maxZ);
        DrawTexturedVertex(0.0f, springHeight, minX, springHeight, maxZ);
        glEnd();

        for (int segment = 0; segment < ArcSegments; ++segment) {
            const float theta0 = Pi * static_cast<float>(segment) / ArcSegments;
            const float theta1 = Pi * static_cast<float>(segment + 1) / ArcSegments;
            const float middle = (theta0 + theta1) * 0.5f;
            const float z0 = centerZ + radius * std::cos(theta0);
            const float z1 = centerZ + radius * std::cos(theta1);
            const float y0 = springHeight + radius * std::sin(theta0);
            const float y1 = springHeight + radius * std::sin(theta1);

            glBegin(GL_QUADS);
            glNormal3f(0.0f, std::sin(middle), std::cos(middle));
            DrawTexturedVertex(0.0f, springHeight + radius * theta0, minX, y0, z0);
            DrawTexturedVertex(length, springHeight + radius * theta0, maxX, y0, z0);
            DrawTexturedVertex(length, springHeight + radius * theta1, maxX, y1, z1);
            DrawTexturedVertex(0.0f, springHeight + radius * theta1, minX, y1, z1);
            glEnd();
        }

        for (const float x : {minX, maxX}) {
            glBegin(GL_POLYGON);
            glNormal3f(x == minX ? -1.0f : 1.0f, 0.0f, 0.0f);
            if (x == minX) {
                DrawTexturedVertex(0.0f, 0.0f, x, 0.0f, centerZ - radius);
                DrawTexturedVertex(thickness, 0.0f, x, 0.0f, centerZ + radius);
                DrawTexturedVertex(thickness, springHeight, x, springHeight, centerZ + radius);
                for (int segment = 1; segment <= ArcSegments; ++segment) {
                    const float theta = Pi * static_cast<float>(segment) / ArcSegments;
                    const float z = centerZ + radius * std::cos(theta);
                    const float y = springHeight + radius * std::sin(theta);
                    DrawTexturedVertex(centerZ + radius - z, y, x, y, z);
                }
            } else {
                DrawTexturedVertex(thickness, 0.0f, x, 0.0f, centerZ + radius);
                DrawTexturedVertex(0.0f, 0.0f, x, 0.0f, centerZ - radius);
                DrawTexturedVertex(0.0f, springHeight, x, springHeight, centerZ - radius);
                for (int segment = ArcSegments - 1; segment >= 0; --segment) {
                    const float theta = Pi * static_cast<float>(segment) / ArcSegments;
                    const float z = centerZ + radius * std::cos(theta);
                    const float y = springHeight + radius * std::sin(theta);
                    DrawTexturedVertex(centerZ + radius - z, y, x, y, z);
                }
            }
            glEnd();
        }
    } else {
        const float centerX = (minX + maxX) * 0.5f;

        glBegin(GL_QUADS);
        glNormal3f(-1.0f, 0.0f, 0.0f);
        DrawTexturedVertex(0.0f, 0.0f, minX, 0.0f, minZ);
        DrawTexturedVertex(length, 0.0f, minX, 0.0f, maxZ);
        DrawTexturedVertex(length, springHeight, minX, springHeight, maxZ);
        DrawTexturedVertex(0.0f, springHeight, minX, springHeight, minZ);

        glNormal3f(1.0f, 0.0f, 0.0f);
        DrawTexturedVertex(0.0f, 0.0f, maxX, 0.0f, maxZ);
        DrawTexturedVertex(length, 0.0f, maxX, 0.0f, minZ);
        DrawTexturedVertex(length, springHeight, maxX, springHeight, minZ);
        DrawTexturedVertex(0.0f, springHeight, maxX, springHeight, maxZ);
        glEnd();

        for (int segment = 0; segment < ArcSegments; ++segment) {
            const float theta0 = Pi * static_cast<float>(segment) / ArcSegments;
            const float theta1 = Pi * static_cast<float>(segment + 1) / ArcSegments;
            const float middle = (theta0 + theta1) * 0.5f;
            const float x0 = centerX + radius * std::cos(theta0);
            const float x1 = centerX + radius * std::cos(theta1);
            const float y0 = springHeight + radius * std::sin(theta0);
            const float y1 = springHeight + radius * std::sin(theta1);

            glBegin(GL_QUADS);
            glNormal3f(std::cos(middle), std::sin(middle), 0.0f);
            DrawTexturedVertex(0.0f, springHeight + radius * theta0, x0, y0, minZ);
            DrawTexturedVertex(0.0f, springHeight + radius * theta1, x1, y1, minZ);
            DrawTexturedVertex(length, springHeight + radius * theta1, x1, y1, maxZ);
            DrawTexturedVertex(length, springHeight + radius * theta0, x0, y0, maxZ);
            glEnd();
        }

        for (const float z : {minZ, maxZ}) {
            glBegin(GL_POLYGON);
            glNormal3f(0.0f, 0.0f, z == minZ ? -1.0f : 1.0f);
            if (z == maxZ) {
                DrawTexturedVertex(0.0f, 0.0f, centerX - radius, 0.0f, z);
                DrawTexturedVertex(thickness, 0.0f, centerX + radius, 0.0f, z);
                DrawTexturedVertex(thickness, springHeight, centerX + radius, springHeight, z);
                for (int segment = 1; segment <= ArcSegments; ++segment) {
                    const float theta = Pi * static_cast<float>(segment) / ArcSegments;
                    const float x = centerX + radius * std::cos(theta);
                    const float y = springHeight + radius * std::sin(theta);
                    DrawTexturedVertex(centerX + radius - x, y, x, y, z);
                }
            } else {
                DrawTexturedVertex(thickness, 0.0f, centerX + radius, 0.0f, z);
                DrawTexturedVertex(0.0f, 0.0f, centerX - radius, 0.0f, z);
                DrawTexturedVertex(0.0f, springHeight, centerX - radius, springHeight, z);
                for (int segment = ArcSegments - 1; segment >= 0; --segment) {
                    const float theta = Pi * static_cast<float>(segment) / ArcSegments;
                    const float x = centerX + radius * std::cos(theta);
                    const float y = springHeight + radius * std::sin(theta);
                    DrawTexturedVertex(centerX + radius - x, y, x, y, z);
                }
            }
            glEnd();
        }
    }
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

// 출구의 로컬 정면에서 left~right, bottom~top 범위의 사각형을 depth 위치에 그린다.
void DrawExitQuad(float left, float right, float bottom, float top, float depth)
{
    glBegin(GL_QUADS);
    glVertex3f(left,  bottom, depth);
    glVertex3f(right, bottom, depth);
    glVertex3f(right, top,    depth);
    glVertex3f(left,  top,    depth);
    glEnd();
}

// 미로의 출구 경계에 문틀을 그리고, scene의 출구가 잠긴 동안에만 문을 채운다.
void DrawExit(const SceneView& scene)
{
    const Wall side = scene.layout.exitSide;           // 출구가 접해 있는 외곽 벽의 방향이다.
    const bool alongX = side == East || side == West;  // 문이 X축에 수직인지 나타낸다.
    const float halfCell = CellSize * 0.5f;            // 셀 중심에서 네 벽까지의 거리다.
    const float halfDepth = WallThickness * 0.5f;      // 충돌에 사용하는 벽과 같은 반두께다.
    // 출구 셀 중심에서 외곽 벽까지의 부호 있는 거리다.
    const float outward = side == East || side == South ? halfCell : -halfCell;
    Vec3 center = CellCenter(scene.layout.exitCell);   // 출구 셀 중심을 실제 벽의 위치로 옮긴다.
    if (alongX) {
        center.x += outward;
    } else {
        center.z += outward;
    }

    // 조명과 텍스처에 상관없이 열린 위치와 문틀을 쉽게 구분하게 한다.
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_COLOR_MATERIAL);
    glPushMatrix();
    glTranslatef(center.x, center.y, center.z);
    if (alongX) {
        glRotatef(90.0f, 0.0f, 1.0f, 0.0f);
    }

    constexpr float frameWidth = 0.13f;        // 벽 경계 안쪽에 표시할 문틀의 폭이다.
    const float inner = halfCell - frameWidth; // 문틀이 감싸는 좌우 끝에서 중앙까지의 거리다.
    const float lintel = WallHeight - frameWidth; // 문틀의 윗부분이 시작하는 높이다.
    // depth는 같은 문이 미로 안팎에서 모두 보이게 하는 두 면의 위치다.
    for (const float depth : {-halfDepth, halfDepth}) {
        glColor3f(0.92f, 0.76f, 0.35f);
        DrawExitQuad(-halfCell, -inner, 0.0f, WallHeight, depth);
        DrawExitQuad(inner, halfCell, 0.0f, WallHeight, depth);
        DrawExitQuad(-inner, inner, lintel, WallHeight, depth);

        if (!scene.exitUnlocked) {
            constexpr int panelCount = 5; // 닫힌 문을 세로 판으로 구분해 생울타리와 다른 모양을 만든다.
            const float panelWidth = (2.0f * inner) / panelCount; // 판 한 장의 길이다.
            // panel은 출구의 왼쪽부터 오른쪽으로 그릴 판 번호다.
            for (int panel = 0; panel < panelCount; ++panel) {
                const float left = -inner + panelWidth * static_cast<float>(panel); // 판의 왼쪽 위치다.
                const float tint = panel % 2 == 0 ? 0.26f : 0.34f;                // 판마다 조금씩 밝기를 바꾼다.
                glColor3f(tint, 0.20f, 0.31f);
                DrawExitQuad(left, left + panelWidth, 0.0f, lintel, depth);
            }
        }
    }

    glPopMatrix();
    glPopAttrib();
}

bool IsCollected(ObjectRole role, std::uint8_t collectedMask)
{
    // 수집 여부는 메시 종류가 아니라 게임 로직이 지정한 역할의 비트로 판정한다.
    switch (role) {
    case ObjectRole::Rose:
        return (collectedMask & RoseBit) != 0;
    case ObjectRole::Star:
        return (collectedMask & StarBit) != 0;
    case ObjectRole::Hat:
        return (collectedMask & HatBit) != 0;
    case ObjectRole::LampObstacle:
        return false;
    }

    return false;
}

bool GetModelIndex(ModelId model, std::size_t& index)
{
    // LoadModels()의 파일 배열 순서와 이 인덱스 대응을 함께 유지한다.
    switch (model) {
    case ModelId::Rose:
        index = 0;
        return true;
    case ModelId::Star:
        index = 1;
        return true;
    case ModelId::Hat:
        index = 2;
        return true;
    case ModelId::LampPost:
        index = 3;
        return true;
    }

    return false;
}

void SetModelColor(ModelId model)
{
    // 고정 파이프라인의 색 재질을 통해 모델별 기본색이 달빛 조명에도 반영된다.
    switch (model) {
    case ModelId::Rose:
        glColor3f(0.82f, 0.18f, 0.22f);
        break;
    case ModelId::Star:
        glColor3f(1.0f, 0.82f, 0.24f);
        break;
    case ModelId::Hat:
        glColor3f(0.72f, 0.43f, 0.22f);
        break;
    case ModelId::LampPost:
        glColor3f(0.72f, 0.75f, 0.78f);
        break;
    }
}

void DrawMesh(const MeshData& mesh)
{
    // 삼각형 인덱스로 정점과 법선을 함께 전달해 조명 계산에 사용한다.
    glBegin(GL_TRIANGLES);
    for (const auto& triangle : mesh.triangles) {
        for (const std::uint32_t vertexIndex : triangle) {
            const MeshVertex& vertex = mesh.vertices[vertexIndex];
            glNormal3f(vertex.normal.x, vertex.normal.y, vertex.normal.z);
            glVertex3f(vertex.position.x, vertex.position.y, vertex.position.z);
        }
    }
    glEnd();
}

}

bool WorldRenderer::LoadModels(const std::filesystem::path& assetFolder,
                               ModelLoadFailure& failure)
{
    // 이 파일 순서는 GetModelIndex()의 ModelId 대응과 일치해야 한다.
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

bool WorldRenderer::LoadTextures(const std::filesystem::path& assetFolder,
                                 TextureLoadFailure& failure)
{
    failure = {};
    if (floorTexture_ != 0 && wallTexture_ != 0 && skyTexture_ != 0) {
        return true;
    }

    GLuint loadedFloorTexture = 0;
    GLuint loadedWallTexture = 0;
    GLuint loadedSkyTexture = 0;
    const std::filesystem::path floorPath = assetFolder / "textures" / "floor.bmp";
    const std::filesystem::path wallPath = assetFolder / "textures" / "wall.bmp";
    const std::filesystem::path skyPath = assetFolder / "textures" / "sky.bmp";

    // 새 텍스처 세 개를 모두 읽은 뒤 교체해 부분 초기화 상태를 노출하지 않는다.
    if (!UploadBmpTexture(floorPath, loadedFloorTexture, failure.message)) {
        failure.file = floorPath;
        return false;
    }
    if (!UploadBmpTexture(wallPath, loadedWallTexture, failure.message)) {
        glDeleteTextures(1, &loadedFloorTexture);
        failure.file = wallPath;
        return false;
    }
    if (!UploadBmpTexture(skyPath, loadedSkyTexture, failure.message, false)) {
        glDeleteTextures(1, &loadedFloorTexture);
        glDeleteTextures(1, &loadedWallTexture);
        failure.file = skyPath;
        return false;
    }

    if (floorTexture_ != 0) {
        const GLuint oldTexture = floorTexture_;
        glDeleteTextures(1, &oldTexture);
    }
    if (wallTexture_ != 0) {
        const GLuint oldTexture = wallTexture_;
        glDeleteTextures(1, &oldTexture);
    }
    if (skyTexture_ != 0) {
        const GLuint oldTexture = skyTexture_;
        glDeleteTextures(1, &oldTexture);
    }

    floorTexture_ = loadedFloorTexture;
    wallTexture_ = loadedWallTexture;
    skyTexture_ = loadedSkyTexture;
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
    glDisable(GL_LIGHT0);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDepthMask(GL_TRUE);

    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(camera.projection.data());
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(camera.view.data());

    if (skyTexture_ != 0) {
        // 카메라 회전만 하늘에 적용하고, 위치 이동은 제거해 하늘을 멀리 고정한다.
        std::array<float, 16> skyView = camera.view;
        skyView[12] = 0.0f;
        skyView[13] = 0.0f;
        skyView[14] = 0.0f;
        glLoadMatrixf(skyView.data());

        // 하늘은 색상만 기록하고 깊이 버퍼는 비워 둬 미로가 앞에 그려지게 한다.
        glDepthMask(GL_FALSE);
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, skyTexture_);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
        glColor3f(1.0f, 1.0f, 1.0f);
        DrawSkyDome();
        glDisable(GL_CULL_FACE);
        glDisable(GL_TEXTURE_2D);
        glDepthMask(GL_TRUE);
    }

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

    // 하늘은 무조명으로 그린 뒤, 월드 지오메트리에만 달빛을 적용한다.
    ConfigureMoonLighting();
    glEnable(GL_NORMALIZE);

    if (floorTexture_ != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, floorTexture_);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor3f(1.0f, 1.0f, 1.0f);
    } else {
        glDisable(GL_TEXTURE_2D);
        glColor3f(0.42f, 0.25f, 0.16f);
    }
    DrawFloor(static_cast<float>(grid.cols) * CellSize,
              static_cast<float>(grid.rows) * CellSize);

    if (wallTexture_ != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, wallTexture_);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor3f(1.0f, 1.0f, 1.0f);
    } else {
        glDisable(GL_TEXTURE_2D);
        glColor3f(0.23f, 0.38f, 0.25f);
    }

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

    glDisable(GL_TEXTURE_2D);
    for (const ObjectInstance& object : scene.layout.objects) {
        if (IsCollected(object.role, scene.collectedMask)) {
            continue;
        }

        std::size_t modelIndex = 0;
        if (!GetModelIndex(object.model, modelIndex)) {
            continue;
        }

        const Transform& transform = object.transform;
        glPushMatrix();
        // OpenGL은 호출 순서의 역순으로 정점에 적용하므로 결과는 T * R_y * S다.
        glTranslatef(transform.position.x, transform.position.y, transform.position.z);
        glRotatef(transform.yawDegrees, 0.0f, 1.0f, 0.0f);
        glScalef(transform.scale, transform.scale, transform.scale);
        SetModelColor(object.model);
        DrawMesh(models_[modelIndex]);
        glPopMatrix();
    }

    // 문과 문틀은 미로 벽과 동일한 깊이 검사 안에서 표시한다.
    DrawExit(scene);
}

}
