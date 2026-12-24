/* t10-indexed: long indexed and non-indexed draws.  A GxG grid of quads covers a 256x256 window, every
 * pixel must be drawn; after each case the kernel log is checked for GPU memory faults (idxsrd).
 * gcc t10-indexed.c -o t10 -lEGL -lGLESv2 -lX11 ; needs passwordless sudo for dmesg */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#define W 256
#define H 256

static int faults(void)
{
    char b[32] = "0"; FILE *f = popen("sudo dmesg -c | grep -c 'idxsrd\\|cdma_timeout'", "r");
    if (f) { fgets(b, sizeof b, f); pclose(f); }
    return atoi(b);
}

/* part: 0 whole grid, 1 only the second half of the indices (first half drawn by a separate short draw) */
static int run(const char *name, int G, int mode, int part)
{
    int nq = G * G, nv = nq * 4, ni = nq * 6, bad = 0;
    float *v = malloc(nv * 2 * sizeof(float)), *va = malloc(ni * 2 * sizeof(float));
    unsigned short *ix = malloc(ni * sizeof(unsigned short));
    for (int q = 0; q < nq; q++) {
        int cx = q % G, cy = q / G;
        float x0 = -1 + 2.0f * cx / G, x1 = -1 + 2.0f * (cx + 1) / G, y0 = -1 + 2.0f * cy / G, y1 = -1 + 2.0f * (cy + 1) / G;
        float c[8] = { x0, y0, x1, y0, x0, y1, x1, y1 };
        static const int o[6] = { 0, 1, 2, 2, 1, 3 };
        memcpy(v + q * 8, c, sizeof c);
        for (int k = 0; k < 6; k++) { ix[q * 6 + k] = q * 4 + o[k]; va[(q * 6 + k) * 2] = c[o[k] * 2]; va[(q * 6 + k) * 2 + 1] = c[o[k] * 2 + 1]; }
    }
    GLuint vb = 0, ib = 0;
    glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT);
    int first = part ? (ni / 2 / 6) * 6 : 0;
    if (mode == 2) {                 /* glDrawArrays, client arrays */
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, va);
        if (part) glDrawArrays(GL_TRIANGLES, 0, first);
        glDrawArrays(GL_TRIANGLES, first, ni - first);
    } else {
        glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, nv * 2 * sizeof(float), v, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, 0);
        if (mode == 0) {             /* element buffer object */
            glGenBuffers(1, &ib); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ib);
            glBufferData(GL_ELEMENT_ARRAY_BUFFER, ni * sizeof(unsigned short), ix, GL_STATIC_DRAW);
            if (part) glDrawElements(GL_TRIANGLES, first, GL_UNSIGNED_SHORT, 0);
            glDrawElements(GL_TRIANGLES, ni - first, GL_UNSIGNED_SHORT, (void *)(first * sizeof(unsigned short)));
        } else {                     /* indices in client memory */
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
            if (part) glDrawElements(GL_TRIANGLES, first, GL_UNSIGNED_SHORT, ix);
            glDrawElements(GL_TRIANGLES, ni - first, GL_UNSIGNED_SHORT, ix + first);
        }
    }
    unsigned char *px = malloc(W * H * 4);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int i = 0; i < W * H; i++) bad += px[i * 4 + 1] < 200;
    int f = faults();
    printf("%-34s G=%3d indices=%6d  %s  undrawn px %d  faults %d\n", name, G, ni, bad || f ? "FAIL" : "PASS", bad, f);
    glBindBuffer(GL_ARRAY_BUFFER, 0); glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    if (vb) glDeleteBuffers(1, &vb); if (ib) glDeleteBuffers(1, &ib);
    free(v); free(va); free(ix); free(px);
    return bad || f;
}

int main(void)
{
    Display *xd = XOpenDisplay(NULL);
    EGLDisplay d = eglGetDisplay((EGLNativeDisplayType)xd);
    eglInitialize(d, NULL, NULL);
    static const EGLint attr[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
    EGLConfig cfg; EGLint n, vid;
    eglChooseConfig(d, attr, &cfg, 1, &n);
    eglGetConfigAttrib(d, cfg, EGL_NATIVE_VISUAL_ID, &vid);
    XVisualInfo tmpl = { .visualid = vid }; int nv; XVisualInfo *vi = XGetVisualInfo(xd, VisualIDMask, &tmpl, &nv);
    XSetWindowAttributes swa = { .colormap = XCreateColormap(xd, DefaultRootWindow(xd), vi->visual, AllocNone), .border_pixel = 0 };
    Window w = XCreateWindow(xd, DefaultRootWindow(xd), 40, 80, W, H, 0, vi->depth, InputOutput, vi->visual, CWColormap | CWBorderPixel, &swa);
    XMapWindow(xd, w); XSync(xd, 0);
    EGLSurface s = eglCreateWindowSurface(d, cfg, w, NULL);
    static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    eglMakeCurrent(d, s, s, eglCreateContext(d, cfg, EGL_NO_CONTEXT, ca));
    const char *vs = "attribute vec4 p; void main(){ gl_Position = p; }";
    const char *fs = "precision mediump float; void main(){ gl_FragColor = vec4(0.0, 1.0, 0.0, 1.0); }";
    GLuint vsh = glCreateShader(GL_VERTEX_SHADER), fsh = glCreateShader(GL_FRAGMENT_SHADER), pr = glCreateProgram();
    glShaderSource(vsh, 1, &vs, NULL); glCompileShader(vsh); glShaderSource(fsh, 1, &fs, NULL); glCompileShader(fsh);
    glAttachShader(pr, vsh); glAttachShader(pr, fsh); glBindAttribLocation(pr, 0, "p"); glLinkProgram(pr); glUseProgram(pr);
    glEnableVertexAttribArray(0); glViewport(0, 0, W, H);
    faults();
    static const int gs[] = { 8, 26, 27, 37, 64, 100 };
    static const char *mn[] = { "elements, buffer object", "elements, client indices", "arrays" };
    int fails = 0;
    for (int m = 0; m < 3; m++)
        for (int part = 0; part < 2; part++)
            for (unsigned i = 0; i < sizeof gs / sizeof gs[0]; i++) {
                char name[64]; snprintf(name, sizeof name, "%s%s", mn[m], part ? ", from the middle" : "");
                fails += run(name, gs[i], m, part);
            }
    printf("%s\n", fails ? "FAILURES" : "ALL PASS");
    return fails;
}
