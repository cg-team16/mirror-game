# Escape Mirror

## 게임 시작

제출용 `Program.zip`을 받았다면 Windows에서 **모두 압축 풀기**를 선택한 뒤 `Bin/TheLittlePrince.exe`를 더블클릭한다. SOR 모델러는 같은 폴더의 `SorModeler.exe`로 실행한다. 게임이 사용하는 모델·텍스처·효과음은 EXE 옆 `assets/`에 들어 있다. [제출 폴더 구조](docs/workflow.md#최종-제출)

게임을 이미 빌드했다면 저장소 루트에서 다음 명령을 실행한다.

```powershell
.\output\the-little-prince\TheLittlePrince.exe
```

기본 미로는 시드 1의 6×6 정원이다. 위 명령 끝에 `--seed 42`를 붙이면 다른 배치를 재현하고, `--fixture`를 붙이면 짧은 시연용 3×3 미로를 연다. 두 옵션 중 하나만 사용할 수 있으며 시드는 0~4294967295의 십진 정수다.

시작 화면에서 **게임 시작**을 클릭하거나 Enter를 누른다. WASD 또는 방향키로 이동하고 마우스로 둘러보며 Space로 점프한다. 장미·별·모자를 모두 모은 뒤 열린 문을 통과하면 탈출한다. 결과 화면의 **다시 시작**은 같은 배치로 돌아가고, Esc는 게임을 종료한다.

## SOR 모델러 시작

모델러를 이미 빌드했다면 저장소 루트에서 다음 명령을 실행한다.

```powershell
.\output\the-little-prince\SorModeler.exe
```

모델러를 빌드하려면 **x64 Native Tools Command Prompt for VS**에서 저장소 루트로 이동해 다음 명령을 실행한다.

```bat
cmake --preset windows-release
cmake --build --preset windows-release --target SorModeler
```

모델러는 `ModelPresets.cpp`의 내장 프리셋으로 단독 실행된다. 프리셋이나 빈 프로파일에서 점을 추가·이동·삭제하고, 분할 수 또는 회전 간격을 바꿔 3D 결과를 확인한다. 예를 들어 32분할은 11.25° 간격이다. 코드 진입점은 `tools/sor_modeler/main.cpp`의 `wWinMain`이다. [모델러 사용법](tools/sor_modeler/README.md)

| 동작 | 데이터 경로 |
| --- | --- |
| 편집한 모델 저장 | **.dat 저장** 또는 Ctrl+S로 현재 메시 한 개를 선택한 위치에 쓴다. |
| 기본 모델 일괄 내보내기 | `SorModeler.exe --export <폴더>`는 내장 프리셋 네 개를 지정한 폴더에 쓴다. 상대 경로는 현재 작업 디렉터리 기준이며 폴더를 생략하면 현재 폴더에 저장한다. |
| 게임에서 모델 불러오기 | 게임 EXE 옆 `assets/models/`에서 `rose.dat`, `star.dat`, `hat.dat`, `lamp.dat`를 읽는다. |

수정한 모델을 게임에 반영하려면 저장소의 `assets/models/`에 해당 파일명으로 저장하고 `TheLittlePrince` 타깃을 다시 빌드한다. 게임 빌드가 저장소의 `assets/`를 `output/the-little-prince/assets/`로 복사한다.

## 새 Windows PC에서 빌드하고 실행

1. Windows x64에서 Git for Windows와 Visual Studio를 설치한다. Visual Studio Installer에서 **C++를 사용한 데스크톱 개발** 워크로드를 선택하고, 설치 항목에 **MSVC x64/x86 빌드 도구**, **Windows SDK**, **Windows용 C++ CMake 도구**가 포함됐는지 확인한다. 이 프로젝트는 CMake 3.25 이상과 Ninja로 빌드한다. [Git for Windows](https://gitforwindows.org/) · [Visual Studio 설치 안내](https://learn.microsoft.com/cpp/build/cmake-projects-in-visual-studio#installation)
2. 시작 메뉴에서 **x64 Native Tools Command Prompt for VS**를 연다. 다음 명령으로 릴리스가 반영된 `main` 브랜치를 받아 빌드한다. GitHub 로그인 요청이 나오면 저장소 접근 권한이 있는 계정으로 로그인한다.

   ```bat
   git clone --branch main https://github.com/cg-the-little-prince/the-little-prince.git
   cd the-little-prince
   cmake --preset windows-release
   cmake --build --preset windows-release --target TheLittlePrince
   .\output\the-little-prince\TheLittlePrince.exe
   ```

빌드가 끝나면 `output/the-little-prince/`에 실행 파일과 게임에 필요한 `assets/`가 함께 생성된다. 도구 설치와 IDE 설정은 [개발 환경](docs/environment.md)을 참고한다.

## 게임 소개

어린 왕자가 우주 속 행성의 정원 미로를 탐험하는 1인칭 OpenGL 게임이다. 달과 가로등으로 공간을 밝히고, 별이 박힌 어두운 하늘, 화성 모래 같은 바닥, 정원 벽으로 행성의 분위기를 만든다.

`SorModeler.exe`는 장미·별·모자·가로등의 2D 프로파일과 3D 메시를 미리 보고 `.dat`로 내보낼 수 있다. 공용 입력과 실행 에셋 경로는 [플랫폼 API](docs/api/README.md)를 기준으로 역할별 기능에 연결한다.

팀의 초기 역할과 설계는 [팀 개발·통합 가이드 PDF](docs/reference/escape_mirror_team_guide.pdf)에 기록돼 있다.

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
