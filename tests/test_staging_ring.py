"""Exercise the actual Vulkan staging ring (vk_mem.c) with a mock GPU timeline.
Run with python tests/test_staging_ring.py [C compiler]. Requires no GPU or game.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

src = (Path(__file__).resolve().parents[1] / 'runtime/nvn/vk/vk_mem.c').read_text(encoding='utf-8')
state = src.index('static struct {\n    VkBuffer buf; vk_alloc mem; uint8_t *map; VkDeviceSize size, head, tail; int wrapped;')
code = ('''
#include <assert.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint64_t VkDeviceSize;
typedef uintptr_t VkBuffer;
typedef int SRWLOCK;
typedef struct {VkDeviceSize off; uint8_t *map; int mem;} vk_alloc;
typedef struct {int type; const void *next; int flags; VkDeviceSize size; int usage,sharing,families; const void *family;} VkBufferCreateInfo;
typedef struct {VkDeviceSize size;} VkMemoryRequirements;
enum {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_SHARING_MODE_EXCLUSIVE, VK_SUCCESS=0, VK_NULL_HANDLE=0};
enum {VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT=1, VK_MEMORY_PROPERTY_HOST_COHERENT_BIT=2, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT=4, ST_Q=32768};
static struct {int dev; _Atomic uint64_t tl_done;} g_vk;
static _Atomic uint64_t s_st_bytes,s_st_ovf,s_st_waits;
static uint8_t dummy[64];
static VkBuffer made=100;
#define AcquireSRWLockExclusive(x) (void)(x)
#define ReleaseSRWLockExclusive(x) (void)(x)
#define VKRED(...) abort()
static void vks_wait(uint64_t v,uint64_t ns){(void)ns; assert(v); if(g_vk.tl_done<v)g_vk.tl_done=v;}
static int vkCreateBuffer(int d,const VkBufferCreateInfo *i,const void *a,VkBuffer *b){(void)d;(void)i;(void)a; *b=made++; return 0;}
static void vkDestroyBuffer(int d,VkBuffer b,const void *a){(void)d;(void)b;(void)a;}
static void vkGetBufferMemoryRequirements(int d,VkBuffer b,VkMemoryRequirements *r){(void)d;(void)b; r->size=0;}
static int vk_alloc_mem(const VkMemoryRequirements *r,int want,int avoid,vk_alloc *m){(void)r;(void)want;(void)avoid; memset(m,0,sizeof *m); m->map=dummy; return 0;}
static void vkBindBufferMemory(int d,VkBuffer b,int m,VkDeviceSize o){(void)d;(void)b;(void)m;(void)o;}
static void vk_free_mem(vk_alloc *m){(void)m;}
int vks_owner(void){return 0;}
''' + src[state:src.index('static uint64_t g_budget', state)] + src[src.index('static void st_reclaim(void)'):src.index('uint64_t vkm_budget_left(void)')] + '''
// laps through the ring with `flight` submissions still running on the GPU. Every 16 bytes remember the submission that reads them, so a range
// handed out while the GPU still needs it stops the test
static uint64_t run(uint64_t mb,uint64_t flight,unsigned submissions,unsigned ranges,unsigned max){
    memset(&g_st,0,sizeof g_st); g_vk.tl_done=0; s_st_waits=s_st_ovf=0;
    g_st.size=mb<<20; g_st.buf=1; g_st.map=dummy;
    uint32_t *reader=calloc(g_st.size/16,sizeof *reader); assert(reader);
    uint64_t x=88172645463325252ull;
    for(uint64_t v=1;v<=submissions;v++){
        for(unsigned r=0;r<ranges;r++){
            x^=x<<13; x^=x>>7; x^=x<<17;
            VkDeviceSize n=1+x%max,align=r&1?256:16,off; VkBuffer b;
            assert(vkm_staging(n,align,&b,&off));
            if(b!=1)continue;   // a buffer of its own
            assert(off%align==0 && off+n<=g_st.size);
            for(uint64_t k=off/16;k<(off+n+15)/16;k++){assert(!reader[k] || reader[k]<=g_vk.tl_done); reader[k]=(uint32_t)v;}
        }
        vkm_committed(0,v);
        if(v>flight && g_vk.tl_done<v-flight)g_vk.tl_done=v-flight;
    }
    free(reader);
    return s_st_waits;
}
int main(void){
    // 40 submissions of about 0.25 MB run at a time: a third of the ring, so there is always room and nothing may wait, however many laps
    uint64_t waits=run(32,40,4000,40,13000);
    printf("room for everything: %llu waits, %llu overflow buffers\\n",(unsigned long long)waits,(unsigned long long)s_st_ovf);
    assert(waits==0 && s_st_ovf==0);
    // a ring that really is too small still waits for the GPU, and never hands out bytes in use
    waits=run(4,40,2000,40,13000);
    printf("ring too small: %llu waits\\n",(unsigned long long)waits);
    assert(waits>0);
    run(8,3,2000,7,900000);
    puts("staging ring OK");
}
''')

if __name__ == '__main__':
    compiler = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('CC', 'cc')
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / 'ring.c'
        binary = Path(work) / ('ring.exe' if os.name == 'nt' else 'ring')
        source.write_text(code, encoding='utf-8')
        subprocess.run([compiler, '-std=c17', '-O2', source, '-o', binary], check=True)
        subprocess.run([binary], check=True)
