# C++ 인터페이스 계약

게임과 모델러는 아래 인터페이스를 통해 [공용 타입](../../src/shared/README.md)과 [데이터 계약](../data/README.md)을 공유한다.

| 계약 | 제공 → 사용 | 입력 | 출력·실패 |
| --- | --- | --- | --- |
| Win32 입력 전달 | ④ 플랫폼 → ①·③ | `OpenGlInputCallbacks`에 필요한 콜백 등록 | 키 상태 변화, 버튼·좌표, 마우스 이동량과 포커스 상실 |
| 실행 에셋 경로 | ④ 플랫폼 → ④ 앱 → ② | 현재 프로세스의 EXE 위치 | EXE 옆 `assets/` 경로와 조회 결과 |
| SOR 메시 생성 | ① 모델러 | 2D 프로파일, 분할 수 또는 정수 각도 간격, 형상 옵션 | 위치·단위 법선·삼각형 인덱스 |
| 메시 저장·로드 | ① → ② | `.dat` 경로, 저장 시 `MeshData` | 위치·법선·삼각형 메시 또는 오류의 경로·행·구역·이유 |
| 미로 생성 | ④ → ②·③ | `GenerateMazeLayout(std::uint32_t seed)` | 6×6 배치를 담은 `std::optional<MazeLayout>`. 도달할 수 없는 셀이 있거나 수집품 후보가 세 칸 미만이면 빈 값이다. `MakeFixtureMazeLayout()`은 고정 3×3 `MazeLayout`을 반환한다. |
| 월드 렌더링 | ② ← ①·③·④ | `WorldRenderer::Draw(scene, camera, width, height)` | 한 프레임을 그린다. `LoadModels`는 창을 열기 전에, `LoadTextures`는 첫 WGL 프레임에서 호출하며 실패 시 파일과 원인을 앱에 전달한다. |
| 플레이어 이동·카메라 | ③ → ④ | `StepPlayer(previous, input, dt, layout, exitUnlocked)` | 충돌 보정 후 `PlayerPose`를 반환한다. `MakeCameraMatrices(pose, width, height)`로 View/Projection을 구한다. |
| 게임 진행 | ④ → ②·③ | `GameSession::Advance(previousFeet, currentFeet)` | 수집 또는 탈출 상태가 바뀌면 `true`를 반환한다. `MakeSceneView(pose)`가 레이아웃 참조·자세·수집 마스크·출구 개방 여부를 묶고, 앱은 `HasEscaped()`로 탈출을 확인한다. |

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
| `tools/sor_modeler/SorMesh.h` | `IsValidSorSegmentCount(segments)` · `BuildSorMeshBySegments(profile, segments, mesh, error, options)` | 편집기는 3~360의 정수 분할 수를 사용한다. 각도 간격은 `360° / segments`이며 32분할은 11.25°다. 생성 실패 시 기존 메시를 보존한다. |
| `tools/sor_modeler/SorMesh.h` | `ValidateSorOptions(options, error)` | 별 단면과 둘레 물결의 설정을 검사한다. 별 단면과 물결은 각각 단독으로 사용하며, 별의 분할 수와 꼭짓점 수 관계는 메시 생성 시 검사한다. |
| `tools/sor_modeler/SorMesh.h` | `BuildSorMesh(profile, stepDegrees, mesh, error, options)` | 미터 단위 `(반경, 높이)` 점을 Y축으로 회전한다. 성공하면 `mesh`를 갱신한다. 실패하면 `mesh`를 보존하고 `error`에 이유를 쓴다. `SorOptions`로 별 단면, 둘레 방향 변형, 세우기를 지정할 수 있다. |
| `tools/sor_modeler/SorMesh.h` | `MeasureMesh(mesh)` | `MeshExtent`에 최저·최고 Y, XZ 최대 반경과 XZ 범위의 중심을 반환한다. |
| `tools/sor_modeler/ModelPresets.h` | `GetModelPresets()` | 장미·별·모자·가로등의 프로파일, 파일명, 회전 간격, 치수 상한을 순서대로 제공한다. |
| `tools/sor_modeler/ModelerView.h` | `DrawModelerView(width, height, top, bottom, state)` | 위·아래 조작 영역의 높이를 제외하고 2D 프로파일과 3D 메시를 그린다. `ProfileEditor`가 미리보기의 `meshVersion`을 관리한다. |
| `shared/MeshIo.h` | `SaveMeshFile(path, mesh, error)` | 검증한 메시를 `SOR_MESH 1`로 저장한다. 실패 시 `MeshIoError`에 원인을 넣고 `false`를 반환한다. |
| `shared/MeshIo.h` | `LoadMeshFile(path, mesh, error)` | `.dat`를 읽는다. 성공 시 메시를 갱신하며 실패 시 기존 메시를 보존한다. |
| `shared/MeshIo.h` | `ValidateMeshData(mesh, error)` · `FormatMeshIoError(error)` | 파일을 열기 전에 메시를 검증하고, 오류의 경로·줄 번호·구역·사유를 한 줄로 만든다. |

별 단면에서는 꼭짓점 수(3~180)의 두 배가 분할 수다. 편집기에서 꼭짓점 수를 바꾸면 분할 수와 간격도 함께 바뀐다. 기본 프리셋의 치수와 내보내기 명령은 [SOR 인수인계](../handoff/sor-modeler/README.md)에 있다.
