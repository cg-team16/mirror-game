// ③ 플레이어 이동·충돌·카메라(src/player) 검사 프로그램이다.
// docs/data/examples/maze-fixture.txt의 3×3 고정 미로로 벽, 가로등, 잠긴·열린 출구, 큰 프레임,
// 마우스 부호, 입력 상태 초기화, 저중력 점프와 탈출 카메라를 확인한다.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "player/PlayerCamera.h"
#include "player/PlayerMotion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>

namespace {

using namespace prince;

int failedCount = 0;
int passedCount = 0;

void Report(bool passed, const std::string& name, const std::string& detail = {})
{
    if (passed) {
        ++passedCount;
        std::cout << "[통과] " << name << '\n';
    } else {
        ++failedCount;
        std::cout << "[실패] " << name << '\n';
    }
    if (!detail.empty()) {
        std::cout << "        " << detail << '\n';
    }
}

bool Near(float a, float b, float tolerance = 1e-3f)
{
    return std::fabs(a - b) <= tolerance;
}

std::string Describe(const Vec3& p)
{
    std::ostringstream text;
    text << "발 위치 (" << p.x << ", " << p.y << ", " << p.z << ")";
    return text.str();
}

// maze-fixture.txt와 같은 값이다. 입구 (0,0), 출구 (2,2) 동쪽, 가로등은 (1,1) 셀 중앙.
MazeLayout FixtureLayout()
{
    MazeLayout layout;
    layout.grid.rows = 3;
    layout.grid.cols = 3;
    layout.grid.walls = {11, 9, 3, 8, 4, 2, 12, 5, 4};
    layout.entrance = {0, 0};
    layout.exitCell = {2, 2};
    layout.exitSide = East;
    layout.objects = {
        {1, ModelId::Rose, ObjectRole::Rose, {{1.5f, 0.0f, 4.5f}, 0.0f, 1.0f}, 0.0f},
        {2, ModelId::Star, ObjectRole::Star, {{7.5f, 0.0f, 1.5f}, 0.0f, 1.0f}, 0.0f},
        {3, ModelId::Hat, ObjectRole::Hat, {{4.5f, 0.0f, 7.5f}, 0.0f, 1.0f}, 0.0f},
        {4, ModelId::LampPost, ObjectRole::LampObstacle, {{4.5f, 0.0f, 4.5f}, 0.0f, 1.0f}, 0.30f},
    };
    return layout;
}

PlayerPose PoseAt(float x, float z, float yawDegrees)
{
    PlayerPose pose;
    pose.feet = {x, 0.0f, z};
    pose.yawDegrees = yawDegrees;
    return pose;
}

// 60fps로 seconds초 동안 같은 입력을 적용한다.
PlayerPose Walk(PlayerPose pose, PlayerInput input, float seconds, const MazeLayout& layout,
                bool exitUnlocked, const PlayerSettings& settings = {})
{
    const int frames = static_cast<int>(seconds * 60.0f);
    for (int i = 0; i < frames; ++i) {
        pose = StepPlayer(pose, input, 1.0f / 60.0f, layout, exitUnlocked, settings);
    }
    return pose;
}

PlayerInput Forward()
{
    PlayerInput input;
    input.forward = true;
    return input;
}

void TestSpawnAndDirections(const MazeLayout& layout)
{
    const PlayerPose spawn = MakeSpawnPose(layout);
    Report(Near(spawn.feet.x, 1.5f) && Near(spawn.feet.y, 0.0f) && Near(spawn.feet.z, 1.5f),
           "입구 (0,0) 셀 중앙에서 시작", Describe(spawn.feet));
    Report(Near(std::fabs(spawn.yawDegrees), 180.0f), "입구의 열린 남쪽을 바라봄");

    const Vec3 north = ForwardOnFloor(0.0f);
    const Vec3 east = ForwardOnFloor(-90.0f);
    const Vec3 right = RightOnFloor(0.0f);
    Report(Near(north.x, 0.0f) && Near(north.z, -1.0f), "yaw=0의 정면은 -Z(북)");
    Report(Near(east.x, 1.0f) && Near(east.z, 0.0f), "yaw=-90의 정면은 +X(동)");
    Report(Near(right.x, 1.0f) && Near(right.z, 0.0f), "yaw=0의 오른쪽은 +X(동)");
    const Vec3 eye = EyePosition(spawn);
    Report(Near(eye.y, 1.55f), "눈높이 1.55 m");
}

void TestMouse(const MazeLayout& layout)
{
    PlayerInput input;
    input.mouseDx = 10;
    input.mouseDy = 10;
    const PlayerPose turned = StepPlayer(PoseAt(1.5f, 1.5f, 0.0f), input, 1.0f / 60.0f, layout, false);
    Report(turned.yawDegrees < 0.0f, "마우스 오른쪽(dx>0)이면 yaw 감소(오른쪽으로 회전)");
    Report(turned.pitchDegrees < 0.0f, "마우스 아래(dy>0)이면 pitch 감소(아래를 봄)");

    input.mouseDx = 0;
    input.mouseDy = -100000;
    const PlayerPose up = StepPlayer(PoseAt(1.5f, 1.5f, 0.0f), input, 1.0f / 60.0f, layout, false);
    Report(Near(up.pitchDegrees, 89.0f), "pitch는 ±89도로 제한");

    input.mouseDy = 0;
    input.mouseDx = -3000; // 0.12도 × 3000 = 360도
    const PlayerPose wrapped = StepPlayer(PoseAt(1.5f, 1.5f, 0.0f), input, 1.0f / 60.0f, layout, false);
    Report(wrapped.yawDegrees >= -180.0f && wrapped.yawDegrees < 180.0f
               && Near(wrapped.yawDegrees, 0.0f, 1e-2f),
           "한 바퀴(360도) 돌면 yaw가 0으로 돌아오고 [-180, 180) 범위를 유지");
}

// main이 고정 미로에서 StepPlayer의 벽 충돌을 확인할 때 호출한다.
// 이동 입력이 적용되는 동안 바닥 평면에서 벽과 미끄러짐 경계를 검사한다(CG_FinalProject 23쪽).
void TestWalls(const MazeLayout& layout)
{
    const PlayerPose ahead = Walk(PoseAt(1.5f, 1.5f, 0.0f), Forward(), 0.1f, layout, false);
    Report(ahead.feet.z < 1.5f, "yaw=0에서 W를 누르면 z 감소", Describe(ahead.feet));

    const PlayerPose east = Walk(PoseAt(1.5f, 1.5f, -90.0f), Forward(), 3.0f, layout, false);
    Report(Near(east.feet.x, 2.65f), "(0,0) 동쪽 벽(x=3)에서 x=2.65에 멈춤", Describe(east.feet));

    const PlayerPose north = Walk(PoseAt(1.5f, 1.5f, 0.0f), Forward(), 3.0f, layout, false);
    Report(Near(north.feet.z, 0.35f), "외곽 북쪽 벽(z=0)에서 z=0.35에 멈춤", Describe(north.feet));

    // (1,0)에서 북서쪽으로 걸으면 서쪽 벽을 따라 미끄러져 (0,0)의 북서쪽 모서리에 닿는다.
    const PlayerPose slide = Walk(PoseAt(1.5f, 4.5f, 45.0f), Forward(), 4.0f, layout, false);
    Report(Near(slide.feet.x, 0.35f) && Near(slide.feet.z, 0.35f),
           "비스듬히 닿으면 벽을 따라 미끄러져 모서리에서 멈춤", Describe(slide.feet));

    // (1,1)의 남쪽 벽(z=6, x=3~6)은 양 끝이 다른 벽과 닿지 않는다.
    // ②가 벽을 셀 한 변 길이로만 그리므로 충돌도 x=3에서 끝나야 한다.
    const PlayerPose tip = Walk(PoseAt(1.5f, 6.0f, -90.0f), Forward(), 3.0f, layout, false);
    Report(Near(tip.feet.x, 2.75f), "벽 끝(x=3)은 늘리지 않아 x=2.75에서 멈춤(② 렌더링과 같은 범위)",
           Describe(tip.feet));

    PlayerSettings fast;
    fast.walkSpeed = 100.0f;
    fast.maxDeltaSeconds = 2.0f;
    const PlayerPose jump = StepPlayer(PoseAt(1.5f, 1.5f, -90.0f), Forward(), 1.0f, layout, false, fast);
    Report(jump.feet.x <= 2.65f + 1e-3f, "한 프레임에 100 m를 이동해도 벽을 통과하지 않음",
           Describe(jump.feet));

    for (const PlayerPose& pose : {east, north, slide, jump}) {
        if (!Near(pose.feet.y, 0.0f)) {
            Report(false, "점프 없이 이동할 때 발 높이는 0");
            return;
        }
    }
    Report(true, "점프 없이 이동할 때 발 높이는 0");
}

void TestDiagonalSpeed(const MazeLayout& layout)
{
    PlayerInput diagonal = Forward();
    diagonal.right = true;
    const PlayerPose start = PoseAt(4.5f, 1.5f, 0.0f);
    const PlayerPose straight = Walk(start, Forward(), 0.1f, layout, false);
    const PlayerPose slanted = Walk(start, diagonal, 0.1f, layout, false);
    const float straightLength = std::hypot(straight.feet.x - 4.5f, straight.feet.z - 1.5f);
    const float slantedLength = std::hypot(slanted.feet.x - 4.5f, slanted.feet.z - 1.5f);
    Report(Near(straightLength, slantedLength), "대각선 이동도 직진과 같은 속도");
}

void TestLamp(const MazeLayout& layout)
{
    const PlayerPose pose = Walk(PoseAt(1.5f, 4.5f, -90.0f), Forward(), 3.0f, layout, false);
    const float distance = std::hypot(pose.feet.x - 4.5f, pose.feet.z - 4.5f);
    Report(distance >= 0.55f - 1e-3f && Near(pose.feet.x, 3.95f),
           "가로등 중심에서 0.55 m(0.30 + 0.25) 앞에서 멈춤", Describe(pose.feet));
}

void TestExit(const MazeLayout& layout)
{
    const PlayerPose locked = Walk(PoseAt(7.5f, 7.5f, -90.0f), Forward(), 3.0f, layout, false);
    Report(Near(locked.feet.x, 8.65f), "잠긴 출구(x=9)에서 x=8.65에 멈춤", Describe(locked.feet));

    const PlayerPose opened = Walk(PoseAt(7.5f, 7.5f, -90.0f), Forward(), 3.0f, layout, true);
    Report(opened.feet.x > 9.0f, "열린 출구는 바깥으로 통과", Describe(opened.feet));

    const PlayerPose otherSide = Walk(PoseAt(7.5f, 4.5f, -90.0f), Forward(), 3.0f, layout, true);
    Report(Near(otherSide.feet.x, 8.65f), "출구가 열려도 (1,2) 동쪽 외곽 벽은 막힘", Describe(otherSide.feet));
}

void TestInputState()
{
    PlayerInputState state;
    state.OnKey(0x57, true); // W
    state.OnMouseDelta(3, -2);
    state.OnMouseDelta(4, 1);
    const PlayerInput first = state.TakeFrameInput();
    Report(first.forward && first.mouseDx == 7 && first.mouseDy == -1, "키 상태와 마우스 이동량 누적");

    const PlayerInput second = state.TakeFrameInput();
    Report(second.forward && second.mouseDx == 0 && second.mouseDy == 0,
           "프레임마다 이동량은 비우고 키 상태는 유지");

    state.OnMouseDelta(5, 5);
    state.OnFocusLost();
    const PlayerInput cleared = state.TakeFrameInput();
    Report(!cleared.forward && cleared.mouseDx == 0 && cleared.mouseDy == 0,
           "포커스를 잃으면 키 상태와 누적 이동량 초기화");
}

// main이 입력 상태를 검증할 때 호출한다. PlayerInputState에 OpenGL 호스트와 같은 키 콜백을 전달한다.
// Space 누름, 반복, 새 누름 직후의 포커스 상실이 다음 프레임의 요청에 반영되는지 본다(Prac03 17~28쪽).
void TestJumpInput()
{
    constexpr int spaceKey = 0x20;
    PlayerInputState state;
    state.OnKey(spaceKey, true);
    const bool fresh = state.TakeFrameInput().jumpPressed;
    state.OnKey(spaceKey, true);
    const bool repeated = state.TakeFrameInput().jumpPressed;
    Report(fresh && !repeated, "Space를 처음 누른 프레임에서만 점프 요청 생성");

    state.OnKey(spaceKey, false);
    state.OnKey(spaceKey, true);
    state.OnKey(spaceKey, false);
    Report(state.TakeFrameInput().jumpPressed && !state.TakeFrameInput().jumpPressed,
           "프레임 사이의 빠른 Space 누름도 한 번 소비");

    state.OnKey(spaceKey, true);
    state.OnFocusLost();
    const bool cleared = !state.TakeFrameInput().jumpPressed;
    state.OnKey(spaceKey, true);
    Report(cleared && state.TakeFrameInput().jumpPressed,
           "포커스를 잃으면 대기 요청과 Space 누름 상태가 모두 초기화");
}

// main이 점프 궤적을 확인할 때 호출한다. 고정 미로에서 키 입력과 StepPlayer를 60Hz로 연결한다.
// 제자리 발사, 공중 재입력, 착지 이후의 반복 키 이벤트로 높이와 속도가 달라지는지 검사한다.
void TestLowGravityJump(const MazeLayout& layout)
{
    constexpr int spaceKey = 0x20;
    constexpr float dt = 1.0f / 60.0f;
    const PlayerPose start = MakeSpawnPose(layout);
    PlayerInputState state;
    PlayerPose tested = start;
    PlayerPose singleJump = start;
    float apex = 0.0f;
    int landingFrame = 0;
    int launches = 0;
    bool sameTrajectory = true;

    for (int frame = 1; frame <= 135; ++frame) {
        if (frame == 20) {
            // 상승 도중 Space를 떼었다가 다시 눌러 실제 재누름 이벤트를 만든다.
            state.OnKey(spaceKey, false);
        }
        state.OnKey(spaceKey, true);
        PlayerInput reference;
        reference.jumpPressed = frame == 1;
        const float previousHeight = tested.feet.y;
        tested = StepPlayer(tested, state.TakeFrameInput(), dt, layout, false);
        singleJump = StepPlayer(singleJump, reference, dt, layout, false);
        sameTrajectory = sameTrajectory && Near(tested.feet.y, singleJump.feet.y) &&
                         Near(tested.verticalVelocity, singleJump.verticalVelocity);
        apex = std::max(apex, tested.feet.y);

        if (previousHeight == 0.0f && tested.feet.y > 0.0f) {
            ++launches;
        }
        if (landingFrame == 0 && previousHeight > 0.0f && tested.feet.y == 0.0f) {
            landingFrame = frame;
        }
    }

    const float landingSeconds = static_cast<float>(landingFrame) * dt;
    Report(Near(apex, 1.11f, 0.03f) && Near(landingSeconds, 1.53f, 0.04f) &&
           Near(tested.feet.x, start.feet.x) && Near(tested.feet.z, start.feet.z) &&
           tested.feet.y == 0.0f && tested.verticalVelocity == 0.0f,
           "제자리 저중력 점프가 약 1.1m 상승하고 1.5초 후 지면에 착지",
           "최고 높이 " + std::to_string(apex) + " m, 착지 " + std::to_string(landingSeconds) + " s");
    Report(launches == 1 && sameTrajectory,
           "공중 재누름과 착지 후 Space 반복 이벤트가 추가 점프를 만들지 않음");

    state.OnKey(spaceKey, false);
    state.OnKey(spaceKey, true);
    const PlayerPose relaunched = StepPlayer(tested, state.TakeFrameInput(), dt, layout, false);
    Report(relaunched.feet.y > 0.0f && relaunched.verticalVelocity > 0.0f,
           "착지 후 Space를 새로 누르면 다시 점프");

    PlayerInput jump;
    jump.jumpPressed = true;
    const PlayerSettings settings;
    const PlayerPose slowFrame = StepPlayer(start, jump, 2.0f, layout, false, settings);
    const PlayerPose cappedFrame = StepPlayer(start, jump, settings.maxDeltaSeconds, layout, false, settings);
    Report(slowFrame.feet.y > 0.0f && Near(slowFrame.feet.y, cappedFrame.feet.y) &&
           Near(slowFrame.verticalVelocity, cappedFrame.verticalVelocity),
           "긴 프레임에도 수직 적분에 이동 시간 상한을 적용");
}

// main이 공중 충돌을 검증할 때 호출한다. StepPlayer에 이동과 점프를 동시에 요청한다.
// 발이 떠 있는 시점에도 벽의 XZ 경계와 가로등의 원형 경계가 적용되는지 확인한다(CG_FinalProject 23쪽).
void TestAirborneCollision(const MazeLayout& layout)
{
    PlayerInput jumpForward = Forward();
    jumpForward.jumpPressed = true;
    const PlayerPose wall = StepPlayer(PoseAt(2.60f, 1.50f, -90.0f), jumpForward, 0.2f, layout, false);
    const PlayerPose gate = StepPlayer(PoseAt(8.60f, 7.50f, -90.0f), jumpForward, 0.2f, layout, false);
    const PlayerPose lamp = StepPlayer(PoseAt(3.90f, 4.50f, -90.0f), jumpForward, 0.2f, layout, false);
    const PlayerPose open = StepPlayer(PoseAt(8.60f, 7.50f, -90.0f), jumpForward, 0.2f, layout, true);
    Report(wall.feet.y > 0.0f && Near(wall.feet.x, 2.65f),
           "점프 중 이동해도 미로 벽을 넘지 못함", Describe(wall.feet));
    Report(gate.feet.y > 0.0f && Near(gate.feet.x, 8.65f) &&
           open.feet.y > 0.0f && open.feet.x > 9.0f,
           "공중에서도 잠긴 출구는 막고 열린 출구는 통과", Describe(gate.feet));
    Report(lamp.feet.y > 0.0f && Near(lamp.feet.x, 3.95f),
           "점프 중에도 가로등 충돌 반경을 유지", Describe(lamp.feet));
}

// 열 우선 행렬 m에 점 (x, y, z, 1)을 곱한다.
Vec3 TransformPoint(const std::array<float, 16>& m, float x, float y, float z)
{
    return {m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
            m[2] * x + m[6] * y + m[10] * z + m[14]};
}

void TestCamera()
{
    const PlayerPose pose = PoseAt(1.5f, 1.5f, -90.0f); // 동쪽을 봄
    const CameraMatrices camera = MakeCameraMatrices(pose, 1280, 720);
    const Vec3 eye = TransformPoint(camera.view, 1.5f, 1.55f, 1.5f);
    Report(Near(eye.x, 0.0f) && Near(eye.y, 0.0f) && Near(eye.z, 0.0f), "View는 눈 위치를 원점으로 옮김");

    const Vec3 ahead = TransformPoint(camera.view, 2.5f, 1.55f, 1.5f);
    Report(Near(ahead.x, 0.0f) && Near(ahead.y, 0.0f) && Near(ahead.z, -1.0f),
           "View에서 시선 방향 1 m 앞의 점은 (0, 0, -1)");

    const Vec3 above = TransformPoint(camera.view, 1.5f, 2.55f, 1.5f);
    Report(Near(above.y, 1.0f), "View에서 월드 위쪽은 화면 위쪽");

    Report(Near(camera.projection[11], -1.0f) && camera.projection[0] < camera.projection[5],
           "Projection은 원근 투영이고 가로 비율을 반영");

    // ②는 하늘을 그릴 때 view[12..14]를 0으로 지워 회전만 남긴다.
    std::array<float, 16> skyView = camera.view;
    skyView[12] = skyView[13] = skyView[14] = 0.0f;
    const Vec3 skyAhead = TransformPoint(skyView, 1.0f, 0.0f, 0.0f);
    Report(Near(skyAhead.x, 0.0f) && Near(skyAhead.y, 0.0f) && Near(skyAhead.z, -1.0f),
           "이동 성분을 지운 하늘용 view도 시선 방향(동쪽)을 화면 정면으로 둠");
}

// main이 탈출 카메라를 검증할 때 호출한다. 출구별 바깥 방향을 월드 좌표의 기준 벡터로 설정한다.
// 통과 직후, 상승 도중, 결과 화면 전환과 이후의 View를 계산한다(CG_07 10~18쪽, Prac04 19~24쪽).
void TestEscapeCamera()
{
    struct ExitDirection {
        Wall side;
        Vec3 outward;
    };
    constexpr std::array<ExitDirection, 4> directions{{
        {North, {0.0f, 0.0f, -1.0f}},
        {East,  {1.0f, 0.0f,  0.0f}},
        {South, {0.0f, 0.0f,  1.0f}},
        {West,  {-1.0f, 0.0f, 0.0f}},
    }};
    PlayerPose crossing = PoseAt(4.5f, 4.5f, 179.0f);
    crossing.feet.y = 0.5f;
    crossing.pitchDegrees = -16.0f;
    crossing.verticalVelocity = -0.35f;

    bool sameCrossing = true;
    bool outwardAndUp = true;
    bool cameraAligned = true;
    bool keepsDrifting = true;
    for (const ExitDirection& direction : directions) {
        const PlayerPose start = MakeEscapeCameraPose(crossing, direction.side, 0.0f);
        const PlayerPose rising = MakeEscapeCameraPose(crossing, direction.side, 1.5f);
        const PlayerPose end = MakeEscapeCameraPose(crossing, direction.side, 3.0f);
        const PlayerPose drift = MakeEscapeCameraPose(crossing, direction.side, 4.0f);
        const float travelledX = end.feet.x - start.feet.x;
        const float travelledZ = end.feet.z - start.feet.z;

        sameCrossing = sameCrossing && start.feet.x == crossing.feet.x && start.feet.y == crossing.feet.y &&
                       start.feet.z == crossing.feet.z && start.yawDegrees == crossing.yawDegrees &&
                       start.pitchDegrees == crossing.pitchDegrees && start.verticalVelocity == crossing.verticalVelocity;
        outwardAndUp = outwardAndUp && rising.feet.y > start.feet.y &&
                       end.feet.y - start.feet.y > 7.0f && end.feet.y > rising.feet.y &&
                       Near(travelledX, direction.outward.x * 8.5f) &&
                       Near(travelledZ, direction.outward.z * 8.5f) && end.pitchDegrees > 25.0f;
        keepsDrifting = keepsDrifting && drift.feet.y > end.feet.y &&
                        drift.feet.y - end.feet.y < 0.5f &&
                        Near(drift.feet.x, end.feet.x) && Near(drift.feet.z, end.feet.z);

        const CameraMatrices camera = MakeCameraMatrices(end, 1280, 720);
        const Vec3 eye = EyePosition(end);
        const Vec3 outwardInView = TransformPoint(camera.view, eye.x + direction.outward.x,
                                                 eye.y, eye.z + direction.outward.z);
        cameraAligned = cameraAligned && Near(outwardInView.x, 0.0f) &&
                        outwardInView.y < 0.0f && outwardInView.z < -0.7f;
    }
    Report(sameCrossing, "네 방향 모두 통과 시점의 자세에서 탈출 연출 시작");
    Report(Near(EscapeCameraDurationSeconds, 3.0f) && outwardAndUp && cameraAligned,
           "3초에 걸쳐 각 출구 바깥으로 상승하고 카메라는 바깥 위를 바라봄");
    Report(keepsDrifting, "결과 화면 전환 뒤에도 수평 이동 없이 천천히 부유");

    const PlayerPose throughSouth = MakeEscapeCameraPose(crossing, South, 1.5f);
    const CameraMatrices midpoint = MakeCameraMatrices(throughSouth, 1280, 720);
    const Vec3 eye = EyePosition(throughSouth);
    const Vec3 southInView = TransformPoint(midpoint.view, eye.x, eye.y, eye.z + 1.0f);
    Report(std::fabs(southInView.x) < 0.02f && southInView.z < -0.95f,
           "yaw ±180도 경계에서도 남쪽으로 짧게 회전");
}

}

// 운영체제가 시작한 검사 프로그램에서 고정 미로와 입력·카메라 검사를 실행한 뒤 종료 코드를 반환한다.
int main()
{
#ifdef _WIN32
    // 한국어 결과를 콘솔에 바르게 보이도록 출력 코드 페이지를 UTF-8로 바꾼다.
    SetConsoleOutputCP(CP_UTF8);
#endif
    const MazeLayout layout = FixtureLayout();
    TestSpawnAndDirections(layout);
    TestMouse(layout);
    TestWalls(layout);
    TestDiagonalSpeed(layout);
    TestLamp(layout);
    TestExit(layout);
    TestInputState();
    TestJumpInput();
    TestLowGravityJump(layout);
    TestAirborneCollision(layout);
    TestCamera();
    TestEscapeCamera();

    std::cout << "\n결과: 통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
