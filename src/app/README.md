# 게임 진입점

`TheLittlePrince.exe`의 진입점이 있다. 초기 코드는 OpenGL 환경을 확인하는 삼각형을 그린다. 통합 시 ④가 `GetAssetFolder(pathError)`로 EXE 옆 에셋 경로를 한 번 조회해 ② 월드에 전달한다. 창의 키·마우스 콜백을 등록해 ③ 플레이어의 프레임 입력을 만들고, [아키텍처의 호출 순서](../../docs/architecture/README.md)로 게임 상태를 연결한다.
