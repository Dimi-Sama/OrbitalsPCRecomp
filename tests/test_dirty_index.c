// Host test of the sorted pool index in runtime/nvn/gfx/nvn_dirty.c: a write-back lands in one pool while a level unloads and other pools go, one after the other.
// The landing waits in its protection change, in the middle of its walk over the index, until 20 pools are gone (20 rebuilds). The index it walks has to outlive that.
//   gcc -std=gnu17 -O1 -g -fsanitize=address,undefined -include stddef.h -include windows.h -Iruntime/nvn/host/linux -Iruntime/nvn/host -Iruntime/nvn/gfx -Iruntime/nvn/gen \
//       tests/test_dirty_index.c -o /tmp/dirty-index -lpthread && /tmp/dirty-index
#include <windows.h>
#include <pthread.h>
#include <semaphore.h>
static __thread int t_wait;   // this thread's next protection change waits for the pools to go
static sem_t g_inside, g_gone;
static BOOL test_protect(void *a, size_t n, DWORD prot, DWORD *old) {
    if (t_wait) { t_wait = 0; sem_post(&g_inside); sem_wait(&g_gone); }
    return VirtualProtect(a, n, prot, old);
}
#define VirtualProtect test_protect
#include "nvn_dirty.c"
#undef VirtualProtect
#include <stdarg.h>

static int g_failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_failures++; } } while (0)
static void (*g_prepare)(void *, size_t);
volatile int g_swr_trace_on;
unsigned long long swr_trace_ts(void) { return 0; }
void swr_trace_span(const char *name, unsigned long long t0) { (void)name; (void)t0; }
void dm_fault_hook_register(int (*fn)(void *, int, void *)) { (void)fn; }
void dm_guest_write_prep_register(void (*fn)(void *, size_t)) { g_prepare = fn; }
void dm_fault_wp_register(int (*fn)(void *)) { (void)fn; }
void nxrt_logf(const char *fmt, ...) { va_list v; va_start(v, fmt); vprintf(fmt, v); va_end(v); putchar('\n'); }
_Noreturn void nxrt_die(const char *fmt, ...) { va_list v; va_start(v, fmt); vprintf(fmt, v); va_end(v); putchar('\n'); exit(2); }

enum { POOLS = 64, SIZE = 1 << 16, TARGET = 40, GONE = 20 };
static uint8_t *g_mem;
static uint8_t *pool(int i) { return g_mem + (size_t)i * 2 * SIZE; }
static void *land(void *arg) { (void)arg; t_wait = 1; g_prepare(pool(TARGET), 256); return NULL; }

int main(void) {
    sem_init(&g_inside, 0, 0); sem_init(&g_gone, 0, 0);
    g_mem = VirtualAlloc(NULL, (size_t)POOLS * 2 * SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    for (int i = 0; i < POOLS; i++) { nvn_dirty_add_range(pool(i), SIZE); nvn_dirty_protect(pool(i), SIZE); }
    uint64_t before = nvn_dirty_now();
    pthread_t t; pthread_create(&t, NULL, land, NULL);
    sem_wait(&g_inside);
    for (int i = 0; i < GONE; i++) nvn_dirty_remove_range(pool(i));
    sem_post(&g_gone); pthread_join(t, NULL);
    // Only the first page of the target pool was written, everything else is still protected and unchanged
    size_t pg = (size_t)getpagesize();
    CHECK(!nvn_dirty_page_protected(pool(TARGET)) && nvn_dirty_since(pool(TARGET), 256, before));
    for (int i = GONE; i < POOLS; i++) for (size_t o = i == TARGET ? pg : 0; o < SIZE; o += pg) CHECK(nvn_dirty_page_protected(pool(i) + o));
    for (int i = 0; i < GONE; i++) { CHECK(!nvn_dirty_tracked(pool(i), SIZE)); pool(i)[0] = 1; }   // gone, and writable again
    puts(g_failures ? "FAILED" : "OK"); return g_failures != 0;
}
