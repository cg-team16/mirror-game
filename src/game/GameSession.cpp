#include "game/GameSession.h"

#include <cmath>
#include <utility>

namespace prince {
namespace {

// role에 해당하는 수집 비트를 찾는다. 장애물인 가로등은 수집 비트가 없다.
std::uint8_t ItemBit(ObjectRole role)
{
    switch (role) {
    case ObjectRole::Rose:
        return RoseBit;
    case ObjectRole::Star:
        return StarBit;
    case ObjectRole::Hat:
        return HatBit;
    case ObjectRole::LampObstacle:
        return 0;
    }
    return 0;
}

// 발 위치 feet와 아이템 밑면 item이 같은 셀이며 수집 거리 안인지 확인한다.
bool IsWithinPickupRange(const Vec3& feet, const Vec3& item)
{
    if (std::floor(feet.x / CellSize) != std::floor(item.x / CellSize) ||
        std::floor(feet.z / CellSize) != std::floor(item.z / CellSize)) {
        return false;
    }

    const float dx = feet.x - item.x; // 동서 방향의 거리 차이다.
    const float dz = feet.z - item.z; // 남북 방향의 거리 차이다.
    return dx * dx + dz * dz <= PickupRadius * PickupRadius;
}

// layout의 출구 면을 before에서 after로 이동하는 발 경로가 안쪽에서 바깥쪽으로 넘는지 본다.
bool CrossedExit(const MazeLayout& layout, const Vec3& before, const Vec3& after)
{
    const Wall side = layout.exitSide; // 출구 셀의 어느 벽을 통과해야 하는지 정한다.
    const bool alongX = side == East || side == West; // 출구 면에 수직인 축이 X인지 나타낸다.
    const bool positive = side == East || side == South; // 바깥쪽이 좌표가 커지는 방향인지 나타낸다.
    const int cellIndex = alongX ? layout.exitCell.col : layout.exitCell.row; // 수직 축의 셀 번호다.
    const float plane = static_cast<float>(cellIndex + (positive ? 1 : 0)) * CellSize; // 경계 좌표다.
    const float outward = positive ? 1.0f : -1.0f; // 출구 바깥을 양수로 환산하는 부호다.
    const float from = ((alongX ? before.x : before.z) - plane) * outward; // 이동 전 부호 거리다.
    const float to = ((alongX ? after.x : after.z) - plane) * outward;     // 이동 후 부호 거리다.
    if (from > 0.0f || to <= 0.0f) {
        return false;
    }

    // 옆 셀이나 벽 접합부를 통과한 경로를 제외하기 위해 경계 위의 실제 교차 위치를 보간한다.
    const float t = -from / (to - from);                  // 발 경로에서 경계를 만나는 비율이다.
    const float start = alongX ? before.z : before.x;     // 경계에 평행한 이동 전 좌표다.
    const float end = alongX ? after.z : after.x;         // 경계에 평행한 이동 후 좌표다.
    const float crossing = start + (end - start) * t;     // 경계와 만나는 지점의 평행 좌표다.
    const int openingCell = alongX ? layout.exitCell.row : layout.exitCell.col; // 출구 폭을 정하는 셀 번호다.
    const float openingStart = static_cast<float>(openingCell) * CellSize;     // 출구 폭의 시작 위치다.
    return openingStart < crossing && crossing < openingStart + CellSize;
}

}

// 생성된 레이아웃을 인수받아 플레이 준비 상태를 만든다.
GameSession::GameSession(MazeLayout layout)
    : layout_(std::move(layout))
{
}

// 이동과 렌더링이 동일한 벽과 객체를 사용하도록 레이아웃을 공유한다.
const MazeLayout& GameSession::Layout() const noexcept
{
    return layout_;
}

// 세 종류의 수집 비트가 모두 켜지면 출구 충돌을 푼다.
bool GameSession::IsExitUnlocked() const noexcept
{
    return collectedMask_ == AllItems;
}

// 탈출 이후 입력을 멈추고 결과 표시를 유지할 때 사용한다.
bool GameSession::HasEscaped() const noexcept
{
    return escaped_;
}

// 같은 비트를 두 번 수집해도 개수가 늘어나지 않도록 마스크에서 개수를 센다.
int GameSession::CollectedCount() const noexcept
{
    return ((collectedMask_ & RoseBit) != 0) +
           ((collectedMask_ & StarBit) != 0) +
           ((collectedMask_ & HatBit) != 0);
}

// previousFeet와 currentFeet는 한 프레임 이동의 출발점과 충돌 보정이 끝난 도착점이다.
bool GameSession::Advance(const Vec3& previousFeet, const Vec3& currentFeet)
{
    if (escaped_) {
        return false;
    }

    const bool wasUnlocked = IsExitUnlocked(); // 이번 이동의 충돌 계산에 적용된 출구 상태다.
    const std::uint8_t previousMask = collectedMask_; // 수집 상태가 바뀌었는지 비교할 값이다.
    // object는 아직 수집하지 않았는지와 플레이어와의 거리를 확인할 대상이다.
    for (const ObjectInstance& object : layout_.objects) {
        const std::uint8_t bit = ItemBit(object.role); // 이 객체가 보유한 수집 비트다.
        if (bit != 0 && (collectedMask_ & bit) == 0 &&
            IsWithinPickupRange(currentFeet, object.transform.position)) {
            collectedMask_ |= bit;
        }
    }

    escaped_ = wasUnlocked && CrossedExit(layout_, previousFeet, currentFeet);
    return previousMask != collectedMask_ || escaped_;
}

// 현재 player의 자세에서 렌더할 월드와 수집·잠금 상태를 전달한다.
SceneView GameSession::MakeSceneView(const PlayerPose& player) const
{
    return {layout_, player, collectedMask_, IsExitUnlocked()};
}

}
