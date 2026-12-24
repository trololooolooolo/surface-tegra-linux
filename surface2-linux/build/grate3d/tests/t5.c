/* Depth buffer check: t5 <width> <height>. Several frames, each clears colour and depth and
 * draws three full-window quads at different depths; reports pixels with the wrong winner. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GLuint sh(GLenum t, const char *s) { GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, 0); glCompileShader(h); return h; }

int main(int argc, char **argv)
{
   int W = argc > 1 ? atoi(argv[1]) : 300, H = argc > 2 ? atoi(argv[2]) : 300;
   Display *d = XOpenDisplay(0);
   Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 600, 200, W, H, 0, 0, 0);
   XMapWindow(d, w); XSync(d, 0);
   EGLDisplay e = eglGetDisplay((EGLNativeDisplayType)d); eglInitialize(e, 0, 0);
   EGLint ca[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE }, n;
   EGLConfig cf; eglChooseConfig(e, ca, &cf, 1, &n);
   EGLSurface s = eglCreateWindowSurface(e, cf, w, 0);
   EGLint xa[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   EGLContext x = eglCreateContext(e, cf, EGL_NO_CONTEXT, xa); eglMakeCurrent(e, s, s, x);
   GLuint p = glCreateProgram();
   glAttachShader(p, sh(GL_VERTEX_SHADER, "attribute vec4 p;uniform float z;void main(){gl_Position=vec4(p.xy,z,1.);}"));
   glAttachShader(p, sh(GL_FRAGMENT_SHADER, "precision mediump float;uniform vec4 u;void main(){gl_FragColor=u;}"));
   glBindAttribLocation(p, 0, "p"); glLinkProgram(p); glUseProgram(p);
   static const GLfloat q[] = { -1, -1, 1, -1, -1, 1, 1, 1 };
   glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, q); glEnableVertexAttribArray(0);
   GLint uz = glGetUniformLocation(p, "z"), uc = glGetUniformLocation(p, "u");
   glViewport(0, 0, W, H); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LESS);
   unsigned char *px = malloc(W * H * 4);
   for (int f = 0; f < 4; f++) {
      /* odd frames put the winning layer first, even frames in the middle */
      float zs[3] = { 0.5f, f & 1 ? 0.8f : -0.2f, f & 1 ? 0.9f : 0.8f };
      int win = f & 1 ? 0 : 1;
      glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      for (int i = 0; i < 3; i++) {
         glUniform1f(uz, zs[i]); glUniform4f(uc, i == 0, i == 1, i == 2, 1);
         glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
      }
      glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
      int bad = 0, cnt[4] = { 0 };
      for (int i = 0; i < W * H; i++) {
         int c = px[i * 4] > 128 ? 0 : px[i * 4 + 1] > 128 ? 1 : px[i * 4 + 2] > 128 ? 2 : 3;
         cnt[c]++; if (c != win) bad++;
      }
      printf("frame %d: winner layer %d, wrong pixels %d of %d (red %d green %d blue %d none %d)\n", f, win, bad, W * H, cnt[0], cnt[1], cnt[2], cnt[3]);
      if (bad && f == 0) {
         for (int y = 0; y < H && y < 64; y += 4) { for (int xx = 0; xx < W && xx < 128; xx += 2) { unsigned char *g = px + (y * W + xx) * 4; putchar(g[0] > 128 ? 'R' : g[1] > 128 ? 'G' : g[2] > 128 ? 'B' : '.'); } putchar('\n'); }
      }
      eglSwapBuffers(e, s);
   }
   return 0;
}
