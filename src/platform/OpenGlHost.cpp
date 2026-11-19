#include "platform/OpenGlHost.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <gl/GL.h>

namespace prince {
namespace {

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM key, LPARAM data)
{
    if (message == WM_CLOSE || (message == WM_KEYDOWN && key == VK_ESCAPE)) {
        // 렌더링 루프가 컨텍스트를 해제한 뒤 창을 닫는다.
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, key, data);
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

int ShowStartupError(const wchar_t* title)
{
    MessageBoxW(nullptr, L"OpenGL 창 또는 컨텍스트를 만들 수 없습니다.",
                title, MB_OK | MB_ICONERROR);
    return 1;
}

}

int RunOpenGlWindow(const wchar_t* title, void (*drawFrame)(int, int))
{
    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSW windowClass{};
    windowClass.style = CS_OWNDC;
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    windowClass.lpszClassName = L"LittlePrinceOpenGlWindow";

    if (RegisterClassW(&windowClass) == 0) {
        return ShowStartupError(title);
    }

    HWND window = CreateWindowExW(0, windowClass.lpszClassName, title,
                                 WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                 960, 600, nullptr, nullptr, instance, nullptr);
    if (window == nullptr) {
        return ShowStartupError(title);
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
        return ShowStartupError(title);
    }

    ShowWindow(window, SW_SHOW);
    MSG message{};
    bool running = true;
    while (running) {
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
    return static_cast<int>(message.wParam);
}

}
