# ① SOR 모델러 → ② 미로 월드 인수인계

| 항목 | 내용 |
| --- | --- |
| 보내는 역할 → 받는 역할 | ① SOR 모델러 → ② 미로 월드(로더 사용), ④ 통합(오류 전달·검증) |
| 형식 버전 | `SOR_MESH 1` · [메시 형식](../../data/mesh-format.md) |
| 초기 인수인계 | `feat/sor-modeler` · PR #1 공용 로더·저장(`afc3038`, `e2fd2cf`) · PR #2 SOR 생성과 모델 4개(`8cf4d59` 형상 옵션, `508a6f0` 프리셋·미리보기·내보내기, `0b0ca72` 메시 검사, `5e58601` 모델 파일) |
| 후속 변경 | `72151a8` 프로파일·회전 편집 · `1218536` 게임과 모델러의 실행 폴더 통합 |

이 폴더는 팀원이 읽고 확인하는 자료다. 게임과 모델러는 실행 중에 이 폴더를 읽지 않는다. 실행용 모델은 [`assets/models/`](../../../assets/README.md)에 둔다.

## 전달물

| 전달물 | 위치 | 용도 |
| --- | --- | --- |
| 공용 로더·저장 | `src/shared/MeshIo.h`, `src/shared/MeshIo.cpp` · CMake 타깃 `MeshIo` | `.dat` 파일과 `prince::MeshData` 사이의 변환 |
| 로더 검사 프로그램 | `tools/sor_modeler/tests/MeshIoTest.cpp` · CMake 타깃 `MeshIoTest` | 정상 파일, 규칙을 어긴 파일, 저장·재로딩을 21가지로 검사 |
| 검사 실행 기록 | [meshio-test-result.txt](meshio-test-result.txt) | Windows x64 · MSVC · windows-debug에서 실행한 출력 |
| 유효한 최소 샘플 | [docs/data/examples/mesh-triangle.dat](../../data/examples/mesh-triangle.dat) | 형식 확인용 삼각형 1개 |
| SOR 메시 생성 | `tools/sor_modeler/SorMesh.h`, `SorMesh.cpp` · CMake 타깃 `SorMesh` | 프로파일 점 (r, y)를 Y축으로 돌려 정점·삼각형 인덱스·단위 법선을 만든다. 별 단면, 둘레 물결, 세우기 선택 기능 |
| 모델 설정 | `tools/sor_modeler/ModelPresets.h`, `ModelPresets.cpp` | 장미·별·모자·가로등의 프로파일, 회전 간격, 선택 기능, 치수 상한 |
| 실행 모델 4개 | `assets/models/rose.dat`, `star.dat`, `hat.dat`, `lamp.dat` | 게임이 읽는 최종 메시. 저장소 루트에서 `.\output\the-little-prince\SorModeler.exe --export assets\models`로 만든다. |
| 메시 검사 프로그램 | `tools/sor_modeler/tests/SorMeshTest.cpp` · CMake 타깃 `SorMeshTest` | 회전 공식, 분할 수 입력, 면 방향, 법선, 형상 옵션, 네 모델의 치수·원점을 검사한다. |
| 메시 검사 기록 | [sormesh-test-result.txt](sormesh-test-result.txt) | 초기 인수인계 당시 Windows x64 Debug 검사 30건의 출력. 현재 검사 명령과 결과는 [자동 검사](../../test/README.md#자동-검사)에 있다. |
| 모델 미리보기 | [sor-models-preview.png](sor-models-preview.png) | 모델러 3D 미리보기(위: 20도, 아래: 75도에서 본 모습) |

모델러 EXE는 `.gitignore`가 `*.exe`를 제외하므로 저장소에 넣지 않는다. 각자 빌드한 뒤 `output/the-little-prince/SorModeler.exe`에서 실행한다.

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
- `assetFolder`는 EXE 옆 `assets/` 폴더다. 현재 작업 디렉토리와 무관하게 EXE 위치로 구한다([실행 에셋](../../../assets/README.md)). ④가 `src/platform/AssetPath.h`의 `GetAssetFolder(pathError)`로 구해 ②에게 전달한다. [에셋 경로 API](../../api/README.md#실행-에셋-경로)
- 저장은 `prince::SaveMeshFile(path, mesh, error)`다. 로더와 같은 규칙으로 먼저 검사하므로 잘못된 메시는 파일로 만들지 않는다.

## 확인 방법과 기대 결과

| 확인 | 방법 | 기대 결과 |
| --- | --- | --- |
| 로더 규칙 | `cmake --build --preset windows-debug` 후 `out\build\windows-debug\bin\MeshIoTest.exe` 실행 | 마지막 줄 `결과: 통과 21개, 실패 0개`, 종료 코드 0 |
| 최소 샘플 | `MeshIoTest`가 `mesh-triangle.dat`와 같은 내용의 임시 파일을 만들어 `LoadMeshFile`로 읽는다 | `true`, 정점 3개, 삼각형 1개 |
| 잘못된 파일 | 법선 길이를 0.5로 바꾼 파일을 읽는다 | `false`, `...:5 [VERTICES] 정점 2번: 법선 길이가 0.5이다...`, 기존 메시 유지 |
| SOR 메시 생성 | `out\build\windows-debug\bin\SorMeshTest.exe` 실행 | 32분할(11.25°)과 분할 범위를 포함해 모든 검사 통과, 종료 코드 0 |
| 모델 내보내기 | 저장소 루트에서 `.\output\the-little-prince\SorModeler.exe --export assets\models` | `내보내기 완료` 창에 네 모델의 정점·삼각형 수(아래 표와 같음) |
| 모델 읽기 | 게임에서 `assets/models/*.dat`를 `LoadMeshFile`로 읽는다 | 모두 `true`, 정점·삼각형 수가 아래 표와 같다 |

![모델 4개 미리보기](sor-models-preview.png)

## ②가 모델을 바닥에 올릴 때의 규칙

- 오른손 좌표계, 미터 단위, `Y+`가 위다([데이터 계약](../../data/README.md)).
- 원점은 모델의 바닥 접점 중심(로컬 `y = 0`, XZ 중심)이다. `ObjectInstance`의 위치에 원점을 그대로 놓으면 바닥에 선다.
- 모델 행렬은 `T * R_y * S`이고 배율 1.0이 아래 기준 크기다.
- 삼각형은 바깥에서 보아 반시계 방향이다. `glFrontFace(GL_CCW)`의 앞면과 같아 후면 제거를 켜도 된다. 법선은 길이 1이므로 조명에 그대로 쓴다.

| 파일 | 모델 ID / 역할 | 최대 반경 | 최대 높이 | 실제 반경 / 높이 | 정점 / 삼각형 | 회전 간격 | 참고 |
| --- | --- | ---: | ---: | ---: | ---: | ---: | --- |
| `rose.dat` | `Rose` / `Rose` | 0.30 m | 0.75 m | 0.205 / 0.747 m | 5402 / 7632 | 5도 | 수집 비트 1. 가는 줄기, 가시 3개, 엇갈린 잎 2장, 꽃잎 5장 |
| `star.dat` | `Star` / `Star` | 0.30 m | 0.65 m | 0.276 / 0.525 m | 172 / 340 | 36도 | 수집 비트 2. 꼭짓점 5개 별을 세운 모양(앞뒤 두께 0.13 m) |
| `hat.dat` | `Hat` / `Hat` | 0.35 m | 0.45 m | 0.342 / 0.288 m | 938 / 1368 | 10도 | 수집 비트 4. 양옆이 말린 챙, 앞뒤로 긴 크라운 |
| `lamp.dat` | `LampPost` / `LampObstacle` | 0.30 m | 1.80 m | 0.240 / 1.800 m | 200 / 252 | 60도 | 충돌 반경 0.30 m, 광원 로컬 Y 1.65 m(육각 랜턴 유리 부분 안) |

- 장미는 줄기 끝(반경 1.25 cm)이 원점에 닿는다. 꽃잎 5장과 잎이 둘레에 고르게 퍼져 있지 않아 전체 범위의 가운데는 축에서 약 9 mm 벗어나지만, 회전축과 바닥 접점 중심은 원점이다. `R_y`로 돌리면 줄기를 축으로 돈다.
- 별은 회전체를 세운 모델이라 앞(+Z)에서 보면 별 모양이다. 아래 두 꼭짓점이 바닥에 닿는다.
- `SOR_MESH 1`은 위치·법선·삼각형만 저장한다. 게임에서 장미·별·모자는 모델별 재질로, 가로등은 금속과 발광 유리로 나누어 그린다. [월드 렌더링](../../../src/world/README.md)

## 편집한 모델을 게임에서 확인하기

1. 모델러에서 프리셋을 선택하거나 **새 프로파일**을 연다. 마우스로 점을 추가·이동·삭제하거나 **점 좌표**에서 수치를 편집한다. 분할 수나 회전 간격을 바꾸면 미리보기에 반영된다. [모델러 조작법](../../../tools/sor_modeler/README.md)
2. **.dat 저장**으로 현재 메시를 저장한다. 게임에 반영할 때는 `assets/models/`에서 해당 역할의 파일명(예: `hat.dat`)을 선택한다. `--export`는 네 기본 프리셋을 일괄 생성하므로 편집본을 보관한 경로에 실행하면 같은 이름의 파일을 덮어쓴다.
3. `TheLittlePrince` 타깃을 빌드하고 게임을 다시 실행한다. `--fixture`에서 네 모델의 위치와 수정한 형상을 확인할 수 있다. [검증 절차](../../test/README.md)
