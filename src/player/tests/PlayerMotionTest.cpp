// ③ 플레이어 이동·충돌·카메라(src/player) 검사 프로그램이다.
// docs/data/examples/maze-fixture.txt의 3×3 고정 미로로 벽, 가로등, 잠긴·열린 출구, 큰 프레임,
// 마우스 부호와 입력 상태 초기화를 확인한다.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "player/PlayerCamera.h"
#include "player/PlayerMotion.h"

#include <array>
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
            Report(false, "발 높이는 항상 0");
            return;
        }
    }
    Report(true, "발 높이는 항상 0");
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

}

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
    TestCamera();

    std::cout << "\n결과: 통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
