#pragma once

#include "shared/SceneTypes.h"

namespace prince {

// 한 번의 플레이에서 미로, 수집 여부, 탈출 상태를 보유한다.
class GameSession {
public:
    // layout을 이동해 세션 동안 월드와 충돌 처리에 공유한다.
    explicit GameSession(MazeLayout layout);

    // 충돌 처리와 렌더링에서 공통으로 사용할 읽기 전용 레이아웃이다.
    [[nodiscard]] const MazeLayout& Layout() const noexcept;

    // 아이템을 모두 모았는지 반환한다.
    [[nodiscard]] bool IsExitUnlocked() const noexcept;

    // 플레이어가 열린 출구를 통과했는지 반환한다.
    [[nodiscard]] bool HasEscaped() const noexcept;

    // 앱의 HUD와 수집음 판정에 사용할 현재 수집 개수를 반환한다.
    [[nodiscard]] int CollectedCount() const noexcept;

    // 충돌 보정 후 HUD가 안내를 그릴 때, 같은 출구 경계를 기준으로 잠긴 문 안쪽 접근을 판정한다.
    [[nodiscard]] bool IsNearLockedExit(const Vec3& feet) const noexcept;

    // 앱의 시작·다시 시작 이벤트가 도착하면 같은 레이아웃의 수집·탈출 기록을 초기화한다.
    void Reset() noexcept;

    // 충돌 처리 전후의 발 위치로 수집과 탈출을 갱신하고 진행 상태가 바뀌면 true를 반환한다.
    bool Advance(const Vec3& previousFeet, const Vec3& currentFeet);

    // 월드 렌더러가 player의 자세와 세션의 최신 상태를 함께 읽게 한다.
    [[nodiscard]] SceneView MakeSceneView(const PlayerPose& player) const;

private:
    MazeLayout layout_; // 시작부터 끝까지 유지하는 벽과 객체 배치다.
    std::uint8_t collectedMask_ = 0; // 획득한 장미·별·모자의 비트 마스크다.
    bool escaped_ = false;           // 한 번 탈출에 성공하면 유지하는 상태다.
};

}
