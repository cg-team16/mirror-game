#pragma once

#include "platform/OpenGlHost.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <optional>

namespace prince {

// 창 수명 동안만 유지하는 플랫폼 내부 상태다. 게임과 모델러는 OpenGlHost.h만 사용한다.
class Win32Input {
public:
    explicit Win32Input(const OpenGlInputCallbacks& callbacks);
    ~Win32Input();

    Win32Input(const Win32Input&) = delete;
    Win32Input& operator=(const Win32Input&) = delete;

    bool RegisterMouse(HWND window);
    LRESULT HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam);

private:
    struct AbsoluteMouseSample {
        HANDLE device;
        bool virtualDesktop;
        POINT position;
    };

    void DispatchKey(WPARAM key, LPARAM flags, bool pressed) const;
    void DispatchButton(HWND window, MouseButton button, bool pressed, LPARAM position);
    void ReleaseHeldButtons();
    void DispatchMouseDelta(HRAWINPUT input);

    const OpenGlInputCallbacks callbacks_;
    bool rawMouseRegistered_ = false;
    unsigned heldButtons_ = 0;
    int cursorX_ = 0;
    int cursorY_ = 0;
    std::optional<AbsoluteMouseSample> lastAbsoluteMouse_;
};

}
