#include "shared/MeshIo.h"

#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <locale>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

namespace prince {
namespace {

// ---- 규격 값 (docs/data/mesh-format.md) ------------------------------------------

constexpr std::string_view MagicWord = "SOR_MESH";
constexpr std::uint64_t SupportedVersion = 1;
// 법선 길이는 1과의 차이가 이 값 이하여야 한다.
constexpr double NormalLengthTolerance = 1e-4;
// 두 변의 외적 길이는 삼각형 넓이의 2배다. 이보다 작으면 세 점이 거의 한 직선 위에 있는 면적 0 삼각형으로 본다.
constexpr double MinCrossLength = 1e-10;
// 정점 하나는 x y z nx ny nz 여섯 숫자로 이루어진다.
constexpr const char* VertexFieldNames[6] = {"x", "y", "z", "nx", "ny", "nz"};

// ---- 토큰 읽기 ---------------------------------------------------------------------

struct Token {
    std::string_view text;
    int line = 0;  // 토큰이 시작한 줄(1부터)
};

// 공백, 탭, CR, LF를 모두 구분자로 보고 단어(토큰)를 하나씩 꺼낸다.
// 규격상 줄바꿈도 구분자일 뿐이지만, 오류 위치를 알려 주려고 각 토큰의 줄 번호를 함께 기록한다.
class TokenReader {
public:
    explicit TokenReader(std::string_view text) : text_(text) {}

    // 다음 토큰을 token에 담고 true. 파일이 끝났으면 마지막 토큰의 줄 번호를 담고 false.
    bool Next(Token& token)
    {
        SkipSeparators();
        if (position_ >= text_.size()) {
            token = {std::string_view{}, lastTokenLine_};
            return false;
        }
        const std::size_t begin = position_;
        while (position_ < text_.size() && !IsSeparator(text_[position_])) {
            ++position_;
        }
        lastTokenLine_ = line_;
        token = {text_.substr(begin, position_ - begin), line_};
        return true;
    }

private:
    static bool IsSeparator(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

    void SkipSeparators()
    {
        while (position_ < text_.size() && IsSeparator(text_[position_])) {
            if (text_[position_] == '\n') {
                ++line_;  // CRLF와 LF 모두 LF에서 한 줄로 센다.
            }
            ++position_;
        }
    }

    std::string_view text_;
    std::size_t position_ = 0;
    int line_ = 1;
    int lastTokenLine_ = 1;
};

// ---- 숫자 해석 ---------------------------------------------------------------------

// from_chars는 시스템 로캘과 무관하게 소수점을 '.'으로만 읽는다(규격의 C 로캘 조건).
// 토큰 전체가 숫자여야 성공으로 본다. "1.5abc" 같은 값은 실패다.
bool ParseFloat(std::string_view text, float& value)
{
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, result] = std::from_chars(first, last, value);
    return result == std::errc() && end == last;
}

// 개수와 인덱스는 0 이상의 정수만 받는다. "-1"이나 "2.0"은 실패다.
bool ParseUnsigned(std::string_view text, std::uint64_t& value)
{
    const char* first = text.data();
    const char* last = first + text.size();
    const auto [end, result] = std::from_chars(first, last, value);
    return result == std::errc() && end == last;
}

// ---- 기하 검사 (로딩과 저장이 같은 함수를 쓴다) ---------------------------------------

double Length(const Vec3& v)
{
    const double x = v.x;
    const double y = v.y;
    const double z = v.z;
    return std::sqrt(x * x + y * y + z * z);
}

bool IsFinite(const Vec3& v)
{
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// |(b - a) × (c - a)|. 수업 Prac05의 법선 식 N = (V2 - V1) × (V3 - V1)과 같은 외적이다.
double CrossLength(const Vec3& a, const Vec3& b, const Vec3& c)
{
    const double ux = static_cast<double>(b.x) - a.x;
    const double uy = static_cast<double>(b.y) - a.y;
    const double uz = static_cast<double>(b.z) - a.z;
    const double vx = static_cast<double>(c.x) - a.x;
    const double vy = static_cast<double>(c.y) - a.y;
    const double vz = static_cast<double>(c.z) - a.z;
    const double nx = uy * vz - uz * vy;
    const double ny = uz * vx - ux * vz;
    const double nz = ux * vy - uy * vx;
    return std::sqrt(nx * nx + ny * ny + nz * nz);
}

std::string FormatNumber(double value)
{
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(6) << value;
    return out.str();
}

// 정점 하나가 규칙을 지키면 true. 아니면 이유를 reason에 쓰고 false.
bool CheckVertex(const MeshVertex& vertex, std::string& reason)
{
    if (!IsFinite(vertex.position)) {
        reason = "위치에 유한하지 않은 값(nan 또는 inf)이 있다";
        return false;
    }
    if (!IsFinite(vertex.normal)) {
        reason = "법선에 유한하지 않은 값(nan 또는 inf)이 있다";
        return false;
    }
    const double length = Length(vertex.normal);
    if (std::fabs(length - 1.0) > NormalLengthTolerance) {
        reason = "법선 길이가 " + FormatNumber(length) + "이다. 길이는 1(오차 0.0001 이하)이어야 한다";
        return false;
    }
    return true;
}

// 삼각형 하나가 규칙을 지키면 true. 아니면 이유를 reason에 쓰고 false.
bool CheckTriangle(const std::array<std::uint32_t, 3>& triangle,
                   const std::vector<MeshVertex>& vertices, std::string& reason)
{
    const std::string indices = std::to_string(triangle[0]) + " " + std::to_string(triangle[1])
                                + " " + std::to_string(triangle[2]);
    for (const std::uint32_t index : triangle) {
        if (index >= vertices.size()) {
            reason = "범위를 벗어난 인덱스 " + std::to_string(index) + ". 인덱스는 0 이상 "
                     + std::to_string(vertices.size()) + " 미만이어야 한다";
            return false;
        }
    }
    if (triangle[0] == triangle[1] || triangle[1] == triangle[2] || triangle[0] == triangle[2]) {
        reason = "한 삼각형에 같은 인덱스가 반복된다 (" + indices + ")";
        return false;
    }
    const double cross = CrossLength(vertices[triangle[0]].position, vertices[triangle[1]].position,
                                     vertices[triangle[2]].position);
    if (cross < MinCrossLength) {
        reason = "세 점이 한 점 또는 한 직선 위에 있어 면적이 0인 삼각형이다 (" + indices + ")";
        return false;
    }
    return true;
}

// ---- 오류 기록 ---------------------------------------------------------------------

bool Fail(MeshIoError& error, const std::filesystem::path& path, int line, const char* section,
          std::string message)
{
    error.path = path;
    error.line = line;
    error.section = section;
    error.message = std::move(message);
    return false;
}

// 오류 문장 끝에 실제로 읽은 토큰을 붙인다. 너무 긴 토큰은 앞부분만 보여 준다.
std::string Found(const Token& token, bool exists)
{
    if (!exists) {
        return " (파일이 여기서 끝났다)";
    }
    constexpr std::size_t MaxShown = 24;
    std::string shown(token.text.substr(0, MaxShown));
    if (token.text.size() > MaxShown) {
        shown += "...";
    }
    return " (읽은 값: '" + shown + "')";
}

std::string PathToUtf8(const std::filesystem::path& path)
{
#if defined(__cpp_char8_t)
    const auto text = path.u8string();  // C++20에서는 std::u8string이다.
    return std::string(text.begin(), text.end());
#else
    return path.u8string();  // C++17에서는 UTF-8 std::string이다.
#endif
}

}  // namespace

// ---- 로딩 --------------------------------------------------------------------------

bool LoadMeshFile(const std::filesystem::path& path, MeshData& mesh, MeshIoError& error)
{
    // 바이너리 모드로 읽어야 Windows에서도 CR 문자를 그대로 받아 줄 번호를 정확히 셀 수 있다.
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return Fail(error, path, 0, "file", "파일을 열 수 없다. 경로와 파일 이름을 확인한다");
    }
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) {
        return Fail(error, path, 0, "file", "파일을 읽는 중에 오류가 났다");
    }

    // 규격은 BOM 없는 UTF-8이다. 메모장 등이 붙인 BOM(EF BB BF)은 첫 토큰을 깨뜨리므로 따로 알려 준다.
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF
        && static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        return Fail(error, path, 1, "header", "파일 앞에 UTF-8 BOM이 있다. BOM 없는 UTF-8로 저장한다");
    }

    TokenReader reader(text);
    Token token;
    bool exists = false;

    // 1) 머리말: SOR_MESH 1
    exists = reader.Next(token);
    if (!exists || token.text != MagicWord) {
        return Fail(error, path, token.line, "header",
                    "첫 단어는 SOR_MESH여야 한다" + Found(token, exists));
    }
    exists = reader.Next(token);
    std::uint64_t version = 0;
    if (!exists || !ParseUnsigned(token.text, version)) {
        return Fail(error, path, token.line, "header",
                    "SOR_MESH 뒤에 버전 번호가 필요하다" + Found(token, exists));
    }
    if (version != SupportedVersion) {
        return Fail(error, path, token.line, "header",
                    "지원하지 않는 버전이다 (읽은 값: " + std::to_string(version) + ", 지원: 1)");
    }

    // 임시 메시에 먼저 읽는다. 모든 검사를 통과한 뒤에만 호출자의 mesh와 바꾼다(실패 시 기존 메시 유지).
    MeshData loaded;

    // 2) VERTICES n, 그리고 정점 n개
    exists = reader.Next(token);
    if (!exists || token.text != "VERTICES") {
        return Fail(error, path, token.line, "VERTICES",
                    "VERTICES 구역이 와야 한다" + Found(token, exists));
    }
    exists = reader.Next(token);
    std::uint64_t vertexCount = 0;
    if (!exists || !ParseUnsigned(token.text, vertexCount)) {
        return Fail(error, path, token.line, "VERTICES",
                    "VERTICES 뒤에 0 이상의 정수 개수가 필요하다" + Found(token, exists));
    }
    if (vertexCount < 3) {
        return Fail(error, path, token.line, "VERTICES",
                    "정점은 삼각형을 만들 수 있게 3개 이상이어야 한다");
    }
    if (vertexCount > std::numeric_limits<std::uint32_t>::max()) {
        return Fail(error, path, token.line, "VERTICES", "정점 개수가 32비트 인덱스 범위를 넘는다");
    }

    for (std::uint64_t i = 0; i < vertexCount; ++i) {
        float values[6] = {};
        int firstLine = 0;
        for (int field = 0; field < 6; ++field) {
            exists = reader.Next(token);
            if (!exists || !ParseFloat(token.text, values[field])) {
                return Fail(error, path, token.line, "VERTICES",
                            "정점 " + std::to_string(i) + "번의 " + VertexFieldNames[field]
                                + " 값이 숫자가 아니다. 정점마다 x y z nx ny nz 여섯 숫자가 필요하다"
                                + Found(token, exists));
            }
            if (field == 0) {
                firstLine = token.line;
            }
        }
        MeshVertex vertex;
        vertex.position = {values[0], values[1], values[2]};
        vertex.normal = {values[3], values[4], values[5]};
        std::string reason;
        if (!CheckVertex(vertex, reason)) {
            return Fail(error, path, firstLine, "VERTICES",
                        "정점 " + std::to_string(i) + "번: " + reason);
        }
        loaded.vertices.push_back(vertex);
    }

    // 3) TRIANGLES m, 그리고 삼각형 m개
    exists = reader.Next(token);
    if (!exists || token.text != "TRIANGLES") {
        return Fail(error, path, token.line, "TRIANGLES",
                    "정점 " + std::to_string(vertexCount)
                        + "개 다음에는 TRIANGLES 구역이 와야 한다. VERTICES 개수와 실제 정점 수를 확인한다"
                        + Found(token, exists));
    }
    exists = reader.Next(token);
    std::uint64_t triangleCount = 0;
    if (!exists || !ParseUnsigned(token.text, triangleCount)) {
        return Fail(error, path, token.line, "TRIANGLES",
                    "TRIANGLES 뒤에 0 이상의 정수 개수가 필요하다" + Found(token, exists));
    }
    if (triangleCount < 1) {
        return Fail(error, path, token.line, "TRIANGLES", "삼각형은 1개 이상이어야 한다");
    }

    for (std::uint64_t i = 0; i < triangleCount; ++i) {
        std::array<std::uint32_t, 3> triangle{};
        int firstLine = 0;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            exists = reader.Next(token);
            std::uint64_t index = 0;
            if (!exists || !ParseUnsigned(token.text, index)) {
                return Fail(error, path, token.line, "TRIANGLES",
                            "삼각형 " + std::to_string(i) + "번의 " + std::to_string(corner + 1)
                                + "번째 인덱스가 0 이상의 정수가 아니다" + Found(token, exists));
            }
            if (index >= vertexCount) {
                return Fail(error, path, token.line, "TRIANGLES",
                            "삼각형 " + std::to_string(i) + "번: 범위를 벗어난 인덱스 " + std::to_string(index)
                                + ". 인덱스는 0 이상 " + std::to_string(vertexCount) + " 미만이어야 한다");
            }
            if (corner == 0) {
                firstLine = token.line;
            }
            triangle[corner] = static_cast<std::uint32_t>(index);
        }
        std::string reason;
        if (!CheckTriangle(triangle, loaded.vertices, reason)) {
            return Fail(error, path, firstLine, "TRIANGLES",
                        "삼각형 " + std::to_string(i) + "번: " + reason);
        }
        loaded.triangles.push_back(triangle);
    }

    // 4) 마지막 삼각형 뒤에는 공백과 줄바꿈만 허용한다.
    if (reader.Next(token)) {
        return Fail(error, path, token.line, "TRIANGLES",
                    "마지막 삼각형 뒤에 다른 내용이 있다. TRIANGLES 개수와 실제 삼각형 수를 확인한다"
                        + Found(token, true));
    }

    mesh = std::move(loaded);
    return true;
}

// ---- 검사와 저장 -------------------------------------------------------------------

bool ValidateMeshData(const MeshData& mesh, MeshIoError& error)
{
    const std::filesystem::path noFile;
    if (mesh.vertices.size() < 3) {
        return Fail(error, noFile, 0, "VERTICES", "정점은 3개 이상이어야 한다");
    }
    if (mesh.vertices.size() > std::numeric_limits<std::uint32_t>::max()) {
        return Fail(error, noFile, 0, "VERTICES", "정점 개수가 32비트 인덱스 범위를 넘는다");
    }
    if (mesh.triangles.empty()) {
        return Fail(error, noFile, 0, "TRIANGLES", "삼각형은 1개 이상이어야 한다");
    }
    std::string reason;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
        if (!CheckVertex(mesh.vertices[i], reason)) {
            return Fail(error, noFile, 0, "VERTICES", "정점 " + std::to_string(i) + "번: " + reason);
        }
    }
    for (std::size_t i = 0; i < mesh.triangles.size(); ++i) {
        if (!CheckTriangle(mesh.triangles[i], mesh.vertices, reason)) {
            return Fail(error, noFile, 0, "TRIANGLES", "삼각형 " + std::to_string(i) + "번: " + reason);
        }
    }
    return true;
}

bool SaveMeshFile(const std::filesystem::path& path, const MeshData& mesh, MeshIoError& error)
{
    // 잘못된 메시는 파일로 만들지 않는다. 그래야 게임 쪽 로더가 모델러 결과를 항상 읽을 수 있다.
    if (!ValidateMeshData(mesh, error)) {
        error.path = path;
        return false;
    }

    // 소수점 '.'을 보장하려고 C 로캘로 쓴다. 소수 6자리(마이크로미터)는 법선 오차 1e-4보다 충분히 정밀하다.
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::fixed << std::setprecision(6);
    out << "SOR_MESH " << SupportedVersion << '\n';
    out << "VERTICES " << mesh.vertices.size() << '\n';
    for (const MeshVertex& vertex : mesh.vertices) {
        out << vertex.position.x << ' ' << vertex.position.y << ' ' << vertex.position.z << "  "
            << vertex.normal.x << ' ' << vertex.normal.y << ' ' << vertex.normal.z << '\n';
    }
    out << "TRIANGLES " << mesh.triangles.size() << '\n';
    for (const auto& triangle : mesh.triangles) {
        out << triangle[0] << ' ' << triangle[1] << ' ' << triangle[2] << '\n';
    }

    std::error_code code;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), code);
        if (code) {
            return Fail(error, path, 0, "file",
                        "저장할 폴더를 만들 수 없다 (오류 코드 " + std::to_string(code.value()) + ")");
        }
    }

    // 임시 파일에 모두 쓴 다음 원래 이름으로 바꾼다. 저장 중에 실패해도 기존 파일은 깨지지 않는다.
    // 바이너리 모드로 써야 Windows에서도 줄바꿈이 LF로 남는다(.gitattributes의 *.dat eol=lf).
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            return Fail(error, path, 0, "file", "저장할 파일을 만들 수 없다. 폴더 권한이나 경로를 확인한다");
        }
        file << out.str();
        file.flush();
        if (!file) {
            file.close();
            std::filesystem::remove(temporary, code);
            return Fail(error, path, 0, "file", "파일을 쓰는 중에 오류가 났다");
        }
    }
    std::filesystem::rename(temporary, path, code);
    if (code) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return Fail(error, path, 0, "file",
                    "임시 파일을 최종 파일로 바꾸지 못했다 (오류 코드 " + std::to_string(code.value()) + ")");
    }
    return true;
}

std::string FormatMeshIoError(const MeshIoError& error)
{
    std::string text = error.path.empty() ? std::string("(메모리 메시)") : PathToUtf8(error.path);
    if (error.line > 0) {
        text += ":" + std::to_string(error.line);
    }
    text += " [" + error.section + "] " + error.message;
    return text;
}

}
