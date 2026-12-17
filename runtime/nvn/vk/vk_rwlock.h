// research/extreme-performance: a reader/writer lock that is one on Linux too. The SRWLOCK shim of host/linux/windows.h is a pthread mutex
// (it must be: SleepConditionVariableSRW waits on it), so there "shared" holders took turns. A lock no condition variable waits on can be a
// pthread rwlock instead, which gives Linux the semantics the code already has on Windows. Time blocked is counted when the first try fails.
// mode: 1 rwlock (default), 0 the mutex as before (an environment switch per lock, read once, for A/B measurements)
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <stdatomic.h>
#ifndef _WIN32
#include <pthread.h>
#endif
uint64_t now_ns(void);

typedef struct {
    SRWLOCK s;
#ifndef _WIN32
    pthread_rwlock_t rw;
#endif
    const char *env;   // NXRT_VK_..._RWLOCK
    int mode;          // -1 not read yet
    int def;           // the default mode when the variable is not set
    _Atomic uint64_t wait_ns, waits;
} vk_rw;
#ifndef _WIN32
#define VK_RW_INIT(env_name, dflt) {SRWLOCK_INIT, PTHREAD_RWLOCK_INITIALIZER, env_name, -1, dflt, 0, 0}
#else
#define VK_RW_INIT(env_name, dflt) {SRWLOCK_INIT, env_name, -1, dflt, 0, 0}
#endif

static inline int vk_rw_mode(vk_rw *l) {
    if (l->mode < 0) { const char *e = l->env ? getenv(l->env) : NULL; l->mode = e ? *e != '0' : l->def; }
    return l->mode;
}
static inline void vk_rw_blocked(vk_rw *l, uint64_t t) { atomic_fetch_add(&l->wait_ns, now_ns() - t); atomic_fetch_add(&l->waits, 1); }
#ifndef _WIN32
static inline void vk_rw_rd(vk_rw *l) {
    if (!vk_rw_mode(l)) { if (!TryAcquireSRWLockExclusive(&l->s)) { uint64_t t = now_ns(); AcquireSRWLockShared(&l->s); vk_rw_blocked(l, t); } return; }
    if (pthread_rwlock_tryrdlock(&l->rw)) { uint64_t t = now_ns(); pthread_rwlock_rdlock(&l->rw); vk_rw_blocked(l, t); }
}
static inline void vk_rw_rd_end(vk_rw *l) { if (vk_rw_mode(l)) pthread_rwlock_unlock(&l->rw); else ReleaseSRWLockShared(&l->s); }
static inline void vk_rw_wr(vk_rw *l) {
    if (!vk_rw_mode(l)) { if (!TryAcquireSRWLockExclusive(&l->s)) { uint64_t t = now_ns(); AcquireSRWLockExclusive(&l->s); vk_rw_blocked(l, t); } return; }
    if (pthread_rwlock_trywrlock(&l->rw)) { uint64_t t = now_ns(); pthread_rwlock_wrlock(&l->rw); vk_rw_blocked(l, t); }
}
static inline void vk_rw_wr_end(vk_rw *l) { if (vk_rw_mode(l)) pthread_rwlock_unlock(&l->rw); else ReleaseSRWLockExclusive(&l->s); }
#else
static inline void vk_rw_rd(vk_rw *l) { if (!TryAcquireSRWLockShared(&l->s)) { uint64_t t = now_ns(); AcquireSRWLockShared(&l->s); vk_rw_blocked(l, t); } }
static inline void vk_rw_rd_end(vk_rw *l) { ReleaseSRWLockShared(&l->s); }
static inline void vk_rw_wr(vk_rw *l) { if (!TryAcquireSRWLockExclusive(&l->s)) { uint64_t t = now_ns(); AcquireSRWLockExclusive(&l->s); vk_rw_blocked(l, t); } }
static inline void vk_rw_wr_end(vk_rw *l) { ReleaseSRWLockExclusive(&l->s); }
#endif
