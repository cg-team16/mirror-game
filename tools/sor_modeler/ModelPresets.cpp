#include "ModelPresets.h"

#include <utility>

namespace prince {
namespace {

// 별: 꼭짓점 points개의 별 단면으로 돌리고 세운다.
SorOptions UprightStar(int points, float innerRatio)
{
    SorOptions options;
    options.starPoints = points;
    options.starInnerRatio = innerRatio;
    options.standUpright = true;
    return options;
}

// 반경 물결: fromHeight~toHeight에서 minRadius보다 바깥 점의 반경을 count개의 볼록한 모양으로 만든다.
RingWave RadiusWave(int count, float fromHeight, float toHeight, float minRadius, float depth, float sharpness,
                    float phaseDegrees, float twistDegreesPerMeter)
{
    RingWave wave;
    wave.count = count;
    wave.fromHeight = fromHeight;
    wave.toHeight = toHeight;
    wave.minRadius = minRadius;
    wave.radiusDepth = depth;
    wave.sharpness = sharpness;
    wave.phaseDegrees = phaseDegrees;
    wave.twistDegreesPerMeter = twistDegreesPerMeter;
    return wave;
}

// 높이 물결: minRadius부터 liftRadius까지 바깥으로 갈수록 count개의 볼록한 방향을 lift만큼 들어 올린다.
RingWave LiftWave(int count, float fromHeight, float toHeight, float minRadius, float liftRadius, float lift,
                  float sharpness, float phaseDegrees)
{
    RingWave wave;
    wave.count = count;
    wave.fromHeight = fromHeight;
    wave.toHeight = toHeight;
    wave.minRadius = minRadius;
    wave.liftRadius = liftRadius;
    wave.lift = lift;
    wave.sharpness = sharpness;
    wave.phaseDegrees = phaseDegrees;
    return wave;
}

// 잎: count장의 잎 모양(끝이 뾰족하고 밑동이 좁은 윤곽, 볼록한 곳 비율 lobeWidth)만 남기고(반경 물결),
// 바깥 위로 tiltDegrees만큼 기울인 평평한 판으로 세운 뒤 가운데 잎맥에서 fold만큼 V자로 접는다.
// 잎 사이 방향은 줄기 표면(minRadius) 바깥 부분이 0.5%만 남아(깊이 0.995) 줄기에 붙은 얇은 선으로 숨는다.
RingWave LeafWave(int count, float fromHeight, float toHeight, float minRadius, float lobeWidth, float sharpness,
                  float phaseDegrees, float tiltDegrees, float fold)
{
    RingWave wave = RadiusWave(count, fromHeight, toHeight, minRadius, 0.995f, sharpness, phaseDegrees, 0.0f);
    wave.lobeWidth = lobeWidth;
    wave.pointedLobe = true;
    wave.tiltDegrees = tiltDegrees;
    wave.fold = fold;
    return wave;
}

// 가시: 프로파일에 그린 작은 날개를 count개의 뾰족한 조각으로 남긴다. 기울기를 주면 위아래로 젖힌다.
RingWave SpikeWave(int count, float fromHeight, float toHeight, float minRadius, float lobeWidth, float sharpness,
                   float phaseDegrees, float tiltDegrees)
{
    return LeafWave(count, fromHeight, toHeight, minRadius, lobeWidth, sharpness, phaseDegrees, tiltDegrees, 0.0f);
}

SorOptions WithWaves(std::vector<RingWave> waves)
{
    SorOptions options;
    options.waves = std::move(waves);
    return options;
}

}  // namespace

// 각 프로파일은 바닥 중심(0, 0)에서 시작해 바깥을 돌아 꼭대기의 축 위 점에서 끝나는 닫힌 모양이다.
// 점은 (반경 r, 높이 y) 순서이고 단위는 미터다. 45도보다 크게 꺾이는 점은 모서리로 남고(SorMesh의 hard edge),
// 완만하게 이어지는 점은 부드러운 곡면이 된다.
const std::vector<ModelPreset>& GetModelPresets()
{
    static const std::vector<ModelPreset> presets = {
        // 장미: 받침 없이 줄기 끝(반경 1.25 cm)이 바닥 중심에 닿는다. 사진의 장미처럼 줄기는 위로 갈수록 조금씩
        // 가늘어지고(1.25 → 0.98 cm), 가시 세 개, 잎 두 장, 꽃송이가 차례로 붙는다.
        // 가시와 잎은 같은 방법이다. 프로파일에 날개 하나를 그리고 돌린 뒤, 반경 물결로 원하는 방향만 남기고
        // 나머지 방향은 줄기 표면(minRadius)까지 줄여 줄기에 붙인다. 그래서 minRadius는 그 높이의 줄기 반경과 같게 둔다.
        //   가시: 줄기에서 아래로 비스듬히 튀어나온 작은 삼각 날개. 볼록한 곳 1개(±18도), 높이마다 방향을 120도씩 돌린다.
        //   잎: 줄기가 살짝 굵어진 마디에서 뻗는 납작한 잎(두께 4 mm). 볼록한 곳 1개(±45도)의 뾰족한 윤곽으로 남기고
        //       바깥 위로 30도 기울인 평평한 판으로 세운다. 사진처럼 아래 잎은 +X, 위 잎은 −X로 높이를 달리해 엇갈린다.
        //   꽃잎: 0.445 m 위에 반경 물결 5개를 넣고 1 m에 420도씩 비틀어 위로 갈수록 꽃잎이 엇갈리게 한다.
        // 가는 줄기와 꽃잎 곡선을 매끄럽게 하려고 5도(72분할)로 돌린다.
        {"rose.dat",
         L"장미",
         {{0.0000f, 0.000f}, {0.0125f, 0.000f},                                      // 줄기 끝(잘린 면)
          {0.0122f, 0.090f}, {0.0265f, 0.082f}, {0.0121f, 0.100f},                  // 가시 1
          {0.0117f, 0.165f}, {0.0128f, 0.182f}, {0.0135f, 0.190f},                  // 줄기 → 아래 잎 마디(살짝 굵어짐)
          {0.0400f, 0.190f}, {0.0900f, 0.190f}, {0.1400f, 0.190f}, {0.1400f, 0.194f}, // 아래 잎: 아랫면 → 끝
          {0.0900f, 0.194f}, {0.0400f, 0.194f}, {0.0135f, 0.194f},                  //         윗면 → 마디
          {0.0126f, 0.204f}, {0.0112f, 0.222f},                                      // 마디 → 줄기
          {0.0110f, 0.240f}, {0.0245f, 0.232f}, {0.0109f, 0.250f},                  // 가시 2
          {0.0106f, 0.268f}, {0.0118f, 0.284f}, {0.0125f, 0.292f},                  // 줄기 → 위 잎 마디
          {0.0400f, 0.292f}, {0.0850f, 0.292f}, {0.1300f, 0.292f}, {0.1300f, 0.296f}, // 위 잎: 아랫면 → 끝
          {0.0850f, 0.296f}, {0.0400f, 0.296f}, {0.0125f, 0.296f},                  //       윗면 → 마디
          {0.0116f, 0.306f}, {0.0103f, 0.324f},                                      // 마디 → 줄기
          {0.0101f, 0.350f}, {0.0225f, 0.342f}, {0.0100f, 0.360f},                  // 가시 3
          {0.0098f, 0.400f}, {0.0150f, 0.416f}, {0.0215f, 0.426f},                  // 줄기 → 꽃송이 아래 볼록한 곳(씨방)
          {0.0300f, 0.436f}, {0.0550f, 0.443f},                                      // 씨방 → 꽃송이 밑
          {0.1100f, 0.465f}, {0.1600f, 0.510f}, {0.1900f, 0.560f}, {0.2050f, 0.605f}, // 바깥 꽃잎 → 테두리
          {0.1400f, 0.575f},                                                          //   안쪽 골짜기
          {0.1500f, 0.620f}, {0.1650f, 0.665f}, {0.1050f, 0.640f},                  // 가운데 꽃잎
          {0.1100f, 0.690f}, {0.1200f, 0.715f}, {0.0700f, 0.700f},                  // 안쪽 꽃잎
          {0.0720f, 0.725f}, {0.0550f, 0.740f}, {0.0280f, 0.746f}, {0.0000f, 0.747f}}, // 봉오리
         5,
         WithWaves({SpikeWave(1, 0.081f, 0.101f, 0.0122f, 0.10f, 1.0f, 30.0f, 0.0f),           // 가시 1
                    LeafWave(1, 0.189f, 0.195f, 0.0135f, 0.25f, 0.6f, 0.0f, 30.0f, 0.25f),      // 아래 잎(+X)
                    SpikeWave(1, 0.231f, 0.251f, 0.0110f, 0.10f, 1.0f, 150.0f, 0.0f),          // 가시 2
                    LeafWave(1, 0.291f, 0.297f, 0.0125f, 0.25f, 0.6f, 180.0f, 30.0f, 0.25f),    // 위 잎(−X)
                    SpikeWave(1, 0.341f, 0.361f, 0.0101f, 0.10f, 1.0f, 270.0f, 0.0f),          // 가시 3
                    RadiusWave(5, 0.445f, 1.000f, 0.000f, 0.30f, 0.5f, 0.0f, 420.0f)}),        // 꽃잎 5장
         0.30f,
         0.75f,
         {20, 10, 5}},

        // 별: 가장자리가 둥근 납작한 베개 모양 단면을 별 단면 모드(꼭짓점 5개, 36도)로 돌린 뒤 세운다.
        // 바깥 반경 0.29 m → 세운 높이 0.29 × (1 + cos 36°) ≈ 0.52 m, 너비 0.29 × 2 sin 72° ≈ 0.55 m
        {"star.dat",
         L"별",
         {{0.000f, 0.000f}, {0.050f, 0.001f}, {0.099f, 0.004f}, {0.145f, 0.009f}, {0.186f, 0.015f},
          {0.222f, 0.023f}, {0.251f, 0.033f}, {0.273f, 0.043f}, {0.286f, 0.054f}, {0.290f, 0.065f},
          {0.286f, 0.076f}, {0.273f, 0.087f}, {0.251f, 0.098f}, {0.222f, 0.107f}, {0.186f, 0.115f},
          {0.145f, 0.121f}, {0.099f, 0.126f}, {0.050f, 0.129f}, {0.000f, 0.130f}},
         36,
         UprightStar(5, 0.45f),
         0.30f,
         0.65f,
         {36}},

        // 모자: 끝이 말린 넓은 챙 → 띠 → 위로 갈수록 좁아지는 높은 크라운 → 가운데가 살짝 꺼진 윗면.
        // 둘레 물결 두 개로 카우보이 모자의 특징을 좌우 대칭으로 넣는다. 둘 다 cos² 물결이라 꺾인 곳 없이 매끄럽다.
        //   챙 말림: 챙(높이 0.035 m 이하)의 양옆(±X)을 끝으로 갈수록 최대 8 cm 들어 올린다. 앞뒤(±Z)는 평평하다.
        //   타원 크라운: 크라운을 옆(±X)이 조금 좁은 타원으로 만든다(앞뒤가 길다).
        {"hat.dat",
         L"모자",
         {{0.000f, 0.000f}, {0.335f, 0.000f}, {0.342f, 0.008f}, {0.335f, 0.016f},  // 챙 아랫면과 말린 끝
          {0.300f, 0.014f}, {0.240f, 0.016f}, {0.185f, 0.022f}, {0.158f, 0.030f},  // 챙 윗면
          {0.152f, 0.036f}, {0.158f, 0.040f}, {0.158f, 0.076f}, {0.150f, 0.080f},  // 모자 띠
          {0.146f, 0.130f}, {0.137f, 0.190f}, {0.124f, 0.240f}, {0.110f, 0.268f},  // 크라운 옆면(위로 갈수록 좁아짐)
          {0.094f, 0.282f}, {0.078f, 0.288f},                                        // 윗면 가장자리
          {0.052f, 0.281f}, {0.026f, 0.276f}, {0.000f, 0.275f}},                    // 가운데가 살짝 꺼진 윗면
         10,
         WithWaves({LiftWave(2, 0.000f, 0.035f, 0.160f, 0.342f, 0.080f, 1.0f, 0.0f),     // 챙 말림
                    RadiusWave(2, 0.029f, 1.000f, 0.000f, 0.10f, 1.0f, 90.0f, 0.0f)}),    // 타원 크라운
         0.35f,
         0.45f,
         {60, 30, 10}},

        // 가로등: 받침대 → 기둥 → 장식 고리 → 육각 랜턴(유리 부분 1.50~1.69 m, 광원 1.65 m) → 넓은 지붕 → 꼭지.
        // 60도(6면)로 돌려 랜턴과 기둥이 육각형이 되게 한다.
        {"lamp.dat",
         L"가로등",
         {{0.000f, 0.000f}, {0.160f, 0.000f}, {0.160f, 0.050f}, {0.130f, 0.070f}, {0.100f, 0.340f},
          {0.075f, 0.370f}, {0.050f, 0.400f},                                        // 받침대
          {0.050f, 1.300f}, {0.068f, 1.320f}, {0.068f, 1.360f}, {0.050f, 1.380f},   // 기둥과 장식 고리
          {0.050f, 1.420f}, {0.100f, 1.460f}, {0.100f, 1.480f}, {0.130f, 1.500f},   // 랜턴 아래판
          {0.160f, 1.690f},                                                          // 랜턴 유리
          {0.240f, 1.710f}, {0.240f, 1.725f}, {0.120f, 1.765f}, {0.040f, 1.775f},   // 지붕
          {0.020f, 1.780f}, {0.030f, 1.790f}, {0.000f, 1.800f}},                    // 꼭지
         60,
         {},
         0.30f,
         1.80f,
         {120, 60}},
    };
    return presets;
}

}
