#pragma once

#include <filesystem>
#include <system_error>

namespace prince {

// 현재 프로세스의 EXE와 같은 폴더에 있는 assets 경로를 구한다.
// 성공하면 error를 비우며, 실패하면 빈 경로와 운영체제 오류를 돌려준다.
// 디렉터리나 모델 파일의 존재 여부는 경로를 사용하는 쪽에서 확인한다.
[[nodiscard]] std::filesystem::path GetAssetFolder(std::error_code& error);

}
