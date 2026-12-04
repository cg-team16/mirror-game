// ③ 플레이어 이동·충돌 구현. 사용법은 PlayerMotion.h 참고.
//
// 충돌의 기본 아이디어
//   위에서 내려다보면 플레이어는 반지름 PlayerRadius(0.25 m)인 원이다.
//   벽은 셀 경계선 위에 놓인 두께 WallThickness(0.2 m)짜리 직사각형, 가로등은 원이다.
//   먼저 원하는 방향으로 조금 움직여 보고, 원이 벽이나 가로등에 파고들었으면 파고든 만큼 바깥으로 밀어낸다.
//   그래서 벽 경계선에서 0.35 m(벽 반두께 0.1 + 몸 반지름 0.25) 앞에서 멈춘다.

#include "player/PlayerMotion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace prince {

namespace {

constexpr float Pi = 3.14159265358979f;

// Win32 가상 키 코드. windows.h 없이도 이 파일을 빌드·검사할 수 있도록 값을 직접 적는다.
constexpr int KeyW = 0x57;
constexpr int KeyA = 0x41;
constexpr int KeyS = 0x53;
constexpr int KeyD = 0x44;
constexpr int KeyLeft = 0x25;
constexpr int KeyUp = 0x26;
constexpr int KeyRight = 0x27;
constexpr int KeyDown = 0x28;
constexpr int KeySpace = 0x20;

// 한 셀의 네 방향 벽을 차례로 검사할 때 쓴다.
constexpr Wall AllSides[] = {North, East, South, West};

// 바닥 평면(XZ)의 축 정렬 직사각형. 벽 하나의 바닥 면적을 나타낸다.
struct Box {
    float minX;
    float minZ;
    float maxX;
    float maxZ;
};

float ToRadians(float degrees)
{
    return degrees * Pi / 180.0f;
}

// 각도를 [-180, 180) 범위로 맞춘다. 마우스로 계속 돌려도 yaw 값이 한없이 커지지 않게 한다.
float WrapDegrees(float degrees)
{
    float wrapped = std::fmod(degrees + 180.0f, 360.0f);
    if (wrapped < 0.0f) {
        wrapped += 360.0f;
    }
    return wrapped - 180.0f;
}

// (row, col) 셀의 side 방향에 벽 비트가 있는지 본다.
// 미로 바깥 셀이나 배열 크기가 맞지 않는 경우는 벽이 없는 것으로 본다(열린 출구 밖으로 나갈 수 있게).
bool HasWall(const MazeGrid& grid, int row, int col, Wall side)
{
    if (row < 0 || col < 0 || row >= grid.rows || col >= grid.cols) {
        return false;
    }
    // 벽 배열은 행 우선: walls[row * cols + col]
    const std::size_t index = static_cast<std::size_t>(row) * static_cast<std::size_t>(grid.cols)
        + static_cast<std::size_t>(col);
    if (index >= grid.walls.size()) {
        return false;
    }
    return (grid.walls[index] & side) != 0;
}

// 이 경계를 지나갈 수 없는지 판단한다. 실제 벽이거나, 아직 잠긴 출구면 막힌 것이다.
bool IsClosed(const MazeLayout& layout, int row, int col, Wall side, bool exitUnlocked)
{
    if (HasWall(layout.grid, row, col, side)) {
        return true;
    }
    // 출구 자리에는 벽 비트가 없지만, 아이템 3개를 모으기 전에는 벽처럼 막는다(ADR 002).
    return !exitUnlocked && row == layout.exitCell.row && col == layout.exitCell.col
        && side == layout.exitSide;
}

// (row, col) 셀의 side 방향 벽이 차지하는 바닥 사각형을 구한다.
// 벽은 셀 경계선을 중심으로 양쪽에 반두께(0.1 m)씩 두껍다.
// ② WorldRenderer의 DrawNorthWall·DrawWestWall 등과 같은 범위라서 화면에 보이는 벽과 충돌 위치가 일치한다.
// 길이 방향은 셀 한 변(CellSize)만큼이고 양 끝을 늘리지 않는다.
Box WallBox(int row, int col, Wall side)
{
    const float half = WallThickness * 0.5f;
    // 셀의 네 경계선 좌표. 셀 (row, col)은 x가 [col*3, (col+1)*3], z가 [row*3, (row+1)*3]인 칸이다.
    const float x0 = static_cast<float>(col) * CellSize;
    const float x1 = static_cast<float>(col + 1) * CellSize;
    const float z0 = static_cast<float>(row) * CellSize;
    const float z1 = static_cast<float>(row + 1) * CellSize;
    switch (side) {
    case North: // 북쪽(-Z) 경계선 z = z0
        return {x0, z0 - half, x1, z0 + half};
    case South: // 남쪽(+Z) 경계선 z = z1
        return {x0, z1 - half, x1, z1 + half};
    case West: // 서쪽(-X) 경계선 x = x0
        return {x0 - half, z0, x0 + half, z1};
    case East: // 동쪽(+X) 경계선 x = x1
    default:
        return {x1 - half, z0, x1 + half, z1};
    }
}

// 플레이어 원(중심 feet, 반지름 radius)이 사각형에 파고들었으면 바깥으로 밀어낸다.
void PushOutOfBox(Vec3& feet, const Box& box, float radius)
{
    // 사각형 안에서 원 중심과 가장 가까운 점을 구한다(중심 좌표를 사각형 범위로 잘라낸 점).
    const float closestX = std::clamp(feet.x, box.minX, box.maxX);
    const float closestZ = std::clamp(feet.z, box.minZ, box.maxZ);
    const float dx = feet.x - closestX;
    const float dz = feet.z - closestZ;
    const float distanceSquared = dx * dx + dz * dz;

    // 가장 가까운 점까지 거리가 반지름 이상이면 닿지 않은 것이다.
    if (distanceSquared >= radius * radius) {
        return;
    }

    // 원 중심이 사각형 밖에 있으면: 가장 가까운 점에서 멀어지는 방향으로 (반지름 - 거리)만큼 민다.
    // 모서리에 닿으면 대각선 방향으로 밀려 둥글게 미끄러진다.
    if (distanceSquared > 1e-12f) {
        const float distance = std::sqrt(distanceSquared);
        const float scale = (radius - distance) / distance;
        feet.x += dx * scale;
        feet.z += dz * scale;
        return;
    }

    // 원 중심이 사각형 안에 들어가 버렸으면: 네 변 중 가장 가까운 쪽으로 빼낸다.
    // (작은 구간으로 나눠 움직이므로 보통은 일어나지 않는 안전장치다.)
    const float toMinX = feet.x - box.minX + radius;
    const float toMaxX = box.maxX - feet.x + radius;
    const float toMinZ = feet.z - box.minZ + radius;
    const float toMaxZ = box.maxZ - feet.z + radius;
    const float smallest = std::min({toMinX, toMaxX, toMinZ, toMaxZ});
    if (smallest == toMinX) {
        feet.x -= toMinX;
    } else if (smallest == toMaxX) {
        feet.x += toMaxX;
    } else if (smallest == toMinZ) {
        feet.z -= toMinZ;
    } else {
        feet.z += toMaxZ;
    }
}

// 원기둥 장애물(가로등) 중심에서 minDistance보다 가까우면 그 거리까지 바깥으로 밀어낸다.
// minDistance = 가로등 충돌 반경 + 플레이어 반경
void PushOutOfCircle(Vec3& feet, float centerX, float centerZ, float minDistance)
{
    const float dx = feet.x - centerX;
    const float dz = feet.z - centerZ;
    const float distanceSquared = dx * dx + dz * dz;
    if (distanceSquared >= minDistance * minDistance) {
        return;
    }
    // 중심이 정확히 겹치면 방향을 알 수 없으므로 +X(동쪽)로 밀어낸다.
    if (distanceSquared <= 1e-12f) {
        feet.x = centerX + minDistance;
        return;
    }
    // 중심에서 발 쪽으로 향하는 방향은 유지하고, 거리만 minDistance로 늘린다.
    const float distance = std::sqrt(distanceSquared);
    const float scale = minDistance / distance;
    feet.x = centerX + dx * scale;
    feet.z = centerZ + dz * scale;
}

// 현재 발 위치 주변의 벽·잠긴 출구·가로등과의 겹침을 모두 풀어 준다.
void ResolveCollisions(Vec3& feet, const MazeLayout& layout, bool exitUnlocked)
{
    // 한 벽에서 밀려난 위치가 옆 벽에 다시 걸릴 수 있어(구석 등) 몇 번 반복한다.
    for (int pass = 0; pass < 3; ++pass) {
        // 발이 있는 셀과 그 주변 3×3 셀의 벽만 검사한다. 미로가 커져도 계산량이 늘지 않는다.
        const int row = static_cast<int>(std::floor(feet.z / CellSize));
        const int col = static_cast<int>(std::floor(feet.x / CellSize));
        for (int r = row - 1; r <= row + 1; ++r) {
            for (int c = col - 1; c <= col + 1; ++c) {
                for (Wall side : AllSides) {
                    if (IsClosed(layout, r, c, side, exitUnlocked)) {
                        PushOutOfBox(feet, WallBox(r, c, side), PlayerRadius);
                    }
                }
            }
        }
        // 가로등은 ④가 배율을 반영해 넣어 준 solidRadius를 그대로 쓴다.
        // 장미·별·모자(수집품)는 solidRadius가 0이라 막지 않는다. 수집 판정은 ④가 한다.
        for (const ObjectInstance& object : layout.objects) {
            if (object.role == ObjectRole::LampObstacle && object.solidRadius > 0.0f) {
                PushOutOfCircle(feet, object.transform.position.x, object.transform.position.z,
                                object.solidRadius + PlayerRadius);
            }
        }
    }
}

// StepPlayer가 매 프레임 수평 충돌 전에 호출한다. 실제 경과 초 dt와 PlayerSettings의 중력·이륙
// 속도를 사용해 점프의 Y 위치를 계산한다. 지면에서 눌린 Space만 이륙에 반영하고, 착지한
// 프레임에는 높이·속도를 0으로 맞춘다. 후속 프레임과 ④의 점프 효과음 판정이 같은 높이를 읽는다.
void AdvanceVertical(PlayerPose& pose, bool jumpPressed, float dt, const PlayerSettings& settings)
{
    if (pose.feet.y <= 0.0f && pose.verticalVelocity <= 0.0f) {
        pose.feet.y = 0.0f;
        pose.verticalVelocity = jumpPressed ? settings.jumpSpeed : 0.0f;
    }

    if (dt <= 0.0f) {
        return;
    }

    // 등가속도 식 y += v·dt − g·dt²/2, v -= g·dt로 프레임률이 달라도 같은 궤적을 유지한다.
    pose.feet.y += (pose.verticalVelocity - 0.5f * settings.gravity * dt) * dt;
    pose.verticalVelocity -= settings.gravity * dt;
    if (pose.feet.y <= 0.0f) {
        pose.feet.y = 0.0f;
        pose.verticalVelocity = 0.0f;
    }
}

}

// ④의 입력 연결을 거쳐 OpenGlHost의 키 콜백이 이벤트마다 호출한다. 이동 키는 눌린 동안
// 유지하고 Space는 처음 눌렀을 때만 다음 StepPlayer에 전달할 점프 요청을 저장한다. Windows의
// 반복 메시지를 걸러 주는 Win32Input과 별개로 눌림 상태를 비교해 중복 점프 요청을 막는다.
// CG_Prac03_OpenGL_callback01 17~28쪽의 키보드 콜백 분리를 사용한다.
void PlayerInputState::OnKey(int virtualKey, bool pressed)
{
    switch (virtualKey) {
    case KeyW:
    case KeyUp:
        state_.forward = pressed;
        break;
    case KeyS:
    case KeyDown:
        state_.back = pressed;
        break;
    case KeyA:
    case KeyLeft:
        state_.left = pressed;
        break;
    case KeyD:
    case KeyRight:
        state_.right = pressed;
        break;
    case KeySpace:
        if (pressed && !spaceHeld_) {
            state_.jumpPressed = true;
        }
        spaceHeld_ = pressed;
        break;
    default:
        break;
    }
}

void PlayerInputState::OnMouseDelta(int dx, int dy)
{
    // 한 프레임 사이에 여러 번 들어올 수 있으므로 덮어쓰지 않고 더한다.
    state_.mouseDx += dx;
    state_.mouseDy += dy;
}

// OpenGlHost가 창의 포커스를 잃었을 때 ④의 콜백으로 호출한다. 키를 뗀 이벤트가 해당 창으로
// 오지 않을 수 있으므로 저장된 입력과 Space의 눌림 여부를 초기화해 다음 프레임의 이동을 막는다.
// CG_Prac03_OpenGL_callback01 17~28쪽에서처럼 이벤트와 프레임 입력을 분리한다.
void PlayerInputState::OnFocusLost()
{
    state_ = {};
    spaceHeld_ = false;
}

// ④가 StepPlayer를 부르기 직전에 호출한다. 입력 콜백이 저장한 이동 상태는 계속 유지하고,
// 이번 프레임에서만 쓸 마우스 이동량과 점프 요청은 반환한 뒤 비운다.
// CG_Prac03_OpenGL_callback01 17~28쪽의 콜백 입력을 프레임 단위 상태와 연결한다.
PlayerInput PlayerInputState::TakeFrameInput()
{
    const PlayerInput frame = state_;
    state_.mouseDx = 0;
    state_.mouseDy = 0;
    state_.jumpPressed = false;
    return frame;
}

// MakeSpawnPose와 MakeEscapeCameraPose가 시작 방향이나 출구 방향을 카메라 yaw로 바꿀 때 호출한다.
// SceneTypes.h의 방향과 오른손 좌표계를 따라, ForwardOnFloor가 실제 벽의 바깥쪽을 반환하게 한다.
// CG_04_GeometricTransformations 39~48쪽의 Y축 회전 방향을 따른다.
float YawFacing(Wall side)
{
    switch (side) {
    case North:
        return 0.0f;
    case West:
        return 90.0f;
    case South:
        return -180.0f;
    case East:
    default:
        return -90.0f;
    }
}

// ④가 플레이를 시작하거나 다시 시작할 때 MazeLayout의 입구 정보로 호출한다. 발을 셀 중앙,
// 수직 속도를 0에 두고 HasWall과 YawFacing으로 첫 열린 통로를 바라보는 자세를 돌려준다.
PlayerPose MakeSpawnPose(const MazeLayout& layout)
{
    PlayerPose pose;
    pose.feet = CellCenter(layout.entrance);
    // 북 → 동 → 남 → 서 순서로 처음 만나는 열린 방향을 바라본다.
    for (Wall side : AllSides) {
        if (!HasWall(layout.grid, layout.entrance.row, layout.entrance.col, side)) {
            pose.yawDegrees = YawFacing(side);
            break;
        }
    }
    return pose;
}

Vec3 ForwardOnFloor(float yawDegrees)
{
    // -Z 방향(0, 0, -1)을 Y축으로 yaw만큼 회전한 결과다.
    // yaw=0 → 북(0,0,-1), yaw=90 → 서(-1,0,0), yaw=-90 → 동(1,0,0)
    const float yaw = ToRadians(yawDegrees);
    return {-std::sin(yaw), 0.0f, -std::cos(yaw)};
}

Vec3 RightOnFloor(float yawDegrees)
{
    // +X 방향(1, 0, 0)을 Y축으로 yaw만큼 회전한 결과다. 정면에서 시계 방향으로 90도인 방향이다.
    const float yaw = ToRadians(yawDegrees);
    return {std::cos(yaw), 0.0f, -std::sin(yaw)};
}

// MakeCameraMatrices가 모든 월드 렌더 프레임에서 호출한다. StepPlayer나 탈출 연출이 넘긴
// 발 위치에 SceneTypes.h의 눈높이를 더해 점프·상승 중에 눈 위치도 함께 따라가게 한다.
// CG_07_3DViewingSystem 10~18쪽의 관찰 위치를 view 행렬 구성에 전달한다.
Vec3 EyePosition(const PlayerPose& pose)
{
    return {pose.feet.x, pose.feet.y + EyeHeight, pose.feet.z};
}

// ④가 플레이 중 매 프레임 TakeFrameInput 결과와 MazeLayout, 출구 잠금을 넘겨 호출한다.
// AdvanceVertical로 점프와 착지를 먼저 반영한 뒤, 이동이 있을 때만 짧은 XZ 구간으로 나눠
// ResolveCollisions를 실행한다. ④는 반환 자세의 발 위치에서 수집·탈출·점프 음향을 판정한다.
// CG_04_GeometricTransformations 3~7쪽의 방향 벡터 정규화와 CG_FinalProject 23쪽의 경계 도형
// 충돌 검사를 사용한다. 논리 충돌은 바닥 평면에서 검사하므로 점프로 잠긴 출구를 넘을 수 없다.
PlayerPose StepPlayer(const PlayerPose& previous, const PlayerInput& input, float deltaSeconds,
                      const MazeLayout& layout, bool exitUnlocked, const PlayerSettings& settings)
{
    PlayerPose pose = previous;

    // 1) 시선 회전
    // 프레임 사이에 모인 마우스 이동량을 한 번에 적용한다.
    // 마우스를 오른쪽(dx>0)으로 움직이면 오른쪽으로 돌아야 하는데, 양의 yaw가 왼쪽 회전이라 빼 준다.
    // 마우스를 아래(dy>0)로 움직이면 아래를 봐야 하는데, 양의 pitch가 위쪽이라 마찬가지로 빼 준다.
    pose.yawDegrees = WrapDegrees(pose.yawDegrees
                                  - static_cast<float>(input.mouseDx) * settings.degreesPerMouseUnit);
    pose.pitchDegrees = std::clamp(
        pose.pitchDegrees - static_cast<float>(input.mouseDy) * settings.degreesPerMouseUnit,
        -settings.maxPitchDegrees, settings.maxPitchDegrees);

    // 2) 이동 방향 정하기
    // 너무 긴 프레임은 상한으로 잘라 순간이동을 막는다.
    const float dt = std::clamp(deltaSeconds, 0.0f, settings.maxDeltaSeconds);
    AdvanceVertical(pose, input.jumpPressed, dt, settings);
    // 앞(+1)/뒤(-1), 오른쪽(+1)/왼쪽(-1). 반대 키를 같이 누르면 0이 되어 서로 상쇄된다.
    const float forwardAmount = (input.forward ? 1.0f : 0.0f) - (input.back ? 1.0f : 0.0f);
    const float sideAmount = (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
    if (dt <= 0.0f || (forwardAmount == 0.0f && sideAmount == 0.0f)) {
        return pose; // 수평 이동이 없어도 시선과 점프가 반영된 자세를 돌려준다.
    }

    // 위아래를 보고 있어도 바닥 위에서만 움직이도록 yaw만으로 방향을 정한다.
    const Vec3 forward = ForwardOnFloor(pose.yawDegrees);
    const Vec3 right = RightOnFloor(pose.yawDegrees);
    float moveX = forward.x * forwardAmount + right.x * sideAmount;
    float moveZ = forward.z * forwardAmount + right.z * sideAmount;
    // W+D처럼 대각선으로 누르면 벡터 길이가 √2가 되므로 1로 맞춰 같은 속도로 걷게 한다.
    const float length = std::sqrt(moveX * moveX + moveZ * moveZ);
    moveX /= length;
    moveZ /= length;

    // 3) 조금씩 움직이며 충돌 처리
    // 이번 프레임에 갈 거리를 maxStepMeters(0.1 m) 이하의 구간으로 나눈다.
    // 벽 두께(0.2 m)보다 작은 걸음으로만 움직이니 한 번에 벽 너머로 건너뛸 수 없다.
    const float distance = settings.walkSpeed * dt;
    const int steps = std::max(1, static_cast<int>(std::ceil(distance / settings.maxStepMeters)));
    const float stepLength = distance / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        // X와 Z를 따로 움직이고 각각 충돌을 푼다.
        // 벽에 비스듬히 부딪히면 막힌 축만 멈추고 다른 축은 계속 움직여 벽을 따라 미끄러진다.
        pose.feet.x += moveX * stepLength;
        ResolveCollisions(pose.feet, layout, exitUnlocked);
        pose.feet.z += moveZ * stepLength;
        ResolveCollisions(pose.feet, layout, exitUnlocked);
    }
    return pose;
}

}
