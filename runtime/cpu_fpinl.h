/* SwitchRecomp - Copyright 2026 MZ Labs
   Licensed under the GNU Affero General Public License v3.0, see LICENSE.txt and NOTICE.txt.
   Forks and derived works have to keep the credit to SwitchRecomp by MZ Labs and the startup screen. */
/* research/extreme-performance: FRINT* and the 32-bit FCVT* conversions inline in the generated code. The same code as
   cpu_helpers.c (fp_round, fcvt_s32, fcvt_u32, swr_fcvt_32 and their helpers), copied under fpi_ names so the compiler folds
   the rounding mode (a constant at each call site) and drops the call; the results are the same bits by construction.
   The Deck profile had F_EB160C0 alone at ~0.6 % of all CPU time in fp_round / swr_fcvt_32 calls, one per lane */
#ifndef SWR_CPU_FPINL_H
#define SWR_CPU_FPINL_H
SWR_INLINE f64 fpi_fabs_(f64 x){ u64 b; memcpy(&b,&x,8); b&=~(1ull<<63); memcpy(&x,&b,8); return x; }
SWR_INLINE f64 fpi_trunc_(f64 x){ if(!(fpi_fabs_(x)<4503599627370496.0)) return x; f64 r=(f64)(i64)x; if(r==0 && x<0) return -0.0; return r; }
SWR_INLINE f64 fpi_floor_(f64 x){ f64 t=fpi_trunc_(x); if(t>x) t-=1.0; if(t==0 && x<0) return x==0? x : -0.0; return t; }
SWR_INLINE f64 fpi_ceil_(f64 x){ f64 t=fpi_trunc_(x); if(t<x) t+=1.0; if(t==0 && x<0) return -0.0; return t; }
SWR_INLINE f64 fpi_rne_(f64 x){ if(!(fpi_fabs_(x)<4503599627370496.0)) return x;
  f64 t=fpi_floor_(x), d=x-t; f64 r;
  if(d>0.5) r=t+1; else if(d<0.5) r=t; else r= (((i64)t)&1)? t+1 : t;
  if(r==0 && (x<0 || (x==0 && 1/x<0))) return -0.0;
  return r; }
SWR_INLINE f64 fpi_rna_(f64 x){ if(!(fpi_fabs_(x)<4503599627370496.0)) return x; f64 t=fpi_trunc_(x); if(fpi_fabs_(x-t)>=0.5) t+= x<0? -1.0 : 1.0; if(t==0 && x<0) return -0.0; return t; }
SWR_INLINE int fpi_fz_on_(void){
#if defined(__x86_64__) || defined(__i386__)
  u32 m=0; __asm__ __volatile__(".byte 0x0f,0xae,0x18" :: "a"(&m) : "memory");
  return (m>>6)&1;
#elif defined(__aarch64__)
  u64 v; __asm__ __volatile__("mrs %0, fpcr" : "=r"(v)); return (int)((v>>24)&1);
#else
  return 0;
#endif
}
SWR_INLINE f64 fpi_fz64_(f64 a){ u64 x; memcpy(&x,&a,8); if(!(x&0x7FF0000000000000ull) && (x&0x000FFFFFFFFFFFFFull) && fpi_fz_on_()){ x&=1ull<<63; memcpy(&a,&x,8); } return a; }
SWR_INLINE f64 fpi_f2d_keep_(f32 f){ u32 b; memcpy(&b,&f,4);
  if((b&0x7F800000u)==0x7F800000u && (b&0x7FFFFFu)){ u64 d=((u64)(b>>31)<<63)|(0x7FFull<<52)|((u64)(b&0x7FFFFFu)<<29); f64 r; memcpy(&r,&d,8); return r; }
  return (f64)f; }
SWR_INLINE f64 fpi_round(f64 x, int rm){ x=fpi_fz64_(x);
  if(x==0) return x;
  if(x!=x){ u64 u; memcpy(&u,&x,8); u|=0x0008000000000000ull; memcpy(&x,&u,8); return x; }
  switch(rm){ case 0: return fpi_rne_(x); case 1: return fpi_ceil_(x); case 2: return fpi_floor_(x); case 3: return fpi_trunc_(x); default: return fpi_rna_(x); } }
SWR_INLINE f32 fpi_round32(f32 x, int rm){ return (f32)fpi_round((f64)x,rm); }
SWR_INLINE i32 fpi_fcvt_s32(f64 x, int rm){ if(x!=x) return 0; x=fpi_round(x,rm);
  if(x>=2147483648.0) return 0x7FFFFFFF;
  if(x<-2147483648.0) return (i32)0x80000000u;
  return (i32)x; }
SWR_INLINE u32 fpi_fcvt_u32(f64 x, int rm){ if(x!=x) return 0; x=fpi_round(x,rm);
  if(x>=4294967296.0) return 0xFFFFFFFFu;
  if(x<=0) return 0;
  return (u32)(i64)x; }
SWR_INLINE u32 fpi_fcvt_32(f32 a, int rm, int uns){ f64 x = fpi_f2d_keep_(a); return uns ? fpi_fcvt_u32(x, rm) : (u32)fpi_fcvt_s32(x, rm); }
#endif
