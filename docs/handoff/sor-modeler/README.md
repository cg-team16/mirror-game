# ① SOR 모델러 → ② 미로 월드 인수인계

| 항목 | 내용 |
| --- | --- |
| 보내는 역할 → 받는 역할 | ① SOR 모델러 → ② 미로 월드(로더 사용), ④ 통합(오류 전달·검증) |
| 형식 버전 | `SOR_MESH 1` · [메시 형식](../../data/mesh-format.md) |
| 브랜치·커밋 | `feat/sor-modeler` · `afc3038` 로더·저장, `e2fd2cf` 로더 검사 · PR #1 |
| 이번 전달 범위 | 공용 `.dat` 로더·저장과 검사 결과. SOR로 생성한 메시 샘플과 최종 모델 4개는 다음 전달에 포함한다. |

이 폴더는 팀원이 읽고 확인하는 자료다. 게임과 모델러는 실행 중에 이 폴더를 읽지 않는다. 실행용 모델은 [`assets/models/`](../../../assets/README.md)에 둔다.

## 전달물

| 전달물 | 위치 | 용도 |
| --- | --- | --- |
| 공용 로더·저장 | `src/shared/MeshIo.h`, `src/shared/MeshIo.cpp` · CMake 타깃 `MeshIo` | `.dat` 파일과 `prince::MeshData` 사이의 변환 |
| 로더 검사 프로그램 | `tools/sor_modeler/tests/MeshIoTest.cpp` · CMake 타깃 `MeshIoTest` | 정상 파일, 규칙을 어긴 파일, 저장·재로딩을 21가지로 검사 |
| 검사 실행 기록 | [meshio-test-result.txt](meshio-test-result.txt) | Windows x64 · MSVC · windows-debug에서 실행한 출력 |
| 유효한 최소 샘플 | [docs/data/examples/mesh-triangle.dat](../../data/examples/mesh-triangle.dat) | 형식 확인용 삼각형 1개 |

모델러 EXE는 `.gitignore`가 `*.exe`를 제외하므로 저장소에 넣지 않는다. 각자 빌드한 뒤 `out/build/windows-debug/bin/`에서 실행한다.

## 로드 방법

`TheLittlePrince` 타깃에는 `MeshIo`가 이미 링크되어 있다. 월드 초기화에서 모델마다 한 번 읽어 보관한다.

~~~cpp
#include "shared/MeshIo.h"

prince::MeshData roseMesh;
prince::MeshIoError error;
if (!prince::LoadMeshFile(assetFolder / "models" / "rose.dat", roseMesh, error)) {
    // 예: ...rose.dat:15 [VERTICES] 정점 3번: 법선 길이가 0.5이다 ...
    const std::string text = prince::FormatMeshIoError(error);  // ④에게 전달하거나 화면에 표시
}
~~~

- 성공하면 `true`이고 `roseMesh`에 위치·단위 법선·삼각형 인덱스가 들어간다.
- 실패하면 `false`이고 `roseMesh`는 호출 전 내용을 유지한다. `error`에는 경로, 1부터 센 줄 번호(파일 전체 문제는 0), 구역(`file`, `header`, `VERTICES`, `TRIANGLES`), 한국어 이유가 들어간다.
- `assetFolder`는 EXE 옆 `assets/` 폴더다. 현재 작업 디렉토리와 무관하게 EXE 위치로 구한다([실행 에셋](../../../assets/README.md)). 이 경로를 구하는 공용 함수의 위치는 ②·④와 정한다.
- 저장은 `prince::SaveMeshFile(path, mesh, error)`다. 로더와 같은 규칙으로 먼저 검사하므로 잘못된 메시는 파일로 만들지 않는다.

## 확인 방법과 기대 결과

| 확인 | 방법 | 기대 결과 |
| --- | --- | --- |
| 로더 규칙 | `cmake --build --preset windows-debug` 후 `out\build\windows-debug\bin\MeshIoTest.exe` 실행 | 마지막 줄 `결과: 통과 21개, 실패 0개`, 종료 코드 0 |
| 최소 샘플 | 검사 코드에서 `mesh-triangle.dat`를 `LoadMeshFile`로 읽는다 | `true`, 정점 3개, 삼각형 1개 |
| 잘못된 파일 | 법선 길이를 0.5로 바꾼 파일을 읽는다 | `false`, `...:5 [VERTICES] 정점 2번: 법선 길이가 0.5이다...`, 기존 메시 유지 |

## ②가 모델을 바닥에 올릴 때의 규칙

- 오른손 좌표계, 미터 단위, `Y+`가 위다([데이터 계약](../../data/README.md)).
- 원점은 모델의 바닥 접점 중심(로컬 `y = 0`, XZ 중심)이다. `ObjectInstance`의 위치에 원점을 그대로 놓으면 바닥에 선다.
- 모델 행렬은 `T * R_y * S`이고 배율 1.0이 아래 기준 크기다.
- 삼각형은 바깥에서 보아 반시계 방향이다. `glFrontFace(GL_CCW)`의 앞면과 같아 후면 제거를 켜도 된다. 법선은 길이 1이므로 조명에 그대로 쓴다.

| 파일 | 모델 ID / 역할 | 최대 반경 | 최대 높이 | 참고 |
| --- | --- | ---: | ---: | --- |
| `rose.dat` | `Rose` / `Rose` | 0.30 m | 0.75 m | 수집 비트 1 |
| `star.dat` | `Star` / `Star` | 0.30 m | 0.65 m | 수집 비트 2 |
| `hat.dat` | `Hat` / `Hat` | 0.35 m | 0.45 m | 수집 비트 4 |
| `lamp.dat` | `LampPost` / `LampObstacle` | 0.30 m | 1.80 m | 충돌 반경 0.30 m, 광원 로컬 Y 1.65 m |

## 다음 전달 예정

| 전달 | 내용 |
| --- | --- |
| SOR 메시 생성 | 프로파일 → Y축 회전 → 인덱스 → 법선 계산(`tools/sor_modeler/SorMesh`)과 생성 샘플(원기둥, 구, 72° 별 보석)을 이 폴더의 `samples/`에 추가한다. |
| 모델러 화면 | 3D 미리보기, 점 입력·편집, 각도 변경, 저장. 입력은 `OpenGlHost` 입력 콜백을 ③·팀장과 합의한 뒤 연결한다. |
| 최종 모델 | 팀이 합의한 형태의 `rose`, `star`, `hat`, `lamp`를 `assets/models/`에 넣고 이 문서를 갱신한다. |
