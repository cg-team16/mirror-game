#pragma once

#include "shared/MeshIo.h"
#include "shared/SceneTypes.h"

#include <array>
#include <cstddef>
#include <filesystem>

namespace prince {

struct ModelLoadFailure {
    std::filesystem::path file;
    MeshIoError meshError;
};

class WorldRenderer {
public:
    [[nodiscard]] bool LoadModels(const std::filesystem::path& assetFolder,
                                  ModelLoadFailure& failure);

    [[nodiscard]] const MeshData& Model(ModelId id) const
    {
        return models_[static_cast<std::size_t>(id)];
    }

    void Draw(const SceneView& scene, const CameraMatrices& camera,
              int width, int height) const;

private:
    std::array<MeshData, 4> models_;
};

}
