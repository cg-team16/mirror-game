# Win32/OpenGL 플랫폼

| 헤더 | 책임 |
| --- | --- |
| `OpenGlHost.h` | Win32 창, WGL 컨텍스트, 프레임 콜백과 종료를 관리한다. `OpenGlInputCallbacks`로 ① 모델러와 ③ 플레이어에서 쓸 키·마우스 입력을 전달한다. |
| `AssetPath.h` | 현재 EXE 옆 `assets/` 폴더 경로를 구한다. ④가 호출하고 ②에게 결과를 전달한다. |

`Win32Input`은 `OpenGlHost` 내부에서 창 메시지, 마우스 캡처와 Raw Input을 처리한다. 각 역할이 사용할 인자, 좌표와 오류 처리 방식은 [C++ 인터페이스 계약](../../docs/api/README.md)에 있다.
