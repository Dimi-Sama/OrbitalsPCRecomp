/* Output queue latency rules: digital silence above twice the reserve is skipped, real samples never are, and the
   low latency reserve settles the queue near its own size. cc -O1 -Iruntime tests/test_audio_queue.c -lm */
#include <assert.h>
#include <stdio.h>
#include "audio_queue.h"
#include "audio.h"

static float block[240*2];

static void push_block(SwrAudioQueue* q, float value){
  for(int i=0;i<240*2;i++) block[i]=value;
  assert(swr_aq_push(q,block,240)==240);
}

int main(void){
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

  /* Diagnostics distinguish an empty queue from backpressure without changing sample accounting. */
  assert(swr_aq_init(&q,240));
  q.prime=1;
  push_block(&q,.25f);
  assert(swr_aq_push(&q,block,240)==0 && q.producer_waits==1);
  swr_aq_render(&q,out,240,0);
  swr_aq_render(&q,out,240,0);
  assert(q.underrun_frames>=240 && q.accepted==q.consumed && q.skipped==0);
  swr_aq_free(&q);

  /* Orbitals asks sysmix for a data event when 1536 of its 2048 usable ring entries are free. */
  const u32 cap=2049;
  u32 r=0,w=2048,notifications=0;
  for(int tick=0;tick<200;tick++){
    u32 filled=w>=r? w-r : w+cap-r;
    assert(filled>=240);                 /* thresholded wake-ups keep up with real-time consumption */
    r=(r+240)%cap;
    if(swr_audio_smx_data_event(2,1536,r,w,cap)){
      notifications++;
      filled=w>=r? w-r : w+cap-r;
      u32 free=cap-1-filled;
      assert(free>=1536);
      w=(w+free)%cap;                   /* the SDK refills the available ring in one mixer batch */
    }
  }
  assert(notifications==28);             /* not one expensive SDK wake-up for each of the 200 quanta */
  assert(!swr_audio_smx_data_event(2,1536,0,2048,cap));
  assert(swr_audio_smx_data_event(2,1536,0,0,cap));
  assert(swr_audio_smx_data_event(1,1536,0,2048,cap));
  assert(!swr_audio_smx_data_event(2,1536,cap,0,cap));
  puts("sysmix notification threshold: ok");

  puts("audio queue: ok");
  return 0;
}
