#include "ModelerView.h"

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX  // MinGW 표준 라이브러리는 이미 정의해 두므로 없을 때만 정의한다.
#define NOMINMAX  // windows.h의 min·max 매크로가 std::min·std::max를 망가뜨리지 않게 한다.
#endif
#include <windows.h>
#include <gl/GL.h>

#include <algorithm>
#include <cmath>

namespace prince {
namespace {

constexpr double Pi = 3.14159265358979323846;
constexpr double GridSpacing = 0.1;  // 두 화면 모두 10 cm 간격으로 바닥 격자를 그린다.

// 프로파일이 차지하는 범위(미터). 2D 화면의 확대 정도와 3D 카메라 거리를 정할 때 쓴다.
struct ProfileBounds {
    float maxRadius = 0.1f;
    float minHeight = 0.0f;
    float maxHeight = 0.1f;
};

ProfileBounds MeasureProfile(const std::vector<ProfilePoint>& profile)
{
    ProfileBounds bounds;
    if (profile.empty()) {
        return bounds;
    }
    bounds.maxRadius = 0.0f;
    bounds.minHeight = profile.front().height;
    bounds.maxHeight = profile.front().height;
    for (const ProfilePoint& point : profile) {
        bounds.maxRadius = std::max(bounds.maxRadius, point.radius);
        bounds.minHeight = std::min(bounds.minHeight, point.height);
        bounds.maxHeight = std::max(bounds.maxHeight, point.height);
    }
    // 점이 한두 개뿐이어도 화면 배율이 무한히 커지지 않도록 최소 크기를 둔다.
    bounds.maxRadius = std::max(bounds.maxRadius, 0.05f);
    bounds.maxHeight = std::max(bounds.maxHeight, bounds.minHeight + 0.05f);
    return bounds;
}

// 3D 화면은 프로파일이 아니라 완성된 메시의 범위에 카메라를 맞춘다. 세운 별처럼 메시가 프로파일과 다른 방향일 수 있다.
ProfileBounds MeasureMeshBounds(const MeshData& mesh)
{
    const MeshExtent extent = MeasureMesh(mesh);
    ProfileBounds bounds;
    bounds.maxRadius = std::max(extent.maxRadius, 0.05f);
    bounds.minHeight = extent.minY;
    bounds.maxHeight = std::max(extent.maxY, extent.minY + 0.05f);
    return bounds;
}

// 창의 한 영역만 지정한 색으로 지운다. 왼쪽과 오른쪽 화면의 배경색을 다르게 칠한다.
void ClearRegion(int x, int y, int width, int height, float red, float green, float blue)
{
    glViewport(x, y, width, height);
    glScissor(x, y, width, height);
    glEnable(GL_SCISSOR_TEST);
    glClearColor(red, green, blue, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}

// ---- 왼쪽: 2D 프로파일 화면 ------------------------------------------------------------

void DrawProfileView(int width, int height, const std::vector<ProfilePoint>& profile, const ProfileBounds& bounds)
{
    // 미터 좌표를 그대로 쓰는 직교 투영이다. 회전축(r = 0)을 가운데 두고 거울상까지 보이게 범위를 잡는다.
    const double margin = 0.1 * (bounds.maxHeight - bounds.minHeight) + 0.05;
    double right = bounds.maxRadius * 1.2 + 0.05;
    double left = -right;
    double bottom = bounds.minHeight - margin;
    double top = bounds.maxHeight + margin;

    // 화면 비율과 내용 비율이 다르면 모자란 쪽 범위를 넓힌다. 그래야 가로 1 m와 세로 1 m가 같은 길이로 보인다.
    // (수업 Prac03: 뷰포트와 glOrtho 범위의 비율을 맞춰 왜곡을 막는 방법)
    const double viewAspect = static_cast<double>(width) / height;
    if (viewAspect > (right - left) / (top - bottom)) {
        const double half = (top - bottom) * viewAspect * 0.5;
        left = -half;
        right = half;
    } else {
        const double middle = (top + bottom) * 0.5;
        const double half = (right - left) / viewAspect * 0.5;
        bottom = middle - half;
        top = middle + half;
    }

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(left, right, bottom, top, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    // 10 cm 격자
    glLineWidth(1.0f);
    glColor3f(0.12f, 0.16f, 0.24f);
    glBegin(GL_LINES);
    for (double x = std::floor(left / GridSpacing) * GridSpacing; x <= right; x += GridSpacing) {
        glVertex2d(x, bottom);
        glVertex2d(x, top);
    }
    for (double y = std::floor(bottom / GridSpacing) * GridSpacing; y <= top; y += GridSpacing) {
        glVertex2d(left, y);
        glVertex2d(right, y);
    }
    glEnd();

    // 바닥(y = 0)과 회전축(Y축, r = 0)
    glLineWidth(2.0f);
    glColor3f(0.60f, 0.77f, 0.88f);
    glBegin(GL_LINES);
    glVertex2d(left, 0.0);
    glVertex2d(right, 0.0);
    glVertex2d(0.0, bottom);
    glVertex2d(0.0, top);
    glEnd();

    if (profile.empty()) {
        return;
    }

    // 회전체의 단면이 어떻게 보일지 알 수 있게 축 반대쪽에 거울상을 점선으로 그린다.
    glEnable(GL_LINE_STIPPLE);
    glLineStipple(2, 0x0F0F);
    glColor3f(0.50f, 0.32f, 0.25f);
    glBegin(GL_LINE_STRIP);
    for (const ProfilePoint& point : profile) {
        glVertex2f(-point.radius, point.height);
    }
    glEnd();
    glDisable(GL_LINE_STIPPLE);

    // 편집하는 프로파일 선과 점
    glLineWidth(2.5f);
    glColor3f(0.96f, 0.55f, 0.38f);
    glBegin(GL_LINE_STRIP);
    for (const ProfilePoint& point : profile) {
        glVertex2f(point.radius, point.height);
    }
    glEnd();
    glPointSize(7.0f);
    glColor3f(1.0f, 0.86f, 0.62f);
    glBegin(GL_POINTS);
    for (const ProfilePoint& point : profile) {
        glVertex2f(point.radius, point.height);
    }
    glEnd();
    glLineWidth(1.0f);
    glPointSize(1.0f);
}

// ---- 오른쪽: 3D 미리보기 ---------------------------------------------------------------

GLuint meshList = 0;
unsigned compiledVersion = 0;
bool listReady = false;

// 메시가 바뀔 때만 디스플레이 리스트로 컴파일하고, 매 프레임에는 glCallList로 다시 그린다.
// (수업 Prac05: 한 번 정의한 객체를 다시 쓰는 Retained mode)
void CompileMeshList(const MeshData& mesh)
{
    if (meshList == 0) {
        meshList = glGenLists(1);
    }
    glNewList(meshList, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (const auto& triangle : mesh.triangles) {
        for (const std::uint32_t index : triangle) {
            const MeshVertex& vertex = mesh.vertices[index];
            glNormal3f(vertex.normal.x, vertex.normal.y, vertex.normal.z);  // 조명 계산에 쓰는 정점 법선
            glVertex3f(vertex.position.x, vertex.position.y, vertex.position.z);
        }
    }
    glEnd();
    glEndList();
}

// gluPerspective와 같은 대칭 절두체를 glFrustum으로 만든다. 저장소는 GLU를 링크하지 않는다.
// (07강: 시야각과 종횡비로 정하는 원근 투영 절두체)
void SetPerspective(double fovYDegrees, double aspect, double zNear, double zFar)
{
    const double top = zNear * std::tan(fovYDegrees * Pi / 360.0);
    const double right = top * aspect;
    glFrustum(-right, right, -top, top, zNear, zFar);
}

// 09강의 국소 조명 모델: 주변광 Ka·Ia + 난반사 Kd·Id·(N·L) + 정반사 Ks·Is·(R·V)^n
void SetupLighting()
{
    // w = 0이면 위치가 아니라 방향인 방향광(태양처럼 먼 빛)이다.
    // 모델뷰가 단위 행렬일 때 지정하므로 빛은 카메라 기준 왼쪽 위 앞에서 온다.
    const GLfloat direction[] = {-0.45f, 0.75f, 0.50f, 0.0f};
    const GLfloat ambient[] = {0.22f, 0.22f, 0.26f, 1.0f};
    const GLfloat diffuse[] = {0.92f, 0.90f, 0.84f, 1.0f};
    const GLfloat specular[] = {0.55f, 0.55f, 0.55f, 1.0f};
    glLightfv(GL_LIGHT0, GL_POSITION, direction);
    glLightfv(GL_LIGHT0, GL_AMBIENT, ambient);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, diffuse);
    glLightfv(GL_LIGHT0, GL_SPECULAR, specular);
    glEnable(GL_LIGHT0);

    // 미리보기용 점토색 재질이다. 게임 안의 색과 질감은 ②가 정한다.
    const GLfloat surface[] = {0.86f, 0.62f, 0.42f, 1.0f};
    const GLfloat shine[] = {0.35f, 0.35f, 0.35f, 1.0f};
    glMaterialfv(GL_FRONT, GL_AMBIENT_AND_DIFFUSE, surface);
    glMaterialfv(GL_FRONT, GL_SPECULAR, shine);
    glMaterialf(GL_FRONT, GL_SHININESS, 32.0f);
}

// y = 0 바닥에 격자를 그린다. 모델의 원점(바닥 중심)이 바닥에 닿는지 확인하는 기준선이다.
void DrawFloorGrid(double halfSize)
{
    glColor3f(0.20f, 0.25f, 0.34f);
    glBegin(GL_LINES);
    for (double t = -halfSize; t <= halfSize + 1e-9; t += GridSpacing) {
        glVertex3d(t, 0.0, -halfSize);
        glVertex3d(t, 0.0, halfSize);
        glVertex3d(-halfSize, 0.0, t);
        glVertex3d(halfSize, 0.0, t);
    }
    glEnd();
}

void DrawMeshPreview(int width, int height, const ModelerViewState& state, const ProfileBounds& bounds)
{
    // 모델을 감싸는 구가 시야에 들어오도록 카메라 거리를 정한다. 가로등처럼 큰 모델도 꽉 차게 보인다.
    constexpr double FovY = 35.0;
    const double aspect = static_cast<double>(width) / height;
    const double halfHeight = (bounds.maxHeight - bounds.minHeight) * 0.5;
    const double radius = std::sqrt(halfHeight * halfHeight + static_cast<double>(bounds.maxRadius) * bounds.maxRadius);
    double distance = radius / std::sin(FovY * Pi / 360.0) * 1.05;
    if (aspect < 1.0) {
        distance /= aspect;  // 화면이 세로로 길면 가로 시야가 좁으므로 더 물러선다.
    }
    const double centerHeight = (bounds.minHeight + bounds.maxHeight) * 0.5;

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    SetPerspective(FovY, aspect, distance * 0.05, distance * 4.0);

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    SetupLighting();
    // OpenGL은 나중에 호출한 변환이 정점에 먼저 적용된다(CTM = CTM · M, 수업 Prac06).
    // 정점 기준 순서: 중간 높이를 원점으로 내림 → Y축으로 돌려 봄(Model) → 20도 내려다봄 → 카메라 앞으로 밀어냄(View)
    glTranslatef(0.0f, 0.0f, static_cast<GLfloat>(-distance));
    glRotatef(20.0f, 1.0f, 0.0f, 0.0f);
    glRotatef(state.yawDegrees, 0.0f, 1.0f, 0.0f);
    glTranslatef(0.0f, static_cast<GLfloat>(-centerHeight), 0.0f);

    glEnable(GL_DEPTH_TEST);  // 08강 Z-buffer: 가까운 면만 남긴다.

    // 바닥 격자와 회전축은 조명 없이 선으로 그린다.
    glDisable(GL_LIGHTING);
    glLineWidth(1.0f);
    DrawFloorGrid(std::ceil(bounds.maxRadius * 1.6 / GridSpacing) * GridSpacing);
    glColor3f(0.60f, 0.77f, 0.88f);
    glBegin(GL_LINES);
    glVertex3d(0.0, bounds.minHeight - 0.05, 0.0);
    glVertex3d(0.0, bounds.maxHeight + 0.15, 0.0);
    glEnd();

    // 메시 면: 반시계 방향이 앞면이고 뒷면은 그리지 않는다(08강 Back-face culling).
    // 면의 방향이 잘못 만들어졌다면 이 단계에서 면이 사라져 보이므로 SorMesh의 순서를 눈으로 확인할 수 있다.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
    glEnable(GL_LIGHTING);
    glShadeModel(GL_SMOOTH);  // 정점 법선으로 계산한 밝기를 면 안에서 보간한다(Gouraud 셰이딩).
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);  // 위에 겹쳐 그릴 경계선이 면에 묻히지 않도록 면을 살짝 뒤로 민다.
    glCallList(meshList);
    glDisable(GL_POLYGON_OFFSET_FILL);

    // 삼각형 경계선: 회전 간격(분할 수)에 따라 메시가 어떻게 달라지는지 보여 준다.
    if (state.showWireframe) {
        glDisable(GL_LIGHTING);
        glColor3f(0.27f, 0.16f, 0.10f);
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glCallList(meshList);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }

    // 다른 화면 그리기에 영향을 주지 않도록 켠 기능을 끈다.
    glDisable(GL_LIGHTING);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
}

}  // namespace

void DrawModelerView(int width, int height, const ModelerViewState& state)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    const int profileWidth = width * 2 / 5;
    const int previewWidth = width - profileWidth;
    const ProfileBounds bounds = state.profile != nullptr ? MeasureProfile(*state.profile) : ProfileBounds{};

    ClearRegion(0, 0, profileWidth, height, 0.06f, 0.09f, 0.15f);
    ClearRegion(profileWidth, 0, previewWidth, height, 0.03f, 0.04f, 0.08f);

    if (state.profile != nullptr) {
        glViewport(0, 0, profileWidth, height);
        DrawProfileView(profileWidth, height, *state.profile, bounds);
    }

    if (state.mesh != nullptr && !state.mesh->triangles.empty()) {
        if (!listReady || compiledVersion != state.meshVersion) {
            CompileMeshList(*state.mesh);
            compiledVersion = state.meshVersion;
            listReady = true;
        }
        glViewport(profileWidth, 0, previewWidth, height);
        DrawMeshPreview(previewWidth, height, state, MeasureMeshBounds(*state.mesh));
    }

    // 다음 그리기 코드가 창 전체를 쓰도록 뷰포트를 되돌린다.
    glViewport(0, 0, width, height);
}

}
