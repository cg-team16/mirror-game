#pragma once

namespace prince {

// 창과 OpenGL 컨텍스트를 만들고 렌더링 콜백을 호출한다.
int RunOpenGlWindow(const wchar_t* title, void (*drawFrame)(int width, int height));

}
