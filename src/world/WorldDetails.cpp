#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>

#include "world/WorldDetails.h"
#include "world/WorldSky.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace prince::world {
namespace {

constexpr float Pi = 3.14159265358979f;
constexpr float GateInnerRadius = 1.42f;
constexpr float GateOuterRadius = 1.68f;
constexpr float GateSpring = 2.12f;

struct GateFrame {
    Vec3 origin;
    Vec3 outward;
    float yaw;
};

// 문짝·출구 광원·빛줄기 패스가 공통으로 호출한다. MazeLayout의 exitCell/exitSide를
// 읽어 물리 충돌 경계에 중심을 놓는다. 로컬 +Z가 바깥을 향하도록 회전한다(CG_04 39~48쪽 TRS).
GateFrame ExitFrame(const MazeLayout& maze)
{
    GateFrame frame{CellCenter(maze.exitCell), {}, 0.0f};
    switch (maze.exitSide) {
    case North:
        frame.outward.z = -1.0f;
        frame.yaw = 180.0f;
        break;
    case East:
        frame.outward.x = 1.0f;
        frame.yaw = 90.0f;
        break;
    case South:
        frame.outward.z = 1.0f;
        break;
    case West:
        frame.outward.x = -1.0f;
        frame.yaw = -90.0f;
        break;
    }
    frame.origin.x += frame.outward.x * CellSize * 0.5f;
    frame.origin.z += frame.outward.z * CellSize * 0.5f;
    return frame;
}

// 조명 슬롯을 정하고 빛 번짐의 위치를 계산할 때 호출한다. 모델의 TRS 중 높이
// 배율을 반영해 .dat 랜턴 유리 내부와 월드 광원의 위치를 일치시킨다(CG_04 39~48쪽).
Vec3 LampHead(const ObjectInstance& lamp)
{
    const Transform& transform = lamp.transform;
    return {transform.position.x, transform.position.y + LampLightHeight * transform.scale,
            transform.position.z};
}

// ConfigureSceneLights가 View 행렬이 적용된 현재 프레임에서 호출한다. w=1 위치와
// 거리 감쇠 1/(a0+a1*d+a2*d²)를 설정한다(CG_09 8~11쪽, Prac08 16~23쪽).
void SetPointLight(GLenum slot, const Vec3& position, const Vec3& tint, float quadratic)
{
    const GLfloat coordinates[]{position.x, position.y, position.z, 1.0f};
    const GLfloat black[]{0.0f, 0.0f, 0.0f, 1.0f};
    const GLfloat diffuse[]{tint.x, tint.y, tint.z, 1.0f};
    const GLfloat specular[]{tint.x * 0.87f, tint.y * 0.87f, tint.z * 0.87f, 1.0f};
    glLightfv(slot, GL_POSITION, coordinates);
    glLightfv(slot, GL_AMBIENT, black);
    glLightfv(slot, GL_DIFFUSE, diffuse);
    glLightfv(slot, GL_SPECULAR, specular);
    glLightf(slot, GL_CONSTANT_ATTENUATION, 0.62f);
    glLightf(slot, GL_LINEAR_ATTENUATION, 0.09f);
    glLightf(slot, GL_QUADRATIC_ATTENUATION, quadratic);
    glLightf(slot, GL_SPOT_CUTOFF, 180.0f);
    glEnable(slot);
}

// 그려지는 SOR 메시의 각 삼각형을 재질 패스에서 나눌 때 호출한다. 모델러가 합의한
// 랜턴의 높이 구간을 기준으로 유리를 고르고, 기둥·지붕은 금속 표면으로 남긴다.
bool IsLanternGlass(const MeshData& model, const std::array<std::uint32_t, 3>& triangle)
{
    const float y0 = model.vertices[triangle[0]].position.y;
    const float y1 = model.vertices[triangle[1]].position.y;
    const float y2 = model.vertices[triangle[2]].position.y;
    const float low = std::min({y0, y1, y2});
    const float high = std::max({y0, y1, y2});
    return low >= 1.498f && high <= 1.692f && high - low > 0.045f;
}

// DrawLamp의 금속·유리 패스가 호출한다. CG_05 12~19, 33~36쪽의 인덱스 메시와
// Prac08 18~23쪽의 법선을 이어 사용한다. CG_11 9~23쪽의 원통 투영으로 UV를
// 만들며, 경도 이음매를 지나는 삼각형은 U를 풀어서 면 안에서 역방향 보간되지 않게 한다.
void DrawLampTriangles(const MeshData& model, bool glass)
{
    glBegin(GL_TRIANGLES);
    for (const auto& triangle : model.triangles) {
        if (IsLanternGlass(model, triangle) != glass) {
            continue;
        }
        std::array<float, 3> u{};
        for (std::size_t corner = 0; corner < u.size(); ++corner) {
            const auto& position = model.vertices[triangle[corner]].position;
            u[corner] = std::atan2(position.z, position.x) / (2.0f * Pi) + 0.5f;
        }
        const auto range = std::minmax_element(u.begin(), u.end());
        const bool wraps = *range.second - *range.first > 0.5f;
        for (std::size_t corner = 0; corner < u.size(); ++corner) {
            const MeshVertex& vertex = model.vertices[triangle[corner]];
            const float raw = u[corner];
            const float wrapped = wraps && raw < 0.5f ? raw + 1.0f : raw;
            glTexCoord2f(wrapped, vertex.position.y * 2.25f);
            glNormal3f(vertex.normal.x, vertex.normal.y, vertex.normal.z);
            glVertex3f(vertex.position.x, vertex.position.y, vertex.position.z);
        }
    }
    glEnd();
}

// 출구 석재와 문짝 패스가 glBegin(GL_QUADS) 안에서 호출한다. 면 법선과
// 표면 텍셀 좌표를 같은 꼭짓점에 전달한다(Prac05 12~15쪽, Prac09 3~6쪽).
void GateQuad(const Vec3& normal, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
              float textureWidth, float textureHeight)
{
    glNormal3f(normal.x, normal.y, normal.z);
    glTexCoord2f(0.0f, 0.0f); glVertex3f(a.x, a.y, a.z);
    glTexCoord2f(textureWidth, 0.0f); glVertex3f(b.x, b.y, b.z);
    glTexCoord2f(textureWidth, textureHeight); glVertex3f(c.x, c.y, c.z);
    glTexCoord2f(0.0f, textureHeight); glVertex3f(d.x, d.y, d.z);
}

// DrawGate와 DrawGateLeaf가 장식 기둥·받침·힌지의 육면체를 필요로 할 때 호출한다.
// 현재 모델 행렬과 재질을 사용해 각 면에 독립 법선으로 조명 반응을 전달한다(Prac05 12~15쪽).
void DrawBlock(const Vec3& lo, const Vec3& hi)
{
    const float x = (hi.x - lo.x) * 2.0f;
    const float y = (hi.y - lo.y) * 2.0f;
    const float z = (hi.z - lo.z) * 2.0f;
    glBegin(GL_QUADS);
    GateQuad({0, 0, -1}, {hi.x, lo.y, lo.z}, lo, {lo.x, hi.y, lo.z}, {hi.x, hi.y, lo.z}, x, y);
    GateQuad({0, 0,  1}, {lo.x, lo.y, hi.z}, {hi.x, lo.y, hi.z}, hi, {lo.x, hi.y, hi.z}, x, y);
    GateQuad({-1, 0, 0}, lo, {lo.x, lo.y, hi.z}, {lo.x, hi.y, hi.z}, {lo.x, hi.y, lo.z}, z, y);
    GateQuad({ 1, 0, 0}, {hi.x, lo.y, hi.z}, {hi.x, lo.y, lo.z}, {hi.x, hi.y, lo.z}, hi, z, y);
    GateQuad({0,  1, 0}, {lo.x, hi.y, hi.z}, hi, {hi.x, hi.y, lo.z}, {lo.x, hi.y, lo.z}, x, z);
    GateQuad({0, -1, 0}, lo, {hi.x, lo.y, lo.z}, {hi.x, lo.y, hi.z}, {lo.x, lo.y, hi.z}, x, z);
    glEnd();
}

// DrawGate가 기둥 위의 아치 석재를 배치할 때 호출한다. 각 석재의 안쪽·바깥쪽
// 원호를 다각형 띠로 표본화하고 분리한 줄눈으로 실루엣을 만든다(CG_05 곡면 표본화).
void DrawGateArch(const Vec3& base)
{
    constexpr int Stones = 16;
    constexpr float depth = 0.23f;
    for (int i = 0; i < Stones; ++i) {
        const float a = Pi * static_cast<float>(i) / Stones + 0.007f;
        const float b = Pi * static_cast<float>(i + 1) / Stones - 0.007f;
        const float cx = (std::cos(a) + std::cos(b)) * 0.5f;
        const float cy = (std::sin(a) + std::sin(b)) * 0.5f;
        const float xa = GateInnerRadius * std::cos(a);
        const float ya = GateSpring + GateInnerRadius * std::sin(a);
        const float xb = GateInnerRadius * std::cos(b);
        const float yb = GateSpring + GateInnerRadius * std::sin(b);
        const float oa = GateOuterRadius * std::cos(a);
        const float pa = GateSpring + GateOuterRadius * std::sin(a);
        const float ob = GateOuterRadius * std::cos(b);
        const float pb = GateSpring + GateOuterRadius * std::sin(b);
        const float variation = 0.89f + static_cast<float>((i * 7) % 5) * 0.046f;
        ApplyMaterial({base.x * variation, base.y * variation, base.z * variation}, 21.0f, 0.22f);
        glBegin(GL_QUADS);
        GateQuad({0, 0, -1}, {xb, yb, -depth}, {xa, ya, -depth}, {oa, pa, -depth},
                 {ob, pb, -depth}, 1.0f, 0.70f);
        GateQuad({0, 0, 1}, {xa, ya, depth}, {xb, yb, depth}, {ob, pb, depth},
                 {oa, pa, depth}, 1.0f, 0.70f);
        GateQuad({-cx, -cy, 0}, {xa, ya, -depth}, {xb, yb, -depth}, {xb, yb, depth},
                 {xa, ya, depth}, 1.0f, 1.0f);
        GateQuad({cx, cy, 0}, {oa, pa, depth}, {ob, pb, depth}, {ob, pb, -depth},
                 {oa, pa, -depth}, 1.0f, 1.0f);
        glEnd();
    }
}

// DrawGateLeaf가 문짝의 각 널빤지 교점을 구할 때 호출한다. 경첩에서 떨어진 거리와
// 아치 반경으로 위쪽 절단 길이를 계산해 문짝 두 장이 닫힐 때 arch 안을 채운다.
float LeafHeight(float outwardX)
{
    const float worldX = GateInnerRadius - std::abs(outwardX);
    return GateSpring + std::sqrt(std::max(0.0f, GateInnerRadius * GateInnerRadius - worldX * worldX)) - 0.045f;
}

// DrawGate가 좌우 경첩마다 호출한다. 잠기면 두 불투명 판이 경계를 채우고, 잠금이
// 풀리면 경첩을 원점으로 각각 회전해 통로를 연다(CG_04 30~35,39~48쪽 합성 변환).
void DrawGateLeaf(float side, bool open)
{
    constexpr float halfThickness = 0.066f;
    glPushMatrix();
    glTranslatef(side * GateInnerRadius, 0.0f, 0.0f);
    if (open) {
        glRotatef(side * 99.0f, 0.0f, 1.0f, 0.0f);
    }
    constexpr int Planks = 8;
    for (int i = 0; i < Planks; ++i) {
        const float first = -side * (0.015f + (GateInnerRadius - 0.029f) * i / Planks);
        const float second = -side * (0.015f + (GateInnerRadius - 0.029f) * (i + 1) / Planks);
        const float left = std::min(first, second);
        const float right = std::max(first, second);
        const float hLeft = LeafHeight(left);
        const float hRight = LeafHeight(right);
        const float tint = 0.10f + (i % 3) * 0.031f;
        ApplyMaterial(open ? Vec3{tint * 0.72f, tint * 0.96f, tint * 1.18f} : Vec3{tint, tint, tint},
                      48.0f, 0.48f);
        glBegin(GL_QUADS);
        GateQuad({0, 0, -1}, {right, 0.045f, -halfThickness}, {left, 0.045f, -halfThickness},
                 {left, hLeft, -halfThickness}, {right, hRight, -halfThickness}, 1.0f, 3.9f);
        GateQuad({0, 0, 1}, {left, 0.045f, halfThickness}, {right, 0.045f, halfThickness},
                 {right, hRight, halfThickness}, {left, hLeft, halfThickness}, 1.0f, 3.9f);
        GateQuad({0, 1, 0}, {left, hLeft, halfThickness}, {right, hRight, halfThickness},
                 {right, hRight, -halfThickness}, {left, hLeft, -halfThickness}, 1.0f, 0.33f);
        glEnd();
    }

    const float otherX = -side * (GateInnerRadius - 0.021f);
    const float left = std::min(0.0f, otherX);
    const float right = std::max(0.0f, otherX);
    const Vec3 trim = open ? Vec3{0.67f, 0.47f, 0.25f} : Vec3{0.59f, 0.59f, 0.59f};
    ApplyMaterial(trim, 61.0f, 0.68f);
    for (const float y : {0.20f, 0.75f, 1.56f}) {
        DrawBlock({left, y, -0.095f}, {right, y + 0.052f, 0.095f});
    }
    for (const float y : {0.34f, 1.21f, 1.96f}) {
        DrawBlock({-0.071f, y, -0.133f}, {0.071f, y + 0.135f, 0.133f});
    }
    DrawBlock({left, 0.048f, -0.10f}, {left + 0.042f, LeafHeight(left), 0.10f});
    DrawBlock({right - 0.042f, 0.048f, -0.10f}, {right, LeafHeight(right), 0.10f});

    glDisable(GL_TEXTURE_2D);
    const float center = -side * 0.73f;
    const float detail = open ? 0.47f : 0.83f;
    glColor3f(detail, detail, detail);
    glPushMatrix();
    glTranslatef(center, 1.17f, -0.105f);
    glRotatef(45.0f, 0.0f, 0.0f, 1.0f);
    DrawBlock({-0.112f, -0.112f, -0.011f}, {0.112f, 0.112f, 0.011f});
    glPopMatrix();
    glPopMatrix();
}

// DrawLightEffects가 가로등마다 호출한다. View의 오른쪽·위·시선 축만 사용한
// 빌보드를 광원에 두고, 중심에서 가장자리로 사라지는 알파를 보낸다(CG_07 10~18쪽).
void DrawLampGlow(const ObjectInstance& lamp, const CameraMatrices& camera)
{
    auto position = LampHead(lamp);
    const Vec3 right{camera.view[0], camera.view[4], camera.view[8]};
    const Vec3 up{camera.view[1], camera.view[5], camera.view[9]};
    position.x += camera.view[2] * 0.20f;
    position.y += camera.view[6] * 0.20f;
    position.z += camera.view[10] * 0.20f;
    const float radius = 0.45f * lamp.transform.scale;
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(1.0f, 0.60f, 0.22f, 0.28f);
    glVertex3f(position.x, position.y, position.z);
    glColor4f(1.0f, 0.41f, 0.09f, 0.0f);
    for (int i = 0; i <= 18; ++i) {
        const float angle = 2.0f * Pi * i / 18.0f;
        const float x = radius * std::cos(angle);
        const float y = radius * std::sin(angle);
        glVertex3f(position.x + right.x * x + up.x * y, position.y + right.y * x + up.y * y,
                   position.z + right.z * x + up.z * y);
    }
    glEnd();
}

// DrawGateSpill이 열린 문 안쪽에 빛줄기를 그릴 때 호출한다. 폭과 깊이를 작은 띠로
// 나누고 알파를 보간해 먼지 속 산란이 직선 모서리 없이 사라지게 한다(CG_08 17~25쪽의 깊이 비교).
void DrawSpillRays()
{
    constexpr int steps = 12;
    constexpr std::array<float, 5> across{-1.0f, -0.48f, 0.0f, 0.48f, 1.0f};
    constexpr std::array<float, 5> feather{0.0f, 0.36f, 1.0f, 0.36f, 0.0f};
    for (const float side : {-1.0f, 1.0f}) {
        for (std::size_t strip = 0; strip + 1 < across.size(); ++strip) {
            glBegin(GL_QUAD_STRIP);
            for (int step = 0; step <= steps; ++step) {
                const float t = static_cast<float>(step) / steps;
                const float z = 1.44f - 3.68f * t;
                const float x = side * (0.26f + 0.89f * t);
                const float y = 1.71f - 1.41f * t;
                const float halfWidth = 0.038f + 0.23f * t;
                const float alpha = 0.42f * (1.0f - t) * (1.0f - t);
                for (std::size_t edge = strip; edge <= strip + 1; ++edge) {
                    glColor4f(1.0f, 0.72f, 0.38f, alpha * feather[edge]);
                    glVertex3f(x + across[edge] * halfWidth, y + across[edge] * 0.27f * t, z);
                }
            }
            glEnd();
        }
    }
}

// DrawLightEffects가 문이 열린 프레임에만 호출한다. 문 뒤의 입사광에서 통로
// 안으로 축 방향 광선을 펴고 바닥에 남는 빛을 더한다. CG_08 17~25쪽의 깊이 비교로
// 문과 벽 뒤의 효과를 가리면서 반투명 표시가 깊이 값을 덮지 않게 한다.
void DrawGateSpill(const GateFrame& frame)
{
    glPushMatrix();
    glTranslatef(frame.origin.x, frame.origin.y, frame.origin.z);
    glRotatef(frame.yaw, 0.0f, 1.0f, 0.0f);
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(1.0f, 0.88f, 0.65f, 0.95f);
    glVertex3f(0.0f, 1.55f, 1.52f);
    glColor4f(1.0f, 0.55f, 0.20f, 0.0f);
    for (int i = 0; i <= 40; ++i) {
        const float angle = 2.0f * Pi * i / 40.0f;
        glVertex3f(1.28f * std::cos(angle), 1.55f + 1.95f * std::sin(angle), 1.52f);
    }
    glEnd();

    DrawSpillRays();

    glBegin(GL_TRIANGLE_FAN);
    glColor4f(1.0f, 0.63f, 0.26f, 0.29f);
    glVertex3f(0.0f, 0.010f, -0.16f);
    glColor4f(1.0f, 0.63f, 0.26f, 0.0f);
    for (int i = 0; i <= 32; ++i) {
        const float angle = 2.0f * Pi * i / 32.0f;
        glVertex3f(1.32f * std::cos(angle), 0.010f, -0.34f + 1.88f * std::sin(angle));
    }
    glEnd();
    glPopMatrix();
}

}

// WorldRenderer::LoadTextures가 같은 WGL 컨텍스트에서 한 번 호출한다. 반복되는 얇은
// 연마 결과 낮은 대비의 금속 얼룩을 만들고, 그레이스케일 RGB를 원통·판자 UV의 입력으로
// 올린다. CG_11 41쪽 절차 생성과 Prac09 3~10쪽 RGB 래핑을 사용한다.
bool GenerateBrushedTexture(unsigned int& texture, std::string& error)
{
    constexpr int width = 128;
    constexpr int height = 64;
    std::vector<std::uint8_t> pixels(width * height * 3U);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const float spin = 2.0f * Pi * static_cast<float>(x) / width;
            const float heightAngle = 2.0f * Pi * static_cast<float>(y) / height;
            const float brush = 14.0f * std::sin(17.0f * heightAngle + 0.42f * std::sin(3.0f * spin)) +
                                10.0f * std::cos(27.0f * heightAngle + 1.5f * std::sin(spin)) +
                                 7.0f * std::cos(3.0f * spin + 2.0f * heightAngle) +
                                 4.0f * std::sin(11.0f * spin + 6.0f * heightAngle);
            const auto value = static_cast<std::uint8_t>(std::clamp(210.0f + brush, 0.0f, 255.0f));
            const auto offset = (static_cast<std::size_t>(y) * width + x) * 3U;
            pixels[offset] = pixels[offset + 1] = pixels[offset + 2] = value;
        }
    }
    return UploadProceduralTexture(width, height, pixels, true, texture, error);
}

// 불투명 월드 패스를 시작할 때 WorldRenderer가 View를 올린 뒤 호출한다. CG_09 8~11쪽의
// w=0 방향광과 w=1 위치광을 나누고, 카메라에 가까운 등만 정해진 GL 슬롯에 연결한다.
// 출구가 열리는 프레임에는 문 뒤에 점광을 배정한다. 거리 순서나 잠금이 바뀔 때 이전 슬롯은 먼저 끈다.
void ConfigureSceneLights(const SceneView& scene)
{
    GLint slots = 0;
    glGetIntegerv(GL_MAX_LIGHTS, &slots);
    slots = std::min(slots, 8);
    for (GLint i = 0; i < slots; ++i) {
        glDisable(GL_LIGHT0 + static_cast<GLenum>(i));
    }

    const GLfloat ambient[]{0.20f, 0.23f, 0.32f, 1.0f};
    const GLfloat direction[]{MoonDirection.x, MoonDirection.y, MoonDirection.z, 0.0f};
    const GLfloat moonDiffuse[]{0.38f, 0.44f, 0.63f, 1.0f};
    const GLfloat moonSpecular[]{0.25f, 0.32f, 0.48f, 1.0f};
    const GLfloat black[]{0.0f, 0.0f, 0.0f, 1.0f};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, ambient);
    glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, GL_TRUE);
    glLightModeli(GL_LIGHT_MODEL_TWO_SIDE, GL_FALSE);
    glLightfv(GL_LIGHT0, GL_POSITION, direction);
    glLightfv(GL_LIGHT0, GL_AMBIENT, black);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, moonDiffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, moonSpecular);
    glLightf(GL_LIGHT0, GL_SPOT_CUTOFF, 180.0f);
    glEnable(GL_LIGHT0);
    glEnable(GL_LIGHTING);
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);

    struct RankedLamp {
        Vec3 position;
        float distanceSquared;
        std::uint32_t id;
    };
    std::vector<RankedLamp> lamps;
    lamps.reserve(scene.layout.objects.size());
    const Vec3 viewer = scene.player.feet;
    for (const auto& object : scene.layout.objects) {
        if (object.role == ObjectRole::LampObstacle) {
            const Vec3 head = LampHead(object);
            const float dx = head.x - viewer.x;
            const float dy = head.y - viewer.y - EyeHeight;
            const float dz = head.z - viewer.z;
            lamps.push_back({head, dx * dx + dy * dy + dz * dz, object.id});
        }
    }
    // 광원 상한을 넘었을 때만 남는 대상이 생긴다. 같은 거리에서는 배치 ID가 순서를 고정한다.
    std::sort(lamps.begin(), lamps.end(), [](const RankedLamp& a, const RankedLamp& b) {
        return a.distanceSquared == b.distanceSquared ? a.id < b.id : a.distanceSquared < b.distanceSquared;
    });
    const std::size_t available = static_cast<std::size_t>(std::max(0, slots - 2));
    const std::size_t count = std::min(lamps.size(), available);
    for (std::size_t lamp = 0; lamp < count; ++lamp) {
        SetPointLight(GL_LIGHT0 + static_cast<GLenum>(lamp + 1), lamps[lamp].position,
                      {1.0f, 0.66f, 0.33f}, 0.110f);
    }
    if (scene.exitUnlocked && slots > 1) {
        const auto frame = ExitFrame(scene.layout);
        const Vec3 position{frame.origin.x + frame.outward.x * 1.52f, 1.60f,
                            frame.origin.z + frame.outward.z * 1.52f};
        SetPointLight(GL_LIGHT0 + static_cast<GLenum>(slots - 1), position,
                      {1.0f, 0.91f, 0.68f}, 0.094f);
    }
}

// WorldRenderer의 바닥·벽·소품 패스와 문·등의 세부 패스가 면을 그리기 전에 호출한다.
// CG_09 12~27쪽 및 Prac08 16~23쪽의 주변광·확산광·정반사·발광 항을 각각 넣는다.
// 광원 또는 카메라가 옮겨지면 OpenGL의 정점 조명이 이 값과 단위 법선으로 밝기를 계산한다.
void ApplyMaterial(const Vec3& color, float shininess, float reflectivity, const Vec3& emission)
{
    const GLfloat ambient[]{color.x * 0.84f, color.y * 0.84f, color.z * 0.84f, 1.0f};
    const GLfloat diffuse[]{color.x, color.y, color.z, 1.0f};
    const GLfloat specular[]{reflectivity, reflectivity, reflectivity, 1.0f};
    const GLfloat emissive[]{emission.x, emission.y, emission.z, 1.0f};
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, ambient);
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, diffuse);
    glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, specular);
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emissive);
    glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, shininess);
    glColor3f(color.x, color.y, color.z);
}

// 월드가 가로등 모델의 로컬 변환을 적용한 뒤 호출한다. 금속의 강한 정반사와
// 황금 유리의 발광을 분리해 밝은 헤드와 어두운 기둥을 만든다. 실제 바닥 조명은
// ConfigureSceneLights의 같은 위치 점광이 담당한다.
void DrawLamp(const MeshData& model, unsigned int texture)
{
    if (texture != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    ApplyMaterial({0.31f, 0.35f, 0.40f}, 68.0f, 0.70f);
    DrawLampTriangles(model, false);
    ApplyMaterial({0.97f, 0.68f, 0.32f}, 88.0f, 0.42f, {0.82f, 0.40f, 0.09f});
    DrawLampTriangles(model, true);
    glDisable(GL_TEXTURE_2D);
}

// WorldRenderer가 벽과 아이템을 그린 다음 호출한다. 같은 출구 좌표에 석재 문틀과 문짝을
// 세운다. 잠기면 조명을 끈 무채색 재질로 닫히고, 열리면 복도 뒤로 문짝이 회전한다.
void DrawGate(const SceneView& scene, unsigned int texture)
{
    const GateFrame frame = ExitFrame(scene.layout);
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT | GL_LIGHTING_BIT);
    glPushMatrix();
    glTranslatef(frame.origin.x, frame.origin.y, frame.origin.z);
    glRotatef(frame.yaw, 0.0f, 1.0f, 0.0f);
    if (texture != 0) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    }
    if (!scene.exitUnlocked) {
        glDisable(GL_LIGHTING);
        glDisable(GL_FOG);
    }
    const Vec3 stone = scene.exitUnlocked ? Vec3{0.39f, 0.44f, 0.49f} : Vec3{0.39f, 0.39f, 0.39f};
    const Vec3 trim = scene.exitUnlocked ? Vec3{0.77f, 0.58f, 0.30f} : Vec3{0.71f, 0.71f, 0.71f};
    ApplyMaterial(stone, 24.0f, 0.22f);
    DrawBlock({-GateOuterRadius, 0.004f, -0.67f}, {GateOuterRadius, 0.039f, 0.55f});
    for (const float side : {-1.0f, 1.0f}) {
        const float left = side < 0.0f ? -GateOuterRadius : GateInnerRadius;
        const float right = side < 0.0f ? -GateInnerRadius : GateOuterRadius;
        ApplyMaterial(stone, 25.0f, 0.24f);
        DrawBlock({left, 0.025f, -0.25f}, {right, GateSpring + 0.028f, 0.25f});
        ApplyMaterial(trim, 47.0f, 0.47f);
        DrawBlock({left, 0.16f, -0.281f}, {right, 0.238f, 0.281f});
        DrawBlock({left, 0.54f, -0.282f}, {right, 0.585f, 0.282f});
        DrawBlock({left, 1.93f, -0.281f}, {right, 2.053f, 0.281f});
    }
    DrawGateArch(stone);
    DrawGateLeaf(-1.0f, scene.exitUnlocked);
    if (texture != 0) {
        glEnable(GL_TEXTURE_2D);
    }
    DrawGateLeaf(1.0f, scene.exitUnlocked);
    glPopMatrix();
    glPopAttrib();
}

// WorldRenderer의 최종 3D 패스가 호출한다. 빛 번짐은 실제 점광 이후에 더하며
// 깊이 검사를 켜서 가려지는 부분은 제외하고 끝날 때 블렌딩 상태를 되돌린다(CG_08 17~25쪽).
void DrawLightEffects(const SceneView& scene, const CameraMatrices& camera)
{
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_CURRENT_BIT);
    glDisable(GL_LIGHTING);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_FOG);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    for (const auto& object : scene.layout.objects) {
        if (object.role == ObjectRole::LampObstacle) {
            DrawLampGlow(object, camera);
        }
    }
    if (scene.exitUnlocked) {
        DrawGateSpill(ExitFrame(scene.layout));
    }
    glPopAttrib();
}

}
