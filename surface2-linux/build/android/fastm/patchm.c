// Constructor of libs2fastm.so: redirect bionic libm's float rounding functions to the fast versions
// in fastm.c, in this process only. The library is a DT_NEEDED of the patched libgallium_dri.so, so
// it is loaded exactly where llvmpipe runs (LD_PRELOAD for everything stops Android from booting:
// binaries in APEX linker namespaces cannot find the library and the linker aborts them).
// Each libm function's first 8 bytes become "ldr pc, [pc, #-4]; .word target" (ARM) or the Thumb-2
// equivalent. Set S2FASTM=0 in the environment to leave libm alone.
#include <stddef.h>
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int mprotect(void *, size_t, int);
extern char *getenv(const char *);
extern int __android_log_print(int, const char *, const char *, ...);
float s2_nearbyintf(float), s2_rintf(float), s2_truncf(float), s2_floorf(float), s2_ceilf(float), s2_roundf(float);

static void flush(void *a, void *b)   /* __ARM_NR_cacheflush */
{
	register unsigned long r0 __asm__("r0") = (unsigned long)a;
	register unsigned long r1 __asm__("r1") = (unsigned long)b;
	register unsigned long r2 __asm__("r2") = 0;
	register unsigned long r7 __asm__("r7") = 0xf0002;
	__asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
}

static long sc(long nr, long a0, long a1, long a2, long a3)
{
	register long r0 __asm__("r0") = a0; register long r1 __asm__("r1") = a1;
	register long r2 __asm__("r2") = a2; register long r3 __asm__("r3") = a3;
	register long r7 __asm__("r7") = nr;
	__asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");
	return r0;
}

/* Sandboxed processes (media.swcodec under minijail) are killed for mprotect(PROT_EXEC): never patch
 * when a seccomp filter is active. Unknown state counts as sandboxed. */
static int sandboxed(void)
{
	static char b[2048];
	long fd = sc(322 /* openat */, -100, (long)"/proc/self/status", 0, 0), n, i;
	if (fd < 0) return 1;
	n = sc(3 /* read */, fd, (long)b, sizeof(b) - 1, 0); sc(6 /* close */, fd, 0, 0, 0);
	if (n <= 0) return 1;
	b[n] = 0;
	for (i = 0; i + 9 < n; i++)
		if (b[i] == 'S' && b[i+1] == 'e' && b[i+2] == 'c' && b[i+3] == 'c' && b[i+4] == 'o' && b[i+5] == 'm' && b[i+6] == 'p' && b[i+7] == ':')
			return b[i+9] != '0';
	return 1;
}

static int patch(void *lm, const char *name, void *target)
{
	unsigned long f = (unsigned long)dlsym(lm, name);
	if (!f || f == (unsigned long)target) return 0;
	unsigned char *p = (unsigned char *)(f & ~1UL);
	unsigned long page = (unsigned long)p & ~4095UL;
	if (mprotect((void *)page, 8192, 7)) return 0;
	unsigned int t = (unsigned int)target;
	if (f & 1) {                       /* Thumb: [nop] ; ldr.w pc, [pc] ; .word */
		unsigned short *q = (unsigned short *)p;
		if ((unsigned long)p & 2) *q++ = 0xbf00;
		*q++ = 0xf8df; *q++ = 0xf000;
		*(unsigned int *)q = t;
	} else {                           /* ARM: ldr pc, [pc, #-4] ; .word */
		((unsigned int *)p)[0] = 0xe51ff004;
		((unsigned int *)p)[1] = t;
	}
	flush(p, p + 16);
	mprotect((void *)page, 8192, 5);
	return 1;
}

__attribute__((constructor)) static void s2fastm_init(void)
{
	const char *e = getenv("S2FASTM");
	if (e && e[0] == '0') return;
	if (sandboxed()) return;
	void *lm = dlopen("libm.so", 2);
	if (!lm) return;
	int n = patch(lm, "nearbyintf", s2_nearbyintf) + patch(lm, "rintf", s2_rintf) + patch(lm, "truncf", s2_truncf)
	      + patch(lm, "floorf", s2_floorf) + patch(lm, "ceilf", s2_ceilf) + patch(lm, "roundf", s2_roundf);
	__android_log_print(4, "s2fastm", "libm rounding functions redirected: %d of 6", n);
}
