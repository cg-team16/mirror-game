cmake_minimum_required(VERSION 3.25)

# 컴파일 단계의 디버그 정보를 객체 파일에 넣어 공유 PDB 의존성을 줄인다.
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "$<$<CONFIG:Debug,RelWithDebInfo>:Embedded>")
project(TheLittlePrince LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC)
    message(FATAL_ERROR "Build with MSVC on Windows using a Windows preset.")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Use the x64 Native Tools Command Prompt for Visual Studio.")
endif()

# CRT를 실행파일에 정적으로 연결해 제출 PC의 추가 설치를 줄인다.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/W4;/utf-8;/permissive->")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# 공용 플랫폼 타깃에 EXE 기준 에셋 경로를 포함해 두 실행 파일에서 사용한다.
add_library(OpenGlHost STATIC
    src/platform/OpenGlHost.cpp
    src/platform/AssetPath.cpp
    src/platform/Win32Input.cpp
)
target_compile_features(OpenGlHost PUBLIC cxx_std_17)
target_include_directories(OpenGlHost PUBLIC src)
target_link_libraries(OpenGlHost PRIVATE opengl32 gdi32 user32)

# ① SOR_MESH v1 저장·로더. 게임과 모델러가 같은 규칙으로 .dat를 읽고 쓴다.
add_library(MeshIo STATIC src/shared/MeshIo.cpp)
target_compile_features(MeshIo PUBLIC cxx_std_17)
target_include_directories(MeshIo PUBLIC src)


# ① 프로파일을 Y축으로 회전해 메시를 만드는 계산 부분. 화면 코드와 분리해 따로 검사한다.
add_library(SorMesh STATIC tools/sor_modeler/SorMesh.cpp tools/sor_modeler/ModelPresets.cpp)
target_include_directories(SorMesh PUBLIC tools/sor_modeler)
target_link_libraries(SorMesh PUBLIC MeshIo)

# 모델러는 공용 창에 편집 상태와 그리기를 연결한다. 파일 저장 대화상자는 Windows 공용 대화상자를 쓴다.
enable_language(RC)
add_executable(SorModeler WIN32
    tools/sor_modeler/main.cpp
    tools/sor_modeler/ModelerControls.cpp
    tools/sor_modeler/ModelerDialogs.cpp
    tools/sor_modeler/ModelerDialogs.rc
    tools/sor_modeler/ModelerView.cpp
    tools/sor_modeler/ProfileEditor.cpp
    tools/sor_modeler/ProfileViewport.cpp
)
target_link_libraries(SorModeler PRIVATE OpenGlHost MeshIo SorMesh comdlg32 comctl32)

# ① 메시 입출력 검사용 콘솔 프로그램이다. 제출용 install 대상에는 넣지 않는다.
add_executable(MeshIoTest tools/sor_modeler/tests/MeshIoTest.cpp)
target_link_libraries(MeshIoTest PRIVATE MeshIo)
add_executable(SorMeshTest tools/sor_modeler/tests/SorMeshTest.cpp)
target_link_libraries(SorMeshTest PRIVATE SorMesh)

# ③ 입력에 따른 이동·충돌과 카메라 행렬 계산. 화면 코드와 분리해 고정 미로로 따로 검사한다.
add_library(PlayerMotion STATIC src/player/PlayerMotion.cpp src/player/PlayerCamera.cpp)
target_compile_features(PlayerMotion PUBLIC cxx_std_17)
target_include_directories(PlayerMotion PUBLIC src)
# ③ 이동·충돌 검사용 콘솔 프로그램이다. 제출용 install 대상에는 넣지 않는다.
add_executable(PlayerMotionTest src/player/tests/PlayerMotionTest.cpp)
target_link_libraries(PlayerMotionTest PRIVATE PlayerMotion)

# ④ 미로 생성과 수집·탈출 판정을 창이나 그래픽 API에 의존하지 않는 라이브러리로 묶는다.
add_library(GameLogic STATIC src/game/MazeGenerator.cpp src/game/GameSession.cpp)
target_compile_features(GameLogic PUBLIC cxx_std_17)
target_include_directories(GameLogic PUBLIC src)

# ④ 공용 이동과 미로·수집·탈출 상태의 결합을 검사하는 콘솔 프로그램이다.
add_executable(GameIntegrationTest src/game/tests/GameIntegrationTest.cpp)
target_link_libraries(GameIntegrationTest PRIVATE GameLogic PlayerMotion)

# 게임 진입점은 공용 호스트, 플레이어, 게임 로직, 월드 렌더링을 연결한다.
add_executable(TheLittlePrince WIN32
    src/app/main.cpp
    src/app/GameUi.cpp
    src/app/GameAudio.cpp
    src/world/WorldRenderer.cpp
    src/world/WorldDetails.cpp
    src/world/WorldSky.cpp
)
target_link_libraries(TheLittlePrince PRIVATE OpenGlHost MeshIo PlayerMotion GameLogic
    shell32 gdi32 mfplat mfreadwrite mfuuid ole32 xaudio2
)

# CG_Prac01의 빌드·링크 단계를 CMake로 재현하고 게임의 공개 실행 경로를 고정한다.
# 설치 검증은 이 설정에 관계없이 과제에서 요구한 Bin/Source 구조를 사용한다.
set(PRINCE_GAME_OUTPUT "${CMAKE_SOURCE_DIR}/output/the-little-prince" CACHE PATH
    "Escape Mirror executable and assets directory")
set_target_properties(TheLittlePrince PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${PRINCE_GAME_OUTPUT}")

# 자산만 exe 옆에 복사한다. docs 경로는 런타임에서 쓰지 않는다.
add_custom_target(StageAssets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets" "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/assets"
    VERBATIM
)
add_dependencies(SorModeler StageAssets)

add_custom_target(StageGameAssets
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${PRINCE_GAME_OUTPUT}/assets"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets" "${PRINCE_GAME_OUTPUT}/assets"
    VERBATIM
)
add_dependencies(TheLittlePrince StageGameAssets)

# 제출 폴더에는 실행 파일, 런타임 데이터, 원본 C++ 코드만 모은다.
install(TARGETS TheLittlePrince SorModeler RUNTIME DESTINATION Bin)
install(DIRECTORY assets/ DESTINATION Bin/assets
    FILES_MATCHING PATTERN "*.dat" PATTERN "*.bmp" PATTERN "*.mp3"
)
install(DIRECTORY src tools DESTINATION Source
    FILES_MATCHING PATTERN "*.cpp" PATTERN "*.h"
)
install(FILES tools/sor_modeler/ModelerDialogs.rc DESTINATION Source/tools/sor_modeler)
