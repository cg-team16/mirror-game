#include "platform/AssetPath.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <string>

namespace prince {

std::filesystem::path GetAssetFolder(std::error_code& error)
{
    // 모듈 핸들을 비워 현재 실행 중인 EXE의 유니코드 경로를 얻는다.
    constexpr DWORD MaxPathCapacity = 32768;
    std::wstring modulePath(MAX_PATH, L'\0');
    while (true) {
        const auto capacity = static_cast<DWORD>(modulePath.size());
        const DWORD length = GetModuleFileNameW(nullptr, modulePath.data(), capacity);
        if (length == 0) {
            error.assign(static_cast<int>(GetLastError()), std::system_category());
            return {};
        }
        if (length < capacity) {
            modulePath.resize(length);
            error.clear();
            return std::filesystem::path(modulePath).parent_path() / L"assets";
        }

        // 버퍼가 가득 찬 경우 잘린 경로를 쓰지 않고 더 큰 버퍼로 다시 조회한다.
        if (capacity == MaxPathCapacity) {
            error.assign(ERROR_INSUFFICIENT_BUFFER, std::system_category());
            return {};
        }
        modulePath.resize(std::min(capacity * 2, MaxPathCapacity));
    }
}

}
