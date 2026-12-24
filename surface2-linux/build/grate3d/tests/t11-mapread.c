/* t11-mapread: how fast the CPU reads a GPU buffer through gbm_bo_map (what WebKit's UI process does with
 * every frame) compared with ordinary memory.
 * gcc -O2 t11-mapread.c -o t11 -lgbm */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <gbm.h>

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

int main(int argc, char **argv)
{
    int W = 1600, H = 950, fd = open(argc > 1 ? argv[1] : "/dev/dri/renderD128", O_RDWR);
    struct gbm_device *g = gbm_create_device(fd);
    if (!g) { perror("gbm_create_device"); return 1; }
    struct gbm_bo *bo = gbm_bo_create(g, W, H, GBM_FORMAT_ARGB8888, GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
    if (!bo) { fprintf(stderr, "gbm_bo_create failed\n"); return 1; }
    unsigned char *dst = malloc(W * H * 4), *src2 = malloc(W * H * 4);
    memset(dst, 1, W * H * 4); memset(src2, 2, W * H * 4);
    for (int pass = 0; pass < 3; pass++) {
        uint32_t stride; void *md = NULL;
        double t0 = now();
        unsigned char *p = gbm_bo_map(bo, 0, 0, W, H, pass == 2 ? GBM_BO_TRANSFER_READ_WRITE : GBM_BO_TRANSFER_READ, &stride, &md);
        double t1 = now();
        if (!p) { fprintf(stderr, "map failed\n"); return 1; }
        for (int y = 0; y < H; y++) memcpy(dst + y * W * 4, p + y * stride, W * 4);
        double t2 = now();
        unsigned long s = 0;
        for (int y = 0; y < H; y++) { const unsigned *r = (const unsigned *)(p + y * stride); for (int x = 0; x < W; x++) s += r[x]; }
        double t3 = now();
        gbm_bo_unmap(bo, md);
        fprintf(stderr, "%lu\r", s); printf("GPU buffer %s: map %.1f ms, memcpy %.1f ms (%.0f MB/s), word-by-word read %.1f ms (%.0f MB/s)\n",
               pass == 2 ? "read-write" : "read", (t1 - t0) * 1e3, (t2 - t1) * 1e3, W * H * 4 / 1e6 / (t2 - t1), (t3 - t2) * 1e3, W * H * 4 / 1e6 / (t3 - t2) + 0 * s);
    }
    double t0 = now(); memcpy(dst, src2, W * H * 4); double t1 = now(); fprintf(stderr, "%d\r", dst[12345]);
    printf("ordinary memory: memcpy %.1f ms (%.0f MB/s)\n", (t1 - t0) * 1e3, W * H * 4 / 1e6 / (t1 - t0));
    return 0;
}
