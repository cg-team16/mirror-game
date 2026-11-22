#define WIN32_LEAN_AND_MEAN
#define NOMINMAX  // windows.h의 min·max 매크로가 std::min·std::max를 망가뜨리지 않게 한다.
#include <windows.h>

#include "ModelPresets.h"
#include "ModelerView.h"
#include "SorMesh.h"
#include "platform/OpenGlHost.h"
#include "shared/MeshIo.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace {

using prince::ModelPreset;

constexpr double SecondsPerStep = 2.5;     // 회전 간격 하나를 보여 주는 시간
constexpr double DegreesPerSecond = 40.0;  // 미리보기가 Y축으로 도는 속도
constexpr int WireframeMinStep = 10;       // 이보다 촘촘하면 경계선이 모양을 가리므로 그리지 않는다.

std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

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

// ---- 미리보기 ----------------------------------------------------------------------------

struct ModelerState {
    std::size_t preset = std::numeric_limits<std::size_t>::max();
    int stepDegrees = 0;
    prince::MeshData mesh;
    unsigned meshVersion = 0;
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
};

ModelerState modeler;

// 마우스 입력을 연결하기 전까지는 시간에 따라 모델과 회전 간격을 차례로 바꿔 보여 준다.
// 각 모델은 previewSteps의 간격을 차례로 보여 주고 마지막(최종 간격)에서 다음 모델로 넘어간다.
void PickPreset(double seconds, std::size_t& preset, int& stepDegrees)
{
    const auto& presets = prince::GetModelPresets();
    double cycle = 0.0;
    for (const ModelPreset& model : presets) {
        cycle += SecondsPerStep * static_cast<double>(model.previewSteps.size());
    }
    double t = std::fmod(seconds, cycle);
    for (std::size_t i = 0; i < presets.size(); ++i) {
        for (const int step : presets[i].previewSteps) {
            if (t < SecondsPerStep) {
                preset = i;
                stepDegrees = step;
                return;
            }
            t -= SecondsPerStep;
        }
    }
    preset = 0;
    stepDegrees = presets[0].stepDegrees;
}

// 모델이나 회전 간격이 바뀌었을 때만 메시를 다시 만든다. 결과는 VS의 출력(Output) 창에 기록한다.
void RebuildMeshIfNeeded(std::size_t preset, int stepDegrees)
{
    if (preset == modeler.preset && stepDegrees == modeler.stepDegrees) {
        return;
    }
    modeler.preset = preset;
    modeler.stepDegrees = stepDegrees;

    const ModelPreset& model = prince::GetModelPresets()[preset];
    std::string error;
    std::wstring log = L"[SOR 미리보기] " + std::wstring(model.displayName) + L" · " + std::to_wstring(stepDegrees)
                       + L"도 · ";
    if (prince::BuildSorMesh(model.profile, stepDegrees, modeler.mesh, error, model.options)) {
        ++modeler.meshVersion;
        log += DescribeMesh(modeler.mesh) + L"\n";
    } else {
        log += L"생성 실패: " + Utf8ToWide(error) + L"\n";  // 실패하면 이전 메시를 그대로 보여 준다.
    }
    OutputDebugStringW(log.c_str());
}

void DrawFrame(int width, int height)
{
    const double seconds =
        std::chrono::duration<double>(std::chrono::steady_clock::now() - modeler.start).count();
    std::size_t preset = 0;
    int stepDegrees = 0;
    PickPreset(seconds, preset, stepDegrees);
    RebuildMeshIfNeeded(preset, stepDegrees);

    prince::ModelerViewState view;
    view.profile = &prince::GetModelPresets()[modeler.preset].profile;
    view.mesh = &modeler.mesh;
    view.meshVersion = modeler.meshVersion;
    view.yawDegrees = static_cast<float>(std::fmod(seconds * DegreesPerSecond, 360.0));
    view.showWireframe = modeler.stepDegrees >= WireframeMinStep;
    prince::DrawModelerView(width, height, view);
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR commandLine, int)
{
    // 저장소 루트에서 "SorModeler.exe --export assets\models"로 실행하면 창을 열지 않고 네 모델을 저장한다.
    const std::wstring exportFolder = ExportFolderFromCommandLine(commandLine);
    if (!exportFolder.empty()) {
        return ExportPresets(exportFolder);
    }
    return prince::RunOpenGlWindow(L"SOR Modeler | 미리보기", DrawFrame);
}
