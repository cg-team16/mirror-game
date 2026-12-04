// ③ 1인칭 카메라
//
// 플레이어 자세(발 위치·yaw·pitch)로 View 행렬, 창 크기로 원근 Projection 행렬을 만든다.
// 결과는 ②와 함께 쓰는 공용 CameraMatrices(shared/SceneTypes.h)이며,
// ②의 WorldRenderer::Draw(scene, camera, width, height)에 그대로 넘긴다.
//
//   CameraMatrices camera = MakeCameraMatrices(pose, width, height);
//   worldRenderer.Draw(sceneView, camera, width, height);
//
// 두 행렬은 OpenGL과 같은 열 우선(column-major) 4×4 배열이라 glLoadMatrixf에 바로 넣을 수 있다.
// ②는 하늘을 그릴 때 view[12..14](이동 성분)를 0으로 지워 회전만 적용한다.

#pragma once

#include "shared/SceneTypes.h"

namespace prince {

// 원근 투영 설정값.
struct CameraSettings {
    float fovYDegrees = 70.0f; // 세로 시야각(도). 클수록 넓게 보인다.
    float nearPlane = 0.05f;   // 이보다 가까운 물체는 잘린다(m). 벽에 붙어도 벽이 잘리지 않을 만큼 작게 둔다.
    float farPlane = 200.0f;   // 이보다 먼 물체는 잘린다(m). ②의 하늘 구(반지름 40 m)보다 크게 둔다.
};

// ④가 탈출 후 결과 화면을 표시하기까지 사용하는 카메라 상승 시간(초)이다.
inline constexpr float EscapeCameraDurationSeconds = 3.0f;

// ④가 열린 출구 통과 직후부터 매 프레임 호출한다. 통과 자세와 미로의 출구 방향을 받아
// elapsedSeconds 동안 시점이 바깥쪽 위로 이동하게 한다. 결과 화면에서도 같은 시계를 전달한다.
PlayerPose MakeEscapeCameraPose(const PlayerPose& crossingPose, Wall exitSide, float elapsedSeconds);

// ④가 정상 플레이나 탈출 자세를 얻은 뒤 호출한다. 주어진 자세와 창 크기(픽셀)로
// 월드 렌더러가 읽을 View·Projection 행렬을 만든다. height가 0이면 비율을 1로 본다.
CameraMatrices MakeCameraMatrices(const PlayerPose& pose, int width, int height,
                                  const CameraSettings& settings = {});

}
