/* SwitchRecomp - Copyright 2026 MZ Labs
   Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
   Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen. */
/* glibc 2.38 headers turn strtol/sscanf/fscanf into __isoc23_* when _GNU_SOURCE is on, and those only exist in
   glibc 2.38+, so the binary wouldn't start on Ubuntu 22.04 or Debian 12. defining them here means the binary
   brings its own. this file must not define _GNU_SOURCE: inside it the names are the old ones */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
/* hidden: the executable is linked with -rdynamic, exported copies would replace glibc's own for every library */
#pragma GCC visibility push(hidden)

long __isoc23_strtol(const char* s, char** e, int b){ return strtol(s,e,b); }
unsigned long __isoc23_strtoul(const char* s, char** e, int b){ return strtoul(s,e,b); }
long long __isoc23_strtoll(const char* s, char** e, int b){ return strtoll(s,e,b); }
unsigned long long __isoc23_strtoull(const char* s, char** e, int b){ return strtoull(s,e,b); }
int __isoc23_sscanf(const char* s, const char* f, ...){ va_list a; va_start(a,f); int r=vsscanf(s,f,a); va_end(a); return r; }
int __isoc23_fscanf(FILE* fp, const char* f, ...){ va_list a; va_start(a,f); int r=vfscanf(fp,f,a); va_end(a); return r; }
int __isoc23_scanf(const char* f, ...){ va_list a; va_start(a,f); int r=vscanf(f,a); va_end(a); return r; }
int __isoc23_vsscanf(const char* s, const char* f, va_list a){ return vsscanf(s,f,a); }
int __isoc23_vfscanf(FILE* fp, const char* f, va_list a){ return vfscanf(fp,f,a); }

/* fmod and fmodf got a new symbol version in 2.38 too. fmodl did not, and long double holds any double or float
   exactly, so the remainder is the same */
__attribute__((visibility("default"))) long double fmodl(long double, long double);
double fmod(double x, double y){ return (double)fmodl(x,y); }
float fmodf(float x, float y){ return (float)fmodl(x,y); }

/* zig cc links its own bcmp, a loop that compares one byte at a time, and the compiler turns every memcmp(a,b,n)==0 into a call
   to it. the renderer makes about 130,000 of these calls a frame, so the binary brings a faster one */
#if defined(__SSE2__) && defined(__clang__)
#include <emmintrin.h>
#include <stdint.h>
typedef uint64_t __attribute__((may_alias,aligned(1))) u64_any;
typedef uint32_t __attribute__((may_alias,aligned(1))) u32_any;
#define LOAD16(p) _mm_loadu_si128((const __m128i*)(p))
__attribute__((no_builtin)) int bcmp(const void* a, const void* b, size_t n){
  const unsigned char *x=a, *y=b;
  if(n>=16){
    size_t i=0;
    for(;i+64<=n;i+=64){
      __m128i p=_mm_cmpeq_epi8(LOAD16(x+i),LOAD16(y+i)),       q=_mm_cmpeq_epi8(LOAD16(x+i+16),LOAD16(y+i+16)),
              r=_mm_cmpeq_epi8(LOAD16(x+i+32),LOAD16(y+i+32)), s=_mm_cmpeq_epi8(LOAD16(x+i+48),LOAD16(y+i+48));
      if(_mm_movemask_epi8(_mm_and_si128(_mm_and_si128(p,q),_mm_and_si128(r,s)))!=0xffff) return 1; }
    for(;i+16<=n;i+=16) if(_mm_movemask_epi8(_mm_cmpeq_epi8(LOAD16(x+i),LOAD16(y+i)))!=0xffff) return 1;
    return i<n && _mm_movemask_epi8(_mm_cmpeq_epi8(LOAD16(x+n-16),LOAD16(y+n-16)))!=0xffff; }   /* the last bytes, with some of the ones before */
  if(n>=8) return ((*(const u64_any*)x^*(const u64_any*)y)|(*(const u64_any*)(x+n-8)^*(const u64_any*)(y+n-8)))!=0;
  if(n>=4) return ((*(const u32_any*)x^*(const u32_any*)y)|(*(const u32_any*)(x+n-4)^*(const u32_any*)(y+n-4)))!=0;
  return n && ((x[0]^y[0])|(x[n/2]^y[n/2])|(x[n-1]^y[n-1])); }
#endif
