// ① 공용 메시 입출력(src/shared/MeshIo) 검사 프로그램이다.
// 정상 파일, 규격을 어긴 파일, 저장 후 재로딩을 차례로 확인하고 결과를 콘솔에 출력한다.
// 테스트 파일은 실행할 때 임시 폴더에 직접 만들므로 docs/나 assets/ 경로에 의존하지 않는다.

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

#include "shared/MeshIo.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {

using prince::MeshData;
using prince::MeshIoError;

int failedCount = 0;
int passedCount = 0;
std::filesystem::path testFolder;

void Report(bool passed, const std::string& name, const std::string& detail)
{
    if (passed) {
        ++passedCount;
        std::cout << "[통과] " << name << '\n';
    } else {
        ++failedCount;
        std::cout << "[실패] " << name << '\n';
    }
    if (!detail.empty()) {
        std::cout << "        " << detail << '\n';
    }
}

std::filesystem::path WriteTestFile(const std::string& fileName, const std::string& text)
{
    const std::filesystem::path path = testFolder / fileName;
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << text;
    return path;
}

// 경로에 한글(예: 사용자 폴더 이름)이 있어도 UTF-8 콘솔에서 깨지지 않게 변환한다.
std::string PathToUtf8(const std::filesystem::path& path)
{
#if defined(__cpp_char8_t)
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
#else
    return path.u8string();
#endif
}

std::string ReadWholeFile(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// docs/data/examples/mesh-triangle.dat와 같은 내용이다(7줄).
const std::string ValidTriangle =
    "SOR_MESH 1\n"
    "VERTICES 3\n"
    "0 0 0  0 1 0\n"
    "0 0 1  0 1 0\n"
    "1 0 0  0 1 0\n"
    "TRIANGLES 1\n"
    "0 1 2\n";

// 잘못된 파일이 정해진 줄과 구역에서 실패하는지, 그리고 실패해도 기존 메시가 남는지 확인한다.
void ExpectLoadFailure(const std::string& name, const std::string& fileName, const std::string& text,
                       int expectedLine, const std::string& expectedSection)
{
    MeshData mesh;
    MeshIoError error;
    // 먼저 정상 메시를 읽어 둔다. 실패한 로딩이 이 메시를 지우면 안 된다.
    prince::LoadMeshFile(WriteTestFile("keep.dat", ValidTriangle), mesh, error);

    const bool loaded = prince::LoadMeshFile(WriteTestFile(fileName, text), mesh, error);
    const bool rightPlace = error.line == expectedLine && error.section == expectedSection;
    const bool kept = mesh.vertices.size() == 3 && mesh.triangles.size() == 1;
    Report(!loaded && rightPlace && kept, name,
           loaded ? "실패해야 하는데 성공했다" : prince::FormatMeshIoError(error)
               + (rightPlace ? "" : "  <- 기대 위치 " + std::to_string(expectedLine) + "줄 [" + expectedSection + "]")
               + (kept ? "" : "  <- 기존 메시가 바뀌었다"));
}

void TestValidFiles()
{
    MeshData mesh;
    MeshIoError error;
    const bool loaded = prince::LoadMeshFile(WriteTestFile("triangle.dat", ValidTriangle), mesh, error);
    Report(loaded && mesh.vertices.size() == 3 && mesh.triangles.size() == 1
               && mesh.triangles[0][2] == 2 && mesh.vertices[2].position.x == 1.0f,
           "정상 샘플(mesh-triangle.dat과 같은 내용)을 읽는다",
           loaded ? "정점 3개, 삼각형 1개" : prince::FormatMeshIoError(error));

    // Windows 메모장처럼 CRLF 줄바꿈과 빈 줄, 여러 칸 공백이 섞여도 같은 메시로 읽어야 한다.
    const std::string crlf =
        "SOR_MESH 1\r\n\r\nVERTICES   3\r\n0 0 0 0 1 0\r\n0 0 1\t0 1 0\r\n1 0 0  0 1 0\r\n"
        "\r\nTRIANGLES 1\r\n0 1 2\r\n\r\n";
    MeshData crlfMesh;
    const bool crlfLoaded = prince::LoadMeshFile(WriteTestFile("crlf.dat", crlf), crlfMesh, error);
    Report(crlfLoaded && crlfMesh.vertices.size() == 3 && crlfMesh.triangles.size() == 1,
           "CRLF 줄바꿈, 빈 줄, 탭이 섞인 파일을 읽는다",
           crlfLoaded ? "" : prince::FormatMeshIoError(error));
}

void TestInvalidFiles()
{
    ExpectLoadFailure("첫 단어가 SOR_MESH가 아니면 거부한다", "bad-magic.dat",
                      "SOR_MESHX 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 1 2\n",
                      1, "header");
    ExpectLoadFailure("버전 2를 거부한다", "version2.dat",
                      "SOR_MESH 2\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 1 2\n",
                      1, "header");
    ExpectLoadFailure("UTF-8 BOM을 알려 준다", "bom.dat", "\xEF\xBB\xBF" + ValidTriangle, 1, "header");
    ExpectLoadFailure("정점이 3개보다 적으면 거부한다", "too-few.dat",
                      "SOR_MESH 1\nVERTICES 2\n0 0 0 0 1 0\n0 0 1 0 1 0\nTRIANGLES 1\n0 1 2\n", 2, "VERTICES");
    ExpectLoadFailure("nan 좌표를 거부한다", "nan.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 nan 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 1 2\n",
                      4, "VERTICES");
    ExpectLoadFailure("길이가 0.5인 법선을 거부한다", "short-normal.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 0.5 0\nTRIANGLES 1\n0 1 2\n",
                      5, "VERTICES");
    ExpectLoadFailure("소수점을 쉼표로 쓴 값을 거부한다", "comma.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n0,5 0 0 0 1 0\nTRIANGLES 1\n0 1 2\n",
                      5, "VERTICES");
    // 정점 2번의 숫자가 5개뿐이면 6번째 숫자 자리에서 다음 줄의 TRIANGLES를 만나 실패한다.
    ExpectLoadFailure("정점 숫자가 모자라면 거부한다", "missing-number.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1\nTRIANGLES 1\n0 1 2\n",
                      6, "VERTICES");
    ExpectLoadFailure("범위 밖 인덱스를 거부한다", "index-range.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 1 3\n",
                      7, "TRIANGLES");
    ExpectLoadFailure("음수 인덱스를 거부한다", "index-negative.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 -1 2\n",
                      7, "TRIANGLES");
    ExpectLoadFailure("같은 인덱스가 반복된 삼각형을 거부한다", "index-repeat.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 1\n0 1 1\n",
                      7, "TRIANGLES");
    // 세 점이 모두 Z축 위에 있으면 외적이 0이다. SOR에서 회전축 위 점을 잘못 이으면 생기는 경우다.
    ExpectLoadFailure("면적이 0인 삼각형을 거부한다", "zero-area.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n0 0 2 0 1 0\nTRIANGLES 1\n0 1 2\n",
                      7, "TRIANGLES");
    ExpectLoadFailure("TRIANGLES 개수보다 삼각형이 적으면 거부한다", "triangle-count.dat",
                      "SOR_MESH 1\nVERTICES 3\n0 0 0 0 1 0\n0 0 1 0 1 0\n1 0 0 0 1 0\nTRIANGLES 2\n0 1 2\n",
                      7, "TRIANGLES");
    ExpectLoadFailure("마지막 삼각형 뒤의 내용을 거부한다", "trailing.dat", ValidTriangle + "extra\n", 8,
                      "TRIANGLES");

    MeshData mesh;
    MeshIoError error;
    const bool loaded = prince::LoadMeshFile(testFolder / "does-not-exist.dat", mesh, error);
    Report(!loaded && error.section == "file" && error.line == 0, "없는 파일은 file 오류로 알려 준다",
           prince::FormatMeshIoError(error));
}

void TestSaveAndReload()
{
    // 법선을 정규화한 비스듬한 값까지 넣어, 소수 6자리로 저장해도 길이 검사를 통과하는지 본다.
    const float d = 1.0f / std::sqrt(3.0f);
    MeshData original;
    original.vertices = {
        {{0.0f, 0.0f, 0.0f}, {d, d, d}},
        {{0.25f, 0.5f, -0.125f}, {0.0f, 1.0f, 0.0f}},
        {{0.3f, 0.75f, 0.1f}, {-d, d, -d}},
        {{-0.2f, 0.4f, 0.3f}, {0.0f, 0.0f, 1.0f}},
    };
    original.triangles = {{{0, 1, 2}}, {{0, 2, 3}}};

    MeshIoError error;
    const std::filesystem::path path = testFolder / "saved" / "round-trip.dat";
    const bool saved = prince::SaveMeshFile(path, original, error);
    MeshData reloaded;
    const bool loaded = saved && prince::LoadMeshFile(path, reloaded, error);

    bool same = loaded && reloaded.vertices.size() == original.vertices.size()
                && reloaded.triangles == original.triangles;
    for (std::size_t i = 0; same && i < original.vertices.size(); ++i) {
        const auto& a = original.vertices[i];
        const auto& b = reloaded.vertices[i];
        same = std::fabs(a.position.x - b.position.x) < 1e-5f && std::fabs(a.position.y - b.position.y) < 1e-5f
               && std::fabs(a.position.z - b.position.z) < 1e-5f && std::fabs(a.normal.x - b.normal.x) < 1e-5f
               && std::fabs(a.normal.y - b.normal.y) < 1e-5f && std::fabs(a.normal.z - b.normal.z) < 1e-5f;
    }
    Report(same, "저장한 메시를 다시 읽으면 같은 값이 나온다 (하위 폴더 자동 생성 포함)",
           same ? "" : prince::FormatMeshIoError(error));

    const std::string text = ReadWholeFile(path);
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    const bool format = text.rfind("SOR_MESH 1\nVERTICES 4\n", 0) == 0 && text.find('\r') == std::string::npos
                        && text.find(',') == std::string::npos && !std::filesystem::exists(temporary);
    Report(format, "저장 파일은 SOR_MESH 1 머리말, LF 줄바꿈, 소수점 '.'을 쓰고 임시 파일을 남기지 않는다",
           format ? "" : "파일 앞부분: " + text.substr(0, 40));

    // 모델러는 같은 파일에 여러 번 저장한다. 기존 파일을 새 내용으로 바꿔야 한다.
    MeshData edited = original;
    edited.vertices[1].position.y = 0.6f;
    MeshData overwritten;
    const bool resaved = prince::SaveMeshFile(path, edited, error)
                         && prince::LoadMeshFile(path, overwritten, error);
    Report(resaved && std::fabs(overwritten.vertices[1].position.y - 0.6f) < 1e-5f,
           "같은 경로에 다시 저장하면 기존 파일을 새 내용으로 바꾼다",
           resaved ? "" : prince::FormatMeshIoError(error));

    MeshData broken = original;
    broken.triangles.push_back({{0, 1, 9}});
    const std::filesystem::path brokenPath = testFolder / "broken.dat";
    const bool brokenSaved = prince::SaveMeshFile(brokenPath, broken, error);
    Report(!brokenSaved && error.section == "TRIANGLES" && !std::filesystem::exists(brokenPath),
           "규칙을 어긴 메시는 저장하지 않고 파일도 만들지 않는다", prince::FormatMeshIoError(error));
}

}  // namespace

int main()
{
#ifdef _WIN32
    // 한국어 결과를 콘솔에 바르게 보이도록 출력 코드 페이지를 UTF-8로 바꾼다.
    SetConsoleOutputCP(CP_UTF8);
#endif
    testFolder = std::filesystem::temp_directory_path() / "the-little-prince-meshio-test";
    std::error_code code;
    std::filesystem::remove_all(testFolder, code);
    std::filesystem::create_directories(testFolder);
    std::cout << "MeshIo 검사 폴더: " << PathToUtf8(testFolder) << "\n\n";

    TestValidFiles();
    TestInvalidFiles();
    TestSaveAndReload();

    std::cout << "\n결과: 통과 " << passedCount << "개, 실패 " << failedCount << "개\n";
    return failedCount == 0 ? 0 : 1;
}
