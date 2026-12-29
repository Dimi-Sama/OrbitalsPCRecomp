"""Exercise the actual Vulkan command-recording loops with a mock copy sink.
Run with python tests/test_wb_recording.py [C compiler]. Requires no GPU or game.
"""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

vk = Path(__file__).resolve().parents[1] / 'runtime/nvn/vk'
src = (vk / 'vk_mem.c').read_text(encoding='utf-8')
code = ('''
#include "vk_wb_core.h"
#include <assert.h>
#include <stdio.h>
typedef unsigned long long VkBuffer;
typedef int VkCommandBuffer;
typedef struct {uint64_t srcOffset,dstOffset,size;} VkBufferCopy;
typedef struct {int kind; VkBuffer pb; uint64_t po,after_at,len,addr;} wb_t;
typedef struct {uint64_t a,n; void*land; int covered;} vkm_writeback;
static struct {uint64_t saved_copies,saved_host,reused,reused_bytes;} g_wbr;
static wbo_t g_wbo;
static VkBuffer g_wr=100;
static int at,host,calls,barriers,shared_n,coalesce=1;
static wb_t w[1024];
static void vkCmdCopyBuffer(int cb,VkBuffer s,VkBuffer d,unsigned n,const VkBufferCopy *r){
    assert(cb==1 && d==100 && n && n<=256);
    calls++;
    for(unsigned i=0;i<n;++i,++at){
        assert(w[at].kind==3 && w[at].pb==s && w[at].po==r[i].srcOffset);
        assert(w[at].after_at==r[i].dstOffset && w[at].len==r[i].size);
    }
}
static void wb_compare(int cb,wb_t *rec){assert(cb==1 && rec==w+at);at++;calls++;}
#define wblog(...)
#define wb_skip(...) 0
#define wbc_on() coalesce
#define vkm_pool_gen() 1
#define wb_post_planned(x)
#define vks_cb() 1
#define vk_mem_barrier(...) barriers++
#define vkc_int(...) 1
#define wb_to_host(...) host++
#define VKRED(...) abort()
#define wb_off() 0
#define vkm_wb_drop(...) abort()
#define wbr_note(...)
#define gpu_wrote(...) calls++
#define shared_wrote(addr,len,batched) (assert(batched),shared_n++)
''' +src[src.index('typedef struct { VkBufferCopy r[256]'):src.index('// [off, off+n)')]+src[src.index('static int gpu_wrote_base'):src.index('void vkm_wb_drop(')]+'''
int main(){
    for(int round=0;round<1000;round++){
        int n=(round<2)?512:1+rand()%512;
        at=host=calls=barriers=0;
        for(int i=0;i<n;i++){
            w[i]=(wb_t){round<2?3:rand()%4?3:5,round<2?1:1+rand()%3,i*16,i*32,16};
            assert(wbo_add(&g_wbo,i*16,16,1,w+i));
        }
        vkm_wb_close();
        assert(at==n && g_wbo.count==0 && barriers==1 && host==1);
        if(round<2)assert(calls==2);
    }
    at=host=calls=barriers=0;
    vkm_writeback r[]={{0,16,w,0},{16,16,w+1,0}};
    vkm_gpu_writebacks(r,2);
    assert(!host && !calls && barriers==1 && g_wbo.count==2);
    r[0].covered=1;
    vkm_gpu_writebacks(r,1);
    assert(!host && !calls && barriers==2);
    vkm_gpu_writebacks(r,1);
    assert(host==1 && calls==1);
    vkm_wb_close();
    assert(host==2 && at==2);
    coalesce=0;at=host=0;r[0].land=w;
    vkm_gpu_writebacks(r,1);
    assert(at==1 && host==1);
    calls=barriers=0;r[0].covered=2;r[1].land=NULL;   // a shared pool's range: nothing is copied, the other one as before
    vkm_gpu_writebacks(r,2);
    assert(shared_n==1 && calls==1 && barriers==1 && !r[0].covered);
    puts("1000 ordered batches and immediate/deferred/covered/fallback cases OK");
}
''')

if __name__ == '__main__':
    compiler = sys.argv[1] if len(sys.argv) > 1 else os.environ.get('CC', 'cc')
    with tempfile.TemporaryDirectory() as work:
        source = Path(work) / 'recording.c'
        binary = Path(work) / ('recording.exe' if os.name == 'nt' else 'recording')
        source.write_text(code, encoding='utf-8')
        subprocess.run([compiler, '-std=c17', '-O2', '-I', vk, source, '-o', binary], check=True)
        subprocess.run([binary], check=True)
