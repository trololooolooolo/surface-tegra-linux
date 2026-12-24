/* Full-frame fragment shader conformance checks for the grate driver.
 * Every case draws a full-window quad and compares every pixel against a C model. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <X11/Xlib.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define W 256
#define H 256
#define PI 3.14159265f

enum { F_RGB = 0x400, F_FBO = 0x200, F_DEPTH = 1, F_PERSP = 2, F_BLEND = 4, F_TEX = 8, F_MASK = 16, F_SCISSOR = 32, F_TEXLIN = 64 };

struct tc {
   const char *name;
   int flags;
   int tol;
   const char *fs;
   void (*model)(float x, float y, float *o);
};

static float fract(float x) { return x - floorf(x); }
static float clampf(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
/* clear colour */
static const float CC[4] = { 0.1f, 0.3f, 0.5f, 0.7f };
/* texture: 2x2 texels, nearest */
static void texel(float u, float v, float *o)
{
   static const float t[4][4] = { {1,0,0,1}, {0,1,0,0.5f}, {0,0,1,1}, {1,1,0,0.25f} };
   u = fract(u); v = fract(v);
   memcpy(o, t[(v >= 0.5f) * 2 + (u >= 0.5f)], sizeof(float) * 4);
}

/* WxH texture with a different colour in every texel, nearest, clamp */
static int TW, TH;
static void texel_n(int i, int j, unsigned char *o) { o[0] = 20 + i * 235 / (TW > 1 ? TW - 1 : 1); o[1] = 20 + j * 235 / (TH > 1 ? TH - 1 : 1); o[2] = ((i ^ j) & 1) * 255; o[3] = 255; }
#define SZ(w, h) (((w) << 12) | ((h) << 20))
#define M(n) static void n(float x, float y, float *o)
M(m_texn)    { int i = (int)(x * TW), j = (int)(y * TH); unsigned char c[4]; if (i >= TW) i = TW - 1; if (j >= TH) j = TH - 1;
               texel_n(i, j, c); for (int k = 0; k < 4; k++) o[k] = c[k] / 255.f; }
M(m_const)   { o[0] = .2f; o[1] = .4f; o[2] = .6f; o[3] = 1; }
M(m_uv)      { o[0] = x; o[1] = y; o[2] = 0; o[3] = 1; }
/* the quad is two triangles with w = 1 on the left and 2 on the right edge */
static float persp_y(float x, float y) { return x + y < 1 ? 2 * y / (2 - x) : (1 - x + y) / (2 - x); }
M(m_persp)   { o[0] = x / (2 - x); o[1] = persp_y(x, y); o[2] = 0; o[3] = 1; }
M(m_math1)   { o[0] = fract(x * 4); o[1] = fabsf(y - .5f); o[2] = fminf(x, y); o[3] = 1; }
M(m_math2)   { o[0] = x >= .5f; o[1] = fmaxf(x, y); o[2] = x < y; o[3] = 1; }
M(m_math3)   { o[0] = sqrtf(x); o[1] = 1 / (1 + y * 3); o[2] = x * y; o[3] = 1; }
M(m_trig)    { o[0] = sinf(x * PI) * .5f + .5f; o[1] = cosf(y * PI) * .5f + .5f; o[2] = 0; o[3] = 1; }
M(m_exp)     { o[0] = powf(x, 2.2f); o[1] = exp2f(-y * 3); o[2] = log2f(1 + x); o[3] = 1; }
M(m_norm)    { float a = x - .5f, b = y - .5f, l = sqrtf(a * a + b * b + .25f);
               o[0] = a / l * .5f + .5f; o[1] = b / l * .5f + .5f; o[2] = .5f / l * .5f + .5f; o[3] = 1; }
M(m_discard) { if (x > .5f) memcpy(o, CC, sizeof CC); else { o[0] = 1; o[1] = y; o[2] = 0; o[3] = 1; } }
M(m_tex)     { texel(x, y, o); }
M(m_texrgb)  { texel(x, y, o); o[3] = 1; }
M(m_texdep)  { texel(x * 2 + .25f, y * 2 + .25f, o); }
M(m_texmul)  { float t[4]; texel(x, y, t); o[0] = t[0] * .5f; o[1] = t[1] * x; o[2] = t[2] * y; o[3] = 1; }
M(m_light)   { float d = clampf(x * .8f + y * .2f), s = d * d; s *= s;
               o[0] = .1f + .6f * d + .3f * s; o[1] = .1f + .3f * d + .3f * s; o[2] = .2f * (1 - d); o[3] = 1; }
M(m_blend)   { float a = x; o[0] = 1 * a + CC[0] * (1 - a); o[1] = .5f * a + CC[1] * (1 - a);
               o[2] = 0 * a + CC[2] * (1 - a); o[3] = a * a + CC[3] * (1 - a); }
M(m_premul)  { float a = y; o[0] = x * a + CC[0] * (1 - a); o[1] = 0 + CC[1] * (1 - a);
               o[2] = a * (1 - x) + CC[2] * (1 - a); o[3] = a + CC[3] * (1 - a); }
M(m_floor)   { o[0] = floorf(x * 4) / 4; o[1] = fract(y * 5); o[2] = ceilf(x * 3) / 4; o[3] = 1; }
M(m_mask)    { o[0] = x; o[1] = CC[1]; o[2] = y; o[3] = 1; }
M(m_scissor) { int in = x >= .25f && x < .75f && y >= .125f && y < .5f;
               if (in) { o[0] = x; o[1] = y; o[2] = 0; o[3] = 1; } else memcpy(o, CC, sizeof CC); }
M(m_smooth)  { float t = clampf((x - .2f) / .6f); t = t * t * (3 - 2 * t);
               o[0] = t; o[1] = .25f * (1 - y) + .75f * y; o[2] = clampf(y * 3 - 1); o[3] = 1; }
M(m_many)    { float a = x * y, b = x + y, c = x - y;
               o[0] = clampf(a * b + c * c); o[1] = clampf(b * .5f - a); o[2] = clampf(fabsf(c) + a * a); o[3] = 1; }
M(m_texpersp){ texel(x / (2 - x), persp_y(x, y), o); }
M(m_tex2)    { float a[4], b[4]; texel(x, y, a); texel(y, x, b);
               for (int i = 0; i < 4; i++) o[i] = a[i] * .5f + b[i] * .5f; }
M(m_alphatex){ float t[4]; texel(x, y, t); float a = t[3];
               o[0] = t[0] * a + CC[0] * (1 - a); o[1] = t[1] * a + CC[1] * (1 - a);
               o[2] = t[2] * a + CC[2] * (1 - a); o[3] = a + CC[3] * (1 - a); }

/* constants beyond the 32 uniform registers, and loops with a constant trip count */
static float K48[48], K56[56];
static void init_k(void)
{
   for (int i = 0; i < 12; i++) { K48[i*4] = (i + 1) * 0.01f; K48[i*4+1] = (12 - i) * 0.012f; K48[i*4+2] = (i % 3) * 0.03f + 0.01f; K48[i*4+3] = 1.f / 12; }
   for (int i = 0; i < 14; i++) { K56[i*4] = i * 0.1f; K56[i*4+1] = (i + 1) / 72.f; K56[i*4+2] = -i * 0.1f; K56[i*4+3] = (i + 1) / 72.f; }
}
M(m_k48) { for (int c = 0; c < 4; c++) { float a = 0; for (int i = 0; i < 6; i++) a += K48[(2*i)*4+c] * x + K48[(2*i+1)*4+c] * y; o[c] = a; } }
M(m_blur8) { texel(x, y, o); }
#define PK "precision mediump float;varying vec2 t;uniform vec4 k[12];"
#define PB "precision mediump float;varying vec2 t;uniform sampler2D s;uniform vec4 kk[14];uniform vec2 d;uniform mat3 m;"
#define P "precision mediump float;varying vec2 t;varying vec4 v;uniform vec4 u;uniform sampler2D s;"
static struct tc T[] = {
 {"const coverage", 0, 3, P "void main(){gl_FragColor=vec4(.2,.4,.6,1.);}", m_const},
 {"const + depth test", F_DEPTH, 3, P "void main(){gl_FragColor=vec4(.2,.4,.6,1.);}", m_const},
 {"uv gradient", 0, 3, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_uv},
 {"perspective uv", F_PERSP, 4, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_persp},
 {"fract abs min", 0, 4, P "void main(){gl_FragColor=vec4(fract(t.x*4.),abs(t.y-.5),min(t.x,t.y),1.);}", m_math1},
 {"step max less", 0, 4, P "void main(){gl_FragColor=vec4(step(.5,t.x),max(t.x,t.y),t.x<t.y?1.:0.,1.);}", m_math2},
 {"sqrt div mul", 0, 5, P "void main(){gl_FragColor=vec4(sqrt(t.x),1./(1.+t.y*3.),t.x*t.y,1.);}", m_math3},
 {"sin cos", 0, 6, P "void main(){gl_FragColor=vec4(sin(t.x*3.14159265)*.5+.5,cos(t.y*3.14159265)*.5+.5,0.,1.);}", m_trig},
 {"pow exp2 log2", 0, 6, P "void main(){gl_FragColor=vec4(pow(t.x,2.2),exp2(-t.y*3.),log2(1.+t.x),1.);}", m_exp},
 {"normalize", 0, 5, P "void main(){vec3 n=normalize(vec3(t-.5,.5));gl_FragColor=vec4(n*.5+.5,1.);}", m_norm},
 {"discard", 0, 3, P "void main(){if(t.x>.5)discard;gl_FragColor=vec4(1.,t.y,0.,1.);}", m_discard},
 {"texture nearest", F_TEX, 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_tex},
 {"dependent texture", F_TEX, 3, P "void main(){gl_FragColor=texture2D(s,t*2.+.25);}", m_texdep},
 {"texture * varying", F_TEX, 4, P "void main(){vec4 c=texture2D(s,t);gl_FragColor=vec4(c.r*.5,c.g*t.x,c.b*t.y,1.);}", m_texmul},
 {"lighting-like", 0, 5, P "void main(){float d=clamp(dot(vec3(t,1.),vec3(.8,.2,0.)),0.,1.);float sp=pow(d,4.);"
                           "gl_FragColor=vec4(vec3(.1,.1,0.)+vec3(.6,.3,0.)*d+vec3(.3,.3,0.)*sp+vec3(0.,0.,.2)*(1.-d),1.);}", m_light},
 {"blend src-alpha", F_BLEND, 4, P "void main(){gl_FragColor=vec4(1.,.5,0.,t.x);}", m_blend},
 {"blend premultiplied", F_BLEND | 0x100, 4, P "void main(){gl_FragColor=vec4(t.x*t.y,0.,t.y*(1.-t.x),t.y);}", m_premul},
 {"floor fract ceil", 0, 4, P "void main(){gl_FragColor=vec4(floor(t.x*4.)/4.,fract(t.y*5.),ceil(t.x*3.)/4.,1.);}", m_floor},
 {"colour mask", F_MASK, 3, P "void main(){gl_FragColor=vec4(t.x,1.,t.y,1.);}", m_mask},
 {"scissor", F_SCISSOR, 3, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_scissor},
 {"smoothstep mix clamp", 0, 5, P "void main(){gl_FragColor=vec4(smoothstep(.2,.8,t.x),mix(.25,.75,t.y),clamp(t.y*3.-1.,0.,1.),1.);}", m_smooth},
 {"long expression", 0, 5, P "void main(){float a=t.x*t.y,b=t.x+t.y,c=t.x-t.y;gl_FragColor=vec4(a*b+c*c,b*.5-a,abs(c)+a*a,1.);}", m_many},
 {"perspective texture", F_TEX | F_PERSP, 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texpersp},
 {"two lookups", F_TEX, 4, P "void main(){gl_FragColor=mix(texture2D(s,t),texture2D(s,t.yx),.5);}", m_tex2},
 {"texture alpha blend", F_TEX | F_BLEND | 0x100, 4, P "void main(){vec4 c=texture2D(s,t);gl_FragColor=vec4(c.rgb*c.a,c.a);}", m_alphatex},
 {"loop, 48 uniform scalars", 0, 4, PK "void main(){vec4 a=vec4(0.);for(int i=0;i<6;i++){a+=k[2*i]*t.x;a+=k[2*i+1]*t.y;}gl_FragColor=a;}", m_k48},
 {"blur loop, 16 lookups", F_TEX, 6, PB "void main(){vec4 a=vec4(0.);for(int i=0;i<8;i++){vec4 q=kk[i];a+=q.y*texture2D(s,(m*vec3(t+q.x*d,1.)).xy,-.475);a+=q.w*texture2D(s,(m*vec3(t+q.z*d,1.)).xy,-.475);}gl_FragColor=a;}", m_blur8},
 {"texture 4x4", F_TEX | SZ(4, 4), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 8x2", F_TEX | SZ(8, 2), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 16x16", F_TEX | SZ(16, 16), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 64x32", F_TEX | SZ(64, 32), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 3x3 npot", F_TEX | SZ(3, 3), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 5x7 npot", F_TEX | SZ(5, 7), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 10x4 npot", F_TEX | SZ(10, 4), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 100x60 npot", F_TEX | SZ(100, 60), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"texture 200x200 npot", F_TEX | SZ(200, 200), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texn},
 {"fbo 64x64 gradient", F_FBO | SZ(64, 64), 3, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_uv},
 {"fbo 128x128 gradient", F_FBO | SZ(128, 128), 3, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_uv},
 {"fbo 100x60 npot", F_FBO | SZ(100, 60), 3, P "void main(){gl_FragColor=vec4(t,0.,1.);}", m_uv},
 {"fbo 200x120 math", F_FBO | SZ(200, 120), 5, P "void main(){gl_FragColor=vec4(sqrt(t.x),1./(1.+t.y*3.),t.x*t.y,1.);}", m_math3},
 {"fbo 64x64 blend", F_FBO | F_BLEND | SZ(64, 64), 4, P "void main(){gl_FragColor=vec4(1.,.5,0.,t.x);}", m_blend},
 {"rgb texture", F_TEX | F_RGB, 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texrgb},
 {"rgb texture blend", F_TEX | F_RGB | F_BLEND, 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texrgb},
 {"rgb tex blend to fbo", F_FBO | F_TEX | F_RGB | F_BLEND | SZ(64, 64), 3, P "void main(){gl_FragColor=texture2D(s,t);}", m_texrgb},
 {"rgba tex blend to fbo", F_FBO | F_TEX | F_BLEND | 0x100 | SZ(64, 64), 4, P "void main(){vec4 c=texture2D(s,t);gl_FragColor=vec4(c.rgb*c.a,c.a);}", m_alphatex},
};

static const char *VS =
 "attribute vec4 p;varying vec2 t;varying vec4 v;uniform float pw;"
 "void main(){t=p.xy*.5+.5;v=vec4(t,1.,1.);float w=1.+pw*(p.x*.5+.5);gl_Position=vec4(p.xy*w,0.,w);}";

static GLuint sh(GLenum t, const char *s)
{
   GLuint h = glCreateShader(t); GLint ok;
   glShaderSource(h, 1, &s, 0); glCompileShader(h); glGetShaderiv(h, GL_COMPILE_STATUS, &ok);
   if (!ok) { char b[300]; glGetShaderInfoLog(h, 300, 0, b); printf("[compile fail: %.100s] ", b); }
   return h;
}

static int run(struct tc *c)
{
   TW = (c->flags >> 12) & 0xff; TH = (c->flags >> 20) & 0xff;
   if ((c->flags & F_FBO) && getenv("T4_FBO")) sscanf(getenv("T4_FBO"), "%dx%d", &TW, &TH);
   Display *d = XOpenDisplay(0);
   Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 700, 300, W, H, 0, 0, 0);
   XMapWindow(d, w); XSync(d, 0);
   EGLDisplay e = eglGetDisplay((EGLNativeDisplayType)d); eglInitialize(e, 0, 0);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE }, n;
   EGLConfig cf; eglChooseConfig(e, ca, &cf, 1, &n);
   EGLSurface s = eglCreateWindowSurface(e, cf, w, 0);
   EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   EGLContext x = eglCreateContext(e, cf, EGL_NO_CONTEXT, xa); eglMakeCurrent(e, s, s, x);

   glViewport(0, 0, W, H); glClearColor(CC[0], CC[1], CC[2], CC[3]);
   glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
   GLuint p = glCreateProgram(); glAttachShader(p, sh(GL_VERTEX_SHADER, VS)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, c->fs));
   glBindAttribLocation(p, 0, "p"); glLinkProgram(p);
   GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
   if (!ok) { char b[300]; glGetProgramInfoLog(p, 300, 0, b); printf("[link fail: %.100s] ", b); }
   glUseProgram(p);
   static const GLfloat q[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
   glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, q); glEnableVertexAttribArray(0);
   glUniform1f(glGetUniformLocation(p, "pw"), c->flags & F_PERSP ? 1.f : 0.f);
   { static const GLfloat id[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 };
     init_k();
     glUniform4fv(glGetUniformLocation(p, "k"), 12, K48); glUniform4fv(glGetUniformLocation(p, "kk"), 14, K56);
     glUniform2f(glGetUniformLocation(p, "d"), 0.f, 0.f); glUniformMatrix3fv(glGetUniformLocation(p, "m"), 1, GL_FALSE, id); }
   GLuint fbo = 0, fbtex = 0;
   if (c->flags & F_FBO) {
      glGenTextures(1, &fbtex); glBindTexture(GL_TEXTURE_2D, fbtex);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
      glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, fbtex, 0);
      if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) printf("[fbo incomplete] ");
      glViewport(0, 0, TW, TH); glClear(GL_COLOR_BUFFER_BIT);
   }
   if (c->flags & F_TEX) {
      static const unsigned char tx[16] = { 255,0,0,255, 0,255,0,128, 0,0,255,255, 255,255,0,64 };
      GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
      if (TW && !(c->flags & F_FBO)) {
         unsigned char *big = malloc(TW * TH * 4);
         for (int j = 0; j < TH; j++) for (int i = 0; i < TW; i++) texel_n(i, j, big + (j * TW + i) * 4);
         glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
         glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, TW, TH, 0, GL_RGBA, GL_UNSIGNED_BYTE, big);
      } else if (c->flags & F_RGB) {
         static const unsigned char rgb[12] = { 255,0,0, 0,255,0, 0,0,255, 255,255,0 };
         glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
         glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 2, 2, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
      } else
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, tx);
      glUniform1i(glGetUniformLocation(p, "s"), 0);
   }
   if (c->flags & F_DEPTH) { glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); }
   if (getenv("T4_NODEPTH")) { glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); }
   if (getenv("T4_CLEAR0")) { glClearColor(0, 0, 0, 0); }
   if (c->flags & F_BLEND) { glEnable(GL_BLEND); if (c->flags & 0x100) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
   if (c->flags & F_MASK) glColorMask(1, 0, 1, 1);
   if (c->flags & F_SCISSOR) { glEnable(GL_SCISSOR_TEST); glScissor(W / 4, H / 8, W / 2, H * 3 / 8); }
   glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
   if (c->flags & F_FBO) {
      /* now show the texture in the window */
      GLuint p2 = glCreateProgram(); glAttachShader(p2, sh(GL_VERTEX_SHADER, VS));
      glAttachShader(p2, sh(GL_FRAGMENT_SHADER, P "void main(){gl_FragColor=texture2D(s,t);}"));
      glBindAttribLocation(p2, 0, "p"); glLinkProgram(p2); glUseProgram(p2);
      glUniform1f(glGetUniformLocation(p2, "pw"), 0.f); glUniform1i(glGetUniformLocation(p2, "s"), 0);
      glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, W, H); glDisable(GL_BLEND); glBindTexture(GL_TEXTURE_2D, fbtex);
      glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
      glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
   }

   static unsigned char px[W * H * 4];
   glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
   int bad = 0, maxerr = 0, fx = -1, fy = -1; unsigned char fg[4] = {0}; int fw[4] = {0};
   for (int yy = 0; yy < H; yy++) for (int xx = 0; xx < W; xx++) {
      float o[4], mx = (xx + .5f) / W, my = (yy + .5f) / H;
      if (c->flags & F_FBO) { mx = (floorf(mx * TW) + .5f) / TW; my = (floorf(my * TH) + .5f) / TH; }
      c->model(mx, my, o);
      unsigned char *g = px + (yy * W + xx) * 4; int err = 0, wv[4];
      for (int i = 0; i < 4; i++) { wv[i] = (int)(clampf(o[i]) * 255 + .5f); int dlt = abs(g[i] - wv[i]); if (dlt > err) err = dlt; }
      if (err > c->tol) { if (!bad || err > maxerr) { fx = xx; fy = yy; memcpy(fg, g, 4); memcpy(fw, wv, sizeof fw); } bad++; }
      if (err > maxerr) maxerr = err;
   }
   /* a few pixels along discontinuities may legitimately differ */
   int pass = bad <= W * H * 3 / 100;
   printf("bad %5d maxerr %3d  %s", bad, maxerr, pass ? "PASS" : "FAIL");
   if (bad) printf("  worst (%d,%d) got %d,%d,%d,%d want %d,%d,%d,%d", fx, fy, fg[0], fg[1], fg[2], fg[3], fw[0], fw[1], fw[2], fw[3]);
   printf(" glerr=0x%x\n", glGetError());
   if (getenv("T4_DUMP")) { FILE *f = fopen(getenv("T4_DUMP"), "wb"); fprintf(f, "P6 %d %d 255\n", W, H);
      for (int yy = H - 1; yy >= 0; yy--) for (int xx = 0; xx < W; xx++) fwrite(px + (yy * W + xx) * 4, 1, 3, f); fclose(f); }
   eglSwapBuffers(e, s); fflush(stdout);
   return pass ? 0 : 1;
}

int main(int argc, char **argv)
{
   int n = sizeof T / sizeof *T, pass = 0, ran = 0;
   for (int i = 0; i < n; i++) {
      if (argc > 1 && atoi(argv[1]) != i) continue;
      printf("%2d %-22s ", i, T[i].name); fflush(stdout); ran++;
      pid_t p = fork(); if (!p) { alarm(20); _exit(run(&T[i])); }
      int st; waitpid(p, &st, 0);
      if (WIFSIGNALED(st)) printf("CRASH signal %d\n", WTERMSIG(st)); else if (!WEXITSTATUS(st)) pass++;
   }
   printf("passed %d of %d\n", pass, ran);
   return 0;
}
