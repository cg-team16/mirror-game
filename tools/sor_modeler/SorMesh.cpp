#include "SorMesh.h"

#include "shared/MeshIo.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>

namespace prince {
namespace {

// ---- 계산 기준 값 -------------------------------------------------------------------

constexpr double Pi = 3.14159265358979323846;
// 반경이 이보다 작으면 회전축 위의 점으로 본다. 마우스 입력에서 생기는 아주 작은 오차를 흡수한다.
constexpr float AxisEpsilon = 1e-6f;
// 이웃한 두 프로파일 점이 이보다 가까우면 같은 점으로 보고 뒤의 점을 버린다.
constexpr double SamePointDistance = 1e-6;
// 프로파일이 이 각도보다 크게 꺾이면 모서리로 보고 그 점의 정점을 둘로 나눈다(hard edge).
// 예: 원기둥의 옆면과 뚜껑이 만나는 90도 모서리는 나누고, 곡선을 이루는 완만한 점은 나누지 않는다.
constexpr double HardEdgeDegrees = 45.0;
// 두 변의 외적 길이(= 삼각형 넓이의 2배)가 이보다 작으면 면적 0 삼각형으로 보고 만들지 않는다.
constexpr double MinCrossLength = 1e-10;

// ---- 작은 벡터 계산 (정밀도를 위해 double 사용) ----------------------------------------

struct Vector3d {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

Vector3d ToDouble(const Vec3& v)
{
    return {v.x, v.y, v.z};
}

Vector3d Subtract(const Vector3d& a, const Vector3d& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

// 수업 Prac05의 N = (V2 - V1) × (V3 - V1)에 쓰는 외적이다.
Vector3d Cross(const Vector3d& u, const Vector3d& v)
{
    return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}

double Length(const Vector3d& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

// 삼각형 (p0, p1, p2)의 면 법선 방향. 길이는 정규화하지 않아 넓이의 2배와 같다.
Vector3d FaceCross(const MeshData& mesh, std::uint32_t i0, std::uint32_t i1, std::uint32_t i2)
{
    const Vector3d p0 = ToDouble(mesh.vertices[i0].position);
    const Vector3d p1 = ToDouble(mesh.vertices[i1].position);
    const Vector3d p2 = ToDouble(mesh.vertices[i2].position);
    return Cross(Subtract(p1, p0), Subtract(p2, p0));
}

// ---- 1단계: 프로파일 정리 ------------------------------------------------------------

// 입력 점을 검사하고, 축 근처 반경을 0으로 맞추고, 겹친 점을 없애고, 방향을 통일한다.
bool CleanProfile(const std::vector<ProfilePoint>& input, std::vector<ProfilePoint>& points,
                  std::string& error)
{
    points.clear();
    for (std::size_t i = 0; i < input.size(); ++i) {
        ProfilePoint point = input[i];
        if (!std::isfinite(point.radius) || !std::isfinite(point.height)) {
            error = "프로파일 점 " + std::to_string(i) + "번에 유한하지 않은 값(nan 또는 inf)이 있다";
            return false;
        }
        if (point.radius < -AxisEpsilon) {
            error = "프로파일 점 " + std::to_string(i)
                    + "번의 반경이 음수다. 점은 회전축(Y축)의 오른쪽(r ≥ 0)에만 둔다";
            return false;
        }
        if (point.radius < AxisEpsilon) {
            point.radius = 0.0f;  // 축에 아주 가까운 점은 축 위의 점으로 본다.
        }
        if (!points.empty()) {
            const double dr = static_cast<double>(point.radius) - points.back().radius;
            const double dy = static_cast<double>(point.height) - points.back().height;
            if (std::sqrt(dr * dr + dy * dy) < SamePointDistance) {
                continue;  // 같은 자리를 두 번 찍은 점은 길이 0 선분을 만들므로 버린다.
            }
        }
        points.push_back(point);
    }
    if (points.size() < 2) {
        error = "서로 다른 프로파일 점이 2개 이상 필요하다";
        return false;
    }

    // 면이 바깥을 향하려면 프로파일이 (r, y) 평면에서 "아래 → 바깥 → 위" 방향이어야 한다.
    // 첫 점과 끝 점을 이어 닫은 다각형의 부호 있는 넓이(신발끈 공식)가 음수면 반대로 그린 것이므로 뒤집는다.
    double twiceArea = 0.0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const ProfilePoint& p = points[i];
        const ProfilePoint& q = points[(i + 1) % points.size()];
        twiceArea += static_cast<double>(p.radius) * q.height - static_cast<double>(q.radius) * p.height;
    }
    // 넓이가 0이면(예: 세로 직선 하나) 방향을 알 수 없으므로 아래에서 위로 그린 것을 기준으로 한다.
    const bool drawnBackward = std::fabs(twiceArea) > 1e-12 ? twiceArea < 0.0
                                                             : points.front().height > points.back().height;
    if (drawnBackward) {
        std::reverse(points.begin(), points.end());
    }
    return true;
}

// 프로파일의 i번 점에서 선이 HardEdgeDegrees보다 크게 꺾이면 true. 양 끝 점은 모서리가 아니다.
bool IsHardCorner(const std::vector<ProfilePoint>& points, std::size_t i)
{
    if (i == 0 || i + 1 >= points.size()) {
        return false;
    }
    const double r1 = static_cast<double>(points[i].radius) - points[i - 1].radius;
    const double y1 = static_cast<double>(points[i].height) - points[i - 1].height;
    const double r2 = static_cast<double>(points[i + 1].radius) - points[i].radius;
    const double y2 = static_cast<double>(points[i + 1].height) - points[i].height;
    // 두 선분 방향의 내적으로 꺾인 각을 구한다: cos(각) = (d1 · d2) / (|d1| |d2|)
    const double cosine = (r1 * r2 + y1 * y2) / (std::sqrt(r1 * r1 + y1 * y1) * std::sqrt(r2 * r2 + y2 * y2));
    const double degrees = std::acos(std::clamp(cosine, -1.0, 1.0)) * 180.0 / Pi;
    return degrees > HardEdgeDegrees;
}

// ---- 2단계: 회전해서 정점 고리 만들기 --------------------------------------------------

// 프로파일 점 하나를 360도 돌려 만든 정점 묶음(고리)이다.
struct Ring {
    bool onAxis = false;       // 축 위의 점은 돌려도 같은 자리라서 정점을 하나만 만든다.
    std::uint32_t first = 0;   // 이 고리의 첫 정점 번호

    // slice번째 분할의 정점 번호. 정점은 고리 안에서 각도 순서로 저장된다(번호 = first + slice).
    std::uint32_t VertexAt(std::uint32_t slice) const { return onAxis ? first : first + slice; }
};

Ring AddRing(MeshData& mesh, const ProfilePoint& point, int stepDegrees, std::uint32_t slices)
{
    Ring ring;
    ring.onAxis = point.radius == 0.0f;
    ring.first = static_cast<std::uint32_t>(mesh.vertices.size());
    const std::uint32_t count = ring.onAxis ? 1u : slices;
    for (std::uint32_t slice = 0; slice < count; ++slice) {
        const double theta = static_cast<double>(slice) * stepDegrees * Pi / 180.0;
        // 규격의 Y축 회전: (r, y, 0)을 θ만큼 돌리면 (r cosθ, y, −r sinθ)
        // 수업의 Y축 회전 행렬 x' = x cosθ + z sinθ, z' = −x sinθ + z cosθ에 z = 0을 넣은 것과 같다.
        MeshVertex vertex;
        vertex.position = {static_cast<float>(point.radius * std::cos(theta)), point.height,
                           static_cast<float>(-point.radius * std::sin(theta))};
        mesh.vertices.push_back(vertex);
    }
    return ring;
}

// ---- 3단계: 이웃한 고리 사이를 삼각형으로 잇기 -------------------------------------------

// 면적이 있는 삼각형만 추가한다. 세 번호는 바깥에서 보아 반시계 방향 순서다.
void AddTriangle(MeshData& mesh, std::uint32_t i0, std::uint32_t i1, std::uint32_t i2)
{
    if (Length(FaceCross(mesh, i0, i1, i2)) >= MinCrossLength) {
        mesh.triangles.push_back({i0, i1, i2});
    }
}

// 아래 고리와 위 고리 사이의 띠를 삼각형으로 채운다.
//   b ---- d     위 고리 (프로파일의 다음 점)
//   |  \   |     a, b: 현재 분할 slice / c, d: 다음 분할 slice + 1
//   a ---- c     아래 고리 (프로파일의 현재 점)
// 바깥에서 보면 각도가 커질수록 오른쪽으로 가므로 a → c → d → b가 반시계 방향이다.
void ConnectRings(MeshData& mesh, const Ring& bottom, const Ring& top, std::uint32_t slices)
{
    if (bottom.onAxis && top.onAxis) {
        return;  // 축을 따라가는 선분은 돌려도 선이므로 면이 생기지 않는다.
    }
    for (std::uint32_t slice = 0; slice < slices; ++slice) {
        const std::uint32_t next = (slice + 1) % slices;  // 마지막 분할은 첫 분할에 이어 둘레를 닫는다.
        const std::uint32_t a = bottom.VertexAt(slice);
        const std::uint32_t c = bottom.VertexAt(next);
        const std::uint32_t b = top.VertexAt(slice);
        const std::uint32_t d = top.VertexAt(next);
        if (!bottom.onAxis) {
            AddTriangle(mesh, a, c, d);  // 아래 고리가 축이면 a == c라서 이 삼각형은 면적이 0이다.
        }
        if (!top.onAxis) {
            AddTriangle(mesh, a, d, b);  // 위 고리가 축이면 b == d라서 이 삼각형은 면적이 0이다.
        }
    }
}

// ---- 4단계: 정점 법선 계산과 정리 ------------------------------------------------------

// 각 정점에 닿은 삼각형들의 외적을 더한 뒤 길이 1로 만든다.
// 외적의 길이가 넓이에 비례하므로 큰 삼각형의 방향이 더 많이 반영된다.
// 삼각형에 쓰이지 않은 정점은 지우고 인덱스를 다시 매긴다.
bool ComputeNormals(MeshData& mesh, std::string& error)
{
    std::vector<Vector3d> sums(mesh.vertices.size());
    for (const auto& triangle : mesh.triangles) {
        const Vector3d n = FaceCross(mesh, triangle[0], triangle[1], triangle[2]);
        for (const std::uint32_t index : triangle) {
            sums[index].x += n.x;
            sums[index].y += n.y;
            sums[index].z += n.z;
        }
    }

    constexpr std::uint32_t Unused = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> newIndex(mesh.vertices.size(), Unused);
    MeshData compact;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        const double length = Length(sums[i]);
        if (length == 0.0) {
            continue;  // 어떤 삼각형에도 쓰이지 않은 정점이다.
        }
        if (length < MinCrossLength) {
            error = "정점 " + std::to_string(i) + "번의 법선 방향을 정할 수 없다. 프로파일 모양을 확인한다";
            return false;
        }
        MeshVertex vertex = mesh.vertices[i];
        vertex.normal = {static_cast<float>(sums[i].x / length), static_cast<float>(sums[i].y / length),
                         static_cast<float>(sums[i].z / length)};
        newIndex[i] = static_cast<std::uint32_t>(compact.vertices.size());
        compact.vertices.push_back(vertex);
    }
    for (const auto& triangle : mesh.triangles) {
        compact.triangles.push_back({newIndex[triangle[0]], newIndex[triangle[1]], newIndex[triangle[2]]});
    }
    mesh = std::move(compact);
    return true;
}

}  // namespace

bool IsValidSorStep(int stepDegrees)
{
    return stepDegrees > 0 && stepDegrees <= 120 && 360 % stepDegrees == 0;
}

bool BuildSorMesh(const std::vector<ProfilePoint>& profile, int stepDegrees, MeshData& mesh,
                  std::string& error)
{
    if (!IsValidSorStep(stepDegrees)) {
        error = "회전 간격 " + std::to_string(stepDegrees)
                + "도는 쓸 수 없다. 360의 약수이면서 120도 이하여야 한다(예: 10, 15, 30, 45, 60, 72, 90, 120)";
        return false;
    }

    // 1단계: 프로파일 정리
    std::vector<ProfilePoint> points;
    if (!CleanProfile(profile, points, error)) {
        return false;
    }

    // 2단계: 각 점을 돌려 정점 고리를 만든다. 꺾인 모서리 점은 고리를 두 개 만들어
    // 아래 선분과 위 선분이 각자의 정점(과 법선)을 갖게 한다.
    const std::uint32_t slices = static_cast<std::uint32_t>(360 / stepDegrees);
    MeshData result;
    std::vector<Ring> ringForSegmentBelow(points.size());  // i−1 → i 선분이 위쪽 끝으로 쓰는 고리
    std::vector<Ring> ringForSegmentAbove(points.size());  // i → i+1 선분이 아래쪽 끝으로 쓰는 고리
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Ring ring = AddRing(result, points[i], stepDegrees, slices);
        ringForSegmentBelow[i] = ring;
        ringForSegmentAbove[i] = IsHardCorner(points, i) ? AddRing(result, points[i], stepDegrees, slices) : ring;
    }

    // 3단계: 프로파일의 선분마다 위아래 고리를 삼각형으로 잇는다.
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        ConnectRings(result, ringForSegmentAbove[i], ringForSegmentBelow[i + 1], slices);
    }
    if (result.triangles.empty()) {
        error = "면을 만들 수 없다. 모든 점이 회전축 위에 있는지 확인한다";
        return false;
    }

    // 4단계: 법선 계산과 쓰지 않는 정점 정리
    if (!ComputeNormals(result, error)) {
        return false;
    }

    // 마지막으로 파일 규격과 같은 규칙으로 검사한다. 통과한 메시만 저장·로딩이 보장된다.
    MeshIoError check;
    if (!ValidateMeshData(result, check)) {
        error = "생성한 메시가 SOR_MESH 규칙을 어긴다: " + FormatMeshIoError(check);
        return false;
    }

    mesh = std::move(result);
    return true;
}

}
