#pragma once

#include "shared/SceneTypes.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace prince::world {

// 북서쪽 상공의 달과 월드 방향광이 같은 단위 방향을 사용한다.
inline constexpr Vec3 MoonDirection{-0.36f, 0.78f, -0.51f};

struct SpaceTextures {
    unsigned int nebula = 0;
    std::array<unsigned int, 4> planets{};
};

// 월드의 텍스처 준비 단계가 호출한다. 현재 WGL 컨텍스트에 절차적 RGB 이미지를 올린다.
bool UploadProceduralTexture(int width, int height, const std::vector<std::uint8_t>& pixels,
                             bool repeatVertical, unsigned int& texture, std::string& error);

// WorldRenderer::LoadTextures가 배경의 성운과 네 천체 텍스처를 한 번씩 준비한다.
bool GenerateSpaceTextures(SpaceTextures& textures, std::string& error);

// WorldRenderer의 초기화가 실패했을 때 같은 WGL 컨텍스트에서 생성 중인 텍스처를 정리한다.
void DeleteSpaceTextures(SpaceTextures& textures);

// WorldRenderer::Draw의 첫 패스에서, 카메라 회전만 적용해 성운·별·천체를 그린다.
void DrawSpaceSky(const CameraMatrices& camera, unsigned int backdrop, const SpaceTextures& textures);

}
