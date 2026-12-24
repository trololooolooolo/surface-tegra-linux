/* t9-shcap: compiles and draws with every shader pair captured by MESA_SHADER_CAPTURE_PATH.
 * Usage: t9-shcap DIR/*.shader_test   (prints the file name, then whatever the driver says)
 * Finds which application shaders the fragment compiler rejects. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *section(const char *text, const char *name)
{
   const char *s = strstr(text, name), *e;
   if (!s) return NULL;
   s = strchr(s, '\n') + 1;
   e = strstr(s, "\n[");
   size_t n = e ? (size_t)(e - s) : strlen(s);
   char *r = malloc(n + 1); memcpy(r, s, n); r[n] = 0;
   return r;
}

static GLuint sh(GLenum type, const char *src)
{
   GLuint s = glCreateShader(type); GLint ok;
   glShaderSource(s, 1, &src, NULL); glCompileShader(s);
   glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
   if (!ok) { char b[200]; glGetShaderInfoLog(s, 200, 0, b); printf("  compile: %.150s\n", b); }
   return s;
}

int main(int argc, char **argv)
{
   Display *d = XOpenDisplay(NULL);
   Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 64, 64, 0, 0, 0);
   XMapWindow(d, w); XSync(d, 0);
   EGLDisplay ed = eglGetDisplay((EGLNativeDisplayType)d);
   eglInitialize(ed, 0, 0);
   EGLint at[] = { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_NONE }, n;
   EGLConfig cfg; eglChooseConfig(ed, at, &cfg, 1, &n);
   EGLint ca[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   EGLSurface es = eglCreateWindowSurface(ed, cfg, w, 0);
   EGLContext ec = eglCreateContext(ed, cfg, 0, ca);
   eglMakeCurrent(ed, es, es, ec);
   static const GLfloat q[] = { -1, -1, 0, 1, 1, -1, 0, 1, 0, 1, 0, 1 };
   GLuint tex; unsigned char px[16] = { 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255 };
   glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
   glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 2, 2, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
   glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);

   for (int i = 1; i < argc; i++) {
      FILE *f = fopen(argv[i], "r"); if (!f) continue;
      static char text[200000]; size_t len = fread(text, 1, sizeof(text) - 1, f); text[len] = 0; fclose(f);
      char *vs = section(text, "[vertex shader]"), *fs = section(text, "[fragment shader]");
      if (!vs || !fs) continue;
      printf("%s\n", argv[i]); fflush(stdout);
      GLuint p = glCreateProgram(); GLint ok;
      glAttachShader(p, sh(GL_VERTEX_SHADER, vs)); glAttachShader(p, sh(GL_FRAGMENT_SHADER, fs));
      glLinkProgram(p); glGetProgramiv(p, GL_LINK_STATUS, &ok);
      if (!ok) { char b[200]; glGetProgramInfoLog(p, 200, 0, b); printf("  link: %.150s\n", b); }
      glUseProgram(p);
      for (int a = 0; a < 8; a++) { glVertexAttribPointer(a, 4, GL_FLOAT, 0, 0, q); glEnableVertexAttribArray(a); }
      for (int blend = 0; blend < 2; blend++) {
         if (blend) { glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); } else glDisable(GL_BLEND);
         glDrawArrays(GL_TRIANGLES, 0, 3);
      }
      /* WebKit's rounded-rectangle clip: the loop count is a uniform */
      GLint rr = glGetUniformLocation(p, "u_roundedRectNumber");
      for (int k = 1; rr >= 0 && k <= 2; k++) {
         glUniform1i(rr, k);
         glDrawArrays(GL_TRIANGLES, 0, 3);
         glFinish();
         printf("  (drawn with %d rounded rectangle%s)\n", k, k > 1 ? "s" : ""); fflush(stdout);
      }
      glFinish(); fflush(stdout); fflush(stderr);
      glDeleteProgram(p); free(vs); free(fs);
   }
   return 0;
}
