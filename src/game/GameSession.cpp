#include "game/GameSession.h"

#include <cmath>
#include <utility>

namespace prince {
namespace {

constexpr float LockedExitHintDistance = 1.6f; // 플레이어 발과 잠긴 문 사이의 안내 표시 범위다.

// Advance가 프레임마다 배치 목록을 검사할 때 역할의 수집 비트를 반환한다.
// SceneTypes의 비트를 사용하며 가로등은 마스크에 더할 비트가 없다.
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

// Advance가 충돌 보정을 마친 발과 아직 수집하지 않은 아이템의 SOR 밑면 좌표를 비교할 때 호출한다.
// 팀 셀 좌표계에서 같은 셀을 확인하고 PickupRadius 이내이면 수집을 허용한다(CG_FinalProject 20~25쪽).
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

// 문 안내와 탈출 판정이 공유하는 출구 경계의 바닥 평면 좌표다.
struct ExitPlane {
    bool alongX;        // 경계의 법선 방향이 X축인지 나타낸다.
    float plane;        // 법선 축에서 문이 놓인 위치다.
    float outwardSign;  // 부호 거리를 미로 밖에서 양수로 만드는 부호다.
    float openingStart; // 접선 축에서 셀 한 변 길이의 통로가 시작하는 위치다.
};

// CrossedExit와 IsNearLockedExit가 현재 레이아웃의 출구를 검사하기 직전에 호출한다.
// exitCell·exitSide와 CellSize로 면 좌표와 바깥쪽 법선, 좌우 폭을 정한다.
// CG_Prac05_OpenGL_Polgyon 12~15쪽의 평면과 부호 거리를 XZ 이동에 적용한다.
ExitPlane GetExitPlane(const MazeLayout& layout) noexcept
{
    const Wall side = layout.exitSide;
    const bool alongX = side == East || side == West;
    const bool positive = side == East || side == South;
    const int cellIndex = alongX ? layout.exitCell.col : layout.exitCell.row;
    const int openingCell = alongX ? layout.exitCell.row : layout.exitCell.col;
    return {alongX, static_cast<float>(cellIndex + (positive ? 1 : 0)) * CellSize,
            positive ? 1.0f : -1.0f, static_cast<float>(openingCell) * CellSize};
}

// Advance가 이미 열린 문에서 충돌 처리 전후의 이동을 판정할 때 호출한다.
// 공용 출구 평면의 부호 거리가 안쪽에서 바깥쪽으로 바뀌고, 보간한 교차점이 통로 폭 안인 경우에만 성공한다.
// 출구 통과는 CG_FinalProject 5쪽의 종료 조건이며, 평면 판정은 CG_Prac05_OpenGL_Polgyon 12~15쪽을 적용한다.
bool CrossedExit(const MazeLayout& layout, const Vec3& before, const Vec3& after)
{
    const ExitPlane exit = GetExitPlane(layout);
    const float from = ((exit.alongX ? before.x : before.z) - exit.plane) * exit.outwardSign;
    const float to = ((exit.alongX ? after.x : after.z) - exit.plane) * exit.outwardSign;
    if (from > 0.0f || to <= 0.0f) {
        return false;
    }

    // 옆 셀이나 벽 접합부를 통과한 경로를 제외하기 위해 경계 위의 실제 교차 위치를 보간한다.
    const float t = -from / (to - from);                  // 발 경로에서 경계를 만나는 비율이다.
    const float start = exit.alongX ? before.z : before.x; // 경계에 평행한 이동 전 좌표다.
    const float end = exit.alongX ? after.z : after.x;     // 경계에 평행한 이동 후 좌표다.
    const float crossing = start + (end - start) * t;     // 경계와 만나는 지점의 평행 좌표다.
    return exit.openingStart < crossing && crossing < exit.openingStart + CellSize;
}

}

// 앱이 생성된 미로 레이아웃으로 첫 게임을 준비할 때 호출한다.
// 벽과 배치의 소유권을 받아 렌더러·충돌 처리·수집 판정의 공용 데이터로 사용한다.
GameSession::GameSession(MazeLayout layout)
    : layout_(std::move(layout))
{
}

// 앱이나 월드가 시작 자세, 충돌, 프레임, 탈출 연출을 준비할 때 호출한다.
// 세션이 소유하는 벽과 객체 배치를 읽기 전용으로 공유한다.
const MazeLayout& GameSession::Layout() const noexcept
{
    return layout_;
}

// 앱의 이동 처리와 장면 전달이 문 상태를 요청할 때 호출한다.
// 세션 수집 마스크에 세 비트가 모두 있으면 통과 및 잠금 해제 렌더링을 허용한다.
bool GameSession::IsExitUnlocked() const noexcept
{
    return collectedMask_ == AllItems;
}

// 앱이 프레임 이동과 세션 판정을 마친 직후 호출한다.
// 저장된 탈출 값을 반환하므로 최초 성공 시점에 우주 카메라 연출을 시작할 수 있다.
bool GameSession::HasEscaped() const noexcept
{
    return escaped_;
}

// 앱이 수집음과 HUD를 갱신할 때 프레임 전후에 호출한다.
// 팀의 세 역할 비트만 세므로 같은 아이템을 다시 만나도 수집 수가 늘지 않는다.
int GameSession::CollectedCount() const noexcept
{
    return ((collectedMask_ & RoseBit) != 0) +
           ((collectedMask_ & StarBit) != 0) +
           ((collectedMask_ & HatBit) != 0);
}

// 앱의 HUD가 충돌 보정에 이어 잠긴 문 안내를 표시할지 검사할 때 호출한다.
// 수집 마스크와 CrossedExit의 공용 출구를 사용한다. 발이 미로 안쪽에 있고 폭 안에서 1.6m 이내일 때만 안내한다.
bool GameSession::IsNearLockedExit(const Vec3& feet) const noexcept
{
    if (IsExitUnlocked()) {
        return false;
    }

    const ExitPlane exit = GetExitPlane(layout_);
    const float depth = (exit.plane - (exit.alongX ? feet.x : feet.z)) * exit.outwardSign;
    const float positionAlongOpening = exit.alongX ? feet.z : feet.x;
    return depth > 0.0f && depth <= LockedExitHintDistance &&
           exit.openingStart < positionAlongOpening &&
           positionAlongOpening < exit.openingStart + CellSize;
}

// 앱의 시작·다시 시작 이벤트에서 호출한다. 이미 생성한 레이아웃은 세션이 계속 공유한다.
// 수집과 탈출 기록만 비워 같은 미로에서 아이템과 닫힌 문으로 플레이를 시작하게 한다.
void GameSession::Reset() noexcept
{
    collectedMask_ = 0;
    escaped_ = false;
}

// 앱의 플레이 프레임이 충돌 보정 전후의 발 위치를 넘길 때 호출한다.
// 팀 수집 비트와 저장 레이아웃으로 아이템을 수집하고, 이미 열린 출구의 바깥 경계를 지나면 탈출을 기록한다.
// 앱은 반환값으로 진행 상태의 변화를 감지한다. 같은 프레임에 마지막 아이템을 얻으면 다음 이동부터 문이 열린다.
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

// 앱이 세션 판정을 마치고 월드 렌더러를 부르기 전에 호출한다.
// 세션의 최신 마스크·문 상태와 전달받은 플레이어 또는 연출 카메라 자세를 읽기 전용 SceneView로 묶는다.
SceneView GameSession::MakeSceneView(const PlayerPose& player) const
{
    return {layout_, player, collectedMask_, IsExitUnlocked()};
}

}
