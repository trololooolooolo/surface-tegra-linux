/* t8-fragcoord: gl_FragCoord.xy w oknie (WxH z argumentow) i w FBO, kazdy piksel porownany z modelem.
 * gcc t8-fragcoord.c -o t8 -lEGL -lGLESv2 -lX11 */
#include <stdio.h>
#include <stdlib.h>
#include <X11/Xlib.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>

static int check(const char *name, int W, int H)
{
    unsigned char *px = malloc(W * H * 4);
    int bad = 0, maxe = 0, fx = -1, fy = -1;
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            const unsigned char *p = px + (y * W + x) * 4;
            int er = (int)((x + 0.5f) / 1024.0f * 255.0f + 0.5f), eg = (int)((y + 0.5f) / 1024.0f * 255.0f + 0.5f);
            int eb = ((x & 15) < 8) ? 255 : 0;       /* step(8, mod(x,16)) inverted: tests single-pixel accuracy */
            int e = abs(p[0] - er) > abs(p[1] - eg) ? abs(p[0] - er) : abs(p[1] - eg);
            if (e > maxe) maxe = e;
            if (e > 2 || abs(p[2] - eb) > 2) { if (!bad) { fx = x; fy = y; } bad++; }
        }
    printf("%-22s %dx%d  %s  bad %d maxerr %d", name, W, H, bad ? "FAIL" : "PASS", bad, maxe);
    if (bad) { const unsigned char *p = px + (fy * W + fx) * 4; printf("  first %d,%d = %d %d %d", fx, fy, p[0], p[1], p[2]);
               p = px + ((H - 1) * W + W - 1) * 4; printf("  last px = %d %d %d", p[0], p[1], p[2]); }
    printf("\n"); free(px);
    return bad != 0;
}

int main(int argc, char **argv)
{
    int W = argc > 2 ? atoi(argv[1]) : 300, H = argc > 2 ? atoi(argv[2]) : 200, fails = 0;
    Display *xd = XOpenDisplay(NULL);
    EGLDisplay d = eglGetDisplay((EGLNativeDisplayType)xd);
    eglInitialize(d, NULL, NULL);
    static const EGLint attr[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n, v;
    eglChooseConfig(d, attr, &cfg, 1, &n);
    eglGetConfigAttrib(d, cfg, EGL_NATIVE_VISUAL_ID, &v);
    XVisualInfo tmpl = { .visualid = v }; int nv; XVisualInfo *vi = XGetVisualInfo(xd, VisualIDMask, &tmpl, &nv);
    XSetWindowAttributes swa = { .colormap = XCreateColormap(xd, DefaultRootWindow(xd), vi->visual, AllocNone), .border_pixel = 0 };
    Window w = XCreateWindow(xd, DefaultRootWindow(xd), 40, 80, W, H, 0, vi->depth, InputOutput, vi->visual, CWColormap | CWBorderPixel, &swa);
    XMapWindow(xd, w); XSync(xd, 0);
    EGLSurface s = eglCreateWindowSurface(d, cfg, w, NULL);
    static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    eglMakeCurrent(d, s, s, eglCreateContext(d, cfg, EGL_NO_CONTEXT, ca));

    const char *vs = "attribute vec4 p; void main(){ gl_Position = p; }";
    const char *fs = "precision highp float; void main(){ float m = gl_FragCoord.x - 0.5 - 16.0 * floor((gl_FragCoord.x - 0.5) / 16.0);"
                     " gl_FragColor = vec4(gl_FragCoord.x / 1024.0, gl_FragCoord.y / 1024.0, m < 7.5 ? 1.0 : 0.0, 1.0); }";
    GLuint vsh = glCreateShader(GL_VERTEX_SHADER), fsh = glCreateShader(GL_FRAGMENT_SHADER), pr = glCreateProgram();
    glShaderSource(vsh, 1, &vs, NULL); glCompileShader(vsh); glShaderSource(fsh, 1, &fs, NULL); glCompileShader(fsh);
    glAttachShader(pr, vsh); glAttachShader(pr, fsh); glBindAttribLocation(pr, 0, "p"); glLinkProgram(pr); glUseProgram(pr);
    static const float q[] = { -1,-1, 1,-1, -1,1, 1,1 };
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, q); glEnableVertexAttribArray(0);

    glViewport(0, 0, W, H); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    fails += check("window", W, H);

    static const int sz[][2] = { {256, 256}, {300, 200}, {640, 400}, {1000, 700} };
    for (int i = 0; i < 4; i++) {
        GLuint tex, fbo; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sz[i][0], sz[i][1], 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glViewport(0, 0, sz[i][0], sz[i][1]); glClear(GL_COLOR_BUFFER_BIT);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        fails += check("fbo", sz[i][0], sz[i][1]);
    }
    /* viewport smaller than the target and offset: gl_FragCoord stays in target pixels */
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, W, H); glClear(GL_COLOR_BUFFER_BIT); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glEnable(GL_SCISSOR_TEST); glScissor(37, 21, 100, 90); glViewport(37, 21, 100, 90); glDrawArrays(GL_TRIANGLE_STRIP, 0, 4); glDisable(GL_SCISSOR_TEST);
    fails += check("window, sub-viewport", W, H);
    printf("%s\n", fails ? "FAILURES" : "ALL PASS");
    return fails;
}
