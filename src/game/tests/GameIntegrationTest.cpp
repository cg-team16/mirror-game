#include "game/GameSession.h"
#include "game/MazeGenerator.h"
#include "player/PlayerMotion.h"

#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <iostream>
#include <limits>
#include <numeric>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace {

using namespace prince;
using PassageDistances = std::vector<std::vector<int>>; // 셀 두 개 사이의 최단 통로 수를 담는 표다.

struct Neighbor {
    int row;       // 이 방향의 행 변화량이다.
    int col;       // 이 방향의 열 변화량이다.
    Wall side;     // 출발 셀에서 바라보는 방향이다.
    Wall opposite; // 이웃 셀이 공유하는 반대 방향이다.
};

constexpr Neighbor neighbors[] = {
    {-1,  0, North, South},
    { 0,  1, East,  West},
    { 1,  0, South, North},
    { 0, -1, West,  East},
}; // 벽 마스크와 통로 이동을 대조할 네 방향이다.

int passedCount = 0; // 통과한 검사 수다.
int failedCount = 0; // 실패한 검사 수다.

// passed에 따라 name으로 표시할 검사 결과를 집계한다.
void Report(bool passed, const char* name)
{
    if (passed) {
        ++passedCount;
        std::cout << "[통과] " << name << '\n';
    } else {
        ++failedCount;
        std::cout << "[실패] " << name << '\n';
    }
}

// left와 right의 월드 좌표 세 성분을 비교한다.
bool SamePosition(const Vec3& left, const Vec3& right)
{
    return left.x == right.x && left.y == right.y && left.z == right.z;
}

// left와 right의 모델, 역할, 배치, 충돌 반경을 모두 비교한다.
bool SameObject(const ObjectInstance& left, const ObjectInstance& right)
{
    return left.id == right.id && left.model == right.model && left.role == right.role &&
           SamePosition(left.transform.position, right.transform.position) &&
           left.transform.yawDegrees == right.transform.yawDegrees &&
           left.transform.scale == right.transform.scale && left.solidRadius == right.solidRadius;
}

// 생성 및 고정 미로 테스트가 레이아웃을 받은 직후 호출한다.
// 팀 벽 마스크 계약과 고정 출구를 검증하고, 열린 통로에서 모든 셀 쌍의 최단 거리를 계산한다.
// 모든 셀에 닿지 못하거나 벽 정보가 잘못되면 빈 배열을 반환해 배치·이동 검사에서 사용하지 않게 한다.
PassageDistances CheckTopology(const MazeLayout& layout, int expectedSize)
{
    const auto& grid = layout.grid; // 검사할 미로의 벽 배열이다.
    const int cellCount = expectedSize * expectedSize; // 기대하는 전체 셀 수다.
    const int lastCell = cellCount - 1; // 출구 셀의 행 우선 인덱스다.
    if (grid.rows != expectedSize || grid.cols != expectedSize ||
        grid.walls.size() != static_cast<std::size_t>(cellCount) ||
        layout.entrance.row < 0 || layout.entrance.row >= expectedSize ||
        layout.entrance.col < 0 || layout.entrance.col >= expectedSize ||
        layout.exitCell.row != expectedSize - 1 || layout.exitCell.col != expectedSize - 1 ||
        layout.exitSide != East) {
        return {};
    }

    PassageDistances distances(cellCount, std::vector<int>(cellCount, cellCount)); // 연결되지 않은 셀 쌍은 전체 셀 수로 표시한다.
    for (int index = 0; index < cellCount; ++index) { // 행 우선 순서에서 검사하는 셀 번호다.
        distances[index][index] = 0;
        const int row = index / expectedSize; // 현재 셀의 행이다.
        const int col = index % expectedSize; // 현재 셀의 열이다.
        const auto walls = grid.walls[index]; // 현재 셀의 네 방향 벽 마스크다.
        if (walls > 15) {
            return {};
        }

        for (const Neighbor& direction : neighbors) { // 검사할 이웃 방향이다.
            const int nextRow = row + direction.row; // 이웃 셀의 행이다.
            const int nextCol = col + direction.col; // 이웃 셀의 열이다.
            const bool open = (walls & direction.side) == 0; // 현재 셀에서 통과할 수 있는지 나타낸다.
            if (nextRow < 0 || nextRow >= expectedSize || nextCol < 0 || nextCol >= expectedSize) {
                if (open != (index == lastCell && direction.side == East)) {
                    return {};
                }
                continue;
            }

            const int next = nextRow * expectedSize + nextCol; // 이웃 셀의 배열 인덱스다.
            if (open != ((grid.walls[next] & direction.opposite) == 0)) {
                return {};
            }
            if (open) {
                distances[index][next] = 1;
            }
        }
    }

    // 플로이드-워셜로 중간 셀을 하나씩 추가해 실제 생성기의 BFS와 독립적으로 거리를 구한다.
    for (int via = 0; via < cellCount; ++via) { // 새로 거칠 수 있게 된 셀이다.
        for (int from = 0; from < cellCount; ++from) { // 출발 셀이다.
            for (int to = 0; to < cellCount; ++to) { // 도착 셀이다.
                distances[from][to] = std::min(distances[from][to],
                                               distances[from][via] + distances[via][to]);
            }
        }
    }
    for (const auto& row : distances) { // 같은 출발 셀에서 도달할 수 없는 곳이 있는지 검사한다.
        if (std::find(row.begin(), row.end(), cellCount) != row.end()) {
            return {};
        }
    }
    return distances;
}

// TestGeneration이 통로와 시작점을 확인한 뒤 호출한다. 독립 검사가 계산한 출구 거리와 공통 월드 치수를 사용한다.
// 출구 기준 3칸마다 가로등 하나가 놓이고, 세 수집품이 각 셀 중앙에 놓이며 객체가 겹치지 않는지 확인한다.
bool CheckPlacement(const MazeLayout& layout, const std::vector<int>& distances)
{
    constexpr int lampSpacing = 3; // 요구하는 출구 기준 가로등 배치 간격이다.
    const int entranceIndex = layout.entrance.row * layout.grid.cols + layout.entrance.col;
    std::set<int> lampCells; // 실제 객체와 일대일로 대응해야 할 가로등 셀이다.
    for (int index = 0; index < static_cast<int>(distances.size()); ++index) {
        if (index != entranceIndex && distances[index] > 0 && distances[index] % lampSpacing == 0) {
            lampCells.insert(index);
        }
    }
    if (lampCells.size() < 2 || layout.objects.size() != lampCells.size() + 3) {
        return false;
    }
    std::set<std::uint32_t> ids; // 중복 여부를 확인할 객체 식별자다.
    std::set<ObjectRole> items{ObjectRole::Rose, ObjectRole::Star, ObjectRole::Hat}; // 아직 확인할 수집품이다.
    std::set<int> occupied; // 이미 객체가 배치된 셀이다.
    for (const auto& object : layout.objects) { // 검사할 월드 배치 객체다.
        const auto& position = object.transform.position; // 객체 밑면의 월드 기준 위치다.
        if (!(position.x >= 0.0f && position.x < layout.grid.cols * CellSize &&
              position.z >= 0.0f && position.z < layout.grid.rows * CellSize)) {
            return false;
        }
        const Cell cell{static_cast<int>(position.z / CellSize),
                        static_cast<int>(position.x / CellSize)}; // 위치를 포함하는 셀이다.
        const int index = cell.row * layout.grid.cols + cell.col; // 위치에 해당하는 행 우선 인덱스다.
        const bool isLamp = object.role == ObjectRole::LampObstacle; // 충돌 원이 필요한 장애물 여부다.
        const auto expectedModel = isLamp ? ModelId::LampPost
                                        : object.role == ObjectRole::Rose ? ModelId::Rose
                                        : object.role == ObjectRole::Star ? ModelId::Star : ModelId::Hat;
        // expectedModel은 역할과 SOR 모델 사이의 일치 여부를 검사하는 기준이다.
        const float radius = isLamp ? LampCollisionRadius * object.transform.scale : 0.0f; // 배율을 반영한 반경이다.
        if (index == entranceIndex || distances[index] == 0 ||
            (!isLamp && !SamePosition(position, CellCenter(cell))) ||
            !(object.transform.scale > 0 && std::isfinite(object.transform.scale)) ||
            object.model != expectedModel || object.solidRadius != radius ||
            object.id == 0 || !ids.insert(object.id).second || !occupied.insert(index).second) {
            return false;
        }
        const bool expected = isLamp ? lampCells.erase(index) == 1 : items.erase(object.role) == 1;
        if (!expected) {
            return false;
        }
    }
    return lampCells.empty() && items.empty();
}

// CheckGeneratedLamps에서 가로등의 충돌 원과 셀 경계를 비교한다.
// 옆벽이 있는 통로에는 벽과 나란하게 배치하고, 사거리는 두 중심선이 모두 비어야 한다.
bool CheckLampAnchor(const ObjectInstance& lamp, const Vec3& center, std::uint8_t walls)
{
    constexpr float gap = 0.15f; // 벽 안쪽 면과 가로등 충돌 원 사이에 남겨야 할 거리다.
    constexpr float epsilon = 1e-3f; // 월드 좌표에서 거리 두 개를 비교할 때의 오차 범위다.
    const auto& position = lamp.transform.position; // 가로등 밑면과 충돌 원의 공용 중심이다.
    const float dx = position.x - center.x; // 셀 중앙에서 동쪽으로 떨어진 거리다.
    const float dz = position.z - center.z; // 셀 중앙에서 남쪽으로 떨어진 거리다.
    const float innerHalf = (CellSize - WallThickness) * 0.5f; // 중심에서 벽 안쪽까지의 거리다.
    const float gapX = innerHalf - std::fabs(dx) - lamp.solidRadius; // 동서 중 가까운 경계 쪽의 여유다.
    const float gapZ = innerHalf - std::fabs(dz) - lamp.solidRadius; // 남북 중 가까운 경계 쪽의 여유다.
    if (position.y != center.y || gapX < gap - epsilon || gapZ < gap - epsilon) {
        return false;
    }
    if (walls == 0) {
        return std::fabs(gapX - gap) <= epsilon && std::fabs(gapZ - gap) <= epsilon;
    }
    if (std::fabs(dx) <= epsilon) {
        const Wall nearest = dz < 0.0f ? North : South; // 가로등이 향하는 남북 경계다.
        return std::fabs(gapZ - gap) <= epsilon && (walls & nearest) != 0 &&
               (walls & (East | West)) != (East | West);
    }
    const Wall nearest = dx < 0.0f ? West : East; // 가로등이 향하는 동서 경계다.
    return std::fabs(dz) <= epsilon && std::fabs(gapX - gap) <= epsilon &&
           (walls & nearest) != 0 && (walls & (North | South)) != (North | South);
}

// 가로등 셀의 양방향 통과 검사에서 실제 StepPlayer에 전진 입력을 넣는다.
// 이동량이 줄거나 옆으로 밀리면 기대한 두 셀 중심 사이의 궤적에서 벗어난다.
bool WalksCenterline(const MazeLayout& layout, const Vec3& from, const Vec3& to, Wall side)
{
    constexpr int frames = 72; // 한 셀을 걸어가는 동안 실행할 프레임 수다.
    constexpr float epsilon = 2e-3f; // 프레임별 누적 부동소수점 연산을 허용하는 거리다.
    const PlayerSettings settings; // 게임이 사용하는 기본 속도와 이동 한도다.
    const float dt = CellSize / (settings.walkSpeed * frames); // 한 셀을 정확히 이동하기 위한 프레임 간격이다.
    PlayerPose pose; // 출발 셀 중앙에서 열린 쪽을 바라보는 자세다.
    pose.feet = from;
    pose.yawDegrees = YawFacing(side);
    PlayerInput input; // 마우스·점프 없이 전진 키만 누른 상태다.
    input.forward = true;
    for (int frame = 1; frame <= frames; ++frame) { // 순서대로 비교할 이동 프레임이다.
        pose = StepPlayer(pose, input, dt, layout, false, settings);
        const float progress = static_cast<float>(frame) / frames; // 한 셀 통과 거리 중 이동한 비율이다.
        const float expectedX = from.x + progress * (to.x - from.x); // 벽에 밀리지 않았을 때의 X 좌표다.
        const float expectedZ = from.z + progress * (to.z - from.z); // 장애물에 막히지 않았을 때의 Z 좌표다.
        if (!(std::hypot(pose.feet.x - expectedX, pose.feet.z - expectedZ) <= epsilon)) {
            return false;
        }
    }
    return true;
}

struct LampChecks {
    bool edgeAnchors = true;    // 모든 가로등의 옆벽·사거리 배치 조건을 충족했는지 나타낸다.
    bool centerlines = true;    // 열린 통로를 양쪽에서 걸어도 중심선이 유지됐는지 나타낸다.
    bool sawCrossroads = false; // 사거리의 모서리 배치를 직접 검증했는지 나타낸다.
};

// TestGeneration이 구조와 객체 셀의 유효성을 확인한 뒤 호출한다.
// 가로등의 벽 간격과 열린 변마다 이웃 셀을 오가는 실제 이동을 검사한다.
void CheckGeneratedLamps(const MazeLayout& layout, LampChecks& checks)
{
    for (const auto& object : layout.objects) { // 현재 검사할 월드 객체다.
        if (object.role != ObjectRole::LampObstacle) {
            continue;
        }
        const auto& position = object.transform.position; // 가로등의 공용 월드 좌표다.
        const Cell cell{static_cast<int>(position.z / CellSize),
                        static_cast<int>(position.x / CellSize)}; // 가로등이 놓인 셀이다.
        const Vec3 center = CellCenter(cell); // 해당 셀에서 통로의 중심선이 만나는 위치다.
        const auto walls = layout.grid.walls[cell.row * layout.grid.cols + cell.col]; // 닫힌 경계의 비트다.
        checks.sawCrossroads = checks.sawCrossroads || walls == 0;
        checks.edgeAnchors = CheckLampAnchor(object, center, walls) && checks.edgeAnchors;
        for (const Neighbor& direction : neighbors) { // 현재 셀에서 페어로 검사할 열린 통로 방향이다.
            if ((walls & direction.side) != 0) {
                continue;
            }
            const Vec3 other = CellCenter({cell.row + direction.row, cell.col + direction.col}); // 인접 셀의 중심이다.
            const bool outbound = WalksCenterline(layout, center, other, direction.side); // 현재 셀에서 벗어나는 검사다.
            const bool inbound = WalksCenterline(layout, other, center, direction.opposite); // 현재 셀로 들어오는 검사다.
            checks.centerlines = outbound && inbound && checks.centerlines;
        }
    }
}

// TestGeneration이 셀과 객체의 유효성을 확인한 뒤 호출한다. 생성기가 만든 트리의 유일한 경로에서
// 실제로 방문해야 하는 서로 다른 셀의 수를 구하고, 같은 이격 조건에서 더 많이 탐색할 후보가 있는지 확인한다.
bool CheckItemExploration(const MazeLayout& layout, const PassageDistances& distances, int entrance)
{
    constexpr int targetGap = 6; // 유지해야 할 시작·출구·아이템 간 목표 이격이다.
    const int exit = static_cast<int>(distances.size()) - 1; // 출구의 행 우선 인덱스다.
    std::size_t edges = 0; // 양쪽에서 센 열린 통로 수다.
    std::array<std::bitset<36>, 36> paths; // 각 셀까지 시작점에서 반드시 방문할 셀 집합이다.
    std::vector<int> candidates; // 시작점과 출구, 가로등을 제외한 후보 인덱스다.
    for (int cell = 0; cell <= exit; ++cell) {
        edges += std::count(distances[cell].begin(), distances[cell].end(), 1);
        if (cell != entrance && distances[exit][cell] % 3 != 0) {
            candidates.push_back(cell);
        }
        for (int via = 0; via <= exit; ++via) { // 시작점에서 현재 셀로 갈 때 경유하는 칸인지 검사한다.
            if (distances[entrance][via] + distances[via][cell] == distances[entrance][cell]) {
                paths[cell].set(via);
            }
        }
    }
    if (edges != 2 * static_cast<std::size_t>(exit)) {
        return false; // 연결된 미로에서 통로가 셀보다 하나 적을 때만 유일 경로가 성립한다.
    }

    std::vector<int> selected; // 실제 아이템의 셀 인덱스다.
    for (const auto& object : layout.objects) {
        if (object.role != ObjectRole::LampObstacle) {
            const Vec3& position = object.transform.position; // 셀 인덱스로 바꿀 아이템의 월드 좌표다.
            selected.push_back(static_cast<int>(position.z / CellSize) * layout.grid.cols +
                               static_cast<int>(position.x / CellSize));
        }
    }

    // 선택된 세 위치와 모든 후보를 같은 척도로 비교한다. 경로 셀 수는 순열 대신 집합의 합으로 구한다.
    const auto score = [&](int a, int b, int c) {
        const int gap = std::min({
            distances[a][b], distances[a][c], distances[b][c],
            distances[entrance][a], distances[entrance][b], distances[entrance][c],
            distances[exit][a], distances[exit][b], distances[exit][c],
        }); // 두 아이템 또는 시작·출구에서 아이템까지의 최소 통로 수다.
        const auto cells = paths[a] | paths[b] | paths[c] | paths[exit]; // 수집에 필요한 유일 경로들의 합집합이다.
        return std::tuple{std::min(gap, targetGap), cells.count(), gap};
    };
    const auto actual = score(selected[0], selected[1], selected[2]); // 현재 레이아웃의 탐색 점수다.
    for (std::size_t i = 0; i + 2 < candidates.size(); ++i) {
        for (std::size_t j = i + 1; j + 1 < candidates.size(); ++j) {
            for (std::size_t k = j + 1; k < candidates.size(); ++k) {
                if (score(candidates[i], candidates[j], candidates[k]) > actual) {
                    return false;
                }
            }
        }
    }
    return true;
}

// 테스트 진입점이 처음 호출한다. 기본·연속·최대 시드로 실제 생성기를 두 번 실행해 재현성을 검사한다.
// 완성된 벽의 최단 거리에서 행 우선 첫 최댓값을 찾아 시작점과 비교한 뒤, 객체 배치와 공용 자세를 함께 확인한다.
void TestGeneration()
{
    constexpr int expectedSize = 6; // 일반 실행과 시드 지정 실행에서 생성해야 하는 한 변의 셀 수다.
    bool valid = true; // 반복 검사를 모두 통과했는지 여부다.
    bool exploration = true; // 모든 시드의 아이템 이격과 필수 탐색 범위가 최적인지 나타낸다.
    bool deterministic = true; // 같은 시드의 벽과 배치가 다시 생성되는지 여부다.
    LampChecks lampChecks; // 가장자리 배치, 통과 여부, 사거리 검사 실행 여부를 누적한다.
    std::set<std::vector<std::uint8_t>> wallPatterns; // 서로 다른 벽 배열의 목록이다.
    std::vector<std::uint32_t> seeds(64); // 연속 시드 0부터 63까지 검사할 목록이다.
    std::iota(seeds.begin(), seeds.end(), 0u);
    seeds.push_back(372); // Windows x64 생성기에서 가로등을 사거리 (3, 3)에 놓는 시드다.
    seeds.push_back(std::numeric_limits<std::uint32_t>::max());
    for (const auto seed : seeds) { // 생성기 실행에 사용할 현재 시드다.
        const auto first = GenerateMazeLayout(seed); // 시드를 처음 사용한 레이아웃이다.
        const auto second = GenerateMazeLayout(seed); // 같은 시드를 다시 사용한 레이아웃이다.
        if (!first || !second) {
            valid = false;
            exploration = false;
            deterministic = false;
            std::cout << "  생성 실패 시드: " << seed << '\n';
            continue;
        }
        const auto distances = CheckTopology(*first, expectedSize); // 검증을 마친 셀 사이의 통로 거리다.
        bool layoutMatches = false; // 벽 검사를 통과한 미로의 배치와 시작 자세를 기록한다.
        if (!distances.empty()) {
            const auto& exitDistances = distances.back(); // 출구 셀에서 출발한 거리다.
            const auto farthest = std::max_element(exitDistances.begin(), exitDistances.end());
            const int entranceIndex = first->entrance.row * expectedSize + first->entrance.col;
            layoutMatches = (farthest - exitDistances.begin()) == entranceIndex && CheckPlacement(*first, exitDistances) &&
                            SamePosition(MakeSpawnPose(*first).feet, CellCenter(first->entrance));
            if (layoutMatches && !CheckItemExploration(*first, distances, entranceIndex)) {
                exploration = false;
                std::cout << "  아이템 이격·탐색 범위 검사 실패 시드: " << seed << '\n';
            }
        }
        if (!layoutMatches) {
            valid = false;
            exploration = false;
            std::cout << "  구조·시작점·배치 검사 실패 시드: " << seed << '\n';
        } else {
            CheckGeneratedLamps(*first, lampChecks);
        }
        if (first->grid.rows != second->grid.rows || first->grid.cols != second->grid.cols ||
            first->grid.walls != second->grid.walls ||
            first->entrance.row != second->entrance.row || first->entrance.col != second->entrance.col ||
            first->exitCell.row != second->exitCell.row || first->exitCell.col != second->exitCell.col ||
            first->exitSide != second->exitSide ||
            first->objects.size() != second->objects.size()) {
            deterministic = false;
            continue;
        }
        for (std::size_t object = 0; object < first->objects.size(); ++object) { // 대응해서 비교할 객체 번호다.
            deterministic = deterministic && SameObject(first->objects[object], second->objects[object]);
        }
        wallPatterns.insert(first->grid.walls);
    }
    Report(valid, "66개 시드의 6×6 구조·최원거리 시작점·가로등 간격·수집품 배치");
    Report(exploration, "66개 시드의 아이템 최소 이격 우선 및 필수 탐색 범위 최대화");
    Report(valid && lampChecks.edgeAnchors && lampChecks.sawCrossroads, "가로등의 옆벽·사거리 가장자리 배치와 벽 간격");
    Report(valid && lampChecks.centerlines, "가로등 셀의 열린 방향마다 중앙선 양방향 통과");
    Report(deterministic, "동일 시드의 동일 벽 배열·시작점·출구·객체 배치");
    Report(wallPatterns.size() > 1, "시드 변화에 따른 둘 이상의 벽 배열");
}

// 생성 미로 검사가 끝난 뒤 호출한다. 팀 교환 예시의 3×3 벽, 입출구, 모델과 위치를 고정 미로와 비교한다.
void TestFixture()
{
    const auto layout = MakeFixtureMazeLayout(); // 게임이 실제로 쓰는 고정 레이아웃이다.
    const std::vector<std::uint8_t> expectedWalls{11, 9, 3, 8, 4, 2, 12, 5, 4}; // 문서의 벽 마스크다.
    const std::array<ObjectInstance, 4> expectedObjects{{
        {1, ModelId::Rose,     ObjectRole::Rose,         {{1.5f, 0, 4.5f}, 0, 1}, 0},
        {2, ModelId::Star,     ObjectRole::Star,         {{7.5f, 0, 1.5f}, 0, 1}, 0},
        {3, ModelId::Hat,      ObjectRole::Hat,          {{4.5f, 0, 7.5f}, 0, 1}, 0},
        {4, ModelId::LampPost, ObjectRole::LampObstacle, {{4.5f, 0, 4.5f}, 0, 1}, 0.30f},
    }}; // 문서의 ID, 역할, 위치와 반경이다.

    bool same = !CheckTopology(layout, 3).empty() && layout.entrance.row == 0 && layout.entrance.col == 0 &&
                layout.grid.walls == expectedWalls &&
                layout.objects.size() == expectedObjects.size(); // 정확한 구조와 객체 수가 일치하는지 기록한다.
    for (std::size_t index = 0; same && index < expectedObjects.size(); ++index) { // 비교할 객체 인덱스다.
        same = SameObject(layout.objects[index], expectedObjects[index]);
    }
    Report(same, "공유 고정 미로의 벽과 배치 재현");
}

// 벽 너머의 인접 셀, 수집 반경의 경계, 가로등 및 중복 획득을 확인한다.
void TestPickup()
{
    auto layout = MakeFixtureMazeLayout(); // 셀 경계 근처의 수집 거리를 만들기 위한 레이아웃이다.
    layout.objects[0].transform.position = {2.9f, 0, 4.5f};
    GameSession session(std::move(layout)); // 가까워도 다른 셀은 획득하지 않는지 검사한다.
    const Vec3 neighbor{3.1f, 0, 4.5f}; // 장미와 0.2m 떨어졌지만 옆 셀에 있는 발 위치다.
    const Vec3 tooFar{2.5f, 0, 4.8f}; // 같은 셀 안에서 대각선 거리 0.5m인 위치다.
    const Vec3 near{2.8f, 0, 4.5f}; // 같은 셀에서 수집 반경 안의 위치다.
    const Vec3 lamp{4.5f, 0, 4.5f}; // 가로등 중심의 위치다.
    Report(!session.Advance(neighbor, neighbor) && !session.Advance(tooFar, tooFar) &&
               !session.Advance(lamp, lamp) && session.CollectedCount() == 0,
           "다른 셀·반경 밖·가로등은 수집하지 않음");
    Report(session.Advance(near, near) && !session.Advance(near, near) &&
               session.CollectedCount() == 1 && session.MakeSceneView({}).collectedMask == RoseBit,
           "장미 한 번 획득 후 동일 위치에서 중복되지 않음");

    auto exactLayout = MakeFixtureMazeLayout(); // 부동소수 뺄셈 오차 없이 반경 경계를 만드는 배치다.
    exactLayout.objects[0].transform.position = {0.0f, 0, 4.5f};
    GameSession exactSession(std::move(exactLayout)); // 수집 반경의 경계가 포함되는지 검사한다.
    const Vec3 onRadius{PickupRadius, EyeHeight, 4.5f}; // XZ 거리만 정확히 수집 반경인 위치다.
    Report(exactSession.Advance(onRadius, onRadius) && exactSession.CollectedCount() == 1,
           "수집 반경과 같은 XZ 거리도 포함");
}

// pose에서 yaw 방향으로 전진하며 매 프레임 실제 이동과 게임 상태 판정을 연결한다.
void Walk(GameSession& session, PlayerPose& pose, float yaw, int frames)
{
    pose.yawDegrees = yaw;
    PlayerInput input{}; // 전진 키만 누른 입력이다.
    input.forward = true;
    for (int frame = 0; frame < frames && !session.HasEscaped(); ++frame) { // 60Hz 기준 경과 프레임이다.
        const Vec3 before = pose.feet; // 이번 이동의 출발점이다.
        pose = StepPlayer(pose, input, 1.0f / 60.0f, session.Layout(), session.IsExitUnlocked());
        session.Advance(before, pose.feet);
    }
}

// session에서 현재 수집 개수의 잠금 상태로 출구를 향해 걸으면 막히는지 확인한다.
bool BlockedAtExit(GameSession& session)
{
    PlayerPose pose{{8.4f, 0, 7.5f}}; // 동쪽 출구의 안쪽 출발 자세다.
    Walk(session, pose, -90.0f, 30);
    return std::fabs(pose.feet.x - (9.0f - WallThickness * 0.5f - PlayerRadius)) < 1e-3f &&
           !session.IsExitUnlocked() && !session.HasEscaped() && !session.MakeSceneView(pose).exitUnlocked;
}

// 정상적인 고정 미로 동선의 이동, 잠금, 렌더링 상태, 탈출 성공을 검증한다.
void TestGameplay()
{
    GameSession session(MakeFixtureMazeLayout()); // 게임이 시작할 때 쓰는 고정 세션이다.
    auto pose = MakeSpawnPose(session.Layout()); // 공통 플레이어 모듈이 만든 입구 시작 자세다.
    Report(SamePosition(pose.feet, {1.5f, 0, 1.5f}) && BlockedAtExit(session),
           "입구 시작, 0개 상태에서 실제 출구 충돌");
    Walk(session, pose, 180.0f, 144);
    Report(session.CollectedCount() == 1 && BlockedAtExit(session),
           "이동으로 장미 획득, 1개 상태에서 실제 출구 충돌");
    Walk(session, pose, -90.0f, 144);
    Report(session.CollectedCount() == 2 && BlockedAtExit(session),
           "이동으로 모자 획득, 2개 상태에서 실제 출구 충돌");
    Walk(session, pose, 0.0f, 144);
    const auto scene = session.MakeSceneView(pose); // 실제 화면이 받을 세 아이템 수집 상태다.
    Report(session.CollectedCount() == 3 && session.IsExitUnlocked() && !session.HasEscaped() &&
               scene.collectedMask == AllItems && scene.exitUnlocked &&
               &scene.layout == &session.Layout(),
           "세 번째 아이템에서 맵·수집·출구 상태를 장면에 반영, 탈출은 보류");
    Walk(session, pose, 180.0f, 144);
    Walk(session, pose, -90.0f, 48);
    Report(pose.feet.x > 9.0f && session.HasEscaped() &&
               !session.Advance(pose.feet, {7.5f, 0, 7.5f}) && session.HasEscaped(),
           "열린 출구를 이동으로 통과한 뒤 탈출 상태가 유지됨");
}

// 고정 미로의 실제 이동 검사가 끝나면 테스트 진입점에서 호출한다.
// GameSession의 벽 평면과 수집 상태를 사용해 네 방향의 접근 안내, 통과 판정, 재시작 전환을 차례로 검사한다.
// 수업의 평면 부호 거리(CG_Prac05_OpenGL_Polgyon 12~15쪽)를 축 방향 좌표 예제로 확인한다.
void TestExitBoundaries()
{
    struct Crossing {
        Wall side;     // 출구가 열린 방향이다.
        Cell cell;     // 해당 방향의 출구 셀이다.
        Vec3 inside;   // 출구 셀의 중심선 안쪽이다.
        Vec3 plane;    // 중심선과 출구 경계가 만나는 점이다.
        Vec3 outside;  // 중심선에서 경계를 지난 바깥쪽이다.
        Vec3 nearEdge; // 경계 안쪽 1.6m로 안내 거리에 포함된다.
        Vec3 tooFar;   // 경계 안쪽 1.61m로 안내 거리를 벗어난다.
    };
    const Crossing crossings[] = {
        {North, {0, 1}, {4.5f, 0, 0.1f}, {4.5f, 0, 0.0f}, {4.5f, 0, -0.1f}, {4.5f, 0, 1.6f}, {4.5f, 0, 1.61f}},
        {East,  {1, 2}, {8.9f, 0, 4.5f}, {9.0f, 0, 4.5f}, {9.1f, 0,  4.5f}, {7.4f, 0, 4.5f}, {7.39f, 0, 4.5f}},
        {South, {2, 1}, {4.5f, 0, 8.9f}, {4.5f, 0, 9.0f}, {4.5f, 0,  9.1f}, {4.5f, 0, 7.4f}, {4.5f, 0, 7.39f}},
        {West,  {1, 0}, {0.1f, 0, 4.5f}, {0.0f, 0, 4.5f}, {-0.1f, 0, 4.5f}, {1.6f, 0, 4.5f}, {1.61f, 0, 4.5f}},
    }; // 각 방향의 안내와 통과를 검증할 세계 좌표다.

    bool allSides = true; // 네 방향 경계 검사가 모두 맞는지 기록한다.
    bool allHints = true; // 문이 잠겼을 때만 정해진 범위에서 안내하는지 기록한다.
    bool allResets = true; // 탈출 뒤 초기 상태를 회복하는지 기록한다.
    for (const Crossing& crossing : crossings) { // 이번에 검사할 출구 방향과 좌표다.
        auto layout = MakeFixtureMazeLayout(); // 출구 방향을 교체할 테스트 미로다.
        layout.grid.walls[8] |= East;
        layout.grid.walls[crossing.cell.row * 3 + crossing.cell.col] &= ~crossing.side;
        layout.exitCell = crossing.cell;
        layout.exitSide = crossing.side;
        GameSession session(std::move(layout)); // 접근 안내부터 탈출 및 재시작까지 검사하는 세션이다.

        auto wrongInside = crossing.inside; // 출구 셀 폭 밖인 측면의 안쪽 위치다.
        auto wrongOutside = crossing.outside; // 출구 셀 폭 밖인 측면의 바깥 위치다.
        auto sideEdge = crossing.inside; // 출구 셀의 측면 시작 경계에 놓인 위치다.
        auto oppositeEdge = crossing.inside; // 출구 셀의 측면 끝 경계에 놓인 위치다.
        if (crossing.side == North || crossing.side == South) {
            wrongInside.x = wrongOutside.x = 2.9f;
            sideEdge.x = 3.0f;
            oppositeEdge.x = 6.0f;
        } else {
            wrongInside.z = wrongOutside.z = 2.9f;
            sideEdge.z = 3.0f;
            oppositeEdge.z = 6.0f;
        }

        const bool lockedRange = session.IsNearLockedExit(crossing.inside) &&
                                 session.IsNearLockedExit(crossing.nearEdge) &&
                                 !session.IsNearLockedExit(crossing.tooFar) &&
                                 !session.IsNearLockedExit(crossing.plane) &&
                                 !session.IsNearLockedExit(crossing.outside) &&
                                 !session.IsNearLockedExit(wrongInside) &&
                                 !session.IsNearLockedExit(sideEdge) &&
                                 !session.IsNearLockedExit(oppositeEdge);
        bool partialPickupHint = true; // 수집이 끝나기 전에는 가까이에서 안내가 계속 보여야 한다.
        for (const auto& object : session.Layout().objects) { // 수집 판정을 호출할 각 객체다.
            const Vec3& position = object.transform.position; // 객체에 접근한 발 위치로 사용할 좌표다.
            session.Advance(position, position);
            if (session.CollectedCount() < 3) {
                partialPickupHint = session.IsNearLockedExit(crossing.inside) && partialPickupHint;
            }
        }
        allHints = lockedRange && partialPickupHint && session.CollectedCount() == 3 &&
                   session.IsExitUnlocked() && !session.IsNearLockedExit(crossing.inside) && allHints;

        const bool rejected = !session.Advance(wrongInside, wrongOutside) &&
                              !session.Advance(crossing.outside, crossing.inside) &&
                              !session.Advance(crossing.inside, crossing.plane) &&
                              !session.HasEscaped(); // 잘못된 경계·방향과 경계까지만 닿은 경우를 거절한다.
        const bool accepted = session.Advance(crossing.plane, crossing.outside) &&
                              session.HasEscaped(); // 경계에서 올바르게 바깥으로 움직이면 통과한다.
        allSides = allSides && rejected && accepted;

        const auto beforeReset = session.MakeSceneView({}); // 탈출 직후 화면이 받은 맵과 수집 상태다.
        session.Reset();
        const auto restarted = session.MakeSceneView({}); // 같은 미로의 초기 렌더링 데이터다.
        const bool fresh = session.CollectedCount() == 0 && !session.IsExitUnlocked() && !session.HasEscaped() &&
                           restarted.collectedMask == 0 && !restarted.exitUnlocked &&
                           &restarted.layout == &beforeReset.layout && session.IsNearLockedExit(crossing.inside) &&
                           !session.Advance(crossing.inside, crossing.outside) && !session.HasEscaped();
        const Vec3& rose = session.Layout().objects.front().transform.position; // 재시작 후 다시 얻을 장미의 위치다.
        const bool availableAgain = session.Advance(rose, rose) && session.CollectedCount() == 1 &&
                                    session.MakeSceneView({}).collectedMask == RoseBit;
        allResets = accepted && fresh && availableAgain && allResets;
    }
    Report(allSides, "북·동·남·서 출구의 측면 폭, 안으로 진입, 경계 일치, 바깥 통과");
    Report(allHints, "북·동·남·서 잠금 안내의 안쪽 1.6m와 문 폭 한계, 일부 수집 시 유지, 개방 후 종료");
    Report(allResets, "탈출 후 재시작에서 동일 미로·초기 잠금·수집 마스크 복구 및 다시 수집 가능");
}

}

// 미로 생성부터 공용 이동을 통한 탈출까지 검사하고 결과를 종료 코드로 반환한다.
int main()
{
    TestGeneration();
    TestFixture();
    TestPickup();
    TestGameplay();
    TestExitBoundaries();
    std::cout << "통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
