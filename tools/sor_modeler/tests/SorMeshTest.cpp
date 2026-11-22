// ① SOR 메시 생성(tools/sor_modeler/SorMesh) 검사 프로그램이다.
// 정점·삼각형 개수, 회전 방향, 면 방향(반시계), 법선, 잘못된 입력 처리, 저장 후 재로딩을 확인한다.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "SorMesh.h"
#include "shared/MeshIo.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace {

using prince::BuildSorMesh;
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
        if (n.x * cx + n.y * (cy - centerY) + n.z * cz <= 0.0) {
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
        if (std::fabs(length - 1.0) > 1e-5) {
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

}  // namespace

int main()
{
#ifdef _WIN32
    // 한국어 결과를 콘솔에 바르게 보이도록 출력 코드 페이지를 UTF-8로 바꾼다.
    SetConsoleOutputCP(CP_UTF8);
#endif
    TestSteps();
    TestCylinder();
    TestDirectionAndShapes();
    TestInvalidInput();
    TestSaveAndLoad();

    std::cout << "\n결과: 통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
