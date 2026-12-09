# E2E 검증

## 자동 검사

[개발 환경](../environment.md)의 x64 개발자 명령 프롬프트에서 저장소 루트를 기준으로 실행한다. 기본 빌드가 게임·모델러와 아래 네 콘솔 검사 프로그램을 만든다.

```bat
cmake --preset windows-release
cmake --build --preset windows-release
.\out\build\windows-release\bin\MeshIoTest.exe
.\out\build\windows-release\bin\SorMeshTest.exe
.\out\build\windows-release\bin\PlayerMotionTest.exe
.\out\build\windows-release\bin\GameIntegrationTest.exe
```

코드 리비전 `cb2c7af`에서 확인한 결과는 다음과 같다.

| 프로그램 | 확인 범위 | Windows x64 Release 통과 건수 |
| --- | --- | ---: |
| `MeshIoTest` | 메시 파일 검증, 잘못된 입력 처리, 저장·재로드 | 21 |
| `SorMeshTest` | 분할 수·각도, 법선·면 방향, 형상 옵션과 프리셋 치수 | 35 |
| `PlayerMotionTest` | 입력, 이동·점프·충돌, 카메라 | 44 |
| `GameIntegrationTest` | 고정·생성 미로 배치, 수집·출구 통과, 재시작 | 18 |

각 프로그램은 실패 0건이면 종료 코드 0을 반환한다. Debug로 확인하려면 명령의 프리셋 이름과 경로를 모두 `windows-debug`로 바꾼다.

## 수동 실행 검증

Release를 빌드한 뒤 아래 순서로 게임과 모델러를 확인한다.

| 순서 | 확인할 동작 | 통과 기준 |
| --- | --- | --- |
| 1 · 깨끗한 클론 | 검증할 브랜치를 받아 Debug·Release configure/build | `output/the-little-prince/`의 `TheLittlePrince.exe`와 `SorModeler.exe`가 열렸다 닫힌다. |
| 시작 화면 | 처음 창이 열린 직후 Enter, 게임 시작과 조작법 클릭, 창 크기 변경 | 초기 텍스처가 준비되고 선택한 화면으로 전환된다. 버튼 표시 위치에서 클릭할 수 있다. |
| 공용 입력 | 키를 눌렀다 놓고, 모델러에서 커서를 창 밖으로 드래그하고, 게임에서 이동 키를 누른 채 Alt+Tab으로 전환한다. | 누름·뗌이 반영되고 캡처가 풀린다. 창으로 돌아왔을 때 이전 키와 마우스 상태가 이어지지 않는다. |
| 에셋 경로 | 설치한 EXE를 그 EXE와 다른 작업 폴더에서 실행한다. | `GetAssetFolder(pathError)`가 EXE 옆 `assets/`를 가리키고 공용 로더가 모델 네 개를 읽는다. |
| 2 · 모델 저장/로드 | 모델러에서 모자 프리셋의 점을 옮기고 32분할(11.25°)로 설정한다. **.dat 저장**으로 빌드된 게임 옆 `assets/models/hat.dat`에 저장한 뒤 게임을 `--fixture`로 다시 연다. | 미리보기와 게임에 수정한 모자가 보인다. 확인 후 `cmake --build --preset windows-release --target StageGameAssets`로 빌드 폴더의 모델을 원본으로 복원한다. |
| 3 · 미로와 조명 | `TheLittlePrince.exe --fixture`로 내장 3×3 미로를 실행해 [공유 예시](../data/examples/maze-fixture.txt)와 대조한다. `--seed 42`로 6×6 생성 미로를 재현한다. | 고정 미로 배치가 예시와 일치하고, 생성 미로에서는 출구에서 통로 거리가 가장 먼 칸에 시작한다. 가로등 헤드에서 빛이 퍼지고 하늘에 별과 행성이 보인다. |
| 4 · 이동과 충돌 | 벽·가로등·잠긴 출구에 접근하고 Space로 제자리 점프 | 바닥과 충돌체의 위치가 화면과 일치한다. 제자리에서 상승하고 착지하며, 보정된 지면 이동과 점프에 동작 효과음이 재생된다. |
| 5 · 게임 진행 | 0~2개에서 문에 접근하고 마지막 아이템을 모은 뒤 탈출 | 문이 흑백으로 닫혀 있을 때 안내가 표시된다. 수집음은 아이템별로 한 번 나고, 세 개를 모으면 문 뒤에서 빛이 들어온다. 경계를 통과하면 카메라가 상승하고 탈출 결과가 표시된다. |
| 6 · 배포 | 제출 ZIP을 저장소 밖에 풀고 `Bin`의 EXE를 열어 2~5를 재현 | IDE나 개발 경로 없이 실행되고 모델이 모두 나타난다. |

통합 테스트 기록은 `test` 브랜치에서 날짜, 커밋, seed, 실행 환경, 재현 명령, 기대값 및 실제 결과를 남긴다. 실패는 해당 역할과 재현 데이터를 함께 적는다.
