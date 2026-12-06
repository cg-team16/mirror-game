#pragma once

#include "ModelPresets.h"
#include "ModelerView.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace prince {

// 모델러가 보유하는 편집 사본과 미리보기 상태다. Win32 이벤트는 진입점에서 이 동작으로 바꾼다.
class ProfileEditor {
public:
    void LoadPreset(std::size_t index);
    void NewProfile();
    void Resize(int width, int height);
    void FitProfile();

    void BeginEdit(int x, int y);
    void MovePoint(int x, int y);
    void EndEdit();
    void DeletePointAt(int x, int y);
    void DeleteSelectedPoint();
    void ReplaceProfile(std::vector<ProfilePoint> profile, std::optional<std::size_t> selectedPoint);
    bool SetSegments(int segments);
    bool SetOptions(SorOptions options, std::string& error);

    void RefreshMesh();
    ModelerViewState View(float yawDegrees) const;
    const MeshData* CurrentMesh() const;
    const ModelPreset* Preset() const { return preset_; }
    const std::vector<ProfilePoint>& Profile() const { return profile_; }
    std::optional<std::size_t> SelectedPoint() const { return selectedPoint_; }
    int Segments() const { return segments_; }
    const SorOptions& Options() const { return options_; }
    const std::string& MeshError() const { return meshError_; }

private:
    static constexpr int DefaultSegments = 24;

    std::optional<std::size_t> FindPoint(int x, int y) const;
    std::size_t InsertionIndex(int x, int y) const;
    ProfilePoint PointAt(double x, double y) const;

    const ModelPreset* preset_ = nullptr;  // 이름과 저장 파일명만 참조한다.
    std::vector<ProfilePoint> profile_;
    SorOptions options_;
    int segments_ = DefaultSegments;

    int windowWidth_ = 0;
    int windowHeight_ = 0;
    ProfileBounds bounds_;
    ProfileViewport viewport_;
    std::optional<std::size_t> selectedPoint_;
    std::optional<ProfilePixel> dragOffset_;

    MeshData mesh_;
    std::string meshError_;
    unsigned meshVersion_ = 0;
    bool meshDirty_ = true;
    bool meshReady_ = false;
};

}
