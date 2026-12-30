/*
 * eglt — standalone GLES 2.0 smoke test + blit benchmark for the grate (Tegra 4) Mesa on Android.
 *
 * The EGL/GLES libraries are dlopen()ed by path, so the system EGL loader (libEGL.so,
 * ro.hardware.egl) is not involved at all.
 *
 *   eglt [-m surfaceless|pbuffer] [-e libEGL.so] [-g libGLESv2.so] [-n frames] [-c card] [-D] [-k] [-q]
 *     -m  surfaceless: eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA), no surface
 *                      (EGL_KHR_surfaceless_context)                         [default]
 *         pbuffer:     eglGetDisplay(EGL_DEFAULT_DISPLAY) (= Android platform in this build)
 *                      + 16x16 pbuffer made current
 *     -e  EGL library   (env EGLT_EGL,  default /vendor/lib/egl/libEGL_grate.so)
 *     -g  GLES2 library (env EGLT_GLES, default /vendor/lib/egl/libGLESv2_grate.so)
 *     -n  number of frames per timing (default 200)
 *     -c  DRM node for the dumb buffers of the dma-buf tests (default /dev/dri/card1; never
 *         becomes master while another process - the composer - holds it)
 *     -D  skip the dma-buf (EGLImage ABGR8888/XBGR8888/ARGB8888) tests
 *     -t  skip the texture/geometry test matrix (tex_tests.h)
 *     -T  only the scene and the texture/geometry matrix (no benchmarks, no dma-buf timings);
 *         EGLT_TEX_ONLY=full,sub,race,small,mip,atlas,copy,geo,pitch picks groups,
 *         EGLT_VERBOSE=1 prints every case
 *     -k  keep LIBGL_ALWAYS_SOFTWARE / GBM_ALWAYS_SOFTWARE / MESA_ANDROID_NO_KMS_SWRAST
 *         (by default they are removed: the Surface 2 init.rc exports them for llvmpipe)
 *     -q  do not print the extension strings
 *
 * Exit codes: 0 ok, 1 EGL/GL failure, 2 bad arguments, 3 rendered pixels differ from the
 * CPU reference (benchmark still runs).
 */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <sched.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#ifndef EGL_PLATFORM_SURFACELESS_MESA
#define EGL_PLATFORM_SURFACELESS_MESA 0x31DD
#endif

/* ---- EGL entry points ---- */
static __eglMustCastToProperFunctionPointerType (*p_eglGetProcAddress)(const char *);
static EGLDisplay (*p_eglGetDisplay)(EGLNativeDisplayType);
static EGLBoolean (*p_eglInitialize)(EGLDisplay, EGLint *, EGLint *);
static EGLBoolean (*p_eglTerminate)(EGLDisplay);
static const char *(*p_eglQueryString)(EGLDisplay, EGLint);
static EGLBoolean (*p_eglGetConfigs)(EGLDisplay, EGLConfig *, EGLint, EGLint *);
static EGLBoolean (*p_eglChooseConfig)(EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
static EGLBoolean (*p_eglGetConfigAttrib)(EGLDisplay, EGLConfig, EGLint, EGLint *);
static EGLBoolean (*p_eglBindAPI)(EGLenum);
static EGLContext (*p_eglCreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint *);
static EGLBoolean (*p_eglDestroyContext)(EGLDisplay, EGLContext);
static EGLSurface (*p_eglCreatePbufferSurface)(EGLDisplay, EGLConfig, const EGLint *);
static EGLBoolean (*p_eglDestroySurface)(EGLDisplay, EGLSurface);
static EGLBoolean (*p_eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext);
static EGLint (*p_eglGetError)(void);
static PFNEGLGETPLATFORMDISPLAYEXTPROC p_eglGetPlatformDisplayEXT;
static PFNEGLCREATEIMAGEKHRPROC p_eglCreateImageKHR;
static PFNEGLDESTROYIMAGEKHRPROC p_eglDestroyImageKHR;

/* ---- GLES 2.0 entry points ---- */
#define GL_FUNCS(X) \
   X(const GLubyte *, glGetString, (GLenum)) \
   X(GLenum, glGetError, (void)) \
   X(void, glGetIntegerv, (GLenum, GLint *)) \
   X(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
   X(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
   X(void, glClear, (GLbitfield)) \
   X(void, glEnable, (GLenum)) \
   X(void, glDisable, (GLenum)) \
   X(void, glBlendFunc, (GLenum, GLenum)) \
   X(void, glFinish, (void)) \
   X(void, glFlush, (void)) \
   X(void, glPixelStorei, (GLenum, GLint)) \
   X(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
   X(void, glGenTextures, (GLsizei, GLuint *)) \
   X(void, glDeleteTextures, (GLsizei, const GLuint *)) \
   X(void, glBindTexture, (GLenum, GLuint)) \
   X(void, glActiveTexture, (GLenum)) \
   X(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
   X(void, glTexParameteri, (GLenum, GLenum, GLint)) \
   X(void, glGenFramebuffers, (GLsizei, GLuint *)) \
   X(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
   X(void, glBindFramebuffer, (GLenum, GLuint)) \
   X(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
   X(GLenum, glCheckFramebufferStatus, (GLenum)) \
   X(GLuint, glCreateShader, (GLenum)) \
   X(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
   X(void, glCompileShader, (GLuint)) \
   X(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
   X(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
   X(void, glDeleteShader, (GLuint)) \
   X(GLuint, glCreateProgram, (void)) \
   X(void, glAttachShader, (GLuint, GLuint)) \
   X(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *)) \
   X(void, glLinkProgram, (GLuint)) \
   X(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
   X(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
   X(void, glUseProgram, (GLuint)) \
   X(void, glDeleteProgram, (GLuint)) \
   X(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
   X(void, glUniform1i, (GLint, GLint)) \
   X(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
   X(void, glEnableVertexAttribArray, (GLuint)) \
   X(void, glDisableVertexAttribArray, (GLuint)) \
   X(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
   X(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
   X(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
   X(void, glGenBuffers, (GLsizei, GLuint *)) \
   X(void, glBindBuffer, (GLenum, GLuint)) \
   X(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
   X(void, glColorMask, (GLboolean, GLboolean, GLboolean, GLboolean)) \
   X(void, glGenRenderbuffers, (GLsizei, GLuint *)) \
   X(void, glDeleteRenderbuffers, (GLsizei, const GLuint *)) \
   X(void, glBindRenderbuffer, (GLenum, GLuint)) \
   X(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) \
   X(void, glCopyTexImage2D, (GLenum, GLint, GLenum, GLint, GLint, GLsizei, GLsizei, GLint)) \
   X(void, glEGLImageTargetTexture2DOES, (GLenum, GLeglImageOES)) \
   X(void, glEGLImageTargetRenderbufferStorageOES, (GLenum, GLeglImageOES)) \
   X(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
   X(void, glCopyTexSubImage2D, (GLenum, GLint, GLint, GLint, GLint, GLint, GLsizei, GLsizei)) \
   X(void, glGenerateMipmap, (GLenum)) \
   X(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
   X(void, glBlendEquation, (GLenum)) \
   X(void, glBufferSubData, (GLenum, GLintptr, GLsizeiptr, const void *)) \
   X(void, glDeleteBuffers, (GLsizei, const GLuint *)) \
   X(void, glDrawElements, (GLenum, GLsizei, GLenum, const void *)) \
   X(void, glStencilFunc, (GLenum, GLint, GLuint)) \
   X(void, glStencilOp, (GLenum, GLenum, GLenum)) \
   X(void, glStencilMask, (GLuint)) \
   X(void, glClearStencil, (GLint)) \
   X(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))

#define DECL(ret, name, args) static ret (*p_##name) args;
GL_FUNCS(DECL)
#undef DECL

static int failures;      /* EGL/GL errors seen */

static void
die(const char *fmt, ...)
{
   va_list ap;
   va_start(ap, fmt);
   fprintf(stderr, "eglt: FATAL: ");
   vfprintf(stderr, fmt, ap);
   fprintf(stderr, "\n");
   va_end(ap);
   exit(1);
}

static const char *
egl_err_str(EGLint e)
{
   switch (e) {
#define C(x) case x: return #x;
   C(EGL_SUCCESS) C(EGL_NOT_INITIALIZED) C(EGL_BAD_ACCESS) C(EGL_BAD_ALLOC)
   C(EGL_BAD_ATTRIBUTE) C(EGL_BAD_CONFIG) C(EGL_BAD_CONTEXT) C(EGL_BAD_CURRENT_SURFACE)
   C(EGL_BAD_DISPLAY) C(EGL_BAD_MATCH) C(EGL_BAD_NATIVE_PIXMAP) C(EGL_BAD_NATIVE_WINDOW)
   C(EGL_BAD_PARAMETER) C(EGL_BAD_SURFACE) C(EGL_CONTEXT_LOST)
#undef C
   default: return "?";
   }
}

static const char *
gl_err_str(GLenum e)
{
   switch (e) {
   case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
   case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
   case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
   case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
   case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
   default: return "?";
   }
}

/* EGL call returned failure: log and abort (nothing sensible can follow). */
static void
egl_fail(const char *what)
{
   EGLint e = p_eglGetError ? p_eglGetError() : 0;
   die("%s failed: 0x%04x %s", what, e, egl_err_str(e));
}

/* Log every pending GL error after a step; remember that something failed. */
static int
gl_check(const char *what)
{
   int n = 0;
   GLenum e;
   while ((e = p_glGetError()) != GL_NO_ERROR) {
      fprintf(stderr, "eglt: GL error after %s: 0x%04x %s\n", what, e, gl_err_str(e));
      failures++;
      if (++n > 16)
         break;
   }
   return n;
}

static void *
need_sym(void *lib, const char *libname, const char *name)
{
   void *p = dlsym(lib, name);
   if (!p && p_eglGetProcAddress)
      p = (void *)p_eglGetProcAddress(name);
   if (!p)
      die("symbol %s not found in %s: %s", name, libname, dlerror());
   return p;
}

static void
load_libs(const char *egl_path, const char *gles_path)
{
   void *egl = dlopen(egl_path, RTLD_NOW | RTLD_LOCAL);
   if (!egl)
      die("dlopen(%s): %s", egl_path, dlerror());
   void *gles = dlopen(gles_path, RTLD_NOW | RTLD_LOCAL);
   if (!gles)
      die("dlopen(%s): %s", gles_path, dlerror());
   printf("loaded %s\n       %s\n", egl_path, gles_path);

#define E(name) *(void **)&p_##name = need_sym(egl, egl_path, #name)
   E(eglGetProcAddress);
   E(eglGetDisplay); E(eglInitialize); E(eglTerminate); E(eglQueryString);
   E(eglChooseConfig); E(eglGetConfigs); E(eglGetConfigAttrib); E(eglBindAPI); E(eglCreateContext);
   E(eglDestroyContext); E(eglCreatePbufferSurface); E(eglDestroySurface);
   E(eglMakeCurrent); E(eglGetError);
   E(eglCreateImageKHR); E(eglDestroyImageKHR);
#undef E
#define G(ret, name, args) *(void **)&p_##name = need_sym(gles, gles_path, #name);
   GL_FUNCS(G)
#undef G
}

/* ---- GL helpers ---- */
static GLuint
compile(GLenum type, const char *src)
{
   GLuint s = p_glCreateShader(type);
   GLint ok = 0;
   char log[2048];

   p_glShaderSource(s, 1, &src, NULL);
   p_glCompileShader(s);
   p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
   log[0] = 0;
   p_glGetShaderInfoLog(s, sizeof(log), NULL, log);
   if (!ok)
      die("%s shader does not compile:\n%s\n--- source ---\n%s",
          type == GL_VERTEX_SHADER ? "vertex" : "fragment", log, src);
   if (log[0])
      printf("shader log: %s\n", log);
   gl_check("compile");
   return s;
}

static GLuint
program(const char *vs, const char *fs)
{
   GLuint p = p_glCreateProgram();
   GLuint v = compile(GL_VERTEX_SHADER, vs), f = compile(GL_FRAGMENT_SHADER, fs);
   GLint ok = 0;
   char log[2048];

   p_glAttachShader(p, v);
   p_glAttachShader(p, f);
   p_glBindAttribLocation(p, 0, "pos");
   p_glBindAttribLocation(p, 1, "tc");
   p_glLinkProgram(p);
   p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
   if (!ok) {
      log[0] = 0;
      p_glGetProgramInfoLog(p, sizeof(log), NULL, log);
      die("program does not link:\n%s", log);
   }
   p_glDeleteShader(v);
   p_glDeleteShader(f);
   gl_check("link");
   return p;
}

static GLuint
make_texture(int w, int h, const void *data, GLint filter)
{
   GLuint t;
   p_glGenTextures(1, &t);
   p_glBindTexture(GL_TEXTURE_2D, t);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
   gl_check("make_texture");
   return t;
}

static GLuint
make_fbo(GLuint tex, const char *what)
{
   GLuint fb;
   p_glGenFramebuffers(1, &fb);
   p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
   p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
   GLenum st = p_glCheckFramebufferStatus(GL_FRAMEBUFFER);
   if (st != GL_FRAMEBUFFER_COMPLETE)
      die("%s framebuffer incomplete: 0x%04x", what, st);
   gl_check("make_fbo");
   return fb;
}

static double
now_ms(void)
{
   struct timespec ts;
   clock_gettime(CLOCK_MONOTONIC, &ts);
   return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6;
}

static const char *vs_solid =
   "attribute vec2 pos;\n"
   "void main() { gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fs_solid =
   "precision mediump float;\n"
   "uniform vec4 color;\n"
   "void main() { gl_FragColor = color; }\n";
static const char *vs_tex =
   "attribute vec2 pos;\n"
   "attribute vec2 tc;\n"
   "varying vec2 v;\n"
   "void main() { v = tc; gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fs_tex =
   "precision mediump float;\n"
   "uniform sampler2D s;\n"
   "varying vec2 v;\n"
   "void main() { gl_FragColor = texture2D(s, v); }\n";

/* ---- the 256x256 scene and its CPU reference ---- */
#define SZ 256
static const float clear_c[4] = { 0.0f, 0.0f, 0.5f, 1.0f };
static const float tri_c[4] = { 1.0f, 0.0f, 0.0f, 1.0f };
static const float tri_v[6] = { -0.9f, -0.9f, 0.1f, -0.9f, -0.9f, 0.1f };
static const float quad_x0 = -0.5f, quad_y0 = -0.5f, quad_x1 = 0.9f, quad_y1 = 0.9f;
/* 2x2 checker: (0,0) white, (1,0) green, (0,1) green, (1,1) white; alpha 128 */
static const uint8_t checker[16] = {
   255, 255, 255, 128,   0, 255, 0, 128,
     0, 255,   0, 128, 255, 255, 255, 128,
};

static void
ref_pixel(int px, int py, float out[4])
{
   float x = (px + 0.5f) / (SZ / 2) - 1.0f, y = (py + 0.5f) / (SZ / 2) - 1.0f;
   memcpy(out, clear_c, sizeof(clear_c));
   if (x >= -0.9f && y >= -0.9f && x + y <= -0.8f)
      memcpy(out, tri_c, sizeof(tri_c));
   if (x >= quad_x0 && x <= quad_x1 && y >= quad_y0 && y <= quad_y1) {
      int tx = (x - quad_x0) / (quad_x1 - quad_x0) >= 0.5f;
      int ty = (y - quad_y0) / (quad_y1 - quad_y0) >= 0.5f;
      const uint8_t *t = checker + (ty * 2 + tx) * 4;
      float a = t[3] / 255.0f;
      for (int i = 0; i < 4; i++)
         out[i] = t[i] / 255.0f * a + out[i] * (1.0f - a);   /* glBlendFunc(SRC_ALPHA, 1-SRC_ALPHA) */
   }
}

static int
scene_test(GLuint p_solid, GLuint p_tex)
{
   static uint8_t px[SZ * SZ * 4];
   GLuint tex_ck = make_texture(2, 2, checker, GL_NEAREST);
   GLuint tex_rt = make_texture(SZ, SZ, NULL, GL_NEAREST);
   GLuint fb = make_fbo(tex_rt, "256x256");
   const float quad[16] = {
      quad_x0, quad_y0, 0, 0,   quad_x1, quad_y0, 1, 0,
      quad_x0, quad_y1, 0, 1,   quad_x1, quad_y1, 1, 1,
   };
   int bad = 0;

   p_glViewport(0, 0, SZ, SZ);
   p_glClearColor(clear_c[0], clear_c[1], clear_c[2], clear_c[3]);
   p_glClear(GL_COLOR_BUFFER_BIT);
   gl_check("clear");

   p_glUseProgram(p_solid);
   p_glUniform4f(p_glGetUniformLocation(p_solid, "color"), tri_c[0], tri_c[1], tri_c[2], tri_c[3]);
   p_glEnableVertexAttribArray(0);
   p_glDisableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri_v);
   p_glDrawArrays(GL_TRIANGLES, 0, 3);
   gl_check("triangle");

   p_glUseProgram(p_tex);
   p_glActiveTexture(GL_TEXTURE0);
   p_glBindTexture(GL_TEXTURE_2D, tex_ck);
   p_glUniform1i(p_glGetUniformLocation(p_tex, "s"), 0);
   p_glEnableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, quad);
   p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, quad + 2);
   p_glEnable(GL_BLEND);
   p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
   p_glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
   p_glDisable(GL_BLEND);
   gl_check("textured quad");

   p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
   memset(px, 0xcd, sizeof(px));
   p_glReadPixels(0, 0, SZ, SZ, GL_RGBA, GL_UNSIGNED_BYTE, px);
   gl_check("glReadPixels");

   uint32_t h = 2166136261u;           /* FNV-1a over the whole RGBA buffer */
   for (size_t i = 0; i < sizeof(px); i++)
      h = (h ^ px[i]) * 16777619u;

   static const int pts[][2] = {
      { 20, 20 },   /* triangle only: red */
      { 75, 70 },   /* white texel blended over the triangle */
      { 90, 90 },   /* white texel over clear */
      { 220, 90 },  /* green texel over clear */
      { 120, 180 }, /* green texel over clear */
      { 240, 240 }, /* white texel over clear */
      { 250, 10 },  /* clear colour */
      { 5, 250 },   /* clear colour */
   };
   printf("256x256 FBO readback (x,y from bottom-left): got RGBA / expected RGBA\n");
   for (unsigned i = 0; i < sizeof(pts) / sizeof(pts[0]); i++) {
      int x = pts[i][0], y = pts[i][1], d = 0;
      const uint8_t *g = px + (y * SZ + x) * 4;
      float r[4];
      int e[4];
      ref_pixel(x, y, r);
      for (int c = 0; c < 4; c++) {
         e[c] = (int)(r[c] * 255.0f + 0.5f);
         int diff = abs((int)g[c] - e[c]);
         if (diff > d)
            d = diff;
      }
      /* fx10 blending on Tegra: allow a few LSBs */
      int ok = d <= 6;
      if (!ok)
         bad++;
      printf("  (%3d,%3d) %3u %3u %3u %3u / %3d %3d %3d %3d  %s\n", x, y,
             g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3], ok ? "ok" : "MISMATCH");
   }
   /* full-image comparison against the reference (pixels near edges excluded) */
   int far = 0;
   for (int y = 0; y < SZ; y++)
      for (int x = 0; x < SZ; x++) {
         float r[4], r2[4];
         int edge = 0;
         ref_pixel(x, y, r);
         for (int dy = -1; dy <= 1 && !edge; dy++)
            for (int dx = -1; dx <= 1 && !edge; dx++) {
               if (x + dx < 0 || y + dy < 0 || x + dx >= SZ || y + dy >= SZ)
                  continue;
               ref_pixel(x + dx, y + dy, r2);
               edge = memcmp(r, r2, sizeof(r)) != 0;
            }
         if (edge)
            continue;
         const uint8_t *g = px + (y * SZ + x) * 4;
         for (int c = 0; c < 4; c++)
            if (abs((int)g[c] - (int)(r[c] * 255.0f + 0.5f)) > 6) {
               far++;
               break;
            }
      }
   printf("checksum fnv1a32 = 0x%08x, interior pixels off by >6: %d of %d\n", h, far, SZ * SZ);
   if (far)
      bad++;

   p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
   p_glDeleteFramebuffers(1, &fb);
   p_glDeleteTextures(1, &tex_rt);
   p_glDeleteTextures(1, &tex_ck);
   gl_check("scene cleanup");
   return bad;
}

/* One full-screen textured quad per frame. "finish": glFinish after every frame;
 * "batch": n frames, then glFinish and a 1-pixel glReadPixels, all inside the
 * timed region (the readback cannot return before the GPU has written). */
static double
time_frames(int n, int per_frame_finish, void (*frame)(void *), void *arg)
{
   uint8_t px[4];
   frame(arg);                        /* warm-up: variant compile, buffer allocation */
   p_glFinish();
   double t0 = now_ms();
   for (int i = 0; i < n; i++) {
      frame(arg);
      if (per_frame_finish)
         p_glFinish();
   }
   p_glFinish();
   p_glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
   double t1 = now_ms();
   gl_check("timed frames");
   return (t1 - t0) / n;
}

/* two triangles from a buffer object (see full_quad in dmabuf_tests.h) */
static void
draw_quad(void *arg)
{
   (void)arg;
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static int
blit_bench(GLuint p_tex, int n)
{
   const int W = 1280, H = 720;
   uint8_t *src = malloc((size_t)W * H * 4), *got = malloc((size_t)W * H * 4);
   int bad = 0;
   if (!src || !got)
      die("malloc");
   for (int y = 0; y < H; y++)
      for (int x = 0; x < W; x++) {
         uint8_t *p = src + ((size_t)y * W + x) * 4;
         p[0] = x; p[1] = y; p[2] = x ^ y; p[3] = 0xff;
      }
   GLuint tex_src = make_texture(W, H, src, GL_NEAREST);
   GLuint tex_dst = make_texture(W, H, NULL, GL_NEAREST);
   GLuint fb = make_fbo(tex_dst, "1280x720");
   static const float full[24] = {
      -1, -1, 0, 0,   1, -1, 1, 0,   -1, 1, 0, 1,
      -1,  1, 0, 1,   1, -1, 1, 0,    1, 1, 1, 1,
   };

   p_glViewport(0, 0, W, H);
   p_glUseProgram(p_tex);
   p_glActiveTexture(GL_TEXTURE0);
   p_glBindTexture(GL_TEXTURE_2D, tex_src);
   p_glUniform1i(p_glGetUniformLocation(p_tex, "s"), 0);
   /* vertices in a buffer object: nothing is uploaded per frame */
   GLuint vbo;
   p_glGenBuffers(1, &vbo);
   p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
   p_glBufferData(GL_ARRAY_BUFFER, sizeof(full), full, GL_STATIC_DRAW);
   p_glEnableVertexAttribArray(0);
   p_glEnableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (void *)0);
   p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (void *)8);

   for (int blend = 0; blend <= 1; blend++) {
      if (blend) {
         p_glEnable(GL_BLEND);
         p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
      } else {
         p_glDisable(GL_BLEND);
      }
      for (int fin = 1; fin >= 0; fin--) {
         double per = time_frames(n, fin, draw_quad, NULL);
         printf("1280x720 GL-texture blit%s, %s: %.3f ms/frame, %.1f Mpix/s\n",
                blend ? " blended" : "", fin ? "glFinish every frame" : "batch + final readback",
                per, W * H / per / 1e3);
      }
   }
   p_glDisable(GL_BLEND);

   /* the destination must now hold the source (opaque source: blending = copy) */
   p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
   memset(got, 0xcd, (size_t)W * H * 4);
   p_glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, got);
   gl_check("blit readback");
   size_t diff = 0, first = (size_t)-1;
   for (size_t i = 0; i < (size_t)W * H * 4; i++)
      if (got[i] != src[i]) {
         if (first == (size_t)-1)
            first = i;
         diff++;
      }
   printf("blit result vs source: %zu of %d bytes differ", diff, W * H * 4);
   if (diff) {
      size_t px = first / 4;
      printf(" (first at x=%zu y=%zu: got %u %u %u %u, source %u %u %u %u)", px % W, px / W,
             got[px * 4], got[px * 4 + 1], got[px * 4 + 2], got[px * 4 + 3],
             src[px * 4], src[px * 4 + 1], src[px * 4 + 2], src[px * 4 + 3]);
      bad++;
   }
   printf("\n");

   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
   p_glDeleteFramebuffers(1, &fb);
   p_glDeleteTextures(1, &tex_src);
   p_glDeleteTextures(1, &tex_dst);
   free(src);
   free(got);
   gl_check("bench cleanup");
   return bad;
}

#include "dmabuf_tests.h"
#include "tex_tests.h"
#include "drawer_bench.h"

/* On a kernel with tegra-drm cached_mmap=Y every user mapping of a GPU buffer is CPU-cached and the
 * dma-buf sync ioctls are no-ops: neither the driver's uploads (vertices, textures) nor the test's
 * CPU checks would be coherent with the GPU. Unless EGLT_EVICT_MB says otherwise, the driver
 * (GRATE_EVICT_CPU_CACHE_MB) and the test push the CPU caches out around every CPU access. */
static void
cpu_cache_workaround(void)
{
   char v = 'N';
   FILE *f = fopen("/sys/module/tegra_drm/parameters/cached_mmap", "r");
   if (f) {
      if (fread(&v, 1, 1, f) != 1)
         v = '?';
      fclose(f);
   }
   const char *env = getenv("EGLT_EVICT_MB");
   evict_mb = env ? atoi(env) : (v == 'Y' ? 32 : 0);
   printf("tegra_drm cached_mmap=%c -> CPU cache eviction %d MiB (EGLT_EVICT_MB)%s\n", v, evict_mb,
          evict_mb ? " in eglt and the driver" : "");
   if (evict_mb) {
      char mb[16];
      snprintf(mb, sizeof(mb), "%d", evict_mb);
      setenv("GRATE_EVICT_CPU_CACHE_MB", mb, 0);
   }
#ifdef __ANDROID__
   /* one core: the eviction then certainly runs where the data was touched */
   cpu_set_t cs;
   CPU_ZERO(&cs);
   CPU_SET(0, &cs);
   sched_setaffinity(0, sizeof(cs), &cs);
#endif
}

static void
usage(void)
{
   fprintf(stderr, "usage: eglt [-m surfaceless|pbuffer] [-e libEGL.so] [-g libGLESv2.so] "
                   "[-n frames] [-c /dev/dri/cardN] [-D] [-t] [-T] [-B] [-k] [-q]\n");
   exit(2);
}

int
main(int argc, char **argv)
{
   const char *egl_path = getenv("EGLT_EGL"), *gles_path = getenv("EGLT_GLES");
   const char *mode = "surfaceless";
   int n = 200, keep_env = 0, quiet = 0, dmabuf = 1, tex = 1, only_tex = 0, only_drawer = 0, opt;
   const char *card = "/dev/dri/card1";

   if (!egl_path)
      egl_path = "/vendor/lib/egl/libEGL_grate.so";
   if (!gles_path)
      gles_path = "/vendor/lib/egl/libGLESv2_grate.so";
   while ((opt = getopt(argc, argv, "m:e:g:n:c:DtTBkqh")) != -1) {
      switch (opt) {
      case 'm': mode = optarg; break;
      case 'e': egl_path = optarg; break;
      case 'g': gles_path = optarg; break;
      case 'n': n = atoi(optarg); break;
      case 'k': keep_env = 1; break;
      case 'c': card = optarg; break;
      case 'D': dmabuf = 0; break;
      case 't': tex = 0; break;
      case 'T': only_tex = 1; break;
      case 'B': only_drawer = 1; break;
      case 'q': quiet = 1; break;
      default: usage();
      }
   }
   int surfaceless = !strcmp(mode, "surfaceless");
   if (!surfaceless && strcmp(mode, "pbuffer"))
      usage();
   if (n < 1)
      n = 1;
   setvbuf(stdout, NULL, _IOLBF, 0);

   if (!keep_env) {
      static const char *const sw[] = {
         "LIBGL_ALWAYS_SOFTWARE", "GBM_ALWAYS_SOFTWARE", "MESA_ANDROID_NO_KMS_SWRAST",
         "GALLIUM_DRIVER",
      };
      for (unsigned i = 0; i < sizeof(sw) / sizeof(sw[0]); i++)
         if (getenv(sw[i])) {
            printf("unsetenv %s (was %s)\n", sw[i], getenv(sw[i]));
            unsetenv(sw[i]);
         }
   }

   cpu_cache_workaround();
   load_libs(egl_path, gles_path);

   const char *cext = p_eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
   if (!cext) {
      p_eglGetError();
      cext = "";
   }
   if (!quiet)
      printf("EGL client extensions: %s\n", cext);

   EGLDisplay dpy;
   if (surfaceless) {
      if (!strstr(cext, "EGL_MESA_platform_surfaceless") || !strstr(cext, "EGL_EXT_platform_base"))
         die("EGL_MESA_platform_surfaceless / EGL_EXT_platform_base not offered");
      p_eglGetPlatformDisplayEXT =
         (PFNEGLGETPLATFORMDISPLAYEXTPROC)p_eglGetProcAddress("eglGetPlatformDisplayEXT");
      if (!p_eglGetPlatformDisplayEXT)
         die("eglGetProcAddress(eglGetPlatformDisplayEXT) = NULL");
      dpy = p_eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
      if (dpy == EGL_NO_DISPLAY)
         egl_fail("eglGetPlatformDisplayEXT(SURFACELESS)");
   } else {
      dpy = p_eglGetDisplay(EGL_DEFAULT_DISPLAY);
      if (dpy == EGL_NO_DISPLAY)
         egl_fail("eglGetDisplay(EGL_DEFAULT_DISPLAY)");
   }

   EGLint maj = 0, min = 0;
   if (!p_eglInitialize(dpy, &maj, &min))
      egl_fail("eglInitialize");
   printf("mode %s: EGL %d.%d, vendor \"%s\", version \"%s\", client APIs \"%s\"\n", mode, maj, min,
          p_eglQueryString(dpy, EGL_VENDOR), p_eglQueryString(dpy, EGL_VERSION),
          p_eglQueryString(dpy, EGL_CLIENT_APIS));
   const char *dext = p_eglQueryString(dpy, EGL_EXTENSIONS);
   if (!quiet)
      printf("EGL display extensions: %s\n", dext ? dext : "(null)");

   {
      /* which native visuals (Android: HAL_PIXEL_FORMAT_*) got window/pbuffer configs */
      EGLConfig all[256];
      EGLint nall = 0, seen[16], nseen = 0;
      p_eglGetConfigs(dpy, all, 256, &nall);
      printf("%d EGL configs; native visuals:", nall);
      for (int i = 0; i < nall; i++) {
         EGLint v = 0, st = 0, r = 0, g = 0, b = 0, al = 0, j;
         p_eglGetConfigAttrib(dpy, all[i], EGL_NATIVE_VISUAL_ID, &v);
         for (j = 0; j < nseen && seen[j] != v; j++)
            ;
         if (j < nseen || nseen == 16)
            continue;
         seen[nseen++] = v;
         p_eglGetConfigAttrib(dpy, all[i], EGL_SURFACE_TYPE, &st);
         p_eglGetConfigAttrib(dpy, all[i], EGL_RED_SIZE, &r);
         p_eglGetConfigAttrib(dpy, all[i], EGL_GREEN_SIZE, &g);
         p_eglGetConfigAttrib(dpy, all[i], EGL_BLUE_SIZE, &b);
         p_eglGetConfigAttrib(dpy, all[i], EGL_ALPHA_SIZE, &al);
         printf(" 0x%x(%d%d%d%d%s)", v, r, g, b, al, st & EGL_WINDOW_BIT ? ",window" : "");
      }
      printf("\n");
   }

   const EGLint cfg_attr[] = {
      EGL_SURFACE_TYPE, surfaceless ? 0 : EGL_PBUFFER_BIT,
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
      EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
      EGL_NONE,
   };
   EGLConfig cfg;
   EGLint ncfg = 0;
   if (!p_eglChooseConfig(dpy, cfg_attr, &cfg, 1, &ncfg))
      egl_fail("eglChooseConfig");
   if (ncfg < 1)
      die("eglChooseConfig: no ES2 config with RGB888%s", surfaceless ? "" : " + pbuffer");
   EGLint id = 0, vis = 0, a = 0, d = 0;
   p_eglGetConfigAttrib(dpy, cfg, EGL_CONFIG_ID, &id);
   p_eglGetConfigAttrib(dpy, cfg, EGL_NATIVE_VISUAL_ID, &vis);
   p_eglGetConfigAttrib(dpy, cfg, EGL_ALPHA_SIZE, &a);
   p_eglGetConfigAttrib(dpy, cfg, EGL_DEPTH_SIZE, &d);
   printf("config id %d: native visual 0x%x, alpha %d, depth %d\n", id, vis, a, d);

   if (!p_eglBindAPI(EGL_OPENGL_ES_API))
      egl_fail("eglBindAPI");
   const EGLint ctx_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   EGLContext ctx = p_eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
   if (ctx == EGL_NO_CONTEXT)
      egl_fail("eglCreateContext");

   EGLSurface surf = EGL_NO_SURFACE;
   if (!surfaceless) {
      const EGLint pb_attr[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
      surf = p_eglCreatePbufferSurface(dpy, cfg, pb_attr);
      if (surf == EGL_NO_SURFACE)
         egl_fail("eglCreatePbufferSurface");
   }
   if (!p_eglMakeCurrent(dpy, surf, surf, ctx))
      egl_fail("eglMakeCurrent");

   printf("GL_VENDOR     %s\n", p_glGetString(GL_VENDOR));
   printf("GL_RENDERER   %s\n", p_glGetString(GL_RENDERER));
   printf("GL_VERSION    %s\n", p_glGetString(GL_VERSION));
   printf("GL_SHADING_LANGUAGE_VERSION %s\n", p_glGetString(GL_SHADING_LANGUAGE_VERSION));
   if (!quiet)
      printf("GL_EXTENSIONS %s\n", p_glGetString(GL_EXTENSIONS));
   GLint mts = 0;
   p_glGetIntegerv(GL_MAX_TEXTURE_SIZE, &mts);
   printf("GL_MAX_TEXTURE_SIZE %d\n", mts);
   gl_check("glGetString");
   const char *renderer = (const char *)p_glGetString(GL_RENDERER);
   if (renderer && (strstr(renderer, "llvmpipe") || strstr(renderer, "softpipe")))
      fprintf(stderr, "eglt: WARNING: software renderer, not the Tegra GPU\n");

   GLuint p_solid = program(vs_solid, fs_solid);
   GLuint p_tex = program(vs_tex, fs_tex);

   int bad = scene_test(p_solid, p_tex);
   if (only_drawer) {
      bad += drawer_bench_open(dpy, p_solid, p_tex, n, card);
      tex = only_tex = 0;
   } else if (!only_tex) {
      bad += blit_bench(p_tex, n);
      if (dmabuf)
         bad += dmabuf_tests(dpy, dext ? dext : "", p_solid, p_tex, n, card);
   }
   if (tex || only_tex)
      bad += tex_tests(dpy, p_solid, p_tex, dmabuf && dext && strstr(dext, "EGL_EXT_image_dma_buf_import"), card);

   p_glDeleteProgram(p_solid);
   p_glDeleteProgram(p_tex);
   gl_check("final");

   p_eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
   if (surf != EGL_NO_SURFACE)
      p_eglDestroySurface(dpy, surf);
   p_eglDestroyContext(dpy, ctx);
   p_eglTerminate(dpy);

   if (failures) {
      printf("RESULT: FAIL (%d GL errors)\n", failures);
      return 1;
   }
   if (bad) {
      printf("RESULT: PIXELS DIFFER from the reference (%d checks)\n", bad);
      return 3;
   }
   printf("RESULT: OK\n");
   return 0;
}
