# 실행 에셋

| 위치 | 내용 |
| --- | --- |
| `models/` | ① 모델러에서 내보내고 ② 월드가 읽는 `rose.dat`, `star.dat`, `hat.dat`, `lamp.dat` |
| `textures/` | ②가 사용하는 `floor.bmp`, `wall.bmp`, `sky.bmp`. 24-bit 비압축 BMP 형식이며, `sky.bmp`는 2:1 비율의 등각사각형 밤하늘 이미지다. |
| `sound/` | `walk.mp3`는 보행·착지, `jump.mp3`는 이륙, `item.mp3`는 신규 수집 때 재생한다. |

`TheLittlePrince` 타깃을 빌드하면 `StageGameAssets`가 이 폴더를 게임 EXE 옆에 복사한다. 기본 위치는 `output/the-little-prince/assets/`이며, 제출용 설치에서는 모델·텍스처·효과음이 `Bin/assets/`에 들어간다. 게임은 `GetAssetFolder(pathError)`로 실행 파일을 기준으로 이 경로를 찾는다. [에셋 경로 API](../docs/api/README.md#실행-에셋-경로)

팀 교환용 샘플은 [데이터 계약](../docs/data/README.md)에, 이미지·PDF 자료는 [레퍼런스](../docs/reference/README.md)에 있다.
