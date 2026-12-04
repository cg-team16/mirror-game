#pragma once

#include "shared/SceneTypes.h"

#include <cstdint>
#include <optional>

namespace prince {

// 인자를 주지 않고 실행할 때 재현할 기본 미로 시드다.
inline constexpr std::uint32_t DefaultMazeSeed = 1;

// seed로 5×5 미로의 벽과 객체 배치를 만든다. 도달 가능성 검증에 실패하면 값을 반환하지 않는다.
[[nodiscard]] std::optional<MazeLayout> GenerateMazeLayout(std::uint32_t seed);

// 팀 공용 maze-fixture.txt의 3×3 미로와 같은 벽, 입출구, 객체를 메모리에서 구성한다.
[[nodiscard]] MazeLayout MakeFixtureMazeLayout();

}
