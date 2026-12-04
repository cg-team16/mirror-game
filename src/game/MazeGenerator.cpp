#include "game/MazeGenerator.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <random>
#include <tuple>
#include <vector>

namespace prince {
namespace {

constexpr int GeneratedMazeSize = 6; // 기본 실행과 시드 지정 실행에서 생성하는 미로의 한 변이다.
constexpr int FixtureMazeSize = 3;   // 팀 공용 고정 미로의 한 변이다.
constexpr int LampSpacing = 3;      // 출구부터 최단 통로를 잴 때 가로등 사이의 칸 간격이다.
constexpr int DesiredItemGap = 6;   // 아이템끼리 및 시작·출구에서 확보할 목표 통로 수다.
constexpr float ModelScale = 1.0f;  // SOR 모델 원본의 실물 크기를 적용한다.
constexpr float LampWallGap = 0.15f; // 벽 안쪽 표면과 가로등 충돌 원 사이에 두는 간격이다.
constexpr float LampSolidRadius = LampCollisionRadius * ModelScale; // 배율을 적용한 가로등의 월드 충돌 반경이다.
constexpr float LampEdgeOffset = (CellSize - WallThickness) * 0.5f - LampSolidRadius - LampWallGap;
// LampEdgeOffset은 셀 중심에서 벽을 향해 이동하는 거리다. 열린 통로의 중심선을 지나는 플레이어와
// 가로등의 충돌 원이 겹치지 않도록 공용 치수가 바뀔 때도 두 반경의 합보다 큰지 빌드에서 검증한다.
static_assert(LampEdgeOffset > LampSolidRadius + PlayerRadius, "Keep the passage centerline clear of lamps");
// 미로 생성과 탐색에서 공통으로 사용할 전체 벽 마스크다.
constexpr std::uint8_t AllWalls = North | East | South | West;
// 이웃 벽에서 제거할 비트까지 포함한 한 방향의 이동 정보다.
struct Direction {
    int rowOffset; // 행의 변화량이다.
    int colOffset; // 열의 변화량이다.
    Wall wall;     // 현재 셀의 벽이다.
    Wall opposite; // 이웃 셀의 맞은편 벽이다.
};

// 연결 후보를 만들고 검증할 때 사용하는 북·동·남·서 순서다.
constexpr std::array<Direction, 4> Directions{{
    {-1,  0, North, South},
    { 0,  1, East,  West},
    { 1,  0, South, North},
    { 0, -1, West,  East},
}};

// 통로 생성과 거리 탐색이 유효한 셀을 방문할 때 호출한다.
// grid의 열 수를 적용해 행 우선 벽 배열과 방문 배열에 공통으로 쓰는 인덱스를 반환한다.
std::size_t CellIndex(const MazeGrid& grid, Cell cell)
{
    return static_cast<std::size_t>(cell.row * grid.cols + cell.col);
}

// 시작점과 객체 배치 위치를 지정할 때 거리 배열의 인덱스로부터 행·열을 복원한다.
// 행 우선 배열의 한 행이 grid.cols개라는 데이터 계약을 사용한다.
Cell CellFromIndex(const MazeGrid& grid, std::size_t index)
{
    const auto columns = static_cast<std::size_t>(grid.cols); // 행 우선 배열에서 한 행이 차지하는 칸 수다.
    return {static_cast<int>(index / columns), static_cast<int>(index % columns)};
}

// 깊이·너비 우선 탐색에서 이웃 셀의 배열을 읽기 직전에 호출한다.
// grid의 실제 행·열 범위를 적용해 외부로 열린 출구 너머를 배열에 접근하지 않게 한다.
bool IsInside(const MazeGrid& grid, Cell cell)
{
    return cell.row >= 0 && cell.row < grid.rows && cell.col >= 0 && cell.col < grid.cols;
}

// 통로 생성과 거리 탐색이 다음 경계 방향을 검사할 때 호출한다.
// 팀 데이터의 북·동·남·서 오프셋을 현재 셀에 더해 후보 셀을 반환한다.
Cell Neighbor(Cell cell, const Direction& direction)
{
    return {cell.row + direction.rowOffset, cell.col + direction.colOffset};
}

// 시드 실행과 고정 미로 실행이 벽 배열을 채우기 직전에 호출한다.
// size의 정사각형 배열을 닫힌 벽으로 초기화하고 남동쪽 셀의 동쪽을 출구로 정한다.
MazeLayout MakeBaseLayout(int size)
{
    MazeLayout layout; // 벽 생성과 객체 배치에 사용할 공통 레이아웃이다.
    const auto cellCount = static_cast<std::size_t>(size * size); // 벽 마스크가 필요한 전체 칸 수다.
    layout.grid = {size, size, std::vector<std::uint8_t>(cellCount, AllWalls)};
    layout.entrance = {0, 0};
    layout.exitCell = {size - 1, size - 1};
    layout.exitSide = East;
    return layout;
}

// 일반·고정 미로가 수집품의 셀 3개를 정한 뒤 호출한다.
// 장미·별·모자 순서를 고정하고 CG_04 기하 변환의 이동·회전·배율 중 셀 중앙 이동과 원본 배율을 넘긴다.
// 월드는 이 변환을 SOR 메시를 그리는 데 쓰고, 수집 판정은 같은 밑면 좌표를 읽는다(CG_FinalProject 5~6쪽).
void PlaceItems(MazeLayout& layout, const std::array<Cell, 3>& cells)
{
    layout.objects = {
        {1, ModelId::Rose, ObjectRole::Rose, {CellCenter(cells[0]), 0.0f, ModelScale}, 0.0f},
        {2, ModelId::Star, ObjectRole::Star, {CellCenter(cells[1]), 0.0f, ModelScale}, 0.0f},
        {3, ModelId::Hat,  ObjectRole::Hat,  {CellCenter(cells[2]), 0.0f, ModelScale}, 0.0f},
    };
}

// GenerateMazeLayout이 가로등을 놓을 셀을 정한 뒤 호출한다. 셀의 벽 비트와 공용 치수로
// 열린 통로의 옆 벽을 찾고, 셀 중앙에서 XZ 평행이동으로 가로등 밑면의 월드 좌표를 구한다(CG_04 40쪽).
Vec3 LampPosition(const MazeGrid& grid, Cell cell)
{
    const Vec3 center = CellCenter(cell); // XZ 평행이동을 시작하는 셀의 중심 좌표다.
    const auto walls = grid.walls[CellIndex(grid, cell)]; // 현재 셀에서 닫힌 네 경계를 나타내는 비트다.
    const auto openings = AllWalls & ~walls; // 가로등 옆을 지나는 통로가 있는 방향을 나타내는 비트다.
    for (const Direction& direction : Directions) { // 북·동·남·서 순서대로 벽 후보를 확인한다.
        const auto axis = direction.wall | direction.opposite; // 후보 방향과 같은 축인 두 경계다.
        if ((walls & direction.wall) != 0 && (openings & ~axis) != 0) {
            return {center.x + direction.colOffset * LampEdgeOffset, center.y,
                    center.z + direction.rowOffset * LampEdgeOffset};
        }
    }
    // 사방이 열린 교차로는 두 축의 중심선을 비우도록 북서 모서리 안쪽으로 이동한다.
    return {center.x - LampEdgeOffset, center.y, center.z - LampEdgeOffset};
}

// 일반·고정 미로가 가로등 밑면의 월드 좌표를 정하면 수집품 뒤에 SOR 모델 인스턴스를 추가한다.
// 월드는 같은 변환으로 기둥과 광원을 배치하고, 플레이어 이동은 이 밑면과 충돌 반경으로 겹침을 판정한다.
void PlaceLamp(MazeLayout& layout, Vec3 position)
{
    const auto id = static_cast<std::uint32_t>(layout.objects.size() + 1); // 기존 객체 뒤에 부여할 가로등 ID다.
    layout.objects.push_back({id, ModelId::LampPost, ObjectRole::LampObstacle,
                              {position, 0.0f, ModelScale}, LampSolidRadius});
}

// GenerateMazeLayout이 시작점, 가로등, 수집품이 놓일 칸을 고르기 전에 호출한다.
// 주어진 셀에서 열린 통로를 너비 우선 탐색해 각 셀까지 지나야 하는 최소 통로 수를 구한다.
// 미로 가장자리 밖은 건너뛰고 도달할 수 없는 셀은 -1로 남긴다.
std::vector<int> DistancesFrom(const MazeGrid& grid, Cell origin)
{
    std::vector<int> distances(grid.walls.size(), -1); // 출발 셀에서 각 셀까지의 통로 수다.
    std::vector<Cell> queue{origin}; // 가까운 셀부터 검사할 BFS 큐다.
    queue.reserve(grid.walls.size());
    distances[CellIndex(grid, origin)] = 0;

    for (std::size_t head = 0; head < queue.size(); ++head) { // 이번에 처리할 큐 위치다.
        const Cell cell = queue[head];                   // 최단 거리가 확정된 현재 셀이다.
        const std::size_t index = CellIndex(grid, cell);  // 현재 셀의 거리·벽 배열 인덱스다.
        const std::uint8_t walls = grid.walls[index];     // 통과할 수 없는 방향을 담는 비트다.
        for (const Direction& direction : Directions) {   // 검사할 이웃 방향이다.
            const Cell next = Neighbor(cell, direction); // 현재 방향으로 한 칸 이동한 이웃이다.
            if ((walls & direction.wall) != 0 || !IsInside(grid, next)) {
                continue;
            }

            const std::size_t nextIndex = CellIndex(grid, next); // 이웃 셀의 거리 배열 인덱스다.
            if (distances[nextIndex] >= 0) {
                continue;
            }

            distances[nextIndex] = distances[index] + 1;
            queue.push_back(next);
        }
    }
    return distances;
}

using Distances = std::vector<std::vector<int>>; // 출발 셀과 도착 셀로 조회할 통로 거리 표다.

// SelectItemCells가 셋의 후보 위치를 고르면 호출한다. 행 우선 인덱스로 정렬된 세 위치를
// 방문할 수 있는 6가지 순서를 비교하여, 지름길을 아는 플레이어에게도 필요한 최소 이동량을 구한다.
int ShortestCollectionRoute(const Distances& distances, std::size_t entrance, std::size_t exit,
                            std::array<std::size_t, 3> order)
{
    int shortest = std::numeric_limits<int>::max(); // 지금까지 비교한 방문 순서 중 가장 짧은 거리다.
    do {
        const int length = distances[entrance][order[0]] + distances[order[0]][order[1]] +
                           distances[order[1]][order[2]] + distances[order[2]][exit]; // 현재 순서의 거리다.
        shortest = std::min(shortest, length);
    } while (std::next_permutation(order.begin(), order.end()));
    return shortest;
}

// GenerateMazeLayout이 시작·출구·가로등을 제외한 후보를 확정한 뒤 호출한다.
// 우선 아이템 사이와 시작·출구에서 목표 이격을 확보한다. 그다음 수집 경로가 더 많은 통로를
// 거치는 조합을 선택하고, 동점이면 실제 이격이 더 큰 조합을 고른다.
std::array<std::size_t, 3> SelectItemCells(const Distances& distances,
                                         const std::vector<std::size_t>& candidates,
                                         std::size_t entrance, std::size_t exit)
{
    std::array<std::size_t, 3> selected{}; // 현재까지 평가가 가장 좋은 세 셀의 인덱스다.
    std::tuple<int, int, int> bestScore{-1, -1, -1}; // 목표 이격, 수집 경로 길이, 실제 이격 순이다.
    for (std::size_t i = 0; i + 2 < candidates.size(); ++i) {
        const std::size_t a = candidates[i]; // 조합의 첫 번째 후보 셀 인덱스다.
        for (std::size_t j = i + 1; j + 1 < candidates.size(); ++j) {
            const std::size_t b = candidates[j]; // 조합의 두 번째 후보 셀 인덱스다.
            for (std::size_t k = j + 1; k < candidates.size(); ++k) {
                const std::size_t c = candidates[k]; // 조합의 세 번째 후보 셀 인덱스다.
                const std::array order{a, b, c}; // 행 우선 순서로 담아 순열의 출발점으로 쓴다.
                const int gap = std::min({
                    distances[a][b], distances[a][c], distances[b][c],
                    distances[entrance][a], distances[entrance][b], distances[entrance][c],
                    distances[exit][a], distances[exit][b], distances[exit][c],
                }); // 아이템 사이 또는 시작·출구에서 아이템까지 가장 짧은 거리다.
                const int route = ShortestCollectionRoute(distances, entrance, exit, order); // 방문 순서 중 최단 거리다.
                const std::tuple score{std::min(gap, DesiredItemGap), route, gap}; // 우선순위대로 비교할 점수다.
                if (score > bestScore) {
                    bestScore = score;
                    selected = order;
                }
            }
        }
    }
    return selected;
}

}

// 앱이 기본값이나 --seed로 플레이를 준비하면 호출한다. seed로 같은 순서의 통로와 아이템 배치를 재현한다.
// DFS로 뚫은 통로에서 출구까지 가장 먼 셀을 시작점으로 선택하고, 거리 배열을 기준으로 객체 셀을 배치한다.
// 셀의 열린 방향에 맞춰 가로등을 통로 가장자리로 옮긴 뒤 렌더링과 이동·수집에 공유할 레이아웃을 반환한다(CG_FinalProject 5~6쪽, 20~25쪽).
std::optional<MazeLayout> GenerateMazeLayout(std::uint32_t seed)
{
    MazeLayout layout = MakeBaseLayout(GeneratedMazeSize); // 6×6 벽 배열과 고정 출구를 만든다.
    MazeGrid& grid = layout.grid;                          // 깊이 우선 탐색에서 통로를 연결할 벽 배열이다.
    std::mt19937 random(seed);                             // 벽 선택과 객체 배치에 함께 사용하는 난수 엔진이다.
    std::vector<bool> visited(grid.walls.size());           // 각 셀이 통로에 연결되었는지를 기록한다.
    std::vector<Cell> path{{0, 0}};                         // 미로 생성만 북서쪽에서 시작하는 DFS 스택이다.
    const std::size_t exitIndex = CellIndex(grid, layout.exitCell); // 출구의 벽 배열 인덱스다.
    visited[CellIndex(grid, path.front())] = true;

    while (!path.empty()) {
        const Cell cell = path.back(); // 아직 연결할 방향을 찾는 경로의 끝 셀이다.
        std::array<const Direction*, Directions.size()> candidates{}; // 미방문 셀로 향하는 방향들이다.
        std::size_t count = 0; // 현재 셀에서 고를 수 있는 방향 수다.
        // direction은 현재 검사하는 이웃 방향이다.
        for (const Direction& direction : Directions) {
            const Cell next = Neighbor(cell, direction); // 이번 방향에서 만나는 셀이다.
            if (IsInside(grid, next) && !visited[CellIndex(grid, next)]) {
                candidates[count++] = &direction;
            }
        }

        if (count == 0) {
            path.pop_back();
            continue;
        }

        // choose는 실제 후보가 들어 있는 구간에서 방향 하나를 고른다.
        std::uniform_int_distribution<std::size_t> choose(0, count - 1);
        const Direction& chosen = *candidates[choose(random)]; // 이번에 통로를 열 방향이다.
        const Cell next = Neighbor(cell, chosen);             // 해당 통로의 연결 대상이다.
        const std::size_t nextIndex = CellIndex(grid, next);  // 연결할 셀의 벽 배열 인덱스다.
        grid.walls[CellIndex(grid, cell)] &= static_cast<std::uint8_t>(~chosen.wall);
        grid.walls[nextIndex] &= static_cast<std::uint8_t>(~chosen.opposite);
        visited[nextIndex] = true;
        path.push_back(next);
    }

    // 외곽의 다른 벽은 유지하고 지정한 출구만 연다.
    grid.walls[exitIndex] &= static_cast<std::uint8_t>(~layout.exitSide);

    const std::vector<int> distances = DistancesFrom(grid, layout.exitCell); // 출구에서 각 셀까지의 거리다.
    if (std::find(distances.begin(), distances.end(), -1) != distances.end()) {
        return std::nullopt;
    }

    // 최댓값이 여러 개면 행 우선 배열에서 처음 나오는 셀을 골라 같은 시드의 시작점을 고정한다.
    const auto farthest = std::max_element(distances.begin(), distances.end());
    const auto entranceIndex = static_cast<std::size_t>(farthest - distances.begin());
    layout.entrance = CellFromIndex(grid, entranceIndex);

    std::vector<std::size_t> itemCandidates; // 수집품을 놓을 수 있는 칸을 행 우선 순서로 보관한다.
    std::vector<Cell> lampCells;            // 기존 간격에 따라 가로등을 놓을 칸이다.
    for (std::size_t index = 0; index < distances.size(); ++index) {
        if (index == entranceIndex || index == exitIndex) {
            continue;
        }

        if (distances[index] % LampSpacing == 0) {
            lampCells.push_back(CellFromIndex(grid, index));
        } else {
            itemCandidates.push_back(index);
        }
    }

    if (itemCandidates.size() < 3) {
        return std::nullopt;
    }

    Distances itemDistances(distances.size()); // 수집품의 이격과 최단 수집 경로를 평가할 BFS 결과다.
    itemDistances[entranceIndex] = DistancesFrom(grid, layout.entrance);
    itemDistances[exitIndex] = distances;
    for (const std::size_t candidate : itemCandidates) { // 거리 표에 추가할 수집품 후보 셀이다.
        itemDistances[candidate] = DistancesFrom(grid, CellFromIndex(grid, candidate));
    }
    auto selected = SelectItemCells(itemDistances, itemCandidates, entranceIndex, exitIndex); // 최종 위치 목록이다.
    // 위치를 확정한 뒤 시드에 따라 장미·별·모자의 배정 순서를 섞는다.
    std::shuffle(selected.begin(), selected.end(), random);
    PlaceItems(layout, {CellFromIndex(grid, selected[0]), CellFromIndex(grid, selected[1]),
                        CellFromIndex(grid, selected[2])});
    for (const Cell lampCell : lampCells) { // 벽 비트에 맞춰 가장자리 위치를 구할 가로등 셀이다.
        PlaceLamp(layout, LampPosition(grid, lampCell));
    }
    return layout;
}

// 앱이 --fixture에서 호출한다. 벽 비트와 배치 좌표는 팀 공용 검증 미로에 의존한다.
// 파일을 읽지 않고 3×3 통로, 시작점·출구, 수집품·가로등을 그대로 구성한다.
MazeLayout MakeFixtureMazeLayout()
{
    MazeLayout layout = MakeBaseLayout(FixtureMazeSize); // 팀 예제의 3×3 크기와 입구·출구를 사용한다.
    layout.grid.walls = {
        11, 9, 3,
         8, 4, 2,
        12, 5, 4,
    };
    PlaceItems(layout, {{{1, 0}, {0, 2}, {2, 1}}});
    PlaceLamp(layout, CellCenter({1, 1}));
    return layout;
}

}
