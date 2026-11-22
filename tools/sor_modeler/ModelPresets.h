#pragma once

#include "SorMesh.h"

#include <vector>

namespace prince {

// 게임에 들어갈 모델 하나의 프로파일과 만들기 설정이다.
// 치수 상한은 docs/data/README.md의 객체 치수 표를 따른다(원점은 바닥 접점 중심, 단위 m).
struct ModelPreset {
    const char* fileName;               // assets/models/에 저장할 파일 이름
    const wchar_t* displayName;         // 미리보기 기록과 안내 창에 쓰는 이름
    std::vector<ProfilePoint> profile;  // 회전시킬 프로파일 (반경 r, 높이 y)
    int stepDegrees;                    // 최종 회전 간격(도)
    SorOptions options;                 // 별 단면, 세우기 같은 선택 기능
    float maxRadius;                    // 반경 상한(m)
    float maxHeight;                    // 높이 상한(m)
    std::vector<int> previewSteps;      // 미리보기에서 차례로 보여 줄 간격. 마지막 값이 최종 간격이다.
};

// 장미·별·모자·가로등 네 모델의 설정을 돌려준다. 순서는 rose, star, hat, lamp이다.
const std::vector<ModelPreset>& GetModelPresets();

}
