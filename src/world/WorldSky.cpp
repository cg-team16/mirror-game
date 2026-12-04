#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>

#include "world/WorldSky.h"

#include <algorithm>
#include <cmath>

namespace prince::world {
namespace {

constexpr float Pi = 3.14159265358979f;
constexpr float SkyRadius = 92.0f;

struct Planet {
    Vec3 center;
    float radius;
    Vec3 color;
};

constexpr std::array<Planet, 4> Planets{{
    {{MoonDirection.x * 61.0f, MoonDirection.y * 61.0f, MoonDirection.z * 61.0f},
     3.6f, {0.66f, 0.74f, 0.91f}},
    {{40.0f, 22.0f, -22.0f}, 7.7f, {0.45f, 0.70f, 0.85f}},
    {{7.0f, 16.0f, -51.0f}, 5.5f, {0.88f, 0.45f, 0.30f}},
    {{30.0f, 26.0f, 40.0f}, 4.8f, {0.56f, 0.41f, 0.76f}},
}};

// 천체 패스와 절차 텍스처가 공유하는 구면 매개화다. CG_05 33~36쪽의 곡면 표본점과
// CG_11 9~23쪽의 구면 UV를 연결해 위도·경도가 바뀔 때 단위구의 좌표를 돌려준다.
Vec3 SpherePoint(float latitude, float longitude)
{
    const float horizontal = std::cos(latitude);
    return {horizontal * std::cos(longitude), std::sin(latitude), horizontal * std::sin(longitude)};
}

// 텍스처 생성과 고정 별 배치에서만 호출하는 정수 해시다. 전역 난수 상태 없이
// 같은 격자나 별 번호가 주어질 때 0~1 밝기를 매번 같은 값으로 결정한다.
float HashUnit(std::uint32_t value)
{
    value ^= value >> 16;
    value *= 0x7feb352dU;
    value ^= value >> 15;
    value *= 0x846ca68bU;
    value ^= value >> 16;
    return static_cast<float>(value >> 8) / 16777215.0f;
}

// 성운·행성 텍스처를 채울 때 호출한다. 해시한 단위 격자의 밝기를 부드러운 곡선으로
// 보간하므로 구면의 경도 이음매를 건너도 같은 3차원 좌표는 같은 밝기를 얻는다(CG_11 41쪽).
float Noise(float x, float y, float z)
{
    const int ix = static_cast<int>(std::floor(x));
    const int iy = static_cast<int>(std::floor(y));
    const int iz = static_cast<int>(std::floor(z));
    const float fx = x - static_cast<float>(ix);
    const float fy = y - static_cast<float>(iy);
    const float fz = z - static_cast<float>(iz);
    const std::array<float, 3> weights{
        fx * fx * (3.0f - 2.0f * fx),
        fy * fy * (3.0f - 2.0f * fy),
        fz * fz * (3.0f - 2.0f * fz)};
    float intensity = 0.0f;
    for (unsigned int dz = 0; dz < 2; ++dz) {
        for (unsigned int dy = 0; dy < 2; ++dy) {
            for (unsigned int dx = 0; dx < 2; ++dx) {
                const auto index = (static_cast<std::uint32_t>(ix) + dx) * 0x198a8d3bU ^
                                   (static_cast<std::uint32_t>(iy) + dy) * 0x9e3779b9U ^
                                   (static_cast<std::uint32_t>(iz) + dz) * 0x632be59bU;
                const float weight = (dx ? weights[0] : 1.0f - weights[0]) *
                                     (dy ? weights[1] : 1.0f - weights[1]) *
                                     (dz ? weights[2] : 1.0f - weights[2]);
                intensity += HashUnit(index) * weight;
            }
        }
    }
    return intensity;
}

// 텍스처 준비 중 구면에서 샘플링한다. 저주파 성운이나 대륙과 고주파 표면 무늬가
// 같이 보이도록 같은 월드 방향에 서로 다른 주기의 3차원 노이즈를 합한다(CG_11 41쪽).
float FractalNoise(const Vec3& direction, float scale, float seed)
{
    float result = 0.0f;
    float weight = 0.55f;
    for (int octave = 0; octave < 3; ++octave) {
        result += weight * Noise(direction.x * scale + seed, direction.y * scale + 11.0f,
                                 direction.z * scale - seed);
        scale *= 2.1f;
        weight *= 0.49f;
    }
    return result;
}

// 초기화 중 구면 방향에서 성운의 색을 계산한다. 노이즈가 두 은하 띠의 폭과 농도를
// 조절하고, 어두운 바탕이 아래 미로의 조명 대비를 유지한다(CG_11 41쪽 절차적 텍스처).
Vec3 NebulaColor(const Vec3& direction)
{
    const float coarse = FractalNoise(direction, 3.9f, 17.0f);
    const float grains = FractalNoise(direction, 14.0f, 31.0f);
    const float wave = 0.10f * std::sin(4.0f * direction.x - 2.0f * direction.z);
    const float band = direction.y * 0.76f - direction.x * 0.33f + direction.z * 0.33f
                     - 0.22f + wave + 0.19f * (coarse - 0.42f);
    const float violet = std::exp(-22.0f * band * band) *
                         std::max(0.0f, coarse - 0.24f) * (0.40f + grains * 1.10f);
    const float shelf = direction.y * 0.65f + direction.x * 0.31f + direction.z * 0.50f + 0.16f;
    const float turquoise = std::exp(-31.0f * shelf * shelf) * grains * coarse;
    return {0.014f + 0.18f * violet + 0.03f * turquoise,
            0.019f + 0.13f * violet + 0.13f * turquoise,
            0.043f + 0.34f * violet + 0.23f * turquoise};
}

// 천체 텍스처를 만들 때 각 표면 위치의 바탕색을 결정한다. 구면 UV가 경도를 돌면 암석,
// 고리 행성 띠, 붉은 먼지, 얼음 대륙의 노이즈가 이어진다(CG_11 9~23, 41쪽).
Vec3 PlanetColor(const Vec3& direction, std::size_t index)
{
    const float seed = static_cast<float>(index) * 23.0f + 7.0f;
    const float fields = FractalNoise(direction, 5.0f, seed);
    const float grain = FractalNoise(direction, 35.0f, seed + 10.0f);
    float albedo = 0.56f + fields * 0.44f + grain * 0.16f;
    if (index == 0) {
        albedo = 0.66f + grain * 0.43f + std::max(0.0f, fields - 0.35f) * 0.48f;
    } else if (index == 1) {
        const float wind = fields * 4.0f + 0.3f * std::sin(direction.x * 17.0f + direction.z * 13.0f);
        const float bands = 0.5f + 0.5f * std::sin(direction.y * 42.0f + wind);
        albedo = 0.60f + bands * 0.42f + grain * 0.18f;
    }
    const Vec3 color = Planets[index].color;
    return {color.x * albedo + grain * 0.08f, color.y * albedo + grain * 0.07f,
            color.z * albedo + grain * 0.06f};
}

// GenerateSpaceTextures가 WGL 초기화 직후 호출한다. 각 텍셀의 위도·경도를 단위구
// 방향으로 바꿔 샘플러를 부르고, glTexImage2D가 요구하는 RGB 순서로 저장한다(Prac09 3~6쪽).
template <typename ColorSampler>
std::vector<std::uint8_t> MakeSphericalTexture(int width, int height, ColorSampler sample)
{
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 3U);
    for (int y = 0; y < height; ++y) {
        const float latitude = Pi * ((static_cast<float>(y) + 0.5f) / static_cast<float>(height) - 0.5f);
        for (int x = 0; x < width; ++x) {
            const float longitude = 2.0f * Pi * (static_cast<float>(x) + 0.5f) / static_cast<float>(width);
            const Vec3 color = sample(SpherePoint(latitude, longitude));
            const auto offset = (static_cast<std::size_t>(y) * width + x) * 3U;
            pixels[offset] = static_cast<std::uint8_t>(std::clamp(color.x, 0.0f, 1.0f) * 255.0f);
            pixels[offset + 1] = static_cast<std::uint8_t>(std::clamp(color.y, 0.0f, 1.0f) * 255.0f);
            pixels[offset + 2] = static_cast<std::uint8_t>(std::clamp(color.z, 0.0f, 1.0f) * 255.0f);
        }
    }
    return pixels;
}

// DrawSphere가 각 위도 띠의 꼭짓점에서 호출한다. 월드 좌표의 달 방향과
// 단위구 법선의 내적으로 낮·밤을 구분하고, 구면 UV와 정점을 함께 전달한다
// (CG_09 12~16쪽 확산광, CG_11 9~23쪽 매핑). 성운과 달은 빛이 있는 그대로 보인다.
void EmitSphereVertex(int row, int col, int stacks, int slices, float radius, bool shaded)
{
    const float u = static_cast<float>(col) / slices;
    const float v = static_cast<float>(row) / stacks;
    const Vec3 normal = SpherePoint(Pi * (v - 0.5f), 2.0f * Pi * u);
    if (shaded) {
        const float incidence = normal.x * MoonDirection.x + normal.y * MoonDirection.y +
                                normal.z * MoonDirection.z;
        const float diffuse = std::max(0.0f, incidence);
        glColor3f(0.10f + 0.90f * diffuse, 0.13f + 0.86f * diffuse, 0.20f + 0.80f * diffuse);
    }
    glTexCoord2f(u, 0.002f + v * 0.996f);
    glVertex3f(radius * normal.x, radius * normal.y, radius * normal.z);
}

// 하늘 패스가 성운 겉면과 각 천체를 현재 행렬에서 그릴 때 호출한다. CG_05의 표본 곡면과
// CG_11의 구면 텍스처를 경도 방향 사각형 띠에 적용해 화면 회전 중에도 방향이 이어진다.
void DrawSphere(float radius, unsigned int texture, bool shaded)
{
    constexpr int Stacks = 32;
    constexpr int Slices = 64;
    if (texture != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texture);
    } else {
        glDisable(GL_TEXTURE_2D);
    }
    for (int row = 0; row < Stacks; ++row) {
        glBegin(GL_QUAD_STRIP);
        for (int col = 0; col <= Slices; ++col) {
            EmitSphereVertex(row, col, Stacks, Slices, radius, shaded);
            EmitSphereVertex(row + 1, col, Stacks, Slices, radius, shaded);
        }
        glEnd();
    }
}

// DrawStars가 각 별의 높이와 경도를 결정할 때 쓴다. 위도를 직접 균일화하는 대신
// 단위구의 y를 균일하게 뽑아 극에만 몰리지 않는 고정 별 위치를 만든다.
Vec3 StarPosition(unsigned int index)
{
    const float vertical = 2.0f * HashUnit(index * 5U + 3217U) - 1.0f;
    const float longitude = HashUnit(index * 7U + 9277U) * (2.0f * Pi);
    const Vec3 direction = SpherePoint(std::asin(vertical), longitude);
    constexpr float distance = SkyRadius - 3.0f;
    return {direction.x * distance, direction.y * distance, direction.z * distance};
}

// DrawSpaceSky에서 성운을 그린 뒤 호출한다. 재현 가능한 위치·크기·색을 쓰므로
// 카메라가 회전하면 깊은 우주처럼 별 무리가 같이 움직이고, 가까운 천체는 별을 가린다.
void DrawStars()
{
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    constexpr std::array<float, 3> sizes{1.0f, 1.8f, 2.75f};
    constexpr std::array<unsigned int, 4> ranges{0, 1600, 2020, 2080};
    for (std::size_t group = 0; group < sizes.size(); ++group) {
        glPointSize(sizes[group]);
        glBegin(GL_POINTS);
        for (unsigned int i = ranges[group]; i < ranges[group + 1]; ++i) {
            const Vec3 position = StarPosition(i);
            const float tint = HashUnit(i * 3U + 117U);
            const float brightness = 0.19f + 0.63f * HashUnit(i * 7U + 711U);
            const float alpha = group == 0 ? brightness * 0.43f : brightness;
            glColor4f(0.74f + tint * 0.24f, 0.79f + tint * 0.16f, 1.0f - tint * 0.22f, alpha);
            glVertex3f(position.x, position.y, position.z);
        }
        glEnd();
    }

    glBegin(GL_LINES);
    for (unsigned int i = 2020; i < 2060; ++i) {
        const Vec3 p = StarPosition(i);
        const float length = 0.23f + HashUnit(i + 311U) * 0.34f;
        const Vec3 right{-p.z / (SkyRadius - 3.0f), 0.0f, p.x / (SkyRadius - 3.0f)};
        glColor4f(0.59f, 0.76f, 1.0f, 0.01f);
        glVertex3f(p.x, p.y - length, p.z);
        glColor4f(0.91f, 0.96f, 1.0f, 0.56f);
        glVertex3f(p.x, p.y, p.z);
        glVertex3f(p.x, p.y, p.z);
        glColor4f(0.59f, 0.76f, 1.0f, 0.01f);
        glVertex3f(p.x, p.y + length, p.z);
        glVertex3f(p.x - right.x * length, p.y, p.z - right.z * length);
        glColor4f(0.91f, 0.96f, 1.0f, 0.44f);
        glVertex3f(p.x, p.y, p.z);
        glVertex3f(p.x, p.y, p.z);
        glColor4f(0.59f, 0.76f, 1.0f, 0.01f);
        glVertex3f(p.x + right.x * length, p.y, p.z + right.z * length);
    }
    glEnd();
    glDisable(GL_BLEND);
}

// 불투명 천체 뒤에 호출한다. 고리 기울기는 ModelView에서 행성 중심을 기준으로 적용한다
// (CG_04 39~48쪽). 깊이 검사를 유지하므로 멀리 있는 반쪽의 고리가 행성 뒤로 가려진다
// (CG_08 17~25쪽). 반투명 먼지층은 RGB/알파를 가진 여러 띠를 붙여 그린다.
void DrawPlanetRings(const Planet& planet)
{
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glPushMatrix();
    glTranslatef(planet.center.x, planet.center.y, planet.center.z);
    glRotatef(10.0f, 0.0f, 0.0f, 1.0f);
    glRotatef(-34.0f, 1.0f, 0.0f, 0.0f);
    constexpr int BandCount = 12;
    for (int band = 0; band < BandCount; ++band) {
        const float inner = planet.radius * (1.30f + 0.065f * band);
        const float outer = inner + planet.radius * (band == 5 ? 0.022f : 0.063f);
        const float bandValue = HashUnit(static_cast<unsigned int>(band + 75));
        glBegin(GL_QUAD_STRIP);
        for (int segment = 0; segment <= 96; ++segment) {
            const float angle = 2.0f * Pi * static_cast<float>(segment) / 96.0f;
            const float x = std::cos(angle);
            const float z = std::sin(angle);
            const float light = 0.62f + 0.25f * (-MoonDirection.x * x - MoonDirection.z * z);
            const float alpha = band == 5 ? 0.06f : (0.23f + 0.52f * bandValue) * light;
            glColor4f(0.57f + 0.15f * bandValue, 0.68f + 0.13f * bandValue, 0.89f, alpha);
            glVertex3f(inner * x, 0.0f, inner * z);
            glVertex3f(outer * x, 0.0f, outer * z);
        }
        glEnd();
    }
    glPopMatrix();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

}

// 절차적 하늘·금속 준비 단계가 호출한다. 텍스처 객체, 래핑, 보간, RGB 전송은
// Prac09 3~10쪽의 방식으로 설정한다. 성공 또는 실패 후 호출자의 바인딩·픽셀 정렬을 되돌린다.
bool UploadProceduralTexture(int width, int height, const std::vector<std::uint8_t>& pixels,
                             bool repeatVertical, unsigned int& texture, std::string& error)
{
    GLint oldTexture = 0;
    GLint oldAlignment = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &oldAlignment);
    GLuint handle = 0;
    glGenTextures(1, &handle);
    if (handle == 0) {
        error = "절차 텍스처의 OpenGL 핸들을 만들지 못했습니다.";
        return false;
    }

    glBindTexture(GL_TEXTURE_2D, handle);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeatVertical ? GL_REPEAT : GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, width, height, 0, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    const GLenum uploadError = glGetError();
    glPixelStorei(GL_UNPACK_ALIGNMENT, oldAlignment);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTexture));
    if (uploadError != GL_NO_ERROR) {
        glDeleteTextures(1, &handle);
        error = "절차 텍스처를 올리지 못했습니다. OpenGL 코드: " + std::to_string(uploadError);
        return false;
    }

    texture = handle;
    return true;
}

// LoadTextures가 BMP 세 개를 읽은 다음 호출한다. 구면 좌표로 암흑 성운과 천체별
// 표면을 만든 뒤 WGL에 올린다. 하나라도 실패하면 새 핸들을 정리하고 원래 결과는 보존한다.
bool GenerateSpaceTextures(SpaceTextures& textures, std::string& error)
{
    SpaceTextures loaded;
    if (!UploadProceduralTexture(512, 256, MakeSphericalTexture(512, 256, NebulaColor),
                                 false, loaded.nebula, error)) {
        return false;
    }
    for (std::size_t planet = 0; planet < loaded.planets.size(); ++planet) {
        // 천체 번호를 캡처한 색상 콜백은 구면 텍스처의 각 정규화 방향을 받을 때 호출된다.
        const auto sample = [planet](const Vec3& direction) { return PlanetColor(direction, planet); };
        if (!UploadProceduralTexture(256, 128, MakeSphericalTexture(256, 128, sample),
                                     false, loaded.planets[planet], error)) {
            DeleteSpaceTextures(loaded);
            return false;
        }
    }
    textures = loaded;
    return true;
}

// 현재 WGL 컨텍스트에서 월드 초기화 중 오류가 나거나 텍스처를 교체할 때 호출한다.
// OpenGlHost가 컨텍스트를 없앤 뒤에는 OpenGL 호출 없이 나머지 리소스가 같이 해제된다.
void DeleteSpaceTextures(SpaceTextures& textures)
{
    glDeleteTextures(1, &textures.nebula);
    glDeleteTextures(static_cast<GLsizei>(textures.planets.size()), textures.planets.data());
    textures = {};
}

// WorldRenderer가 매 프레임 투영을 설정한 뒤 호출한다. View의 이동 성분을 지워 원거리
// 천체의 시차를 억제한다(CG_07 10~18쪽, Prac06 3~5쪽). 성운·별 뒤에 불투명 행성 및
// 가려지는 고리를 렌더링하고, 전경 미로의 깊이 검사에는 하늘의 깊이를 넘기지 않는다.
void DrawSpaceSky(const CameraMatrices& camera, unsigned int backdrop, const SpaceTextures& textures)
{
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT |
                 GL_POINT_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    auto rotation = camera.view;
    rotation[12] = 0.0f;
    rotation[13] = 0.0f;
    rotation[14] = 0.0f;
    glLoadMatrixf(rotation.data());
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    if (textures.nebula != 0) {
        glColor3f(1.0f, 1.0f, 1.0f);
        DrawSphere(SkyRadius, textures.nebula, false);
    }
    if (backdrop != 0) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glColor3f(0.034f, 0.050f, 0.077f);
        DrawSphere(SkyRadius - 1.0f, backdrop, false);
        glDisable(GL_BLEND);
    }
    DrawStars();

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    for (std::size_t index = 0; index < Planets.size(); ++index) {
        const Planet& planet = Planets[index];
        glPushMatrix();
        glTranslatef(planet.center.x, planet.center.y, planet.center.z);
        glColor3f(0.95f, 0.98f, 1.0f);
        DrawSphere(planet.radius, textures.planets[index], index != 0);
        glPopMatrix();
    }
    DrawPlanetRings(Planets[1]);
    glClear(GL_DEPTH_BUFFER_BIT);
    glPopMatrix();
    glPopAttrib();
}

}
