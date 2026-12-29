# Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt.
"""Each player's own prompts (runtime/orbitals_prompts.c): which device a player has, whose prompt it is, and the picture it gets.

The real file with a stand-in for the game's memory, its action prompt and the LAN link.
Run: python3 -m unittest tests.test_prompts (needs a host C compiler: gcc, clang or CC_HOST)."""
import os
import shutil
import subprocess
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

SOURCE = r'''
#include "orbitals_prompts.c"
u8* g_mem; GuestFn* g_disp; u64 g_code_lo, g_code_hi;
static int peer, joins, told, fails;
void logf_(int level, const char* fmt, ...){ (void)level; (void)fmt; }
int guest_span_readable(u64 a,u64 n,u64 align){ return a && !(a&(align-1)) && a<0xa000000 && n<=0xa000000-a; }
int guest_span_writable(u64 a,u64 n,u64 align){ return guest_span_readable(a,n,align); }
int mem_span_ok_locked(u64 a,u64 n,u32 perm){ (void)perm; return guest_span_readable(a,n,1); }
int mem_with_range(u64 a,u64 n,void (*fn)(u64,u64,void*),void* ctx){ fn(a,n,ctx); return 1; }
void lan_set_device(int device){ told=device; }
int lan_peer_device(void){ return peer; }
int lan_is_joiner(void){ return joins; }
void orbitals_buttons_install(const SwrModInfo* mod){ (void)mod; }
#define CHECK(cond) do{ if(!(cond)){ fails++; printf("line %d: %s\n",__LINE__,#cond); } }while(0)
static void put64(u64 a,u64 v){ memcpy(GP(a),&v,8); }
static void put32(u64 a,u32 v){ memcpy(GP(a),&v,4); }

/* ---- the game: objects with a name and an outer, the object table, the icon table */
enum { ASSET=0x10000, ROWS=0x11000, PLATS=0x12000, NAMES=0x20000, OBJ=0x30000, ITEMS=0x40000, SLOTS=0x50000 };
static u32 next_name=8, next_object=1;
static u64 object(const char* name, u64 outer){
  u64 o=OBJ+0x1000ull*next_object; u16 head=(u16)(strlen(name)<<6);
  memcpy(GP(NAMES+2ull*next_name),&head,2); memcpy(GP(NAMES+2ull*next_name+2),name,strlen(name));
  put32(o+OBJECT_NAME,next_name); next_name+=32; put64(o+OBJECT_OUTER,outer); put32(o+0xc,next_object);
  put64(ITEMS+0x18ull*next_object,o); put32(ITEMS+0x18ull*next_object+0x10,77); next_object++; return o; }
static u64 icon_in(const char* name, u64 screen){ return object("OrbInputIcon",object("WidgetTree_1",object(name,object("WidgetTree_2",screen)))); }
static u64 player(int id){ u64 p=object("LocalPlayer",0); put32(p+PLAYER_CONTROLLER_ID,(u32)id); return p; }

enum { N_RIGHT=0x101, N_TOP, N_SPACE, N_E, N_STICK };   /* the FNames of the keys */
static void row(int k, u64 name, const u64 tex[4]){   /* the textures of Desktop, PlayStation, Xbox, Switch */
  u64 el=ROWS+0x70ull*k, d=PLATS+0x100ull*k; u32 n=0, last=0xffffffffu;
  put64(el,name); put64(el+0x18,d);
  for(u32 p=0;p<4;p++) if(tex[p]){ put32(d+0x18ull*n,p); put64(d+0x18ull*n+8,tex[p]); put32(d+0x18ull*n+0x10,last); last=n++; }
  put32(el+0x20,n); put32(el+0x24,n); put32(el+0x28,(1u<<n)-1); put32(el+0x40,n); put32(el+0x44,128); put32(el+0x48,0xffffffffu);
  put32(el+0x50,last); put32(el+0x60,1); }
static u64 shown; static int asked;
static void game_prompt(CPU* c,u64 pc){ (void)pc; asked++; put64(c->x[2],shown); put64(c->x[3],0x5555); *(u8*)GP(c->x[4])=1; put64(c->x[5],0x999); put64(c->x[5]+0x10,0);
  c->x[0]=1; c->pc=c->x[30]; }
static int updated; static u64 updated_widget;
static void game_update(CPU* c,u64 pc){ (void)pc; updated++; updated_widget=c->x[0]; c->pc=c->x[30]; }
static void game_tick(CPU* c,u64 pc){ (void)pc; c->pc=c->x[30]; }
GuestFn swr_interp_entry; static GuestFn table[4];   /* the code: only the widget's own update is called */
static CPU c;
static u64 ask(u64 widget, u64 owner, u64 picture){   /* returns the gamepad picture; the rest is at SLOTS */
  shown=picture; memset(&c,0,sizeof c); c.x[0]=0x60000; c.x[1]=ASSET; c.x[2]=SLOTS; c.x[3]=SLOTS+8; c.x[4]=SLOTS+0x10; c.x[5]=SLOTS+0x18; c.x[6]=owner;
  c.x[19]=widget; c.x[30]=widget? WIDGET_PROMPT_RET : 0x100; prompt(&c,PROMPT_FN); CHECK(c.pc==c.x[30]); return gr64(SLOTS); }
static void ticks(void){ memset(&c,0,sizeof c); table[0]=game_update; c.disp=table; c.code_lo=WIDGET_UPDATE; c.code_hi=WIDGET_UPDATE+16; c.x[30]=0x100; updated=0; tick(&c,ENGINE_TICK); CHECK(c.pc==0x100 && c.x[30]==0x100); }
static void poll(int keyboard_slot,u64 keyboard,u64 pad1,u64 pad2){ orbitals_prompts_poll(&(PromptInput){keyboard_slot,1,0,keyboard,{pad1,pad2}}); }

int main(void){
  g_mem=calloc(1,0xa000000);
  /* ---- the devices */
  poll(0,0,0,0); CHECK(slot_device(0)==PROMPT_KEYBOARD && told==PROMPT_KEYBOARD);            /* no pad: the keyboard plays */
  orbitals_prompts_pad(0,"DualSense",0); poll(0,0,0,0); CHECK(slot_device(0)==PROMPT_PLAYSTATION && told==PROMPT_PLAYSTATION);
  poll(0,1,0,0); CHECK(slot_device(0)==PROMPT_KEYBOARD); poll(0,0,0,0); CHECK(slot_device(0)==PROMPT_KEYBOARD);   /* the last one used */
  poll(0,0,1,0); CHECK(slot_device(0)==PROMPT_PLAYSTATION);
  CHECK(slot_device(1)==PROMPT_PLAYSTATION);                                               /* nobody there yet: as player 1 */
  orbitals_prompts_pad(1,"Pad",0x057e); poll(0,0,0,0); CHECK(slot_device(1)==PROMPT_SWITCH && slot_device(0)==PROMPT_PLAYSTATION);
  orbitals_prompts_pad(1,"Xbox Wireless Controller",0x045e); poll(0,0,0,0); CHECK(slot_device(1)==PROMPT_XBOX);
  orbitals_prompts_pad(1,NULL,0); poll(1,0,0,0); CHECK(slot_device(1)==PROMPT_KEYBOARD && slot_device(0)==PROMPT_PLAYSTATION);
  peer=PROMPT_XBOX; CHECK(slot_device(1)==PROMPT_XBOX && slot_device(0)==PROMPT_PLAYSTATION); peer=0;   /* LAN: the other machine's */

  /* ---- whose prompt */
  put64(OBJECTS,0x1000); put64(0x1000,ITEMS); put32(OBJECTS_NUM,64); put64(NAME_BLOCKS,NAMES);
  u64 p1=player(0), p2=player(1), menu=object("WBP_FrontEnd_Lobby_C",0), chars=object("WBP_FrontEnd_CharacterSelect_C",0);
  u64 join1=icon_in("PlayerReadyWidget1",menu), join2=icon_in("PlayerReadyWidget2",menu), other=icon_in("Back_InputPrompt",menu);
  u64 maki=icon_in("MakiReady",chars), omura=icon_in("OmuraReady",chars);
  CHECK(widget_slot(other,p2)==1 && widget_slot(other,p1)==0 && widget_slot(0,0)==0 && widget_slot(3,p1)==0);
  CHECK(widget_slot(join1,p1)==0 && widget_slot(join2,p1)==1);
  CHECK(widget_slot(maki,p1)==0 && widget_slot(omura,p1)==0);                              /* nobody has chosen */
  *(u8*)GP(chars+HOST_SELECTION)=1; CHECK(widget_slot(maki,p1)==0 && widget_slot(omura,p1)==1);
  *(u8*)GP(chars+HOST_SELECTION)=2; CHECK(widget_slot(maki,p1)==1 && widget_slot(omura,p1)==0);
  joins=1; CHECK(widget_slot(join1,p1)==1 && widget_slot(join2,p1)==0);   /* the lobby counts from the host, */
  CHECK(widget_slot(maki,p1)==1 && widget_slot(omura,p1)==0);   /* the character screen from the player in front of it */
  CHECK(widget_slot(other,p1)==0); joins=0; g_screen=0;

  /* ---- the picture */
  put64(0x953c040,N_RIGHT); put64(0x953c070,N_TOP); put64(K_SPACE,N_SPACE); put64(K_LETTER('E'),N_E); put64(0x953c1a8,N_STICK);
  put64(ASSET+0x30,ROWS); put32(ASSET+0x38,4); put32(ASSET+0x3c,4); put32(ASSET+0x40,15); put32(ASSET+0x58,4); put32(ASSET+0x5c,128); put64(ASSET+ASSET_EMPTY_KEY,0x7777);
  row(0,N_RIGHT,(u64[]){0,0x7101,0x7201,0x7001}); row(1,N_TOP,(u64[]){0,0x7102,0x7202,0x7002}); row(2,N_SPACE,(u64[]){0x7300,0,0,0}); row(3,N_STICK,(u64[]){0,0,0,0x7004});
  prompt_orig=game_prompt; tick_orig=game_tick;
  CHECK(ask(other,p1,0x7001)==0x7101 && gr64(SLOTS+8)==0x5555);                              /* player 1: PlayStation */
  CHECK(ask(join2,p1,0x7001)==0 && gr64(SLOTS+8)==0x7300 && !*(u8*)GP(SLOTS+0x10));            /* player 2: the space bar has a picture */
  CHECK(ask(other,p2,0x7002)==0 && gr64(SLOTS+8)==0x7777 && *(u8*)GP(SLOTS+0x10)==1 && gr64(SLOTS+0x18)==N_E);   /* E: an empty key with its name */
  CHECK(ask(other,p2,0x7004)==0x7004 && gr64(SLOTS+8)==0x5555);                              /* no key for it: the game's own */
  CHECK(ask(0,p2,0x7002)==0x7002 && ask(0,p2,0x7001)==0x7300);                             /* inside a text only a picture fits */
  CHECK(ask(other,p1,0x7004)==0x7004 && ask(other,p1,0)==0);
  put32(ASSET+0x64,9); CHECK(ask(other,p1,0x7001)==0x7001 && ask(other,p2,0x7001)==0x7001); put32(ASSET+0x64,0);   /* a table that does not look right */
  CHECK(asked==10);

  /* ---- the ones on screen follow a change: once, and only those still there */
  ticks(); ticks(); CHECK(updated==0);
  orbitals_prompts_pad(0,"Xbox",0x045e); poll(1,0,0,0); ticks(); CHECK(updated==2); ticks(); CHECK(updated==0);
  put64(ITEMS+0x18ull*gr32(join2+0xc),0); peer=PROMPT_PLAYSTATION; ticks(); CHECK(updated==1 && updated_widget==other); ticks(); CHECK(updated==0);
  ask(maki,p1,0x7001); ticks(); CHECK(updated==0); *(u8*)GP(chars+HOST_SELECTION)=1; ticks(); CHECK(updated==2);   /* the players swap characters */
  ask(maki,p1,0x7001); ticks(); CHECK(updated==0);
  put64(ITEMS+0x18ull*gr32(chars+0xc),0); *(u8*)GP(chars+HOST_SELECTION)=2; ticks(); CHECK(updated==0 && !g_screen);
  if(!fails) puts("ok");
  return fails!=0;
}
'''


class PromptTests(unittest.TestCase):
    def test_each_player_sees_the_buttons_of_their_own_device(self):
        cc = os.environ.get('CC_HOST') or shutil.which('gcc') or shutil.which('clang')
        if not cc: self.skipTest('no C compiler')
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, 't.c'); exe = os.path.join(d, 't')
            with open(p, 'w') as f: f.write(SOURCE)
            r = subprocess.run([cc, '-O1', '-w', '-I', os.path.join(ROOT, 'runtime'), p, '-o', exe], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr[-3000:])
            r = subprocess.run([exe], capture_output=True, text=True)
            self.assertEqual((r.returncode, r.stdout.strip()), (0, 'ok'), r.stdout)


if __name__ == '__main__':
    unittest.main()
