#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <gl/GL.h>

#include "shared/MeshData.h"
#include "platform/OpenGlHost.h"

namespace {

void DrawFrame(int width, int height)
{
    // 초기 화면은 프로파일 작업 영역의 X/Y축만 그린다.
    const double aspect = static_cast<double>(width) / height;
    glClearColor(0.06f, 0.09f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-aspect, aspect, -1.0, 1.0, -1.0, 1.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();

    glColor3f(0.60f, 0.77f, 0.88f);
    glBegin(GL_LINES);
    glVertex2d(-aspect, 0.0);
    glVertex2d(aspect, 0.0);
    glVertex2f(0.0f, -1.0f);
    glVertex2f(0.0f, 1.0f);
    glEnd();
}

}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    return prince::RunOpenGlWindow(L"SOR Modeler | OpenGL check", DrawFrame);
}
