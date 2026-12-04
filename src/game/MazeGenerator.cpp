#include "game/MazeGenerator.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <random>
#include <vector>

namespace prince {
namespace {

constexpr int GeneratedMazeSize = 5; // 기본 실행과 시드 지정 실행에서 생성하는 미로의 한 변이다.
constexpr int FixtureMazeSize = 3;   // 팀 공용 고정 미로의 한 변이다.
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

// grid 안의 cell을 행 우선 벽 배열의 인덱스로 변환한다. 호출 전에 범위를 확인한다.
std::size_t CellIndex(const MazeGrid& grid, Cell cell)
{
    return static_cast<std::size_t>(cell.row * grid.cols + cell.col);
}

// grid의 벽 배열에 있는 index를 행과 열로 변환한다.
Cell CellFromIndex(const MazeGrid& grid, std::size_t index)
{
    const auto columns = static_cast<std::size_t>(grid.cols); // 행 우선 배열에서 한 행이 차지하는 칸 수다.
    return {static_cast<int>(index / columns), static_cast<int>(index % columns)};
}

// cell이 grid 내부인지 확인해 외곽 이웃을 벽 배열에서 조회하지 않게 한다.
bool IsInside(const MazeGrid& grid, Cell cell)
{
    return cell.row >= 0 && cell.row < grid.rows && cell.col >= 0 && cell.col < grid.cols;
}

// cell에서 direction만큼 이동한 이웃을 반환한다.
Cell Neighbor(Cell cell, const Direction& direction)
{
    return {cell.row + direction.rowOffset, cell.col + direction.colOffset};
}

// 한 변이 size칸인 레이아웃에 입구·출구를 정하고 모든 벽을 채운다.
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

// cells에는 장미, 별, 모자, 가로등 순으로 배치할 네 셀을 전달한다.
void PlaceObjects(MazeLayout& layout, const std::array<Cell, 4>& cells)
{
    // 메시 규격에서 정한 실물 크기로 올리고, 가로등에만 배율을 적용한 충돌 반경을 준다.
    constexpr float modelScale = 1.0f;
    layout.objects = {
        {1, ModelId::Rose,     ObjectRole::Rose,         {CellCenter(cells[0]), 0.0f, modelScale}, 0.0f},
        {2, ModelId::Star,     ObjectRole::Star,         {CellCenter(cells[1]), 0.0f, modelScale}, 0.0f},
        {3, ModelId::Hat,      ObjectRole::Hat,          {CellCenter(cells[2]), 0.0f, modelScale}, 0.0f},
        {4, ModelId::LampPost, ObjectRole::LampObstacle, {CellCenter(cells[3]), 0.0f, modelScale},
         LampCollisionRadius * modelScale},
    };
}

// layout의 입구부터 BFS를 수행해 requiredCells와 출구까지 길이 이어지는지 검증한다.
bool HasReachableGoals(const MazeLayout& layout, const std::array<Cell, 4>& requiredCells)
{
    // 중앙의 가로등과 가장 가까운 벽 안쪽 사이가 플레이어 지름보다 넓어야 한다.
    const float lampClearance = (CellSize - WallThickness) * 0.5f - layout.objects.back().solidRadius;
    if (lampClearance < 2.0f * PlayerRadius) {
        return false;
    }

    const MazeGrid& grid = layout.grid;             // 출구와 아이템까지의 길을 검사할 벽 배열이다.
    std::vector<bool> reached(grid.walls.size());    // 입구에서 접근한 셀을 표시한다.
    std::vector<Cell> queue{layout.entrance};        // 각 셀을 한 번씩만 줄에 넣는다.
    queue.reserve(grid.walls.size());
    reached[CellIndex(grid, layout.entrance)] = true;

    // head는 큐에서 검사할 다음 셀의 인덱스다.
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const Cell cell = queue[head]; // 이웃 연결을 검사할 셀이다.
        const std::uint8_t walls = grid.walls[CellIndex(grid, cell)]; // 이 셀에 남은 벽이다.
        // direction은 현재 검사하는 출입 방향이다.
        for (const Direction& direction : Directions) {
            const Cell next = Neighbor(cell, direction); // 열린 통로의 목적지 후보다.
            if ((walls & direction.wall) != 0 || !IsInside(grid, next)) {
                continue;
            }

            const std::size_t nextIndex = CellIndex(grid, next); // 실제로 통과할 수 있는 이웃의 인덱스다.
            if (reached[nextIndex]) {
                continue;
            }

            reached[nextIndex] = true;
            queue.push_back(next);
        }
    }

    return reached[CellIndex(grid, layout.exitCell)] &&
           std::all_of(requiredCells.begin(), requiredCells.end(), [&](Cell cell) {
               // cell은 입구에서 도달해야 하는 객체의 셀이다.
               return reached[CellIndex(grid, cell)];
           });
}

}

// seed에서 난수열을 만들고 깊이 우선 탐색으로 모든 셀을 한 번씩 연결한다.
std::optional<MazeLayout> GenerateMazeLayout(std::uint32_t seed)
{
    MazeLayout layout = MakeBaseLayout(GeneratedMazeSize); // 입구와 출구를 정한 5×5 레이아웃이다.
    MazeGrid& grid = layout.grid;                          // 깊이 우선 탐색에서 통로를 연결할 벽 배열이다.
    std::mt19937 random(seed);                             // 벽 선택과 객체 배치에 함께 사용하는 난수 엔진이다.
    std::vector<bool> visited(grid.walls.size());           // 각 셀이 통로에 연결되었는지를 기록한다.
    std::vector<Cell> path{layout.entrance};                // 돌아갈 경로를 저장하는 깊이 우선 탐색 스택이다.
    const std::size_t entranceIndex = CellIndex(grid, layout.entrance); // 입구의 벽 배열 인덱스다.
    const std::size_t exitIndex = CellIndex(grid, layout.exitCell);     // 출구의 벽 배열 인덱스다.
    visited[entranceIndex] = true;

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

    std::vector<Cell> freeCells; // 입구와 출구를 제외한 배치 후보의 목록이다.
    // index는 배치 후보를 찾기 위해 조회하는 벽 배열의 인덱스다.
    for (std::size_t index = 0; index < grid.walls.size(); ++index) {
        if (index != entranceIndex && index != exitIndex) {
            freeCells.push_back(CellFromIndex(grid, index));
        }
    }
    std::shuffle(freeCells.begin(), freeCells.end(), random);
    // 섞인 목록의 처음 네 셀을 쓰므로 객체가 같은 장소를 차지하지 않는다.
    const std::array<Cell, 4> objectCells{freeCells[0], freeCells[1], freeCells[2], freeCells[3]};
    PlaceObjects(layout, objectCells);

    if (!HasReachableGoals(layout, objectCells)) {
        return std::nullopt;
    }
    return layout;
}

// 검증용 미로를 실행 파일에 내장해 자료 폴더가 없어도 같은 장면을 재현한다.
MazeLayout MakeFixtureMazeLayout()
{
    MazeLayout layout = MakeBaseLayout(FixtureMazeSize); // 팀 예제의 3×3 크기와 입구·출구를 사용한다.
    layout.grid.walls = {
        11, 9, 3,
         8, 4, 2,
        12, 5, 4,
    };
    PlaceObjects(layout, {{{1, 0}, {0, 2}, {2, 1}, {1, 1}}});
    return layout;
}

}
