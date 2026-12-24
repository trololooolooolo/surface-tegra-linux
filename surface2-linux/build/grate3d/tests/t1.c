// Minimal GLES2 probe for the grate driver: clear / triangle / textured quad, verified with
// glReadPixels, on an X11 window. Usage: t1 [frames]
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec/1e9;}
static GLuint sh(GLenum t,const char*s){GLuint h=glCreateShader(t);glShaderSource(h,1,&s,0);glCompileShader(h);GLint ok;glGetShaderiv(h,GL_COMPILE_STATUS,&ok);if(!ok){char b[512];glGetShaderInfoLog(h,512,0,b);printf("shader fail: %s\n",b);}return h;}
static GLuint prog(const char*v,const char*f){GLuint p=glCreateProgram();glAttachShader(p,sh(GL_VERTEX_SHADER,v));glAttachShader(p,sh(GL_FRAGMENT_SHADER,f));glBindAttribLocation(p,0,"p");glBindAttribLocation(p,1,"c");glLinkProgram(p);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char b[512];glGetProgramInfoLog(p,512,0,b);printf("link fail: %s\n",b);}return p;}
static void px(const char*n,int x,int y){unsigned char c[4]={0};glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);printf("%-22s (%3d,%3d) = %3d %3d %3d %3d  glerr=0x%x\n",n,x,y,c[0],c[1],c[2],c[3],glGetError());}
int main(int argc,char**argv){
  int frames=argc>1?atoi(argv[1]):120, W=512,H=512;
  Display*d=XOpenDisplay(0);Window w=XCreateSimpleWindow(d,DefaultRootWindow(d),600,200,W,H,0,0,0);XStoreName(d,w,"grate-t1");XMapWindow(d,w);XSync(d,0);
  EGLDisplay e=eglGetDisplay((EGLNativeDisplayType)d);eglInitialize(e,0,0);
  EGLint ca[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE},n;EGLConfig c;
  if(!eglChooseConfig(e,ca,&c,1,&n)||!n){printf("no config\n");return 1;}
  EGLSurface s=eglCreateWindowSurface(e,c,w,0);EGLint xa[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
  EGLContext x=eglCreateContext(e,c,EGL_NO_CONTEXT,xa);if(!eglMakeCurrent(e,s,s,x)){printf("makecurrent fail 0x%x\n",eglGetError());return 1;}
  printf("renderer: %s / %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
  glViewport(0,0,W,H);
  glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);px("clear red",10,10);
  glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);px("clear blue",10,10);
  GLuint p=prog("attribute vec4 p;attribute vec4 c;varying vec4 v;void main(){gl_Position=p;v=c;}","precision mediump float;varying vec4 v;void main(){gl_FragColor=v;}");
  static const GLfloat tri[]={-1,-1, 1,-1, 0,1}, col[]={0,1,0,1, 0,1,0,1, 0,1,0,1};
  glUseProgram(p);glVertexAttribPointer(0,2,GL_FLOAT,0,0,tri);glEnableVertexAttribArray(0);glVertexAttribPointer(1,4,GL_FLOAT,0,0,col);glEnableVertexAttribArray(1);
  glDrawArrays(GL_TRIANGLES,0,3);px("green tri centre",W/2,H/3);px("outside tri",5,H-5);
  // texture
  GLuint p2=prog("attribute vec4 p;attribute vec4 c;varying vec2 t;void main(){gl_Position=p;t=c.xy;}","precision mediump float;varying vec2 t;uniform sampler2D s;void main(){gl_FragColor=texture2D(s,t);}");
  static unsigned char tex[4*4*4];for(int i=0;i<16;i++){tex[i*4]=255;tex[i*4+1]=255;tex[i*4+2]=0;tex[i*4+3]=255;}
  GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,4,4,0,GL_RGBA,GL_UNSIGNED_BYTE,tex);
  static const GLfloat q[]={-1,-1, 1,-1, -1,1, 1,1}, uv[]={0,0,0,0, 1,0,0,0, 0,1,0,0, 1,1,0,0};
  glUseProgram(p2);glUniform1i(glGetUniformLocation(p2,"s"),0);glVertexAttribPointer(0,2,GL_FLOAT,0,0,q);glVertexAttribPointer(1,4,GL_FLOAT,0,0,uv);
  glDrawArrays(GL_TRIANGLE_STRIP,0,4);px("yellow textured quad",W/2,H/2);
  eglSwapBuffers(e,s);
  // throughput: one triangle + swap per frame
  glUseProgram(p);glVertexAttribPointer(0,2,GL_FLOAT,0,0,tri);glVertexAttribPointer(1,4,GL_FLOAT,0,0,col);
  double t0=now();
  for(int i=0;i<frames;i++){glClearColor(i%2,0,0.3f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);eglSwapBuffers(e,s);}
  glFinish();double dt=now()-t0;printf("%d frames in %.2f s = %.1f fps\n",frames,dt,frames/dt);
  return 0;}
