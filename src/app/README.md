# 게임 실행과 조작

Windows x64의 개발자 명령 프롬프트에서 CMake 프리셋을 실행하고, 저장소의 `output/the-little-prince`에 생성된 게임을 실행한다. OpenGL 그림과 MP3 재생은 실행 파일 옆 `assets/`를 사용하므로 작업 디렉터리와 무관하다.

~~~powershell
cmake --preset windows-release
cmake --build --preset windows-release
.\output\the-little-prince\TheLittlePrince.exe
~~~

인자를 생략하면 시드 1로 6×6 미로를 생성한다. `--seed`로 다른 6×6 배치를 재현할 수 있고, `--fixture`는 [팀의 3×3 검증 미로](../../docs/data/examples/maze-fixture.txt)를 선택한다.

~~~powershell
.\output\the-little-prince\TheLittlePrince.exe --seed 42
.\output\the-little-prince\TheLittlePrince.exe --fixture
~~~

시작 화면에서 버튼을 클릭하거나 Tab과 Enter로 선택한다. F1은 시작 화면과 조작법 사이를 전환한다. 게임에서는 WASD 또는 방향키로 이동하고 마우스로 시점을 바꾼다. Space로 점프하고 Esc로 종료한다. 장미·별·모자를 모아 출구를 연 뒤 경계를 통과하면 카메라가 우주로 떠오르고 결과 화면이 나타난다. **다시 시작**은 동일한 배치에서 아이템과 플레이어 상태를 초기화한다.

## 프레임과 효과음

앱은 포커스·키보드·마우스 이벤트를 받아 플레이어, 세션, 카메라 순으로 갱신한다. 월드는 원근으로 그리고, 그 위에 글자 텍스처가 있는 직교 UI를 그린다. 실제 지면 이동 0.85m마다 또는 착지할 때 `walk.mp3`를, 이륙할 때 `jump.mp3`를, 새 아이템을 모을 때 `item.mp3`를 재생한다. Media Foundation으로 세 MP3를 시작 시 PCM으로 변환하고 XAudio2의 개별 보이스를 사용한다.

게임과 모델러의 실행 파일을 다른 위치에 출력하려면 CMake 구성 시 `-DPRINCE_GAME_OUTPUT=<절대 경로>`를 지정한다. `cmake --install`은 제출용 `Bin/`과 `Source/` 구조로 두 실행 파일과 에셋을 설치한다.
