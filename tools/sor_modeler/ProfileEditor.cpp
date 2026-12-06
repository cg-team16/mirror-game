#include "ProfileEditor.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace prince {
namespace {

// 확대 정도가 달라져도 점을 선택하거나 축에 붙이는 조작 범위는 픽셀 단위로 일정하다.
constexpr double PointHitRadius = 8.0;
constexpr double SegmentHitRadius = 16.0;
constexpr double SnapRadius = 3.0;

double DistanceSquared(double x, double y)
{
    return x * x + y * y;
}

}

void ProfileEditor::LoadPreset(std::size_t index)
{
    const auto& presets = GetModelPresets();
    if (index >= presets.size()) {
        return;
    }

    preset_ = &presets[index];
    profile_ = preset_->profile;
    options_ = preset_->options;
    segments_ = 360 / preset_->stepDegrees;
    selectedPoint_.reset();
    meshDirty_ = true;
    FitProfile();
}

void ProfileEditor::NewProfile()
{
    preset_ = nullptr;
    profile_.clear();
    options_ = {};
    segments_ = DefaultSegments;
    selectedPoint_.reset();
    meshDirty_ = true;
    FitProfile();
}

void ProfileEditor::Resize(int width, int height)
{
    if (width == windowWidth_ && height == windowHeight_) {
        return;
    }
    windowWidth_ = width;
    windowHeight_ = height;
    viewport_ = MakeProfileViewport(width, height, bounds_);
    EndEdit();
}

void ProfileEditor::FitProfile()
{
    bounds_ = MeasureProfileBounds(profile_);
    viewport_ = MakeProfileViewport(windowWidth_, windowHeight_, bounds_);
    EndEdit();
}

std::optional<std::size_t> ProfileEditor::FindPoint(int x, int y) const
{
    std::optional<std::size_t> nearest;
    double bestDistance = PointHitRadius * PointHitRadius;
    for (std::size_t i = 0; i < profile_.size(); ++i) {
        const ProfilePixel pixel = viewport_.ToPixel(profile_[i]);
        const double distance = DistanceSquared(x - pixel.x, y - pixel.y);
        if (distance < bestDistance) {
            bestDistance = distance;
            nearest = i;
        }
    }
    return nearest;
}

std::size_t ProfileEditor::InsertionIndex(int x, int y) const
{
    // 선분 근처에 누른 점은 해당 선분 사이에 끼우고, 빈 영역에서는 그린 순서대로 끝에 붙인다.
    // 높이로 정렬하면 장미 잎이나 모자 챙처럼 위아래로 꺾이는 윤곽 순서가 깨진다.
    std::size_t index = profile_.size();
    double bestDistance = SegmentHitRadius * SegmentHitRadius;
    for (std::size_t i = 1; i < profile_.size(); ++i) {
        const ProfilePixel a = viewport_.ToPixel(profile_[i - 1]);
        const ProfilePixel b = viewport_.ToPixel(profile_[i]);
        const double dx = b.x - a.x;
        const double dy = b.y - a.y;
        const double length = DistanceSquared(dx, dy);
        if (length <= 0.0) {
            continue;
        }

        // 클릭을 선분의 직선에 투영한다. 두 끝점 사이에서만 삽입 후보를 찾는다.
        const double position = ((x - a.x) * dx + (y - a.y) * dy) / length;
        if (position <= 0.0 || position >= 1.0) {
            continue;
        }
        const double distance = DistanceSquared(x - (a.x + position * dx), y - (a.y + position * dy));
        if (distance < bestDistance) {
            bestDistance = distance;
            index = i;
        }
    }
    return index;
}

ProfilePoint ProfileEditor::PointAt(double x, double y) const
{
    // 드래그가 창 바깥까지 이어져도 편집 영역 안의 좌표를 쓴다.
    // 축 근처를 반경 0으로 맞추면 회전 후 위아래를 닫는 축 위 점을 쉽게 만들 수 있다.
    const double axis = viewport_.width * 0.5;
    const double radiusX = x <= axis + SnapRadius
        ? axis
        : std::min(x, static_cast<double>(viewport_.width));
    const double heightY = std::clamp(y, 0.0, static_cast<double>(viewport_.height));
    ProfilePoint point = viewport_.ToProfile(radiusX, heightY);

    // 바닥선 근처의 높이는 정확히 0 m로 맞춰 메시에 바닥 접점을 만들 수 있게 한다.
    const double floorY = viewport_.ToPixel({0.0f, 0.0f}).y;
    if (std::abs(heightY - floorY) <= SnapRadius) {
        point.height = 0.0f;
    }
    return point;
}

void ProfileEditor::BeginEdit(int x, int y)
{
    EndEdit();
    if (!viewport_.Contains(x, y)) {
        return;
    }

    selectedPoint_ = FindPoint(x, y);
    if (!selectedPoint_) {
        // 회전축 왼쪽은 윤곽의 거울상이다. 실제 프로파일은 반경이 0 이상인 오른쪽에 입력한다.
        if (x < viewport_.width * 0.5 - SnapRadius) {
            return;
        }

        const std::size_t index = InsertionIndex(x, y);
        profile_.insert(profile_.begin() + static_cast<std::ptrdiff_t>(index), PointAt(x, y));
        selectedPoint_ = index;
        meshDirty_ = true;
    }

    // 점에서 약간 벗어난 위치를 눌러도 밀린 만큼 갑자기 이동하지 않도록 차이를 기록한다.
    const ProfilePixel pixel = viewport_.ToPixel(profile_[*selectedPoint_]);
    dragOffset_ = ProfilePixel{pixel.x - x, pixel.y - y};
}

void ProfileEditor::MovePoint(int x, int y)
{
    if (!dragOffset_ || !selectedPoint_) {
        return;
    }

    auto& point = profile_[*selectedPoint_];
    const ProfilePoint next = PointAt(x + dragOffset_->x, y + dragOffset_->y);
    if (next.radius != point.radius || next.height != point.height) {
        point = next;
        meshDirty_ = true;
    }
}

void ProfileEditor::EndEdit()
{
    dragOffset_.reset();
}

void ProfileEditor::DeletePointAt(int x, int y)
{
    if (viewport_.Contains(x, y)) {
        if (const auto point = FindPoint(x, y)) {
            selectedPoint_ = point;
            DeleteSelectedPoint();
        }
    }
}

void ProfileEditor::DeleteSelectedPoint()
{
    if (!selectedPoint_) {
        return;
    }
    EndEdit();
    profile_.erase(profile_.begin() + static_cast<std::ptrdiff_t>(*selectedPoint_));
    selectedPoint_.reset();
    meshDirty_ = true;
}

void ProfileEditor::ReplaceProfile(std::vector<ProfilePoint> profile, std::optional<std::size_t> selectedPoint)
{
    profile_ = std::move(profile);
    selectedPoint_ = selectedPoint && *selectedPoint < profile_.size() ? selectedPoint : std::nullopt;
    meshDirty_ = true;
    FitProfile();
}

bool ProfileEditor::SetSegments(int segments)
{
    if (!IsValidSorSegmentCount(segments) || options_.starPoints != 0) {
        return false;
    }
    if (segments != segments_) {
        segments_ = segments;
        meshDirty_ = true;
    }
    return true;
}

bool ProfileEditor::SetOptions(SorOptions options, std::string& error)
{
    if (!ValidateSorOptions(options, error)) {
        return false;
    }
    if (options.starPoints != 0) {
        segments_ = options.starPoints * 2;
    }
    options_ = std::move(options);
    meshDirty_ = true;
    return true;
}

void ProfileEditor::RefreshMesh()
{
    if (!meshDirty_) {
        return;
    }

    // 프레임 사이에 발생한 편집을 한 번에 반영한다. 오류가 나면 저장·미리보기에서 해당 메시를 제외한다.
    // 계산이 실패 시 이전 메시를 보존하므로 meshReady_로 현재 윤곽의 유효성을 구분한다.
    meshError_.clear();
    meshReady_ = BuildSorMeshBySegments(profile_, segments_, mesh_, meshError_, options_);
    if (meshReady_) {
        ++meshVersion_;
    }
    meshDirty_ = false;
}

const MeshData* ProfileEditor::CurrentMesh() const
{
    return meshReady_ && !meshDirty_ ? &mesh_ : nullptr;
}

ModelerViewState ProfileEditor::View(float yawDegrees) const
{
    ModelerViewState view;
    view.profile = &profile_;
    view.mesh = CurrentMesh();
    view.meshVersion = meshVersion_;
    view.yawDegrees = yawDegrees;
    view.profileViewport = &viewport_;
    view.selectedPoint = selectedPoint_;
    return view;
}

}
