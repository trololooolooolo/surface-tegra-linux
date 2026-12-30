// dumbread: how fast can the CPU read and write a tegra-drm dumb buffer (as llvmpipe does when it
// samples an app buffer) compared with ordinary memory? Usage: dumbread [/dev/dri/card1]
#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static double mbps(void*d,void*s,size_t n,int rep){double t=now();for(int i=0;i<rep;i++)memcpy(d,s,n);return rep*(n/1048576.0)/(now()-t);}
int main(int c,char**v){
  const char*dev=c>1?v[1]:"/dev/dri/card1"; int fd=open(dev,O_RDWR); if(fd<0){perror(dev);return 1;}
  struct drm_mode_create_dumb cr={.width=1920,.height=1080,.bpp=32};
  if(ioctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&cr)){perror("create_dumb");return 1;}
  struct drm_mode_map_dumb mp={.handle=cr.handle};
  if(ioctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&mp)){perror("map_dumb");return 1;}
  size_t n=cr.size; void*heap=malloc(n),*heap2=malloc(n); memset(heap,1,n); memset(heap2,2,n);
  void*rw=mmap(0,n,PROT_READ|PROT_WRITE,MAP_SHARED,fd,mp.offset);
  void*ro=mmap(0,n,PROT_READ,MAP_SHARED,fd,mp.offset);
  if(rw==MAP_FAILED){perror("mmap rw");return 1;}
  printf("buffer %zu bytes\n",n);
  printf("heap -> heap        : %7.0f MB/s\n",mbps(heap2,heap,n,10));
  printf("heap -> dumb (write): %7.0f MB/s\n",mbps(rw,heap,n,10));
  printf("dumb(rw map) -> heap: %7.0f MB/s\n",mbps(heap,rw,n,3));
  if(ro!=MAP_FAILED) printf("dumb(ro map) -> heap: %7.0f MB/s\n",mbps(heap,ro,n,3)); else perror("mmap ro");
  struct drm_prime_handle ph={.handle=cr.handle,.flags=O_RDWR|O_CLOEXEC};
  if(!ioctl(fd,DRM_IOCTL_PRIME_HANDLE_TO_FD,&ph)){
    void*db=mmap(0,n,PROT_READ|PROT_WRITE,MAP_SHARED,ph.fd,0);
    if(db!=MAP_FAILED) printf("dma-buf map  -> heap: %7.0f MB/s\n",mbps(heap,db,n,3)); else perror("mmap dmabuf");
  } else perror("prime");
  return 0; }
