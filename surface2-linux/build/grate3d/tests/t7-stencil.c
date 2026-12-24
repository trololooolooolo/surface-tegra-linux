/* t7-stencil: test stencila sterownika grate, kazdy piksel porownany z modelem.
 * Tryby: win (okno z konfiguracja EGL ze stencilem), fbo-ds (DEPTH24_STENCIL8), fbo-s (STENCIL_INDEX8).
 * gcc t7-stencil.c -o t7 -lEGL -lGLESv2 -lX11 -lm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <X11/Xlib.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#define W 256
#define H 256
static GLuint prog_flat, prog_kill;
static unsigned char px[W * H * 4];

static GLuint mkprog(const char *fs)
{
    static const char *vs = "attribute vec4 p; varying vec2 v; void main(){ gl_Position = vec4(p.xy, p.z, 1.0); v = p.xy*0.5+0.5; }";
    GLuint v = glCreateShader(GL_VERTEX_SHADER), f = glCreateShader(GL_FRAGMENT_SHADER), p = glCreateProgram();
    GLint ok;
    glShaderSource(v, 1, &vs, NULL); glCompileShader(v);
    glShaderSource(f, 1, &fs, NULL); glCompileShader(f);
    glAttachShader(p, v); glAttachShader(p, f); glBindAttribLocation(p, 0, "p"); glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { printf("link failed\n"); exit(1); }
    return p;
}

static void tri(GLuint prog, const float *xyz, int n, float r, float g, float b)
{
    glUseProgram(prog);
    glUniform4f(glGetUniformLocation(prog, "c"), r, g, b, 1.0f);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, xyz);
    glEnableVertexAttribArray(0);
    glDrawArrays(GL_TRIANGLES, 0, n);
}

static const float QUAD[] = { -1,-1,0, 1,-1,0, 1,1,0,  -1,-1,0, 1,1,0, -1,1,0 };
static const float QUAD_FAR[] = { -1,-1,0.5f, 1,-1,0.5f, 1,1,0.5f,  -1,-1,0.5f, 1,1,0.5f, -1,1,0.5f };
static const float T1[] = { -0.8f,-0.7f,0, 0.6f,-0.5f,0, -0.1f,0.8f,0 };
static const float T2[] = { -0.3f,-0.9f,0, 0.9f,0.1f,0, -0.5f,0.5f,0 };
static const float NEAR_L[] = { -1,-1,-0.5f, 0,-1,-0.5f, 0,1,-0.5f,  -1,-1,-0.5f, 0,1,-0.5f, -1,1,-0.5f };

static float edge(const float *a, const float *b, float x, float y) { return (b[0]-a[0])*(y-a[1]) - (b[1]-a[1])*(x-a[0]); }
/* 1 inside, 0 outside, -1 too close to an edge to call */
static int in_tri(const float *t, int px_, int py_)
{
    int res = -2;
    for (int k = 0; k < 5; k++) {
        static const float ox[] = {0, -0.9f, 0.9f, -0.9f, 0.9f}, oy[] = {0, -0.9f, -0.9f, 0.9f, 0.9f};
        float x = (px_ + 0.5f + ox[k]) / W * 2 - 1, y = (py_ + 0.5f + oy[k]) / H * 2 - 1;
        float e0 = edge(t, t+3, x, y), e1 = edge(t+3, t+6, x, y), e2 = edge(t+6, t, x, y);
        int in = (e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0);
        if (res == -2) res = in; else if (res != in) return -1;
    }
    return res;
}

typedef int (*model_fn)(int x, int y);   /* 1 = green expected, 0 = background, -1 = skip */
static int m_t1(int x, int y) { return in_tri(T1, x, y); }
static int m_not_t1(int x, int y) { int r = in_tri(T1, x, y); return r < 0 ? r : !r; }
static int m_both(int x, int y) { int a = in_tri(T1, x, y), b = in_tri(T2, x, y); return (a < 0 || b < 0) ? -1 : (a && b); }
static int m_any(int x, int y) { int a = in_tri(T1, x, y), b = in_tri(T2, x, y); return (a < 0 || b < 0) ? -1 : (a || b); }
static int m_all(int x, int y) { return 1; }
static int m_none(int x, int y) { return 0; }
static int m_right(int x, int y) { return x == W/2 || x == W/2 - 1 ? -1 : x >= W/2; }
static int m_left(int x, int y) { return x == W/2 || x == W/2 - 1 ? -1 : x < W/2; }
static int m_t1_right(int x, int y) { int a = in_tri(T1, x, y), b = m_right(x, y); return (a < 0 || b < 0) ? -1 : (a && b); }

static int fails;
static void check(const char *name, model_fn m)
{
    int bad = 0, n = 0, fx = -1, fy = -1;
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            int e = m(x, y);
            if (e < 0) continue;
            const unsigned char *p = px + (y * W + x) * 4;
            int green = p[1] > 200 && p[0] < 50, black = p[1] < 50 && p[0] < 50;
            n++;
            if (e ? !green : !black) { if (!bad) { fx = x; fy = y; } bad++; if (getenv("T7_DUMP") && bad <= 14) printf("   wrong %d,%d exp %d got %d %d %d\n", x, y, e, p[0], p[1], p[2]); }
        }
    printf("%-34s %s  (%d/%d wrong", name, bad ? "FAIL" : "PASS", bad, n);
    if (bad) { const unsigned char *p = px + (fy * W + fx) * 4; printf(", first at %d,%d = %d %d %d %d", fx, fy, p[0], p[1], p[2], p[3]); fails++; }
    printf(")\n");
}

static void begin(int stencil_clear)
{
    glDisable(GL_DEPTH_TEST); glDisable(GL_STENCIL_TEST);
    glColorMask(1, 1, 1, 1); glStencilMask(0xff); glDepthMask(1);
    glClearColor(0, 0, 0, 1); glClearStencil(stencil_clear); glClearDepthf(1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
}
static void mark(const float *t, int n, GLenum op, int ref)
{
    glColorMask(0, 0, 0, 0);
    glStencilFunc(GL_ALWAYS, ref, 0xff); glStencilOp(GL_KEEP, GL_KEEP, op);
    tri(prog_flat, t, n, 1, 0, 0);
    glColorMask(1, 1, 1, 1);
}
static void paint(GLenum func, int ref)
{
    glStencilFunc(func, ref, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    tri(prog_flat, QUAD, 6, 0, 1, 0);
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "win";
    int fbo_mode = strcmp(mode, "win") != 0;
    Display *xd = XOpenDisplay(NULL);
    EGLDisplay d = eglGetDisplay((EGLNativeDisplayType)xd);
    eglInitialize(d, NULL, NULL);
    EGLint attr[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
                      EGL_DEPTH_SIZE, fbo_mode ? 0 : 16, EGL_STENCIL_SIZE, fbo_mode ? 0 : 8, EGL_NONE };
    EGLConfig cfg; EGLint n = 0, v, ds, ss;
    eglChooseConfig(d, attr, &cfg, 1, &n);
    if (!n) { printf("no EGL config (stencil %d)\n", !fbo_mode); return 2; }
    eglGetConfigAttrib(d, cfg, EGL_NATIVE_VISUAL_ID, &v);
    eglGetConfigAttrib(d, cfg, EGL_DEPTH_SIZE, &ds); eglGetConfigAttrib(d, cfg, EGL_STENCIL_SIZE, &ss);
    XVisualInfo tmpl = { .visualid = v }; int nv; XVisualInfo *vi = XGetVisualInfo(xd, VisualIDMask, &tmpl, &nv);
    XSetWindowAttributes swa = { .colormap = XCreateColormap(xd, DefaultRootWindow(xd), vi->visual, AllocNone), .border_pixel = 0 };
    Window w = XCreateWindow(xd, DefaultRootWindow(xd), 40, 80, W, H, 0, vi->depth, InputOutput, vi->visual, CWColormap | CWBorderPixel, &swa);
    XMapWindow(xd, w); XSync(xd, 0);
    EGLSurface s = eglCreateWindowSurface(d, cfg, w, NULL);
    static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, ca);
    eglMakeCurrent(d, s, s, c);
    printf("mode %s: config depth %d stencil %d, %s\n", mode, ds, ss, glGetString(GL_RENDERER));

    if (fbo_mode) {
        GLuint tex, fbo, rb; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glGenRenderbuffers(1, &rb); glBindRenderbuffer(GL_RENDERBUFFER, rb);
        if (!strcmp(mode, "fbo-ds")) {
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8_OES, W, H);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rb);
        } else
            glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, W, H);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, rb);
        GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (st != GL_FRAMEBUFFER_COMPLETE) { printf("FBO incomplete 0x%x\n", st); return 2; }
    }
    int have_depth = strcmp(mode, "fbo-s") != 0;
    glViewport(0, 0, W, H);
    prog_flat = mkprog("precision mediump float; uniform vec4 c; varying vec2 v; void main(){ gl_FragColor = c; }");
    prog_kill = mkprog("precision mediump float; uniform vec4 c; varying vec2 v; void main(){ if (v.x < 0.5) discard; gl_FragColor = c; }");

    begin(0); mark(T1, 3, GL_REPLACE, 1); paint(GL_EQUAL, 1);            check("replace, EQUAL", m_t1);
    begin(0); mark(T1, 3, GL_REPLACE, 1); paint(GL_NOTEQUAL, 1);         check("replace, NOTEQUAL", m_not_t1);
    begin(0); mark(T1, 3, GL_INCR, 0); mark(T2, 3, GL_INCR, 0); paint(GL_EQUAL, 2);   check("incr x2, EQUAL 2 (intersection)", m_both);
    begin(0); mark(T1, 3, GL_INCR, 0); mark(T2, 3, GL_INCR, 0); paint(GL_LEQUAL, 1);  check("incr x2, 1 LEQUAL s (union)", m_any);
    begin(5); paint(GL_EQUAL, 5);                                         check("clear 5, EQUAL 5", m_all);
    begin(5); paint(GL_EQUAL, 4);                                         check("clear 5, EQUAL 4", m_none);
    begin(0xff); mark(T1, 3, GL_ZERO, 0); paint(GL_EQUAL, 0);             check("clear 255, ZERO, EQUAL 0", m_t1);
    begin(0); mark(T1, 3, GL_INVERT, 0); paint(GL_EQUAL, 0xff);           check("INVERT, EQUAL 255", m_t1);
    begin(3); mark(T1, 3, GL_DECR, 0); paint(GL_GREATER, 3);              check("clear 3, DECR, 3 GREATER s", m_t1);
    begin(0); mark(T1, 3, GL_REPLACE, 0x81); glStencilFunc(GL_EQUAL, 0x01, 0x0f); glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
              tri(prog_flat, QUAD, 6, 0, 1, 0);                           check("value mask 0x0f", m_t1);
    begin(0); glStencilMask(0x0f); mark(T1, 3, GL_REPLACE, 0xf3); glStencilMask(0xff); paint(GL_EQUAL, 0x03);
                                                                          check("write mask 0x0f", m_t1);
    /* stencil fail op: test NEVER, sfail = REPLACE */
    begin(0); glColorMask(0,0,0,0); glStencilFunc(GL_NEVER, 7, 0xff); glStencilOp(GL_REPLACE, GL_KEEP, GL_KEEP);
              tri(prog_flat, T1, 3, 1, 0, 0); glColorMask(1,1,1,1); paint(GL_EQUAL, 7);  check("NEVER + fail op REPLACE", m_t1);
    /* discard in the program: stencil must only be written where the pixel survives */
    begin(0); glColorMask(0,0,0,0); glStencilFunc(GL_ALWAYS, 1, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
              tri(prog_kill, QUAD, 6, 1, 0, 0); glColorMask(1,1,1,1); paint(GL_EQUAL, 1); check("discard + stencil write", m_right);
    begin(0); mark(T1, 3, GL_REPLACE, 1); glStencilFunc(GL_EQUAL, 1, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
              tri(prog_kill, QUAD, 6, 0, 1, 0);                           check("discard + stencil test", m_t1_right);
    if (have_depth) {
        /* depth fail op: near quad on the left half first, then far quad with zfail = REPLACE */
        begin(0); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glColorMask(0,0,0,0); glStencilFunc(GL_ALWAYS, 0, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        tri(prog_flat, NEAR_L, 6, 1, 0, 0);
        glStencilFunc(GL_ALWAYS, 9, 0xff); glStencilOp(GL_KEEP, GL_REPLACE, GL_KEEP);
        tri(prog_flat, QUAD_FAR, 6, 1, 0, 0);
        glDisable(GL_DEPTH_TEST); glColorMask(1,1,1,1); paint(GL_EQUAL, 9);   check("depth fail op REPLACE", m_left);
        begin(0); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
        glColorMask(0,0,0,0); glStencilFunc(GL_ALWAYS, 0, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        tri(prog_flat, NEAR_L, 6, 1, 0, 0);
        glStencilFunc(GL_ALWAYS, 9, 0xff); glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        tri(prog_flat, QUAD_FAR, 6, 1, 0, 0);
        glDisable(GL_DEPTH_TEST); glColorMask(1,1,1,1); paint(GL_EQUAL, 9);   check("depth pass op REPLACE", m_right);
    }
    /* stencil disabled must not be affected by leftover state */
    begin(0); mark(T1, 3, GL_REPLACE, 1); glDisable(GL_STENCIL_TEST); tri(prog_flat, QUAD, 6, 0, 1, 0);  check("stencil test off", m_all);
    printf("%s: %s\n", mode, fails ? "FAILURES" : "ALL PASS");
    return fails != 0;
}
