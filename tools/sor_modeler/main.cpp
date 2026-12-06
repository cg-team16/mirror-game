#include "ModelerControls.h"
#include "ModelPresets.h"
#include "ModelerView.h"
#include "ProfileEditor.h"
#include "SorMesh.h"
#include "platform/OpenGlHost.h"
#include "shared/MeshIo.h"

#include <commdlg.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>
#include <utility>

namespace {

using prince::ModelPreset;
using prince::Utf8ToWide;

constexpr double DegreesPerSecond = 40.0;  // 미리보기가 Y축으로 도는 속도

// 메시 크기를 "정점 n개, 삼각형 m개 · 반경 0.275 m, 높이 0.747 m" 형태로 적는다.
std::wstring DescribeMesh(const prince::MeshData& mesh)
{
    const prince::MeshExtent extent = prince::MeasureMesh(mesh);
    std::wostringstream text;
    text << L"정점 " << mesh.vertices.size() << L"개, 삼각형 " << mesh.triangles.size() << L"개 · 반경 "
         << std::fixed << std::setprecision(3) << extent.maxRadius << L" m, 높이 " << extent.maxY << L" m";
    return text.str();
}

// ---- 내보내기: SorModeler.exe --export <폴더> ----------------------------------------

// 명령줄에 "--export 폴더"가 있으면 폴더를 돌려준다. 폴더를 생략하면 현재 폴더(.)다. 없으면 빈 값이다.
std::wstring ExportFolderFromCommandLine(const wchar_t* commandLine)
{
    const std::wstring text = commandLine != nullptr ? commandLine : L"";
    const std::wstring flag = L"--export";
    const std::size_t at = text.find(flag);
    if (at == std::wstring::npos) {
        return {};
    }
    std::wstring folder = text.substr(at + flag.size());
    const std::size_t first = folder.find_first_not_of(L" \t\"");
    const std::size_t last = folder.find_last_not_of(L" \t\"");
    folder = first == std::wstring::npos ? L"." : folder.substr(first, last - first + 1);
    return folder;
}

// 네 모델을 만들어 폴더에 저장하고 결과를 안내 창으로 보여 준다. 모두 성공하면 0을 돌려준다.
int ExportPresets(const std::wstring& folderText)
{
    const std::filesystem::path folder(folderText);
    std::error_code code;
    const std::filesystem::path shown = std::filesystem::absolute(folder, code);
    std::wstring report = L"저장 폴더: " + (code ? folder : shown).wstring() + L"\n\n";
    bool allSaved = true;
    for (const ModelPreset& preset : prince::GetModelPresets()) {
        prince::MeshData mesh;
        std::string buildError;
        prince::MeshIoError saveError;
        report += Utf8ToWide(preset.fileName) + L": ";
        if (!prince::BuildSorMesh(preset.profile, preset.stepDegrees, mesh, buildError, preset.options)) {
            report += L"생성 실패 - " + Utf8ToWide(buildError) + L"\n";
            allSaved = false;
        } else if (!prince::SaveMeshFile(folder / preset.fileName, mesh, saveError)) {
            report += L"저장 실패 - " + Utf8ToWide(prince::FormatMeshIoError(saveError)) + L"\n";
            allSaved = false;
        } else {
            report += DescribeMesh(mesh) + L"\n";
        }
    }
    const UINT icon = allSaved ? static_cast<UINT>(MB_ICONINFORMATION) : static_cast<UINT>(MB_ICONERROR);
    MessageBoxW(nullptr, report.c_str(), allSaved ? L"SOR Modeler | 내보내기 완료" : L"SOR Modeler | 내보내기 실패",
                static_cast<UINT>(MB_OK) | icon);
    return allSaved ? 0 : 1;
}

// ---- 대화형 모델러 ------------------------------------------------------------------------

prince::ProfileEditor editor;
void SaveEditedModel();
void ShowControls();
prince::ModelerControls controls(editor, SaveEditedModel, ShowControls);
bool controlDown = false;
const auto previewStart = std::chrono::steady_clock::now();
std::wstring lastTitle;

HWND ModelerWindow()
{
    // 창 핸들은 이 파일의 제목·대화상자에만 쓴다. 렌더링과 입력 루프는 공용 호스트가 관리한다.
    const HDC context = wglGetCurrentDC();
    return context != nullptr ? WindowFromDC(context) : nullptr;
}

void ShowControls()
{
    MessageBoxW(ModelerWindow(),
                L"왼쪽 화면의 회전축 오른쪽을 클릭해 점을 추가합니다.\n"
                L"기존 점을 끌어 옮기고, 오른쪽 클릭이나 Delete로 지웁니다.\n"
                L"점 좌표에서 입력 순서와 반경·높이를 확인하고 조정할 수 있습니다.\n\n"
                L"1~4로 장미·별·모자·가로등을 불러오고 N으로 빈 윤곽을 시작합니다.\n"
                L"F를 누르면 현재 윤곽에 화면을 맞춥니다.\n"
                L"분할 수 또는 회전 간격을 입력합니다. 별에서는 형상 설정에서 꼭짓점 수를 바꿉니다.\n"
                L"화면에 포커스가 있을 때 ← / →로 분할 수를 바꿀 수 있습니다.\n"
                L"Ctrl+S로 현재 메시를 .dat 파일에 저장합니다. Esc로 닫습니다.",
                L"SOR 모델러 사용법", MB_OK | MB_ICONINFORMATION);
}

void SaveEditedModel()
{
    const HWND window = ModelerWindow();
    if (!controls.HasValidResolution()) {
        MessageBoxW(window, controls.ResolutionError(), L"저장할 메시지가 없습니다", MB_OK | MB_ICONWARNING);
        return;
    }
    // 키 입력이 다음 그리기보다 먼저 올 수 있으므로 저장 전에 최신 윤곽으로 메시를 만든다.
    editor.RefreshMesh();
    const prince::MeshData* mesh = editor.CurrentMesh();
    if (mesh == nullptr) {
        const auto message = Utf8ToWide(editor.MeshError());
        MessageBoxW(window, message.c_str(), L"저장할 메시가 없습니다", MB_OK | MB_ICONWARNING);
        return;
    }

    const ModelPreset* preset = editor.Preset();
    const std::wstring suggested = preset != nullptr
        ? L"edited-" + Utf8ToWide(preset->fileName)
        : L"model.dat";
    std::wstring pathBuffer(32768, L'\0');
    pathBuffer.replace(0, suggested.size(), suggested);

    // 저장 대화상자가 한글 파일명과 .dat 확장자를 처리한다. 같은 파일은 덮어쓰기 전에 확인한다.
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = window;
    dialog.lpstrFilter = L"SOR 메시 (*.dat)\0*.dat\0";
    dialog.lpstrFile = pathBuffer.data();
    dialog.nMaxFile = static_cast<DWORD>(pathBuffer.size());
    dialog.lpstrTitle = L"SOR 메시 저장";
    dialog.lpstrDefExt = L"dat";
    dialog.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) {
        const DWORD error = CommDlgExtendedError();
        if (error != 0) {
            const auto message = L"저장 위치를 선택할 수 없습니다. Windows 오류 " + std::to_wstring(error);
            MessageBoxW(window, message.c_str(), L"SOR 메시 저장", MB_OK | MB_ICONERROR);
        }
        return;
    }

    const std::filesystem::path path(pathBuffer.c_str());
    prince::MeshIoError error;
    if (!prince::SaveMeshFile(path, *mesh, error)) {
        const auto message = Utf8ToWide(prince::FormatMeshIoError(error));
        MessageBoxW(window, message.c_str(), L"SOR 메시 저장 실패", MB_OK | MB_ICONERROR);
        return;
    }

    const auto message = path.wstring() + L"\n" + DescribeMesh(*mesh);
    MessageBoxW(window, message.c_str(), L"SOR 메시 저장 완료", MB_OK | MB_ICONINFORMATION);
}

void HandleKey(int key, bool pressed)
{
    if (key == VK_CONTROL) {
        controlDown = pressed;
        return;
    }
    if (!pressed) {
        return;
    }
    if (key >= '1' && key <= '4') {
        controls.LoadPreset(static_cast<std::size_t>(key - '1'));
        return;
    }

    switch (key) {
    case 'N':
        controls.NewProfile();
        break;
    case 'F':
        editor.FitProfile();
        break;
    case VK_DELETE:
        editor.DeleteSelectedPoint();
        break;
    case VK_LEFT:
        controls.AdjustSegments(-1);
        break;
    case VK_RIGHT:
        controls.AdjustSegments(1);
        break;
    case 'S':
        if (controlDown) {
            SaveEditedModel();
        }
        break;
    case VK_F1:
        ShowControls();
        break;
    default:
        break;
    }
}

void HandleMouseButton(prince::MouseButton button, bool pressed, int x, int y)
{
    const int canvasY = y - prince::ModelerControls::CanvasTop;
    if (button == prince::MouseButton::Left) {
        if (pressed) {
            editor.BeginEdit(x, canvasY);
        } else {
            editor.EndEdit();
        }
    } else if (button == prince::MouseButton::Right && pressed) {
        editor.DeletePointAt(x, canvasY);
    }
}

void DrawFrame(int width, int height)
{
    static bool attached = false;
    if (!attached) {
        if (!controls.Attach(ModelerWindow())) {
            MessageBoxW(ModelerWindow(), L"모델러 조작 영역을 만들 수 없습니다.", L"SOR 모델러", MB_OK | MB_ICONERROR);
            PostQuitMessage(1);
            return;
        }
        attached = true;
    }
    constexpr int top = prince::ModelerControls::CanvasTop;
    constexpr int bottom = prince::ModelerControls::CanvasBottom;
    controls.Layout(width, height);
    editor.Resize(width, std::max(0, height - top - bottom));
    editor.RefreshMesh();
    controls.UpdateStatus();
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - previewStart).count();
    const auto yaw = static_cast<float>(std::fmod(seconds * DegreesPerSecond, 360.0));
    auto view = editor.View(yaw);
    controls.ApplyViewSettings(view);
    prince::DrawModelerView(width, height, top, bottom, view);

    // 상세 설정과 생성 결과는 창 안의 입력 및 상태 표시줄에서 확인한다.
    const ModelPreset* preset = editor.Preset();
    std::wstring title = L"SOR 모델러 | ";
    title += preset != nullptr ? preset->displayName : L"새 프로파일";
    if (const HWND window = ModelerWindow(); window != nullptr && title != lastTitle) {
        SetWindowTextW(window, title.c_str());
        lastTitle = std::move(title);
    }
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    // 저장소 루트에서 "SorModeler.exe --export assets\models"로 실행하면 창을 열지 않고 네 모델을 저장한다.
    const std::wstring exportFolder = ExportFolderFromCommandLine(commandLine);
    if (!exportFolder.empty()) {
        return ExportPresets(exportFolder);
    }

    editor.LoadPreset(0);
    prince::OpenGlInputCallbacks callbacks;
    callbacks.onKey = HandleKey;
    callbacks.onMouseButton = HandleMouseButton;
    callbacks.onCursorMove = [](int x, int y) { editor.MovePoint(x, y - prince::ModelerControls::CanvasTop); };
    callbacks.onFocusLost = [] {
        // 창 밖으로 나가거나 저장 대화상자를 열면 이전 눌림 상태가 이어지지 않게 정리한다.
        controlDown = false;
        editor.EndEdit();
    };
    return prince::RunOpenGlWindow(L"SOR 모델러", DrawFrame, callbacks);
}
