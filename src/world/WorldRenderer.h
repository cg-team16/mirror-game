#pragma once

#include "shared/MeshIo.h"
#include "shared/SceneTypes.h"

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
    [[nodiscard]] bool LoadModels(const std::filesystem::path& assetFolder,
                                  ModelLoadFailure& failure);
    // OpenGL 컨텍스트가 현재 스레드에 연결된 뒤 호출한다.
    [[nodiscard]] bool LoadTextures(const std::filesystem::path& assetFolder,
                                    TextureLoadFailure& failure);

    [[nodiscard]] const MeshData& Model(ModelId id) const
    {
        return models_[static_cast<std::size_t>(id)];
    }

    void Draw(const SceneView& scene, const CameraMatrices& camera,
              int width, int height) const;

private:
    std::array<MeshData, 4> models_;
    // 세 텍스처는 OpenGL 컨텍스트가 만들어진 뒤 함께 업로드한다.
    unsigned int floorTexture_ = 0;
    unsigned int wallTexture_ = 0;
    unsigned int skyTexture_ = 0;
};

}
