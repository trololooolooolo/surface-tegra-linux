// Shader feature matrix for the grate driver: each case draws a full-window quad in a child
// process (so a crash only loses that case) and prints the centre pixel vs the expected colour.
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <X11/Xlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#define VS "attribute vec4 p;attribute vec4 c;varying vec4 v;varying vec2 t;uniform vec4 uv;void main(){gl_Position=p;v=c;t=p.xy*0.5+0.5;}"
struct tc{const char*name,*vs,*fs;int r,g,b,a;};
static struct tc T[]={
 {"const colour",VS,"precision mediump float;void main(){gl_FragColor=vec4(0.0,1.0,0.0,1.0);}",0,255,0,255},
 {"const colour 2",VS,"precision mediump float;void main(){gl_FragColor=vec4(1.0,0.5,0.25,1.0);}",255,128,64,255},
 {"uniform colour",VS,"precision mediump float;uniform vec4 u;void main(){gl_FragColor=u;}",51,102,153,255},
 {"varying colour",VS,"precision mediump float;varying vec4 v;void main(){gl_FragColor=v;}",0,255,0,255},
 {"varying*uniform",VS,"precision mediump float;varying vec4 v;uniform vec4 u;void main(){gl_FragColor=v*u;}",0,102,0,255},
 {"varying+const",VS,"precision mediump float;varying vec4 v;void main(){gl_FragColor=v+vec4(0.5,0.0,0.5,0.0);}",128,255,128,255},
 {"vs uniform",  "attribute vec4 p;attribute vec4 c;varying vec4 v;uniform vec4 uv;void main(){gl_Position=p;v=uv;}","precision mediump float;varying vec4 v;void main(){gl_FragColor=v;}",255,0,255,255},
 {"vs mat4",     "attribute vec4 p;attribute vec4 c;varying vec4 v;uniform mat4 m;void main(){gl_Position=m*p;v=c;}","precision mediump float;varying vec4 v;void main(){gl_FragColor=v;}",0,255,0,255},
 {"texture",VS,"precision mediump float;varying vec2 t;uniform sampler2D s;void main(){gl_FragColor=texture2D(s,t);}",255,255,0,255},
 {"texture*varying",VS,"precision mediump float;varying vec2 t;varying vec4 v;uniform sampler2D s;void main(){gl_FragColor=texture2D(s,t)*v;}",0,255,0,255},
 {"texture alpha mix",VS,"precision mediump float;varying vec2 t;uniform sampler2D s;uniform vec4 u;void main(){vec4 x=texture2D(s,t);gl_FragColor=mix(u,x,0.5);}",153,179,77,255},
 {"blend src-alpha",VS,"precision mediump float;void main(){gl_FragColor=vec4(1.0,1.0,1.0,0.5);}",128,128,255,255},
 {"2 textures",VS,"precision mediump float;varying vec2 t;uniform sampler2D s;uniform sampler2D s2;void main(){gl_FragColor=texture2D(s,t)*texture2D(s2,t);}",0,255,0,255},
 {"discard-free if",VS,"precision mediump float;varying vec2 t;void main(){if(t.x>2.0)gl_FragColor=vec4(1.0,0.0,0.0,1.0);else gl_FragColor=vec4(0.0,0.0,1.0,1.0);}",0,0,255,255},
 {"fbo render+sample",VS,"precision mediump float;varying vec2 t;uniform sampler2D s;void main(){gl_FragColor=texture2D(s,t);}",0,255,255,255},
};
static GLuint sh(GLenum t,const char*s){GLuint h=glCreateShader(t);glShaderSource(h,1,&s,0);glCompileShader(h);GLint ok;glGetShaderiv(h,GL_COMPILE_STATUS,&ok);if(!ok){char b[300];glGetShaderInfoLog(h,300,0,b);printf("[compile fail: %.80s] ",b);}return h;}
static GLuint mktex(int r,int g,int b){unsigned char x[8*8*4];for(int i=0;i<64;i++){x[i*4]=r;x[i*4+1]=g;x[i*4+2]=b;x[i*4+3]=255;}GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,x);return t;}
static int run(struct tc*c,int idx){
  int W=256,H=256;Display*d=XOpenDisplay(0);Window w=XCreateSimpleWindow(d,DefaultRootWindow(d),700,300,W,H,0,0,0);XMapWindow(d,w);XSync(d,0);
  EGLDisplay e=eglGetDisplay((EGLNativeDisplayType)d);eglInitialize(e,0,0);
  EGLint ca[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_DEPTH_SIZE,16,EGL_NONE},n;EGLConfig cf;eglChooseConfig(e,ca,&cf,1,&n);
  EGLSurface s=eglCreateWindowSurface(e,cf,w,0);EGLint xa[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};EGLContext x=eglCreateContext(e,cf,EGL_NO_CONTEXT,xa);eglMakeCurrent(e,s,s,x);
  glViewport(0,0,W,H);glClearColor(0,0,1,1);glClear(GL_COLOR_BUFFER_BIT);
  GLuint p=glCreateProgram();glAttachShader(p,sh(GL_VERTEX_SHADER,c->vs));glAttachShader(p,sh(GL_FRAGMENT_SHADER,c->fs));glBindAttribLocation(p,0,"p");glBindAttribLocation(p,1,"c");glLinkProgram(p);
  GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){char b[300];glGetProgramInfoLog(p,300,0,b);printf("[link fail: %.80s] ",b);}
  glUseProgram(p);
  static const GLfloat q[]={-1,-1, 1,-1, -1,1, 1,1}, col[]={0,1,0,1, 0,1,0,1, 0,1,0,1, 0,1,0,1};
  static const GLfloat id[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
  glVertexAttribPointer(0,2,GL_FLOAT,0,0,q);glEnableVertexAttribArray(0);glVertexAttribPointer(1,4,GL_FLOAT,0,0,col);glEnableVertexAttribArray(1);
  GLint l;
  if((l=glGetUniformLocation(p,"u"))>=0)glUniform4f(l,0.2f,0.4f,0.6f,1.0f);
  if((l=glGetUniformLocation(p,"uv"))>=0)glUniform4f(l,1,0,1,1);
  if((l=glGetUniformLocation(p,"m"))>=0)glUniformMatrix4fv(l,1,0,id);
  if(strstr(c->fs,"sampler2D")){
    if(!strcmp(c->name,"fbo render+sample")){
      GLuint t;glGenTextures(1,&t);glBindTexture(GL_TEXTURE_2D,t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
      glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,64,64,0,GL_RGBA,GL_UNSIGNED_BYTE,0);
      GLuint f;glGenFramebuffers(1,&f);glBindFramebuffer(GL_FRAMEBUFFER,f);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,t,0);
      if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)printf("[fbo incomplete] ");
      glViewport(0,0,64,64);glClearColor(0,1,1,1);glClear(GL_COLOR_BUFFER_BIT);glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,W,H);
    } else {
      glActiveTexture(GL_TEXTURE1);mktex(0,255,0);glActiveTexture(GL_TEXTURE0);mktex(255,255,0);
      if(!strcmp(c->name,"2 textures")){glActiveTexture(GL_TEXTURE0);mktex(255,255,255);}
    }
    glUniform1i(glGetUniformLocation(p,"s"),0);if((l=glGetUniformLocation(p,"s2"))>=0)glUniform1i(l,1);
  }
  if(!strcmp(c->name,"blend src-alpha")){glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);}
  glDrawArrays(GL_TRIANGLE_STRIP,0,4);
  unsigned char px[4]={9,9,9,9};glReadPixels(W/2,H/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
  int okc=abs(px[0]-c->r)<=6&&abs(px[1]-c->g)<=6&&abs(px[2]-c->b)<=6;
  printf("got %3d %3d %3d %3d  want %3d %3d %3d  glerr=0x%x  %s\n",px[0],px[1],px[2],px[3],c->r,c->g,c->b,glGetError(),okc?"PASS":"FAIL");
  eglSwapBuffers(e,s);fflush(stdout);return okc?0:1;}
int main(int argc,char**argv){int n=sizeof T/sizeof*T,pass=0;
  for(int i=0;i<n;i++){ if(argc>1&&atoi(argv[1])!=i)continue; printf("%2d %-18s ",i,T[i].name);fflush(stdout);
    pid_t p=fork();if(!p){alarm(15);_exit(run(&T[i],i));}int st;waitpid(p,&st,0);
    if(WIFSIGNALED(st))printf("CRASH signal %d\n",WTERMSIG(st));else if(!WEXITSTATUS(st))pass++;}
  printf("passed %d of %d\n",pass,n);return 0;}
