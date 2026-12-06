#pragma once

#include "ModelerWin32.h"

#include <vector>

namespace prince {

class ProfileEditor;
struct ModelerViewState;

class ModelerControls {
public:
    static constexpr int CanvasTop = 70;
    static constexpr int CanvasBottom = 70;

    ModelerControls(ProfileEditor& editor, void (*saveModel)(), void (*showHelp)());
    ~ModelerControls();

    bool Attach(HWND window);
    void Layout(int width, int height);
    void UpdateStatus();
    void ApplyViewSettings(ModelerViewState& view) const;
    void LoadPreset(std::size_t index);
    void NewProfile();
    void AdjustSegments(int direction);

    bool HasValidResolution() const { return resolutionError_ == nullptr; }
    const wchar_t* ResolutionError() const { return resolutionError_; }

private:
    static LRESULT CALLBACK HandleWindow(HWND window, UINT message, WPARAM key, LPARAM param,
                                         UINT_PTR id, DWORD_PTR data);
    static LRESULT CALLBACK HandleControl(HWND window, UINT message, WPARAM key, LPARAM param,
                                          UINT_PTR id, DWORD_PTR data);

    bool Command(int id, int notification);
    void ReadResolution(int id);
    void WriteResolution(int skip = 0);
    void CycleFocus(HWND focused);
    void Generate();

    HWND window_ = nullptr;
    ProfileEditor& editor_;
    void (*saveModel_)();
    void (*showHelp_)();
    HBRUSH bandBrush_ = nullptr;
    HBRUSH editBrush_ = nullptr;
    std::vector<HWND> tabStops_;
    std::wstring status_;
    const wchar_t* resolutionError_ = nullptr;
    int layoutWidth_ = 0;
    int layoutHeight_ = 0;
    bool writingResolution_ = false;
};

}
