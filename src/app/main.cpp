#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>
#include <shellapi.h>

#include "game/GameSession.h"
#include "game/MazeGenerator.h"
#include "platform/AssetPath.h"
#include "platform/OpenGlHost.h"
#include "player/PlayerCamera.h"
#include "player/PlayerMotion.h"
#include "world/WorldRenderer.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace {

// 시작 시점부터 창 제목에서 목표 진행과 조작법을 확인할 수 있다.
constexpr wchar_t InitialTitle[] =
    L"Escape Mirror | 수집 0/3 | 출구 잠김 | WASD 이동 · 마우스 시점 · Esc 종료";

// 기본 게임과 시연용 실행 방법을 선택하는 시작 인자다.
struct LaunchOptions {
    std::uint32_t seed = prince::DefaultMazeSeed; // 기본 모드에서 벽과 배치를 재현할 시드다.
    bool useFixture = false;                     // 팀 공유 고정 미로를 선택하는 표시다.
};

// text의 십진수 숫자를 uint32 범위에서 읽는다. 부호, 공백, 다른 문자나 초과 값은 거절한다.
std::optional<std::uint32_t> ParseSeed(std::wstring_view text)
{
    if (text.empty()) {
        return std::nullopt;
    }

    std::uint32_t seed = 0; // 지금까지 읽은 자릿수를 누적한다.
    // digit은 이번에 읽는 십진수 문자다.
    for (const wchar_t digit : text) {
        if (digit < L'0' || digit > L'9') {
            return std::nullopt;
        }

        const auto value = static_cast<std::uint32_t>(digit - L'0'); // 이번 자릿수의 값이다.
        if (seed > (std::numeric_limits<std::uint32_t>::max() - value) / 10) {
            return std::nullopt;
        }
        seed = seed * 10 + value;
    }
    return seed;
}

// Windows 명령줄을 기본 실행, --fixture 또는 --seed 실행 중 하나로 해석한다.
std::optional<LaunchOptions> ReadLaunchOptions()
{
    int count = 0; // 실행 파일 이름을 포함하는 전체 인자의 개수다.
    // Windows가 분리한 인자 배열을 사용한 뒤 LocalFree로 해제한다.
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)> args(
        CommandLineToArgvW(GetCommandLineW(), &count), LocalFree);
    if (!args) {
        return std::nullopt;
    }

    if (count == 1) {
        return LaunchOptions{};
    }
    if (count == 2 && std::wstring_view(args.get()[1]) == L"--fixture") {
        return LaunchOptions{prince::DefaultMazeSeed, true};
    }
    if (count == 3 && std::wstring_view(args.get()[1]) == L"--seed") {
        const auto seed = ParseSeed(args.get()[2]); // 사용자가 넘긴 값이 유효한지 확인한다.
        if (seed) {
            return LaunchOptions{*seed, false};
        }
    }
    return std::nullopt;
}

// 로더가 보고한 UTF-8 문자열 text를 Windows 알림 창에 표시할 문자열로 변환한다.
std::wstring Utf8ToWide(std::string_view text)
{
    if (text.empty()) {
        return {};
    }

    const int bytes = static_cast<int>(text.size()); // 입력 오류 메시지의 바이트 수다.
    // Windows 문자열에 필요한 UTF-16 코드 단위의 수다.
    const int length = MultiByteToWideChar(
        CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, nullptr, 0);
    if (length <= 0) {
        return L"오류 메시지를 변환하지 못했습니다.";
    }

    std::wstring wide(static_cast<std::size_t>(length), L'\0'); // 변환 결과를 담을 문자열이다.
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), bytes, wide.data(), length) == 0) {
        return L"오류 메시지를 변환하지 못했습니다.";
    }
    return wide;
}

// 시작 중 발생한 message를 window와 연결된 알림 창에 표시하고 실패 코드를 돌려준다.
int ReportStartupError(HWND window, const std::wstring& message)
{
    MessageBoxW(window, message.c_str(), L"Escape Mirror | 실행 오류", MB_OK | MB_ICONERROR);
    return EXIT_FAILURE;
}

class GameApp {
public:
    // 생성한 layout과 EXE 기준의 assetFolder를 한 번의 게임 실행에 사용한다.
    GameApp(prince::MazeLayout layout, std::filesystem::path assetFolder)
        : session_(std::move(layout)),
          assetFolder_(std::move(assetFolder)),
          pose_(prince::MakeSpawnPose(session_.Layout()))
    {
    }

    // 모델을 읽고 플랫폼 호스트를 시작해 게임이 닫힐 때까지 입력과 렌더링을 연결한다.
    int Run()
    {
        prince::ModelLoadFailure failure; // 모델 로드에 실패한 파일과 파싱 정보를 받는다.
        if (!renderer_.LoadModels(assetFolder_, failure)) {
            // 공용 로더가 기록한 파일 위치와 실패 이유를 함께 표시한다.
            return ReportStartupError(
                nullptr,
                L"모델을 읽을 수 없습니다.\n" + Utf8ToWide(prince::FormatMeshIoError(failure.meshError)));
        }

        prince::OpenGlInputCallbacks callbacks; // 이동·시점 계산에 필요한 입력만 등록한다.
        // key는 가상 키 코드, pressed는 누름 상태다.
        callbacks.onKey = [this](int key, bool pressed) { input_.OnKey(key, pressed); };
        // dx와 dy는 직전 마우스 입력 후 가로·세로 이동량이다.
        callbacks.onMouseDelta = [this](int dx, int dy) { input_.OnMouseDelta(dx, dy); };
        // 창을 전환할 때 이동 키와 누적 이동량이 다음 프레임으로 남지 않게 한다.
        callbacks.onFocusLost = [this] { input_.OnFocusLost(); };

        active_ = this;
        // 호스트가 반환한 종료 코드를 게임 프로세스의 종료 코드로 사용한다.
        const int result = prince::RunOpenGlWindow(InitialTitle, DrawFrame, callbacks);
        active_ = nullptr;
        return result;
    }

private:
    using Clock = std::chrono::steady_clock; // 시각 변경의 영향을 받지 않는 프레임 시간 기준이다.

    // 플랫폼이 호출한 현재 창의 width와 height를 프레임 처리에 전달한다.
    static void DrawFrame(int width, int height)
    {
        active_->Draw(width, height);
    }

    // OpenGL 컨텍스트가 연결된 첫 프레임에서만 텍스처를 업로드한다.
    bool InitializeTextures()
    {
        window_ = WindowFromDC(wglGetCurrentDC());
        prince::TextureLoadFailure failure; // 업로드할 수 없는 텍스처의 경로와 오류를 받는다.
        if (!renderer_.LoadTextures(assetFolder_, failure)) {
            // 문제가 난 텍스처 경로와 창에 표시할 진단 문구를 합친다.
            const std::wstring message =
                L"텍스처를 읽을 수 없습니다.\n" + failure.file.wstring() + L"\n" + Utf8ToWide(failure.message);
            PostQuitMessage(ReportStartupError(window_, message));
            return false;
        }

        // 파일 로드 시간을 플레이어의 첫 이동 시간에 포함하지 않는다.
        lastFrame_ = Clock::now();
        return true;
    }

    // 창 제목에 수집 상태와 출구 상태를 표시하고 탈출 뒤 성공 문구를 유지한다.
    void UpdateTitle() const
    {
        if (session_.HasEscaped()) {
            SetWindowTextW(window_, L"Escape Mirror | 탈출 성공 | 수집 3/3 | Esc 종료");
            return;
        }

        // 출구의 최신 잠금 상태를 수집 개수 및 조작법과 함께 표시한다.
        const wchar_t* exitStatus = session_.IsExitUnlocked() ? L"출구 열림" : L"출구 잠김";
        const std::wstring title =
            L"Escape Mirror | 수집 " + std::to_wstring(session_.CollectedCount()) +
            L"/3 | " + exitStatus + L" | WASD 이동 · 마우스 시점 · Esc 종료";
        SetWindowTextW(window_, title.c_str());
    }

    // width와 height는 렌더링 영역의 크기다. 입력, 이동, 게임 상태, 렌더링 순서로 한 프레임을 처리한다.
    void Draw(int width, int height)
    {
        if (!lastFrame_ && !InitializeTextures()) {
            return;
        }

        const auto now = Clock::now(); // 이번 프레임을 처리하기 시작한 시점이다.
        const float deltaSeconds = std::chrono::duration<float>(now - *lastFrame_).count(); // 프레임 간격(초)이다.
        lastFrame_ = now;

        // 탈출 후에도 마우스 이동량을 소비해 입력이 계속 누적되지 않게 한다.
        const prince::PlayerInput frameInput = input_.TakeFrameInput();
        if (!session_.HasEscaped()) {
            const prince::Vec3 previousFeet = pose_.feet; // 이동 전 발 위치로 출구 통과 여부를 판단한다.
            pose_ = prince::StepPlayer(pose_, frameInput, deltaSeconds,
                                       session_.Layout(), session_.IsExitUnlocked());
            if (session_.Advance(previousFeet, pose_.feet)) {
                UpdateTitle();
            }
        }

        const auto camera = prince::MakeCameraMatrices(pose_, width, height); // 충돌 보정 후 카메라다.
        renderer_.Draw(session_.MakeSceneView(pose_), camera, width, height);
    }

    // 호스트를 실행 중인 인스턴스에 프레임 콜백을 연결한다.
    inline static GameApp* active_ = nullptr;
    prince::GameSession session_;               // 미로와 게임 진행 상태를 보유한다.
    prince::WorldRenderer renderer_;            // 로드된 모델과 텍스처를 사용해 씬을 그린다.
    prince::PlayerInputState input_;            // 프레임마다 키 상태와 마우스 입력을 전달한다.
    std::filesystem::path assetFolder_;         // 현재 실행 파일 옆의 assets 경로다.
    prince::PlayerPose pose_;                   // 충돌 보정이 적용된 현재 발 위치와 시점이다.
    HWND window_ = nullptr;                     // 진행 상태를 제목에 표시할 OpenGL 창이다.
    std::optional<Clock::time_point> lastFrame_; // 텍스처 준비 후부터 기록하는 직전 프레임의 시작 시각이다.
};

}

// 운영체제가 호출하는 게임 진입점에서 실행 옵션과 미로, 에셋 경로를 준비한다.
int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    const auto options = ReadLaunchOptions(); // 기본·고정·지정 시드 모드 중 하나다.
    if (!options) {
        return ReportStartupError(
            nullptr, L"사용 방법\nTheLittlePrince.exe [--fixture | --seed 0~4294967295]");
    }

    // 고정 모드에서는 팀의 공유 예시를 사용하고 일반 모드에서는 지정 시드로 미로를 생성한다.
    auto layout = options->useFixture ? std::optional{prince::MakeFixtureMazeLayout()}
                                      : prince::GenerateMazeLayout(options->seed);
    if (!layout) {
        return ReportStartupError(
            nullptr, L"입구에서 아이템과 출구에 도달할 수 있는 미로를 만들지 못했습니다.");
    }

    std::error_code pathError; // 실행 파일의 경로를 찾는 중 발생한 운영체제 오류를 받는다.
    auto assets = prince::GetAssetFolder(pathError); // EXE와 같은 폴더의 assets 경로다.
    if (pathError) {
        return ReportStartupError(
            nullptr,
            L"실행 파일 옆 assets 폴더 경로를 확인할 수 없습니다. 오류 코드 " + std::to_wstring(pathError.value()));
    }

    GameApp app(std::move(*layout), std::move(assets)); // 창이 닫힐 때까지 살아 있는 게임 인스턴스다.
    return app.Run();
}
