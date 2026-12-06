#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <charconv>
#include <cmath>
#include <locale>
#include <sstream>
#include <string>

namespace prince {

inline std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
    return wide;
}

template<typename Number>
std::wstring FormatNumber(Number value)
{
    // 숫자를 다시 읽을 때 원래 float을 복원하는 가장 짧은 형태를 쓴다.
    char text[64];
    const auto result = std::to_chars(text, text + sizeof(text), value);
    return std::wstring(text, result.ptr);
}

template<typename Number>
bool ReadNumber(HWND control, Number& value)
{
    constexpr int capacity = 64;
    wchar_t text[capacity]{};
    if (GetWindowTextLengthW(control) >= capacity || GetWindowTextW(control, text, capacity) == 0) {
        return false;
    }
    std::wistringstream input(text);
    input.imbue(std::locale::classic());
    if (!(input >> value) || !std::isfinite(value)) {
        return false;
    }
    input >> std::ws;
    return input.eof();
}

}
