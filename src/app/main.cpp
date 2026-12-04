#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>
#include <shellapi.h>

#include "app/GameAudio.h"
#include "app/GameUi.h"
#include "game/GameSession.h"
#include "game/MazeGenerator.h"
#include "platform/AssetPath.h"
#include "platform/OpenGlHost.h"
#include "player/PlayerCamera.h"
#include "player/PlayerMotion.h"
#include "world/WorldRenderer.h"

#include <algorithm>
#include <chrono>
#include <cmath>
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

constexpr wchar_t InitialTitle[] = L"Escape Mirror | 게임 시작";
constexpr wchar_t LockedExitMessage[] = L"아직 문을 열 수 없습니다! 아이템을 모두 모아주세요!";
constexpr float StepDistanceMeters = 0.85f;

// 기본 게임과 시연용 실행 방법을 선택하는 시작 인자다.
struct LaunchOptions {
    std::uint32_t seed = prince::DefaultMazeSeed; // 기본 모드에서 벽과 배치를 재현할 시드다.
    bool useFixture = false;                     // 팀 공유 고정 미로를 선택하는 표시다.
};

// ReadLaunchOptions가 --seed를 받았을 때 호출한다. 십진수만 허용하고 uint32 범위를 넘기기 전에
// 중단하여 미로 생성기로 잘못된 시드가 전달되지 않게 한다.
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

// wWinMain이 창을 만들기 전 호출한다. Windows 명령행 분리 결과에서 기본, --fixture, --seed를
// 구분하고 인자가 유효하지 않을 때는 실패를 전달해 사용 안내가 표시되게 한다.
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

// 모델이나 텍스처 로드에 실패하면 Run과 InitializeTextures가 호출한다. 공용 로더의 UTF-8
// 오류를 Win32 알림에 쓸 UTF-16으로 변환하고 잘못된 문자열은 진단 문구로 바꾼다.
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

// wWinMain, Run, InitializeTextures가 시작 실패 이벤트에서 호출한다. Win32 알림으로 파일이나
// 인자 문제를 표시하고, 호스트 종료 또는 프로세스 반환에 사용할 실패 코드를 돌려준다.
int ReportStartupError(HWND window, const std::wstring& message)
{
    MessageBoxW(window, message.c_str(), L"Escape Mirror | 실행 오류", MB_OK | MB_ICONERROR);
    return EXIT_FAILURE;
}

class GameApp {
public:
    // wWinMain이 인자와 에셋을 확인한 뒤 생성한다. 세션이 미로 배치를 소유하고, 앱은 같은 배치를
    // 플레이어 스폰 계산과 화면 상태 생성에 사용한다.
    GameApp(prince::MazeLayout layout, std::filesystem::path assetFolder)
        : session_(std::move(layout)),
          assetFolder_(std::move(assetFolder)),
          pose_(prince::MakeSpawnPose(session_.Layout()))
    {
    }

    // wWinMain이 앱을 실행할 때 호출한다. 모델과 효과음을 읽고 입력·프레임 함수를 Win32 호스트에
    // 연결한다. CG_Prac01 5쪽, Prac03 8~16쪽의 이벤트 콜백 개념을 이 프로젝트의 WGL 창에 적용한다.
    int Run()
    {
        prince::ModelLoadFailure failure; // 모델 로드에 실패한 파일과 파싱 정보를 받는다.
        if (!renderer_.LoadModels(assetFolder_, failure)) {
            // 공용 로더가 기록한 파일 위치와 실패 이유를 함께 표시한다.
            return ReportStartupError(
                nullptr,
                L"모델을 읽을 수 없습니다.\n" + Utf8ToWide(prince::FormatMeshIoError(failure.meshError)));
        }

        audio_.Initialize(assetFolder_);
        prince::OpenGlInputCallbacks callbacks;
        callbacks.onKey = [this](int key, bool pressed) { OnKey(key, pressed); };
        callbacks.onMouseButton = [this](prince::MouseButton button, bool pressed, int x, int y) {
            OnMouseButton(button, pressed, x, y);
        };
        callbacks.onCursorMove = [this](int x, int y) { OnCursorMove(x, y); };
        callbacks.onMouseDelta = [this](int dx, int dy) { OnMouseDelta(dx, dy); };
        callbacks.onFocusLost = [this] { OnFocusLost(); };

        active_ = this;
        // 호스트가 반환한 종료 코드를 게임 프로세스의 종료 코드로 사용한다.
        const int result = prince::RunOpenGlWindow(InitialTitle, DrawFrame, callbacks);
        active_ = nullptr;
        return result;
    }

private:
    using Clock = std::chrono::steady_clock; // 시각 변경의 영향을 받지 않는 프레임 시간 기준이다.

    // OpenGlHost가 현재 WGL 컨텍스트에서 매 프레임 호출한다. 앱 인스턴스가 가진 세션과 렌더러에
    // 클라이언트 영역 크기를 전달한다. CG_Prac04 12~16쪽의 더블 버퍼 표현 단계에 해당한다.
    static void DrawFrame(int width, int height)
    {
        active_->Draw(width, height);
    }

    // Draw의 첫 프레임에 호출된다. 현재 WGL 컨텍스트를 전제로 CG_Prac09 3~6쪽의 텍스처를
    // 준비한다. 성공하면 프레임 시각을 잡고, 먼저 도착한 메뉴 입력까지 창 제목에 반영한다.
    // 실패하면 진단 알림을 띄운 뒤 창을 종료한다.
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
        texturesReady_ = true;
        UpdateTitle();
        return true;
    }

    // Win32 마우스 콜백이 현재 창의 픽셀 좌표를 넘길 때 호출한다. 실제 클라이언트 크기로
    // GameUi와 같은 배치를 사용하여 CG_Prac03 21~28쪽의 클릭 위치 판정을 적용한다.
    prince::UiAction ActionAt(int x, int y) const
    {
        RECT area{};
        if (!window_ || !GetClientRect(window_, &area)) {
            return prince::UiAction::None;
        }
        return prince::GameUi::HitTest(screen_, area.right, area.bottom, x, y);
    }

    // Win32Input의 마우스 버튼 이벤트가 호출한다. 왼쪽 누름이 버튼 안에서 발생했을 때만 실행한다.
    // 포커스를 잃을 때 플랫폼이 보내는 가상 버튼 해제는 메뉴 동작을 발생시키지 않는다.
    void OnMouseButton(prince::MouseButton button, bool pressed, int x, int y)
    {
        if (button == prince::MouseButton::Left && pressed) {
            Execute(ActionAt(x, y));
        }
    }

    // Win32Input의 절대 좌표 이동 이벤트에서 호출한다. 메뉴 위 포인터가 버튼 안에 들어오면
    // 다음 UI 프레임에서 키보드와 같은 중심 선택을 강조한다.
    void OnCursorMove(int x, int y)
    {
        const auto action = ActionAt(x, y);
        if (action != prince::UiAction::None) {
            selection_ = action;
        }
    }

    // Win32Input의 상대 마우스 이벤트가 호출한다. 탐색 중에만 시점 입력을 넘겨 메뉴와 비행 장면에서
    // 포인터 움직임이 카메라에 반영되지 않게 한다. CG_Prac03 17~28쪽의 입력 콜백을 응용한다.
    void OnMouseDelta(int dx, int dy)
    {
        if (screen_ == prince::GameScreen::Playing) {
            input_.OnMouseDelta(dx, dy);
        }
    }

    // Win32Input이 창 포커스 상실을 전달할 때 호출한다. 누른 키, 이동 거리와 효과음을 초기화해
    // 창으로 돌아왔을 때 앞 화면의 입력이나 소리가 남지 않게 한다.
    void OnFocusLost()
    {
        input_.OnFocusLost();
        stepDistance_ = 0.0f;
        audio_.Reset();
    }

    // Win32Input 키 누름·해제 이벤트를 받아 게임 중에는 PlayerInputState로 넘긴다. 메뉴에서는
    // CG_Prac03 17~20쪽처럼 개별 키 이벤트로 버튼 포커스와 Enter/F1 동작을 결정한다.
    void OnKey(int key, bool pressed)
    {
        using prince::GameScreen;
        using prince::UiAction;
        if (screen_ == GameScreen::Playing) {
            input_.OnKey(key, pressed);
            return;
        }
        if (!pressed || screen_ == GameScreen::EscapeFlight) {
            return;
        }
        if (key == VK_RETURN) {
            Execute(selection_);
        } else if (key == VK_F1 && screen_ == GameScreen::Title) {
            Execute(UiAction::Controls);
        } else if ((key == VK_F1 || key == VK_BACK) && screen_ == GameScreen::Controls) {
            Execute(UiAction::Back);
        } else if (key == VK_TAB || key == VK_UP || key == VK_DOWN || key == VK_LEFT || key == VK_RIGHT) {
            if (screen_ == GameScreen::Title) {
                selection_ = selection_ == UiAction::Start ? UiAction::Controls : UiAction::Start;
            } else if (screen_ == GameScreen::Results) {
                selection_ = selection_ == UiAction::Restart ? UiAction::Quit : UiAction::Restart;
            }
        }
    }

    // 마우스 또는 키보드로 선택한 메뉴 동작을 실행한다. 새 게임 이벤트에서 세션과 시계·이동음·입력
    // 버퍼를 함께 초기화하고, 조작법과 종료 이벤트는 해당 화면 또는 Win32 종료로 이어진다.
    void Execute(prince::UiAction action)
    {
        using prince::GameScreen;
        using prince::UiAction;
        switch (action) {
        case UiAction::Start:
        case UiAction::Restart:
            session_.Reset();
            pose_ = prince::MakeSpawnPose(session_.Layout());
            OnFocusLost();
            lastFrame_ = Clock::now();
            flightSeconds_ = 0.0f;
            showLockedExitHint_ = false;
            screen_ = GameScreen::Playing;
            selection_ = UiAction::None;
            break;
        case UiAction::Controls:
            screen_ = GameScreen::Controls;
            selection_ = UiAction::Back;
            break;
        case UiAction::Back:
            screen_ = GameScreen::Title;
            selection_ = UiAction::Start;
            break;
        case UiAction::Quit:
            audio_.Reset();
            PostQuitMessage(EXIT_SUCCESS);
            return;
        case UiAction::None:
            return;
        }
        UpdateTitle();
    }

    // 상태 전환, 수집 또는 출구 이벤트와 첫 텍스처 로드 성공 후에 호출한다. HUD와 같은 값을
    // Win32 창 제목에 기록한다. 첫 프레임보다 입력이 빠르면 창 핸들을 얻은 뒤 다시 표시한다.
    void UpdateTitle() const
    {
        if (!window_) {
            return;
        }
        using prince::GameScreen;
        switch (screen_) {
        case GameScreen::Title:
            SetWindowTextW(window_, InitialTitle);
            return;
        case GameScreen::Controls:
            SetWindowTextW(window_, L"Escape Mirror | 조작법");
            return;
        case GameScreen::EscapeFlight:
            SetWindowTextW(window_, L"Escape Mirror | 탈출 성공 | 무중력 비행");
            return;
        case GameScreen::Results:
            SetWindowTextW(window_, L"Escape Mirror | 탈출 성공 | 수집 3/3 | Esc 종료");
            return;
        case GameScreen::Playing:
            break;
        }
        const wchar_t* exitStatus = session_.IsExitUnlocked() ? L"출구 열림" : L"출구 잠김";
        std::wstring title = L"Escape Mirror | 수집 " + std::to_wstring(session_.CollectedCount()) +
                             L"/3 | " + exitStatus + L" | WASD 이동 · 마우스 시점 · Space 점프 · Esc 종료";
        if (showLockedExitHint_) {
            title += L" | ";
            title += LockedExitMessage;
        }
        SetWindowTextW(window_, title.c_str());
    }

    // Draw가 Playing 상태에서 호출한다. 입력→충돌 보정→수집·탈출 순으로 업데이트하며,
    // 충돌 이후 실제 XZ 이동 거리와 이륙·착지·수집 상태의 변화로 음향 이벤트를 한 번씩 만든다.
    void UpdatePlaying(float deltaSeconds)
    {
        const auto previous = pose_; // 충돌 및 점프 계산을 하기 직전 자세다.
        const auto previousMask = session_.MakeSceneView(previous).collectedMask; // 이번 수집 전의 아이템 비트다.
        pose_ = prince::StepPlayer(previous, input_.TakeFrameInput(), deltaSeconds,
                                   session_.Layout(), session_.IsExitUnlocked());

        const bool wasGrounded = previous.feet.y <= 0.0f; // 이전 프레임의 지면 접촉 상태다.
        const bool isGrounded = pose_.feet.y <= 0.0f;    // 이동 처리에서 지면에 닿은 발 높이는 0으로 보정된다.
        if (wasGrounded && !isGrounded && pose_.verticalVelocity > 0.0f) {
            stepDistance_ = 0.0f;
            audio_.PlayJump();
        } else if (!wasGrounded && isGrounded) {
            stepDistance_ = 0.0f;
            audio_.PlayWalk();
        } else if (wasGrounded && isGrounded) {
            stepDistance_ += std::hypot(pose_.feet.x - previous.feet.x, pose_.feet.z - previous.feet.z);
            if (stepDistance_ >= StepDistanceMeters) {
                stepDistance_ -= StepDistanceMeters;
                audio_.PlayWalk();
            }
        }

        const bool progressChanged = session_.Advance(previous.feet, pose_.feet);
        const auto collectedMask = session_.MakeSceneView(pose_).collectedMask; // 수집 처리 후의 아이템 비트다.
        if ((collectedMask & ~previousMask) != 0) {
            audio_.PlayItem();
        }
        const bool showHint = session_.IsNearLockedExit(pose_.feet);
        const bool hintChanged = showHint != showLockedExitHint_;
        showLockedExitHint_ = showHint;
        if (session_.HasEscaped()) {
            OnFocusLost();
            flightSeconds_ = 0.0f;
            screen_ = prince::GameScreen::EscapeFlight;
        }
        if (progressChanged || hintChanged) {
            UpdateTitle();
        }
    }

    // Draw가 메뉴 또는 비행 프레임의 시점이 필요할 때 호출한다. CG_Prac06 13~14쪽의 눈·시선
    // 정의를 사용하여 실제 미로와 하늘을 배경으로 보여주고, 탈출부터는 ③의 시간 기반 시점을 사용한다.
    prince::PlayerPose ViewPose() const
    {
        using prince::GameScreen;
        if (screen_ == GameScreen::Title || screen_ == GameScreen::Controls) {
            const auto& grid = session_.Layout().grid;
            return {{static_cast<float>(grid.cols) * prince::CellSize * 0.84f + 4.5f, 5.5f,
                     static_cast<float>(grid.rows) * prince::CellSize + 6.5f}, 33.0f, -8.0f};
        }
        if (screen_ == GameScreen::EscapeFlight || screen_ == GameScreen::Results) {
            return prince::MakeEscapeCameraPose(pose_, session_.Layout().exitSide, flightSeconds_);
        }
        return pose_;
    }

    // OpenGlHost의 DrawFrame이 호출한다. CG_Prac04 19~24쪽의 시간 기반 애니메이션처럼 프레임
    // 간격을 누적하고, CG_Prac07 12~17쪽처럼 같은 화면에서 원근 월드 뒤에 직교 UI를 합성한다.
    void Draw(int width, int height)
    {
        using prince::GameScreen;
        if (!texturesReady_ && !InitializeTextures()) {
            return;
        }
        const auto now = Clock::now();
        const float deltaSeconds = std::min(std::chrono::duration<float>(now - lastFrame_).count(), 0.25f);
        lastFrame_ = now;

        if (screen_ == GameScreen::Playing) {
            UpdatePlaying(deltaSeconds);
        } else if (screen_ == GameScreen::EscapeFlight || screen_ == GameScreen::Results) {
            flightSeconds_ += deltaSeconds;
            if (screen_ == GameScreen::EscapeFlight && flightSeconds_ >= prince::EscapeCameraDurationSeconds) {
                screen_ = GameScreen::Results;
                selection_ = prince::UiAction::Restart;
                UpdateTitle();
            }
        }

        const auto view = ViewPose();
        const auto scene = session_.MakeSceneView(view);
        const auto camera = prince::MakeCameraMatrices(view, width, height);
        renderer_.Draw(scene, camera, width, height);
        ui_.Draw({screen_, selection_, scene.collectedMask, scene.exitUnlocked, showLockedExitHint_}, width, height);
    }

    // 호스트를 실행 중인 인스턴스에 프레임 콜백을 연결한다.
    inline static GameApp* active_ = nullptr;
    prince::GameSession session_;               // 미로와 게임 진행 상태를 보유한다.
    prince::WorldRenderer renderer_;            // 로드된 모델과 텍스처를 사용해 씬을 그린다.
    prince::GameUi ui_;                         // 2D 메뉴·HUD·결과 화면과 글자 텍스처를 보유한다.
    prince::GameAudio audio_;                   // 이동과 수집 이벤트를 독립 비동기 보이스로 재생한다.
    prince::PlayerInputState input_;            // 프레임마다 키 상태와 마우스 입력을 전달한다.
    std::filesystem::path assetFolder_;         // 현재 실행 파일 옆의 assets 경로다.
    prince::PlayerPose pose_;                   // 충돌 보정이 적용된 현재 발 위치와 시점이다.
    prince::GameScreen screen_ = prince::GameScreen::Title;
    prince::UiAction selection_ = prince::UiAction::Start;
    float stepDistance_ = 0.0f;                 // 마지막 발걸음 소리 이후 지면에서 이동한 거리다.
    float flightSeconds_ = 0.0f;                // 열린 출구를 넘어선 순간부터 지난 비행 시간이다.
    bool showLockedExitHint_ = false;
    HWND window_ = nullptr;                     // 진행 상태를 제목에 표시할 OpenGL 창이다.
    bool texturesReady_ = false;                // 첫 WGL 프레임의 텍스처 업로드 성공 여부다.
    Clock::time_point lastFrame_{};              // 로드 완료, 재시작 또는 직전 프레임을 기록한 시각이다.
};

}

// Windows가 EXE 실행 이벤트에서 호출한다. 명령 인자에 따라 ④가 만든 미로 배치를 선택하고
// EXE 기준 에셋 경로를 확인한 뒤 앱과 Win32/OpenGL 루프의 수명을 시작한다.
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
