#include "ProfileViewport.h"

#include <algorithm>
#include <limits>

namespace prince {

bool ProfileViewport::Contains(int x, int y) const
{
    return x >= 0 && x < width && y >= 0 && y < height;
}

ProfilePoint ProfileViewport::ToProfile(double x, double y) const
{
    // 가운데 회전축의 반경은 0이다. 창의 위쪽 좌표가 더 큰 모델 높이에 해당한다.
    const double radius = (x - width * 0.5) / pixelsPerMeter;
    const double heightAtPixel = centerHeight + (height * 0.5 - y) / pixelsPerMeter;
    // 극단적으로 멀리 맞춘 화면에서도 클릭 결과를 프로파일 좌표의 유한한 범위로 제한한다.
    constexpr double limit = std::numeric_limits<float>::max();
    return {static_cast<float>(std::clamp(radius, -limit, limit)),
            static_cast<float>(std::clamp(heightAtPixel, -limit, limit))};
}

ProfilePixel ProfileViewport::ToPixel(const ProfilePoint& point) const
{
    // 클릭 판정도 그리기와 같은 픽셀 배율을 써서 창을 늘려도 화면에 보이는 점을 고른다.
    return {width * 0.5 + point.radius * pixelsPerMeter,
            height * 0.5 - (point.height - centerHeight) * pixelsPerMeter};
}

int ProfilePanelWidth(int windowWidth)
{
    return static_cast<int>(static_cast<long long>(windowWidth) * 2 / 5);
}

ProfileBounds MeasureProfileBounds(const std::vector<ProfilePoint>& profile)
{
    if (profile.empty()) {
        return {};
    }

    // 바닥과 회전축을 계속 볼 수 있게 높이 범위에 y = 0을 포함한다.
    ProfileBounds bounds{0.05, 0.0, 0.05};
    for (const auto& point : profile) {
        bounds.maxRadius = std::max(bounds.maxRadius, static_cast<double>(point.radius));
        bounds.minHeight = std::min(bounds.minHeight, static_cast<double>(point.height));
        bounds.maxHeight = std::max(bounds.maxHeight, static_cast<double>(point.height));
    }
    return bounds;
}

ProfileViewport MakeProfileViewport(int windowWidth, int windowHeight, const ProfileBounds& bounds)
{
    ProfileViewport viewport;
    viewport.width = ProfilePanelWidth(windowWidth);
    viewport.height = windowHeight;
    if (viewport.width <= 0 || viewport.height <= 0) {
        return viewport;
    }

    // 가로·세로 중 더 타이트한 쪽의 배율을 공통으로 써서 미터 단위의 비율을 보존한다.
    const double heightRange = bounds.maxHeight - bounds.minHeight;
    const double margin = heightRange * 0.1 + 0.05;
    const double profileWidth = 2.0 * (bounds.maxRadius * 1.2 + 0.05);
    viewport.pixelsPerMeter = std::min(viewport.width / profileWidth,
                                       viewport.height / (heightRange + 2.0 * margin));
    viewport.centerHeight = (bounds.minHeight + bounds.maxHeight) * 0.5;
    return viewport;
}

}
