#pragma once

#include "ProfileViewport.h"
#include "SorMesh.h"
#include "shared/MeshData.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace prince {

// 모델러 화면 한 장을 그리는 데 필요한 값이다. 그리기 코드는 이 값을 읽기만 하고 바꾸지 않는다.
struct ModelerViewState {
    const std::vector<ProfilePoint>* profile = nullptr;  // 왼쪽 2D 화면에 그릴 프로파일
    const MeshData* mesh = nullptr;                      // 오른쪽 3D 화면에 그릴 회전체 메시
    unsigned meshVersion = 0;   // 메시를 새로 만들 때마다 1씩 올린다. 디스플레이 리스트를 다시 만들 때 쓴다.
    float yawDegrees = 0.0f;    // 3D 미리보기를 Y축으로 돌려 보는 각도(도)
    bool showWireframe = false; // 삼각형 경계선을 겹쳐 그려 분할 수가 보이게 한다.
    bool showLighting = true;   // 정점 법선을 써서 조명과 음영을 그린다.
    const ProfileViewport* profileViewport = nullptr;  // 클릭 판정과 공유하는 2D 투영
    std::optional<std::size_t> selectedPoint;           // 편집 화면에서 강조할 점
};

// 상하 조작 영역 사이에 2D 프로파일(40%)과 3D 미리보기(60%)를 그린다.
void DrawModelerView(int width, int height, int top, int bottom, const ModelerViewState& state);

}
