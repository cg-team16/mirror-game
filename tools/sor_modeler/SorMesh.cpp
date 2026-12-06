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

// 한 정점의 반경 배율과 높이 증가다. 기본 회전체는 배율 1, 증가 0이다.
struct RingShape {
    double radiusScale = 1.0;
    double lift = 0.0;
};

RingShape ShapeAt(const SorOptions& options, std::uint32_t slice, double theta, const ProfilePoint& point)
{
    RingShape shape;
    if (options.starPoints > 0) {
        // 별 단면 모드: 홀수 번째 분할은 안쪽 꼭짓점이라 반경을 줄인다.
        shape.radiusScale = slice % 2 == 1 ? options.starInnerRatio : 1.0;
        return shape;
    }
    for (const RingWave& wave : options.waves) {
        if (point.height < wave.fromHeight || point.height > wave.toHeight || point.radius <= wave.minRadius) {
            continue;
        }
        // 볼록한 곳 가운데 방향은 angle이 2π / count의 정수배일 때다. 가장 가까운 가운데 방향과의 차이 Δ를 구한다.
        const double turn = wave.phaseDegrees + wave.twistDegreesPerMeter * (point.height - wave.fromHeight);
        const double angle = theta + turn * Pi / 180.0;
        const double period = 2.0 * Pi / wave.count;
        const double offset = angle - period * std::round(angle / period);
        const double x = std::fabs(offset) / (0.5 * period * wave.lobeWidth);  // 볼록한 곳 가운데 0, 가장자리 1
        double w = 0.0;
        if (x < 1.0) {
            if (wave.pointedLobe) {
                w = std::pow(1.0 - x, static_cast<double>(wave.sharpness));  // 잎: 끝이 뾰족하고 밑동이 좁다.
            } else {
                const double c = std::cos(0.5 * Pi * x);
                w = std::pow(c * c, static_cast<double>(wave.sharpness));     // 둥근 물결: 사이에서 매끄럽게 0
            }
        }
        // 반경은 축이 아니라 minRadius(줄기 표면)를 기준으로 줄인다. r' = minRadius + (r − minRadius) × (1 − depth × (1 − w))
        // 숨기는 방향의 가시·잎이 줄기 표면에 붙어 남으므로 줄기에 고리 모양 홈이 파이지 않는다. minRadius가 0이면
        // 축 기준(r' = r × (1 − depth × (1 − w)))과 같다.
        const double current = point.radius * shape.radiusScale;
        const double excess = std::max(0.0, current - wave.minRadius);
        const double shaped = current - excess + excess * (1.0 - wave.radiusDepth * (1.0 - w));
        shape.radiusScale = shaped / point.radius;
        if (wave.lift != 0.0f) {
            // 안쪽(minRadius)에서는 0, liftRadius에서 1이 되도록 제곱으로 부드럽게 늘린다. 챙 끝일수록 많이 말린다.
            const double ramp = std::clamp((point.radius - wave.minRadius) / (wave.liftRadius - wave.minRadius), 0.0f, 1.0f);
            shape.lift += wave.lift * w * ramp * ramp;
        }
        if (wave.tiltDegrees != 0.0f || wave.fold != 0.0f) {
            const double radius = point.radius * shape.radiusScale;
            const double along = radius * std::cos(offset);  // 날개 가운데 선을 따라 줄기에서 떨어진 거리
            // 줄기 표면 바깥으로 나온 만큼만 옆 거리로 본다. 줄기에 붙은 부분은 접지 않아 고리가 물결치지 않는다.
            const double side = std::max(0.0, radius - wave.minRadius) * std::sin(offset);
            // 줄기 쪽(minRadius 안쪽)은 기울이지 않아 잎 밑동이 줄기 아래로 처지지 않게 한다.
            const double reach = std::max(0.0, along - wave.minRadius);
            shape.lift += reach * std::tan(wave.tiltDegrees * Pi / 180.0) + wave.fold * std::fabs(side);
        }
    }
    return shape;
}

Ring AddRing(MeshData& mesh, const ProfilePoint& point, double stepDegrees, std::uint32_t slices,
             const SorOptions& options)
{
    Ring ring;
    ring.onAxis = point.radius == 0.0f;
    ring.first = static_cast<std::uint32_t>(mesh.vertices.size());
    const std::uint32_t count = ring.onAxis ? 1u : slices;
    for (std::uint32_t slice = 0; slice < count; ++slice) {
        const double theta = static_cast<double>(slice) * stepDegrees * Pi / 180.0;
        const RingShape shape = ShapeAt(options, slice, theta, point);
        const double radius = point.radius * shape.radiusScale;
        // 규격의 Y축 회전: (r, y, 0)을 θ만큼 돌리면 (r cosθ, y, −r sinθ)
        // 수업의 Y축 회전 행렬 x' = x cosθ + z sinθ, z' = −x sinθ + z cosθ에 z = 0을 넣은 것과 같다.
        MeshVertex vertex;
        vertex.position = {static_cast<float>(radius * std::cos(theta)), static_cast<float>(point.height + shape.lift),
                           static_cast<float>(-radius * std::sin(theta))};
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

// ---- 선택: 세우기 ---------------------------------------------------------------------

// X축 90도 회전 (x, y, z) → (x, −z, y) 다음에 Z축 90도 회전 (x, y, z) → (−y, x, z)를 적용하면
// 두 행렬의 곱은 (x, y, z) → (z, x, y)가 된다(수업 04강: 회전 행렬의 합성). 길이와 방향(반시계)이 보존되는
// 회전이므로 법선도 같은 식으로 돌리면 단위 길이가 유지된다.
// 원래 메시의 0도 방향(+X) 꼭짓점이 위(+Y)를 향하고, 원래 두께 방향(Y)이 앞뒤(Z)가 된다.
void StandUpright(MeshData& mesh)
{
    for (MeshVertex& vertex : mesh.vertices) {
        const Vec3 p = vertex.position;
        const Vec3 n = vertex.normal;
        vertex.position = {p.z, p.x, p.y};
        vertex.normal = {n.z, n.x, n.y};
    }
    // 세운 뒤에는 원점이 바닥 접점 중심이 되도록 옮긴다(동차 좌표의 이동 변환).
    const MeshExtent extent = MeasureMesh(mesh);
    for (MeshVertex& vertex : mesh.vertices) {
        vertex.position.x -= extent.centerX;
        vertex.position.y -= extent.minY;
        vertex.position.z -= extent.centerZ;
    }
}

}  // namespace

MeshExtent MeasureMesh(const MeshData& mesh)
{
    MeshExtent extent;
    if (mesh.vertices.empty()) {
        return extent;
    }
    Vec3 low = mesh.vertices.front().position;
    Vec3 high = low;
    double maxRadius = 0.0;
    for (const MeshVertex& vertex : mesh.vertices) {
        const Vec3& p = vertex.position;
        low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
        high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        maxRadius = std::max(maxRadius, std::sqrt(static_cast<double>(p.x) * p.x + static_cast<double>(p.z) * p.z));
    }
    extent.minY = low.y;
    extent.maxY = high.y;
    extent.maxRadius = static_cast<float>(maxRadius);
    extent.centerX = (low.x + high.x) * 0.5f;
    extent.centerZ = (low.z + high.z) * 0.5f;
    return extent;
}

bool IsValidSorStep(int stepDegrees)
{
    return stepDegrees > 0 && stepDegrees <= 120 && 360 % stepDegrees == 0;
}

bool IsValidSorSegmentCount(int segments)
{
    return segments >= MinSorSegments && segments <= MaxSorSegments;
}

bool ValidateSorOptions(const SorOptions& options, std::string& error)
{
    if (options.starPoints != 0) {
        if (options.starPoints < 3 || options.starPoints > MaxSorSegments / 2) {
            error = "별의 꼭짓점 수는 3~180이어야 한다";
            return false;
        }
        if (!(options.starInnerRatio > 0.0f && options.starInnerRatio <= 1.0f)) {
            error = "별의 안쪽 반경 비율은 0보다 크고 1 이하여야 한다";
            return false;
        }
    }
    for (std::size_t i = 0; i < options.waves.size(); ++i) {
        const RingWave& wave = options.waves[i];
        const bool valid = wave.count >= 1 && wave.sharpness >= 0.1f && wave.lobeWidth > 0.0f
                           && wave.lobeWidth <= 1.0f && wave.radiusDepth >= 0.0f
                           && wave.radiusDepth < 1.0f && wave.fromHeight <= wave.toHeight
                           && std::isfinite(wave.minRadius) && wave.minRadius >= 0.0f
                           && (wave.lift == 0.0f || wave.liftRadius > wave.minRadius)
                           && wave.tiltDegrees >= -80.0f && wave.tiltDegrees <= 80.0f;
        if (!valid) {
            error = "둘레 물결 " + std::to_string(i + 1) + "번이 잘못됐다. 개수 1 이상, 뾰족함 0.1 이상, 볼록한 곳 비율 0 초과 1 이하, "
                    "반경 감소 비율 0 이상 1 미만, 시작 높이 ≤ 끝 높이, 기준 반경은 유한한 0 이상, "
                    "들림 높이를 쓰면 최대 들림 반경 > 기준 반경, 기울기는 −80 ~ 80도여야 한다";
            return false;
        }
    }
    if (!options.waves.empty() && options.starPoints > 0) {
        error = "별 단면 모드와 둘레 물결은 함께 쓸 수 없다";
        return false;
    }
    return true;
}

bool BuildSorMesh(const std::vector<ProfilePoint>& profile, int stepDegrees, MeshData& mesh,
                  std::string& error, const SorOptions& options)
{
    if (!IsValidSorStep(stepDegrees)) {
        error = "회전 간격 " + std::to_string(stepDegrees)
                + "도는 쓸 수 없다. 360의 약수이면서 120도 이하여야 한다(예: 10, 15, 30, 45, 60, 72, 90, 120)";
        return false;
    }
    return BuildSorMeshBySegments(profile, 360 / stepDegrees, mesh, error, options);
}

bool BuildSorMeshBySegments(const std::vector<ProfilePoint>& profile, int segments, MeshData& mesh,
                            std::string& error, const SorOptions& options)
{
    if (!IsValidSorSegmentCount(segments)) {
        error = "분할 수는 3~360이어야 한다";
        return false;
    }
    if (!ValidateSorOptions(options, error)) {
        return false;
    }
    if (options.starPoints > 0 && segments != options.starPoints * 2) {
        error = "별 단면의 분할 수는 꼭짓점 수의 2배여야 한다";
        return false;
    }

    // 1단계: 프로파일 정리
    std::vector<ProfilePoint> points;
    if (!CleanProfile(profile, points, error)) {
        return false;
    }

    // 2단계: 각 점을 돌려 정점 고리를 만든다. 꺾인 모서리 점은 고리를 두 개 만들어
    // 아래 선분과 위 선분이 각자의 정점(과 법선)을 갖게 한다.
    const std::uint32_t slices = static_cast<std::uint32_t>(segments);
    const double stepDegrees = 360.0 / segments;
    MeshData result;
    std::vector<Ring> ringForSegmentBelow(points.size());  // i−1 → i 선분이 위쪽 끝으로 쓰는 고리
    std::vector<Ring> ringForSegmentAbove(points.size());  // i → i+1 선분이 아래쪽 끝으로 쓰는 고리
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Ring ring = AddRing(result, points[i], stepDegrees, slices, options);
        ringForSegmentBelow[i] = ring;
        ringForSegmentAbove[i] =
            IsHardCorner(points, i) ? AddRing(result, points[i], stepDegrees, slices, options) : ring;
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

    // 선택: 별처럼 서 있어야 하는 모델은 메시 자체를 세운다.
    if (options.standUpright) {
        StandUpright(result);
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
