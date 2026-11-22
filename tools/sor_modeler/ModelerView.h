#pragma once

#include "SorMesh.h"
#include "shared/MeshData.h"

#include <vector>

namespace prince {

// 모델러 화면 한 장을 그리는 데 필요한 값이다. 그리기 코드는 이 값을 읽기만 하고 바꾸지 않는다.
struct ModelerViewState {
    const std::vector<ProfilePoint>* profile = nullptr;  // 왼쪽 2D 화면에 그릴 프로파일
    const MeshData* mesh = nullptr;                      // 오른쪽 3D 화면에 그릴 회전체 메시
    unsigned meshVersion = 0;   // 메시를 새로 만들 때마다 1씩 올린다. 디스플레이 리스트를 다시 만들 때 쓴다.
    float yawDegrees = 0.0f;    // 3D 미리보기를 Y축으로 돌려 보는 각도(도)
    bool showWireframe = true;  // 삼각형 경계선을 겹쳐 그려 분할 수가 보이게 한다.
};

// 창 왼쪽 40%에 2D 프로파일 편집 화면을, 오른쪽 60%에 조명을 켠 3D 미리보기를 그린다.
void DrawModelerView(int width, int height, const ModelerViewState& state);

}
