/* Output queue latency rules: digital silence above twice the reserve is skipped, real samples never are, and the
   low latency reserve settles the queue near its own size. cc -O1 -Iruntime tests/test_audio_queue.c -lm */
#include <assert.h>
#include <stdio.h>
#include "audio_queue.h"

static float block[240*2];

static void push_block(SwrAudioQueue* q, float value){
  for(int i=0;i<240*2;i++) block[i]=value;
  assert(swr_aq_push(q,block,240)==240);
}

/* The Switch 2 stream: the game fills a 2048 frame ring once per game frame, the mixer takes 240 frames every 5 ms. `late` is one
   game frame of that length in the middle, `every` the length of the others. fill=1 queues silence for what is missing (until
   v0.2.1), fill=0 is what the runtime does: the reserve is fetched early and a hole is bridged. Reports the largest step between two
   samples (a click), the silent frames and the slowest playback. */
typedef struct { float step; int silent; double slowest; unsigned left; } Gap;
static Gap stream(double every,double late,int fill){
  static float in[240*2],out[240*2];
  SwrAudioQueue q; assert(swr_aq_init(&q,48000));
  q.reserve=1440; q.prime=960; if(!fill){ q.floor=1; q.rebuffer=1; q.conceal=1; q.ahead=2400; q.ahead_max=4800; }
  Gap g={0,0,1,0}; float last=0; int filled=2048, quiet=0; double next=every, phase=0; int was_late=0;
  for(int tick=0;tick<2000;tick++){
    double now=tick*5.0;
    while(now>=next){ filled=2048; double len=every; if(!was_late && now>4000){ len=late; was_late=1; } next+=len; }
    int want=240; if(!fill && (int)swr_aq_wanted(&q)>want) want=(int)swr_aq_wanted(&q);
    while(want>0){
      int ask=want<240?want:240, take=filled<ask?filled:ask; filled-=take; want-=ask;
      for(int i=0;i<240;i++){ float v=0; if(i<take){ v=.5f*sinf((float)phase); phase+=2*3.14159265358979*220/48000; if(phase>6.283185307)phase-=6.283185307; } in[i*2]=in[i*2+1]=v; }
      assert(swr_aq_push(&q,in,fill?240:take)==(unsigned)(fill?240:take));
      if(take<ask) break;
    }
    swr_aq_render(&q,out,240,1);
    if(tick<100) { last=out[239*2]; continue; }
    for(int i=0;i<240;i++){
      float d=fabsf(out[i*2]-last); if(d>g.step) g.step=d; last=out[i*2];
      quiet=fabsf(last)<1e-6f?quiet+1:0; if(quiet>4) g.silent++; }
    if(q.rate<g.slowest) g.slowest=q.rate;
  }
  assert(q.accepted+q.replayed-q.consumed==q.count); g.left=q.count; swr_aq_free(&q); return g;
}

/* A game that mixes 30 % faster than real time into its 43 ms ring but stops for 110 ms every second: the reserve must grow until
   the stops are no longer heard. Returns the frames bridged in the last 20 of 30 s */
static unsigned long long stops(unsigned ahead_max,unsigned* ahead){
  SwrAudioQueue q; float in[240*2], out[240*2]; double ring=2048, phase=0; unsigned long long at10=0;
  assert(swr_aq_init(&q,48000)); q.reserve=1440; q.prime=960; q.floor=1; q.rebuffer=1; q.conceal=1; q.ahead=2400; q.ahead_max=ahead_max;
  for(int tick=0;tick<6000;tick++){
    if(tick%200>=22){ ring+=240*1.3; if(ring>2048) ring=2048; }
    int want=240; if((int)swr_aq_wanted(&q)>want) want=(int)swr_aq_wanted(&q);
    while(want>0){
      int ask=want<240?want:240, take=(int)ring<ask?(int)ring:ask; ring-=take; want-=ask;
      for(int i=0;i<take;i++){ in[i*2]=in[i*2+1]=.5f*sinf((float)phase); phase+=2*3.14159265358979*220/48000; if(phase>6.283185307)phase-=6.283185307; }
      swr_aq_push(&q,in,(unsigned)take); if(take<ask) break;
    }
    swr_aq_render(&q,out,240,1); if(tick==2000) at10=q.replayed;
  }
  *ahead=q.ahead; at10=q.replayed-at10; swr_aq_free(&q); return at10;
}

int main(void){
  setvbuf(stdout,NULL,_IONBF,0);
  float out[240*2];
  SwrAudioQueue q;

  /* 300 ms of silence ahead of a stream, then a steady 5 ms per 5 ms producer */
  assert(swr_aq_init(&q,48000));
  q.reserve=1440; q.prime=960;
  for(int i=0;i<60;i++) push_block(&q,0);
  for(int tick=0;tick<400;tick++){ push_block(&q,.25f); swr_aq_render(&q,out,240,1); }
  printf("silence backlog: %u frames queued, %llu skipped\n",q.count,(unsigned long long)q.skipped);
  assert(q.count<=2*1440+240);
  assert(q.skipped>=60*240-2*1440-240);
  assert(q.accepted-q.consumed==q.count);
  swr_aq_free(&q);

  /* real samples are never skipped, even far above the reserve */
  assert(swr_aq_init(&q,48000));
  q.reserve=1440; q.prime=960;
  for(int i=0;i<60;i++) push_block(&q,.5f);
  for(int tick=0;tick<10;tick++) swr_aq_render(&q,out,240,1);
  assert(q.skipped==0);
  printf("music backlog: %u frames queued, none skipped\n",q.count);
  swr_aq_free(&q);

  /* default reserve keeps the original 100 ms behaviour */
  assert(swr_aq_init(&q,48000));
  assert(q.reserve==4800 && q.prime==2400);
  for(int tick=0;tick<2000;tick++){ push_block(&q,.25f); swr_aq_render(&q,out,240,1); }
  printf("default reserve: %u frames queued\n",q.count);
  assert(q.count>=4000 && q.count<=5600);
  swr_aq_free(&q);

  /* a backlog of real samples (a device that stalled, then a producer that caught up) is worked off by running at
     most 5 % fast, instead of staying as latency; a steady queue is never sped up */
  assert(swr_aq_init(&q,48000));
  q.reserve=1440; q.prime=960;
  for(int i=0;i<190;i++) push_block(&q,.25f);                 /* 950 ms queued */
  double fastest=0;
  for(int tick=0;tick<8000;tick++){                           /* 40 s of 5 ms per 5 ms */
    push_block(&q,.25f); swr_aq_render(&q,out,240,1); if(q.rate>fastest) fastest=q.rate; }
  fprintf(stderr,"backlog: %u frames left, fastest rate %.4f, %llu underrun frames\n",q.count,fastest,(unsigned long long)q.underrun_frames);
  assert(q.count<=3*1440+240 && fastest<=1.0501 && fastest>1.02 && q.underrun_frames==0);
  double before=q.rate;
  for(int tick=0;tick<2000;tick++){ push_block(&q,.25f); swr_aq_render(&q,out,240,1); assert(q.rate<=1.0001); }
  assert(before>0.9);
  swr_aq_free(&q);

  /* Diagnostics distinguish an empty queue from backpressure without changing sample accounting. */
  assert(swr_aq_init(&q,240));
  q.prime=1;
  push_block(&q,.25f);
  assert(swr_aq_push(&q,block,240)==0 && q.producer_waits==1);
  swr_aq_render(&q,out,240,0);
  swr_aq_render(&q,out,240,0);
  assert(q.underrun_frames>=240 && q.accepted==q.consumed && q.skipped==0);
  swr_aq_free(&q);

  /* holes of the producer. A 220 Hz sine at .5 moves .0144 a sample: anything well above is a click */
  { double every[]={1000/30.0,1000/30.0,1000/30.0,1000/30.0,1000/24.0,50}, late[]={1000/30.0,60,80,160,1000/24.0,50};
    for(int k=0;k<6;k++){
      Gap a=stream(every[k],late[k],1), b=stream(every[k],late[k],0);
      printf("game frame %.0f ms, one of %.0f: before step %.3f, silent %d | now step %.3f, silent %d, slowest %.3f, queue %u\n",
             every[k],late[k],a.step,a.silent,b.step,b.silent,b.slowest,b.left);
      assert(b.step<.03f && b.slowest>=.999   /* never a lower pitch */);
      if(k==0) assert(b.slowest>.999 && !b.silent);         /* nothing missing: nothing changes */
      if(k==4) assert(a.silent && !b.silent);
      if(k==1 || k==2) assert(a.silent && a.step>.03f && !b.silent); if(k==3) assert(b.silent<a.silent);
      if(k==5) assert(a.silent && !b.silent);              /* 15 % too slow for good: bridged, not cut */
    } }

  { unsigned was,now; unsigned long long a=stops(2400,&was), b=stops(4800,&now);
    printf("110 ms stops: %.0f ms bridged with a fixed reserve of %.0f ms | %.0f ms once it has grown to %.0f ms\n",a/48.0,was/48.0,b/48.0,now/48.0);
    assert(a && !b && now>2400 && now<=4800); }

  puts("audio queue: ok");
  return 0;
}
