#pragma once

#include "shared/SceneTypes.h"

#include <string>

namespace prince::world {

// 월드 초기화가 호출한다. 원통형 UV에 쓸 흑백 브러시 텍스처를 만든다.
bool GenerateBrushedTexture(unsigned int& texture, std::string& error);

// WorldRenderer가 View를 적용한 직후 호출한다. 달, 가로등, 열린 출구의 광원을 설정한다.
void ConfigureSceneLights(const SceneView& scene);

// 월드의 불투명 패스가 현재 표면을 그리기 직전에 호출한다.
void ApplyMaterial(const Vec3& color, float shininess, float reflectivity, const Vec3& emission = {});

// WorldRenderer가 모델의 TRS를 적용한 상태에서 호출한다. .dat 가로등에 금속과 발광 유리를 입힌다.
void DrawLamp(const MeshData& model, unsigned int texture);

// WorldRenderer가 미로 벽과 객체를 그린 뒤 호출한다. SceneView의 출구 경계에 문을 배치한다.
void DrawGate(const SceneView& scene, unsigned int texture);

// WorldRenderer가 불투명 표면을 다 그린 뒤 호출한다. 가로등과 열린 출구의 빛 번짐을 합성한다.
void DrawLightEffects(const SceneView& scene, const CameraMatrices& camera);

}
