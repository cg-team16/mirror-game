#pragma once

#include "SorMesh.h"

#include <vector>

namespace prince {

// 점 편집 중에는 이 범위를 유지한다. 창 크기나 맞춤 보기 명령이 적용될 때만 투영을 다시 계산한다.
struct ProfileBounds {
    double maxRadius = 0.35;
    double minHeight = 0.0;
    double maxHeight = 1.0;
};

struct ProfilePixel {
    double x;
    double y;
};

// 2D 그리기와 클릭 판정이 공유하는 투영이다. Win32 픽셀 좌표의 Y는 아래로 증가한다.
struct ProfileViewport {
    int width = 0;
    int height = 0;
    double pixelsPerMeter = 1.0;
    double centerHeight = 0.0;

    bool Contains(int x, int y) const;
    ProfilePoint ToProfile(double x, double y) const;
    ProfilePixel ToPixel(const ProfilePoint& point) const;
};

int ProfilePanelWidth(int windowWidth);
ProfileBounds MeasureProfileBounds(const std::vector<ProfilePoint>& profile);
ProfileViewport MakeProfileViewport(int windowWidth, int windowHeight, const ProfileBounds& bounds);

}
