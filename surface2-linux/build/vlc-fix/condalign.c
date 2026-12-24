/*
 * LD_PRELOAD shim for VLC 3.0.23 on Ubuntu 26.04 armhf.
 *
 * glibc's condition variables use 64-bit atomics (LDREXD/STREXD), which fault on ARM when the
 * pthread_cond_t is not 8-byte aligned. VLC places some condition variables at addresses that
 * are only 4-byte aligned -> SIGBUS ("alignment exception") as soon as a video starts.
 * This shim redirects every misaligned condition variable to a properly aligned shadow object.
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <dlfcn.h>

#define NB 1024
struct ent { struct ent *next; void *key; pthread_cond_t cond; };
static struct ent *tab[NB];
static pthread_mutex_t tab_lock = PTHREAD_MUTEX_INITIALIZER;

static int (*r_init)(pthread_cond_t *, const pthread_condattr_t *);
static int (*r_destroy)(pthread_cond_t *);
static int (*r_signal)(pthread_cond_t *);
static int (*r_broadcast)(pthread_cond_t *);
static int (*r_wait)(pthread_cond_t *, pthread_mutex_t *);
static int (*r_timedwait)(pthread_cond_t *, pthread_mutex_t *, const void *);
static int (*r_timedwait64)(pthread_cond_t *, pthread_mutex_t *, const void *);
static int (*r_clockwait)(pthread_cond_t *, pthread_mutex_t *, clockid_t, const void *);
static int (*r_clockwait64)(pthread_cond_t *, pthread_mutex_t *, clockid_t, const void *);

__attribute__((constructor)) static void setup(void)
{
    r_init = dlsym(RTLD_NEXT, "pthread_cond_init");
    r_destroy = dlsym(RTLD_NEXT, "pthread_cond_destroy");
    r_signal = dlsym(RTLD_NEXT, "pthread_cond_signal");
    r_broadcast = dlsym(RTLD_NEXT, "pthread_cond_broadcast");
    r_wait = dlsym(RTLD_NEXT, "pthread_cond_wait");
    r_timedwait = dlsym(RTLD_NEXT, "pthread_cond_timedwait");
    r_timedwait64 = dlsym(RTLD_NEXT, "__pthread_cond_timedwait64");
    r_clockwait = dlsym(RTLD_NEXT, "pthread_cond_clockwait");
    r_clockwait64 = dlsym(RTLD_NEXT, "__pthread_cond_clockwait64");
}

static inline int bad(const void *p) { return ((uintptr_t)p & 7) != 0; }
static inline unsigned hash(const void *p) { return ((uintptr_t)p >> 2) * 2654435761u >> 22; }

/* find the shadow of a misaligned cond; create it when missing (covers static initialisers);
 * attr != NULL / fresh != 0 forces re-initialisation (pthread_cond_init on a reused address). */
static pthread_cond_t *shadow(void *key, const pthread_condattr_t *attr, int fresh)
{
    struct ent *e;
    unsigned h = hash(key);

    pthread_mutex_lock(&tab_lock);
    for (e = tab[h]; e; e = e->next)
        if (e->key == key)
            break;
    if (!e) {
        if (posix_memalign((void **)&e, 16, sizeof(*e))) abort();
        e->key = key;
        e->next = tab[h];
        tab[h] = e;
        fresh = 1;
    }
    if (fresh) {
        memset(&e->cond, 0, sizeof(e->cond));
        r_init(&e->cond, attr);
    }
    pthread_mutex_unlock(&tab_lock);
    return &e->cond;
}

static void drop(void *key)
{
    struct ent **pp, *e;

    pthread_mutex_lock(&tab_lock);
    for (pp = &tab[hash(key)]; (e = *pp); pp = &e->next)
        if (e->key == key) {
            *pp = e->next;
            r_destroy(&e->cond);
            free(e);
            break;
        }
    pthread_mutex_unlock(&tab_lock);
}

#define C(c) (bad(c) ? shadow((c), NULL, 0) : (c))

int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a)
{
    if (!r_init) setup();
    if (bad(c)) { shadow(c, a, 1); return 0; }
    return r_init(c, a);
}
int pthread_cond_destroy(pthread_cond_t *c)
{
    if (bad(c)) { drop(c); return 0; }
    return r_destroy(c);
}
int pthread_cond_signal(pthread_cond_t *c) { return r_signal(C(c)); }
int pthread_cond_broadcast(pthread_cond_t *c) { return r_broadcast(C(c)); }
int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { return r_wait(C(c), m); }
int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t)
{ return r_timedwait(C(c), m, t); }
int __pthread_cond_timedwait64(pthread_cond_t *c, pthread_mutex_t *m, const void *t)
{ return r_timedwait64(C(c), m, t); }
int pthread_cond_clockwait(pthread_cond_t *c, pthread_mutex_t *m, clockid_t k, const struct timespec *t)
{ return r_clockwait(C(c), m, k, t); }
int __pthread_cond_clockwait64(pthread_cond_t *c, pthread_mutex_t *m, clockid_t k, const void *t)
{ return r_clockwait64(C(c), m, k, t); }
