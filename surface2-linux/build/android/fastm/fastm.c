// libs2fastm.so: fast float rounding for llvmpipe's generated code on 32-bit ARM.
// LLVM has no NEON instruction for vector round/floor on ARMv7, so llvmpipe's shaders call libm once
// per float (nearbyintf, floorf, ...). bionic's nearbyintf/rintf save and restore the FP environment
// (two FPSCR writes) on every call; these versions are a VFP convert each way. Preloaded into every
// Android process (overlay/vendor/etc/init). No libc dependency; softfp ABI as Android armv7 uses.
#define LIM 8388608.0f            /* 2^23: every float at or above is already an integer */
#define EXPORT __attribute__((visibility("default")))
static inline float fabs_(float x) { return __builtin_fabsf(x); }
static inline float rnd(float x) {  /* round to nearest even (FPSCR default mode) */
	float r;
	__asm__("vcvtr.s32.f32 %0, %1\n\tvcvt.f32.s32 %0, %0" : "=&t"(r) : "t"(x));
	return r;
}
static inline float trn(float x) { return (float)(int)x; }
static inline float sgn(float r, float x) { return __builtin_copysignf(r, x); }
EXPORT float s2_nearbyintf(float x) { return fabs_(x) < LIM ? sgn(rnd(x), x) : x; }
EXPORT float s2_rintf(float x)      { return fabs_(x) < LIM ? sgn(rnd(x), x) : x; }
EXPORT float s2_truncf(float x)     { return fabs_(x) < LIM ? sgn(trn(x), x) : x; }
EXPORT float s2_floorf(float x) { if (!(fabs_(x) < LIM)) return x; float t = trn(x); if (t > x) t -= 1.0f; return sgn(t, x); }
EXPORT float s2_ceilf(float x)  { if (!(fabs_(x) < LIM)) return x; float t = trn(x); if (t < x) t += 1.0f; return sgn(t, x); }
EXPORT float s2_roundf(float x) { if (!(fabs_(x) < LIM)) return x; float t = trn(x); float d = x - t; if (d >= 0.5f) t += 1.0f; else if (d <= -0.5f) t -= 1.0f; return sgn(t, x); }
