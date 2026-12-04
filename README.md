# Escape Mirror

어린 왕자가 우주 속 행성의 정원 미로를 탐험하는 1인칭 OpenGL 게임이다. 6×6 정원에서 장미, 별, 모자를 모으면 출구가 열리고, 문을 통과하면 카메라가 우주로 떠오른다. 달빛과 가로등 불빛으로 길을 찾고, 낮은 중력에서 점프할 수 있다.

시작 화면에서 **게임 시작** 또는 **조작법**을 선택한다. WASD로 이동하고 마우스로 시점을 바꾸며, Space로 점프하고 Esc로 종료한다. `SorModeler.exe`에서는 장미·별·모자·가로등의 2D 프로파일을 편집하고 3D 메시를 `.dat`로 내보낼 수 있다.

[팀 개발·통합 가이드 PDF](docs/reference/escape_mirror_team_guide.pdf)에 팀원이 시작할 때 필요한 규칙과 자료를 모았다.

## 시작하기

Windows x64에서 Visual Studio의 **Desktop development with C++** 워크로드를 설치한다. 저장소를 클론한 뒤 **x64 Native Tools Command Prompt for VS**에서 실행한다.

~~~powershell
git clone https://github.com/cg-the-little-prince/the-little-prince.git
cd the-little-prince
git switch feat/game-integration
git pull --ff-only origin feat/game-integration
cmake --preset windows-debug
cmake --build --preset windows-debug
~~~

게임은 `output/the-little-prince/TheLittlePrince.exe`로 실행한다. 모델러는 `out/build/windows-debug/bin/SorModeler.exe`에 생성된다. 기본 게임은 시드 1로 미로를 생성한다. 다른 시드나 팀의 고정 미로를 실행하는 방법은 [게임 진입점](src/app/README.md)을 참고한다. 모델러 사용법은 [SOR 모델러](tools/sor_modeler/README.md)에, 설치와 오류 대응은 [개발 환경](docs/environment.md)에 있다.

## 역할과 브랜치

| 역할 | 작업 브랜치 | 작업 디렉토리 | 담당 결과물 |
| --- | --- | --- | --- |
| ① SOR 모델러 | `feat/sor-modeler` | [tools/sor_modeler/](tools/sor_modeler/README.md) · 공용 `.dat` 로더는 [src/shared/](src/shared/README.md) | 모델러 EXE, SOR 모델 4개, 공통 `.dat` 로더 |
| ② 미로 월드 | `feat/maze-world` | [src/world/](src/world/README.md) | 벽·바닥·하늘 렌더링, 조명·재질·텍스처, SOR 객체 배치 렌더링 |
| ③ 플레이어 및 카메라 | `feat/player-camera` | [src/player/](src/player/README.md) | 1인칭 카메라·원근 투영, 키보드/마우스 조작, 벽과 가로등 충돌 |
| ④ 통합 및 게임 로직 · `spicyholy` | `feat/game-integration` | [src/game/](src/game/README.md) · 앱 통합은 [src/app/](src/app/README.md) | 미로 생성, 아이템·장애물 역할 부여, 시작·진행·탈출, 최종 게임 EXE |

④가 맡는 공용 입력과 EXE 기준 에셋 경로는 `feat/share-func`의 [src/platform/](src/platform/README.md)에서 관리한다. 작업 시작마다 `develop`을 pull하고 최신 변경을 자기 기능 브랜치에 반영한다. 팀원은 자기 기능 브랜치로 push하고 `develop` 대상으로 PR을 연다. `docs`와 `test`는 팀장이 관리한다. `main`에는 팀장 `spicyholy`가 검증한 완성 상태를 `develop`에서 PR로 반영한다. 커밋은 기능 단위로 나누고 `feat(maze): generate a seeded layout`처럼 작성한다. 자세한 절차는 [협업과 제출](docs/workflow.md)에 있다.

## 문서

| 항목 | 확인할 내용 |
| --- | --- |
| [PRD](docs/prd/README.md) | 게임 흐름, 역할별 완료 기준, 시각 방향 |
| [아키텍처](docs/architecture/README.md) · [ADR](docs/adr/README.md) | 책임·의존성, 아키텍처 결정과 변경 절차 |
| [데이터 계약](docs/data/README.md) · [API](docs/api/README.md) | SOR `.dat`, 미로 배열, 좌표계·크기, 컴포넌트 계약 |
| [인수인계](docs/handoff/README.md) · [레퍼런스](docs/reference/README.md) | 역할별 전달물, 참고 자료와 교환 데이터의 위치 |
| [E2E 검증](docs/test/README.md) · [협업과 제출](docs/workflow.md) | 설치부터 배포까지 확인할 순서 |

실행 데이터는 `assets/`에 둔다. 팀 교환용 샘플과 기준은 `docs/data/`, 과제 설명과 시각 레퍼런스의 목록은 `docs/reference/`에 둔다.
