/* drawer_bench.h — `eglt -B`: a frame shaped like one frame of the Android 13 launcher's app
 * drawer animation, as decoded from the host1x command streams of the real launcher
 * (build/android/grate/drawer/decode.py, README "Szuflada aplikacji"):
 *   - a 128x128 layer: glClear + 3 small draws (one samples a gralloc-pitch icon buffer);
 *   - the 1920x1080 window buffer (dma-buf, as from gralloc): glClear, 3 full-screen textured
 *     blended draws (cached hwui layers);
 *   - 5 icons from 80x80 dma-bufs with a 512-byte pitch (sampled through 2D copies), each
 *     followed by a draw of the small layer, then 4 small untextured draws;
 *   - glFlush at the end of the frame (makes every icon copy stale, as eglSwapBuffers does).
 * Prints ms/frame for that frame and for the same frame without the full-screen draws (what is
 * left is mostly per-job overhead), and an FNV-1a hash of the window after a fixed frame: the
 * hash has to be the same with every driver build and setting (GRATE_2D_QUEUE=0 / default). */

#define DB_W 1920
#define DB_H 1080
#define DB_NICON 5

/* EGLT_CPU_US=n: n microseconds of CPU work before each draw (the app's own work: hwui and
 * Skia spend about that much per draw in the launcher) */
static int db_cpu_us;

static void
db_cpu_work(void)
{
   if (!db_cpu_us)
      return;
   double end = now_ms() + db_cpu_us / 1000.0;
   while (now_ms() < end)
      ;
}

static void
db_rect(int tw, int th, float x0, float y0, float x1, float y1, int tex)
{
   db_cpu_work();
   float X0 = x0 / tw * 2 - 1, X1 = x1 / tw * 2 - 1, Y0 = y0 / th * 2 - 1, Y1 = y1 / th * 2 - 1;
   float v[24] = {
      X0, Y0, 0, 0,   X1, Y0, 1, 0,   X0, Y1, 0, 1,
      X0, Y1, 0, 1,   X1, Y0, 1, 0,   X1, Y1, 1, 1,
   };
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glEnableVertexAttribArray(0);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v);
   if (tex) {
      p_glEnableVertexAttribArray(1);
      p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
   } else
      p_glDisableVertexAttribArray(1);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static GLuint
db_gl_texture(int w, int h, int seed)
{
   uint8_t *px = malloc((size_t)w * h * 4);
   for (int y = 0; y < h; y++)
      for (int x = 0; x < w; x++) {
         uint8_t *p = px + ((size_t)y * w + x) * 4;
         p[0] = (x * 7 + seed * 40) & 0xff;
         p[1] = (y * 5 + seed * 70) & 0xff;
         p[2] = ((x ^ y) + seed * 20) & 0xff;
         p[3] = 128 + ((x + y + seed) & 0x7f);
         /* premultiplied, as hwui keeps its layers */
         for (int c = 0; c < 3; c++)
            p[c] = p[c] * p[3] / 255;
      }
   GLuint t;
   p_glGenTextures(1, &t);
   p_glBindTexture(GL_TEXTURE_2D, t);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
   free(px);
   return t;
}

struct db_state {
   GLuint p_solid, p_tex;
   GLint u_color;
   GLuint big[3];          /* cached full-screen layers */
   GLuint small_tex, small_fb, small_rt;   /* 128x128 layer */
   struct dbuf icon_b[DB_NICON];
   EGLImageKHR icon_img[DB_NICON];
   GLuint icon_tex[DB_NICON];
   struct dbuf win_b[3];
   struct target win[3];
};

static void
db_frame(struct db_state *s, int f, int full)
{
   struct target *w = &s->win[f % 3];

   /* 1. the small layer */
   p_glBindFramebuffer(GL_FRAMEBUFFER, s->small_fb);
   p_glViewport(0, 0, 128, 128);
   p_glDisable(GL_BLEND);
   p_glClearColor(0, 0, 0, 0);
   p_glClear(GL_COLOR_BUFFER_BIT);
   p_glUseProgram(s->p_solid);
   p_glUniform4f(s->u_color, 0.2f, 0.4f, 0.6f, 1.0f);
   db_rect(128, 128, 8, 8, 120, 120, 0);
   p_glEnable(GL_BLEND);
   p_glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
   p_glUseProgram(s->p_tex);
   p_glBindTexture(GL_TEXTURE_2D, s->small_tex);
   db_rect(128, 128, 0, 0, 128, 128, 1);
   p_glBindTexture(GL_TEXTURE_2D, s->icon_tex[0]);
   db_rect(128, 128, 24, 24, 104, 104, 1);

   /* 2. the window */
   p_glBindFramebuffer(GL_FRAMEBUFFER, w->fb);
   p_glViewport(0, 0, DB_W, DB_H);
   p_glClear(GL_COLOR_BUFFER_BIT);
   if (full)
      for (int i = 0; i < 3; i++) {
         p_glBindTexture(GL_TEXTURE_2D, s->big[i]);
         db_rect(DB_W, DB_H, 0, 0, DB_W, DB_H, 1);
      }

   /* 3. icons, each with a draw of the small layer */
   for (int i = 0; i < DB_NICON; i++) {
      float x = 200 + i * 300, y = 300 + (f % 7) * 10;
      p_glBindTexture(GL_TEXTURE_2D, s->icon_tex[i]);
      db_rect(DB_W, DB_H, x, y, x + 80, y + 80, 1);
      p_glBindTexture(GL_TEXTURE_2D, s->small_rt);
      db_rect(DB_W, DB_H, x - 20, y + 100, x + 108, y + 228, 1);
   }
   /* 4. small untextured draws (labels, the panel's handle) */
   p_glUseProgram(s->p_solid);
   for (int i = 0; i < 4; i++) {
      p_glUniform4f(s->u_color, 0.5f, 0.5f, 0.5f, 0.5f);
      db_rect(DB_W, DB_H, 100 + i * 400, 700, 300 + i * 400, 730, 0);
   }
   p_glFlush();
}

static int
drawer_bench(GLuint p_solid, GLuint p_tex, int frames)
{
   struct db_state s;
   memset(&s, 0, sizeof(s));
   db_cpu_us = getenv("EGLT_CPU_US") ? atoi(getenv("EGLT_CPU_US")) : 0;
   if (db_cpu_us)
      printf("  %d us of CPU work before each draw (EGLT_CPU_US)\n", db_cpu_us);
   s.p_solid = p_solid;
   s.p_tex = p_tex;
   s.u_color = p_glGetUniformLocation(p_solid, "color");
   p_glUseProgram(p_tex);
   p_glUniform1i(p_glGetUniformLocation(p_tex, "s"), 0);
   p_glActiveTexture(GL_TEXTURE0);

   for (int i = 0; i < 3; i++)
      s.big[i] = db_gl_texture(DB_W, DB_H, i);
   s.small_tex = db_gl_texture(128, 128, 5);

   /* the small layer: a GL texture FBO */
   p_glGenTextures(1, &s.small_rt);
   p_glBindTexture(GL_TEXTURE_2D, s.small_rt);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 128, 128, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
   p_glGenFramebuffers(1, &s.small_fb);
   p_glBindFramebuffer(GL_FRAMEBUFFER, s.small_fb);
   p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s.small_rt, 0);

   /* icons: 80x80 in buffers 128 pixels wide (pitch 512, as gralloc allocates them) */
   for (int i = 0; i < DB_NICON; i++) {
      struct dbuf *b = &s.icon_b[i];
      if (dbuf_create(b, 128, 80))
         return 1;
      b->w = 80;
      CPU_BEGIN(b);
      for (int y = 0; y < 80; y++)
         for (int x = 0; x < 80; x++) {
            uint8_t *p = b->map + (size_t)y * b->pitch + x * 4;
            int in = (x - 40) * (x - 40) + (y - 40) * (y - 40) < 38 * 38;
            p[3] = in ? 255 : 0;
            p[0] = in ? (x * 3 + i * 50) & 0xff : 0;
            p[1] = in ? (y * 3 + i * 30) & 0xff : 0;
            p[2] = in ? (i * 60) & 0xff : 0;
         }
      CPU_END(b);
      s.icon_img[i] = dbuf_image(b, &F_ABGR);
      if (s.icon_img[i] == EGL_NO_IMAGE_KHR)
         return 1;
      s.icon_tex[i] = image_texture(s.icon_img[i]);
   }
   /* three window buffers, as a BufferQueue rotates them */
   for (int i = 0; i < 3; i++) {
      if (dbuf_create(&s.win_b[i], DB_W, DB_H) ||
          target_init(&s.win[i], "window", &s.win_b[i], &F_ABGR, 0))
         return 1;
   }
   gl_check("drawer bench setup");

   for (int full = 1; full >= 0; full--) {
      db_frame(&s, 0, full);   /* warm-up: programs, copies */
      p_glFinish();
      double t0 = now_ms();
      for (int f = 0; f < frames; f++)
         db_frame(&s, f, full);
      p_glFinish();
      double ms = (now_ms() - t0) / frames;
      printf("  drawer-like frame%s: %.2f ms/frame (%d frames)\n",
             full ? " (3 full-screen layers)" : " without the full-screen layers", ms, frames);
   }

   /* the window clear on its own: the 2D unit's fill (glClear) against an opaque quad */
   {
      struct target *w = &s.win[0];
      p_glBindFramebuffer(GL_FRAMEBUFFER, w->fb);
      p_glViewport(0, 0, DB_W, DB_H);
      p_glDisable(GL_BLEND);
      p_glUseProgram(s.p_solid);
      p_glUniform4f(s.u_color, 0.1f, 0.2f, 0.3f, 0.0f);
      for (int k = 0; k < 2; k++) {
         p_glFinish();
         double t0 = now_ms();
         for (int f = 0; f < frames; f++) {
            if (k)
               db_rect(DB_W, DB_H, 0, 0, DB_W, DB_H, 0);
            else
               p_glClear(GL_COLOR_BUFFER_BIT);
            p_glFlush();
         }
         p_glFinish();
         printf("  1920x1080 window clear by %s: %.2f ms\n", k ? "an opaque quad (3D)" : "glClear (2D fill)",
                (now_ms() - t0) / frames);
      }
   }

   /* a fixed frame, then the window's bytes */
   db_frame(&s, 0, 1);
   p_glFinish();
   struct dbuf *b = &s.win_b[0];
   CPU_BEGIN(b);
   uint32_t h = 2166136261u;
   for (int y = 0; y < DB_H; y++)
      for (int x = 0; x < DB_W * 4; x++)
         h = (h ^ b->map[(size_t)y * b->pitch + x]) * 16777619u;
   CPU_END(b);
   printf("  drawer-like frame: window hash %08x\n", h);
   gl_check("drawer bench");

   for (int i = 0; i < 3; i++) {
      target_fini(&s.win[i]);
      dbuf_destroy(&s.win_b[i]);
   }
   for (int i = 0; i < DB_NICON; i++) {
      p_glDeleteTextures(1, &s.icon_tex[i]);
      p_eglDestroyImageKHR(d_dpy, s.icon_img[i]);
      dbuf_destroy(&s.icon_b[i]);
   }
   p_glDeleteFramebuffers(1, &s.small_fb);
   p_glDeleteTextures(1, &s.small_rt);
   p_glDeleteTextures(1, &s.small_tex);
   p_glDeleteTextures(3, s.big);
   gl_check("drawer bench cleanup");
   return 0;
}

static int
drawer_bench_open(EGLDisplay dpy, GLuint p_solid, GLuint p_tex, int frames, const char *card)
{
   d_dpy = dpy;
   drm_fd = open(card, O_RDWR | O_CLOEXEC);
   if (drm_fd < 0) {
      printf("open %s: %s\n", card, strerror(errno));
      return 1;
   }
   ioctl(drm_fd, DRM_IOCTL_DROP_MASTER, 0);
   int bad = drawer_bench(p_solid, p_tex, frames);
   close(drm_fd);
   drm_fd = -1;
   return bad;
}
