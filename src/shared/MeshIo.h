#pragma once

#include "shared/MeshData.h"

#include <filesystem>
#include <string>

namespace prince {

// SOR_MESH v1 파일을 읽거나 쓰다가 실패한 위치와 이유를 담는다.
// docs/data/mesh-format.md의 "잘못된 행이나 섹션"과 docs/api/README.md의 "경로와 항목"을 함께 전달한다.
struct MeshIoError {
    std::filesystem::path path;  // 문제가 생긴 파일
    int line = 0;                // 1부터 센 줄 번호. 0이면 특정 줄이 아니라 파일이나 메시 전체의 문제다.
    std::string section;         // "file", "header", "VERTICES", "TRIANGLES" 중 하나
    std::string message;         // 무엇이 잘못됐는지 설명하는 한국어 문장(UTF-8)
};

// path에 있는 SOR_MESH v1 메시를 읽는다.
// 성공하면 mesh를 읽은 내용으로 바꾸고 true를 돌려준다.
// 실패하면 mesh는 호출 전 내용을 그대로 유지하고, error에 위치와 이유를 채운 뒤 false를 돌려준다.
bool LoadMeshFile(const std::filesystem::path& path, MeshData& mesh, MeshIoError& error);

// mesh를 SOR_MESH v1 형식으로 path에 저장한다.
// 로더와 같은 규칙으로 먼저 검사하고, 규칙을 어긴 메시는 파일을 만들지 않고 false를 돌려준다.
bool SaveMeshFile(const std::filesystem::path& path, const MeshData& mesh, MeshIoError& error);

// 메모리에 있는 메시가 SOR_MESH v1 규칙(유한한 좌표, 단위 법선, 인덱스 범위, 면적 있는 삼각형)을 지키는지 검사한다.
// 파일을 읽지 않으므로 error.line은 0이고, 메시지에 정점·삼각형 번호를 적는다.
bool ValidateMeshData(const MeshData& mesh, MeshIoError& error);

// 오류를 "경로:줄 [구역] 내용" 형태의 한 줄 UTF-8 문자열로 만든다.
std::string FormatMeshIoError(const MeshIoError& error);

}
