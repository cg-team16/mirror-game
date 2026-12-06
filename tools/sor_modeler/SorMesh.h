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

constexpr int MinSorSegments = 3;
constexpr int MaxSorSegments = 360;
bool IsValidSorSegmentCount(int segments);

// 높이 구간 하나에 넣는 둘레 방향 물결이다. 꽃잎, 잎, 말려 올라간 챙처럼 둘레를 따라
// 반경이나 높이가 커졌다 작아지는 모양을 만든다. 볼록한 곳의 세기 w는 각 정점의 각도로 정한다.
//   Δ = 가장 가까운 볼록한 곳 가운데 방향과의 각도 차 (볼록한 곳은 360 / count도마다 있다)
//   x = |Δ| ÷ (볼록한 곳 하나가 차지하는 각도의 절반 = 180 / count × lobeWidth)
//   x ≥ 1이면 w = 0, 아니면 둥근 모양 w = (cos²(90° × x))^sharpness, 뾰족한 모양 w = (1 − x)^sharpness
//   새 반경 r' = minRadius + (r − minRadius) × (1 − radiusDepth × (1 − w))
//   (줄기 표면 minRadius를 기준으로 줄이므로 숨긴 방향의 날개는 줄기에 붙어 남고 홈이 파이지 않는다.
//    minRadius = 0이면 반경 배율 1 − radiusDepth × (1 − w)와 같다.)
//   높이 증가 = lift × w × ramp²,  ramp = (r − minRadius) / (liftRadius − minRadius)를 0~1로 자른 값
// lobeWidth = 1이고 둥근 모양이면 w = (cos²(count × Δ / 2))^sharpness가 되어 둘레 전체가 매끄럽게 물결친다.
// sharpness 0.5인 둥근 모양은 |cos|라서 볼록한 곳 사이에 뾰족한 홈이 생긴다(꽃잎 사이의 갈라짐).
struct RingWave {
    int count = 1;                      // 한 바퀴에 생기는 볼록한 부분(꽃잎·잎·말림)의 개수
    float fromHeight = 0.0f;            // 이 높이(m) 이상인 프로파일 점에만 적용한다.
    float toHeight = 1000.0f;           // 이 높이(m) 이하인 프로파일 점에만 적용한다.
    float minRadius = 0.0f;             // 0 이상. 반경이 이보다 큰 점에 적용하고, 줄어드는 반경의 기준(줄기 표면)이 된다.
    float phaseDegrees = 0.0f;          // 볼록한 부분이 향하는 방향을 돌리는 각도(도)
    float twistDegreesPerMeter = 0.0f;  // 1 m 올라갈 때 볼록한 부분이 도는 각도
    float sharpness = 1.0f;             // 0.1 이상. 클수록 볼록한 부분이 좁아진다.
    float lobeWidth = 1.0f;             // 0보다 크고 1 이하. 볼록한 곳 하나가 차지하는 각도 비율(나머지는 w = 0)
    bool pointedLobe = false;           // true면 가운데가 뾰족하고 양끝이 좁은 잎 모양 (1 − x)^sharpness를 쓴다.
    float radiusDepth = 0.0f;           // 0 이상 1 미만. 볼록한 부분 사이에서 minRadius 바깥 부분이 (1 − 값)배로 줄어든다.
    float lift = 0.0f;                  // 볼록한 부분을 올리는 높이(m). 0이면 높이는 그대로다.
    float liftRadius = 1.0f;            // lift가 전부 적용되는 반경(m). minRadius보다 커야 한다.
    // 잎처럼 납작한 날개를 평평한 판으로 기울인다. 볼록한 부분 가운데 방향을 기준으로 정점의
    //   앞 거리 a = r cos(Δ), 옆 거리 s = (r − minRadius) sin(Δ)  (Δ: 가운데 방향과의 각도 차, r: 물결을 적용한 반경)
    // 를 구해 높이에 max(0, a − minRadius) × tan(tilt) + fold × |s|를 더한다. 높이가 링이 아니라 실제 위치로
    // 정해지므로 기울여도 숟가락처럼 오목해지지 않는다. fold를 주면 가운데 잎맥에서 V자로 살짝 접힌다.
    float tiltDegrees = 0.0f;           // 날개를 바깥쪽 위로 기울이는 각도(도). −80 ~ 80
    float fold = 0.0f;                  // 옆으로 1 m 갈 때 올라가는 높이(m). 0이면 접지 않는다.
};

// 기본 회전체를 넘어서는 선택 기능이다. 기본값이면 순수한 Y축 회전체를 만든다.
struct SorOptions {
    // 0이면 쓰지 않는다. 3 이상이면 별 단면 모드로, 둘레를 (꼭짓점 수 × 2)로 나눈 뒤
    // 짝수 번째 분할은 바깥 반경, 홀수 번째 분할은 안쪽 반경을 써서 단면을 별 모양으로 만든다.
    // 이때 분할 수는 꼭짓점 수의 2배여야 한다(꼭짓점 5개면 10분할, 36도).
    int starPoints = 0;
    float starInnerRatio = 0.45f;  // 안쪽 꼭짓점 반경 ÷ 바깥 꼭짓점 반경 (0보다 크고 1 이하)
    // 둘레 방향 물결 목록. 한 점에 여러 물결이 겹치면 반경 배율은 곱하고 높이 증가는 더한다.
    std::vector<RingWave> waves;
    // true면 완성된 메시를 X축으로 90도, 다시 Z축으로 90도 돌려 세운다.
    // 배치 변환은 Y축 회전만 쓰므로(docs/data/README.md의 T·R_y·S), 서 있는 별은 메시 자체를 세워 저장해야 한다.
    // 세운 뒤에는 바닥(y = 0)에 닿고 X·Z 중심이 0이 되도록 옮긴다.
    bool standUpright = false;
};

// 프로파일을 Y축으로 stepDegrees 간격씩 돌려 위치·삼각형 인덱스·단위 법선을 가진 메시를 만든다.
// 성공하면 mesh를 새 메시로 바꾸고 true를 돌려준다.
// 입력이 잘못되면 mesh는 그대로 두고 error에 이유(한국어)를 쓴 뒤 false를 돌려준다.
bool BuildSorMesh(const std::vector<ProfilePoint>& profile, int stepDegrees, MeshData& mesh,
                  std::string& error, const SorOptions& options = {});

// 형상 설정을 프로파일과 별도로 검증한다. 분할 수와 별 꼭짓점 수의 관계는 메시 생성 시 검사한다.
bool ValidateSorOptions(const SorOptions& options, std::string& error);

// 모델러 입력용. 32분할처럼 도 단위 간격이 정수가 아니어도 한 바퀴를 같은 각도로 나눈다.
bool BuildSorMeshBySegments(const std::vector<ProfilePoint>& profile, int segments, MeshData& mesh,
                            std::string& error, const SorOptions& options = {});

// 메시가 차지하는 범위다. 모델 치수 상한(docs/data/README.md)과 원점 위치를 확인할 때 쓴다.
struct MeshExtent {
    float minY = 0.0f;       // 가장 낮은 점의 높이. 원점이 바닥 접점이면 0이다.
    float maxY = 0.0f;       // 가장 높은 점의 높이(모델 높이)
    float maxRadius = 0.0f;  // Y축에서 가장 먼 점까지의 XZ 거리(모델 반경)
    float centerX = 0.0f;    // X 범위의 가운데. 원점이 중심이면 0이다.
    float centerZ = 0.0f;    // Z 범위의 가운데. 원점이 중심이면 0이다.
};

MeshExtent MeasureMesh(const MeshData& mesh);

}
