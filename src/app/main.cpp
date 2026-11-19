#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <gl/GL.h>

#include "shared/SceneTypes.h"
#include "platform/OpenGlHost.h"

namespace {

void DrawFrame(int width, int height)
{
    // 초기 환경 점검용 삼각형이다. 역할별 구현을 연결할 때 교체한다.
    const double aspect = static_cast<double>(width) / height;
    glClearColor(0.06f, 0.07f, 0.16f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-aspect, aspect, -1.0, 1.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glColor3f(0.97f, 0.81f, 0.49f);
    glBegin(GL_TRIANGLES);
    glVertex2f(-0.50f, -0.40f);
    glVertex2f(0.50f, -0.40f);
    glVertex2f(0.00f, 0.50f);
    glEnd();
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    return prince::RunOpenGlWindow(L"The Little Prince | OpenGL check", DrawFrame);
}
