# 실행 에셋

| 위치 | 내용 |
| --- | --- |
| `models/` | ① 모델러에서 내보내고 ② 월드가 읽는 `rose.dat`, `star.dat`, `hat.dat`, `lamp.dat` |
| `textures/` | ②가 사용하는 `floor.bmp`, `wall.bmp`, `sky.bmp`. 24-bit 비압축 BMP 형식이며, `sky.bmp`는 2:1 비율의 등각사각형 밤하늘 이미지다. |

빌드하면 `bin/assets/`에, 제출용 설치를 하면 `Bin/assets/`에 배치된다. 실행할 때 ④는 `GetAssetFolder(pathError)`로 현재 EXE 옆 `assets/`의 경로를 구해 ②에게 전달한다. 경로를 구하는 방식과 모델 로드 호출은 [API](../docs/api/README.md)를 따른다. 교환용 샘플은 [docs/data](../docs/data/README.md), 이미지·PDF 자료는 [docs/reference](../docs/reference/README.md)에 둔다. 모델과 텍스처는 각 역할 구현에서 추가한다.
