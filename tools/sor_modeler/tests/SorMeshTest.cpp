// ① SOR 메시 생성(tools/sor_modeler/SorMesh) 검사 프로그램이다.
// 정점·삼각형 개수, 회전 방향, 면 방향(반시계), 법선, 잘못된 입력 처리, 저장 후 재로딩을 확인한다.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "ModelPresets.h"
#include "SorMesh.h"
#include "shared/MeshIo.h"

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

using prince::BuildSorMesh;
using prince::BuildSorMeshBySegments;
using prince::MeshData;
using prince::ProfilePoint;

int failedCount = 0;
int passedCount = 0;

void Report(bool passed, const std::string& name, const std::string& detail = {})
{
    if (passed) {
        ++passedCount;
        std::cout << "[통과] " << name << '\n';
    } else {
        ++failedCount;
        std::cout << "[실패] " << name << '\n';
    }
    if (!detail.empty()) {
        std::cout << "        " << detail << '\n';
    }
}

struct Vector3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Vector3d FaceNormal(const MeshData& mesh, const std::array<std::uint32_t, 3>& t)
{
    const auto& p0 = mesh.vertices[t[0]].position;
    const auto& p1 = mesh.vertices[t[1]].position;
    const auto& p2 = mesh.vertices[t[2]].position;
    const double ux = static_cast<double>(p1.x) - p0.x;
    const double uy = static_cast<double>(p1.y) - p0.y;
    const double uz = static_cast<double>(p1.z) - p0.z;
    const double vx = static_cast<double>(p2.x) - p0.x;
    const double vy = static_cast<double>(p2.y) - p0.y;
    const double vz = static_cast<double>(p2.z) - p0.z;
    return {uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx};
}

// 볼록한 닫힌 물체라면, 모든 삼각형의 면 법선이 물체 중심에서 삼각형 쪽으로 향해야 한다.
// 즉 반시계 방향(바깥에서 볼 때)으로 저장됐는지 확인한다.
bool AllFacesPointOutward(const MeshData& mesh, double centerY)
{
    for (const auto& t : mesh.triangles) {
        const Vector3d n = FaceNormal(mesh, t);
        double cx = 0.0;
        double cy = 0.0;
        double cz = 0.0;
        for (const std::uint32_t i : t) {
            cx += mesh.vertices[i].position.x / 3.0;
            cy += mesh.vertices[i].position.y / 3.0;
            cz += mesh.vertices[i].position.z / 3.0;
        }
        if (!(n.x * cx + n.y * (cy - centerY) + n.z * cz > 0.0)) {
            return false;
        }
    }
    return true;
}

bool AllNormalsUnit(const MeshData& mesh)
{
    for (const auto& v : mesh.vertices) {
        const double length = std::sqrt(static_cast<double>(v.normal.x) * v.normal.x
                                         + static_cast<double>(v.normal.y) * v.normal.y
                                         + static_cast<double>(v.normal.z) * v.normal.z);
        if (!(std::fabs(length - 1.0) <= 1e-5)) {
            return false;
        }
    }
    return true;
}

std::string Counts(const MeshData& mesh)
{
    return "정점 " + std::to_string(mesh.vertices.size()) + "개, 삼각형 " + std::to_string(mesh.triangles.size())
           + "개";
}

// 반경 0.3 m, 높이 1 m인 닫힌 원기둥: 바닥 중심 → 바닥 가장자리 → 윗면 가장자리 → 윗면 중심
const std::vector<ProfilePoint> Cylinder = {{0.0f, 0.0f}, {0.3f, 0.0f}, {0.3f, 1.0f}, {0.0f, 1.0f}};

void TestSteps()
{
    const bool valid = prince::IsValidSorStep(30) && prince::IsValidSorStep(72) && prince::IsValidSorStep(120)
                       && prince::IsValidSorStep(10);
    const bool invalid = !prince::IsValidSorStep(7) && !prince::IsValidSorStep(180) && !prince::IsValidSorStep(0)
                         && !prince::IsValidSorStep(-30) && !prince::IsValidSorStep(360);
    Report(valid && invalid, "회전 간격은 360의 약수이면서 120도 이하만 허용한다 (10·30·72·120 허용, 7·180·0·-30·360 거부)");
}

void TestCylinder()
{
    MeshData mesh;
    std::string error;
    const bool built = BuildSorMesh(Cylinder, 30, mesh, error);
    // 30도 간격 = 12분할. 바닥 중심 1 + 바닥 모서리 고리 2개(뚜껑용·옆면용) 24 + 윗면 모서리 고리 2개 24 + 윗면 중심 1
    // 삼각형: 바닥 부채꼴 12 + 옆면 사각형 12개 × 2 + 윗면 부채꼴 12
    Report(built && mesh.vertices.size() == 50 && mesh.triangles.size() == 48,
           "닫힌 원기둥(30도): 정점 50개, 삼각형 48개", built ? Counts(mesh) : error);

    Report(built && AllNormalsUnit(mesh), "모든 정점 법선의 길이가 1이다");
    Report(built && AllFacesPointOutward(mesh, 0.5), "모든 삼각형이 바깥에서 보아 반시계 방향이다(면 법선이 바깥을 향함)");

    // 정점 1번은 바닥 모서리 고리의 0도, 2번은 30도 정점이다. 규격 (r cosθ, y, −r sinθ)에 따라 30도는 z가 음수다.
    const bool rotation = built && std::fabs(mesh.vertices[1].position.x - 0.3f) < 1e-6f
                          && std::fabs(mesh.vertices[2].position.x - 0.3f * std::cos(3.14159265f / 6.0f)) < 1e-5f
                          && std::fabs(mesh.vertices[2].position.z + 0.3f * std::sin(3.14159265f / 6.0f)) < 1e-5f;
    Report(rotation, "Y축 회전 공식 (r cosθ, y, −r sinθ): 30도 정점이 (0.2598, 0, −0.15)에 있다");

    // 모서리를 나눴기 때문에 뚜껑 정점의 법선은 정확히 위·아래, 옆면 정점의 법선은 수평이어야 한다.
    bool hardEdges = built;
    for (std::size_t i = 0; hardEdges && i < mesh.triangles.size(); ++i) {
        const Vector3d n = FaceNormal(mesh, mesh.triangles[i]);
        const bool capFace = std::fabs(n.x) < 1e-9 && std::fabs(n.z) < 1e-9;
        for (const std::uint32_t index : mesh.triangles[i]) {
            const auto& normal = mesh.vertices[index].normal;
            hardEdges = hardEdges
                        && (capFace ? std::fabs(std::fabs(normal.y) - 1.0f) < 1e-6f : std::fabs(normal.y) < 1e-6f);
        }
    }
    Report(hardEdges, "90도 모서리에서 정점을 나눠 뚜껑 법선은 (0, ±1, 0), 옆면 법선은 수평이다");

    MeshData square;
    const bool builtSquare = BuildSorMesh(Cylinder, 90, square, error);
    Report(builtSquare && square.vertices.size() == 18 && square.triangles.size() == 16,
           "같은 원기둥을 90도(4분할)로 만들면 정점 18개, 삼각형 16개", builtSquare ? Counts(square) : error);
}

bool SameMesh(const MeshData& a, const MeshData& b)
{
    if (a.vertices.size() != b.vertices.size() || a.triangles != b.triangles) {
        return false;
    }
    const auto sameVector = [](const prince::Vec3& lhs, const prince::Vec3& rhs) {
        return lhs.x == rhs.x && lhs.y == rhs.y && lhs.z == rhs.z;
    };
    return std::equal(a.vertices.begin(), a.vertices.end(), b.vertices.begin(),
                      [&](const prince::MeshVertex& lhs, const prince::MeshVertex& rhs) {
        return sameVector(lhs.position, rhs.position) && sameVector(lhs.normal, rhs.normal);
    });
}

void TestSegments()
{
    MeshData mesh;
    std::string error;
    const bool built = BuildSorMeshBySegments(Cylinder, 32, mesh, error);
    constexpr double angle = 3.14159265358979323846 / 16.0;  // 360° / 32 = 11.25°
    const bool correct = built && mesh.vertices.size() == 130 && mesh.triangles.size() == 128
                         && std::fabs(mesh.vertices[2].position.x - 0.3 * std::cos(angle)) < 1e-6
                         && std::fabs(mesh.vertices[2].position.z + 0.3 * std::sin(angle)) < 1e-6
                         && AllFacesPointOutward(mesh, 0.5) && AllNormalsUnit(mesh);
    Report(correct, "32분할 원기둥: 11.25° 회전, 정점 130개, 삼각형 128개, 바깥쪽 단위 법선",
           built ? Counts(mesh) : error);

    const MeshData original = mesh;
    for (const int segments : {2, 361}) {
        error.clear();
        const bool accepted = BuildSorMeshBySegments(Cylinder, segments, mesh, error);
        Report(built && !accepted && !error.empty() && SameMesh(mesh, original),
               std::to_string(segments) + "분할을 거부하고 기존 메시를 유지한다", error);
    }

    prince::SorOptions wave;
    wave.waves.emplace_back();
    error.clear();
    const bool zeroAccepted = BuildSorMeshBySegments(Cylinder, 32, mesh, error, wave);
    Report(built && zeroAccepted && SameMesh(mesh, original), "기준 반경 0인 기본 물결은 메시를 그대로 유지한다", error);

    wave.waves.front().minRadius = -0.1f;
    error.clear();
    const bool negativeAccepted = BuildSorMeshBySegments(Cylinder, 32, mesh, error, wave);
    Report(built && !negativeAccepted && !error.empty() && SameMesh(mesh, original),
           "기준 반경이 음수인 물결을 거부하고 기존 메시를 유지한다", error);
}

void TestDirectionAndShapes()
{
    MeshData reversed;
    std::string error;
    const std::vector<ProfilePoint> topDown(Cylinder.rbegin(), Cylinder.rend());
    const bool built = BuildSorMesh(topDown, 30, reversed, error);
    Report(built && reversed.triangles.size() == 48 && AllFacesPointOutward(reversed, 0.5),
           "프로파일을 위에서 아래로 그려도 면이 바깥을 향한다", built ? Counts(reversed) : error);

    // 반지름 0.3 m인 구: 아래 극(-90도)에서 위 극(+90도)까지 22.5도마다 점 9개. 완만해서 모서리를 나누지 않는다.
    std::vector<ProfilePoint> sphere;
    for (int k = 0; k <= 8; ++k) {
        const double phi = (-90.0 + 22.5 * k) * 3.14159265358979323846 / 180.0;
        sphere.push_back({static_cast<float>(0.3 * std::cos(phi)), static_cast<float>(0.3 + 0.3 * std::sin(phi))});
    }
    sphere.front().radius = 0.0f;
    sphere.back().radius = 0.0f;
    MeshData ball;
    const bool builtBall = BuildSorMesh(sphere, 30, ball, error);
    bool smooth = builtBall && ball.vertices.size() == 2 + 7 * 12 && AllFacesPointOutward(ball, 0.3);
    for (std::size_t i = 0; smooth && i < ball.vertices.size(); ++i) {
        const auto& p = ball.vertices[i].position;
        const auto& n = ball.vertices[i].normal;
        const double dx = p.x;
        const double dy = p.y - 0.3;
        const double dz = p.z;
        const double length = std::sqrt(dx * dx + dy * dy + dz * dz);
        smooth = (n.x * dx + n.y * dy + n.z * dz) / length > 0.97;  // 구의 실제 법선과 거의 같은 방향
    }
    Report(smooth, "구(점 9개): 모서리를 나누지 않고(정점 86개) 법선이 구의 바깥 방향과 거의 같다",
           builtBall ? Counts(ball) : error);

    // 뚜껑 없는 관: 세로 선 하나. 넓이가 0이라 아래 → 위 순서를 기준으로 바깥을 정한다.
    MeshData tube;
    const bool builtTube = BuildSorMesh({{0.2f, 0.0f}, {0.2f, 1.0f}}, 30, tube, error);
    bool outward = builtTube && tube.vertices.size() == 24 && tube.triangles.size() == 24;
    for (std::size_t i = 0; outward && i < tube.vertices.size(); ++i) {
        const auto& p = tube.vertices[i].position;
        const auto& n = tube.vertices[i].normal;
        outward = (n.x * p.x + n.z * p.z) / 0.2 > 0.99;
    }
    Report(outward, "뚜껑 없는 관: 정점 24개, 삼각형 24개, 법선이 바깥(반경 방향)을 향한다",
           builtTube ? Counts(tube) : error);

    MeshData deduplicated;
    const bool builtDup = BuildSorMesh({{0.0f, 0.0f}, {0.0f, 0.0f}, {0.3f, 0.0f}, {0.3f, 1.0f}, {0.3f, 1.0f}, {0.0f, 1.0f}},
                                       30, deduplicated, error);
    Report(builtDup && deduplicated.vertices.size() == 50 && deduplicated.triangles.size() == 48,
           "같은 자리를 두 번 찍은 점은 하나로 합친다", builtDup ? Counts(deduplicated) : error);
}

void ExpectFailure(const std::string& name, const std::vector<ProfilePoint>& profile, int step)
{
    MeshData mesh;
    std::string error;
    BuildSorMesh(Cylinder, 30, mesh, error);  // 먼저 정상 메시를 만들어 둔다.
    const bool built = BuildSorMesh(profile, step, mesh, error);
    const bool kept = mesh.vertices.size() == 50 && mesh.triangles.size() == 48;
    Report(!built && kept && !error.empty(), name,
           built ? "실패해야 하는데 성공했다" : error + (kept ? "" : "  <- 기존 메시가 바뀌었다"));
}

void TestInvalidInput()
{
    ExpectFailure("점이 1개면 거부하고 기존 메시를 유지한다", {{0.3f, 0.0f}}, 30);
    ExpectFailure("음수 반경(축 왼쪽 점)을 거부한다", {{0.0f, 0.0f}, {-0.2f, 0.5f}, {0.0f, 1.0f}}, 30);
    ExpectFailure("nan 좌표를 거부한다", {{0.0f, 0.0f}, {std::nanf(""), 0.5f}, {0.0f, 1.0f}}, 30);
    ExpectFailure("360의 약수가 아닌 간격(7도)을 거부한다", Cylinder, 7);
    ExpectFailure("둘레가 2분할뿐인 간격(180도)을 거부한다", Cylinder, 180);
    ExpectFailure("모든 점이 축 위에 있으면 면이 없으므로 거부한다", {{0.0f, 0.0f}, {0.0f, 1.0f}}, 30);
}

void TestSaveAndLoad()
{
    MeshData mesh;
    std::string error;
    const bool built = BuildSorMesh(Cylinder, 30, mesh, error);
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "the-little-prince-sormesh-test.dat";
    prince::MeshIoError ioError;
    MeshData loaded;
    const bool roundTrip = built && prince::SaveMeshFile(path, mesh, ioError)
                           && prince::LoadMeshFile(path, loaded, ioError);
    std::error_code code;
    std::filesystem::remove(path, code);
    Report(roundTrip && loaded.vertices.size() == mesh.vertices.size() && loaded.triangles == mesh.triangles,
           "생성한 메시를 SOR_MESH 1로 저장하고 공용 로더로 다시 읽는다",
           roundTrip ? Counts(loaded) : (built ? prince::FormatMeshIoError(ioError) : error));
}

// 별 단면 모드: 마름모 단면(가장자리 1곳에서 꺾임)을 꼭짓점 5개, 36도로 돌린다.
const std::vector<ProfilePoint> Diamond = {{0.0f, 0.0f}, {0.3f, 0.05f}, {0.0f, 0.1f}};

void TestStarAndUpright()
{
    prince::SorOptions star;
    star.starPoints = 5;
    star.starInnerRatio = 0.45f;
    MeshData flat;
    std::string error;
    const bool built = BuildSorMesh(Diamond, 36, flat, error, star);
    // 10분할. 아래 축 1 + 가장자리 고리 2개(위·아래 면용) × 10 + 위 축 1 = 22, 삼각형 10 + 10 = 20
    bool radii = built && flat.vertices.size() == 22 && flat.triangles.size() == 20;
    for (std::size_t i = 0; radii && i < flat.vertices.size(); ++i) {
        const auto& p = flat.vertices[i].position;
        const double r = std::sqrt(static_cast<double>(p.x) * p.x + static_cast<double>(p.z) * p.z);
        radii = r < 1e-6 || std::fabs(r - 0.3) < 1e-5 || std::fabs(r - 0.135) < 1e-5;  // 축, 바깥 0.3, 안쪽 0.3 × 0.45
    }
    Report(radii && AllFacesPointOutward(flat, 0.05) && AllNormalsUnit(flat),
           "별 단면(5개, 36도): 정점 22개, 삼각형 20개, 바깥 0.3·안쪽 0.135 반경이 번갈아 나온다",
           built ? Counts(flat) : error);

    MeshData wrongStep;
    Report(!BuildSorMesh(Diamond, 30, wrongStep, error, star), "별 단면 모드에서 간격이 180/꼭짓점 수가 아니면 거부한다", error);

    star.standUpright = true;
    MeshData upright;
    const bool stood = BuildSorMesh(Diamond, 36, upright, error, star);
    const prince::MeshExtent extent = prince::MeasureMesh(upright);
    const double expectedHeight = 0.3 * (1.0 + std::cos(36.0 * 3.14159265358979323846 / 180.0));
    bool topPoint = false;
    for (const auto& v : upright.vertices) {
        topPoint = topPoint || (std::fabs(v.position.x) < 1e-5 && std::fabs(v.position.y - extent.maxY) < 1e-5);
    }
    Report(stood && std::fabs(extent.minY) < 1e-5 && std::fabs(extent.maxY - expectedHeight) < 1e-4
               && std::fabs(extent.centerX) < 1e-5 && std::fabs(extent.centerZ) < 1e-5 && topPoint
               && AllNormalsUnit(upright) && AllFacesPointOutward(upright, expectedHeight - 0.3),
           "세운 별: 바닥 y = 0, 높이 0.3 × (1 + cos 36°), X·Z 중심 0, 꼭짓점 하나가 위를 향한다",
           stood ? Counts(upright) : error);
}

void TestWaves()
{
    // 반경 물결: 0.5 m 위에서만 5개의 볼록한 부분이 생기고, 사이는 0.3 × (1 − 0.3)까지 줄어든다.
    prince::SorOptions petals;
    prince::RingWave petal;
    petal.count = 5;
    petal.fromHeight = 0.5f;
    petal.radiusDepth = 0.3f;
    petals.waves.push_back(petal);
    MeshData mesh;
    std::string error;
    const bool built = BuildSorMesh(Cylinder, 10, mesh, error, petals);
    double lowest = 1.0;
    double highest = 0.0;
    bool bottomRound = built;
    for (const auto& v : mesh.vertices) {
        const double r = std::sqrt(static_cast<double>(v.position.x) * v.position.x
                                   + static_cast<double>(v.position.z) * v.position.z);
        if (v.position.y > 0.5f && r > 1e-6) {
            lowest = std::min(lowest, r);
            highest = std::max(highest, r);
        } else if (r > 1e-6) {
            bottomRound = bottomRound && std::fabs(r - 0.3) < 1e-5;  // 시작 높이 아래는 그대로 둥글다.
        }
    }
    Report(built && bottomRound && std::fabs(highest - 0.3) < 1e-5 && lowest < 0.3 * 0.75 && AllNormalsUnit(mesh),
           "반경 물결: 시작 높이 위에서만 반경이 0.3 × (1 − 0.3)까지 물결치고 아래는 둥글다",
           built ? Counts(mesh) : error);

    // 높이 물결: 넓은 원판(챙)의 양옆(±X)만 바깥으로 갈수록 들어 올린다. 앞뒤(±Z)와 중심은 바닥에 남는다.
    const std::vector<ProfilePoint> disc = {{0.0f, 0.0f}, {0.3f, 0.0f}, {0.3f, 0.02f}, {0.0f, 0.02f}};
    prince::SorOptions brim;
    prince::RingWave curl;
    curl.count = 2;
    curl.minRadius = 0.1f;
    curl.liftRadius = 0.3f;
    curl.lift = 0.05f;
    brim.waves.push_back(curl);
    MeshData curled;
    const bool builtBrim = BuildSorMesh(disc, 10, curled, error, brim);
    bool sidesUp = false;
    bool frontFlat = false;
    for (const auto& v : curled.vertices) {
        sidesUp = sidesUp || (std::fabs(v.position.x - 0.3f) < 1e-5f && std::fabs(v.position.y - 0.05f) < 1e-5f);
        frontFlat = frontFlat || (std::fabs(v.position.z + 0.3f) < 1e-5f && std::fabs(v.position.y) < 1e-5f);
    }
    const prince::MeshExtent extent = prince::MeasureMesh(curled);
    Report(builtBrim && sidesUp && frontFlat && std::fabs(extent.minY) < 1e-6f && AllNormalsUnit(curled),
           "높이 물결: 챙 양옆 끝은 5 cm 올라가고 앞뒤 끝과 바닥은 y = 0에 남는다",
           builtBrim ? Counts(curled) : error);

    // 잎: 줄기 옆 납작한 날개를 볼록한 곳 2개(각 ±45도)의 뾰족한 윤곽으로 남기고 바깥 위로 40도 기울인다.
    // minRadius를 줄기 반경(0.02 m)과 같게 두면 잎 사이 방향의 날개는 줄기 표면까지 줄어 붙는다.
    const std::vector<ProfilePoint> stemWithLeaf = {{0.0f, 0.0f},   {0.02f, 0.0f},   {0.02f, 0.2f},  {0.12f, 0.2f},
                                                    {0.12f, 0.205f}, {0.02f, 0.205f}, {0.02f, 0.4f}, {0.0f, 0.4f}};
    prince::SorOptions leaves;
    prince::RingWave leaf;
    leaf.count = 2;
    leaf.fromHeight = 0.199f;
    leaf.toHeight = 0.206f;
    leaf.minRadius = 0.02f;
    leaf.radiusDepth = 0.97f;
    leaf.sharpness = 0.6f;
    leaf.lobeWidth = 0.5f;
    leaf.pointedLobe = true;
    leaf.tiltDegrees = 40.0f;
    leaves.waves.push_back(leaf);
    MeshData leafy;
    const bool builtLeaf = BuildSorMesh(stemWithLeaf, 5, leafy, error, leaves);
    const double tipHeight = 0.205 + (0.12 - 0.02) * std::tan(40.0 * 3.14159265358979323846 / 180.0);
    bool rightTip = false;
    bool leftTip = false;
    bool sidesHidden = builtLeaf;
    for (const auto& v : leafy.vertices) {
        const auto& p = v.position;
        rightTip = rightTip || (std::fabs(p.x - 0.12f) < 1e-5f && std::fabs(p.y - tipHeight) < 1e-4);
        leftTip = leftTip || (std::fabs(p.x + 0.12f) < 1e-5f && std::fabs(p.y - tipHeight) < 1e-4);
        if (std::fabs(p.x) < 1e-3f && p.y > 0.19f && p.y < 0.3f) {
            // 잎 사이(±Z) 방향: 날개는 r' = 0.02 + (0.12 − 0.02) × 0.03 = 0.023 m까지 줄어 줄기 표면에 붙는다.
            // 축 쪽으로 줄이면 0.12 × 0.03 = 0.0036 m가 되어 줄기에 고리 모양 홈이 파이므로 0.02 m 이상인지도 본다.
            const float side = std::fabs(p.z);
            sidesHidden = sidesHidden && side >= 0.02f - 1e-5f && side <= 0.0231f;
        }
    }
    Report(builtLeaf && rightTip && leftTip && sidesHidden && AllNormalsUnit(leafy),
           "잎 물결: 줄기 양옆(±X) 두 잎의 끝이 40도 기울어 올라가고, 잎 사이 방향은 홈 없이 줄기 표면에 붙는다",
           builtLeaf ? Counts(leafy) : error);

    prince::SorOptions invalid;
    prince::RingWave tooDeep;
    tooDeep.radiusDepth = 1.0f;
    invalid.waves.push_back(tooDeep);
    MeshData rejected;
    Report(!BuildSorMesh(Cylinder, 10, rejected, error, invalid), "반경 깊이가 1 이상인 물결은 거부한다", error);
}

void TestPresets()
{
    const char* expectedNames[] = {"rose.dat", "star.dat", "hat.dat", "lamp.dat"};
    const auto& presets = prince::GetModelPresets();
    Report(presets.size() == 4, "모델 설정은 장미·별·모자·가로등 4개다");
    for (std::size_t i = 0; i < presets.size() && i < 4; ++i) {
        const prince::ModelPreset& preset = presets[i];
        MeshData mesh;
        std::string error;
        const bool built = BuildSorMesh(preset.profile, preset.stepDegrees, mesh, error, preset.options);
        const prince::MeshExtent extent = prince::MeasureMesh(mesh);
        // 규격(docs/data/README.md)의 원점은 y = 0 바닥 접점의 중심이다. 꽃잎 5장처럼 둘레가 고르지 않으면 전체
        // 범위의 가운데는 축에서 조금 벗어나므로, 가장 낮은 점들(바닥 접점)의 X·Z 범위 가운데가 원점인지 본다.
        float lowX = 1e9f, highX = -1e9f, lowZ = 1e9f, highZ = -1e9f;
        for (const auto& v : mesh.vertices) {
            if (v.position.y <= extent.minY + 1e-5f) {
                lowX = std::min(lowX, v.position.x);
                highX = std::max(highX, v.position.x);
                lowZ = std::min(lowZ, v.position.z);
                highZ = std::max(highZ, v.position.z);
            }
        }
        const bool contactCentered = std::fabs(lowX + highX) < 2e-4f && std::fabs(lowZ + highZ) < 2e-4f;
        const bool fits = built && std::string(preset.fileName) == expectedNames[i]
                          && extent.maxRadius <= preset.maxRadius + 1e-4f && extent.maxY <= preset.maxHeight + 1e-4f
                          && std::fabs(extent.minY) < 1e-5f && contactCentered && AllNormalsUnit(mesh);
        char detail[160];
        std::snprintf(detail, sizeof detail, "%s 반경 %.3f / %.2f m, 높이 %.3f / %.2f m", Counts(mesh).c_str(),
                      extent.maxRadius, preset.maxRadius, extent.maxY, preset.maxHeight);
        Report(fits, std::string(expectedNames[i]) + ": 만들어지고, 치수 상한 안이며, 원점이 바닥 접점 중심이다",
               built ? std::string(detail) : error);
    }
}

}  // namespace

int main()
{
#ifdef _WIN32
    // 한국어 결과를 콘솔에 바르게 보이도록 출력 코드 페이지를 UTF-8로 바꾼다.
    SetConsoleOutputCP(CP_UTF8);
#endif
    TestSteps();
    TestCylinder();
    TestSegments();
    TestDirectionAndShapes();
    TestInvalidInput();
    TestSaveAndLoad();
    TestStarAndUpright();
    TestWaves();
    TestPresets();

    std::cout << "\n결과: 통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
