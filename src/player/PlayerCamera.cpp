// ③ 1인칭 카메라 행렬 계산. 사용법은 PlayerCamera.h 참고.

#include "player/PlayerCamera.h"

#include "player/PlayerMotion.h"

#include <algorithm>
#include <cmath>

namespace prince {

// ④가 GameSession의 탈출 확정 이벤트 뒤 매 프레임 호출한다. 통과 프레임의 카메라 자세와
// YawFacing·ForwardOnFloor의 출구 방향에서 시작한다. 첫 프레임(elapsedSeconds=0)은
// 기존 자세를 그대로 반환하고, 이후 바깥쪽으로 이동·상승하고 위를 바라보게 보간한다.
// 결과 UI가 뜬 뒤에는 작은 상하 부유만 계속한다. CG_Prac04_OpenGL_Callback02 19~24쪽의
// 시간 기반 애니메이션, CG_04_GeometricTransformations 39~48쪽의 이동·회전을 활용한다.
PlayerPose MakeEscapeCameraPose(const PlayerPose& crossingPose, Wall exitSide, float elapsedSeconds)
{
    if (elapsedSeconds <= 0.0f) {
        return crossingPose;
    }

    constexpr float travel = 8.5f;    // 출구 바깥으로 이동할 거리(m)다.
    constexpr float rise = 8.0f;      // 미로 외벽 너머 우주를 보도록 올라갈 높이(m)다.
    constexpr float skyPitch = 34.0f; // 우주를 향한 최종 시선 고도(도)다.
    const float t = std::min(elapsedSeconds / EscapeCameraDurationSeconds, 1.0f);
    const float eased = t * t * (3.0f - 2.0f * t); // 출발과 도착의 변화 속도를 0으로 완화한다.
    const float coast = std::max(0.0f, elapsedSeconds - EscapeCameraDurationSeconds);
    const float drift = 0.22f * (1.0f - std::cos(0.9f * coast)); // 결과 화면의 느린 상하 이동이다.
    const float exitYaw = YawFacing(exitSide);
    const float yawChange = std::remainder(exitYaw - crossingPose.yawDegrees, 360.0f);
    const Vec3 outward = ForwardOnFloor(exitYaw);

    PlayerPose pose = crossingPose;
    pose.feet.x += outward.x * travel * eased;
    pose.feet.y += rise * eased + drift;
    pose.feet.z += outward.z * travel * eased;
    pose.yawDegrees = std::remainder(crossingPose.yawDegrees + yawChange * eased, 360.0f);
    pose.pitchDegrees += (skyPitch - crossingPose.pitchDegrees) * eased;
    pose.verticalVelocity = 0.0f;
    return pose;
}

// ④가 StepPlayer 또는 MakeEscapeCameraPose로 렌더 자세를 구한 뒤 매 프레임 호출한다.
// EyePosition과 창 크기로 ②의 glLoadMatrixf에 전달할 열 우선 View·Projection 행렬을 계산한다.
// CG_07_3DViewingSystem 10~18·30~36쪽, CG_Prac06_ModelView_In_OpenGL 13~14쪽,
// CG_Prac07_Projection_OpenGL 4~8쪽의 카메라 기저·gluLookAt·원근 절두체 계산을 적용한다.
CameraMatrices MakeCameraMatrices(const PlayerPose& pose, int width, int height,
                                  const CameraSettings& settings)
{
    constexpr float Pi = 3.14159265358979f;
    const float yaw = pose.yawDegrees * Pi / 180.0f;
    const float pitch = pose.pitchDegrees * Pi / 180.0f;
    const float sinYaw = std::sin(yaw);
    const float cosYaw = std::cos(yaw);
    const float sinPitch = std::sin(pitch);
    const float cosPitch = std::cos(pitch);

    // 카메라의 세 축을 월드 좌표로 구한다.
    //   f(시선)  : 바닥 위 정면 방향(-sin yaw, 0, -cos yaw)을 pitch만큼 위아래로 기울인 벡터
    //   s(오른쪽): 바닥과 평행한 오른쪽 방향. pitch와 무관하다.
    //   u(위쪽)  : s × f. 시선을 위로 들면 함께 뒤로 기운다.
    // yaw=0, pitch=0이면 f=(0,0,-1), s=(1,0,0), u=(0,1,0)이다.
    const Vec3 f{-sinYaw * cosPitch, sinPitch, -cosYaw * cosPitch};
    const Vec3 s{cosYaw, 0.0f, -sinYaw};
    const Vec3 u{sinYaw * sinPitch, cosPitch, cosYaw * sinPitch};
    const Vec3 eye = EyePosition(pose);

    // View 행렬: 월드 좌표를 "눈이 원점, 시선이 -Z"인 카메라 좌표로 바꾼다.
    // gluLookAt과 같은 형태로, 회전 부분의 행은 s, u, -f이고 마지막 열은 눈 위치를 원점으로 옮기는 이동이다.
    //   [ s.x  s.y  s.z  -s·eye ]
    //   [ u.x  u.y  u.z  -u·eye ]
    //   [-f.x -f.y -f.z   f·eye ]
    //   [  0    0    0     1    ]
    // OpenGL 배열은 열 우선이라 m[열 * 4 + 행] 순서로 저장한다.
    CameraMatrices camera;
    auto& v = camera.view;
    v[0] = s.x;  v[4] = s.y;  v[8] = s.z;   v[12] = -(s.x * eye.x + s.y * eye.y + s.z * eye.z);
    v[1] = u.x;  v[5] = u.y;  v[9] = u.z;   v[13] = -(u.x * eye.x + u.y * eye.y + u.z * eye.z);
    v[2] = -f.x; v[6] = -f.y; v[10] = -f.z; v[14] = f.x * eye.x + f.y * eye.y + f.z * eye.z;
    v[15] = 1.0f;

    // Projection 행렬: gluPerspective와 같은 원근 투영이다.
    // 프로젝트가 glu32를 링크하지 않아 직접 계산한다.
    //   focal = 1 / tan(세로 시야각 / 2). 가로는 창 비율(aspect)로 나눠 화면이 늘어나지 않게 한다.
    //   p[10], p[14]는 near~far 사이의 깊이를 -1~1로 옮기고, p[11] = -1은 원근 나눗셈(w = -z)을 만든다.
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    const float focal = 1.0f / std::tan(settings.fovYDegrees * Pi / 360.0f);
    const float n = settings.nearPlane;
    const float farPlane = settings.farPlane;
    auto& p = camera.projection;
    p[0] = focal / aspect;
    p[5] = focal;
    p[10] = (farPlane + n) / (n - farPlane);
    p[11] = -1.0f;
    p[14] = 2.0f * farPlane * n / (n - farPlane);
    return camera;
}

}
