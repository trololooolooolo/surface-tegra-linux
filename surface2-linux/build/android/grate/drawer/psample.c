/* psample.c: sample the user/kernel IP of given threads with perf_event_open (cycles or cpu-clock,
 * no ptrace: the threads are never stopped). Output: "tid ip" per sample, then /proc/<pid>/maps.
 * usage: psample <seconds> <freq> <pid> <tid>... ; build in the sidecar: gcc -O2 -o psample psample.c
 * PSAMPLE_KSTACK=1: also the kernel call chain of each sample ("tid ip k1,k2,..."). */
#include <linux/perf_event.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <time.h>
#include <stdint.h>

#define PAGES 64
static int kstack;
struct ev { int fd; struct perf_event_mmap_page *m; int tid; };

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static void drain(struct ev *e)
{
   struct perf_event_mmap_page *m = e->m;
   uint64_t head = m->data_head; __sync_synchronize();
   uint64_t tail = m->data_tail;
   char *base = (char *)m + getpagesize(); size_t size = (size_t)PAGES * getpagesize();
   while (tail < head) {
      struct perf_event_header h; char buf[1024];
      for (size_t i = 0; i < sizeof(h); i++) ((char *)&h)[i] = base[(tail + i) % size];
      for (size_t i = 0; i < h.size && i < sizeof(buf); i++) buf[i] = base[(tail + i) % size];
      if (h.type == PERF_RECORD_SAMPLE) {
         uint64_t ip = *(uint64_t *)(buf + sizeof(h));
         uint32_t tid = *(uint32_t *)(buf + sizeof(h) + 12);
         printf("%u %llx", tid, (unsigned long long)ip);
         if (kstack && h.size >= sizeof(h) + 24) {
            uint64_t nr = *(uint64_t *)(buf + sizeof(h) + 16);
            uint64_t *cc = (uint64_t *)(buf + sizeof(h) + 24);
            putchar(' ');
            for (uint64_t k = 0; k < nr && (char *)(cc + k + 1) <= buf + sizeof(buf) && (char *)(cc + k + 1) <= buf + h.size; k++)
               if (cc[k] < (uint64_t)-4096) printf("%llx,", (unsigned long long)cc[k]);
         }
         putchar('\n');
      }
      tail += h.size;
   }
   __sync_synchronize(); m->data_tail = tail;
}

int main(int argc, char **argv)
{
   if (argc < 5) { fprintf(stderr, "usage: psample secs freq pid tid...\n"); return 2; }
   kstack = getenv("PSAMPLE_KSTACK") != NULL;
   double secs = atof(argv[1]); int freq = atoi(argv[2]), pid = atoi(argv[3]), n = argc - 4;
   struct ev *e = calloc(n, sizeof(*e));
   for (int i = 0; i < n; i++) {
      struct perf_event_attr a; memset(&a, 0, sizeof(a));
      a.size = sizeof(a); a.type = PERF_TYPE_SOFTWARE; a.config = PERF_COUNT_SW_TASK_CLOCK;
      a.freq = 1; a.sample_freq = freq; a.sample_type = PERF_SAMPLE_IP | PERF_SAMPLE_TID | (kstack ? PERF_SAMPLE_CALLCHAIN : 0);
      a.exclude_callchain_user = 1;
      a.wakeup_events = 1;
      e[i].tid = atoi(argv[4 + i]);
      e[i].fd = syscall(__NR_perf_event_open, &a, e[i].tid, -1, -1, 0);
      if (e[i].fd < 0) { perror("perf_event_open"); return 1; }
      e[i].m = mmap(NULL, (PAGES + 1) * getpagesize(), PROT_READ | PROT_WRITE, MAP_SHARED, e[i].fd, 0);
      if (e[i].m == MAP_FAILED) { perror("mmap"); return 1; }
   }
   double end = now() + secs;
   while (now() < end) { usleep(20000); for (int i = 0; i < n; i++) drain(&e[i]); }
   for (int i = 0; i < n; i++) { drain(&e[i]); close(e[i].fd); }
   char p[64], l[512]; snprintf(p, sizeof(p), "/proc/%d/maps", pid);
   FILE *f = fopen(p, "r"); printf("MAPS\n");
   while (f && fgets(l, sizeof(l), f)) fputs(l, stdout);
   return 0;
}
