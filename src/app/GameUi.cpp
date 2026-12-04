#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <gl/GL.h>

#include "app/GameUi.h"
#include "shared/SceneTypes.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace prince {
namespace {

using Color = std::array<float, 4>;
constexpr Color Ivory{0.96f, 0.94f, 0.90f, 1.0f};
constexpr Color Dusk{0.039f, 0.067f, 0.117f, 0.91f};
constexpr Color Gold{0.90f, 0.72f, 0.45f, 1.0f};
constexpr Color WarmWhite{1.0f, 0.85f, 0.62f, 1.0f};
constexpr Color Ink{0.061f, 0.061f, 0.075f, 1.0f};
constexpr Color Mist{0.66f, 0.73f, 0.82f, 1.0f};
constexpr Color Outline{0.40f, 0.48f, 0.62f, 0.64f};

struct Rect { float x, y, width, height; };

struct Button {
    UiAction action = UiAction::None;
    Rect bounds{};
    std::wstring_view label;
    bool primary = false;
};

struct Layout {
    float scale = 1.0f;
    float width = 960.0f;
    float height = 600.0f;
    float titleX = 0.0f;
    float titleY = 0.0f;
    Rect panel{};
    std::array<Button, 2> buttons{};
};

// Draw와 HitTest가 창 크기가 주어질 때 호출한다. CG_Prac03 8~16쪽의 viewport/reshape와
// CG_Prac07 4~8쪽의 직교 투영을 응용해 확대 비율과 버튼 사각형을 같은 화면 좌표로 계산한다.
Layout MakeLayout(GameScreen screen, int width, int height)
{
    Layout result;
    result.scale = std::min(static_cast<float>(width) / 960.0f, static_cast<float>(height) / 600.0f);
    result.width = static_cast<float>(width) / result.scale;
    result.height = static_cast<float>(height) / result.scale;
    result.titleX = result.width * 0.10f;
    result.titleY = result.height * 0.32f;

    if (screen == GameScreen::Title) {
        const float y = result.titleY + 151.0f;
        result.buttons = {{
            {UiAction::Start, {result.titleX, y, 176.0f, 54.0f}, L"게임 시작", true},
            {UiAction::Controls, {result.titleX + 190.0f, y, 152.0f, 54.0f}, L"조작법", false},
        }};
    } else if (screen == GameScreen::Controls) {
        result.panel = {(result.width - 558.0f) * 0.5f, (result.height - 424.0f) * 0.5f, 558.0f, 424.0f};
        result.buttons[0] = {UiAction::Back, {result.panel.x + 36.0f, result.panel.y + 340.0f, 150.0f, 48.0f},
                             L"돌아가기", true};
    } else if (screen == GameScreen::Results) {
        result.panel = {(result.width - 560.0f) * 0.5f, result.height * 0.58f, 560.0f, 190.0f};
        const float y = result.panel.y + 123.0f;
        result.buttons = {{
            {UiAction::Restart, {result.panel.x + 122.0f, y, 157.0f, 46.0f}, L"다시 시작", true},
            {UiAction::Quit, {result.panel.x + 293.0f, y, 146.0f, 46.0f}, L"종료", false},
        }};
    }
    return result;
}

// Draw의 패널·버튼·HUD가 호출한다. 직교 투영의 사각형 정점에 RGBA를 전달하고 GL 블렌딩으로 합성한다.
// CG_Prac05 2~7쪽의 다각형 정점 순서와 CG_Prac02 10~12쪽의 현재 색 상태를 적용한다.
void Fill(Rect rect, const Color& color)
{
    glColor4fv(color.data());
    glBegin(GL_QUADS);
    glVertex2f(rect.x, rect.y);
    glVertex2f(rect.x + rect.width, rect.y);
    glVertex2f(rect.x + rect.width, rect.y + rect.height);
    glVertex2f(rect.x, rect.y + rect.height);
    glEnd();
}

// Draw가 메뉴 진입과 결과 카드의 배경을 읽기 쉽게 만들 때 호출한다. 한 사각형의 왼쪽·오른쪽
// 정점에 다른 알파를 지정해 고정 파이프라인의 정점 색 보간으로 배경 투과량을 바꾼다.
void FadeFromLeft(Rect rect, const Color& left, const Color& right)
{
    glBegin(GL_QUADS);
    glColor4fv(left.data());
    glVertex2f(rect.x, rect.y);
    glColor4fv(right.data());
    glVertex2f(rect.x + rect.width, rect.y);
    glVertex2f(rect.x + rect.width, rect.y + rect.height);
    glColor4fv(left.data());
    glVertex2f(rect.x, rect.y + rect.height);
    glEnd();
}

// Draw의 패널과 포커스 렌더러가 호출한다. Fill의 직교 좌표로 네 변을 채워 같은 두께로 보이게 한다.
void Frame(Rect rect, const Color& color, float thickness = 1.0f)
{
    Fill({rect.x, rect.y, rect.width, thickness}, color);
    Fill({rect.x, rect.y + rect.height - thickness, rect.width, thickness}, color);
    Fill({rect.x, rect.y, thickness, rect.height}, color);
    Fill({rect.x + rect.width - thickness, rect.y, thickness, rect.height}, color);
}

// HUD의 아이템 상태가 표시될 때 Draw에서 호출한다. 사각형을 중앙에서 45도 돌린 마름모 정점은
// 색상 독립적으로 수집 여부를 읽을 수 있게 윤곽 또는 채움으로 그린다. CG_04의 회전 도형 예시를 응용한다.
void DrawGem(float x, float y, bool collected)
{
    glColor4fv((collected ? Gold : Outline).data());
    glBegin(collected ? GL_QUADS : GL_LINE_LOOP);
    glVertex2f(x, y - 5.5f);
    glVertex2f(x + 5.5f, y);
    glVertex2f(x, y + 5.5f);
    glVertex2f(x - 5.5f, y);
    glEnd();
}

// UploadText가 비트맵 폭·높이에서 호출한다. CG_Prac09 4쪽의 OpenGL 1.1 텍스처 크기 제약에
// 따라 필요한 픽셀을 담는 가장 작은 2의 거듭제곱을 구해 남은 부분은 투명하게 둔다.
int PowerOfTwo(int pixels)
{
    int size = 1;
    while (size < pixels) {
        size *= 2;
    }
    return size;
}

// Draw가 월드에서 2D UI로 전환할 때 만든다. CG_Prac06 3~5쪽의 행렬 스택으로 원근 행렬과
// GL 상태를 보관하고 CG_Prac07 12~17쪽과 같이 화면 픽셀 기준의 별도 직교 투영을 설정한다.
class UiPass {
public:
    // Draw의 UI 패스 진입 이벤트에서 호출한다. 모든 렌더링은 같은 스레드의 WGL 컨텍스트에서 실행한다.
    UiPass(float width, float height)
    {
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_TEXTURE_BIT |
                     GL_DEPTH_BUFFER_BIT | GL_TRANSFORM_BIT | GL_LIGHTING_BIT);
        glDisable(GL_LIGHTING);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_CULL_FACE);
        glDisable(GL_FOG);
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_ALPHA_TEST);
        glDisable(GL_TEXTURE_2D);
        glDisable(GL_TEXTURE_GEN_S);
        glDisable(GL_TEXTURE_GEN_T);
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glShadeModel(GL_SMOOTH);
        glMatrixMode(GL_TEXTURE);
        glPushMatrix();
        glLoadIdentity();
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadIdentity();
        glOrtho(0.0, width, height, 0.0, -1.0, 1.0);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
    }

    // Draw의 스코프가 종료되면 호출된다. CG_Prac02 10~12쪽의 지속되는 GL 상태가 다음 월드 패스에
    // 영향을 주지 않도록 행렬과 깊이·조명·혼합 및 이전 행렬 모드를 모두 복원한다.
    ~UiPass()
    {
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_TEXTURE);
        glPopMatrix();
        glPopAttrib();
    }
};

}

// 앱의 Win32 마우스 콜백이 호출한다. CG_Prac03 17~28쪽의 창 내부 좌표를 동일한 UI 투영의
// 논리 좌표로 되돌린 다음, 버튼 경계가 눌렸는지 판단한다. 비어 있는 화면이나 창 밖에는 동작이 없다.
UiAction GameUi::HitTest(GameScreen screen, int width, int height, int x, int y)
{
    if (width <= 0 || height <= 0 || x < 0 || y < 0 || x >= width || y >= height) {
        return UiAction::None;
    }
    const Layout layout = MakeLayout(screen, width, height);
    const float uiX = static_cast<float>(x) / layout.scale;
    const float uiY = static_cast<float>(y) / layout.scale;
    for (const Button& button : layout.buttons) {
        const Rect& area = button.bounds;
        if (button.action != UiAction::None && uiX >= area.x && uiX < area.x + area.width &&
            uiY >= area.y && uiY < area.y + area.height) {
            return button.action;
        }
    }
    return UiAction::None;
}

// DrawText가 처음 요청한 글꼴·문구에서 호출한다. Windows DIB에 앤티앨리어스된 글리프를 그리고
// 밝기를 알파로 변환한다. 현재 WGL 컨텍스트가 있을 때 CG_Prac09 3~10쪽의 텍셀과 선형 필터를 적용한다.
GameUi::TextImage GameUi::UploadText(std::wstring_view text, int pixels, bool serif)
{
    TextImage result;
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) {
        return result;
    }
    HFONT font = CreateFontW(-pixels, 0, 0, 0, serif ? FW_NORMAL : FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, serif ? L"Georgia" : L"맑은 고딕");
    if (!font) {
        DeleteDC(dc);
        return result;
    }
    HGDIOBJ originalFont = SelectObject(dc, font);
    const int characters = static_cast<int>(text.size());
    SIZE size{};
    if (GetTextExtentPoint32W(dc, text.data(), characters, &size) && size.cx > 0 && size.cy > 0) {
        result.width = size.cx + 4;
        result.height = size.cy + 4;
        result.textureWidth = PowerOfTwo(result.width);
        result.textureHeight = PowerOfTwo(result.height);

        const std::size_t count = static_cast<std::size_t>(result.textureWidth) * result.textureHeight;
        std::vector<std::uint8_t> alpha(count);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = result.textureWidth;
        info.bmiHeader.biHeight = -result.textureHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap && bits) {
            HGDIOBJ originalBitmap = SelectObject(dc, bitmap);
            std::memset(bits, 0, count * 4);
            SetTextColor(dc, RGB(255, 255, 255));
            SetBkMode(dc, TRANSPARENT);
            TextOutW(dc, 2, 2, text.data(), characters);
            GdiFlush();

            const auto* channels = static_cast<const std::uint8_t*>(bits);
            for (std::size_t i = 0; i < count; ++i) {
                alpha[i] = std::max({channels[i * 4], channels[i * 4 + 1], channels[i * 4 + 2]});
            }
            SelectObject(dc, originalBitmap);
            glGenTextures(1, &result.texture);
            glBindTexture(GL_TEXTURE_2D, result.texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
            glPushClientAttrib(GL_CLIENT_PIXEL_STORE_BIT);
            glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
            glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
            glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
            glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, result.textureWidth, result.textureHeight, 0,
                         GL_ALPHA, GL_UNSIGNED_BYTE, alpha.data());
            glPopClientAttrib();
        }
        if (bitmap) {
            DeleteObject(bitmap);
        }
    }
    SelectObject(dc, originalFont);
    DeleteObject(font);
    DeleteDC(dc);
    return result;
}

// Draw가 상태별 문구 또는 버튼을 표시할 때 호출한다. 글자 비트맵을 재사용하고, CG_Prac09 6쪽의
// 정점별 텍스처 좌표와 10쪽의 MODULATE로 글자 알파에 현재 색을 합성한다.
void GameUi::DrawText(std::wstring_view text, float x, float y, int pixels, const Color& color,
                      bool center, bool serif)
{
    auto [entry, inserted] = textCache_.try_emplace(std::make_tuple(std::wstring(text), pixels, serif));
    if (inserted) {
        entry->second = UploadText(text, pixels, serif);
    }
    const TextImage& image = entry->second;
    if (!image.texture) {
        return;
    }
    const float w = static_cast<float>(image.width);
    const float h = static_cast<float>(image.height);
    const float u = w / static_cast<float>(image.textureWidth);
    const float v = h / static_cast<float>(image.textureHeight);
    if (center) {
        x -= w * 0.5f;
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, image.texture);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glColor4fv(color.data());
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(x, y);
    glTexCoord2f(u, 0.0f); glVertex2f(x + w, y);
    glTexCoord2f(u, v); glVertex2f(x + w, y + h);
    glTexCoord2f(0.0f, v); glVertex2f(x, y + h);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

// 앱의 프레임 끝에서 호출한다. CG_Prac07 12~17쪽처럼 원근으로 그린 실제 미로 위에 직교 투영을
// 한 번 더 사용하고, 화면 전환·수집·출구 접근 이벤트가 갱신한 UI 상태에 맞는 요소만 합성한다.
void GameUi::Draw(const GameUiState& state, int width, int height)
{
    if (width <= 0 || height <= 0) {
        return;
    }
    const Layout layout = MakeLayout(state.screen, width, height);
    const float center = layout.width * 0.5f;
    const UiPass pass(layout.width, layout.height);

    switch (state.screen) {
    case GameScreen::Title:
        FadeFromLeft({0.0f, 0.0f, layout.width, layout.height}, {0.018f, 0.028f, 0.056f, 0.97f},
                     {0.015f, 0.025f, 0.05f, 0.03f});
        DrawText(L"ESCAPE MIRROR", layout.titleX - 4.0f, layout.titleY, 64, Ivory, false, true);
        Fill({layout.titleX, layout.titleY + 89.0f, 62.0f, 1.0f}, Gold);
        DrawText(L"장미·별·모자를 모아 출구를 여세요.", layout.titleX, layout.titleY + 105.0f, 19, Mist);
        break;
    case GameScreen::Controls: {
        const Rect& panel = layout.panel;
        Fill({0.0f, 0.0f, layout.width, layout.height}, {0.012f, 0.022f, 0.045f, 0.58f});
        Fill(panel, Dusk);
        Frame(panel, Outline);
        Fill({panel.x, panel.y, panel.width, 1.0f}, Gold);
        DrawText(L"조작법", panel.x + 34.0f, panel.y + 26.0f, 31, Ivory);
        constexpr std::array<std::wstring_view, 4> keys{L"WASD / 방향키", L"마우스", L"Space", L"Esc"};
        constexpr std::array<std::wstring_view, 4> actions{L"이동", L"시점 바꾸기", L"점프", L"종료"};
        for (std::size_t i = 0; i < keys.size(); ++i) {
            const float y = panel.y + 102.0f + static_cast<float>(i) * 43.0f;
            DrawText(keys[i], panel.x + 36.0f, y, 19, Gold);
            DrawText(actions[i], panel.x + 246.0f, y, 19, Ivory);
            Fill({panel.x + 36.0f, y + 30.0f, panel.width - 72.0f, 1.0f}, {0.46f, 0.55f, 0.70f, 0.22f});
        }
        DrawText(L"아이템 세 개를 모으면 출구가 열립니다.", panel.x + 36.0f, panel.y + 287.0f, 17, Mist);
        break;
    }
    case GameScreen::Playing: {
        Fill({32.0f, 27.0f, 320.0f, 45.0f}, {0.023f, 0.04f, 0.068f, 0.81f});
        Fill({32.0f, 27.0f, 320.0f, 1.0f}, Outline);
        DrawText(L"수집", 47.0f, 35.0f, 18, Mist);
        constexpr std::array<std::uint8_t, 3> bits{RoseBit, StarBit, HatBit};
        constexpr std::array<std::wstring_view, 3> items{L"장미", L"별", L"모자"};
        for (std::size_t i = 0; i < bits.size(); ++i) {
            const float x = 121.0f + static_cast<float>(i) * 72.0f;
            const bool collected = (state.collectedMask & bits[i]) != 0;
            DrawGem(x, 49.5f, collected);
            DrawText(items[i], x + 11.0f, 38.0f, 16, collected ? Ivory : Mist);
        }
        Fill({layout.width - 162.0f, 27.0f, 130.0f, 45.0f}, {0.023f, 0.04f, 0.068f, 0.79f});
        Fill({layout.width - 162.0f, 27.0f, 130.0f, 1.0f}, state.exitUnlocked ? Gold : Outline);
        DrawText(state.exitUnlocked ? L"출구 열림" : L"출구 잠김", layout.width - 97.0f, 36.0f, 18,
                 state.exitUnlocked ? Gold : Mist, true);
        Fill({center - 1.0f, layout.height * 0.5f - 1.0f, 2.0f, 2.0f}, {1.0f, 0.97f, 0.85f, 0.75f});
        if (state.showLockedExitHint) {
            const Rect hint{center - 338.0f, layout.height - 117.0f, 676.0f, 60.0f};
            Fill(hint, Dusk);
            Frame(hint, {Gold[0], Gold[1], Gold[2], 0.66f});
            DrawText(L"아직 문을 열 수 없습니다! 아이템을 모두 모아주세요!",
                     center, hint.y + 14.0f, 21, Ivory, true);
        }
        break;
    }
    case GameScreen::EscapeFlight:
        Fill({center - 28.0f, layout.height - 90.0f, 56.0f, 1.0f}, Gold);
        DrawText(L"무중력 비행", center, layout.height - 79.0f, 20, Ivory, true);
        break;
    case GameScreen::Results: {
        const Rect& panel = layout.panel;
        Fill(panel, Dusk);
        Frame(panel, Outline);
        Fill({center - 38.0f, panel.y, 76.0f, 1.0f}, Gold);
        DrawText(L"탈출 성공", center, panel.y + 22.0f, 40, Ivory, true);
        DrawText(L"아이템 3/3 수집 완료", center, panel.y + 78.0f, 19, Gold, true);
        break;
    }
    }

    for (const Button& button : layout.buttons) {
        if (button.action == UiAction::None) {
            continue;
        }
        const Rect& rect = button.bounds;
        const bool selected = state.selection == button.action;
        Fill(rect, button.primary ? (selected ? WarmWhite : Gold) : Dusk);
        Frame(rect, button.primary ? WarmWhite : (selected ? Gold : Outline), selected ? 2.0f : 1.0f);
        DrawText(button.label, rect.x + rect.width * 0.5f, rect.y + (rect.height - 27.0f) * 0.5f,
                 20, button.primary ? Ink : Ivory, true);
    }
}

}
