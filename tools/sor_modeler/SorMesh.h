#pragma once

#include "shared/MeshData.h"

#include <string>
#include <vector>

namespace prince {

// 모델러에서 편집하는 2D 프로파일 점이다. 회전축은 Y축이고 단위는 미터다.
struct ProfilePoint {
    float radius = 0.0f;  // 회전축(Y축)까지의 거리 r. 0이면 축 위의 점이다.
    float height = 0.0f;  // 바닥(y = 0)으로부터의 높이 y
};

// 회전 각도 간격이 규격에 맞는지 확인한다.
// docs/data/mesh-format.md: 360의 약수이고, 둘레가 최소 3분할(간격 120도 이하)이어야 한다.
bool IsValidSorStep(int stepDegrees);

// 프로파일을 Y축으로 stepDegrees 간격씩 돌려 위치·삼각형 인덱스·단위 법선을 가진 메시를 만든다.
// 성공하면 mesh를 새 메시로 바꾸고 true를 돌려준다.
// 입력이 잘못되면 mesh는 그대로 두고 error에 이유(한국어)를 쓴 뒤 false를 돌려준다.
bool BuildSorMesh(const std::vector<ProfilePoint>& profile, int stepDegrees, MeshData& mesh,
                  std::string& error);

}
