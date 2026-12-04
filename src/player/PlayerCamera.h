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

// 자세와 창 크기(픽셀)로 View·Projection 행렬을 만든다. height가 0이면 비율을 1로 본다.
CameraMatrices MakeCameraMatrices(const PlayerPose& pose, int width, int height,
                                  const CameraSettings& settings = {});

}
