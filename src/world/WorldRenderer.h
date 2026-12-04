#pragma once

#include "shared/MeshIo.h"
#include "shared/SceneTypes.h"
#include "world/WorldSky.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>

namespace prince {

struct ModelLoadFailure {
    std::filesystem::path file;
    MeshIoError meshError;
};

struct TextureLoadFailure {
    std::filesystem::path file;
    std::string message;
};

class WorldRenderer {
public:
    // 게임 진입점이 EXE의 assets 경로를 찾은 뒤 호출한다. 네 SOR 파일을 함께 준비한다.
    [[nodiscard]] bool LoadModels(const std::filesystem::path& assetFolder,
                                  ModelLoadFailure& failure);
    // 첫 WGL 프레임에서 GameApp이 호출한다. BMP와 절차 재질을 같은 컨텍스트에 올린다.
    [[nodiscard]] bool LoadTextures(const std::filesystem::path& assetFolder,
                                    TextureLoadFailure& failure);

    // 메시의 배치·테스트가 로드된 공용 모델을 확인할 때 호출한다. enum을 배열 인덱스로 쓴다.
    [[nodiscard]] const MeshData& Model(ModelId id) const
    {
        return models_[static_cast<std::size_t>(id)];
    }

    // GameApp의 프레임 콜백에서 호출한다. 최신 카메라·잠금·수집 상태를 픽셀로 반영한다.
    void Draw(const SceneView& scene, const CameraMatrices& camera,
              int width, int height) const;

private:
    std::array<MeshData, 4> models_;
    // 파일 텍스처와 절차 텍스처는 WGL 컨텍스트가 만들어진 뒤 함께 업로드한다.
    unsigned int floorTexture_ = 0;
    unsigned int wallTexture_ = 0;
    unsigned int skyTexture_ = 0;
    unsigned int brushedTexture_ = 0;
    world::SpaceTextures spaceTextures_;
};

}
