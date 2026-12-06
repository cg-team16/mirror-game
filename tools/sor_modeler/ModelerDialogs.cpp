#include "ModelerDialogs.h"

#include "ModelerResources.h"
#include "ProfileEditor.h"

#include <algorithm>
#include <utility>

namespace prince {
namespace {

void WarnInput(HWND dialog, const wchar_t* message)
{
    MessageBoxW(dialog, message, L"입력 확인", MB_OK | MB_ICONWARNING);
}

void AddListItem(HWND dialog, int list, const std::wstring& text)
{
    SendDlgItemMessageW(dialog, list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(text.c_str()));
}

int ListSelection(HWND dialog, int list)
{
    return static_cast<int>(SendDlgItemMessageW(dialog, list, LB_GETCURSEL, 0, 0));
}

struct PointDialogState {
    ProfileEditor& editor;
    std::vector<ProfilePoint> points;
    int selected;
};

void SelectPoint(HWND dialog, PointDialogState& state, int selected)
{
    state.selected = selected;
    SendDlgItemMessageW(dialog, IDC_POINT_LIST, LB_SETCURSEL, selected, 0);
    const ProfilePoint point = selected >= 0 ? state.points[selected] : ProfilePoint{};
    SetDlgItemTextW(dialog, IDC_POINT_RADIUS, FormatNumber(point.radius).c_str());
    SetDlgItemTextW(dialog, IDC_POINT_HEIGHT, FormatNumber(point.height).c_str());
    EnableWindow(GetDlgItem(dialog, IDC_POINT_DELETE), selected >= 0);
}

void FillPointList(HWND dialog, PointDialogState& state, int selected)
{
    SendDlgItemMessageW(dialog, IDC_POINT_LIST, LB_RESETCONTENT, 0, 0);
    for (std::size_t index = 0; index < state.points.size(); ++index) {
        const ProfilePoint& point = state.points[index];
        AddListItem(dialog, IDC_POINT_LIST, std::to_wstring(index + 1) + L"    "
            + FormatNumber(point.radius) + L",  " + FormatNumber(point.height));
    }
    SelectPoint(dialog, state, selected);
}

bool ReadPoint(HWND dialog, ProfilePoint& point)
{
    if (!ReadNumber(GetDlgItem(dialog, IDC_POINT_RADIUS), point.radius) || point.radius < 0.0f) {
        WarnInput(dialog, L"반경 r은 0 이상의 숫자로 입력합니다.");
        SetFocus(GetDlgItem(dialog, IDC_POINT_RADIUS));
        return false;
    }
    if (!ReadNumber(GetDlgItem(dialog, IDC_POINT_HEIGHT), point.height)) {
        WarnInput(dialog, L"높이 y는 유한한 숫자로 입력합니다.");
        SetFocus(GetDlgItem(dialog, IDC_POINT_HEIGHT));
        return false;
    }
    return true;
}

bool StorePoint(HWND dialog, PointDialogState& state)
{
    if (state.selected < 0) {
        return true;
    }
    ProfilePoint point;
    if (!ReadPoint(dialog, point)) {
        return false;
    }
    state.points[state.selected] = point;
    return true;
}

INT_PTR CALLBACK PointDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_INITDIALOG) {
        auto& state = *reinterpret_cast<PointDialogState*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, static_cast<LONG_PTR>(lParam));
        FillPointList(dialog, state, state.selected);
        return TRUE;
    }
    if (message != WM_COMMAND) {
        return FALSE;
    }
    auto& state = *reinterpret_cast<PointDialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (LOWORD(wParam)) {
    case IDC_POINT_LIST:
        if (HIWORD(wParam) == LBN_SELCHANGE) {
            const int next = ListSelection(dialog, IDC_POINT_LIST);
            if (StorePoint(dialog, state)) {
                FillPointList(dialog, state, next);
            } else {
                SendDlgItemMessageW(dialog, IDC_POINT_LIST, LB_SETCURSEL, state.selected, 0);
            }
            return TRUE;
        }
        break;
    case IDC_POINT_ADD: {
        ProfilePoint point;
        if (ReadPoint(dialog, point)) {
            const int index = state.selected < 0 ? static_cast<int>(state.points.size()) : state.selected + 1;
            state.points.insert(state.points.begin() + index, point);
            FillPointList(dialog, state, index);
        }
        return TRUE;
    }
    case IDC_POINT_DELETE:
        if (state.selected >= 0) {
            state.points.erase(state.points.begin() + state.selected);
            FillPointList(dialog, state, std::min(state.selected, static_cast<int>(state.points.size()) - 1));
        }
        return TRUE;
    case IDOK:
        if (StorePoint(dialog, state)) {
            const std::optional<std::size_t> selected = state.selected < 0
                ? std::nullopt : std::optional<std::size_t>{static_cast<std::size_t>(state.selected)};
            state.editor.ReplaceProfile(std::move(state.points), selected);
            EndDialog(dialog, IDOK);
        }
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

struct WaveField {
    int control;
    float RingWave::*value;
    const wchar_t* label;
};

constexpr WaveField WaveFields[] = {
    {IDC_WAVE_FROM, &RingWave::fromHeight, L"시작 높이"},
    {IDC_WAVE_TO, &RingWave::toHeight, L"끝 높이"},
    {IDC_WAVE_MIN_RADIUS, &RingWave::minRadius, L"기준 반경"},
    {IDC_WAVE_PHASE, &RingWave::phaseDegrees, L"방향"},
    {IDC_WAVE_TWIST, &RingWave::twistDegreesPerMeter, L"비틀림"},
    {IDC_WAVE_SHARPNESS, &RingWave::sharpness, L"뾰족함"},
    {IDC_WAVE_WIDTH, &RingWave::lobeWidth, L"볼록한 곳 비율"},
    {IDC_WAVE_DEPTH, &RingWave::radiusDepth, L"반경 감소 비율"},
    {IDC_WAVE_LIFT, &RingWave::lift, L"들어 올리는 높이"},
    {IDC_WAVE_LIFT_RADIUS, &RingWave::liftRadius, L"최대 들림 반경"},
    {IDC_WAVE_TILT, &RingWave::tiltDegrees, L"기울기"},
    {IDC_WAVE_FOLD, &RingWave::fold, L"접힘"},
};

struct ShapeDialogState {
    ProfileEditor& editor;
    SorOptions options;
    int selectedWave = -1;
};

void SelectWave(HWND dialog, ShapeDialogState& state, int selected)
{
    state.selectedWave = selected;
    SendDlgItemMessageW(dialog, IDC_WAVE_LIST, LB_SETCURSEL, selected, 0);
    const bool editing = selected >= 0;
    const RingWave wave = editing ? state.options.waves[selected] : RingWave{};
    SetDlgItemTextW(dialog, IDC_WAVE_COUNT, editing ? FormatNumber(wave.count).c_str() : L"");
    EnableWindow(GetDlgItem(dialog, IDC_WAVE_COUNT), editing);
    for (const auto& field : WaveFields) {
        SetDlgItemTextW(dialog, field.control, editing ? FormatNumber(wave.*field.value).c_str() : L"");
        EnableWindow(GetDlgItem(dialog, field.control), editing);
    }
    CheckDlgButton(dialog, IDC_WAVE_POINTED, wave.pointedLobe ? BST_CHECKED : BST_UNCHECKED);
    EnableWindow(GetDlgItem(dialog, IDC_WAVE_POINTED), editing);
    EnableWindow(GetDlgItem(dialog, IDC_WAVE_DELETE), editing);
}

void FillWaveList(HWND dialog, ShapeDialogState& state, int selected)
{
    SendDlgItemMessageW(dialog, IDC_WAVE_LIST, LB_RESETCONTENT, 0, 0);
    for (std::size_t index = 0; index < state.options.waves.size(); ++index) {
        AddListItem(dialog, IDC_WAVE_LIST, L"물결 " + std::to_wstring(index + 1));
    }
    SelectWave(dialog, state, selected);
}

template<typename Number>
bool ReadSetting(HWND dialog, int control, const wchar_t* label, Number& value)
{
    const HWND field = GetDlgItem(dialog, control);
    if (ReadNumber(field, value)) {
        return true;
    }
    const std::wstring message = std::wstring(label) + L" 값을 숫자로 입력합니다.";
    WarnInput(dialog, message.c_str());
    SetFocus(field);
    return false;
}

bool StoreWave(HWND dialog, ShapeDialogState& state)
{
    if (state.selectedWave < 0) {
        return true;
    }
    RingWave wave;
    if (!ReadSetting(dialog, IDC_WAVE_COUNT, L"볼록한 곳 수", wave.count)) {
        return false;
    }
    for (const auto& field : WaveFields) {
        if (!ReadSetting(dialog, field.control, field.label, wave.*field.value)) {
            return false;
        }
    }
    wave.pointedLobe = IsDlgButtonChecked(dialog, IDC_WAVE_POINTED) == BST_CHECKED;
    state.options.waves[state.selectedWave] = wave;
    return true;
}

void ApplyShapeOptions(HWND dialog, ShapeDialogState& state)
{
    if (!ReadSetting(dialog, IDC_STAR_POINTS, L"별 꼭짓점 수", state.options.starPoints)
        || !ReadSetting(dialog, IDC_STAR_RATIO, L"안쪽 반경 비율", state.options.starInnerRatio)
        || !StoreWave(dialog, state)) {
        return;
    }
    state.options.standUpright = IsDlgButtonChecked(dialog, IDC_UPRIGHT) == BST_CHECKED;
    std::string error;
    if (!state.editor.SetOptions(state.options, error)) {
        WarnInput(dialog, Utf8ToWide(error).c_str());
        return;
    }
    EndDialog(dialog, IDOK);
}

INT_PTR CALLBACK ShapeDialog(HWND dialog, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_INITDIALOG) {
        auto& state = *reinterpret_cast<ShapeDialogState*>(lParam);
        SetWindowLongPtrW(dialog, DWLP_USER, static_cast<LONG_PTR>(lParam));
        SetDlgItemTextW(dialog, IDC_STAR_POINTS, FormatNumber(state.options.starPoints).c_str());
        SetDlgItemTextW(dialog, IDC_STAR_RATIO, FormatNumber(state.options.starInnerRatio).c_str());
        CheckDlgButton(dialog, IDC_UPRIGHT, state.options.standUpright ? BST_CHECKED : BST_UNCHECKED);
        FillWaveList(dialog, state, state.options.waves.empty() ? -1 : 0);
        return TRUE;
    }
    if (message != WM_COMMAND) {
        return FALSE;
    }
    auto& state = *reinterpret_cast<ShapeDialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    switch (LOWORD(wParam)) {
    case IDC_WAVE_LIST:
        if (HIWORD(wParam) == LBN_SELCHANGE) {
            const int next = ListSelection(dialog, IDC_WAVE_LIST);
            if (StoreWave(dialog, state)) {
                SelectWave(dialog, state, next);
            } else {
                SendDlgItemMessageW(dialog, IDC_WAVE_LIST, LB_SETCURSEL, state.selectedWave, 0);
            }
            return TRUE;
        }
        break;
    case IDC_WAVE_ADD:
        if (StoreWave(dialog, state)) {
            state.options.waves.emplace_back();
            FillWaveList(dialog, state, static_cast<int>(state.options.waves.size()) - 1);
        }
        return TRUE;
    case IDC_WAVE_DELETE:
        if (state.selectedWave >= 0) {
            state.options.waves.erase(state.options.waves.begin() + state.selectedWave);
            FillWaveList(dialog, state, std::min(state.selectedWave, static_cast<int>(state.options.waves.size()) - 1));
        }
        return TRUE;
    case IDOK:
        ApplyShapeOptions(dialog, state);
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

}

void EditProfilePoints(HWND owner, ProfileEditor& editor)
{
    const auto selected = editor.SelectedPoint();
    PointDialogState state{editor, editor.Profile(),
                           selected ? static_cast<int>(*selected) : (editor.Profile().empty() ? -1 : 0)};
    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_PROFILE_POINTS),
                       owner, PointDialog, reinterpret_cast<LPARAM>(&state)) == -1) {
        WarnInput(owner, L"프로파일 좌표 창을 열 수 없습니다.");
    }
}

bool EditShapeOptions(HWND owner, ProfileEditor& editor)
{
    ShapeDialogState state{editor, editor.Options()};
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SHAPE_OPTIONS),
                                          owner, ShapeDialog, reinterpret_cast<LPARAM>(&state));
    if (result == -1) {
        WarnInput(owner, L"형상 설정 창을 열 수 없습니다.");
    }
    return result == IDOK;
}

}
