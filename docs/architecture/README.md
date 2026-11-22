# 아키텍처

## 스타일과 우선순위

게임은 모듈러 모놀리스다. 하나의 게임 EXE 안에서 월드, 플레이어, 게임 로직은 C++ 인터페이스와 공통 구조체를 통해 협력한다. SOR 모델러는 별도 제작 도구이고 게임과 버전이 명시된 `.dat`로 연결된다. 플랫폼 모듈은 Win32 창과 WGL 컨텍스트를 관리하고, 두 EXE가 쓸 입력 콜백과 실행 에셋 경로를 제공한다. 자세한 근거와 변경 방법은 [ADR](../adr/README.md)에 있다.

| 특성 | 확인 방법 |
| --- | --- |
| 이해 가능성 | 팀원이 Y축 회전, 삼각형과 법선, Model/View/Projection, 충돌 계산을 코드와 수식으로 설명한다. |
| 통합 가능성 | 각 모듈이 같은 미로 배열, 월드 좌표, 배치 정보, 메시 계약을 사용하고 고정 데이터로 결과를 맞춰본다. |
| 검증 가능성 | 고정 seed와 [교환용 미로](../data/examples/maze-fixture.txt)로 렌더링, 충돌, 게임 진행을 재현한다. |
| 실행 안정성 | 창 시작·종료, 입력, 예외 데이터, 배치 파일과 제출 폴더에서의 실행을 확인한다. |
| 배포 용이성 | Windows x64 Release EXE와 실행 에셋을 깨끗한 폴더에서 바로 시연한다. |

## 책임과 연결

| 모듈 | 경로 | 책임 | 공유 입력과 출력 |
| --- | --- | --- | --- |
| ① SOR 및 메시 I/O | [tools/sor_modeler](../../tools/sor_modeler/README.md), `src/shared/` | 프로파일 편집, SOR 삼각형·법선 생성, 저장과 공통 로더 | `MeshData` ↔ `.dat` |
| ② 미로 월드 | [src/world](../../src/world/README.md) | 벽·바닥·배경·광원·재질 렌더링, 모델 변환 | `MazeLayout`, `SceneView`, `MeshData` → 프레임 |
| ③ 플레이어 | [src/player](../../src/player/README.md) | 입력에 따른 이동·시선, 충돌, 카메라 | 입력·`MazeLayout`·출구 잠금 → `PlayerPose`·카메라 |
| ④ 게임 통합 | [src/game](../../src/game/README.md), [src/app](../../src/app/README.md) | 미로 생성, 객체 배치 결정, 수집·진행·탈출, 게임 루프 연결 | seed·`PlayerPose` → `MazeLayout`·`SceneView` |
| 공용 타입과 플랫폼 | [src/shared](../../src/shared/README.md), [src/platform](../../src/platform/README.md) | 좌표·메시·씬 계약, 창·WGL 관리, Win32 입력 변환, EXE 기준 경로 조회 | ①·③ 입력 콜백, ④의 에셋 경로 조회 |

1. 초기화에서 ④가 미로와 배치 정보를 만들고 `GetAssetFolder(pathError)`로 구한 경로를 ②에 전달한다. ②는 ①의 로더로 모델을 한 번씩 읽어 보관한다.
2. 창 메시지를 처리할 때 `OpenGlHost`가 등록된 콜백으로 입력을 전달한다. 매 프레임 ③이 입력, 현재 배치, 잠금 상태를 바탕으로 이동 가능한 위치와 카메라를 계산한다.
3. ④가 새 플레이어 위치로 수집과 출구 통과를 처리하고 읽기용 `SceneView`를 만든다.
4. ②가 카메라와 `SceneView`로 프레임을 그린다. 수집한 아이템은 렌더링에서 제외하고 출구의 잠금 표현을 갱신한다.

기능 모듈끼리 내부 클래스나 전역 상태를 공유하지 않는다. ④가 호출 순서를 소유하고 ②·③은 전달받은 데이터를 사용한다. `docs/`는 사람이 읽는 교환 및 참조 공간이다. 실행 파일은 `assets/`에 있는 데이터만 읽도록 설계한다.
