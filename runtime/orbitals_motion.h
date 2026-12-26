/* Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
/* Gameplay that moves by a fixed amount each frame, made to move by elapsed time. Included by orbitals_settings.c.

   The circuit drone of the "Rewire Circuits" puzzle (EngineRoomCircuitDrone::Tick) does
       position += direction * speed          speed: up to 15 units, whatever the length of the frame
   The game was made for 30 FPS, where that is 450 units/s. At 60 FPS the drone goes twice as fast, at 20 FPS a third slower, and in co-op
   over a network, where each machine moves its own drone, the two pictures of the puzzle drift apart.

   Here the frame's time is cut into equal steps of at most a thirtieth of a second (the step the game was made with), each with the speed
   for its length. So the drone covers the same way in the same time, and never jumps further between two looks at what it touches than in
   the original: the game moves it without a sweep and only checks where it lands. Its spin already uses the frame time and keeps its rate.
   In a LAN session both machines aim the beam and move the drone themselves, and only the host's drone counts when it hits something. Each
   change of direction reaches the two at a slightly different moment, and nothing brought them together again. Unreal can: with the actor's
   bReplicateMovement, which the game leaves off here, the host sends the drone's position and the other machine takes it, moving it on by
   itself in between. The host sets it for its drones.
   SWR_TIMED_MOTION=0 leaves the game's own movement and replication */
#include <math.h>
/* Tick (from the vtable) is Super::Tick followed by a direct jump to DRONE_MOVE: only Tick can be replaced */
enum { DRONE_TICK=0x45aa610, DRONE_MOVE=0x45aa650, ACTOR_TICK=0x29029a0, DRONE_ROOT=0x1b8, DRONE_ACCEL=0x300, ACCEL_SPEED=0xe4,
       ACTOR_FLAGS=0x58, REPLICATE_MOVEMENT=0x10, ACTOR_FLAGS6=0x5e, BEING_DESTROYED=0x40, ACTOR_ROLE=0x169, ROLE_AUTHORITY=3 };
#define MOTION_STEP   (1.0f/30)
#define MOTION_LONGEST 0.1f        /* after a hitch, no more than this much time is caught up in one frame */
static int motion_host;            /* this game hosts a LAN session */
static GuestFn drone_tick_orig, drone_move, actor_tick; static u64 drone_move_pc, actor_tick_pc;

/* the number of steps a frame of dt seconds is cut into. A frame a little over a thirtieth (timer jitter at 30 FPS) stays one step */
static int motion_steps(float dt){ int n=(int)ceilf(dt/MOTION_STEP-0.1f); return n<1? 1 : n; }

static void drone_call(CPU* c,GuestFn f,u64 pc,u64 self,u64 lr,float t){
  c->x[0]=self; c->x[30]=lr; memset(&c->v[0],0,sizeof c->v[0]); c->v[0].f[0]=t; f(c,pc); }

static void drone_tick(CPU* c,u64 pc){
  u64 self=c->x[0], lr=c->x[30]; float dt=c->v[0].f[0];
  u64 accel= dt>0 && guest_span_writable(self,DRONE_ACCEL+8,8)? gr64(self+DRONE_ACCEL) : 0;
  if(!accel || !guest_span_writable(accel+ACCEL_SPEED,4,4)){ drone_tick_orig(c,pc); return; }
  if(motion_host && *(u8*)GP(self+ACTOR_ROLE)==ROLE_AUTHORITY) *(u8*)GP(self+ACTOR_FLAGS)|=REPLICATE_MOVEMENT;
  drone_call(c,actor_tick,actor_tick_pc,self,lr,dt);
  if(c->pc!=lr) return;
  if(dt>MOTION_LONGEST) dt=MOTION_LONGEST;
  float speed; memcpy(&speed,GP(accel+ACCEL_SPEED),4);
  int n= speed!=0? motion_steps(dt) : 1; float step=dt/n, part=speed*(step/MOTION_STEP);
  /* the drone spins by min(distance of this step / 10, 1) * 360 degrees * time: ask for the time that gives the original rate */
  float spin= speed!=0? step*fminf(fabsf(speed)/10,1)/fminf(fabsf(part)/10,1) : step;
  for(int i=0;i<n;i++){
    memcpy(GP(accel+ACCEL_SPEED),&part,4);
    drone_call(c,drone_move,drone_move_pc,self,lr,spin);
    memcpy(GP(accel+ACCEL_SPEED),&speed,4);
    if(c->pc!=lr || gr64(self+DRONE_ACCEL)!=accel || !gr64(self+DRONE_ROOT) || (*(u8*)GP(self+ACTOR_FLAGS6)&BEING_DESTROYED)) return;   /* it touched something and is gone */
  }
}

/* the function at `off` of main when it starts with these instructions, NULL otherwise */
static GuestFn* motion_entry(const SwrModInfo* mod,u64 off,const u32* code,int n){
  u64 pc=mod->base+off;
  if(off<mod->text_off || off+4u*n>(u64)mod->text_off+mod->text_size || pc<g_code_lo || pc>=g_code_hi) return NULL;
  for(int i=0;i<n;i++) if(gr32(pc+4u*i)!=code[i]) return NULL;
  GuestFn* e=&g_disp[(pc-g_code_lo)/4]; return *e? e : NULL; }

static void orbitals_motion_install(const SwrModInfo* mod){
  static const u8 build[16]={0xd6,0xef,0xcc,0x0a,0x51,0xc1,0xc7,0x92,0xe1,0xa8,0x3d,0x98,0x60,0x77,0xce,0x97};   /* 1.0.5 */
  static const u32 tick[]={0xd503237f,0xfc1e0fe8,0xa900fbfd,0xf9000ff3,0x910023fd,0x1e204008,0xaa0003f3,0x978d60dd,0xaa1303e0,0xf9400ff3,
                           0xa940fbfd,0x1e204100,0xfc4207e8,0xd50323ff,0x14000002};   /* with its calls to ACTOR_TICK and DRONE_MOVE */
  static const u32 move[]={0xd503237f,0xd10183ff,0xf940dc0a,0x6d0323e9,0x1e204008,0x910b2008};
  const char* v=getenv("SWR_TIMED_MOTION");
  if((v && *v=='0') || memcmp(mod->build_id,build,sizeof build)) return;
  GuestFn *t=motion_entry(mod,DRONE_TICK,tick,15), *m=motion_entry(mod,DRONE_MOVE,move,6), *a=motion_entry(mod,ACTOR_TICK,NULL,0);
  if(!t || !m || !a){ LOG("Orbitals: circuit drone not found, it keeps moving by frames\n"); return; }
  if(*t==drone_tick) return;
  drone_move=*m; actor_tick=*a; drone_move_pc=mod->base+DRONE_MOVE; actor_tick_pc=mod->base+ACTOR_TICK;
  const char* role=getenv("SWR_LAN_ROLE"); motion_host= role && !strcmp(role,"host");
  drone_tick_orig=*t; *t=drone_tick;
  LOG("Orbitals: the circuit drone moves by time, not by frames\n");
}
