"""Differential checks for page_memo=2. No Vulkan SDK, game or GPU needed."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

src = (Path(__file__).resolve().parents[1] / 'runtime/nvn/vk/vk_mem.c').read_text(encoding='utf-8')


def function(signature):
    start = src.index(signature)
    return src[start:src.index('\n}', start) + 2] + '\n'


code = r'''
#include <assert.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#define PAGE 4096
#define VKRED(...) ((void)0)
typedef uint64_t VkBuffer, VkDeviceSize;
typedef struct {
    uintptr_t base, lo, hi;
    unsigned npages;
    int nwin;
    uint64_t win_lo[2], win_n[2], buf[2];
    _Atomic int gpu_pending[3];
    int dirty[3];
} pool_t_;
static int page_needs(pool_t_ *p, uint64_t pg) { return p->dirty[pg]; }
static pool_t_ *g_pool[2];
static uintptr_t g_pool_lo[2];
static int g_npool = 2;
''' + src[src.index('typedef struct { pool_t_ *pool; uintptr_t next_start;'):
          src.index('static pool_route g_pool_route')] + function('static inline int route_matches(') + \
    function('static pool_t_ *pool_find_route(') + \
    '\n'.join(line for line in src.splitlines() if line.startswith(('static int win_of(', 'static int win_for('))) + \
    '\n' + function('static int pool_window(') + function('static inline int route_clean_binding(') + r'''
int main(void) {
    pool_t_ a = {.base=0, .lo=31, .hi=12270, .npages=3, .nwin=2,
                 .win_lo={0,8192}, .win_n={8192,4096}, .buf={81,82}};
    pool_t_ b = {.base=8192, .lo=9234, .hi=11000, .npages=1, .nwin=1,
                 .win_n={4096}, .buf={99}};
    g_pool[0]=&a; g_pool[1]=&b; g_pool_lo[0]=a.lo; g_pool_lo[1]=b.lo;
    pool_route r={0};
    assert(pool_find_route(100, 8, 1, &r, 12)==&a);
    assert(!route_clean_binding(&r,13,1,100,8,NULL,NULL));
    assert(!route_clean_binding(&r,12,2,100,8,NULL,NULL));
    assert(!route_clean_binding(&r,12,1,0,8,NULL,NULL));
    assert(!route_clean_binding(&r,12,1,100,0,NULL,NULL));
    assert(!route_clean_binding(&r,12,1,100,4097,NULL,NULL));
    assert(!route_clean_binding(&r,12,1,8191,2,NULL,NULL));
    assert(!route_clean_binding(&r,12,1,9234,1,NULL,NULL));
    assert(route_clean_binding(&r,12,1,4095,2,NULL,NULL));
    for (int i=0;i<2;i++) {
        a.gpu_pending[i]=1;
        assert(!route_clean_binding(&r,12,1,4095,2,NULL,NULL));
        a.gpu_pending[i]=0; a.dirty[i]=1;
        assert(!route_clean_binding(&r,12,1,4095,2,NULL,NULL));
        a.dirty[i]=0;
    }
    unsigned hits=0;
    for (uint64_t x=0;x<12300;x++) for (uint64_t n=1;n<=4096;n+=73) {
        uint64_t buf=0,off=0,ref,offset;
        int ok=route_clean_binding(&r,12,1,x,n,&buf,&off);
        pool_t_ *p=pool_find_route(x,n,1,NULL,12);
        if (ok) {
            assert(p && pool_window(p,x,n,&ref,&offset));
            assert(buf==ref && off==offset);
            hits++;
        } else {
            assert(!buf && !off);
            pool_find_route(x,n,1,&r,12);
        }
    }
    assert(hits>300000);
    printf("%u verified route hits\n",hits);
}
'''


if __name__ == '__main__':
    compiler = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('CC', 'cc')
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / 'route.c'
        binary = Path(work) / ('route.exe' if os.name == 'nt' else 'route')
        source.write_text(code, encoding='utf-8')
        subprocess.run([compiler, '-std=c17', '-O2', source, '-o', binary], check=True)
        subprocess.run([binary], check=True)
