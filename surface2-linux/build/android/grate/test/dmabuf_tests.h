/*
 * dma-buf tests for eglt: the Android buffer path without a window.
 *
 * Dumb buffers from the KMS node (no DRM master needed for CREATE_DUMB), exported with PRIME,
 * imported as EGLImages (EGL_EXT_image_dma_buf_import) with DRM fourcc ABGR8888 / XBGR8888
 * (memory R,G,B,A/X = Android RGBA_8888 / RGBX_8888) and ARGB8888 (memory B,G,R,A = BGRA_8888),
 * used as textures (glEGLImageTargetTexture2DOES) and as render targets (texture FBO and
 * glEGLImageTargetRenderbufferStorageOES). Every result is checked byte by byte through the
 * CPU mapping of the dma-buf (DMA_BUF_IOCTL_SYNC around each access).
 *
 * Included by eglt.c (uses its loaded entry points and helpers).
 */
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <drm/drm_fourcc.h>
#include <linux/dma-buf.h>

struct dbuf {
   int w, h;
   uint32_t handle, pitch;
   uint64_t size;
   int fd;
   uint8_t *map;
};

struct dfmt {
   uint32_t fourcc;
   const char *name;
   int bgr;          /* memory B,G,R,A (else R,G,B,A) */
   int alpha;        /* 4th byte is alpha (else X, ignored) */
};

static const struct dfmt F_ABGR = { DRM_FORMAT_ABGR8888, "ABGR8888(RGBA_8888)", 0, 1 };
static const struct dfmt F_XBGR = { DRM_FORMAT_XBGR8888, "XBGR8888(RGBX_8888)", 0, 0 };
static const struct dfmt F_ARGB = { DRM_FORMAT_ARGB8888, "ARGB8888(BGRA_8888)", 1, 1 };
static const struct dfmt F_XRGB = { DRM_FORMAT_XRGB8888, "XRGB8888(BGRX)", 1, 0 };

static int drm_fd = -1;
static int evict_mb;              /* see cpu_cache_workaround() in eglt.c */
static volatile uint32_t *evict_buf;

/* tegra-drm cached_mmap=1: the CPU mapping is cached and DMA_BUF_IOCTL_SYNC does nothing, so
 * push the caches out by reading scratch memory (after CPU writes, before CPU reads) */
static void
evict(void)
{
   if (!evict_mb)
      return;
   if (!evict_buf) {
      if (!(evict_buf = malloc((size_t)evict_mb << 20)))
         die("malloc evict");
      /* written once: untouched pages would all be the one zero page */
      memset((void *)evict_buf, 0x5a, (size_t)evict_mb << 20);
   }
   uint32_t sum = 0;
   for (size_t i = 0; i < ((size_t)evict_mb << 20) / 4; i += 16)
      sum += evict_buf[i];
   __asm__ volatile("" :: "r"(sum));
}
static int trace;
#define TRACE(...) do { if (trace) { fprintf(stderr, "trace: " __VA_ARGS__); fputc('\n', stderr); } } while (0)
static EGLDisplay d_dpy;

static int
dbuf_create(struct dbuf *b, int w, int h)
{
   struct drm_mode_create_dumb c = { .width = w, .height = h, .bpp = 32 };

   memset(b, 0, sizeof(*b));
   b->fd = -1;
   if (ioctl(drm_fd, DRM_IOCTL_MODE_CREATE_DUMB, &c)) {
      fprintf(stderr, "eglt: CREATE_DUMB %dx%d: %s\n", w, h, strerror(errno));
      return -1;
   }
   b->w = w;
   b->h = h;
   b->handle = c.handle;
   b->pitch = c.pitch;
   b->size = c.size;

   struct drm_prime_handle ph = { .handle = c.handle, .flags = O_CLOEXEC | O_RDWR };
   if (ioctl(drm_fd, DRM_IOCTL_PRIME_HANDLE_TO_FD, &ph)) {
      fprintf(stderr, "eglt: PRIME_HANDLE_TO_FD: %s\n", strerror(errno));
      return -1;
   }
   b->fd = ph.fd;

   void *m = mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, b->fd, 0);
   if (m == MAP_FAILED) {
      /* no dma-buf mmap: map through the dumb-buffer offset instead */
      struct drm_mode_map_dumb md = { .handle = c.handle };
      if (ioctl(drm_fd, DRM_IOCTL_MODE_MAP_DUMB, &md) ||
          (m = mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED, drm_fd, md.offset)) == MAP_FAILED) {
         fprintf(stderr, "eglt: mmap of dumb buffer: %s\n", strerror(errno));
         return -1;
      }
   }
   b->map = m;
   return 0;
}

static void
dbuf_destroy(struct dbuf *b)
{
   if (b->map)
      munmap(b->map, b->size);
   if (b->fd >= 0)
      close(b->fd);
   if (b->handle) {
      struct drm_mode_destroy_dumb d = { .handle = b->handle };
      ioctl(drm_fd, DRM_IOCTL_MODE_DESTROY_DUMB, &d);
   }
   memset(b, 0, sizeof(*b));
   b->fd = -1;
}

static void
cpu_sync(struct dbuf *b, uint64_t flags)
{
   struct dma_buf_sync s = { .flags = flags };
   if (ioctl(b->fd, DMA_BUF_IOCTL_SYNC, &s)) {
      static int warned;
      if (!warned++)
         fprintf(stderr, "eglt: DMA_BUF_IOCTL_SYNC: %s\n", strerror(errno));
   }
}
#define CPU_BEGIN(b) (evict(), cpu_sync(b, DMA_BUF_SYNC_START | DMA_BUF_SYNC_RW))
#define CPU_END(b)   (cpu_sync(b, DMA_BUF_SYNC_END | DMA_BUF_SYNC_RW), evict())

static EGLImageKHR
dbuf_image(struct dbuf *b, const struct dfmt *f)
{
   const EGLint a[] = {
      EGL_WIDTH, b->w, EGL_HEIGHT, b->h,
      EGL_LINUX_DRM_FOURCC_EXT, (EGLint)f->fourcc,
      EGL_DMA_BUF_PLANE0_FD_EXT, b->fd,
      EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
      EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)b->pitch,
      EGL_NONE,
   };
   TRACE("eglCreateImageKHR %s %dx%d", f->name, b->w, b->h);
   EGLImageKHR img = p_eglCreateImageKHR(d_dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
   if (img == EGL_NO_IMAGE_KHR) {
      EGLint e = p_eglGetError();
      fprintf(stderr, "eglt: eglCreateImageKHR(%s %dx%d pitch %u): 0x%04x %s\n", f->name, b->w,
              b->h, b->pitch, e, egl_err_str(e));
      failures++;
   }
   return img;
}

static GLuint
image_texture_target(EGLImageKHR img, GLenum target)
{
   GLuint t;
   p_glGenTextures(1, &t);
   p_glBindTexture(target, t);
   p_glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   p_glTexParameteri(target, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   p_glTexParameteri(target, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   TRACE("glEGLImageTargetTexture2DOES");
   p_glEGLImageTargetTexture2DOES(target, (GLeglImageOES)img);
   gl_check("glEGLImageTargetTexture2DOES");
   return t;
}

static GLuint
image_texture(EGLImageKHR img)
{
   return image_texture_target(img, GL_TEXTURE_2D);
}

/* a render target on the image: as a texture FBO or (rb=1) a renderbuffer */
struct target {
   const char *name;
   const struct dfmt *f;
   struct dbuf *b;
   EGLImageKHR img;
   GLuint tex, rb, fb;
};

static int
target_init(struct target *t, const char *name, struct dbuf *b, const struct dfmt *f, int rb)
{
   memset(t, 0, sizeof(*t));
   t->name = name;
   t->f = f;
   t->b = b;
   t->img = dbuf_image(b, f);
   if (t->img == EGL_NO_IMAGE_KHR)
      return -1;
   p_glGenFramebuffers(1, &t->fb);
   p_glBindFramebuffer(GL_FRAMEBUFFER, t->fb);
   if (rb) {
      p_glGenRenderbuffers(1, &t->rb);
      p_glBindRenderbuffer(GL_RENDERBUFFER, t->rb);
      TRACE("glEGLImageTargetRenderbufferStorageOES");
      p_glEGLImageTargetRenderbufferStorageOES(GL_RENDERBUFFER, (GLeglImageOES)t->img);
      gl_check("glEGLImageTargetRenderbufferStorageOES");
      p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->rb);
   } else {
      t->tex = image_texture(t->img);
      p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
   }
   TRACE("glCheckFramebufferStatus");
   GLenum st = p_glCheckFramebufferStatus(GL_FRAMEBUFFER);
   gl_check("target framebuffer");
   if (st != GL_FRAMEBUFFER_COMPLETE) {
      fprintf(stderr, "eglt: %s framebuffer incomplete: 0x%04x\n", name, st);
      failures++;
      return -1;
   }
   return 0;
}

static void
target_fini(struct target *t)
{
   p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
   if (t->fb)
      p_glDeleteFramebuffers(1, &t->fb);
   if (t->tex)
      p_glDeleteTextures(1, &t->tex);
   if (t->rb)
      p_glDeleteRenderbuffers(1, &t->rb);
   if (t->img)
      p_eglDestroyImageKHR(d_dpy, t->img);
   gl_check("target cleanup");
}

/* ---- pixels in R,G,B,A order <-> memory ---- */
static inline void
px_put(struct dbuf *b, const struct dfmt *f, int x, int y, const uint8_t c[4])
{
   uint8_t *p = b->map + (size_t)y * b->pitch + x * 4;
   p[0] = f->bgr ? c[2] : c[0];
   p[1] = c[1];
   p[2] = f->bgr ? c[0] : c[2];
   p[3] = c[3];
}

static inline void
px_get(const struct dbuf *b, const struct dfmt *f, int x, int y, uint8_t c[4])
{
   const uint8_t *p = b->map + (size_t)y * b->pitch + x * 4;
   c[0] = f->bgr ? p[2] : p[0];
   c[1] = p[1];
   c[2] = f->bgr ? p[0] : p[2];
   c[3] = p[3];
}

typedef void (*pattern_fn)(int x, int y, uint8_t c[4]);

/* premultiplied source with every alpha from 0 to 255 */
static void
pat_src(int x, int y, uint8_t c[4])
{
   unsigned a = (x * 5 + y * 3) & 255;
   c[0] = ((x * 7 + y) & 255) * a / 255;
   c[1] = ((y * 3 + x / 2) & 255) * a / 255;
   c[2] = ((x ^ y) & 255) * a / 255;
   c[3] = a;
}

/* destination background, not premultiplied on purpose (any bytes must survive) */
static void
pat_bg(int x, int y, uint8_t c[4])
{
   c[0] = (x + 2 * y) & 255;
   c[1] = (255 - x) & 255;
   c[2] = (y * 5) & 255;
   c[3] = (x * y + 17) & 255;
}

/* opaque bottom layer for the composition */
static void
pat_opaque(int x, int y, uint8_t c[4])
{
   c[0] = (x / 8) & 255;
   c[1] = (y / 5) & 255;
   c[2] = (x + y) & 255;
   c[3] = 255;
}

/* a semi-transparent premultiplied layer: alpha 0..191 in bands */
static void
pat_layer(int x, int y, uint8_t c[4])
{
   unsigned a = ((x / 16 + y / 9) * 37) % 192;
   c[0] = 200 * a / 255;
   c[1] = ((x * 3) & 255) * a / 255;
   c[2] = ((y * 7) & 255) * a / 255;
   c[3] = a;
}

static void
fill(struct dbuf *b, const struct dfmt *f, pattern_fn fn)
{
   uint8_t c[4];
   CPU_BEGIN(b);
   for (int y = 0; y < b->h; y++)
      for (int x = 0; x < b->w; x++) {
         fn(x, y, c);
         px_put(b, f, x, y, c);
      }
   CPU_END(b);
}

/* what the GPU should have produced in R,G,B,A for pixel (x,y) */
struct expect {
   pattern_fn src, dst;
   int src_alpha;        /* 0: the source is sampled without alpha (X): alpha 1 */
   int blend;            /* premultiplied src-over: ONE, ONE_MINUS_SRC_ALPHA */
};

static void
expect_px(const struct expect *e, int x, int y, int c_out[4])
{
   uint8_t s[4], d[4];
   e->src(x, y, s);
   if (!e->src_alpha)
      s[3] = 255;
   if (!e->blend) {
      for (int i = 0; i < 4; i++)
         c_out[i] = s[i];
      return;
   }
   e->dst(x, y, d);
   for (int i = 0; i < 4; i++) {
      int v = (int)(s[i] + d[i] * (255 - s[3]) / 255.0f + 0.5f);
      c_out[i] = v > 255 ? 255 : v;
   }
}

/* compare the buffer with fn(x,y) in a rectangle; X bytes are not compared */
static int
check_rect(const char *what, struct dbuf *b, const struct dfmt *f, int x0, int y0, int w, int h,
           void (*fn)(void *, int, int, int[4]), void *arg, int tol)
{
   int bad = 0, maxd = 0, shown = 0;
   CPU_BEGIN(b);
   for (int y = y0; y < y0 + h; y++)
      for (int x = x0; x < x0 + w; x++) {
         uint8_t g[4];
         int e[4], d = 0;
         px_get(b, f, x, y, g);
         fn(arg, x, y, e);
         for (int i = 0; i < (f->alpha ? 4 : 3); i++) {
            int dd = abs((int)g[i] - e[i]);
            if (dd > d)
               d = dd;
         }
         if (d > maxd)
            maxd = d;
         if (d > tol) {
            if (shown++ < 3)
               printf("    (%d,%d) got %3u %3u %3u %3u expected %3d %3d %3d %3d\n", x, y,
                      g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
            bad++;
         }
      }
   CPU_END(b);
   printf("  %-62s %s (max diff %d, %d of %d px off by >%d)\n", what, bad ? "MISMATCH" : "ok",
          maxd, bad, w * h, tol);
   return bad ? 1 : 0;
}

static void
fn_expect(void *arg, int x, int y, int c[4])
{
   expect_px(arg, x, y, c);
}

/* two triangles, not a strip: the driver reports only PIPE_PRIM_TRIANGLES, so a strip would be
 * turned into an index buffer uploaded on every draw */
static const float full_quad[24] = {
   -1, -1, 0, 0,   1, -1, 1, 0,   -1, 1, 0, 1,
   -1,  1, 0, 1,   1, -1, 1, 0,    1, 1, 1, 1,
};

static void
use_tex_program(GLuint p_tex)
{
   p_glUseProgram(p_tex);
   p_glActiveTexture(GL_TEXTURE0);
   p_glUniform1i(p_glGetUniformLocation(p_tex, "s"), 0);
   /* vertices in a buffer object: nothing is uploaded per frame */
   static GLuint vbo;
   if (!vbo) {
      p_glGenBuffers(1, &vbo);
      p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
      p_glBufferData(GL_ARRAY_BUFFER, sizeof(full_quad), full_quad, GL_STATIC_DRAW);
   }
   p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
   p_glEnableVertexAttribArray(0);
   p_glEnableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (void *)0);
   p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (void *)8);
}

static void
set_blend(int blend)
{
   if (blend) {
      p_glEnable(GL_BLEND);
      p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
   } else {
      p_glDisable(GL_BLEND);
   }
}

/* ---- (a)+(b): sampling and rendering, every source on every target, alternating ---- */
static int
test_sample_render(GLuint p_tex, struct target *tg, int ntg, struct dbuf *sb_rgba, struct dbuf *sb_bgra)
{
   int bad = 0;
   struct {
      const char *name;
      struct dbuf *b;
      const struct dfmt *f;
      EGLImageKHR img;
      GLuint tex;
   } src[3] = {
      { "ABGR8888", sb_rgba, &F_ABGR, 0, 0 },
      { "XBGR8888 (same bytes, alpha must read 1)", sb_rgba, &F_XBGR, 0, 0 },
      { "ARGB8888", sb_bgra, &F_ARGB, 0, 0 },
   };

   fill(sb_rgba, &F_ABGR, pat_src);
   fill(sb_bgra, &F_ARGB, pat_src);
   for (int i = 0; i < 3; i++) {
      src[i].img = dbuf_image(src[i].b, src[i].f);
      if (src[i].img == EGL_NO_IMAGE_KHR)
         return 1;
      src[i].tex = image_texture(src[i].img);
   }

   printf("(a)/(b) textured full-screen quad %dx%d, one GL program, targets alternate per draw:\n",
          sb_rgba->w, sb_rgba->h);
   use_tex_program(p_tex);
   for (int s = 0; s < 3; s++)
      for (int blend = 0; blend <= 1; blend++)
         for (int t = 0; t < ntg; t++) {
            struct target *T = &tg[t];
            char what[160];
            fill(T->b, T->f, pat_bg);
            p_glBindFramebuffer(GL_FRAMEBUFFER, T->fb);
            p_glViewport(0, 0, T->b->w, T->b->h);
            p_glBindTexture(GL_TEXTURE_2D, src[s].tex);
            set_blend(blend);
            TRACE("draw %d %d %d", s, blend, t);
            p_glDrawArrays(GL_TRIANGLES, 0, 6);
            p_glFinish();
            gl_check("sample/render draw");
            struct expect e = { pat_src, pat_bg, src[s].f->alpha, blend };
            snprintf(what, sizeof(what), "%s -> %s %s", src[s].name, T->name,
                     blend ? "src-over" : "copy");
            bad += check_rect(what, T->b, T->f, 0, 0, T->b->w, T->b->h, fn_expect, &e,
                              blend ? 3 : 1);
         }
   set_blend(0);

   /* RenderEngine (SurfaceFlinger) samples app buffers as GL_TEXTURE_EXTERNAL_OES */
   static const char *fs_ext =
      "#extension GL_OES_EGL_image_external : require\n"
      "precision mediump float;\n"
      "uniform samplerExternalOES s;\n"
      "varying vec2 v;\n"
      "void main() { gl_FragColor = texture2D(s, v); }\n";
   GLuint p_ext = program(vs_tex, fs_ext);
   GLuint ext[2];
   for (int i = 0; i < 2; i++)
      ext[i] = image_texture_target(src[i].img, GL_TEXTURE_EXTERNAL_OES);
   printf("(a2) the same through GL_TEXTURE_EXTERNAL_OES / samplerExternalOES:\n");
   use_tex_program(p_ext);
   for (int s = 0; s < 2; s++)
      for (int blend = 0; blend <= 1; blend++)
         for (int t = 0; t < 2; t++) {
            struct target *T = &tg[t];
            char what[160];
            fill(T->b, T->f, pat_bg);
            p_glBindFramebuffer(GL_FRAMEBUFFER, T->fb);
            p_glViewport(0, 0, T->b->w, T->b->h);
            p_glBindTexture(GL_TEXTURE_EXTERNAL_OES, ext[s]);
            set_blend(blend);
            p_glDrawArrays(GL_TRIANGLES, 0, 6);
            p_glFinish();
            gl_check("external draw");
            struct expect e = { pat_src, pat_bg, src[s].f->alpha, blend };
            snprintf(what, sizeof(what), "external %s -> %s %s", s ? "XBGR8888" : "ABGR8888",
                     T->name, blend ? "src-over" : "copy");
            bad += check_rect(what, T->b, T->f, 0, 0, T->b->w, T->b->h, fn_expect, &e,
                              blend ? 3 : 1);
         }
   set_blend(0);
   p_glDeleteTextures(2, ext);
   p_glDeleteProgram(p_ext);

   for (int i = 0; i < 3; i++) {
      p_glDeleteTextures(1, &src[i].tex);
      p_eglDestroyImageKHR(d_dpy, src[i].img);
   }
   gl_check("sample/render cleanup");
   return bad;
}

/* ---- (a3) YUV images (camera preview, video): YUV420 / YVU420 / NV12 planes in one dma-buf
 * with gralloc-like padded pitches, sampled through samplerExternalOES. The driver converts
 * them to RGB (BT.601 full range); four quadrants of known colour are checked. ---- */
static const uint8_t yuv_q[4][3] = {   /* Y, U, V per quadrant */
   { 76, 84, 255 }, { 150, 44, 21 }, { 29, 255, 107 }, { 200, 128, 128 },
};

static void
yuv_expect(const uint8_t q[3], int c[3])
{
   double y = q[0], u = q[1] - 128.0, v = q[2] - 128.0;
   double r = y + 1.402 * v, g = y - 0.344 * u - 0.714 * v, b = y + 1.772 * u;
   c[0] = r < 0 ? 0 : r > 255 ? 255 : (int)(r + 0.5);
   c[1] = g < 0 ? 0 : g > 255 ? 255 : (int)(g + 0.5);
   c[2] = b < 0 ? 0 : b > 255 ? 255 : (int)(b + 0.5);
}

static int
test_yuv(struct target *T)
{
   static const char *fs_ext =
      "#extension GL_OES_EGL_image_external : require\n"
      "precision mediump float;\n"
      "uniform samplerExternalOES s;\n"
      "varying vec2 v;\n"
      "void main() { gl_FragColor = texture2D(s, v); }\n";
   static const struct { uint32_t fourcc; const char *name; } fm[] = {
      { DRM_FORMAT_YUV420, "YUV420" }, { DRM_FORMAT_YVU420, "YVU420" }, { DRM_FORMAT_NV12, "NV12" },
   };
   const int w = T->b->w, h = T->b->h;
   const int ypitch = (w + 255) & ~255, cpitch = ((w / 2) + 255) & ~255;
   int bad = 0;
   struct dbuf y;

   printf("(a3) YUV images %dx%d (Y pitch %d, chroma pitch %d) via samplerExternalOES:\n", w, h,
          ypitch, cpitch);
   if (dbuf_create(&y, w, h))
      return 1;
   GLuint p_ext = program(vs_tex, fs_ext);
   use_tex_program(p_ext);
   for (unsigned f = 0; f < sizeof(fm) / sizeof(fm[0]); f++) {
      const int nv12 = fm[f].fourcc == DRM_FORMAT_NV12;
      const int o1 = ypitch * h, o2 = o1 + cpitch * (h / 2);
      CPU_BEGIN(&y);
      for (int r = 0; r < h; r++)
         for (int x = 0; x < w; x++)
            y.map[r * ypitch + x] = yuv_q[(r >= h / 2) * 2 + (x >= w / 2)][0];
      for (int r = 0; r < h / 2; r++)
         for (int x = 0; x < w / 2; x++) {
            const uint8_t *q = yuv_q[(r >= h / 4) * 2 + (x >= w / 4)];
            if (nv12) {
               y.map[o1 + r * ypitch + 2 * x] = q[1];
               y.map[o1 + r * ypitch + 2 * x + 1] = q[2];
            } else {
               /* YUV420: U plane first; YVU420: V plane first */
               int ou = fm[f].fourcc == DRM_FORMAT_YUV420 ? o1 : o2;
               int ov = fm[f].fourcc == DRM_FORMAT_YUV420 ? o2 : o1;
               y.map[ou + r * cpitch + x] = q[1];
               y.map[ov + r * cpitch + x] = q[2];
            }
         }
      CPU_END(&y);
      const EGLint a[] = {
         EGL_WIDTH, w, EGL_HEIGHT, h,
         EGL_LINUX_DRM_FOURCC_EXT, (EGLint)fm[f].fourcc,
         EGL_DMA_BUF_PLANE0_FD_EXT, y.fd, EGL_DMA_BUF_PLANE0_OFFSET_EXT, 0,
         EGL_DMA_BUF_PLANE0_PITCH_EXT, ypitch,
         EGL_DMA_BUF_PLANE1_FD_EXT, y.fd, EGL_DMA_BUF_PLANE1_OFFSET_EXT, o1,
         EGL_DMA_BUF_PLANE1_PITCH_EXT, nv12 ? ypitch : cpitch,
         nv12 ? EGL_NONE : EGL_DMA_BUF_PLANE2_FD_EXT, y.fd,
         EGL_DMA_BUF_PLANE2_OFFSET_EXT, o2, EGL_DMA_BUF_PLANE2_PITCH_EXT, cpitch,
         EGL_NONE,
      };
      EGLImageKHR img = p_eglCreateImageKHR(d_dpy, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
      if (img == EGL_NO_IMAGE_KHR) {
         EGLint e = p_eglGetError();
         printf("  %s: eglCreateImageKHR failed 0x%04x %s\n", fm[f].name, e, egl_err_str(e));
         bad++;
         failures++;
         continue;
      }
      GLuint t = image_texture_target(img, GL_TEXTURE_EXTERNAL_OES);
      fill(T->b, T->f, pat_bg);
      p_glBindFramebuffer(GL_FRAMEBUFFER, T->fb);
      p_glViewport(0, 0, w, h);
      p_glBindTexture(GL_TEXTURE_EXTERNAL_OES, t);
      set_blend(0);
      double t0 = now_ms();
      p_glDrawArrays(GL_TRIANGLES, 0, 6);
      p_glFinish();
      double dt = now_ms() - t0;
      gl_check("yuv draw");
      int fbad = 0, worst = 0;
      CPU_BEGIN(T->b);
      for (int qi = 0; qi < 4; qi++) {
         int ex[3];
         yuv_expect(yuv_q[qi], ex);
         /* sample points well inside the quadrant (linear chroma filtering at the edges) */
         int cx = (qi & 1) ? w * 3 / 4 : w / 4, cy = (qi & 2) ? h * 3 / 4 : h / 4;
         uint8_t c[4];
         px_get(T->b, T->f, cx, cy, c);
         for (int k = 0; k < 3; k++) {
            int d = abs(c[k] - ex[k]);
            if (d > worst)
               worst = d;
            if (d > 3)
               fbad = 1;
         }
         if (fbad)
            printf("  %s quadrant %d: got %d,%d,%d expected %d,%d,%d\n", fm[f].name, qi, c[0],
                   c[1], c[2], ex[0], ex[1], ex[2]);
      }
      CPU_END(T->b);
      printf("  %s: %s (max deviation %d, draw incl. conversion %.2f ms)\n", fm[f].name,
             fbad ? "WRONG" : "ok", worst, dt);
      bad += fbad;
      p_glDeleteTextures(1, &t);
      p_eglDestroyImageKHR(d_dpy, img);
   }
   p_glDeleteProgram(p_ext);
   dbuf_destroy(&y);
   return bad;
}

/* ---- (c) clears ---- */
struct clear_ref {
   int x0, y0, x1, y1;          /* scissor box in buffer rows (GL y = memory row in an FBO) */
   int c[4];                     /* value inside */
   int mask[4];                  /* channels written */
};

static void
fn_clear(void *arg, int x, int y, int c[4])
{
   const struct clear_ref *r = arg;
   uint8_t bg[4];
   pat_bg(x, y, bg);
   int in = x >= r->x0 && x < r->x1 && y >= r->y0 && y < r->y1;
   for (int i = 0; i < 4; i++)
      c[i] = in && r->mask[i] ? r->c[i] : bg[i];
}

static int
test_clear(struct target *tg, int ntg)
{
   int bad = 0;
   printf("(c) glClear:\n");
   for (int t = 0; t < ntg; t++) {
      struct target *T = &tg[t];
      int w = T->b->w, h = T->b->h;
      char what[160];
      p_glBindFramebuffer(GL_FRAMEBUFFER, T->fb);
      p_glViewport(0, 0, w, h);

      /* whole buffer, non-symmetric colour */
      fill(T->b, T->f, pat_bg);
      p_glDisable(GL_SCISSOR_TEST);
      p_glClearColor(0.2f, 0.4f, 0.8f, 1.0f);
      p_glClear(GL_COLOR_BUFFER_BIT);
      p_glFinish();
      gl_check("clear");
      struct clear_ref r0 = { 0, 0, w, h, { 51, 102, 204, 255 }, { 1, 1, 1, 1 } };
      snprintf(what, sizeof(what), "%s clear (0.2,0.4,0.8,1.0)", T->name);
      bad += check_rect(what, T->b, T->f, 0, 0, w, h, fn_clear, &r0, 1);

      /* scissored part */
      fill(T->b, T->f, pat_bg);
      p_glEnable(GL_SCISSOR_TEST);
      p_glScissor(37, 21, 100, 50);
      p_glClearColor(0.9f, 0.1f, 0.3f, 0.6f);
      p_glClear(GL_COLOR_BUFFER_BIT);
      p_glDisable(GL_SCISSOR_TEST);
      p_glFinish();
      gl_check("scissored clear");
      struct clear_ref r1 = { 37, 21, 137, 71, { 230, 26, 77, 153 }, { 1, 1, 1, 1 } };
      snprintf(what, sizeof(what), "%s scissored clear (0.9,0.1,0.3,0.6) at 37,21 100x50", T->name);
      bad += check_rect(what, T->b, T->f, 0, 0, w, h, fn_clear, &r1, 2);

      /* colour mask: only red and blue */
      fill(T->b, T->f, pat_bg);
      p_glColorMask(GL_TRUE, GL_FALSE, GL_TRUE, GL_FALSE);
      p_glClearColor(1.0f, 1.0f, 0.0f, 1.0f);
      p_glClear(GL_COLOR_BUFFER_BIT);
      p_glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
      p_glFinish();
      gl_check("masked clear");
      struct clear_ref r2 = { 0, 0, w, h, { 255, 0, 0, 0 }, { 1, 0, 1, 0 } };
      snprintf(what, sizeof(what), "%s clear with colour mask R+B (1,1,0,1)", T->name);
      bad += check_rect(what, T->b, T->f, 0, 0, w, h, fn_clear, &r2, 1);
   }
   return bad;
}

/* ---- (d) glReadPixels, glCopyTexImage2D ---- */
static int
test_readback(GLuint p_tex, struct target *tg, int ntg, struct target *copy_dst)
{
   int bad = 0;
   printf("(d) glReadPixels (GL_RGBA/GL_UNSIGNED_BYTE) and glCopyTexImage2D:\n");
   for (int t = 0; t < ntg; t++) {
      struct target *T = &tg[t];
      int w = T->b->w, h = T->b->h, rbad = 0, maxd = 0;
      uint8_t *px = malloc((size_t)w * h * 4);
      if (!px)
         die("malloc");
      fill(T->b, T->f, pat_bg);
      p_glBindFramebuffer(GL_FRAMEBUFFER, T->fb);
      p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
      for (int sub = 0; sub <= 1; sub++) {
         int x0 = sub ? 10 : 0, y0 = sub ? 7 : 0, rw = sub ? 50 : w, rh = sub ? 30 : h;
         memset(px, 0xcd, (size_t)w * h * 4);
         p_glReadPixels(x0, y0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, px);
         gl_check("glReadPixels");
         rbad = 0;
         maxd = 0;
         for (int y = 0; y < rh; y++)
            for (int x = 0; x < rw; x++) {
               uint8_t e[4];
               const uint8_t *g = px + ((size_t)y * rw + x) * 4;
               pat_bg(x0 + x, y0 + y, e);
               if (!T->f->alpha)
                  e[3] = 255;           /* GL: a format without alpha reads 1 */
               for (int i = 0; i < 4; i++) {
                  int d = abs((int)g[i] - e[i]);
                  if (d > maxd)
                     maxd = d;
               }
               if (memcmp(g, e, 4)) {
                  if (rbad++ < 3)
                     printf("    (%d,%d) got %u %u %u %u expected %u %u %u %u\n", x0 + x, y0 + y,
                            g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
               }
            }
         printf("  %-62s %s (max diff %d, %d px differ)\n",
                sub ? (T->f->bgr ? "glReadPixels 50x30 at 10,7 from BGRA target" :
                                   "glReadPixels 50x30 at 10,7 from RGBA/RGBX target")
                    : T->name,
                rbad ? "MISMATCH" : "ok", maxd, rbad);
         bad += rbad ? 1 : 0;
      }
      free(px);

      /* glCopyTexImage2D into an ordinary GL_RGBA texture, drawn into copy_dst */
      GLuint ct;
      char what[160];
      p_glGenTextures(1, &ct);
      p_glBindTexture(GL_TEXTURE_2D, ct);
      p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      p_glCopyTexImage2D(GL_TEXTURE_2D, 0, T->f->alpha ? GL_RGBA : GL_RGB, 0, 0, w, h, 0);
      gl_check("glCopyTexImage2D");
      p_glBindFramebuffer(GL_FRAMEBUFFER, copy_dst->fb);
      p_glViewport(0, 0, w, h);
      use_tex_program(p_tex);
      set_blend(0);
      p_glDrawArrays(GL_TRIANGLES, 0, 6);
      p_glFinish();
      gl_check("draw copied texture");
      struct expect e = { pat_bg, pat_bg, T->f->alpha, 0 };
      snprintf(what, sizeof(what), "glCopyTexImage2D(%s) from %s, drawn into %s",
               T->f->alpha ? "GL_RGBA" : "GL_RGB", T->name, copy_dst->name);
      bad += check_rect(what, copy_dst->b, copy_dst->f, 0, 0, w, h, fn_expect, &e, 1);
      p_glDeleteTextures(1, &ct);
   }
   return bad;
}

/* ---- (e) timings ---- */
struct blit_arg {
   GLuint tex;
};

static void
frame_blit(void *arg)
{
   (void)arg;
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

struct compose_arg {
   GLuint tex[4];
   int W, H;
};

/* what SurfaceFlinger draws per frame: an opaque full-screen layer, a blended
 * full-screen one and two blended bars (status bar 37 rows at the top, navigation
 * bar 64 rows at the bottom) */
static void
frame_compose(void *arg)
{
   struct compose_arg *c = arg;
   p_glViewport(0, 0, c->W, c->H);
   p_glDisable(GL_BLEND);
   p_glBindTexture(GL_TEXTURE_2D, c->tex[0]);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
   p_glEnable(GL_BLEND);
   p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
   p_glBindTexture(GL_TEXTURE_2D, c->tex[1]);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
   p_glViewport(0, c->H - 37, c->W, 37);
   p_glBindTexture(GL_TEXTURE_2D, c->tex[2]);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
   p_glViewport(0, 0, c->W, 64);
   p_glBindTexture(GL_TEXTURE_2D, c->tex[3]);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static void
fn_compose(void *arg, int x, int y, int c[4])
{
   const struct compose_arg *ca = arg;
   uint8_t l[4];
   float acc[4];
   pat_opaque(x, y, l);
   for (int i = 0; i < 4; i++)
      acc[i] = l[i];
   for (int k = 1; k <= 3; k++) {
      int ly;
      if (k == 1)
         ly = y;
      else if (k == 2) {
         if (y < ca->H - 37)
            continue;
         ly = y - (ca->H - 37);
      } else {
         if (y >= 64)
            continue;
         ly = y;
      }
      pat_layer(x, ly, l);
      for (int i = 0; i < 4; i++)
         acc[i] = l[i] + acc[i] * (255 - l[3]) / 255.0f;
   }
   for (int i = 0; i < 4; i++) {
      int v = (int)(acc[i] + 0.5f);
      c[i] = v > 255 ? 255 : v;
   }
}

static int
timings(GLuint p_tex, int n)
{
   static const int sizes[2][2] = { { 1920, 1080 }, { 1280, 720 } };
   int bad = 0;

   printf("(e) timings, %d frames each; \"finish\" = glFinish after every frame, \"batch\" = %d frames,\n"
          "    then glFinish + 1-pixel glReadPixels, all inside the timed region:\n", n, n);
   for (int si = 0; si < 2; si++) {
      int W = sizes[si][0], H = sizes[si][1];
      struct dbuf sb, db_rgba, db_bgra;
      struct target T[2];
      if (dbuf_create(&sb, W, H) || dbuf_create(&db_rgba, W, H) || dbuf_create(&db_bgra, W, H))
         return 1;
      fill(&sb, &F_ABGR, pat_src);
      EGLImageKHR simg = dbuf_image(&sb, &F_ABGR);
      if (simg == EGL_NO_IMAGE_KHR)
         return 1;
      GLuint stex = image_texture(simg);
      if (target_init(&T[0], "ABGR8888", &db_rgba, &F_ABGR, 0) ||
          target_init(&T[1], "ARGB8888", &db_bgra, &F_ARGB, 0))
         return 1;
      use_tex_program(p_tex);
      for (int t = 0; t < 2; t++)
         for (int blend = 0; blend <= 1; blend++) {
            fill(T[t].b, T[t].f, pat_bg);
            p_glBindFramebuffer(GL_FRAMEBUFFER, T[t].fb);
            p_glViewport(0, 0, W, H);
            p_glBindTexture(GL_TEXTURE_2D, stex);
            set_blend(blend);
            double fin = time_frames(n, 1, frame_blit, NULL);
            double bat = time_frames(n, 0, frame_blit, NULL);
            printf("  %dx%d ABGR8888 texture -> %s %-9s finish %6.2f ms/frame (%6.1f Mpix/s), "
                   "batch %6.2f ms/frame (%6.1f Mpix/s)\n", W, H, T[t].name,
                   blend ? "src-over" : "copy", fin, W * H / fin / 1e3, bat, W * H / bat / 1e3);
            if (!blend) {
               struct expect e = { pat_src, pat_bg, 1, 0 };
               bad += check_rect("    result after the timed copies", T[t].b, T[t].f, 0, 0, W, H,
                                 fn_expect, &e, 1);
            }
         }
      set_blend(0);

      /* composition of 4 layers (only at the full-HD size of the panel... and 720p) */
      struct dbuf L[4];
      struct compose_arg ca = { .W = W, .H = H };
      EGLImageKHR limg[4];
      const int lh[4] = { H, H, 37, 64 };
      for (int k = 0; k < 4; k++) {
         if (dbuf_create(&L[k], W, lh[k]))
            return 1;
         fill(&L[k], &F_ABGR, k ? pat_layer : pat_opaque);
         limg[k] = dbuf_image(&L[k], &F_ABGR);
         if (limg[k] == EGL_NO_IMAGE_KHR)
            return 1;
         ca.tex[k] = image_texture(limg[k]);
      }
      for (int t = 0; t < 2; t++) {
         p_glBindFramebuffer(GL_FRAMEBUFFER, T[t].fb);
         double fin = time_frames(n, 1, frame_compose, &ca);
         double bat = time_frames(n, 0, frame_compose, &ca);
         printf("  %dx%d compose 4 layers (opaque %dx%d + blended %dx%d, %dx37, %dx64) -> %s: "
                "finish %6.2f ms/frame, batch %6.2f ms/frame\n", W, H, W, H, W, H, W, W,
                T[t].name, fin, bat);
         char what[128];
         snprintf(what, sizeof(what), "    composition result in %s", T[t].name);
         bad += check_rect(what, T[t].b, T[t].f, 0, 0, W, H, fn_compose, &ca, 6);
      }
      set_blend(0);
      p_glViewport(0, 0, W, H);
      for (int k = 0; k < 4; k++) {
         p_glDeleteTextures(1, &ca.tex[k]);
         p_eglDestroyImageKHR(d_dpy, limg[k]);
         dbuf_destroy(&L[k]);
      }
      target_fini(&T[0]);
      target_fini(&T[1]);
      p_glDeleteTextures(1, &stex);
      p_eglDestroyImageKHR(d_dpy, simg);
      dbuf_destroy(&sb);
      dbuf_destroy(&db_rgba);
      dbuf_destroy(&db_bgra);
      gl_check("timing cleanup");
   }
   return bad;
}

static int
dmabuf_tests(EGLDisplay dpy, const char *dext, GLuint p_solid, GLuint p_tex, int n, const char *card)
{
   const int W = 320, H = 200;
   int bad = 0;
   (void)p_solid;

   d_dpy = dpy;
   trace = getenv("EGLT_TRACE") != NULL;
   printf("--- dma-buf tests (%s) ---\n", card);
   if (!strstr(dext, "EGL_EXT_image_dma_buf_import")) {
      printf("EGL_EXT_image_dma_buf_import not offered\n");
      return 1;
   }
   const char *gext = (const char *)p_glGetString(GL_EXTENSIONS);
   if (!gext || !strstr(gext, "GL_OES_EGL_image")) {
      printf("GL_OES_EGL_image not offered\n");
      return 1;
   }

   drm_fd = open(card, O_RDWR | O_CLOEXEC);
   if (drm_fd < 0) {
      printf("open %s: %s\n", card, strerror(errno));
      return 1;
   }
   /* Never stay DRM master: the composer owns the KMS node. If nobody held it at open(),
    * the kernel made us master - give it back at once. */
   if (ioctl(drm_fd, DRM_IOCTL_DROP_MASTER, 0) == 0)
      printf("note: %s had no master, dropped the one open() gave us\n", card);

   struct dbuf s_rgba, s_bgra, b_rgba, b_rgbx, b_bgra, b_rgba2, b_copy;
   if (dbuf_create(&s_rgba, W, H) || dbuf_create(&s_bgra, W, H) || dbuf_create(&b_rgba, W, H) ||
       dbuf_create(&b_rgbx, W, H) || dbuf_create(&b_bgra, W, H) || dbuf_create(&b_rgba2, W, H) ||
       dbuf_create(&b_copy, W, H)) {
      close(drm_fd);
      return 1;
   }
   printf("dumb buffers %dx%d: pitch %u, size %llu\n", W, H, s_rgba.pitch,
          (unsigned long long)s_rgba.size);

   struct target tg[5], tcopy;
   if (target_init(&tg[0], "ABGR8888 texture FBO", &b_rgba, &F_ABGR, 0) ||
       target_init(&tg[1], "ARGB8888 texture FBO", &b_bgra, &F_ARGB, 0) ||
       target_init(&tg[2], "XBGR8888 renderbuffer", &b_rgbx, &F_XBGR, 1) ||
       target_init(&tg[3], "ABGR8888 renderbuffer", &b_rgba2, &F_ABGR, 1) ||
       target_init(&tg[4], "XRGB8888 texture FBO", &b_copy, &F_XRGB, 0) ||
       target_init(&tcopy, "ABGR8888 (copy check)", &s_bgra, &F_ABGR, 0)) {
      bad++;
      goto out;
   }
   /* tcopy reuses s_bgra's memory, so it is set up after the sampling tests use it */
   bad += test_sample_render(p_tex, tg, 5, &s_rgba, &s_bgra);
   bad += test_clear(tg, 5);
   bad += test_readback(p_tex, tg, 5, &tcopy);
   bad += test_yuv(&tg[0]);
   for (int i = 0; i < 5; i++)
      target_fini(&tg[i]);
   target_fini(&tcopy);

   bad += timings(p_tex, n);
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   {
      double t0 = now_ms();
      evict();
      if (evict_mb)
         printf("one CPU cache eviction (%d MiB read) takes %.2f ms\n", evict_mb, now_ms() - t0);
   }

out:
   dbuf_destroy(&s_rgba);
   dbuf_destroy(&s_bgra);
   dbuf_destroy(&b_rgba);
   dbuf_destroy(&b_rgbx);
   dbuf_destroy(&b_bgra);
   dbuf_destroy(&b_rgba2);
   dbuf_destroy(&b_copy);
   close(drm_fd);
   drm_fd = -1;
   printf("--- dma-buf tests: %s ---\n", bad ? "FAILED" : "all ok");
   return bad;
}
