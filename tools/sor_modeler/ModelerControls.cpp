#include "ModelerControls.h"

#include "ModelerDialogs.h"
#include "ProfileEditor.h"

#include <commctrl.h>

#include <algorithm>
#include <iomanip>
#include <utility>

namespace prince {
namespace {

enum ControlId {
    Presets = 100,
    New = 101,
    Fit = 102,
    Points = 103,
    Delete = 104,
    Shape = 105,
    Help = 106,
    Segments = 110,
    Angle = 111,
    Build = 112,
    Wireframe = 113,
    Lighting = 114,
    Save = 115,
    Status = 116,
    PresetsLabel = 120,
    SegmentsLabel = 121,
    AngleLabel = 122,
    ProfileHeading = 123,
    PreviewHeading = 124,
};

constexpr COLORREF BandColor = RGB(17, 24, 38);
constexpr COLORREF EditColor = RGB(34, 48, 70);
constexpr COLORREF TextColor = RGB(225, 234, 245);
constexpr DWORD Button = WS_TABSTOP | BS_PUSHBUTTON;
constexpr DWORD Editor = WS_TABSTOP | ES_AUTOHSCROLL;
constexpr DWORD CheckBox = WS_TABSTOP | BS_AUTOCHECKBOX;
constexpr DWORD Label = SS_LEFT | SS_CENTERIMAGE;
constexpr int MinWindowWidth = 814;
constexpr int MinWindowHeight = 420;
constexpr int DegreesInTurn = 360;
constexpr int AnglePrecision = 6;
constexpr double AngleTolerance = 0.00000051; // 6자리로 표시한 각도를 다시 써도 같은 분할 수가 된다.

struct ControlSpec {
    ControlId id;
    const wchar_t* windowClass;
    const wchar_t* text;
    DWORD style;
    int x, y, width, height; // y가 음수면 창 아래쪽을 기준으로 둔다.
};

constexpr ControlSpec Controls[] = {
    {PresetsLabel, L"STATIC", L"프리셋", Label, 13, 11, 55, 26},
    {Presets, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 72, 11, 111, 130},
    {New, L"BUTTON", L"새 프로파일", Button, 193, 10, 101, 27},
    {Fit, L"BUTTON", L"화면 맞춤", Button, 302, 10, 92, 27},
    {Points, L"BUTTON", L"점 좌표…", Button, 402, 10, 89, 27},
    {Delete, L"BUTTON", L"점 삭제", Button, 499, 10, 74, 27},
    {Shape, L"BUTTON", L"형상 설정…", Button, 581, 10, 98, 27},
    {Help, L"BUTTON", L"사용법", Button, 687, 10, 72, 27},

    {ProfileHeading, L"STATIC", L"2D 프로파일   ·   r, y (m)", Label, 13, 44, 220, 22},
    {PreviewHeading, L"STATIC", L"3D 실시간 미리보기", Label, 13, 44, 220, 22},

    {SegmentsLabel, L"STATIC", L"분할 수 (N)", Label, 13, -61, 83, 27},
    {Segments, L"EDIT", L"", Editor, 97, -59, 54, 23},
    {AngleLabel, L"STATIC", L"회전 간격 (°)", Label, 170, -61, 89, 27},
    {Angle, L"EDIT", L"", Editor, 260, -59, 77, 23},
    {Build, L"BUTTON", L"생성", Button, 349, -61, 69, 27},
    {Wireframe, L"BUTTON", L"와이어프레임", CheckBox, 432, -61, 116, 27},
    {Lighting, L"BUTTON", L"조명", CheckBox, 550, -61, 65, 27},
    {Save, L"BUTTON", L".dat 저장…", Button, 628, -61, 108, 27},
    {Status, L"STATIC", L"", Label | SS_ENDELLIPSIS, 13, -29, 0, 22},
};

std::wstring AngleText(int segments)
{
    std::wostringstream text;
    text.imbue(std::locale::classic());
    text << std::fixed << std::setprecision(AnglePrecision) << static_cast<double>(DegreesInTurn) / segments;
    std::wstring result = text.str();
    result.erase(result.find_last_not_of(L'0') + 1);
    if (result.back() == L'.') {
        result.pop_back();
    }
    return result;
}

}

ModelerControls::ModelerControls(ProfileEditor& editor, void (*saveModel)(), void (*showHelp)())
    : editor_(editor), saveModel_(saveModel), showHelp_(showHelp)
{
}

ModelerControls::~ModelerControls()
{
    if (bandBrush_ != nullptr) {
        DeleteObject(bandBrush_);
    }
    if (editBrush_ != nullptr) {
        DeleteObject(editBrush_);
    }
}

bool ModelerControls::Attach(HWND window)
{
    window_ = window;
    bandBrush_ = CreateSolidBrush(BandColor);
    editBrush_ = CreateSolidBrush(EditColor);
    if (window_ == nullptr || bandBrush_ == nullptr || editBrush_ == nullptr
        || !SetWindowSubclass(window_, HandleWindow, 1, reinterpret_cast<DWORD_PTR>(this))) {
        return false;
    }

    // 이 창의 자식 컨트롤을 GL 버퍼와 분리한다. 공용 호스트나 게임 창에는 이 스타일을 추가하지 않는다.
    SetWindowLongPtrW(window_, GWL_STYLE, GetWindowLongPtrW(window_, GWL_STYLE) | WS_CLIPCHILDREN);
    SetWindowPos(window_, nullptr, 0, 0, 0, 0,
                 SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    const auto module = GetModuleHandleW(nullptr);
    const auto font = reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT));
    for (const auto& spec : Controls) {
        const DWORD edge = spec.id == Segments || spec.id == Angle ? WS_EX_CLIENTEDGE : 0;
        const HWND child = CreateWindowExW(edge, spec.windowClass, spec.text, WS_CHILD | WS_VISIBLE | spec.style,
                                           0, 0, spec.width, spec.height, window_,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(spec.id)), module, nullptr);
        if (child == nullptr) {
            return false;
        }
        SendMessageW(child, WM_SETFONT, font, FALSE);
        if ((spec.style & WS_TABSTOP) != 0) {
            if (!SetWindowSubclass(child, HandleControl, 1, reinterpret_cast<DWORD_PTR>(this))) {
                return false;
            }
            tabStops_.push_back(child);
        }
    }

    const HWND presetList = GetDlgItem(window_, Presets);
    LRESULT selected = CB_ERR;
    for (const ModelPreset& preset : GetModelPresets()) {
        const LRESULT index = SendMessageW(presetList, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(preset.displayName));
        if (&preset == editor_.Preset()) {
            selected = index;
        }
    }
    CheckDlgButton(window_, Lighting, BST_CHECKED);
    WriteResolution();
    SendMessageW(presetList, CB_SETCURSEL, static_cast<WPARAM>(selected), 0);
    return true;
}

void ModelerControls::Layout(int width, int height)
{
    if (width == layoutWidth_ && height == layoutHeight_) {
        return;
    }
    layoutWidth_ = width;
    layoutHeight_ = height;
    for (const auto& spec : Controls) {
        const int x = spec.id == PreviewHeading ? ProfilePanelWidth(width) + spec.x : spec.x;
        const int y = spec.y < 0 ? height + spec.y : spec.y;
        const int controlWidth = spec.id == Status ? std::max(0, width - 2 * spec.x) : spec.width;
        MoveWindow(GetDlgItem(window_, spec.id), x, y, controlWidth, spec.height, TRUE);
    }
}

void ModelerControls::UpdateStatus()
{
    const MeshData* mesh = editor_.CurrentMesh();
    std::wstring status = L"점 " + std::to_wstring(editor_.Profile().size()) + L"개";
    if (const auto selected = editor_.SelectedPoint()) {
        const auto& point = editor_.Profile()[*selected];
        status += L"   ·   선택 " + std::to_wstring(*selected + 1)
               + L"번  (r " + FormatNumber(point.radius) + L", y " + FormatNumber(point.height) + L" m)";
    }
    if (!HasValidResolution()) {
        status = resolutionError_;
    } else if (mesh != nullptr) {
        status += L"   ·   정점 " + std::to_wstring(mesh->vertices.size())
               + L"개   ·   삼각형 " + std::to_wstring(mesh->triangles.size()) + L"개";
        if (editor_.Options().starPoints != 0) {
            status += L"   ·   별 분할 수 = 꼭짓점 수 × 2";
        }
    } else {
        status += L"   ·   " + Utf8ToWide(editor_.MeshError());
    }
    if (status != status_) {
        status_ = std::move(status);
        SetDlgItemTextW(window_, Status, status_.c_str());
    }
    EnableWindow(GetDlgItem(window_, Delete), editor_.SelectedPoint().has_value());
    EnableWindow(GetDlgItem(window_, Build), HasValidResolution());
    EnableWindow(GetDlgItem(window_, Save), HasValidResolution() && mesh != nullptr);
}

void ModelerControls::ApplyViewSettings(ModelerViewState& view) const
{
    view.showLighting = IsDlgButtonChecked(window_, Lighting) == BST_CHECKED;
    view.showWireframe = IsDlgButtonChecked(window_, Wireframe) == BST_CHECKED;
    if (!HasValidResolution()) {
        view.mesh = nullptr;
    }
}

void ModelerControls::LoadPreset(std::size_t index)
{
    editor_.LoadPreset(index);
    SendDlgItemMessageW(window_, Presets, CB_SETCURSEL, index, 0);
    WriteResolution();
}

void ModelerControls::NewProfile()
{
    editor_.NewProfile();
    SendDlgItemMessageW(window_, Presets, CB_SETCURSEL, static_cast<WPARAM>(CB_ERR), 0);
    WriteResolution();
}

void ModelerControls::AdjustSegments(int direction)
{
    const int segments = std::clamp(editor_.Segments() + direction, MinSorSegments, MaxSorSegments);
    if (editor_.SetSegments(segments)) {
        WriteResolution();
    }
}

void ModelerControls::ReadResolution(int id)
{
    if (writingResolution_ || editor_.Options().starPoints != 0) {
        return;
    }
    bool valid = false;
    if (id == Segments) {
        int value = 0;
        valid = ReadNumber(GetDlgItem(window_, Segments), value) && editor_.SetSegments(value);
        resolutionError_ = valid ? nullptr : L"분할 수 (N)에 3~360 사이의 정수를 입력합니다.";
    } else {
        double angle = 0.0;
        if (ReadNumber(GetDlgItem(window_, Angle), angle)
            && angle >= static_cast<double>(DegreesInTurn) / MaxSorSegments
            && angle <= static_cast<double>(DegreesInTurn) / MinSorSegments) {
            const int segments = static_cast<int>(std::lround(DegreesInTurn / angle));
            valid = std::abs(angle - static_cast<double>(DegreesInTurn) / segments) <= AngleTolerance
                    && editor_.SetSegments(segments);
        }
        resolutionError_ = valid ? nullptr : L"360°를 균등하게 나누는 회전 간격을 입력합니다. 11.25°나 30°를 사용할 수 있습니다.";
    }
    if (valid) {
        WriteResolution(id);
    }
    UpdateStatus();
}

void ModelerControls::WriteResolution(int skip)
{
    writingResolution_ = true;
    resolutionError_ = nullptr;
    const bool readOnly = editor_.Options().starPoints != 0;
    SendDlgItemMessageW(window_, Segments, EM_SETREADONLY, readOnly, 0);
    SendDlgItemMessageW(window_, Angle, EM_SETREADONLY, readOnly, 0);
    if (skip != Segments) {
        SetDlgItemTextW(window_, Segments, std::to_wstring(editor_.Segments()).c_str());
    }
    if (skip != Angle) {
        SetDlgItemTextW(window_, Angle, AngleText(editor_.Segments()).c_str());
    }
    writingResolution_ = false;
}

void ModelerControls::CycleFocus(HWND focused)
{
    const bool backwards = GetKeyState(VK_SHIFT) < 0;
    const auto located = std::find(tabStops_.begin(), tabStops_.end(), focused);
    std::ptrdiff_t index = located == tabStops_.end()
        ? (backwards ? static_cast<std::ptrdiff_t>(tabStops_.size()) : -1)
        : std::distance(tabStops_.begin(), located);
    const auto count = static_cast<std::ptrdiff_t>(tabStops_.size());
    for (index += backwards ? -1 : 1; index >= 0 && index < count; index += backwards ? -1 : 1) {
        if (IsWindowEnabled(tabStops_[index])) {
            SetFocus(tabStops_[index]);
            return;
        }
    }
    SetFocus(window_);
}

void ModelerControls::Generate()
{
    if (HasValidResolution()) {
        editor_.RefreshMesh();
    }
    UpdateStatus();
}

bool ModelerControls::Command(int id, int notification)
{
    if (id == Presets && notification == CBN_SELCHANGE) {
        const auto index = SendDlgItemMessageW(window_, Presets, CB_GETCURSEL, 0, 0);
        if (index != CB_ERR) {
            LoadPreset(static_cast<std::size_t>(index));
        }
        return true;
    }
    if ((id == Segments || id == Angle) && notification == EN_CHANGE) {
        ReadResolution(id);
        return true;
    }
    if (notification != BN_CLICKED) {
        return false;
    }
    switch (id) {
    case New:
        NewProfile();
        return true;
    case Fit:
        editor_.FitProfile();
        return true;
    case Points:
        EditProfilePoints(window_, editor_);
        return true;
    case Delete:
        editor_.DeleteSelectedPoint();
        return true;
    case Shape: {
        const bool wasStar = editor_.Options().starPoints != 0;
        if (EditShapeOptions(window_, editor_) && (wasStar || editor_.Options().starPoints != 0)) {
            WriteResolution();
        }
        return true;
    }
    case Help:
        showHelp_();
        return true;
    case Build:
        Generate();
        return true;
    case Save:
        saveModel_();
        return true;
    }
    return false;
}

LRESULT CALLBACK ModelerControls::HandleWindow(HWND window, UINT message, WPARAM key, LPARAM param,
                                               UINT_PTR id, DWORD_PTR data)
{
    auto& ui = *reinterpret_cast<ModelerControls*>(data);
    switch (message) {
    case WM_NCDESTROY:
        RemoveWindowSubclass(window, HandleWindow, id);
        break;
    case WM_COMMAND:
        if (ui.Command(LOWORD(key), HIWORD(key))) {
            return 0;
        }
        break;
    case WM_GETMINMAXINFO: {
        auto& sizes = *reinterpret_cast<MINMAXINFO*>(param);
        sizes.ptMinTrackSize.x = MinWindowWidth;
        sizes.ptMinTrackSize.y = MinWindowHeight;
        return 0;
    }
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
        SetFocus(window);
        break;
    case WM_KEYDOWN:
        if (key == VK_TAB) {
            ui.CycleFocus(window);
            return 0;
        }
        break;
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN: {
        const int controlId = GetDlgCtrlID(reinterpret_cast<HWND>(param));
        const bool edit = controlId == Segments || controlId == Angle;
        const auto dc = reinterpret_cast<HDC>(key);
        SetTextColor(dc, TextColor);
        SetBkColor(dc, edit ? EditColor : BandColor);
        return reinterpret_cast<LRESULT>(edit ? ui.editBrush_ : ui.bandBrush_);
    }
    }
    return DefSubclassProc(window, message, key, param);
}

LRESULT CALLBACK ModelerControls::HandleControl(HWND window, UINT message, WPARAM key, LPARAM param,
                                                UINT_PTR id, DWORD_PTR data)
{
    auto& ui = *reinterpret_cast<ModelerControls*>(data);
    const int control = GetDlgCtrlID(window);
    if (message == WM_NCDESTROY) {
        RemoveWindowSubclass(window, HandleControl, id);
    } else if (message == WM_KEYDOWN) {
        if (key == VK_TAB) {
            ui.CycleFocus(window);
            return 0;
        }
        if (key == VK_F1) {
            ui.showHelp_();
            return 0;
        }
        if (key == VK_ESCAPE && (control != Presets || !SendMessageW(window, CB_GETDROPPEDSTATE, 0, 0))) {
            PostMessageW(ui.window_, WM_CLOSE, 0, 0);
            return 0;
        }
        if (key == 'S' && GetKeyState(VK_CONTROL) < 0) {
            ui.saveModel_();
            return 0;
        }
        if (key == VK_RETURN && control != Presets) {
            if (control == Segments || control == Angle) {
                ui.Generate();
            } else {
                SendMessageW(window, BM_CLICK, 0, 0);
            }
            return 0;
        }
    } else if (message == WM_CHAR && (key == VK_TAB || key == 19 || (key == VK_RETURN && control != Presets))) {
        return 0; // WM_KEYDOWN에서 처리한 Tab, Ctrl+S, Enter를 편집 칸에 입력하지 않는다.
    }
    return DefSubclassProc(window, message, key, param);
}

}
