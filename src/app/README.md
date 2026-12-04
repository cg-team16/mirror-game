# 게임 진입점

`TheLittlePrince.exe`의 진입점은 EXE 옆 `assets/`에서 모델을 읽고 OpenGL 컨텍스트가 생긴 첫 프레임에 텍스처를 올린다. 매 프레임 공용 입력으로 플레이어를 이동한 뒤 수집과 탈출을 판정하고, 같은 미로·카메라·진행 상태를 월드에 전달한다. [호출 순서](../../docs/architecture/README.md)

인자를 생략하면 시드 1로 5×5 미로를 생성한다. `--seed`에 0부터 4294967295까지의 정수를 주면 같은 빌드에서 같은 5×5 미로와 객체 배치를 재현한다. `--fixture`는 [팀의 3×3 고정 미로](../../docs/data/examples/maze-fixture.txt)를 선택한다.

~~~powershell
.\out\build\windows-debug\bin\TheLittlePrince.exe --seed 42
.\out\build\windows-debug\bin\TheLittlePrince.exe --fixture
~~~

WASD와 마우스로 이동하고 시점을 바꾼다. 아이템을 모두 모아 문을 통과하면 창 제목에 탈출 성공이 표시되고 이동이 멈춘다. Esc로 창을 닫고 다시 실행하면 입구에서 새로 시작한다.
