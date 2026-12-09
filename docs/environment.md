# 개발 환경

| 항목 | 기준 |
| --- | --- |
| 운영체제와 타깃 | Windows x64 |
| 컴파일러와 SDK | Visual Studio의 MSVC x64 및 Windows SDK |
| 언어 / 그래픽스 | C++17 / Win32 WGL과 OpenGL |
| 빌드 도구 | CMake 3.25 이상, Ninja |
| 설정 파일 | 저장소 루트의 `.vsconfig`, `CMakePresets.json` |

1. Visual Studio Installer에서 `.vsconfig`를 가져오거나 **Desktop development with C++** 워크로드를 선택한다. MSVC x64, Windows SDK, C++ CMake 도구를 설치한다.
2. Visual Studio에서 폴더를 열고 `windows-debug` 프리셋을 선택한다. VS Code를 쓴다면 **x64 Native Tools Command Prompt for VS**에서 저장소 폴더를 열고 같은 프리셋과 터미널을 사용한다.
3. **x64 Native Tools Command Prompt for VS**에서 아래 명령을 실행한다.

~~~powershell
where.exe cl
cmake --version
ninja --version
cmake --preset windows-debug
cmake --build --preset windows-debug
~~~

`cl` 확인에 실패하면 x64 개발자 명령 프롬프트와 C++ 워크로드를 확인한다. CMake 또는 Ninja가 경로에 없으면 Visual Studio의 C++ CMake 도구를 활성화하거나 해당 명령을 PATH에 추가한다.

게임은 `output/the-little-prince/TheLittlePrince.exe`에서 시작한다. 게임 빌드가 같은 폴더의 `assets/`에 모델, 텍스처, 효과음을 복사한다. 시작 화면에서 게임 시작과 조작법을 선택하고 Esc로 닫는다. 모델러는 `output/the-little-prince/SorModeler.exe`에서 열어 2D 프로파일과 3D 메시를 확인한다. `windows-release` 프리셋은 제출 전 검증에 사용한다. [협업과 제출](workflow.md)

Debug와 Release의 게임·모델러는 기본 출력 폴더를 공유한다. 두 구성을 따로 보관하려면 configure할 때 각 프리셋에 서로 다른 `-DPRINCE_GAME_OUTPUT=<절대 경로>`를 지정한다. 콘솔 검사 프로그램은 프리셋별 `out/build/<프리셋>/bin/`에 생성된다. [자동 검사 명령](test/README.md#자동-검사)

게임 에셋은 실행 파일 옆 `assets/`를 기준으로 배포한다. `GetAssetFolder(pathError)`는 현재 프로세스의 EXE 위치를 기준으로 이 폴더의 경로를 구한다. 개인 IDE 환경이나 빌드 산출물은 Git에서 제외한다. [플랫폼 API](api/README.md)

Visual Studio에서 폴더를 여는 방식은 [Microsoft CMake 프로젝트 문서](https://learn.microsoft.com/cpp/build/cmake-projects-in-visual-studio)를 참고한다.
