#pragma once

#include <functional>

namespace prince {

enum class MouseButton {
    Left,
    Middle,
    Right,
};

// 필요한 콜백만 지정한다. 모든 콜백은 창을 실행한 스레드에서 호출된다.
struct OpenGlInputCallbacks {
    // Win32 가상 키 코드와 누름(true)·뗌(false)을 전달한다. 자동 반복은 제외한다.
    std::function<void(int key, bool pressed)> onKey;

    // 버튼 상태와 창 내부 픽셀 좌표를 전달한다. 왼쪽 위가 (0, 0)이다.
    std::function<void(MouseButton button, bool pressed, int x, int y)> onMouseButton;
    std::function<void(int x, int y)> onCursorMove;

    // 직전 입력 이후의 이동량이다. 오른쪽·아래쪽이 양수다.
    // 상대 장치는 Raw Input 단위, 절대 장치는 화면 픽셀 차이를 쓴다.
    std::function<void(int dx, int dy)> onMouseDelta;

    // 창이 키보드 포커스를 잃으면 호출한다. 이동 키 등 앱의 상태를 초기화한다.
    std::function<void()> onFocusLost;
};

// 창과 OpenGL 컨텍스트를 만들고 렌더링 콜백을 호출한다.
// 입력 콜백을 생략하는 기존 호출과 Esc로 종료하는 동작도 지원한다.
int RunOpenGlWindow(const wchar_t* title, void (*drawFrame)(int width, int height),
                   const OpenGlInputCallbacks& callbacks = {});

}
