#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <tuple>

namespace prince {

enum class GameScreen { Title, Controls, Playing, EscapeFlight, Results };
enum class UiAction { None, Start, Controls, Back, Restart, Quit };

struct GameUiState {
    GameScreen screen = GameScreen::Title;
    UiAction selection = UiAction::Start;
    std::uint8_t collectedMask = 0;
    bool exitUnlocked = false;
    bool showLockedExitHint = false;
};

class GameUi {
public:
    // 앱의 클릭·마우스 이동 콜백이 현재 클라이언트 크기와 픽셀 좌표를 전달한다.
    // 그리기에 쓰는 배치와 좌표 변환을 재사용해 포인터가 닿은 버튼의 동작을 돌려준다.
    [[nodiscard]] static UiAction HitTest(GameScreen screen, int width, int height, int x, int y);

    // 앱의 매 프레임 콜백이 월드 다음에 호출한다. 현재 WGL 컨텍스트와 화면 상태를 받아
    // 메뉴, HUD 또는 결과를 직교 투영으로 합성하고 다음 프레임을 위해 GL 상태를 복원한다.
    void Draw(const GameUiState& state, int width, int height);

private:
    using Color = std::array<float, 4>;

    struct TextImage {
        unsigned int texture = 0;
        int width = 0;
        int height = 0;
        int textureWidth = 0;
        int textureHeight = 0;
    };

    // DrawText가 캐시 미스에서 부른다. GDI의 유니코드 글자 명암을 받아 알파 텍스처에 올린다.
    [[nodiscard]] static TextImage UploadText(std::wstring_view text, int pixels, bool serif);

    // Draw의 상태별 UI와 버튼 렌더러가 호출한다. 현재 직교 행렬 아래에서 글자 텍스처를 합성한다.
    void DrawText(std::wstring_view text, float x, float y, int pixels, const Color& color,
                  bool center = false, bool serif = false);

    // 창의 WGL 컨텍스트가 파괴될 때 텍스처 수명도 끝난다. 문자열은 정해진 UI 문구만 저장한다.
    std::map<std::tuple<std::wstring, int, bool>, TextImage> textCache_;
};

}
