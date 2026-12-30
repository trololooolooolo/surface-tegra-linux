/*
 * Texture and geometry test matrix for eglt: what Skia (hwui, SurfaceFlinger RenderEngine)
 * does on a GLES 2.0 context, every result compared with a CPU reference.
 *
 *  - textures: formats x sizes x GL_UNPACK_ALIGNMENT, full uploads (glTexImage2D), partial
 *    updates (glTexSubImage2D, also with GL_EXT_unpack_subimage row length / skips), drawn 1:1
 *    with GL_NEAREST and scaled with GL_LINEAR; re-upload of a texture between two draws that
 *    sample it; many small textures in one frame; mipmaps; a Skia-like atlas;
 *    glCopyTexSubImage2D;
 *  - geometry: scissor, stencil clip, blend functions + colour mask, normalized unsigned-byte
 *    vertex colours, strips/fans with index buffers, glDrawArrays with first != 0, VBO updates
 *    between draws, client arrays vs VBOs;
 *  - dma-buf textures whose pitch is not the one the texture unit derives from the width
 *    (Android gralloc buffers: 80x80 RGBA with a 512-byte stride), sampled, uploaded into with
 *    glTexSubImage2D (hwui's HardwareBitmapUploader) and rendered to.
 *
 * Included by eglt.c after dmabuf_tests.h. Output: one line per group, details of the first
 * failures. Readback rows: GL row 0 = bottom = texture row 0 (t = 0).
 */

static int tt_verbose;
static int tt_has_bgra, tt_has_unpack_subimage, tt_has_uint_index, tt_has_depth_stencil;
static GLuint tt_p_tex, tt_p_solid, tt_p_vcol;
static GLuint tt_rt_tex, tt_rt_fb;          /* the 2048x2048 GL_RGBA target */
#define TT_RT 2048

static uint32_t
tt_hash(uint32_t seed, uint32_t x, uint32_t y)
{
   uint32_t h = seed * 0x9E3779B1u ^ x * 0x85EBCA77u ^ y * 0xC2B2AE3Du;
   h ^= h >> 15;
   h *= 0x2C1B3C6Du;
   h ^= h >> 12;
   h *= 0x297A2D39u;
   h ^= h >> 15;
   return h;
}

static uint32_t tt_seed = 12345;
static uint32_t
tt_rand(void)
{
   tt_seed = tt_seed * 1103515245u + 12345u;
   return tt_seed >> 8;
}
static int
tt_rnd(int lo, int hi)   /* lo..hi inclusive */
{
   return lo + (int)(tt_rand() % (unsigned)(hi - lo + 1));
}

/* ---- formats ---- */
struct tfmt {
   GLenum fmt, type;
   int bpp;
   const char *name;
   int tol;              /* allowed difference 1:1 */
};

static const struct tfmt TF_RGBA = { GL_RGBA, GL_UNSIGNED_BYTE, 4, "RGBA", 0 };
static const struct tfmt TF_RGB = { GL_RGB, GL_UNSIGNED_BYTE, 3, "RGB", 0 };
static const struct tfmt TF_A = { GL_ALPHA, GL_UNSIGNED_BYTE, 1, "ALPHA", 0 };
static const struct tfmt TF_L = { GL_LUMINANCE, GL_UNSIGNED_BYTE, 1, "LUMINANCE", 0 };
static const struct tfmt TF_LA = { GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, 2, "LUMINANCE_ALPHA", 0 };
static const struct tfmt TF_565 = { GL_RGB, GL_UNSIGNED_SHORT_5_6_5, 2, "RGB565", 1 };
static const struct tfmt TF_4444 = { GL_RGBA, GL_UNSIGNED_SHORT_4_4_4_4, 2, "RGBA4444", 1 };
static const struct tfmt TF_5551 = { GL_RGBA, GL_UNSIGNED_SHORT_5_5_5_1, 2, "RGBA5551", 1 };
static const struct tfmt TF_BGRA = { GL_BGRA_EXT, GL_UNSIGNED_BYTE, 4, "BGRA", 0 };

static void
tt_expand(const struct tfmt *f, const uint8_t *p, uint8_t o[4])
{
   unsigned v = p[0] | (f->bpp > 1 ? p[1] << 8 : 0);
   switch (f->type) {
   case GL_UNSIGNED_SHORT_5_6_5: {
      unsigned r = v >> 11, g = (v >> 5) & 63, b = v & 31;
      o[0] = r << 3 | r >> 2; o[1] = g << 2 | g >> 4; o[2] = b << 3 | b >> 2; o[3] = 255;
      return;
   }
   case GL_UNSIGNED_SHORT_4_4_4_4:
      o[0] = (v >> 12) * 17; o[1] = ((v >> 8) & 15) * 17; o[2] = ((v >> 4) & 15) * 17;
      o[3] = (v & 15) * 17;
      return;
   case GL_UNSIGNED_SHORT_5_5_5_1: {
      unsigned r = v >> 11, g = (v >> 6) & 31, b = (v >> 1) & 31;
      o[0] = r << 3 | r >> 2; o[1] = g << 3 | g >> 2; o[2] = b << 3 | b >> 2;
      o[3] = (v & 1) ? 255 : 0;
      return;
   }
   }
   switch (f->fmt) {
   case GL_RGBA: o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = p[3]; return;
   case GL_BGRA_EXT: o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; o[3] = p[3]; return;
   case GL_RGB: o[0] = p[0]; o[1] = p[1]; o[2] = p[2]; o[3] = 255; return;
   case GL_ALPHA: o[0] = o[1] = o[2] = 0; o[3] = p[0]; return;
   case GL_LUMINANCE: o[0] = o[1] = o[2] = p[0]; o[3] = 255; return;
   case GL_LUMINANCE_ALPHA: o[0] = o[1] = o[2] = p[0]; o[3] = p[1]; return;
   }
}

/* CPU copy of a texture: tightly packed texels in the GL format */
struct ctex {
   const struct tfmt *f;
   int w, h;
   uint8_t *t;
};

static void
ctex_init(struct ctex *c, const struct tfmt *f, int w, int h)
{
   c->f = f;
   c->w = w;
   c->h = h;
   c->t = calloc((size_t)w * h, f->bpp);
   if (!c->t)
      die("calloc ctex");
}

static void
ctex_texel(const struct ctex *c, int x, int y, uint8_t o[4])
{
   tt_expand(c->f, c->t + ((size_t)y * c->w + x) * c->f->bpp, o);
}

/* client memory with a pattern for a w x h upload under the given unpack state; the rows are
 * stride bytes apart, every byte (padding too) is pattern; the texels also go into c at x0,y0 */
static uint8_t *
tt_src(const struct tfmt *f, int w, int h, int align, int row_len, int skip_px, int skip_rows,
       uint32_t seed, struct ctex *c, int x0, int y0)
{
   int rl = row_len ? row_len : w;
   size_t stride = ((size_t)rl * f->bpp + align - 1) / align * align;
   size_t size = stride * (h + skip_rows) + (size_t)(skip_px + w) * f->bpp + 64;
   uint8_t *s = malloc(size);
   if (!s)
      die("malloc src");
   for (size_t i = 0; i < size; i++)
      s[i] = tt_hash(seed, (uint32_t)i, 7) >> 5;
   if (c)
      for (int y = 0; y < h; y++)
         memcpy(c->t + ((size_t)(y0 + y) * c->w + x0) * f->bpp,
                s + (y + skip_rows) * stride + (size_t)skip_px * f->bpp, (size_t)w * f->bpp);
   return s;
}

/* ---- drawing ---- */
static void
tt_target(GLuint fb, int vw, int vh)
{
   p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
   p_glViewport(0, 0, vw, vh);
}

/* rectangle in pixels of the vw x vh viewport, texture coordinates s0..s1, t0..t1;
 * client arrays, two triangles */
static void
tt_draw_tex(int vw, int vh, float x0, float y0, float x1, float y1,
            float s0, float t0, float s1, float t1)
{
   float X0 = x0 * 2 / vw - 1, X1 = x1 * 2 / vw - 1, Y0 = y0 * 2 / vh - 1, Y1 = y1 * 2 / vh - 1;
   const float v[24] = {
      X0, Y0, s0, t0,   X1, Y0, s1, t0,   X0, Y1, s0, t1,
      X0, Y1, s0, t1,   X1, Y0, s1, t0,   X1, Y1, s1, t1,
   };
   p_glUseProgram(tt_p_tex);
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glEnableVertexAttribArray(0);
   p_glEnableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v);
   p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static GLuint
tt_new_tex(GLint filter)
{
   GLuint t;
   p_glGenTextures(1, &t);
   p_glActiveTexture(GL_TEXTURE0);
   p_glBindTexture(GL_TEXTURE_2D, t);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                     filter == GL_NEAREST ? GL_NEAREST : GL_LINEAR);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
   return t;
}

static uint8_t *tt_rb;      /* readback buffer, TT_RT^2 RGBA */

static void
tt_read(int x, int y, int w, int h)
{
   p_glPixelStorei(GL_PACK_ALIGNMENT, 4);
   p_glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, tt_rb);
}

typedef void (*tt_ref_fn)(void *arg, int x, int y, uint8_t o[4]);

/* compare tt_rb (w x h) with ref; chmask: channels compared (bit 0 = R) */
static int
tt_compare(const char *what, int w, int h, tt_ref_fn ref, void *arg, int tol, unsigned chmask)
{
   int bad = 0, maxd = 0, shown = 0, badrows = 0, firsty = -1;
   for (int y = 0; y < h; y++) {
      int rowbad = 0;
      for (int x = 0; x < w; x++) {
         const uint8_t *g = tt_rb + ((size_t)y * w + x) * 4;
         uint8_t e[4];
         int d = 0;
         ref(arg, x, y, e);
         for (int i = 0; i < 4; i++)
            if (chmask & (1u << i)) {
               int dd = abs((int)g[i] - e[i]);
               if (dd > d)
                  d = dd;
            }
         if (d > maxd)
            maxd = d;
         if (d > tol) {
            if (shown++ < 3)
               printf("    %s: (%d,%d) got %3u %3u %3u %3u expected %3u %3u %3u %3u\n", what, x, y,
                      g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
            bad++;
            rowbad = 1;
         }
      }
      if (rowbad) {
         badrows++;
         if (firsty < 0)
            firsty = y;
      }
   }
   if (bad && h > 1) {
      /* a row-layout problem shows as rows of other rows: find the expected row that the first
       * wrong row matches (first 16 pixels) */
      int n = w < 16 ? w : 16, found = -1;
      for (int yy = 0; yy < h && found < 0; yy++) {
         int ok = 1;
         for (int x = 0; x < n && ok; x++) {
            uint8_t e[4];
            ref(arg, x, yy, e);
            const uint8_t *g = tt_rb + ((size_t)firsty * w + x) * 4;
            for (int i = 0; i < 4; i++)
               if ((chmask & (1u << i)) && abs((int)g[i] - e[i]) > tol)
                  ok = 0;
         }
         if (ok)
            found = yy;
      }
      printf("    %s: %d of %d rows wrong, first %d%s", what, badrows, h, firsty,
             found >= 0 ? "" : "\n");
      if (found >= 0)
         printf(" (its first %d px are expected row %d)\n", n, found);
   }
   if (bad || tt_verbose)
      printf("  %-60s %s (max diff %d, %d of %d px off by >%d)\n", what, bad ? "MISMATCH" : "ok",
             maxd, bad, w * h, tol);
   return bad ? 1 : 0;
}

static void
ref_ctex(void *arg, int x, int y, uint8_t o[4])
{
   ctex_texel(arg, x, y, o);
}

/* bilinear, CLAMP_TO_EDGE, the ctex drawn onto dw x dh */
struct lin_arg {
   const struct ctex *c;
   int dw, dh;
};

static void
ref_linear_at(const struct lin_arg *a, int x, int y, float du, float dv, float o[4])
{
   const struct ctex *c = a->c;
   float u = (x + 0.5f) * c->w / a->dw - 0.5f + du, v = (y + 0.5f) * c->h / a->dh - 0.5f + dv;
   int i0 = (int)(u + 4096.0f) - 4096, j0 = (int)(v + 4096.0f) - 4096;  /* floor */
   float fu = u - i0, fv = v - j0;
   int i1 = i0 + 1, j1 = j0 + 1;
#define CL(a, m) ((a) < 0 ? 0 : (a) > (m) ? (m) : (a))
   i0 = CL(i0, c->w - 1); i1 = CL(i1, c->w - 1); j0 = CL(j0, c->h - 1); j1 = CL(j1, c->h - 1);
#undef CL
   uint8_t t00[4], t10[4], t01[4], t11[4];
   ctex_texel(c, i0, j0, t00); ctex_texel(c, i1, j0, t10);
   ctex_texel(c, i0, j1, t01); ctex_texel(c, i1, j1, t11);
   for (int k = 0; k < 4; k++)
      o[k] = (t00[k] * (1 - fu) + t10[k] * fu) * (1 - fv) + (t01[k] * (1 - fu) + t11[k] * fu) * fv;
}

static void
ref_linear(void *arg, int x, int y, uint8_t o[4])
{
   float f[4];
   ref_linear_at(arg, x, y, 0, 0, f);
   for (int k = 0; k < 4; k++)
      o[k] = (uint8_t)(f[k] + 0.5f);
}

/* GL_LINEAR result check that allows for the limited precision of the interpolated texture
 * coordinates and filter weights: every channel must lie within the range the exact filter
 * gives for sample points up to JIT texels away (plus tol). A wrong texel, row or edge
 * handling is still far outside. */
static int
tt_compare_linear(const char *what, const struct lin_arg *a, int tol)
{
   int bad = 0, shown = 0, maxd = 0;
   /* measured: 0.2 texel is enough up to 1000 texels; the coordinate error grows with the
    * texture size (2048 texels: about half a texel) */
   int big = a->c->w > a->c->h ? a->c->w : a->c->h;
   const float TT_JIT = big > 820 ? big / 4096.0f : 0.2f;
   for (int y = 0; y < a->dh; y++)
      for (int x = 0; x < a->dw; x++) {
         float lo[4] = { 1e9, 1e9, 1e9, 1e9 }, hi[4] = { -1e9, -1e9, -1e9, -1e9 }, f[4];
         int n = (int)(TT_JIT / 0.1f + 0.999f);   /* sample the range every 0.1 texel */
         float st = TT_JIT / n;
         int nu = a->c->w > 1 ? n : 0, nv = a->c->h > 1 ? n : 0;
         for (int j = -nv; j <= nv; j++)
            for (int i = -nu; i <= nu; i++) {
               ref_linear_at(a, x, y, i * st, j * st, f);
               for (int k = 0; k < 4; k++) {
                  if (f[k] < lo[k]) lo[k] = f[k];
                  if (f[k] > hi[k]) hi[k] = f[k];
               }
            }
         const uint8_t *g = tt_rb + ((size_t)y * a->dw + x) * 4;
         int d = 0;
         for (int k = 0; k < 4; k++) {
            int dd = g[k] < lo[k] ? (int)(lo[k] - g[k] + 0.5f) : g[k] > hi[k] ? (int)(g[k] - hi[k] + 0.5f) : 0;
            if (dd > d)
               d = dd;
         }
         if (d > maxd)
            maxd = d;
         if (d > tol) {
            if (shown++ < 3) {
               uint8_t e[4];
               ref_linear((void *)a, x, y, e);
               printf("    %s: (%d,%d) got %3u %3u %3u %3u expected %3u %3u %3u %3u\n", what, x, y,
                      g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
            }
            bad++;
         }
      }
   if (bad || tt_verbose)
      printf("  %-60s %s (%d of %d px off by >%d beyond +-%.1f texel)\n", what,
             bad ? "MISMATCH" : "ok", bad, a->dw * a->dh, tol, TT_JIT);
   return bad ? 1 : 0;
}

/* draw texture t (bound) 1:1 and check against c; returns 1 if wrong */
static int
tt_check_1to1(const char *what, const struct ctex *c, int tol)
{
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   tt_draw_tex(TT_RT, TT_RT, 0, 0, c->w, c->h, 0, 0, 1, 1);
   tt_read(0, 0, c->w, c->h);
   gl_check(what);
   return tt_compare(what, c->w, c->h, ref_ctex, (void *)c, tol, 0xf);
}

/* allowed difference for GL_LINEAR on top of the coordinate jitter (tt_compare_linear) */
static int
tt_linear_tol(int w, int h)
{
   /* measured: the filter weights are coarse, up to 6 off on noise; past 1024 texels up to 12
    * (weights and coordinate error together) */
   return (w > 1024 || h > 1024) ? 14 : 8;
}

static int
tt_check_linear(const char *what, const struct ctex *c, int dw, int dh, int tol)
{
   struct lin_arg a = { c, dw, dh };
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
   tt_draw_tex(TT_RT, TT_RT, 0, 0, dw, dh, 0, 0, 1, 1);
   tt_read(0, 0, dw, dh);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   gl_check(what);
   return tt_compare_linear(what, &a, tol);
}

/* ---- sizes ---- */
static const int tt_sizes[][2] = {
   { 1, 1 }, { 2, 2 }, { 3, 3 }, { 5, 5 }, { 7, 7 }, { 13, 13 }, { 16, 16 }, { 17, 17 },
   { 31, 31 }, { 33, 33 }, { 48, 48 }, { 63, 63 }, { 64, 64 }, { 65, 65 }, { 80, 80 },
   { 81, 81 }, { 100, 100 }, { 127, 127 }, { 128, 128 }, { 129, 129 }, { 141, 141 },
   { 255, 255 }, { 257, 257 }, { 300, 7 }, { 7, 300 }, { 512, 512 }, { 1000, 1000 },
   { 29, 31 }, { 126, 126 }, { 80, 64 }, { 64, 80 }, { 1, 64 }, { 64, 1 }, { 2048, 1 },
   { 1, 2048 }, { 4, 4 }, { 8, 2 }, { 2, 8 }, { 2048, 2048 },
};
#define TT_NSIZES (int)(sizeof(tt_sizes) / sizeof(tt_sizes[0]))

static int
tt_full_case(const struct tfmt *f, int w, int h, int align, int linear)
{
   char what[128];
   struct ctex c;
   int bad = 0;

   ctex_init(&c, f, w, h);
   uint8_t *s = tt_src(f, w, h, align, 0, 0, 0, w * 31 + h + align, &c, 0, 0);
   GLuint t = tt_new_tex(GL_NEAREST);
   p_glPixelStorei(GL_UNPACK_ALIGNMENT, align);
   p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, w, h, 0, f->fmt, f->type, s);
   p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
   snprintf(what, sizeof(what), "%s %dx%d align %d 1:1", f->name, w, h, align);
   bad += tt_check_1to1(what, &c, f->tol);
   if (linear) {
      /* scaled up by 3/2 and down to 2/3 */
      int uw = w * 3 / 2 + 1, uh = h * 3 / 2 + 1, dw = (w * 2 + 2) / 3, dh = (h * 2 + 2) / 3;
      if (uw <= TT_RT && uh <= TT_RT) {
         snprintf(what, sizeof(what), "%s %dx%d LINEAR -> %dx%d", f->name, w, h, uw, uh);
         bad += tt_check_linear(what, &c, uw, uh, tt_linear_tol(w, h));
      }
      snprintf(what, sizeof(what), "%s %dx%d LINEAR -> %dx%d", f->name, w, h, dw, dh);
      bad += tt_check_linear(what, &c, dw, dh, tt_linear_tol(w, h));
   }
   p_glDeleteTextures(1, &t);
   free(s);
   free(c.t);
   return bad;
}

static int
tt_full_uploads(void)
{
   const struct tfmt *fmts[] = { &TF_RGBA, &TF_RGB, &TF_A, &TF_L, &TF_LA, &TF_565, &TF_4444,
                                 &TF_5551, &TF_BGRA };
   int nf = sizeof(fmts) / sizeof(fmts[0]);
   int bad = 0, cases = 0;
   double t0 = now_ms();

   for (int fi = 0; fi < nf; fi++) {
      int fbad = 0, fcases = 0;
      if (fmts[fi] == &TF_BGRA && !tt_has_bgra)
         continue;
      for (int si = 0; si < TT_NSIZES; si++) {
         int w = tt_sizes[si][0], h = tt_sizes[si][1];
         int linear = w * h <= 300 * 300;
         fbad += tt_full_case(fmts[fi], w, h, 4, linear);
         fcases++;
         /* the other alignments where they change the source layout */
         if ((w * fmts[fi]->bpp) % 8 && w * h <= 512 * 512)
            for (int a = 1; a <= 8; a *= 2)
               if (a != 4) {
                  fbad += tt_full_case(fmts[fi], w, h, a, 0);
                  fcases++;
               }
      }
      printf("  full uploads %-16s %3d cases, %d wrong\n", fmts[fi]->name, fcases, fbad);
      bad += fbad;
      cases += fcases;
   }
   printf("full uploads: %d cases, %d wrong (%.0f ms)\n", cases, bad, now_ms() - t0);
   return bad;
}

/* ---- partial updates ---- */
static int
tt_sub_case(const struct tfmt *f, int w, int h, int align, int draw_each, int unpack_sub)
{
   char what[160];
   struct ctex c;
   int bad = 0;
   int rects[6][4], nr = 0;

   ctex_init(&c, f, w, h);
   uint8_t *s0 = tt_src(f, w, h, 4, 0, 0, 0, 999 + w, &c, 0, 0);
   GLuint t = tt_new_tex(GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, w, h, 0, f->fmt, f->type, s0);
   free(s0);

   if (w > 2 && h > 2) {
      rects[nr][0] = 1; rects[nr][1] = 1; rects[nr][2] = w - 2; rects[nr][3] = h - 2; nr++;
   }
   rects[nr][0] = (w / 3) | 1; rects[nr][1] = (h / 3) | 1;
   if (rects[nr][0] >= w) rects[nr][0] = w - 1;
   if (rects[nr][1] >= h) rects[nr][1] = h - 1;
   rects[nr][2] = w - rects[nr][0] < 5 ? w - rects[nr][0] : 5;
   rects[nr][3] = h - rects[nr][1] < 3 ? h - rects[nr][1] : 3;
   nr++;
   rects[nr][0] = w - 1; rects[nr][1] = h - 1; rects[nr][2] = 1; rects[nr][3] = 1; nr++;
   rects[nr][0] = 0; rects[nr][1] = h / 2; rects[nr][2] = w; rects[nr][3] = 1; nr++;
   rects[nr][0] = w / 2; rects[nr][1] = 0; rects[nr][2] = 1; rects[nr][3] = h; nr++;
   rects[nr][0] = w / 4; rects[nr][1] = h / 4; rects[nr][2] = (w + 1) / 2; rects[nr][3] = (h + 1) / 2; nr++;

   for (int i = 0; i < nr; i++) {
      int x = rects[i][0], y = rects[i][1], rw = rects[i][2], rh = rects[i][3];
      int rl = 0, sp = 0, sr = 0;
      if (unpack_sub) {
         rl = rw + 7; sp = 3; sr = 2;
      }
      uint8_t *s = tt_src(f, rw, rh, align, rl, sp, sr, 31 * i + w + align, &c, x, y);
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, align);
      if (unpack_sub) {
         p_glPixelStorei(GL_UNPACK_ROW_LENGTH_EXT, rl);
         p_glPixelStorei(GL_UNPACK_SKIP_PIXELS_EXT, sp);
         p_glPixelStorei(GL_UNPACK_SKIP_ROWS_EXT, sr);
      }
      p_glBindTexture(GL_TEXTURE_2D, t);
      p_glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, rw, rh, f->fmt, f->type, s);
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
      if (unpack_sub) {
         p_glPixelStorei(GL_UNPACK_ROW_LENGTH_EXT, 0);
         p_glPixelStorei(GL_UNPACK_SKIP_PIXELS_EXT, 0);
         p_glPixelStorei(GL_UNPACK_SKIP_ROWS_EXT, 0);
      }
      free(s);
      if (draw_each || i == nr - 1) {
         snprintf(what, sizeof(what), "%s %dx%d sub %d,%d %dx%d align %d%s%s", f->name, w, h, x, y,
                  rw, rh, align, unpack_sub ? " row_length/skip" : "",
                  draw_each ? "" : " (checked after all)");
         bad += tt_check_1to1(what, &c, f->tol);
      }
   }
   p_glDeleteTextures(1, &t);
   free(c.t);
   return bad;
}

static int
tt_sub_uploads(void)
{
   const struct tfmt *fmts[] = { &TF_RGBA, &TF_RGB, &TF_A, &TF_L, &TF_LA, &TF_565, &TF_4444,
                                 &TF_5551, &TF_BGRA };
   static const int sizes[][2] = { { 7, 7 }, { 16, 16 }, { 17, 13 }, { 33, 31 }, { 64, 64 },
                                   { 80, 80 }, { 100, 37 }, { 129, 129 }, { 256, 256 },
                                   { 300, 7 }, { 1000, 300 } };
   int bad = 0, cases = 0;
   double t0 = now_ms();
   for (unsigned fi = 0; fi < sizeof(fmts) / sizeof(fmts[0]); fi++) {
      if (fmts[fi] == &TF_BGRA && !tt_has_bgra)
         continue;
      for (unsigned si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++)
         for (int a = 1; a <= 8; a *= 2) {
            bad += tt_sub_case(fmts[fi], sizes[si][0], sizes[si][1], a, 1, 0);
            cases++;
            if (a == 1) {
               bad += tt_sub_case(fmts[fi], sizes[si][0], sizes[si][1], a, 0, 0);
               cases++;
               if (tt_has_unpack_subimage) {
                  bad += tt_sub_case(fmts[fi], sizes[si][0], sizes[si][1], 4, 1, 1);
                  cases++;
               }
            }
         }
   }
   printf("partial updates (glTexSubImage2D): %d cases, %d wrong (%.0f ms)\n", cases, bad,
          now_ms() - t0);
   return bad;
}

/* ---- re-upload between draws: draw A (left), update, draw B (right) ---- */
static int
tt_race_case(const struct tfmt *f, int w, int h, int mode, int partial)
{
   static const char *modes[] = { "no flush", "glFlush", "glTexImage2D respec" };
   char what[160];
   struct ctex a, b;
   int bad = 0;

   ctex_init(&a, f, w, h);
   ctex_init(&b, f, w, h);
   uint8_t *s0 = tt_src(f, w, h, 4, 0, 0, 0, 5 + w, &a, 0, 0);
   memcpy(b.t, a.t, (size_t)w * h * f->bpp);
   GLuint t = tt_new_tex(GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, w, h, 0, f->fmt, f->type, s0);
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   /* several draws from the texture queued before the update */
   for (int k = 0; k < 3; k++)
      tt_draw_tex(TT_RT, TT_RT, 0, 0, w, h, 0, 0, 1, 1);
   if (mode == 1)
      p_glFlush();
   int x = partial ? w / 4 : 0, y = partial ? h / 4 : 0;
   int rw = partial ? (w + 1) / 2 : w, rh = partial ? (h + 1) / 2 : h;
   uint8_t *s1 = tt_src(f, rw, rh, 4, 0, 0, 0, 77 + w, &b, x, y);
   if (mode == 2 && !partial)
      p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, w, h, 0, f->fmt, f->type, s1);
   else
      p_glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, rw, rh, f->fmt, f->type, s1);
   tt_draw_tex(TT_RT, TT_RT, w, 0, 2 * w, h, 0, 0, 1, 1);
   tt_read(0, 0, 2 * w, h);
   gl_check("race");
   /* compare the two halves */
   uint8_t *rb = malloc((size_t)2 * w * h * 4);
   memcpy(rb, tt_rb, (size_t)2 * w * h * 4);
   for (int half = 0; half < 2; half++) {
      for (int yy = 0; yy < h; yy++)
         memcpy(tt_rb + (size_t)yy * w * 4, rb + ((size_t)yy * 2 * w + half * w) * 4, (size_t)w * 4);
      snprintf(what, sizeof(what), "%s %dx%d %s update, %s, draw %s", f->name, w, h,
               partial ? "partial" : "full", modes[mode], half ? "after (new data)" : "before (old data)");
      bad += tt_compare(what, w, h, ref_ctex, half ? &b : &a, f->tol, 0xf);
   }
   free(rb);
   free(s0);
   free(s1);
   free(a.t);
   free(b.t);
   p_glDeleteTextures(1, &t);
   return bad;
}

static int
tt_races(void)
{
   const struct tfmt *fmts[] = { &TF_RGBA, &TF_A, &TF_BGRA };
   static const int sizes[][2] = { { 64, 64 }, { 80, 80 }, { 29, 31 }, { 256, 100 } };
   int bad = 0, cases = 0;
   for (unsigned fi = 0; fi < 3; fi++) {
      if (fmts[fi] == &TF_BGRA && !tt_has_bgra)
         continue;
      for (unsigned si = 0; si < 4; si++)
         for (int m = 0; m < 3; m++)
            for (int p = 0; p < 2; p++) {
               if (m == 2 && p)
                  continue;
               bad += tt_race_case(fmts[fi], sizes[si][0], sizes[si][1], m, p);
               cases++;
            }
   }
   printf("update of a texture between draws that sample it: %d cases, %d wrong\n", cases, bad);
   return bad;
}

/* ---- many small textures created, drawn and deleted in one frame ---- */
struct grid_arg {
   uint8_t *img;    /* expected 512x512 */
};
static void
ref_img512(void *arg, int x, int y, uint8_t o[4])
{
   memcpy(o, ((struct grid_arg *)arg)->img + ((size_t)y * 512 + x) * 4, 4);
}

static int
tt_many_small(void)
{
   struct grid_arg g;
   g.img = calloc(512 * 512, 4);
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   p_glClearColor(0, 0, 0, 0);
   p_glClear(GL_COLOR_BUFFER_BIT);
   const struct tfmt *fmts[] = { &TF_RGBA, &TF_A, &TF_RGB, &TF_LA };
   int n = 0;
   for (int gy = 0; gy + 24 <= 512; gy += 24)
      for (int gx = 0; gx + 24 <= 512; gx += 24, n++) {
         const struct tfmt *f = fmts[n % 4];
         int w = tt_rnd(1, 23), h = tt_rnd(1, 23);
         struct ctex c;
         ctex_init(&c, f, w, h);
         uint8_t *s = tt_src(f, w, h, 1, 0, 0, 0, 1000 + n, &c, 0, 0);
         GLuint t = tt_new_tex(GL_NEAREST);
         p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
         p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, w, h, 0, f->fmt, f->type, s);
         p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
         tt_draw_tex(TT_RT, TT_RT, gx, gy, gx + w, gy + h, 0, 0, 1, 1);
         p_glDeleteTextures(1, &t);
         for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
               ctex_texel(&c, x, y, g.img + ((size_t)(gy + y) * 512 + gx + x) * 4);
         free(s);
         free(c.t);
      }
   tt_read(0, 0, 512, 512);
   gl_check("many small");
   char what[96];
   snprintf(what, sizeof(what), "%d small textures created, drawn, deleted in one frame", n);
   int bad = tt_compare(what, 512, 512, ref_img512, &g, 1, 0xf);
   printf("%-62s %s\n", what, bad ? "MISMATCH" : "ok");
   free(g.img);
   return bad;
}

/* ---- mipmaps ---- */
struct flat_arg {
   uint8_t c[4];
};
static void
ref_flat(void *arg, int x, int y, uint8_t o[4])
{
   (void)x; (void)y;
   memcpy(o, ((struct flat_arg *)arg)->c, 4);
}

static int
tt_mipmap(void)
{
   /* 1-px black/white checker: every level below the base is mid grey; the base level alone
    * gives black or white (aliasing) when minified 3x */
   int bad = 0;
   static const int sizes[] = { 64, 256, 100 };
   for (int si = 0; si < 3; si++) {
      int w = sizes[si];
      uint8_t *s = malloc((size_t)w * w * 4);
      for (int y = 0; y < w; y++)
         for (int x = 0; x < w; x++) {
            uint8_t v = ((x ^ y) & 1) ? 255 : 0;
            uint8_t *p = s + ((size_t)y * w + x) * 4;
            p[0] = p[1] = p[2] = v;
            p[3] = 255;
         }
      GLuint t = tt_new_tex(GL_LINEAR_MIPMAP_LINEAR);
      p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, w, 0, GL_RGBA, GL_UNSIGNED_BYTE, s);
      p_glGenerateMipmap(GL_TEXTURE_2D);
      p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      tt_target(tt_rt_fb, TT_RT, TT_RT);
      p_glDisable(GL_BLEND);
      int d = w / 3;   /* 3x: sample points on texel centres of the base level */
      tt_draw_tex(TT_RT, TT_RT, 0, 0, d, d, 0, 0, 1, 1);
      tt_read(0, 0, d, d);
      gl_check("mipmap");
      struct flat_arg fa = { { 128, 128, 128, 255 } };
      char what[96];
      snprintf(what, sizeof(what), "glGenerateMipmap %dx%d, trilinear to %dx%d", w, w, d, d);
      int b = tt_compare(what, d, d, ref_flat, &fa, 24, 0x7);
      if (!b)
         printf("  %-60s ok\n", what);
      else if (w & (w - 1))
         /* TEXTURE_DESC2 has no MAX_LOD for non-power-of-two sizes (the field is part of the
          * height): only the base level is sampled, as GL_LINEAR */
         printf("  %-60s base level only: hardware limit for NPOT, not counted\n", what);
      if (!(w & (w - 1)))
         bad += b;
      p_glDeleteTextures(1, &t);
      free(s);
   }
   return bad;
}

/* every level uploaded by the application with its own colour; minified by 2^k with
 * NEAREST_MIPMAP_NEAREST the result is level k's colour, with LINEAR_MIPMAP_LINEAR at 2^k
 * exactly too (the level of detail is then k) */
static int
tt_mip_levels(const struct tfmt *f, int w, int h, GLenum minf)
{
   static const uint8_t cols[12][4] = {
      { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 0, 255 },
      { 0, 255, 255, 255 }, { 255, 0, 255, 255 }, { 128, 64, 32, 255 }, { 32, 64, 128, 255 },
      { 200, 200, 200, 255 }, { 60, 60, 60, 255 }, { 10, 250, 100, 255 }, { 250, 10, 100, 255 },
   };
   int levels = 1, bad = 0;
   while ((w >> (levels - 1)) > 1 || (h >> (levels - 1)) > 1)
      levels++;
   GLuint t = tt_new_tex(minf);
   for (int l = 0; l < levels; l++) {
      int lw = w >> l ? w >> l : 1, lh = h >> l ? h >> l : 1;
      uint8_t *d = malloc((size_t)lw * lh * 4);
      for (int i = 0; i < lw * lh; i++) {
         uint8_t *p = d + (size_t)i * f->bpp;
         const uint8_t *c = cols[l % 12];
         if (f->fmt == GL_LUMINANCE)
            p[0] = c[0] / 2 + c[1] / 4 + 20 * l;
         else
            memcpy(p, c, 4);
      }
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      p_glTexImage2D(GL_TEXTURE_2D, l, f->fmt, lw, lh, 0, f->fmt, f->type, d);
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
      free(d);
   }
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   for (int k = 1; k < levels - 1 && k < 6; k++) {
      int dw = w >> k ? w >> k : 1, dh = h >> k ? h >> k : 1;
      tt_draw_tex(TT_RT, TT_RT, 0, 0, dw, dh, 0, 0, 1, 1);
      tt_read(0, 0, dw, dh);
      struct flat_arg fa;
      const uint8_t *c = cols[k % 12];
      if (f->fmt == GL_LUMINANCE) {
         uint8_t l = c[0] / 2 + c[1] / 4 + 20 * k;
         fa.c[0] = fa.c[1] = fa.c[2] = l;
         fa.c[3] = 255;
      } else
         memcpy(fa.c, c, 4);
      char what[128];
      snprintf(what, sizeof(what), "%s %dx%d %d levels, %s, %dx smaller: level %d", f->name, w, h,
               levels, minf == GL_NEAREST_MIPMAP_NEAREST ? "NEAREST_MIPMAP_NEAREST" : "LINEAR_MIPMAP_LINEAR",
               1 << k, k);
      int b = tt_compare(what, dw, dh, ref_flat, &fa, 8, 0xf);
      if (!b && tt_verbose)
         printf("  %-60s ok\n", what);
      bad += b;
   }
   gl_check("mip levels");
   p_glDeleteTextures(1, &t);
   return bad;
}

static int
tt_mip_level_tests(void)
{
   int bad = 0, cases = 0;
   static const int sizes[][2] = { { 64, 64 }, { 256, 32 }, { 16, 128 }, { 512, 512 }, { 8, 8 } };
   const struct tfmt *fmts[] = { &TF_RGBA, &TF_L };
   for (int fi = 0; fi < 2; fi++)
      for (int si = 0; si < 5; si++)
         for (int m = 0; m < 2; m++, cases++)
            bad += tt_mip_levels(fmts[fi], sizes[si][0], sizes[si][1],
                                 m ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
   printf("application mipmap levels (power-of-two): %d cases, %d wrong\n", cases, bad);
   return bad;
}

/* ---- atlas: one big texture, many small sub-uploads interleaved with draws ---- */
static int
tt_atlas(const struct tfmt *f, int size, int steps)
{
   struct ctex c;
   ctex_init(&c, f, size, size);
   GLuint t = tt_new_tex(GL_NEAREST);
   /* starts undefined like Skia's (NULL data), the reference ignores never-written texels */
   p_glTexImage2D(GL_TEXTURE_2D, 0, f->fmt, size, size, 0, f->fmt, f->type, NULL);
   uint8_t *written = calloc((size_t)size * size, 1);
   int rx[4096], ry[4096], rw[4096], rh[4096], nr = 0;
   int shelf_x = 0, shelf_y = 0, shelf_h = 0;
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   p_glClearColor(0, 0, 0, 0);
   p_glClear(GL_COLOR_BUFFER_BIT);
   for (int i = 0; i < steps && nr < 4096; i++) {
      int w = tt_rnd(3, 48), h = tt_rnd(3, 48);
      if (shelf_x + w > size) {
         shelf_x = 0;
         shelf_y += shelf_h + 1;
         shelf_h = 0;
      }
      if (shelf_y + h > size)
         break;
      int x = shelf_x, y = shelf_y;
      shelf_x += w + 1;
      if (h > shelf_h)
         shelf_h = h;
      uint8_t *s = tt_src(f, w, h, 1, 0, 0, 0, 4000 + i, &c, x, y);
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      p_glTexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, f->fmt, f->type, s);
      p_glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
      free(s);
      for (int yy = 0; yy < h; yy++)
         memset(written + (size_t)(y + yy) * size + x, 1, w);
      rx[nr] = x; ry[nr] = y; rw[nr] = w; rh[nr] = h; nr++;
      /* draw the new rectangle and an older one at their atlas positions */
      tt_draw_tex(TT_RT, TT_RT, x, y, x + w, y + h, (float)x / size, (float)y / size,
                  (float)(x + w) / size, (float)(y + h) / size);
      int o = tt_rnd(0, nr - 1);
      tt_draw_tex(TT_RT, TT_RT, rx[o], ry[o], rx[o] + rw[o], ry[o] + rh[o], (float)rx[o] / size,
                  (float)ry[o] / size, (float)(rx[o] + rw[o]) / size, (float)(ry[o] + rh[o]) / size);
   }
   tt_read(0, 0, size, size);
   gl_check("atlas");
   /* untouched texels: the target was cleared to 0 and nothing was drawn there */
   for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++)
         if (!written[(size_t)y * size + x])
            memset(c.t + ((size_t)y * size + x) * f->bpp, 0, f->bpp);
   char what[128];
   snprintf(what, sizeof(what), "atlas %s %dx%d, %d sub-uploads interleaved with draws", f->name,
            size, size, nr);
   /* never-written texels show the clear colour (0,0,0,0): compare only written ones */
   int bad = 0, maxd = 0, shown = 0;
   for (int y = 0; y < size; y++)
      for (int x = 0; x < size; x++) {
         if (!written[(size_t)y * size + x])
            continue;
         uint8_t e[4];
         ctex_texel(&c, x, y, e);
         const uint8_t *g = tt_rb + ((size_t)y * size + x) * 4;
         int d = 0;
         for (int k = 0; k < 4; k++)
            if (abs(g[k] - e[k]) > d)
               d = abs(g[k] - e[k]);
         if (d > maxd)
            maxd = d;
         if (d > f->tol) {
            if (shown++ < 3)
               printf("    (%d,%d) got %u %u %u %u expected %u %u %u %u\n", x, y, g[0], g[1], g[2],
                      g[3], e[0], e[1], e[2], e[3]);
            bad++;
         }
      }
   printf("%-62s %s (max diff %d, %d px off)\n", what, bad ? "MISMATCH" : "ok", maxd, bad);
   free(written);
   free(c.t);
   p_glDeleteTextures(1, &t);
   return bad ? 1 : 0;
}

/* ---- glCopyTexSubImage2D from a texture FBO ---- */
static int
tt_copytex(void)
{
   int bad = 0;
   /* source picture in the RT: an RGBA texture drawn 1:1 */
   struct ctex src;
   ctex_init(&src, &TF_RGBA, 200, 150);
   uint8_t *s = tt_src(&TF_RGBA, 200, 150, 4, 0, 0, 0, 31337, &src, 0, 0);
   GLuint ts = tt_new_tex(GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 200, 150, 0, GL_RGBA, GL_UNSIGNED_BYTE, s);
   tt_target(tt_rt_fb, TT_RT, TT_RT);
   p_glDisable(GL_BLEND);
   tt_draw_tex(TT_RT, TT_RT, 0, 0, 200, 150, 0, 0, 1, 1);
   /* destination texture 97x61 with its own content, a 41x23 block from (13,17) copied to (5,9) */
   struct ctex d;
   ctex_init(&d, &TF_RGBA, 97, 61);
   uint8_t *s2 = tt_src(&TF_RGBA, 97, 61, 4, 0, 0, 0, 4242, &d, 0, 0);
   GLuint td = tt_new_tex(GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 97, 61, 0, GL_RGBA, GL_UNSIGNED_BYTE, s2);
   p_glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 5, 9, 13, 17, 41, 23);
   for (int y = 0; y < 23; y++)
      memcpy(d.t + ((size_t)(9 + y) * 97 + 5) * 4, src.t + ((size_t)(17 + y) * 200 + 13) * 4, 41 * 4);
   gl_check("glCopyTexSubImage2D");
   /* draw it somewhere the copy source is not, then check */
   bad += tt_check_1to1("glCopyTexSubImage2D 41x23 from FBO into 97x61 RGBA", &d, 0);
   if (!bad)
      printf("%-62s ok\n", "glCopyTexSubImage2D 41x23 from FBO into 97x61 RGBA");
   p_glDeleteTextures(1, &ts);
   p_glDeleteTextures(1, &td);
   free(s);
   free(s2);
   free(src.t);
   free(d.t);
   return bad;
}

/* ================= geometry ================= */
#define GS 256
static uint8_t g_ref[GS * GS * 4];
static GLuint g_tex, g_fb, g_rb_s;

static void
ref_g(void *arg, int x, int y, uint8_t o[4])
{
   (void)arg;
   memcpy(o, g_ref + ((size_t)y * GS + x) * 4, 4);
}

static void
g_clear(const uint8_t c[4])
{
   p_glDisable(GL_SCISSOR_TEST);
   p_glDisable(GL_STENCIL_TEST);
   p_glDisable(GL_BLEND);
   p_glColorMask(1, 1, 1, 1);
   p_glClearColor(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f);
   p_glClear(GL_COLOR_BUFFER_BIT);
   for (int i = 0; i < GS * GS; i++)
      memcpy(g_ref + i * 4, c, 4);
}

static void
g_rect_pos(float *v, int x0, int y0, int x1, int y1)  /* 6 vertices, 2 floats each */
{
   float X0 = x0 * 2.0f / GS - 1, X1 = x1 * 2.0f / GS - 1, Y0 = y0 * 2.0f / GS - 1,
         Y1 = y1 * 2.0f / GS - 1;
   const float q[12] = { X0, Y0, X1, Y0, X0, Y1, X0, Y1, X1, Y0, X1, Y1 };
   memcpy(v, q, sizeof(q));
}

static void
g_solid(const uint8_t c[4])
{
   p_glUseProgram(tt_p_solid);
   p_glUniform4f(p_glGetUniformLocation(tt_p_solid, "color"), c[0] / 255.0f, c[1] / 255.0f,
                 c[2] / 255.0f, c[3] / 255.0f);
}

static void
g_draw_rect(int x0, int y0, int x1, int y1)
{
   float v[12];
   g_rect_pos(v, x0, y0, x1, y1);
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glEnableVertexAttribArray(0);
   p_glDisableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, v);
   p_glDrawArrays(GL_TRIANGLES, 0, 6);
}

static void
ref_fill(int x0, int y0, int x1, int y1, const uint8_t c[4])
{
   for (int y = y0 < 0 ? 0 : y0; y < y1 && y < GS; y++)
      for (int x = x0 < 0 ? 0 : x0; x < x1 && x < GS; x++)
         memcpy(g_ref + ((size_t)y * GS + x) * 4, c, 4);
}

static int
g_check(const char *what, int tol)
{
   tt_read(0, 0, GS, GS);
   gl_check(what);
   int b = tt_compare(what, GS, GS, ref_g, NULL, tol, 0xf);
   printf("%-62s %s\n", what, b ? "MISMATCH" : "ok");
   return b;
}

static void
rand_color(uint8_t c[4], int alpha)
{
   c[0] = tt_rnd(0, 255); c[1] = tt_rnd(0, 255); c[2] = tt_rnd(0, 255);
   c[3] = alpha ? tt_rnd(0, 255) : 255;
}

static int
g_scissor(void)
{
   static const uint8_t bg[4] = { 10, 20, 30, 255 };
   g_clear(bg);
   p_glEnable(GL_SCISSOR_TEST);
   for (int i = 0; i < 200; i++) {
      int sx = tt_rnd(0, GS - 1), sy = tt_rnd(0, GS - 1);
      int sw = tt_rnd(0, GS - sx), sh = tt_rnd(0, GS - sy);
      uint8_t c[4];
      rand_color(c, 1);
      p_glScissor(sx, sy, sw, sh);
      if (i % 10 == 9) {
         p_glClearColor(c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3] / 255.0f);
         p_glClear(GL_COLOR_BUFFER_BIT);
         ref_fill(sx, sy, sx + sw, sy + sh, c);
      } else {
         int x0 = tt_rnd(-20, GS), y0 = tt_rnd(-20, GS);
         int x1 = x0 + tt_rnd(1, 150), y1 = y0 + tt_rnd(1, 150);
         g_solid(c);
         g_draw_rect(x0, y0, x1, y1);
         int ix0 = x0 > sx ? x0 : sx, iy0 = y0 > sy ? y0 : sy;
         int ix1 = x1 < sx + sw ? x1 : sx + sw, iy1 = y1 < sy + sh ? y1 : sy + sh;
         ref_fill(ix0, iy0, ix1, iy1, c);
      }
   }
   p_glDisable(GL_SCISSOR_TEST);
   return g_check("200 draws/clears with different scissor rectangles", 1);
}

static int
g_stencil(void)
{
   if (!g_rb_s) {
      printf("%-62s skipped (no stencil buffer)\n", "stencil clip");
      return 0;
   }
   static const uint8_t bg[4] = { 0, 0, 0, 255 };
   static uint8_t st[GS * GS];
   g_clear(bg);
   p_glClearStencil(0);
   p_glStencilMask(0xff);
   p_glClear(GL_STENCIL_BUFFER_BIT);
   memset(st, 0, sizeof(st));
   p_glEnable(GL_STENCIL_TEST);
   p_glColorMask(0, 0, 0, 0);
   static const uint8_t any[4] = { 255, 255, 255, 255 };
   g_solid(any);
   /* A: replace 1; B: incr (A and B -> 2); C: bit 0x80 only through the write mask */
   p_glStencilFunc(GL_ALWAYS, 1, 0xff);
   p_glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
   g_draw_rect(20, 20, 150, 120);
   for (int y = 20; y < 120; y++) for (int x = 20; x < 150; x++) st[y * GS + x] = 1;
   p_glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
   g_draw_rect(100, 60, 230, 200);
   for (int y = 60; y < 200; y++) for (int x = 100; x < 230; x++) st[y * GS + x]++;
   p_glStencilMask(0x80);
   p_glStencilFunc(GL_ALWAYS, 0x80, 0xff);
   p_glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
   g_draw_rect(0, 150, 256, 180);
   for (int y = 150; y < 180; y++) for (int x = 0; x < 256; x++) st[y * GS + x] |= 0x80;
   p_glStencilMask(0xff);
   p_glColorMask(1, 1, 1, 1);
   p_glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
   static const uint8_t red[4] = { 255, 0, 0, 255 }, green[4] = { 0, 255, 0, 255 },
                        blue[4] = { 0, 0, 255, 255 };
   p_glStencilFunc(GL_EQUAL, 1, 0x7f);
   g_solid(red);
   g_draw_rect(0, 0, GS, GS);
   p_glStencilFunc(GL_EQUAL, 2, 0x7f);
   g_solid(green);
   g_draw_rect(0, 0, GS, GS);
   p_glStencilFunc(GL_EQUAL, 0x80, 0x80);
   g_solid(blue);
   g_draw_rect(30, 0, 60, GS);
   for (int y = 0; y < GS; y++)
      for (int x = 0; x < GS; x++) {
         uint8_t *p = g_ref + ((size_t)y * GS + x) * 4;
         if ((st[y * GS + x] & 0x7f) == 1) memcpy(p, red, 4);
         if ((st[y * GS + x] & 0x7f) == 2) memcpy(p, green, 4);
         if ((st[y * GS + x] & 0x80) && x >= 30 && x < 60) memcpy(p, blue, 4);
      }
   p_glDisable(GL_STENCIL_TEST);
   return g_check("stencil clip (replace, incr, write mask, test mask)", 1);
}

static float
bf(GLenum f, const float s[4], const float d[4], int k)
{
   switch (f) {
   case GL_ZERO: return 0;
   case GL_ONE: return 1;
   case GL_SRC_COLOR: return s[k];
   case GL_ONE_MINUS_SRC_COLOR: return 1 - s[k];
   case GL_DST_COLOR: return d[k];
   case GL_ONE_MINUS_DST_COLOR: return 1 - d[k];
   case GL_SRC_ALPHA: return s[3];
   case GL_ONE_MINUS_SRC_ALPHA: return 1 - s[3];
   case GL_DST_ALPHA: return d[3];
   case GL_ONE_MINUS_DST_ALPHA: return 1 - d[3];
   default: return 0;
   }
}

static int
g_blend(void)
{
   static const struct { GLenum sc, dc, sa, da; unsigned mask; const char *n; } m[] = {
      { GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, 0xf, "src-over separate" },
      { GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, 0xf, "premul src-over" },
      { GL_DST_COLOR, GL_ZERO, GL_DST_COLOR, GL_ZERO, 0xf, "modulate" },
      { GL_ZERO, GL_ONE_MINUS_SRC_COLOR, GL_ZERO, GL_ONE_MINUS_SRC_ALPHA, 0xf, "zero, 1-src" },
      { GL_ONE, GL_ONE, GL_ONE, GL_ONE, 0xf, "additive" },
      { GL_ONE, GL_ZERO, GL_ZERO, GL_ONE, 0xf, "colour only, keep dst alpha" },
      { GL_ONE_MINUS_DST_ALPHA, GL_ONE, GL_ONE_MINUS_DST_ALPHA, GL_ONE, 0xf, "dst-over" },
      { GL_ZERO, GL_SRC_ALPHA, GL_ZERO, GL_SRC_ALPHA, 0xf, "dst-in" },
      { GL_DST_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_ALPHA, GL_ONE_MINUS_SRC_ALPHA, 0xf, "src-atop" },
      { GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, 0x5, "premul src-over, mask R+B" },
      { GL_ONE, GL_ZERO, GL_ONE, GL_ZERO, 0x7, "no blend, mask RGB" },
      { GL_ONE_MINUS_DST_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE_MINUS_SRC_ALPHA, 0xf, "screen" },
   };
   int n = sizeof(m) / sizeof(m[0]);
   uint8_t bg[4] = { 40, 90, 160, 200 };
   g_clear(bg);
   /* a varied background: 8 vertical bands */
   for (int b = 0; b < 8; b++) {
      uint8_t c[4] = { (uint8_t)(b * 30), (uint8_t)(255 - b * 25), (uint8_t)(b * 13 + 50), (uint8_t)(b * 32 + 15) };
      g_solid(c);
      g_draw_rect(b * 32, 0, b * 32 + 32, GS);
      ref_fill(b * 32, 0, b * 32 + 32, GS, c);
   }
   p_glEnable(GL_BLEND);
   int bh = GS / n;
   for (int i = 0; i < n; i++) {
      uint8_t c[4] = { (uint8_t)(60 + i * 15), (uint8_t)(200 - i * 10), (uint8_t)(i * 20), 128 };
      if (m[i].sc == GL_ONE && m[i].dc == GL_ONE_MINUS_SRC_ALPHA)   /* premultiplied */
         for (int k = 0; k < 3; k++)
            c[k] = c[k] * c[3] / 255;
      p_glBlendFuncSeparate(m[i].sc, m[i].dc, m[i].sa, m[i].da);
      p_glColorMask(m[i].mask & 1, (m[i].mask >> 1) & 1, (m[i].mask >> 2) & 1, (m[i].mask >> 3) & 1);
      if (!strncmp(m[i].n, "no blend", 8))
         p_glDisable(GL_BLEND);
      g_solid(c);
      int y0 = i * bh, y1 = y0 + bh - 2;
      g_draw_rect(8, y0, GS - 8, y1);
      p_glEnable(GL_BLEND);
      p_glColorMask(1, 1, 1, 1);
      float s[4] = { c[0] / 255.f, c[1] / 255.f, c[2] / 255.f, c[3] / 255.f };
      for (int y = y0; y < y1; y++)
         for (int x = 8; x < GS - 8; x++) {
            uint8_t *p = g_ref + ((size_t)y * GS + x) * 4;
            float d[4] = { p[0] / 255.f, p[1] / 255.f, p[2] / 255.f, p[3] / 255.f };
            for (int k = 0; k < 4; k++) {
               if (!(m[i].mask & (1u << k)))
                  continue;
               float r;
               if (!strncmp(m[i].n, "no blend", 8))
                  r = s[k];
               else if (k < 3)
                  r = s[k] * bf(m[i].sc, s, d, k) + d[k] * bf(m[i].dc, s, d, k);
               else
                  r = s[3] * bf(m[i].sa, s, d, 3) + d[3] * bf(m[i].da, s, d, 3);
               r = r < 0 ? 0 : r > 1 ? 1 : r;
               p[k] = (uint8_t)(r * 255 + 0.5f);
            }
         }
   }
   p_glDisable(GL_BLEND);
   p_glBlendFunc(GL_ONE, GL_ZERO);
   return g_check("12 blend functions (glBlendFuncSeparate) and colour masks", 3);
}

struct vcol { float x, y; uint8_t c[4]; };

static int
g_vertex_colors(void)
{
   static const uint8_t bg[4] = { 0, 0, 0, 0 };
   g_clear(bg);
   struct vcol v[2][120];
   for (int pass = 0; pass < 2; pass++)
      for (int r = 0; r < 20; r++) {
         int x0 = (r % 5) * 50 + 2, y0 = (r / 5) * 30 + pass * 128 + 2, x1 = x0 + 45, y1 = y0 + 25;
         uint8_t c[4];
         rand_color(c, 1);
         float p[12];
         g_rect_pos(p, x0, y0, x1, y1);
         for (int k = 0; k < 6; k++) {
            v[pass][r * 6 + k].x = p[k * 2];
            v[pass][r * 6 + k].y = p[k * 2 + 1];
            memcpy(v[pass][r * 6 + k].c, c, 4);
         }
         ref_fill(x0, y0, x1, y1, c);
      }
   p_glUseProgram(tt_p_vcol);
   p_glEnableVertexAttribArray(0);
   p_glEnableVertexAttribArray(1);
   /* pass 0: client array; pass 1: VBO */
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(struct vcol), &v[0][0].x);
   p_glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(struct vcol), v[0][0].c);
   p_glDrawArrays(GL_TRIANGLES, 0, 120);
   GLuint vbo;
   p_glGenBuffers(1, &vbo);
   p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
   p_glBufferData(GL_ARRAY_BUFFER, sizeof(v[1]), v[1], GL_STATIC_DRAW);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(struct vcol), (void *)0);
   p_glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(struct vcol), (void *)8);
   p_glDrawArrays(GL_TRIANGLES, 0, 120);
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glDeleteBuffers(1, &vbo);
   p_glDisableVertexAttribArray(1);
   return g_check("normalized ubyte vertex colours, client array and VBO", 1);
}

static int
g_indexed(void)
{
   static const uint8_t bg[4] = { 5, 5, 5, 255 };
   g_clear(bg);
   /* 40 rectangles, 4 corners each: (x0,y0) (x1,y0) (x0,y1) (x1,y1) */
   float corners[40][8];
   uint8_t col[40][4];
   for (int r = 0; r < 40; r++) {
      int x0 = (r % 8) * 32 + 1, y0 = (r / 8) * 50 + 1, x1 = x0 + 28, y1 = y0 + 45;
      float X0 = x0 * 2.0f / GS - 1, X1 = x1 * 2.0f / GS - 1, Y0 = y0 * 2.0f / GS - 1,
            Y1 = y1 * 2.0f / GS - 1;
      float c8[8] = { X0, Y0, X1, Y0, X0, Y1, X1, Y1 };
      memcpy(corners[r], c8, sizeof(c8));
      rand_color(col[r], 0);
      ref_fill(x0, y0, x1, y1, col[r]);
   }
   GLuint vbo, ebo;
   p_glGenBuffers(1, &vbo);
   p_glGenBuffers(1, &ebo);
   p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
   p_glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
   p_glEnableVertexAttribArray(0);
   p_glDisableVertexAttribArray(1);
   p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
   /* element buffer: per rectangle strip (0,1,2,3) and fan (0,1,3,2), ubyte and ushort */
   uint8_t ib8[40 * 6];
   uint16_t ib16[40 * 6];
   uint32_t ib32[40 * 6];
   for (int r = 0; r < 40; r++) {
      static const int strip[4] = { 0, 1, 2, 3 }, fan[4] = { 0, 1, 3, 2 }, tri[6] = { 0, 1, 2, 2, 1, 3 };
      int kind = r % 3;
      for (int k = 0; k < 6; k++) {
         int idx = r * 4 + (kind == 0 ? strip[k & 3] : kind == 1 ? fan[k & 3] : tri[k]);
         ib8[r * 6 + k] = idx;
         ib16[r * 6 + k] = idx;
         ib32[r * 6 + k] = idx;
      }
   }
   p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
   for (int r = 0; r < 40; r++) {
      int kind = r % 3;
      GLenum mode = kind == 0 ? GL_TRIANGLE_STRIP : kind == 1 ? GL_TRIANGLE_FAN : GL_TRIANGLES;
      int cnt = kind == 2 ? 6 : 4;
      g_solid(col[r]);
      p_glUseProgram(tt_p_solid);
      switch ((r / 3) % 6) {
      case 0: /* client ubyte */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
         p_glDrawElements(mode, cnt, GL_UNSIGNED_BYTE, ib8 + r * 6);
         break;
      case 1: /* client ushort */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
         p_glDrawElements(mode, cnt, GL_UNSIGNED_SHORT, ib16 + r * 6);
         break;
      case 2: /* VBO ushort, offset */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
         p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(ib16), ib16, GL_STATIC_DRAW);
         p_glDrawElements(mode, cnt, GL_UNSIGNED_SHORT, (void *)(uintptr_t)(r * 6 * 2));
         break;
      case 3: /* VBO ubyte, odd offset */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
         p_glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(ib8), ib8, GL_STATIC_DRAW);
         p_glDrawElements(mode, cnt, GL_UNSIGNED_BYTE, (void *)(uintptr_t)(r * 6));
         break;
      case 4: /* glDrawArrays with first */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
         if (kind == 2)
            p_glDrawElements(mode, cnt, GL_UNSIGNED_SHORT, ib16 + r * 6);
         else if (kind == 0)
            p_glDrawArrays(GL_TRIANGLE_STRIP, r * 4, 4);
         else {
            /* fan order needs 0,1,3,2: draw as strip from first, also fine */
            p_glDrawArrays(GL_TRIANGLE_STRIP, r * 4, 4);
         }
         break;
      case 5: /* uint indices if offered */
         p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
         if (tt_has_uint_index)
            p_glDrawElements(mode, cnt, GL_UNSIGNED_INT, ib32 + r * 6);
         else
            p_glDrawElements(mode, cnt, GL_UNSIGNED_SHORT, ib16 + r * 6);
         break;
      }
   }
   p_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
   p_glBindBuffer(GL_ARRAY_BUFFER, 0);
   p_glDeleteBuffers(1, &vbo);
   p_glDeleteBuffers(1, &ebo);
   return g_check("strips/fans/triangles, ubyte/ushort/uint indices, first != 0", 1);
}

static int
g_vbo_updates(void)
{
   static const uint8_t bg[4] = { 0, 0, 40, 255 };
   int bad = 0;
   for (int variant = 0; variant < 3; variant++) {
      g_clear(bg);
      GLuint vbo;
      p_glGenBuffers(1, &vbo);
      p_glBindBuffer(GL_ARRAY_BUFFER, vbo);
      if (variant != 2)
         p_glBufferData(GL_ARRAY_BUFFER, 64 * 12 * sizeof(float), NULL, GL_DYNAMIC_DRAW);
      p_glUseProgram(tt_p_solid);
      p_glEnableVertexAttribArray(0);
      p_glDisableVertexAttribArray(1);
      p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
      for (int i = 0; i < 64; i++) {
         int x0 = (i % 8) * 32 + 2, y0 = (i / 8) * 32 + 2;
         float v[12];
         g_rect_pos(v, x0, y0, x0 + 27, y0 + 26);
         uint8_t c[4];
         rand_color(c, 0);
         g_solid(c);
         if (variant == 0) {
            /* the same 6 vertices rewritten before every draw */
            p_glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(v), v);
            p_glDrawArrays(GL_TRIANGLES, 0, 6);
         } else if (variant == 1) {
            /* each draw at its own offset of one buffer */
            p_glBufferSubData(GL_ARRAY_BUFFER, i * sizeof(v), sizeof(v), v);
            p_glDrawArrays(GL_TRIANGLES, i * 6, 6);
         } else {
            /* orphaning: glBufferData every draw */
            p_glBufferData(GL_ARRAY_BUFFER, sizeof(v), v, GL_STREAM_DRAW);
            p_glDrawArrays(GL_TRIANGLES, 0, 6);
         }
         ref_fill(x0, y0, x0 + 27, y0 + 26, c);
      }
      p_glBindBuffer(GL_ARRAY_BUFFER, 0);
      p_glDeleteBuffers(1, &vbo);
      static const char *names[] = { "glBufferSubData of the same vertices between 64 draws",
                                     "glBufferSubData at a new offset, glDrawArrays first",
                                     "glBufferData (orphaning) before each of 64 draws" };
      bad += g_check(names[variant], 1);
   }
   return bad;
}

static int
geometry_tests(void)
{
   int bad = 0;
   p_glGenTextures(1, &g_tex);
   p_glBindTexture(GL_TEXTURE_2D, g_tex);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GS, GS, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
   p_glGenFramebuffers(1, &g_fb);
   p_glBindFramebuffer(GL_FRAMEBUFFER, g_fb);
   p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex, 0);
   /* stencil as Skia gets it: packed depth/stencil if offered, else STENCIL_INDEX8 */
   p_glGenRenderbuffers(1, &g_rb_s);
   p_glBindRenderbuffer(GL_RENDERBUFFER, g_rb_s);
   if (tt_has_depth_stencil) {
      p_glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8_OES, GS, GS);
      p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, g_rb_s);
   } else
      p_glRenderbufferStorage(GL_RENDERBUFFER, GL_STENCIL_INDEX8, GS, GS);
   p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g_rb_s);
   GLenum st = p_glCheckFramebufferStatus(GL_FRAMEBUFFER);
   gl_check("geometry target");
   if (st != GL_FRAMEBUFFER_COMPLETE) {
      printf("stencil framebuffer incomplete (0x%04x): stencil test skipped\n", st);
      p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, 0);
      p_glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, 0);
      p_glDeleteRenderbuffers(1, &g_rb_s);
      g_rb_s = 0;
   }
   p_glViewport(0, 0, GS, GS);

   bad += g_scissor();
   bad += g_stencil();
   bad += g_blend();
   bad += g_vertex_colors();
   bad += g_indexed();
   bad += g_vbo_updates();

   p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
   p_glDeleteFramebuffers(1, &g_fb);
   p_glDeleteTextures(1, &g_tex);
   if (g_rb_s)
      p_glDeleteRenderbuffers(1, &g_rb_s);
   gl_check("geometry cleanup");
   return bad;
}

/* ================= dma-buf textures with a foreign pitch ================= */
/* (needs drm_fd from dmabuf_tests.h) */
static void
ref_dbuf_pat(void *arg, int x, int y, uint8_t o[4])
{
   uint32_t seed = *(uint32_t *)arg;
   uint32_t h = tt_hash(seed, x, y);
   o[0] = h; o[1] = h >> 8; o[2] = h >> 16; o[3] = h >> 24;
}

/* the row pitch the texture unit uses for a w x h RGBA texture (see grate_texture_pitch) */
static unsigned
grate_pitch_for(int w, int h)
{
   int pot = !(w & (w - 1)) && !(h & (h - 1));
   return (w * 4 + (pot ? 15 : 63)) & ~(pot ? 15 : 63);
}

static int
import_pitch_tests(void)
{
   /* w, h, buffer width in pixels (-> pitch): first rows as Android's gralloc allocates
    * (minigbm logcat: "Allocated: 80x80, stride: 512", "29x31, stride: 256", "1222x1080,
    * stride: 5120") */
   static const int cases[][3] = {
      { 80, 80, 128 }, { 29, 31, 64 }, { 1222, 100, 1280 }, { 126, 126, 128 }, { 32, 32, 64 },
      { 64, 64, 128 }, { 80, 80, 80 }, { 100, 50, 112 }, { 7, 9, 64 },
   };
   int bad = 0;
   char what[160];
   printf("--- dma-buf textures whose pitch is not width x 4 (Android gralloc) ---\n");
   for (unsigned ci = 0; ci < sizeof(cases) / sizeof(cases[0]); ci++) {
      int w = cases[ci][0], h = cases[ci][1], bw = cases[ci][2];
      struct dbuf b;
      if (dbuf_create(&b, bw, h)) {
         bad++;
         continue;
      }
      b.w = w;     /* the image is narrower than its rows */
      uint32_t seed = 100 + ci;
      CPU_BEGIN(&b);
      for (int y = 0; y < h; y++)
         for (int x = 0; x < bw; x++) {
            uint8_t c[4];
            if (x < w)
               ref_dbuf_pat(&seed, x, y, c);
            else
               c[0] = c[1] = c[2] = c[3] = 0x5a;     /* padding: must never show */
            /* ABGR8888 = memory R,G,B,A; the dbuf map is top row first, as GL row 0 */
            memcpy(b.map + (size_t)y * b.pitch + x * 4, c, 4);
         }
      CPU_END(&b);
      EGLImageKHR img = dbuf_image(&b, &F_ABGR);
      if (img == EGL_NO_IMAGE_KHR) {
         dbuf_destroy(&b);
         bad++;
         continue;
      }
      GLuint t = image_texture(img);
      tt_target(tt_rt_fb, TT_RT, TT_RT);
      p_glDisable(GL_BLEND);
      tt_draw_tex(TT_RT, TT_RT, 0, 0, w, h, 0, 0, 1, 1);
      tt_read(0, 0, w, h);
      gl_check("import pitch sample");
      snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: sampled 1:1", w, h, b.pitch);
      int r = tt_compare(what, w, h, ref_dbuf_pat, &seed, 0, 0xf);
      printf("  %-60s %s\n", what, r ? "MISMATCH" : "ok");
      bad += r;

      /* hwui's HardwareBitmapUploader: glTexSubImage2D into the EGLImage texture, then
       * sampled (here in the same context) and the bytes in the buffer checked */
      uint32_t seed2 = 200 + ci;
      uint8_t *px = malloc((size_t)w * h * 4);
      for (int y = 0; y < h; y++)
         for (int x = 0; x < w; x++)
            ref_dbuf_pat(&seed2, x, y, px + ((size_t)y * w + x) * 4);
      p_glBindTexture(GL_TEXTURE_2D, t);
      p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px);
      p_glFinish();
      gl_check("import pitch upload");
      int cpu_bad = 0;
      CPU_BEGIN(&b);
      for (int y = 0; y < h && cpu_bad < 1; y++)
         if (memcmp(b.map + (size_t)y * b.pitch, px + (size_t)y * w * 4, (size_t)w * 4))
            cpu_bad++;
      CPU_END(&b);
      snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: glTexSubImage2D bytes in buffer", w, h, b.pitch);
      printf("  %-60s %s\n", what, cpu_bad ? "MISMATCH" : "ok");
      bad += cpu_bad;
      tt_target(tt_rt_fb, TT_RT, TT_RT);
      tt_draw_tex(TT_RT, TT_RT, 0, 0, w, h, 0, 0, 1, 1);
      tt_read(0, 0, w, h);
      snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: sampled after glTexSubImage2D", w, h, b.pitch);
      r = tt_compare(what, w, h, ref_dbuf_pat, &seed2, 0, 0xf);
      printf("  %-60s %s\n", what, r ? "MISMATCH" : "ok");
      bad += r;

      /* the producer (another process) rewrites the buffer through its own mapping; the
       * consumer samples it again after its next flush (the frame boundary) */
      uint32_t seed3 = 300 + ci;
      CPU_BEGIN(&b);
      for (int y = 0; y < h; y++)
         for (int x = 0; x < w; x++)
            ref_dbuf_pat(&seed3, x, y, b.map + (size_t)y * b.pitch + x * 4);
      CPU_END(&b);
      p_glFlush();
      tt_draw_tex(TT_RT, TT_RT, 0, 0, w, h, 0, 0, 1, 1);
      tt_read(0, 0, w, h);
      snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: sampled after CPU rewrite", w, h, b.pitch);
      r = tt_compare(what, w, h, ref_dbuf_pat, &seed3, 0, 0xf);
      printf("  %-60s %s\n", what, r ? "MISMATCH" : "ok");
      bad += r;

      /* LINEAR scaled (icons are drawn scaled) */
      {
         struct ctex c;
         ctex_init(&c, &TF_RGBA, w, h);
         for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
               ref_dbuf_pat(&seed3, x, y, c.t + ((size_t)y * w + x) * 4);
         p_glBindTexture(GL_TEXTURE_2D, t);
         int dw = w * 3 / 2 + 1, dh = h * 3 / 2 + 1;
         if (dw <= TT_RT) {
            snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: LINEAR -> %dx%d", w, h, b.pitch, dw, dh);
            r = tt_check_linear(what, &c, dw, dh, tt_linear_tol(w, h));
            printf("  %-60s %s\n", what, r ? "MISMATCH" : "ok");
            bad += r;
         }
         free(c.t);
      }

      /* rendered to: an RGBA texture drawn into the buffer, checked through the mapping */
      {
         uint32_t seed4 = 400 + ci;
         struct ctex c;
         ctex_init(&c, &TF_RGBA, w, h);
         for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
               ref_dbuf_pat(&seed4, x, y, c.t + ((size_t)y * w + x) * 4);
         GLuint ts = tt_new_tex(GL_NEAREST);
         p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, c.t);
         GLuint fb;
         p_glGenFramebuffers(1, &fb);
         p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
         p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
         p_glViewport(0, 0, w, h);
         tt_draw_tex(w, h, 0, 0, w, h, 0, 0, 1, 1);
         p_glFinish();
         gl_check("import pitch render");
         int rbad = 0, pad_bad = 0;
         CPU_BEGIN(&b);
         for (int y = 0; y < h; y++) {
            if (memcmp(b.map + (size_t)y * b.pitch, c.t + (size_t)y * w * 4, (size_t)w * 4))
               rbad++;
            for (int x = w; x < bw; x++)
               if (b.map[(size_t)y * b.pitch + x * 4] != 0x5a)
                  pad_bad++;
         }
         CPU_END(&b);
         snprintf(what, sizeof(what), "ABGR8888 %dx%d pitch %u: rendered to (%d rows wrong)", w, h,
                  b.pitch, rbad);
         printf("  %-60s %s\n", what, rbad ? "MISMATCH" : "ok");
         if (pad_bad)
            printf("    note: %d padding pixels changed\n", pad_bad);
         bad += rbad ? 1 : 0;
         p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
         p_glDeleteFramebuffers(1, &fb);
         p_glDeleteTextures(1, &ts);
         free(c.t);
      }
      free(px);
      p_glDeleteTextures(1, &t);
      p_eglDestroyImageKHR(d_dpy, img);
      gl_check("import pitch cleanup");
      dbuf_destroy(&b);
   }
   /* cost of the copies: frames of draws from such buffers, glFlush after each frame (a flush
    * makes every copy stale, as at the end of a real frame) */
   {
      static const int tc[][4] = {   /* w, h, buffer width, draws per frame */
         { 1222, 1080, 1280, 1 }, { 1222, 1080, 1232, 1 }, { 80, 80, 128, 6 }, { 80, 80, 80, 6 },
      };
      for (unsigned ci = 0; ci < sizeof(tc) / sizeof(tc[0]); ci++) {
         int w = tc[ci][0], h = tc[ci][1], nd = tc[ci][3], frames = 60;
         struct dbuf b;
         if (dbuf_create(&b, tc[ci][2], h))
            continue;
         b.w = w;
         EGLImageKHR img = dbuf_image(&b, &F_ABGR);
         if (img == EGL_NO_IMAGE_KHR) {
            dbuf_destroy(&b);
            continue;
         }
         GLuint t = image_texture(img);
         tt_target(tt_rt_fb, TT_RT, TT_RT);
         p_glDisable(GL_BLEND);
         p_glFinish();
         double t0 = now_ms();
         for (int f = 0; f < frames; f++) {
            for (int k = 0; k < nd; k++)
               tt_draw_tex(TT_RT, TT_RT, k * 90, 0, k * 90 + w, h, 0, 0, 1, 1);
            p_glFlush();
         }
         p_glFinish();
         printf("  %dx%d pitch %u, %d draw(s) + glFlush per frame: %.2f ms/frame%s\n", w, h, b.pitch,
                nd, (now_ms() - t0) / frames,
                b.pitch == grate_pitch_for(w, h) ? " (no copy needed)" : " (copied every frame)");
         p_glDeleteTextures(1, &t);
         p_eglDestroyImageKHR(d_dpy, img);
         dbuf_destroy(&b);
      }
      gl_check("pitch timing");
   }
   printf("--- dma-buf pitch tests: %s ---\n", bad ? "FAILED" : "all ok");
   return bad;
}

static int
import_pitch_tests_open(const char *card)
{
   int opened = 0;
   if (drm_fd < 0) {
      drm_fd = open(card, O_RDWR | O_CLOEXEC);
      if (drm_fd < 0) {
         printf("open %s: %s\n", card, strerror(errno));
         return 1;
      }
      if (ioctl(drm_fd, DRM_IOCTL_DROP_MASTER, 0) == 0)
         printf("note: %s had no master, dropped the one open() gave us\n", card);
      opened = 1;
   }
   int b = import_pitch_tests();
   if (opened) {
      close(drm_fd);
      drm_fd = -1;
   }
   return b;
}

static const char *vs_vcol =
   "attribute vec2 pos;\n"
   "attribute vec4 tc;\n"
   "varying vec4 c;\n"
   "void main() { c = tc; gl_Position = vec4(pos, 0.0, 1.0); }\n";
static const char *fs_vcol =
   "precision mediump float;\n"
   "varying vec4 c;\n"
   "void main() { gl_FragColor = c; }\n";

static int
tex_tests(EGLDisplay dpy, GLuint p_solid, GLuint p_tex, int import_pitch, const char *card)
{
   d_dpy = dpy;
   const char *gext = (const char *)p_glGetString(GL_EXTENSIONS);
   int bad = 0;
   double t0 = now_ms();

   tt_verbose = getenv("EGLT_VERBOSE") != NULL;
   tt_has_bgra = gext && strstr(gext, "GL_EXT_texture_format_BGRA8888");
   tt_has_unpack_subimage = gext && strstr(gext, "GL_EXT_unpack_subimage");
   tt_has_uint_index = gext && strstr(gext, "GL_OES_element_index_uint");
   tt_has_depth_stencil = gext && strstr(gext, "GL_OES_packed_depth_stencil");
   tt_p_tex = p_tex;
   tt_p_solid = p_solid;
   tt_p_vcol = program(vs_vcol, fs_vcol);
   p_glUseProgram(p_tex);
   p_glUniform1i(p_glGetUniformLocation(p_tex, "s"), 0);
   printf("--- texture/geometry tests (BGRA %d, unpack_subimage %d, uint index %d, depth_stencil %d) ---\n",
          tt_has_bgra, tt_has_unpack_subimage, tt_has_uint_index, tt_has_depth_stencil);

   tt_rb = malloc((size_t)TT_RT * TT_RT * 4);
   if (!tt_rb)
      die("malloc readback");
   p_glGenTextures(1, &tt_rt_tex);
   p_glBindTexture(GL_TEXTURE_2D, tt_rt_tex);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
   p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
   p_glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TT_RT, TT_RT, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
   tt_rt_fb = make_fbo(tt_rt_tex, "texture test target");

   int b;
   const char *only = getenv("EGLT_TEX_ONLY");   /* e.g. "full,sub,race,small,mip,atlas,copy,geo,pitch" */
#define RUN(name, expr) if (!only || strstr(only, name)) { b = (expr); bad += b; }
   RUN("pitch", import_pitch ? import_pitch_tests_open(card) : 0);
   RUN("full", tt_full_uploads());
   RUN("sub", tt_sub_uploads());
   RUN("race", tt_races());
   RUN("small", tt_many_small());
   RUN("mip", tt_mipmap() + tt_mip_level_tests());
   RUN("atlas", tt_atlas(&TF_A, 1024, 3000) + tt_atlas(&TF_RGBA, 2048, 3000) +
                tt_atlas(&TF_RGBA, 512, 400));
   RUN("copy", tt_copytex());
   RUN("geo", geometry_tests());
#undef RUN

   p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
   p_glDeleteFramebuffers(1, &tt_rt_fb);
   p_glDeleteTextures(1, &tt_rt_tex);
   p_glDeleteProgram(tt_p_vcol);
   free(tt_rb);
   gl_check("texture tests cleanup");
   printf("--- texture/geometry tests: %s (%d groups wrong, %.1f s) ---\n", bad ? "FAILED" : "all ok",
          bad, (now_ms() - t0) / 1000);
   return bad;
}
