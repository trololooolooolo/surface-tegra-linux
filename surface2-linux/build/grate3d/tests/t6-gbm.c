/* t6-gbm: whether the driver gives a GLES2 context on the GBM platform (like the WebKit process)
 * and whether FBO + glReadPixels and dmabuf export work without a window.
 * gcc t6-gbm.c -o t6 -lEGL -lGLESv2 -lgbm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <gbm.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

int main(int argc, char **argv)
{
    const char *node = argc > 1 ? argv[1] : "/dev/dri/renderD128";
    int fd = open(node, O_RDWR | O_CLOEXEC);
    if (fd < 0) { perror(node); return 1; }
    struct gbm_device *gbm = gbm_create_device(fd);
    if (!gbm) { printf("gbm_create_device failed\n"); return 1; }
    printf("gbm backend: %s\n", gbm_device_get_backend_name(gbm));
    EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, NULL);
    EGLint ma, mi;
    if (!eglInitialize(d, &ma, &mi)) { printf("eglInitialize failed 0x%x\n", eglGetError()); return 1; }
    const char *ext = eglQueryString(d, EGL_EXTENSIONS);
    printf("EGL %d.%d\nEGL ext: %s\n", ma, mi, ext);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint n = 0; EGLConfig cfg = NULL;
    static const EGLint win[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE };
    static const EGLint pb[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE };
    static const EGLint any[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, 0, EGL_NONE };
    eglGetConfigs(d, NULL, 0, &n); printf("configs total: %d\n", n);
    eglChooseConfig(d, win, &cfg, 1, &n); printf("window rgba8888 configs: %d\n", n);
    eglChooseConfig(d, pb, &cfg, 1, &n); printf("pbuffer rgba8888 configs: %d\n", n);
    eglChooseConfig(d, any, &cfg, 1, &n); printf("any es2 configs: %d\n", n);
    static const EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    EGLContext c = eglCreateContext(d, n ? cfg : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca);
    if (c == EGL_NO_CONTEXT) {
        printf("context with config failed 0x%x, trying no-config\n", eglGetError());
        c = eglCreateContext(d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca);
    }
    if (c == EGL_NO_CONTEXT) { printf("eglCreateContext failed 0x%x\n", eglGetError()); return 1; }
    if (!eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, c)) { printf("surfaceless makeCurrent failed 0x%x\n", eglGetError()); return 1; }
    printf("GL_RENDERER: %s\nGL_VERSION: %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
    printf("GL ext: %s\n", glGetString(GL_EXTENSIONS));

    GLuint tex, fbo; glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    printf("fbo status 0x%x\n", glCheckFramebufferStatus(GL_FRAMEBUFFER));
    glViewport(0, 0, 256, 256); glClearColor(0.2f, 0.4f, 0.6f, 1.0f); glClear(GL_COLOR_BUFFER_BIT);
    unsigned char px[4] = {0}; glReadPixels(100, 100, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    printf("readback %d %d %d %d (expect 51 102 153 255), glerr 0x%x\n", px[0], px[1], px[2], px[3], glGetError());

    if (strstr(ext, "EGL_MESA_image_dma_buf_export") && strstr(ext, "EGL_KHR_gl_texture_2D_image")) {
        EGLImage img = eglCreateImage(d, c, EGL_GL_TEXTURE_2D, (EGLClientBuffer)(unsigned long)tex, NULL);
        int fourcc = 0, planes = 0, dfd = -1; EGLint stride = 0, off = 0;
        PFNEGLEXPORTDMABUFIMAGEQUERYMESAPROC q = (void *)eglGetProcAddress("eglExportDMABUFImageQueryMESA");
        PFNEGLEXPORTDMABUFIMAGEMESAPROC e = (void *)eglGetProcAddress("eglExportDMABUFImageMESA");
        if (img && q && e && q(d, img, &fourcc, &planes, NULL) && e(d, img, &dfd, &stride, &off))
            printf("dmabuf export OK: fourcc %.4s planes %d fd %d stride %d\n", (char *)&fourcc, planes, dfd, stride);
        else printf("dmabuf export FAILED (img %p, egl 0x%x)\n", (void *)img, eglGetError());
    } else printf("no dmabuf export extensions\n");

    struct gbm_bo *bo = gbm_bo_create(gbm, 256, 256, GBM_FORMAT_ARGB8888, GBM_BO_USE_RENDERING);
    printf("gbm_bo_create ARGB8888 rendering: %s\n", bo ? "OK" : "FAILED");
    if (bo) { int f = gbm_bo_get_fd(bo); printf("gbm bo fd %d stride %u\n", f, gbm_bo_get_stride(bo)); }
    return 0;
}
