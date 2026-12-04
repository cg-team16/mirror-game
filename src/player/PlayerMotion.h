// ③ 플레이어 이동·충돌
//
// 키보드·마우스 입력을 모으고, 매 프레임 플레이어의 시선(yaw·pitch)과 발 위치를 갱신한다.
// 벽, 잠긴 출구, 가로등과 부딪히면 바닥 평면(XZ)에서 밀어내 통과하지 못하게 한다.
//
// 게임 루프(④)에서의 사용 순서
//   1. 시작할 때:   PlayerPose pose = MakeSpawnPose(layout);
//   2. 창 콜백에:   input.OnKey / input.OnMouseDelta / input.OnFocusLost 연결
//   3. 매 프레임:   pose = StepPlayer(pose, input.TakeFrameInput(), dt, layout, exitUnlocked);
//   4. 결과 pose는 ④의 수집·탈출 판정과 ③의 카메라 계산(PlayerCamera.h)에 쓴다.
//
// 좌표 규약(docs/data/README.md): X+ 동, Y+ 위, Z+ 남, 바닥 y=0, 단위는 미터와 도(degree).

#pragma once

#include "shared/SceneTypes.h"

namespace prince {

// 한 프레임 동안 모은 입력이다.
struct PlayerInput {
    bool forward = false; // W 또는 ↑가 눌려 있음
    bool back = false;    // S 또는 ↓가 눌려 있음
    bool left = false;    // A 또는 ←가 눌려 있음
    bool right = false;   // D 또는 →가 눌려 있음
    int mouseDx = 0;      // 지난 프레임 이후 마우스 가로 이동량. 오른쪽이 양수다.
    int mouseDy = 0;      // 지난 프레임 이후 마우스 세로 이동량. 아래쪽이 양수다.
    bool jumpPressed = false; // 이번 프레임까지 Space를 새로 눌렀는지 나타낸다.
};

// 이동·시점 조절 값. 기본값으로 쓰고, 조작감을 바꾸고 싶을 때만 값을 바꿔 넘긴다.
struct PlayerSettings {
    float walkSpeed = 2.5f;            // 걷는 속도(m/s)
    float degreesPerMouseUnit = 0.12f; // 마우스 감도. 이동량 1당 회전 각도(도)
    float maxPitchDegrees = 89.0f;     // 위·아래로 볼 수 있는 최대 각도. 90도면 시선이 뒤집혀 막아 둔다.
    float maxStepMeters = 0.10f;       // 한 번에 검사하는 최대 이동 거리. 벽 두께(0.2 m)보다 작아야 벽을 건너뛰지 않는다.
    float maxDeltaSeconds = 0.25f;     // 프레임 시간 상한. 창 전환·렉으로 dt가 커져도 순간이동하지 않게 한다.
    float gravity = 3.8f;              // 행성의 아래쪽 가속도(m/s²) 크기다.
    float jumpSpeed = 2.9f;            // 지면에서 점프할 때의 위쪽 초기 속도(m/s)다.
};

// 입력 보관함.
// Windows는 키·마우스 변화가 생길 때마다 콜백을 부르지만, 게임은 프레임마다 한 번만 계산한다.
// 그 사이에 들어온 입력을 여기에 모아 두었다가 프레임마다 TakeFrameInput()으로 꺼내 쓴다.
class PlayerInputState {
public:
    // OpenGlInputCallbacks::onKey에서 키 변경을 받는다.
    // 이동 키의 누름 상태를 저장하고 Space는 처음 누른 시점만 점프로 기록한다. [Prac03 17~28쪽]
    void OnKey(int virtualKey, bool pressed);

    // OpenGlInputCallbacks::onMouseDelta에 연결한다. 한 프레임 동안 들어온 이동량을 모두 더한다.
    void OnMouseDelta(int dx, int dy);

    // OpenGlInputCallbacks::onFocusLost에 연결한다.
    // 다른 창으로 전환(Alt+Tab 등)하면 키를 뗀 신호가 게임에 오지 않으므로,
    // 눌린 키, 마우스 이동량, 대기 중인 점프 요청을 지워 다음 프레임의 현재 입력만 사용하게 한다.
    void OnFocusLost();

    // ④가 이동 계산 전에 한 번 호출한다. 현재 입력을 돌려주고 마우스 이동량과 점프 요청을 비운다.
    // 키는 "지금 눌려 있는지"를 나타내는 상태라 지우지 않는다(지우면 한 프레임만 걷고 멈춘다).
    PlayerInput TakeFrameInput();

private:
    PlayerInput state_;      // 다음 프레임에 전달할 이동, 시선, 점프 입력이다.
    bool spaceHeld_ = false; // Space를 길게 눌러도 다음 점프가 자동으로 예약되지 않게 한다.
};

// 시작 자세를 만든다. 입구 셀 중앙에 서서, 입구 셀의 벽이 없는(열린) 방향을 바라본다.
PlayerPose MakeSpawnPose(const MazeLayout& layout);

// 시작 자세와 탈출 카메라가 공유한다. 미로의 side가 향하는 방향의 yaw를 오른손 좌표계에서 구한다.
float YawFacing(Wall side);

// yaw 각도에서 바닥 위 정면·오른쪽 단위 벡터를 구한다.
// yaw=0이면 정면은 -Z(북)이고, 양의 yaw는 위에서 볼 때 왼쪽으로 도는 방향이다.
Vec3 ForwardOnFloor(float yawDegrees);
Vec3 RightOnFloor(float yawDegrees);

// 눈 위치 = 발 위치 + (0, EyeHeight, 0). 카메라는 이 위치에서 바라본다.
Vec3 EyePosition(const PlayerPose& pose);

// 한 프레임 동안 시선과 발 위치를 갱신한다.
//   previous     : 이전 프레임의 자세
//   input        : 이번 프레임 입력(PlayerInputState::TakeFrameInput()의 결과)
//   deltaSeconds : 지난 프레임 이후 흐른 시간(초). ④의 게임 루프에서 잰다.
//   layout       : ④가 만든 미로. 읽기만 하고 바꾸지 않는다.
//   exitUnlocked : 아이템 3개를 모아 출구가 열렸으면 true. false면 출구 경계를 벽처럼 막는다.
// 반환값은 충돌을 반영한 새 자세다. 탈출 성공 판정은 ④가 이 자세를 보고 한다.
// 점프 요청과 착지는 수직으로 적분하고 미로 벽과 가로등은 공통 XZ 경계에서 충돌을 검사한다.
PlayerPose StepPlayer(const PlayerPose& previous, const PlayerInput& input, float deltaSeconds,
                      const MazeLayout& layout, bool exitUnlocked,
                      const PlayerSettings& settings = {});

}
