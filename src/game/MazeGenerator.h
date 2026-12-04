#pragma once

#include "shared/SceneTypes.h"

#include <cstdint>
#include <optional>

namespace prince {

// 인자를 주지 않고 실행할 때 재현할 기본 미로 시드다.
inline constexpr std::uint32_t DefaultMazeSeed = 1;

// 앱이 기본값이나 --seed로 시작할 때 seed를 받아 6×6 벽과 객체를 만든다.
// 열린 통로 거리로 시작점·가로등과 수집품의 이격·탐색 범위를 정한다.
// 도달성 검증이 실패하거나 수집품 후보 셀이 부족하면 값을 반환하지 않는다.
[[nodiscard]] std::optional<MazeLayout> GenerateMazeLayout(std::uint32_t seed);

// 앱이 --fixture를 받으면 호출한다. 팀 공용 maze-fixture.txt와 같은 3×3 통로와 객체를 구성한다.
[[nodiscard]] MazeLayout MakeFixtureMazeLayout();

}
