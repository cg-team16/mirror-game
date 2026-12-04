#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <gl/GL.h>

#include "world/WorldRenderer.h"
#include "world/WorldDetails.h"

#include <algorithm>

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

// UploadBmpTexture가 경로를 넘겼을 때 호출한다. BMP 헤더를 검사하고 초기화 중
// 24-bit BMP의 BGR·행 정렬을 OpenGL RGB로 바꾼다(Prac09 4~5쪽).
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

// LoadTextures가 바닥·벽·하늘 에셋을 올릴 때 호출한다. ReadBmp24가 실패하면
// 핸들을 만들지 않고, 성공하면 Prac09 3~10쪽 필터·래핑을 설정하고 원래 GL 상태를 되돌린다.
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

// 바닥·울타리의 패치가 glBegin 안에서 호출한다. CG_11 9~23쪽 및 Prac09 3~6쪽의
// 텍스처 대응에 따라 3차원 표면 모서리와 텍셀의 좌표를 한 쌍으로 보낸다.
void DrawTexturedVertex(float u, float v, float x, float y, float z)
{
    glTexCoord2f(u, v);
    glVertex3f(x, y, z);
}

// WorldRenderer가 바닥을 그릴 때 호출한다. 표면 높이와 UV를 유지하면서 잘게 나눠
// Prac08 18~23쪽의 정점 법선 조명이 가로등 바로 아래도 계산되게 한다(CG_09 10~16쪽).
void DrawFloor(float width, float depth)
{
    constexpr float subdivision = CellSize / 4.0f;
    const int columns = static_cast<int>(std::ceil(width / subdivision));
    const int rows = static_cast<int>(std::ceil(depth / subdivision));
    glNormal3f(0.0f, 1.0f, 0.0f);
    glBegin(GL_QUADS);
    for (int row = 0; row < rows; ++row) {
        const float z0 = static_cast<float>(row) * subdivision;
        const float z1 = std::min(depth, z0 + subdivision);
        for (int col = 0; col < columns; ++col) {
            const float x0 = static_cast<float>(col) * subdivision;
            const float x1 = std::min(width, x0 + subdivision);
            DrawTexturedVertex(x0 / CellSize, z0 / CellSize, x0, 0.0f, z0);
            DrawTexturedVertex(x0 / CellSize, z1 / CellSize, x0, 0.0f, z1);
            DrawTexturedVertex(x1 / CellSize, z1 / CellSize, x1, 0.0f, z1);
            DrawTexturedVertex(x1 / CellSize, z0 / CellSize, x1, 0.0f, z0);
        }
    }
    glEnd();
}

// 월드가 바닥 패스를 준비하면서 호출한다. 미로와 같은 치수에 암석 측면을 추가해
// 카메라가 출구를 넘어 상승했을 때 전경의 가장자리와 입체감이 보이게 한다(CG_08 17~25쪽).
void DrawFoundation(float width, float depth)
{
    constexpr float bottom = -0.64f;
    world::ApplyMaterial({0.15f, 0.19f, 0.24f}, 12.0f, 0.09f);
    glBegin(GL_QUADS);
    glNormal3f(0.0f, 0.0f, -1.0f);
    glVertex3f(0.0f, bottom, 0.0f); glVertex3f(0.0f, 0.0f, 0.0f);
    glVertex3f(width, 0.0f, 0.0f); glVertex3f(width, bottom, 0.0f);
    glNormal3f(0.0f, 0.0f, 1.0f);
    glVertex3f(width, bottom, depth); glVertex3f(width, 0.0f, depth);
    glVertex3f(0.0f, 0.0f, depth); glVertex3f(0.0f, bottom, depth);
    glNormal3f(-1.0f, 0.0f, 0.0f);
    glVertex3f(0.0f, bottom, depth); glVertex3f(0.0f, 0.0f, depth);
    glVertex3f(0.0f, 0.0f, 0.0f); glVertex3f(0.0f, bottom, 0.0f);
    glNormal3f(1.0f, 0.0f, 0.0f);
    glVertex3f(width, bottom, 0.0f); glVertex3f(width, 0.0f, 0.0f);
    glVertex3f(width, 0.0f, depth); glVertex3f(width, bottom, depth);
    glEnd();
}

// DrawWallBox가 로컬 수직면마다 호출한다. 면을 세분하면서 타일의 UV를 연속시켜
// 램프가 가까울 때 빛의 감쇠가 큰 면 전체를 평평하게 칠하지 않게 한다(CG_09 10~16쪽).
void DrawWallFace(float length, float low, float high, float z)
{
    constexpr int panels = 5;
    constexpr int courses = 5;
    glNormal3f(0.0f, 0.0f, z < 0.0f ? -1.0f : 1.0f);
    glBegin(GL_QUADS);
    for (int row = 0; row < courses; ++row) {
        const float y0 = low + (high - low) * static_cast<float>(row) / courses;
        const float y1 = low + (high - low) * static_cast<float>(row + 1) / courses;
        for (int col = 0; col < panels; ++col) {
            const float x0 = length * static_cast<float>(col) / panels;
            const float x1 = length * static_cast<float>(col + 1) / panels;
            DrawTexturedVertex(x0, y0, x0, y0, z);
            DrawTexturedVertex(x1, y0, x1, y0, z);
            DrawTexturedVertex(x1, y1, x1, y1, z);
            DrawTexturedVertex(x0, y1, x0, y1, z);
        }
    }
    glEnd();
}

// DrawWallBox가 수직면 다음에 호출한다. 반원 단면의 곡면 법선을 표본화해 조명과
// 질감이 울타리 상단을 따라 이어진다(CG_05 곡면, Prac08 18~23쪽 법선, CG_11 9~23쪽 UV).
void DrawHedgeTop(float length, float spring, float radius)
{
    constexpr float Pi = 3.14159265358979f;
    constexpr int around = 10;
    constexpr int along = 5;
    for (int arc = 0; arc < around; ++arc) {
        const float a = Pi * static_cast<float>(arc) / around;
        const float b = Pi * static_cast<float>(arc + 1) / around;
        const float ya = spring + radius * std::sin(a);
        const float yb = spring + radius * std::sin(b);
        const float za = radius * std::cos(a);
        const float zb = radius * std::cos(b);
        glBegin(GL_QUAD_STRIP);
        for (int panel = 0; panel <= along; ++panel) {
            const float x = length * static_cast<float>(panel) / along;
            glNormal3f(0.0f, std::sin(a), std::cos(a));
            DrawTexturedVertex(x, spring + radius * a, x, ya, za);
            glNormal3f(0.0f, std::sin(b), std::cos(b));
            DrawTexturedVertex(x, spring + radius * b, x, yb, zb);
        }
        glEnd();
    }
    for (const float x : {0.0f, length}) {
        glNormal3f(x == 0.0f ? -1.0f : 1.0f, 0.0f, 0.0f);
        glBegin(GL_POLYGON);
        DrawTexturedVertex(0.0f, 0.0f, x, 0.0f, -radius);
        DrawTexturedVertex(2.0f * radius, 0.0f, x, 0.0f, radius);
        for (int arc = 0; arc <= around; ++arc) {
            const float angle = Pi * static_cast<float>(arc) / around;
            const float z = radius * std::cos(angle);
            const float y = spring + radius * std::sin(angle);
            DrawTexturedVertex(radius + z, y, x, y, z);
        }
        glEnd();
    }
}

// 방향별 벽 함수가 셀 경계 검사를 마친 뒤 호출한다. 같은 충돌 치수에서 로컬 울타리를
// 이동·회전하고, 바닥 받침과 굴곡진 윗면에 서로 다른 재질을 쓴다(CG_04 39~48쪽).
void DrawWallBox(float minX, float maxX, float minZ, float maxZ)
{
    const float width = maxX - minX;
    const float depth = maxZ - minZ;
    const bool alongX = width >= depth;
    const float length = alongX ? width : depth;
    const float radius = (alongX ? depth : width) * 0.5f;
    const float spring = WallHeight - radius;
    glPushMatrix();
    if (alongX) {
        glTranslatef(minX, 0.0f, (minZ + maxZ) * 0.5f);
    } else {
        glTranslatef((minX + maxX) * 0.5f, 0.0f, minZ);
        glRotatef(-90.0f, 0.0f, 1.0f, 0.0f);
    }
    DrawWallFace(length, 0.0f, spring, -radius);
    DrawWallFace(length, 0.0f, spring, radius);
    DrawHedgeTop(length, spring, radius);

    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT);
    glDisable(GL_TEXTURE_2D);
    world::ApplyMaterial({0.16f, 0.20f, 0.25f}, 24.0f, 0.21f);
    DrawWallFace(length, 0.0f, 0.16f, -radius - 0.001f);
    DrawWallFace(length, 0.0f, 0.16f, radius + 0.001f);
    world::ApplyMaterial({0.34f, 0.38f, 0.42f}, 35.0f, 0.26f);
    DrawWallFace(length, 0.16f, 0.178f, -radius - 0.001f);
    DrawWallFace(length, 0.16f, 0.178f, radius + 0.001f);
    glPopAttrib();
    glPopMatrix();
}

// 월드 순회가 North 비트를 확인한 뒤 호출한다. 공용 셀과 벽 두께로 북쪽 경계에 배치한다.
void DrawNorthWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x, x + CellSize, z - halfThickness, z + halfThickness);
}

// 월드 순회가 West 비트를 확인한 뒤 호출한다. 두 칸의 서쪽 공유 경계를 한 번 그린다.
void DrawWestWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x - halfThickness, x + halfThickness, z, z + CellSize);
}

// 월드 순회가 마지막 행의 South 비트를 확인한 뒤 호출한다. 바깥쪽 경계를 닫는다.
void DrawSouthBoundaryWall(int row, int col)
{
    const float x = static_cast<float>(col) * CellSize;
    const float z = static_cast<float>(row + 1) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x, x + CellSize, z - halfThickness, z + halfThickness);
}

// 월드 순회가 마지막 열의 East 비트를 확인한 뒤 호출한다. 미로가 지정한 열린 출구는
// 이 경로를 건너뛰고 명시적인 출구 패스가 그린다.
void DrawEastBoundaryWall(int row, int col)
{
    const float x = static_cast<float>(col + 1) * CellSize;
    const float z = static_cast<float>(row) * CellSize;
    const float halfThickness = WallThickness * 0.5f;
    DrawWallBox(x - halfThickness, x + halfThickness, z, z + CellSize);
}

// 월드의 객체 순회가 호출한다. 수집 이벤트 뒤 공유 마스크의 비트가 바뀌면 그 객체를 건너뛴다.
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

// 월드가 모델을 그리기 전에 호출한다. LoadModels의 배열 순서와 모델 ID를 대응시킨다.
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

// WorldRenderer가 수집품의 모델 행렬을 올린 뒤 호출한다. CG_09 12~25쪽의
// 확산·정반사·발광 조합으로 어두운 미로에서도 장미·별·모자의 표면을 구분한다.
void SetItemMaterial(ModelId model)
{
    switch (model) {
    case ModelId::Rose:
        world::ApplyMaterial({0.83f, 0.16f, 0.25f}, 21.0f, 0.28f, {0.10f, 0.012f, 0.018f});
        break;
    case ModelId::Star:
        world::ApplyMaterial({0.99f, 0.75f, 0.29f}, 61.0f, 0.75f, {0.22f, 0.102f, 0.019f});
        break;
    case ModelId::Hat:
        world::ApplyMaterial({0.68f, 0.40f, 0.27f}, 32.0f, 0.33f, {0.064f, 0.028f, 0.018f});
        break;
    case ModelId::LampPost:
        break;
    }
}

// 월드 객체 패스가 재질과 TRS를 준비한 뒤 호출한다. 공용 .dat의 삼각형 인덱스와
// 정점 법선을 GL에 보낸다(과제 4~6쪽 SOR 연계, Prac08 18~23쪽).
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

// 게임 시작 중 GameApp이 EXE 옆 assets를 찾은 뒤 호출한다. 공용 SOR 로더로
// 네 메시가 모두 성공할 때만 교체하므로 한 파일이 실패해도 기존 메시가 유지된다.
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

// GameApp이 첫 WGL 프레임에서 호출한다. 필수 BMP와 새 금속·천체 핸들을
// 별도로 준비하고 어느 경로든 실패할 때 새 리소스만 정리한다.
bool WorldRenderer::LoadTextures(const std::filesystem::path& assetFolder,
                                 TextureLoadFailure& failure)
{
    failure = {};
    if (floorTexture_ != 0 && wallTexture_ != 0 && skyTexture_ != 0 &&
        brushedTexture_ != 0 && spaceTextures_.nebula != 0) {
        return true;
    }
    std::array<GLuint, 3> maps{};
    const std::array<std::filesystem::path, 3> paths{
        assetFolder / "textures" / "floor.bmp",
        assetFolder / "textures" / "wall.bmp",
        assetFolder / "textures" / "sky.bmp"};
    for (std::size_t index = 0; index < maps.size(); ++index) {
        if (!UploadBmpTexture(paths[index], maps[index], failure.message, index != 2)) {
            failure.file = paths[index];
            glDeleteTextures(static_cast<GLsizei>(maps.size()), maps.data());
            return false;
        }
    }

    GLuint brushed = 0;
    world::SpaceTextures space;
    if (!world::GenerateBrushedTexture(brushed, failure.message) ||
        !world::GenerateSpaceTextures(space, failure.message)) {
        failure.file = assetFolder / "textures";
        glDeleteTextures(static_cast<GLsizei>(maps.size()), maps.data());
        glDeleteTextures(1, &brushed);
        return false;
    }

    const GLuint previous[]{floorTexture_, wallTexture_, skyTexture_, brushedTexture_};
    glDeleteTextures(4, previous);
    world::DeleteSpaceTextures(spaceTextures_);
    floorTexture_ = maps[0];
    wallTexture_ = maps[1];
    skyTexture_ = maps[2];
    brushedTexture_ = brushed;
    spaceTextures_ = space;
    return true;
}

// GameApp이 프레임의 카메라와 SceneView를 확정한 뒤 호출한다. CG_06 4~8,15~21쪽의
// 순서에 따라 하늘·불투명 월드·투명 광 효과를 그린다. 새 잠금·수집 상태를 반영하고,
// Prac06 3~5쪽의 행렬 스택과 GL 상태를 복원해 뒤따르는 UI 직교 투영과 독립시킨다.
void WorldRenderer::Draw(const SceneView& scene,
                         const CameraMatrices& camera,
                         int width, int height) const
{
    if (width <= 0 || height <= 0) {
        return;
    }

    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glViewport(0, 0, width, height);
    glClearColor(0.014f, 0.019f, 0.043f, 1.0f);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
    glClearDepth(1.0);
    glDisable(GL_SCISSOR_TEST);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glDisable(GL_LIGHTING);
    glDisable(GL_COLOR_MATERIAL);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadMatrixf(camera.projection.data());
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadMatrixf(camera.view.data());
    world::DrawSpaceSky(camera, skyTexture_, spaceTextures_);

    const MazeGrid& grid = scene.layout.grid;
    const auto rows = static_cast<std::size_t>(grid.rows);
    const auto cols = static_cast<std::size_t>(grid.cols);
    if (grid.rows > 0 && grid.cols > 0 && grid.walls.size() == rows * cols) {
        world::ConfigureSceneLights(scene);
        const GLfloat fog[]{0.032f, 0.047f, 0.088f, 1.0f};
        glEnable(GL_FOG);
        glFogi(GL_FOG_MODE, GL_EXP2);
        glFogf(GL_FOG_DENSITY, 0.034f);
        glFogfv(GL_FOG_COLOR, fog);

        const float mazeWidth = static_cast<float>(grid.cols) * CellSize;
        const float mazeDepth = static_cast<float>(grid.rows) * CellSize;
        DrawFoundation(mazeWidth, mazeDepth);
        if (floorTexture_ != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, floorTexture_);
        }
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        const Vec3 floorColor = floorTexture_ != 0 ? Vec3{0.90f, 0.80f, 0.68f}
                                                  : Vec3{0.54f, 0.37f, 0.27f};
        world::ApplyMaterial(floorColor, 18.0f, 0.19f);
        DrawFloor(mazeWidth, mazeDepth);

        if (wallTexture_ != 0) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, wallTexture_);
        } else {
            glDisable(GL_TEXTURE_2D);
        }
        const Vec3 wallColor = wallTexture_ != 0 ? Vec3{0.77f, 0.86f, 0.82f}
                                                : Vec3{0.25f, 0.37f, 0.33f};
        world::ApplyMaterial(wallColor, 26.0f, 0.26f);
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
            // CG_04 30~35, 39~48쪽 합성 행렬에 따라 정점에는 S, R_y, T가 순서대로 적용된다.
            glTranslatef(transform.position.x, transform.position.y, transform.position.z);
            glRotatef(transform.yawDegrees, 0.0f, 1.0f, 0.0f);
            glScalef(transform.scale, transform.scale, transform.scale);
            if (object.model == ModelId::LampPost) {
                world::DrawLamp(models_[modelIndex], brushedTexture_);
            } else {
                SetItemMaterial(object.model);
                DrawMesh(models_[modelIndex]);
            }
            glPopMatrix();
        }
        world::DrawGate(scene, brushedTexture_);
        world::DrawLightEffects(scene, camera);
    }

    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

}
