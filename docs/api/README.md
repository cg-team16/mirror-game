# C++ 인터페이스 계약

[공용 타입](../../src/shared/README.md)과 [데이터 계약](../data/README.md)을 기준으로 맞춘다. 다음 표는 각 역할이 개발할 호출과 책임이다.

| 계약 | 제공 → 사용 | 입력 | 출력·실패 |
| --- | --- | --- | --- |
| Win32 입력 전달 | ④ 플랫폼 → ①·③ | `OpenGlInputCallbacks`에 필요한 콜백 등록 | 키 상태 변화, 버튼·좌표, 마우스 이동량과 포커스 상실 |
| 실행 에셋 경로 | ④ 플랫폼 → ④ 앱 → ② | 현재 프로세스의 EXE 위치 | EXE 옆 `assets/` 경로와 조회 결과 |
| SOR 메시 생성 | ① 모델러 | 2D 프로파일, 회전 간격과 선택 기능 | 위치·단위 법선·삼각형 인덱스 |
| 메시 저장·로드 | ① → ② | `.dat` 경로, 저장 시 `MeshData` | 위치·법선·삼각형 메시 또는 오류의 경로·행·구역·이유 |
| 미로 생성 | ④ → ②·③ | seed, 행·열 | `MazeLayout`. 벽 양면, 배치 및 출구의 도달성을 먼저 확인한다. |
| 월드 렌더링 | ② ← ①·③·④ | `SceneView`, 카메라, 초기화 때 한 번씩 로드한 메시 | 한 프레임. 모델 매핑 오류를 초기화 단계에서 ④에게 전달한다. |
| 플레이어 이동 | ③ → ④ | 프레임 입력·시간, `MazeLayout`, 이전 pose, 출구 잠금 | 갱신한 `PlayerPose`와 View/Projection. 충돌 시 이동을 제한한다. |
| 게임 진행 | ④ → ②·③ | 갱신한 pose와 배치 | 수집 마스크, 출구 잠금, 탈출 여부. ②에 읽기용 `SceneView`를 전달한다. |

`MazeLayout`은 라운드 동안 ④가 소유한다. `SceneView`에 들어간 레이아웃 참조는 해당 프레임밖에 저장하지 않는다. 월드·플레이어가 배치 원본을 변경하지 않는다. 경로, 크기, 좌표 부호, 역할 식별자를 바꾸는 PR에는 영향받는 모듈, 갱신된 예시, 검증 결과를 함께 올린다.

## 창과 입력

`platform/OpenGlHost.h`의 `RunOpenGlWindow(title, drawFrame, callbacks)`가 Win32 창과 WGL 컨텍스트를 관리한다. `drawFrame(int width, int height)`에 창 내부의 너비와 높이를 픽셀로 넘긴다. `OpenGlInputCallbacks`에는 필요한 함수만 등록한다. 창의 스레드가 입력 메시지를 처리한 뒤 프레임을 그리며, 기존 두 인자 호출은 그리기만 등록한다. 일반 Esc 키와 창 닫기는 호스트에서 처리한다.

| 콜백 | 인자 | 전달 규칙 |
| --- | --- | --- |
| `onKey` | `int key, bool pressed` | Win32 가상 키 코드, `true`는 누름, `false`는 뗌. 키 자동 반복을 걸러낸다. |
| `onMouseButton` | `MouseButton button, bool pressed, int x, int y` | `Left`·`Middle`·`Right` 버튼의 누름·뗌과 현재 커서 좌표 |
| `onCursorMove` | `int x, int y` | 창 내부의 왼쪽 위가 `(0, 0)`이다. 오른쪽·아래쪽이 양수이며, 드래그 중 창 밖 좌표도 부호를 유지한다. |
| `onMouseDelta` | `int dx, int dy` | 포커스가 있는 창에 직전 입력 이후의 이동량을 전달한다. 오른쪽·아래쪽이 양수다. 상대 장치에서는 Raw Input 단위, 절대 장치에서는 화면 픽셀 차이를 사용한다. |
| `onFocusLost` | 인자 없음 | 키보드 포커스가 다른 곳으로 옮겨갈 때 호출한다. 앱은 이동 키·누적 이동량·드래그 상태를 초기화한다. |

마우스 버튼을 누른 동안 호스트는 창에 드래그 입력을 모은다. 마지막 버튼을 놓으면 캡처를 풀고, 캡처를 먼저 잃으면 눌려 있던 버튼의 뗌을 마지막 좌표에서 전달한다. `onMouseDelta`를 지정한 경우에만 Raw Input에 등록한다. 등록에 실패하면 오류를 표시하고 `RunOpenGlWindow`가 `1`을 반환한다.

①은 커서 좌표를 2D 프로파일 영역의 좌표로 변환하고 버튼의 누름·뗌을 점 추가·이동·삭제에 연결한다. ④는 게임 창에서 받은 키 상태와 마우스 이동량을 ③에게 전달한다. ③은 프레임 사이에 들어온 이동량을 합산해 시점에 한 번 적용하고, 키 상태와 프레임 시간으로 이동을 계산한다.

## 실행 에셋 경로

`platform/AssetPath.h`의 `GetAssetFolder(std::error_code& error)`는 현재 EXE의 디렉터리에 `assets`를 붙인 `std::filesystem::path`를 반환한다. 성공하면 `error`를 비우고, EXE 경로 조회에 실패하면 빈 경로와 Windows 오류를 반환한다. 실제 파일의 존재와 내용은 파일을 여는 호출에서 확인한다.

④가 게임 초기화에서 아래처럼 경로를 한 번 얻고 성공한 경로를 ②에게 전달한다.

~~~cpp
#include "platform/AssetPath.h"

std::error_code pathError;
const auto assetFolder = prince::GetAssetFolder(pathError);
// pathError가 있으면 ④가 오류를 표시한다. 성공한 경로를 ② 월드 초기화에 전달한다.
~~~

②는 `assetFolder / "models" / "rose.dat"`처럼 대상 파일을 지정해 메시를 로드한다. 빌드 및 제출 폴더 구조는 [실행 에셋](../../assets/README.md)을 따른다.

## SOR 생성과 메시 입출력

게임이 읽는 파일 규격은 [SOR_MESH 1](../data/mesh-format.md)이다. ①이 모델러에서 메시를 생성·저장하고, ②는 초기화에서 모델별로 읽어 이후 프레임에서 사용한다.

| 헤더 | 함수 | 계약 |
| --- | --- | --- |
| `tools/sor_modeler/SorMesh.h` | `IsValidSorStep(stepDegrees)` | 간격이 360의 양의 정수 약수이고 120도 이하이면 `true`를 반환한다. |
| `tools/sor_modeler/SorMesh.h` | `BuildSorMesh(profile, stepDegrees, mesh, error, options)` | 미터 단위 `(반경, 높이)` 점을 Y축으로 회전한다. 성공하면 `mesh`를 갱신한다. 실패하면 `mesh`를 보존하고 `error`에 이유를 쓴다. `SorOptions`로 별 단면, 둘레 방향 변형, 세우기를 지정할 수 있다. |
| `tools/sor_modeler/SorMesh.h` | `MeasureMesh(mesh)` | `MeshExtent`에 최저·최고 Y, XZ 최대 반경과 XZ 범위의 중심을 반환한다. |
| `tools/sor_modeler/ModelPresets.h` | `GetModelPresets()` | 장미·별·모자·가로등의 프로파일, 파일명, 회전 간격, 치수 상한을 순서대로 제공한다. |
| `tools/sor_modeler/ModelerView.h` | `DrawModelerView(width, height, state)` | `ModelerViewState`의 프로파일과 메시로 2D·3D 화면을 그린다. 메시를 다시 생성한 경우 호출자가 `meshVersion`을 올린다. |
| `shared/MeshIo.h` | `SaveMeshFile(path, mesh, error)` | 검증한 메시를 `SOR_MESH 1`로 저장한다. 실패 시 `MeshIoError`에 원인을 넣고 `false`를 반환한다. |
| `shared/MeshIo.h` | `LoadMeshFile(path, mesh, error)` | `.dat`를 읽는다. 성공 시 메시를 갱신하며 실패 시 기존 메시를 보존한다. |
| `shared/MeshIo.h` | `ValidateMeshData(mesh, error)` · `FormatMeshIoError(error)` | 파일을 열기 전에 메시를 검증하고, 오류의 경로·줄 번호·구역·사유를 한 줄로 만든다. |

별 단면을 사용할 때는 간격을 `180 / starPoints`에 맞춘다. 네 프리셋의 정확한 치수와 내보내기 명령은 [SOR 인수인계](../handoff/sor-modeler/README.md)를 따른다.
