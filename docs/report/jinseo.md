# Escape Mirror 게임 통합 및 게임 로직 보고서

**김진서 · ④ 게임 통합 및 게임 로직**

이 보고서는 `feat/game-integration`의 구현을 기준으로 작성했다. [구현 기준 커밋 1218536](https://github.com/cg-the-little-prince/the-little-prince/commit/121853674e484fcc67ec25af5a9fa9463a19ee97)

## 1. 담당 범위

`src/game/`에서 미로 생성, 객체 배치, 수집과 탈출 판정을 구현했다. `src/app/`에서는 팀에서 개발한 SOR 모델, 플레이어 이동·충돌, 월드 렌더링을 한 게임 흐름으로 연결하고 메뉴, HUD, 탈출 연출, 효과음을 구성했다. `src/platform/`의 공용 창 입력과 에셋 경로를 정리하고, 게임과 모델러의 실행 경로 및 제출용 설치 구조를 맞췄다.

## 2. 아키텍처 스타일

게임은 **모듈러 모놀리스**다. 하나의 `TheLittlePrince.exe` 안에서 게임 규칙, 플레이어, 월드 렌더링, 플랫폼 모듈이 C++ 함수와 공용 데이터 타입을 통해 협력한다. `GameApp`은 모듈의 호출 순서와 화면 상태를 관리한다. `GameSession`은 미로 배치와 수집·탈출 상태를 보유한다. 게임 규칙은 `GameLogic` 정적 라이브러리로 구성해 OpenGL 창을 띄우지 않고도 통합 테스트에서 실행할 수 있다. [아키텍처 결정](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/adr/001-windows-opengl.md) · [빌드 구성](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/CMakeLists.txt)

SOR 모델러는 별도 실행 파일이다. 모델러가 생성한 `SOR_MESH 1` 형식의 `.dat`를 게임이 공용 메시 로더로 읽는다. 이 파일에는 정점 위치, 단위 법선, 삼각형 인덱스가 들어간다. 게임 안에서는 `MazeLayout`과 `SceneView`를 통해 모델의 배치와 현재 진행 상태를 전달한다. [공통 데이터 계약](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/adr/002-scene-and-mesh-contracts.md)

## 3. 주요 기술적 결정과 구현

### 3.1 미로와 객체 배치

기본 게임은 시드 기반 무작위 깊이 우선 탐색(DFS)으로 6×6 미로를 생성한다. 한 셀의 변은 3 m다. 너비 우선 탐색(BFS)으로 출구에서 각 셀까지의 최단 통로 수를 계산하고, 가장 먼 셀에 시작점을 둔다. 같은 시드로 배치를 재현할 수 있으며, `--fixture`는 팀 공용 3×3 검증 미로를 사용한다. [미로 생성 코드](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/src/game/MazeGenerator.cpp)

아이템을 놓을 때는 시작점·출구·가로등 셀을 후보에서 제외한다. 남은 셀에서 세 곳을 고를 때 아이템끼리 및 시작점·출구에서 각각 통로 6개 이상의 이격을 우선한다. 이 조건에 미달하는 배치끼리는 확보할 수 있는 최소 거리가 가장 큰 쪽을 우선한다. 같은 이격 기준을 충족하는 배치 사이에서는 가능한 여섯 수집 순서의 최단 경로를 비교해, 최단 수집·탈출 경로가 가장 긴 배치를 선택한다.

### 3.2 공용 좌표와 진행 판정

`MazeLayout`은 벽 배열, 시작·출구, 객체 배치를 담는다. 렌더러와 플레이어 이동 모듈은 이 배치를 공통으로 사용한다. 수집품과 가로등의 모델 원점은 바닥 접점에 대응하며, 가로등의 모델·조명·충돌 계산이 참조하는 배치 좌표도 일치시켰다. [좌표와 배치 규격](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/data/README.md)

`GameSession`은 장미·별·모자의 수집 여부를 비트로 기록한다. 충돌 보정 후의 발이 아이템과 같은 셀에 있고 두 위치의 XZ 거리가 0.45 m 이내이면 해당 아이템을 한 번 수집한다. 세 비트가 모두 설정되면 문을 개방한다. 이후 이전 발 위치에서 현재 발 위치로 향하는 선분이 문 폭 안에서 출구 경계를 안쪽에서 바깥쪽으로 지나면 탈출을 확정한다. [세션 및 출구 판정](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/src/game/GameSession.cpp)

### 3.3 프레임과 화면, 효과음

```mermaid
sequenceDiagram
    participant A as GameApp
    participant P as PlayerMotion
    participant S as GameSession
    participant W as WorldRenderer
    participant U as GameUi
    A->>P: 입력, 미로 배치, 출구 상태
    P-->>A: 충돌 보정 후 플레이어 자세
    A->>S: 이전과 현재 발 위치
    S-->>A: 수집과 출구 상태
    A->>W: SceneView와 카메라 행렬
    A->>U: 화면 상태와 출구 안내
```

시작 화면, 조작법, 플레이 HUD, 탈출 비행, 결과 화면을 연결했다. 3D 월드를 원근 투영으로 그린 뒤 2D 화면을 직교 투영으로 합성한다. 탈출 시 플레이어 카메라 모듈을 호출해 3초간 비행 연출을 재생한다. 재시작하면 같은 미로에서 플레이어 위치와 수집·탈출 상태를 초기화한다. 통합 과정에서 행성 하늘과 출구 문 조명 효과도 보강했다. [게임 프레임 구현](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/src/app/main.cpp) · [월드 연출 변경](https://github.com/cg-the-little-prince/the-little-prince/commit/2d40668)

효과음은 프레임 전후의 플레이어 자세와 수집 상태를 비교해 재생한다. 지면에서 충돌 보정 후 실제로 약 0.85 m를 이동할 때마다 발소리를 내며, 착지에도 같은 음원을 쓴다. 이륙과 신규 수집에는 각각 별도 효과음을 재생한다. 시작 시 Media Foundation으로 MP3를 PCM으로 변환하고, XAudio2의 음원별 보이스로 재생한다. [오디오 구현](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/src/app/GameAudio.cpp)

### 3.4 공용 입력과 실행 데이터

`OpenGlHost`는 Win32 창과 WGL 컨텍스트의 수명을 관리하고, `Win32Input`은 창 메시지를 게임과 모델러가 사용할 콜백으로 전달한다. 게임의 카메라에는 Raw Input의 상대 마우스 이동량을 사용한다. `GetAssetFolder()`는 현재 EXE의 위치를 기준으로 게임의 `assets/`를 찾는다. CMake는 두 실행 파일을 `output/the-little-prince/`에 생성하고, 게임 빌드 시 게임이 읽을 모델·텍스처·효과음을 EXE 옆에 복사한다. 제출용 설치 경로는 `Bin/`이다. [플랫폼 결정](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/adr/003-platform-input-and-assets.md) · [빌드·실행과 데이터 경로](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/README.md)

## 4. 문제 해결 및 검증

아이템이 시작점이나 다른 아이템과 가까운 곳에 몰리는 문제를 해결하기 위해 배치 평가에 통로 거리와 최단 수집 경로 길이를 반영했다. 통로 중앙에 놓였던 가로등은 셀 중심에서 옆 벽 쪽으로 0.95 m 옮겨 이동 공간을 확보했다. 아래 표는 기본 시드 1의 수정 전후 결과다. [핫픽스 검증 기록](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/hotfix/item-placement-audio.md)

| 측정 항목 | 수정 전 | 수정 후 |
| --- | ---: | ---: |
| 가장 가까운 두 아이템 사이의 통로 수 | 1 | 9 |
| 최단 수집·탈출에 필요한 서로 다른 셀 수 | 20 | 34 |
| 최단 수집·탈출 경로의 통로 수(왕복 포함) | 20 | 48 |

Windows x64 Debug에서 자동 테스트 118건이 통과했다. 그중 게임 통합 테스트 18건은 66개 시드의 미로·배치, 가로등이 있는 통로의 양방향 이동, 수집량에 따른 문 잠금, 열린 문 통과와 재시작을 검사한다. 별도의 실행 검증에서는 게임 시작, 모델러 단독 실행과 `.dat` 내보내기, 제출용 `Bin/` 설치를 확인했다. [통합 테스트 코드](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/src/game/tests/GameIntegrationTest.cpp) · [실행 및 설치 검증 기준](https://github.com/cg-the-little-prince/the-little-prince/blob/121853674e484fcc67ec25af5a9fa9463a19ee97/docs/test/README.md)

AI 협업은 SOR 모델러 출력 경로와 실행 문서를 수정하고 검증하는 데 활용했다. 모델러를 에셋이 없는 폴더에서 실행해 단독 실행을 확인했고, 내보낸 프리셋 네 개를 기존 게임용 `.dat`와 바이트 단위로 비교했다.
