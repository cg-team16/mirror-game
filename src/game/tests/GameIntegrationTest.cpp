#include "game/GameSession.h"
#include "game/MazeGenerator.h"
#include "player/PlayerMotion.h"

#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <set>
#include <utility>
#include <vector>

namespace {

using namespace prince;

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

// layout의 크기가 expectedSize와 일치하며 벽 대칭, 외곽 개방 위치, 연결성을 갖추었는지 확인한다.
bool CheckTopology(const MazeLayout& layout, int expectedSize)
{
    const auto& grid = layout.grid; // 검사할 미로의 벽 배열이다.
    const int cellCount = expectedSize * expectedSize; // 기대하는 전체 셀 수다.
    const int lastCell = cellCount - 1; // 출구 셀의 행 우선 인덱스다.
    if (grid.rows != expectedSize || grid.cols != expectedSize ||
        grid.walls.size() != static_cast<std::size_t>(cellCount) ||
        layout.entrance.row != 0 || layout.entrance.col != 0 ||
        layout.exitCell.row != expectedSize - 1 || layout.exitCell.col != expectedSize - 1 ||
        layout.exitSide != East) {
        return false;
    }

    struct Direction {
        int row;       // 이 방향의 행 변화량이다.
        int col;       // 이 방향의 열 변화량이다.
        Wall side;     // 현재 셀의 벽 비트다.
        Wall opposite; // 이웃 셀이 공유하는 반대쪽 벽 비트다.
    };

    constexpr Direction directions[] = {
        {-1,  0, North, South},
        { 0,  1, East,  West},
        { 1,  0, South, North},
        { 0, -1, West,  East},
    }; // 북·동·남·서 이웃의 좌표와 벽 비트다.

    std::vector<std::vector<bool>> connected(cellCount, std::vector<bool>(cellCount)); // 열린 통로의 인접 행렬이다.
    for (int index = 0; index < cellCount; ++index) { // 행 우선 순서에서 검사하는 셀 번호다.
        const int row = index / expectedSize; // 현재 셀의 행이다.
        const int col = index % expectedSize; // 현재 셀의 열이다.
        const auto walls = grid.walls[index]; // 현재 셀의 네 방향 벽 마스크다.
        if (walls > 15) {
            return false;
        }

        for (const Direction& direction : directions) { // 검사할 이웃 방향이다.
            const int nextRow = row + direction.row; // 이웃 셀의 행이다.
            const int nextCol = col + direction.col; // 이웃 셀의 열이다.
            const bool open = (walls & direction.side) == 0; // 현재 셀에서 통과할 수 있는지 나타낸다.
            if (nextRow < 0 || nextRow >= expectedSize || nextCol < 0 || nextCol >= expectedSize) {
                if (open != (index == lastCell && direction.side == East)) {
                    return false;
                }
                continue;
            }

            const int next = nextRow * expectedSize + nextCol; // 이웃 셀의 배열 인덱스다.
            if (open != ((grid.walls[next] & direction.opposite) == 0)) {
                return false;
            }
            connected[index][next] = open;
        }
    }

    // 최장 단순 경로의 통로 수만큼 도달 범위를 확장한다.
    std::vector<bool> reachable(cellCount); // 시작점을 포함해 도달 가능한 셀을 기록한다.
    reachable[0] = true;
    for (int pass = 0; pass < cellCount - 1; ++pass) { // 통로를 따라 도달 범위를 확장하는 횟수다.
        for (int from = 0; from < cellCount; ++from) { // 이미 접근한 출발 셀 후보 인덱스다.
            for (int to = 0; to < cellCount; ++to) { // 이번에 접근할 목적지 셀 후보 인덱스다.
                reachable[to] = reachable[to] || (reachable[from] && connected[from][to]);
            }
        }
    }
    for (const bool reached : reachable) { // 해당 셀에 시작점에서 닿을 수 있는지 나타낸다.
        if (!reached) {
            return false;
        }
    }
    return true;
}

// layout의 네 역할, 시작점·출구와 겹치지 않는 배치, 가로등 우회 폭을 확인한다.
bool CheckPlacement(const MazeLayout& layout)
{
    if (layout.objects.size() != 4) {
        return false;
    }
    std::set<std::uint32_t> ids; // 중복 여부를 확인할 객체 식별자다.
    std::set<ObjectRole> roles; // 네 종류가 각각 있는지 확인할 역할이다.
    std::set<std::pair<int, int>> cells; // 객체가 이미 차지한 행·열 좌표다.
    for (const auto& object : layout.objects) { // 검사할 월드 배치 객체다.
        const auto& position = object.transform.position; // 객체 밑면의 월드 기준 위치다.
        const Cell cell{static_cast<int>(std::floor(position.z / CellSize)),
                        static_cast<int>(std::floor(position.x / CellSize))}; // 위치를 포함하는 셀이다.
        const bool isLamp = object.role == ObjectRole::LampObstacle; // 충돌 원이 필요한 장애물 여부다.
        const auto expectedModel = isLamp ? ModelId::LampPost
                                        : object.role == ObjectRole::Rose ? ModelId::Rose
                                        : object.role == ObjectRole::Star ? ModelId::Star : ModelId::Hat;
        // expectedModel은 역할과 SOR 모델 사이의 일치 여부를 검사하는 기준이다.
        const float radius = isLamp ? LampCollisionRadius * object.transform.scale : 0.0f; // 배율을 반영한 반경이다.
        const float clearance = CellSize * 0.5f - WallThickness * 0.5f - radius; // 중심 장애물과 벽 사이의 폭이다.
        if (cell.row < 0 || cell.row >= layout.grid.rows || cell.col < 0 || cell.col >= layout.grid.cols ||
            (cell.row == layout.entrance.row && cell.col == layout.entrance.col) ||
            (cell.row == layout.exitCell.row && cell.col == layout.exitCell.col) ||
            !SamePosition(position, CellCenter(cell)) || object.transform.scale <= 0 ||
            object.model != expectedModel || object.solidRadius != radius ||
            (isLamp && clearance <= PlayerRadius * 2.0f) ||
            object.id == 0 || !ids.insert(object.id).second || !roles.insert(object.role).second ||
            !cells.emplace(cell.row, cell.col).second) {
            return false;
        }
    }
    return true;
}

// 기본 시드, 인접 시드 64개, 최대 시드에서 생성 결과와 시드 재현성을 확인한다.
void TestGeneration()
{
    constexpr int expectedSize = 5; // 일반 실행과 시드 지정 실행에서 생성해야 하는 한 변의 셀 수다.
    bool valid = true; // 반복 검사를 모두 통과했는지 여부다.
    bool deterministic = true; // 같은 시드의 벽과 배치가 다시 생성되는지 여부다.
    std::set<std::vector<std::uint8_t>> wallPatterns; // 서로 다른 벽 배열의 목록이다.
    for (std::uint32_t index = 0; index <= 64; ++index) { // 0부터 63과 최대값에 대응하는 순서다.
        const auto seed = index == 64 ? std::numeric_limits<std::uint32_t>::max() : index; // 검증할 시드다.
        const auto first = GenerateMazeLayout(seed); // 시드를 처음 사용한 레이아웃이다.
        const auto second = GenerateMazeLayout(seed); // 같은 시드를 다시 사용한 레이아웃이다.
        if (!first || !second) {
            valid = false;
            deterministic = false;
            std::cout << "  생성 실패 시드: " << seed << '\n';
            continue;
        }
        if (!CheckTopology(*first, expectedSize) || !CheckPlacement(*first)) {
            valid = false;
            std::cout << "  구조 또는 배치 실패 시드: " << seed << '\n';
        }
        if (first->grid.rows != second->grid.rows || first->grid.cols != second->grid.cols ||
            first->grid.walls != second->grid.walls ||
            first->objects.size() != second->objects.size()) {
            deterministic = false;
            continue;
        }
        for (std::size_t object = 0; object < first->objects.size(); ++object) { // 대응해서 비교할 객체 번호다.
            deterministic = deterministic && SameObject(first->objects[object], second->objects[object]);
        }
        wallPatterns.insert(first->grid.walls);
    }
    Report(valid, "65개 시드의 5×5 크기·외곽·벽 대칭·도달성·객체 배치·가로등 우회 폭");
    Report(deterministic, "동일 시드의 동일 벽 배열과 객체 배치");
    Report(wallPatterns.size() > 1, "시드 변화에 따른 둘 이상의 벽 배열");
}

// 팀 교환 예시 파일에 명시된 벽, 입출구, 모델과 위치를 그대로 비교한다.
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

    bool same = CheckTopology(layout, 3) && layout.grid.walls == expectedWalls &&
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

// 열린 출구가 공식적인 바깥 이동만 인정하는지 북·동·남·서 각각 검사한다.
void TestExitBoundaries()
{
    struct Crossing {
        Wall side;    // 출구가 열린 방향이다.
        Cell cell;    // 해당 방향의 출구 셀이다.
        Vec3 inside;  // 출구 셀의 중심선 안쪽이다.
        Vec3 plane;   // 중심선과 출구 경계가 만나는 점이다.
        Vec3 outside; // 중심선에서 경계를 지난 바깥쪽이다.
    };
    const Crossing crossings[] = {
        {North, {0, 1}, {4.5f, 0, 0.1f}, {4.5f, 0, 0.0f}, {4.5f, 0, -0.1f}},
        {East,  {1, 2}, {8.9f, 0, 4.5f}, {9.0f, 0, 4.5f}, {9.1f, 0,  4.5f}},
        {South, {2, 1}, {4.5f, 0, 8.9f}, {4.5f, 0, 9.0f}, {4.5f, 0,  9.1f}},
        {West,  {1, 0}, {0.1f, 0, 4.5f}, {0.0f, 0, 4.5f}, {-0.1f, 0, 4.5f}},
    }; // 통과 여부를 직접 판정할 방향별 경계 좌표다.

    bool allSides = true; // 네 방향 경계 검사가 모두 맞는지 기록한다.
    for (const Crossing& crossing : crossings) { // 이번에 검사할 출구 방향과 좌표다.
        auto layout = MakeFixtureMazeLayout(); // 출구 방향을 교체할 테스트 미로다.
        layout.grid.walls[8] |= East;
        layout.grid.walls[crossing.cell.row * 3 + crossing.cell.col] &= ~crossing.side;
        layout.exitCell = crossing.cell;
        layout.exitSide = crossing.side;
        GameSession session(std::move(layout)); // 세 아이템을 수집시켜 경계 판정을 검사하는 세션이다.
        for (const auto& object : session.Layout().objects) { // 수집 판정을 호출할 각 객체다.
            const Vec3& position = object.transform.position; // 객체에 접근한 발 위치로 사용할 좌표다.
            session.Advance(position, position);
        }

        auto wrongInside = crossing.inside; // 출구 셀 폭 밖인 측면의 안쪽 위치다.
        auto wrongOutside = crossing.outside; // 출구 셀 폭 밖인 측면의 바깥 위치다.
        if (crossing.side == North || crossing.side == South) {
            wrongInside.x = wrongOutside.x = 2.9f;
        } else {
            wrongInside.z = wrongOutside.z = 2.9f;
        }

        const bool rejected = !session.Advance(wrongInside, wrongOutside) &&
                              !session.Advance(crossing.outside, crossing.inside) &&
                              !session.Advance(crossing.inside, crossing.plane) &&
                              !session.HasEscaped(); // 잘못된 경계·방향과 경계까지만 닿은 경우를 거절한다.
        const bool accepted = session.Advance(crossing.plane, crossing.outside) &&
                              session.HasEscaped(); // 경계에서 올바르게 바깥으로 움직이면 통과한다.
        allSides = allSides && rejected && accepted;
    }
    Report(allSides, "북·동·남·서 출구의 측면 폭, 안으로 진입, 경계 일치, 바깥 통과");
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
