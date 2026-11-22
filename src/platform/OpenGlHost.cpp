#include "platform/OpenGlHost.h"
#include "platform/Win32Input.h"

#include <gl/GL.h>

namespace prince {
namespace {

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    if (message == WM_NCCREATE) {
        // CreateWindowExW가 받은 입력 객체를 창에 연결한다. 객체의 수명은 창보다 길다.
        const auto* creation = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creation->lpCreateParams));
    }
    if (message == WM_CLOSE || (message == WM_KEYDOWN && wParam == VK_ESCAPE)) {
        // 렌더링 루프가 컨텍스트를 해제한 뒤 창을 닫는다.
        PostQuitMessage(0);
        return 0;
    }

    auto* input = reinterpret_cast<Win32Input*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    }
    if (input != nullptr) {
        return input->HandleMessage(window, message, wParam, lParam);
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

HGLRC CreateContext(HDC dc)
{
    PIXELFORMATDESCRIPTOR pixelFormat{};
    pixelFormat.nSize = sizeof(pixelFormat);
    pixelFormat.nVersion = 1;
    pixelFormat.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pixelFormat.iPixelType = PFD_TYPE_RGBA;
    pixelFormat.cColorBits = 32;
    pixelFormat.cDepthBits = 24;
    pixelFormat.iLayerType = PFD_MAIN_PLANE;

    const int format = ChoosePixelFormat(dc, &pixelFormat);
    if (format == 0 || !SetPixelFormat(dc, format, &pixelFormat)) {
        return nullptr;
    }
    return wglCreateContext(dc);
}

int ShowStartupError(const wchar_t* title, const wchar_t* message)
{
    MessageBoxW(nullptr, message, title, MB_OK | MB_ICONERROR);
    return 1;
}

}

int RunOpenGlWindow(const wchar_t* title, void (*drawFrame)(int, int),
                   const OpenGlInputCallbacks& callbacks)
{
    constexpr auto ContextError = L"OpenGL 창 또는 컨텍스트를 만들 수 없습니다.";
    // 입력 객체는 창마다 생성해 앱의 콜백과 마우스 상태를 창이 닫힐 때까지 보관한다.
    Win32Input input(callbacks);
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.style = CS_OWNDC;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.lpszClassName = L"LittlePrinceOpenGlWindow";

    if (RegisterClassW(&windowClass) == 0) {
        return ShowStartupError(title, ContextError);
    }

    HWND window = CreateWindowExW(0, windowClass.lpszClassName, title,
                                 WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                 960, 600, nullptr, nullptr, instance, &input);
    if (window == nullptr) {
        UnregisterClassW(windowClass.lpszClassName, instance);
        return ShowStartupError(title, ContextError);
    }
    if (!input.RegisterMouse(window)) {
        DestroyWindow(window);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return ShowStartupError(title, L"마우스 이동량을 받을 수 있도록 Raw Input을 등록하지 못했습니다.");
    }

    HDC dc = GetDC(window);
    HGLRC context = dc == nullptr ? nullptr : CreateContext(dc);
    if (context == nullptr || !wglMakeCurrent(dc, context)) {
        if (context != nullptr) {
            wglDeleteContext(context);
        }
        if (dc != nullptr) {
            ReleaseDC(window, dc);
        }
        DestroyWindow(window);
        UnregisterClassW(windowClass.lpszClassName, instance);
        return ShowStartupError(title, ContextError);
    }

    ShowWindow(window, SW_SHOW);
    MSG message{};
    bool running = true;
    while (running) {
        // 이번 프레임에 쓸 키 상태와 이동량이 먼저 갱신되도록 창 메시지를 처리한다.
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (!running) {
            break;
        }

        RECT area{};
        if (!IsIconic(window) && GetClientRect(window, &area)
            && area.right > 0 && area.bottom > 0) {
            glViewport(0, 0, area.right, area.bottom);
            drawFrame(area.right, area.bottom);
            SwapBuffers(dc);
        }
        Sleep(16);
    }

    wglMakeCurrent(nullptr, nullptr);
    wglDeleteContext(context);
    ReleaseDC(window, dc);
    DestroyWindow(window);
    UnregisterClassW(windowClass.lpszClassName, instance);
    return static_cast<int>(message.wParam);
}

}
