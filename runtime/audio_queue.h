/* SwitchRecomp by MZ Labs, Copyright 2026 MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
#ifndef SWR_AUDIO_QUEUE_H
#define SWR_AUDIO_QUEUE_H
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <string.h>

/* one continuous source timeline, interpolation across IPC packets included. frames that don't fit yet stay with
   the producer */
/* the most playback may speed up while it works off a backlog (pitch +0.85 semitone at most) */
#define SWR_AQ_CATCH_UP 0.05

typedef struct {
  float* pcm;
  unsigned capacity,head,count,waiting;
  uint64_t accepted,consumed;
  double phase,rate;
  float previous[2],envelope;
  int primed;
  unsigned reserve,prime;   /* adaptive reserve and start threshold, frames (4800/2400 by default) */
  uint64_t skipped;         /* digital silence dropped above twice the reserve */
  uint64_t underrun_frames, producer_waits;
  double floor;             /* the slowest playback while the producer is late */
  int rebuffer;             /* once empty and faded out, wait for the start threshold again instead of playing crumbs */
  int conceal;              /* bridge a late producer by replaying the last few ms (swr_aq_conceal) */
  unsigned fade,back,repeats; uint64_t replayed,seen;
  unsigned ahead,ahead_max; /* how much sound the mixer keeps here, taken from the producer early (0: only what is due) */
} SwrAudioQueue;

static int swr_aq_init(SwrAudioQueue* q,unsigned capacity){
  memset(q,0,sizeof *q); q->pcm=calloc((size_t)capacity*2,sizeof(float));
  q->capacity=q->pcm?capacity:0; q->rate=1; q->reserve=4800; q->prime=2400; q->floor=.02; return q->pcm!=NULL;
}
static void swr_aq_free(SwrAudioQueue* q){ free(q->pcm); memset(q,0,sizeof *q); }
static unsigned swr_aq_push(SwrAudioQueue* q,const float* pcm,unsigned frames){
  unsigned take=q->capacity-q->count; if(take>frames) take=frames;
  if(take<frames) q->producer_waits++;
  for(unsigned i=0;i<take;i++){
    unsigned at=(q->head+q->count+i)%q->capacity;
    for(unsigned ch=0;ch<2;ch++){ float x=pcm[i*2+ch]; q->pcm[at*2+ch]=isfinite(x)?x:0; }
  }
  q->count+=take; q->accepted+=take; return take;
}
/* what the mixer should fetch before it is due */
static unsigned swr_aq_wanted(const SwrAudioQueue* q){ return q->ahead>q->count? q->ahead-q->count : 0; }
#define SWR_AQ_FADE 240         /* 5 ms: the cross-fade into the replayed sound */
#define SWR_AQ_LOW 720          /* 15 ms left: time to act */
/* the producer was late: 10 ms more in reserve from now on */
static void swr_aq_grow(SwrAudioQueue* q){ if(q->ahead && q->ahead<q->ahead_max) q->ahead+=480; }
static float swr_aq_at(const SwrAudioQueue* q,unsigned i){ i%=q->capacity; return q->pcm[i*2]+q->pcm[i*2+1]; }
/* The queue runs dry because the producer is late. Go back 7.5 to 20 ms, to the place that looks most like what comes next, and cross-fade
   into it: the sound lasts a little longer at the same pitch, instead of being cut or slowed down. The played samples are still in the
   buffer behind the head. At most three times without new sound, then it fades out. */
static void swr_aq_conceal(SwrAudioQueue* q){
  enum { LAG_MIN=360, LAG_MAX=960 };
  if(!q->conceal || !q->primed || q->fade || q->envelope<1 || q->count>=SWR_AQ_LOW || q->count<SWR_AQ_FADE) return;
  if(q->consumed<2*LAG_MAX || q->capacity<q->count+4*LAG_MAX) return;
  if(q->accepted!=q->seen){ q->seen=q->accepted; q->repeats=0; }
  if(q->repeats>=3) return;
  unsigned here=q->head+q->capacity, best=LAG_MIN; float top=-2;
  for(int pass=0;pass<2;pass++){
    unsigned from= pass? (best>LAG_MIN+3? best-3 : LAG_MIN) : LAG_MIN, to= pass? (best+3<LAG_MAX? best+3 : LAG_MAX) : LAG_MAX;
    top=-2;
    for(unsigned lag=from;lag<=to;lag+= pass? 1 : 4){
      float xy=0,yy=1e-9f,xx=1e-9f;
      for(unsigned i=0;i<SWR_AQ_FADE;i+= pass? 1 : 4){ float x=swr_aq_at(q,here+i), y=swr_aq_at(q,here-lag+i); xy+=x*y; yy+=y*y; xx+=x*x; }
      float like=xy/sqrtf(xx*yy); if(like>top){ top=like; best=lag; }
    }
  }
  if(!q->repeats) swr_aq_grow(q);   /* before the queue is empty, once for each time it runs low */
  q->fade=SWR_AQ_FADE; q->back=best; q->repeats++;
}
static void swr_aq_pop(SwrAudioQueue* q){
  float l=q->pcm[q->head*2], r=q->pcm[q->head*2+1];
  if(q->fade){
    unsigned old=(q->head+q->capacity-q->back)%q->capacity; float w=(float)(SWR_AQ_FADE-q->fade+1)/(SWR_AQ_FADE+1);
    l+=(q->pcm[old*2]-l)*w; r+=(q->pcm[old*2+1]-r)*w;
  }
  q->previous[0]=l; q->previous[1]=r;
  q->head=(q->head+1)%q->capacity; q->count--; q->consumed++;
  if(q->fade && !--q->fade){ q->head=(q->head+q->capacity-q->back)%q->capacity; q->count+=q->back; q->replayed+=q->back; }
}
static void swr_aq_render(SwrAudioQueue* q,float* out,unsigned frames,int smooth){
  /* 100ms is the adaptive reserve. a producer giving half real time ends up around half speed. A backlog of real
     samples (the device stalled for a while, then the producer caught up) used to stay for the whole session as
     latency, up to the queue's second; above three reserves playback now runs up to 5 % faster until it is gone */
  /* digital silence queued beyond twice the reserve is only delay (a renderer that ran ahead before a stream
     opened): it goes without being heard, real samples are never dropped */
  while(q->count>2*q->reserve && q->pcm[q->head*2]==0 && q->pcm[q->head*2+1]==0){ swr_aq_pop(q); q->skipped++; }
  if(smooth) swr_aq_conceal(q);
  double target=smooth?(double)q->count/(double)q->reserve:1.0;
  if(target>1) target=1; if(target<q->floor) target=q->floor;
  if(smooth && q->count>3*q->reserve){
    double excess=(double)(q->count-3*q->reserve)/(6.0*q->reserve); if(excess>1) excess=1;
    target=1+SWR_AQ_CATCH_UP*excess;
  }
  if(!smooth) q->rate=1;
  for(unsigned i=0;i<frames;i++){
    if(!q->primed){
      q->waiting++; if(q->rebuffer && !q->count) q->waiting=0;
      if(q->count && (q->count>=q->prime || q->waiting>=q->prime)){
        int again=q->rebuffer && q->underrun_frames;   /* after a hole: fade in */
        swr_aq_pop(q); q->primed=1; q->envelope=again?0:1; q->rate=target; q->phase=0;
      } else { out[i*2]=out[i*2+1]=0; continue; }
    }
    if(!q->count){
      q->underrun_frames++;
      if(q->envelope>=1) swr_aq_grow(q);
      /* a real stall can't give future samples, so fade the held end to silence without moving the source cursor
         and pick that cursor back up after */
      out[i*2]=q->previous[0]*q->envelope;
      out[i*2+1]=q->previous[1]*q->envelope;
      q->envelope-=1.f/240.f;
      if(q->envelope<=0){ q->envelope=0; if(q->rebuffer){ q->primed=0; q->waiting=0; } }
      continue;
    }
    if(q->envelope<1){
      q->envelope+=1.f/240.f; if(q->envelope>1) q->envelope=1;
      out[i*2]=q->previous[0]*q->envelope; out[i*2+1]=q->previous[1]*q->envelope;
      continue;
    }
    for(unsigned ch=0;ch<2;ch++) out[i*2+ch]=q->previous[ch]+(q->pcm[q->head*2+ch]-q->previous[ch])*(float)q->phase;
    q->rate+=(target-q->rate)*.0005;
    q->phase+=q->rate;
    while(q->phase>=1 && q->count){ q->phase-=1; swr_aq_pop(q); }   /* above rate 1 a frame can use up two source frames */
  }
}
#endif
