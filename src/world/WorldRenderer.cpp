#include "world/WorldRenderer.h"

#include <utility>

namespace prince {

bool WorldRenderer::LoadModels(const std::filesystem::path& assetFolder,
                               ModelLoadFailure& failure)
{
    static const std::array<std::filesystem::path, 4> files = {
        "models/rose.dat", "models/star.dat", "models/hat.dat", "models/lamp.dat"};

    std::array<MeshData, 4> loaded;
    for (std::size_t i = 0; i < files.size(); ++i) {
        failure = {};
        failure.file = files[i];
        if (!LoadMeshFile(assetFolder / files[i], loaded[i], failure.meshError)) {
            return false;
        }
    }

    models_ = std::move(loaded);
    failure = {};
    return true;
}

}
