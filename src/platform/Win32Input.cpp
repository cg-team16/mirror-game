#include "platform/Win32Input.h"

#include <windowsx.h>

#include <utility>

namespace prince {
namespace {

// Raw Input에서 일반 데스크톱 마우스를 선택하는 HID 용도 페이지와 용도다.
constexpr USHORT GenericDesktopUsagePage = 0x01;
constexpr USHORT MouseUsage = 0x02;
constexpr ULONG_PTR PreviousKeyDown = ULONG_PTR{1} << 30;
constexpr MouseButton MouseButtons[] = {MouseButton::Left, MouseButton::Middle, MouseButton::Right};

unsigned ButtonBit(MouseButton button)
{
    return 1U << static_cast<unsigned>(button);
}

}

Win32Input::Win32Input(const OpenGlInputCallbacks& callbacks)
    : callbacks_(callbacks)
{
}

Win32Input::~Win32Input()
{
    if (rawMouseRegistered_) {
        // Raw Input 등록은 프로세스 단위다. 창이 끝나면 이 등록을 해제한다.
        const RAWINPUTDEVICE mouse{GenericDesktopUsagePage, MouseUsage, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    }
}

bool Win32Input::RegisterMouse(HWND window)
{
    if (!callbacks_.onMouseDelta) {
        return true;
    }

    // 이동량을 구독한 창에서만 Raw Input을 등록한다. 일반 커서·버튼 메시지도 받는다.
    const RAWINPUTDEVICE mouse{GenericDesktopUsagePage, MouseUsage, 0, window};
    rawMouseRegistered_ = RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE;
    return rawMouseRegistered_;
}

LRESULT Win32Input::HandleMessage(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message) {
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        DispatchKey(wParam, lParam, true);
        break;
    case WM_KEYUP:
    case WM_SYSKEYUP:
        DispatchKey(wParam, lParam, false);
        break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
        DispatchButton(window, MouseButton::Left, message == WM_LBUTTONDOWN, lParam);
        break;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
        DispatchButton(window, MouseButton::Middle, message == WM_MBUTTONDOWN, lParam);
        break;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        DispatchButton(window, MouseButton::Right, message == WM_RBUTTONDOWN, lParam);
        break;
    case WM_MOUSEMOVE:
        // 드래그가 창 밖으로 이어지면 음수 좌표도 들어오므로 부호를 보존한다.
        cursorX_ = GET_X_LPARAM(lParam);
        cursorY_ = GET_Y_LPARAM(lParam);
        if (callbacks_.onCursorMove) {
            callbacks_.onCursorMove(cursorX_, cursorY_);
        }
        break;
    case WM_INPUT:
        if (GET_RAWINPUT_CODE_WPARAM(wParam) == RIM_INPUT && GetFocus() == window) {
            DispatchMouseDelta(reinterpret_cast<HRAWINPUT>(lParam));
        }
        break;
    case WM_CAPTURECHANGED:
        // 다른 창이 드래그 입력을 가져가면 마지막 좌표에서 눌린 버튼을 정리한다.
        ReleaseHeldButtons();
        break;
    case WM_KILLFOCUS:
        lastAbsoluteMouse_.reset();
        if (GetCapture() == window) {
            ReleaseCapture();
        }
        ReleaseHeldButtons();
        if (callbacks_.onFocusLost) {
            callbacks_.onFocusLost();
        }
        break;
    default:
        break;
    }

    // Alt+F4 같은 시스템 동작과 WM_INPUT 메시지 정리를 Windows에 맡긴다.
    return DefWindowProcW(window, message, wParam, lParam);
}

void Win32Input::DispatchKey(WPARAM key, LPARAM flags, bool pressed) const
{
    // 눌림·뗌으로 상태를 바꾸므로 키를 길게 누를 때의 자동 반복 메시지는 걸러낸다.
    const bool repeated = pressed && (static_cast<ULONG_PTR>(flags) & PreviousKeyDown) != 0;
    if (callbacks_.onKey && key != VK_ESCAPE && !repeated) {
        callbacks_.onKey(static_cast<int>(key), pressed);
    }
}

void Win32Input::DispatchButton(HWND window, MouseButton button, bool pressed, LPARAM position)
{
    if (!callbacks_.onMouseButton) {
        return;
    }

    cursorX_ = GET_X_LPARAM(position);
    cursorY_ = GET_Y_LPARAM(position);
    const unsigned bit = ButtonBit(button);
    if (pressed) {
        // 창 밖에서도 이동과 버튼 뗌을 받을 수 있게 첫 버튼에서 캡처한다.
        if (heldButtons_ == 0) {
            SetCapture(window);
        }
        heldButtons_ |= bit;
    } else {
        if ((heldButtons_ & bit) == 0) {
            return;
        }
        heldButtons_ &= ~bit;
        // 마지막 버튼을 놓았을 때 캡처를 풀어 다른 창이 입력을 받을 수 있게 한다.
        if (heldButtons_ == 0 && GetCapture() == window) {
            ReleaseCapture();
        }
    }
    callbacks_.onMouseButton(button, pressed, cursorX_, cursorY_);
}

void Win32Input::ReleaseHeldButtons()
{
    // 캡처 해제와 포커스 상실 메시지가 연이어 와도 뗌을 한 번만 보낸다.
    const unsigned buttons = std::exchange(heldButtons_, 0U);
    if (buttons == 0) {
        return;
    }

    for (const auto button : MouseButtons) {
        if ((buttons & ButtonBit(button)) != 0) {
            callbacks_.onMouseButton(button, false, cursorX_, cursorY_);
        }
    }
}

void Win32Input::DispatchMouseDelta(HRAWINPUT input)
{
    if (!callbacks_.onMouseDelta) {
        return;
    }

    RAWINPUT raw{};
    UINT bytes = sizeof(raw);
    if (GetRawInputData(input, RID_INPUT, &raw, &bytes, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1)
        || raw.header.dwType != RIM_TYPEMOUSE) {
        return;
    }

    // 상대 장치는 커서가 화면 끝에 닿아도 실제 움직인 양을 제공한다.
    const RAWMOUSE& mouse = raw.data.mouse;
    int dx = mouse.lLastX;
    int dy = mouse.lLastY;
    if ((mouse.usFlags & MOUSE_MOVE_ABSOLUTE) != 0) {
        // 절대 장치는 0~65535 좌표를 보내므로 화면 크기로 환산해 이전 좌표와 뺀다.
        const bool virtualDesktop = (mouse.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
        const int width = GetSystemMetrics(virtualDesktop ? SM_CXVIRTUALSCREEN : SM_CXSCREEN);
        const int height = GetSystemMetrics(virtualDesktop ? SM_CYVIRTUALSCREEN : SM_CYSCREEN);
        const POINT position{MulDiv(mouse.lLastX, width, 65535), MulDiv(mouse.lLastY, height, 65535)};
        const auto previous = std::exchange(
            lastAbsoluteMouse_, AbsoluteMouseSample{raw.header.hDevice, virtualDesktop, position});
        if (!previous || previous->device != raw.header.hDevice || previous->virtualDesktop != virtualDesktop) {
            return;  // 장치를 바꿨거나 포커스를 되찾은 뒤 첫 좌표는 기준점으로만 쓴다.
        }
        dx = position.x - previous->position.x;
        dy = position.y - previous->position.y;
    } else {
        lastAbsoluteMouse_.reset();
    }

    if (dx != 0 || dy != 0) {
        callbacks_.onMouseDelta(dx, dy);
    }
}

}
