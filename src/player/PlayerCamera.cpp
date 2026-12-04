// ③ 1인칭 카메라 행렬 계산. 사용법은 PlayerCamera.h 참고.

#include "player/PlayerCamera.h"

#include "player/PlayerMotion.h"

#include <cmath>

namespace prince {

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
