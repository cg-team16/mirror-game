# 협업과 제출

## 클론에서 PR까지

권한을 받은 GitHub 계정으로 저장소를 클론한다. 각 팀원은 루트 README에서 자기 기능 브랜치와 작업 경계를 확인한 뒤 아래 순서로 시작한다.

~~~powershell
git switch develop
git pull --ff-only origin develop
git switch feat/sor-modeler
git merge develop
~~~

예시의 기능 브랜치 이름을 자기 담당 브랜치로 바꾼다. 작업 시작마다 `develop`에서 pull하며, 다른 브랜치로 전환하기 전에 진행 중인 작업을 기능 브랜치에 정리한다.

| 브랜치 | 작업과 반영 |
| --- | --- |
| `feat/sor-modeler`, `feat/maze-world`, `feat/player-camera`, `feat/game-integration` | 각 담당자는 자기 브랜치에 기능 단위로 커밋·push하고 `develop` 대상 PR을 연다. |
| `feat/share-func` | ④가 `src/platform/`의 공용 입력 콜백과 EXE 기준 에셋 경로를 기능별로 커밋하고 `develop` 대상 PR을 연다. |
| `docs`, `test` | 팀장 `spicyholy`가 문서와 통합 테스트 정리를 관리한다. 공용 플랫폼의 API·ADR·인수인계 문서는 `docs`에 정리한다. 팀원은 자기 기능 PR에서 관련 규격, 검증 결과와 문서 변경을 공유한다. |
| `develop` | 개발 통합 브랜치다. 기능·문서·테스트는 검증한 PR로 반영한다. 팀원은 직접 push하지 않는다. |
| `main` | 최종 확정 브랜치다. 팀장만 완료된 `develop`을 대상으로 릴리스 PR을 만든다. 팀원은 직접 push하지 않는다. |

처음 한 번은 모든 브랜치에 같은 초기 커밋을 둔다. 현재 조직의 비공개 저장소에서는 GitHub Team으로 전환해야 서버 측 브랜치 보호 규칙을 강제할 수 있다. 현재는 위 협업 규칙을 따른다. [GitHub 브랜치 보호 문서](https://docs.github.com/repositories/configuring-branches-and-merges-in-your-repository/managing-protected-branches/about-protected-branches).

커밋 메시지는 `type(scope): imperative summary` 형식으로 한 기능이나 한 수정만 설명한다.

- `feat(sor): generate indexed mesh from profile`
- `fix(player): block movement through closed exit`
- `docs(adr): record wall collision contract`
- `test(integration): verify three items unlock exit`
- `chore(build): configure Windows release preset`

PR 본문에는 기능과 역할, 규격 변화, 실행한 빌드와 확인 절차, 다음 담당자에게 필요한 내용을 적는다. 공통 계약을 바꾸면 영향을 받는 담당자와 먼저 맞추고 ADR과 샘플을 함께 갱신한다.

## 최종 제출

```text
Program.zip
├── Source/
│   ├── src/                게임 원본 소스 (.cpp, .h)
│   └── tools/sor_modeler/  모델러 원본 소스 (.cpp, .h, 대화상자 .rc)
└── Bin/
    ├── TheLittlePrince.exe
    ├── SorModeler.exe
    └── assets/
        ├── models/         rose.dat, star.dat, hat.dat, lamp.dat
        ├── textures/       floor.bmp, wall.bmp, sky.bmp
        └── sound/          walk.mp3, jump.mp3, item.mp3
```

팀장이 [E2E 확인표](test/README.md)를 완료하고 새 폴더에 Release를 설치한다. 기본 설정에서는 Debug와 Release가 같은 EXE 경로를 사용하므로 제출 직전에 Release로 다시 빌드한다. 아래 명령은 MSVC x64 환경이 설정된 PowerShell에서 실행한다.

~~~powershell
cmake --preset windows-release
cmake --build --preset windows-release --clean-first
cmake --install out/build/windows-release --prefix dist/Program
Compress-Archive -Path dist/Program/Source,dist/Program/Bin -DestinationPath Program.zip
~~~

| 제출물 | 구성과 확인 |
| --- | --- |
| `Program.zip` | 새 폴더에 압축을 풀고 `Bin/TheLittlePrince.exe`를 더블클릭해 시작 화면에서 게임에 진입한다. `Bin/SorModeler.exe`도 열어 기본 장미 프리셋이 표시되는지 확인한다. |
| `Report.pdf` | 표지와 목차를 제외하고 10쪽 이내로 작성한다. 팀원별 구현, AI 활용 및 문제 해결 요약, 검증 결과를 적는다. |

제출 전에 `Bin/assets/models/`에 시연에 사용하는 SOR 메시가 모두 있는지 확인한다. `out/`, `build/`, IDE 캐시와 Debug 산출물은 압축에 포함하지 않는다.

과제 안내 28쪽 기준 제출은 **2026년 12월 9일(수) 자정**, 시연은 **12월 10일(목) 수업 시간**이다. 마감 표기의 정확한 시각은 e-Class 제출란에서 확인한다. 시연은 SOR 생성·저장, 미로와 이동·충돌, SOR 연계, 핵심 원리와 질의응답 순서로 준비한다.
