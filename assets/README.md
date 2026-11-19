# 실행 에셋

| 위치 | 내용 |
| --- | --- |
| `models/` | 모델러가 내보내고 ①·②가 검증한 `rose.dat`, `star.dat`, `hat.dat`, `lamp.dat` |
| `textures/` | ②가 개발하는 바닥·벽 등의 텍스처. 첫 규격은 24-bit 비압축 BMP다. |

빌드하면 `bin/assets/`로 복사된다. 런타임에서 에셋 경로를 구현할 때는 현재 작업 디렉토리와 무관하게 EXE 위치를 기준으로 찾는다. 교환용 샘플은 [docs/data](../docs/data/README.md), 이미지·PDF 자료는 [docs/reference](../docs/reference/README.md)에 둔다. 모델과 텍스처는 각 역할 구현에서 추가한다.
