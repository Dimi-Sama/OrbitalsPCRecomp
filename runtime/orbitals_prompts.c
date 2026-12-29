/* Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
/* Each player sees the buttons of what they play with: a PlayStation pad, an Xbox pad, a Switch pad, or the keyboard and mouse.

   orbitals_buttons.c wraps the two places where the game picks a button's picture and gives both players the icons of player 1's pad. Its
   text is part of what the compiled game code is checked against, so a change there would make every player compile the game again. This
   file keeps it as it is, lets it find and check the two places, and with button_layout=auto puts its own wrappers there instead.

   - The action prompt gets the prompt's owner as its last argument, a ULocalPlayer: ControllerId is the player's slot.
   - The icon table also has pictures of the keyboard and the mouse (platform 0). A letter has none: the game shows an empty key with the
     letter written on it, from the FKey the prompt returns. A keyboard player's prompt is returned as the game's own keyboard prompt, with
     no gamepad picture, and the widget does the rest. The key is the one Liftoff's keyboard layout has on that button, not the game's own
     PC key: the game only ever sees a controller.
   - Where only a picture fits (icons inside a text, the ring around a held button) a letter keeps the controller's picture. So does the
     left stick, which has no single key.
   - A prompt on screen is asked for again when its player takes another device: the widgets seen are remembered by their place in the
     object table, checked before each use, and refreshed on the game's thread.
   - In a LAN session player 2 is on the other machine, which says what they play with (lan_link.c).
   SWR_PROMPT_DEVICES=1,4 (tests) fixes the devices of player 1 and player 2, as numbered in orbitals_prompts.h */
#include "orbitals_buttons.h"
#include "orbitals_prompts.h"
#include "lan_link.h"
static u64 g_ei_vtable;
int mem_with_range(u64 addr, u64 len, void (*fn)(u64 addr, u64 len, void* ctx), void* ctx);
int mem_span_ok_locked(u64 addr, u64 size, u32 perm);
#include "orbitals_buttons_internal.h"

enum { PROMPT_FN=SWR_ORBITALS_ICON_PROMPT, LOOKUP_FN=SWR_ORBITALS_ICON_LOOKUP, WIDGET_UPDATE=0x40c69f0, ENGINE_TICK=0x2d79aa0,
       WIDGET_PROMPT_RET=0x40c7614, WIDGET_LOOKUP_RET=0x465836c,   /* the return addresses of the icon widget and of the ring widget */
       OBJECTS=0x953a6a0, OBJECTS_NUM=0x953a6b4, NAME_BLOCKS=0x9500978, OBJECT_NAME=0x18, OBJECT_OUTER=0x20, HOST_SELECTION=0x745, WIDGET_PLAYER=0x328, PLAYER_CONTROLLER_ID=0xe0, ASSET_EMPTY_KEY=0x80 };

/* ---- the devices */
static int g_auto=1, g_installed;
static int g_pad_dev[2], g_dev[2], g_fixed[2];
static int g_natural=1, g_mouse;
static unsigned g_changes;   /* counts device changes: the game thread refreshes the prompts */

void orbitals_prompts_ini(const char* k, const char* v){ if(!strcmp(k,"button_layout")) g_auto=!strcmp(v,"auto"); }

/* as pad_kind in orbitals_buttons.c */
static int pad_device(const char* name, unsigned vendor){
  if(vendor==0x054c) return PROMPT_PLAYSTATION;
  if(vendor==0x057e) return PROMPT_SWITCH;
  static const char* const sony[]={"PS3","PS4","PS5","DualShock","DualSense","PlayStation","Sony"};
  static const char* const nin[]={"Nintendo","Joy-Con","Pro Controller","Switch"};
  for(unsigned i=0;name && i<sizeof sony/sizeof *sony;i++) if(strstr(name,sony[i])) return PROMPT_PLAYSTATION;
  for(unsigned i=0;name && i<sizeof nin/sizeof *nin;i++) if(strstr(name,nin[i])) return PROMPT_SWITCH;
  return PROMPT_XBOX;
}
static void set_device(int slot, int dev){
  static const char* const names[]={"none","PlayStation","Xbox","Nintendo","keyboard"};
  if(__atomic_exchange_n(&g_dev[slot],dev,__ATOMIC_RELAXED)==dev) return;
  if(g_installed) LOG("Orbitals: player %d's prompts: %s\n",slot+1,names[dev]);
  if(slot==0) lan_set_device(dev);
  __atomic_fetch_add(&g_changes,1,__ATOMIC_RELEASE);
}
void orbitals_prompts_pad(int slot, const char* name, unsigned vendor){
  if(slot<0 || slot>1) return;
  g_pad_dev[slot]= name? pad_device(name,vendor) : PROMPT_NONE;
  if(name) set_device(slot,g_pad_dev[slot]);
}
/* the frontend thread, every poll. A player with both a pad and the keyboard has the prompts of the one used last */
void orbitals_prompts_poll(const PromptInput* in){
  if(!g_auto) return;
  if(__atomic_exchange_n(&g_natural,in->natural,__ATOMIC_RELAXED)!=in->natural || __atomic_exchange_n(&g_mouse,in->mouse,__ATOMIC_RELAXED)!=in->mouse)
    __atomic_fetch_add(&g_changes,1,__ATOMIC_RELEASE);
  for(int s=0;s<2;s++){
    int keyboard= s==in->keyboard_slot, dev=g_dev[s];
    if(!g_pad_dev[s]) dev= keyboard? PROMPT_KEYBOARD : PROMPT_NONE;
    else if(in->pad[s] || !keyboard) dev=g_pad_dev[s];
    else if(in->keyboard) dev=PROMPT_KEYBOARD;
    set_device(s,g_fixed[s]? g_fixed[s] : dev);
  }
}
static int slot_device(int slot){
  int own=__atomic_load_n(&g_dev[0],__ATOMIC_RELAXED), other=__atomic_load_n(&g_dev[1],__ATOMIC_RELAXED), peer=lan_peer_device();
  if(peer) other=peer;
  int dev= slot==1? (other? other : own) : (own? own : other);
  return dev? dev : PROMPT_SWITCH;
}

/* ---- the game's data */
static u64 g_base;
/* the object a weak pointer (index, serial) names, 0 when it is gone: FWeakObjectPtr::Get */
static u64 object_at(u32 index, u32 serial, int check_serial){
  if((int32_t)index<0 || index>=gr32(g_base+OBJECTS_NUM)) return 0;
  u64 chunks=gr64(g_base+OBJECTS), chunk= guest_span_readable(chunks+8ull*(index>>16),8,8)? gr64(chunks+8ull*(index>>16)) : 0;
  u64 item=chunk+0x18ull*(index&0xffff);
  if(!chunk || !guest_span_readable(item,0x18,8)) return 0;
  if((check_serial && (!serial || gr32(item+0x10)!=serial)) || (gr32(item+8)&0x10200000)) return 0;
  return gr64(item);
}
static int player_slot(u64 player){   /* a ULocalPlayer's ControllerId; without a player (a widget of nobody) player 1 */
  if((player&7) || !guest_span_readable(player,PLAYER_CONTROLLER_ID+4,8)) return 0;
  return gr32(player+PLAYER_CONTROLLER_ID)==1; }

static int is_named(u64 object, const char* text){   /* the object's FName: a 2-byte header (length << 6 | flags), then the characters */
  if((object&7) || !guest_span_readable(object,0x28,8)) return 0;
  u32 id=gr32(object+OBJECT_NAME), n=(u32)strlen(text);
  u64 block=gr64(g_base+NAME_BLOCKS+8ull*(id>>16)), entry=block+2ull*(id&0xffff);
  return block && guest_span_readable(entry,2+n,2) && (*(u16*)GP(entry)>>6)==n && !(*(u16*)GP(entry)&1) && !memcmp(GP(entry+2),text,n); }
static u64 outer(u64 object){ return object && !(object&7) && guest_span_readable(object,0x28,8)? gr64(object+OBJECT_OUTER) : 0; }
/* The two screens before a game belong to player 1, both players' "ready" buttons included. What the icon is in (icon -> tree -> that)
   tells whose it is. The lobby numbers its two from the host, who is the other player to the joiner of a LAN session. The character screen
   has one for each character and says which one its own first player took (HostSelection: on the joiner's machine that is the joiner). */
static u64 g_screen; static u32 g_screen_index; static int g_screen_first;   /* the character screen on show (game thread only) */
static int first_character(u64 screen){ return guest_span_readable(screen,HOST_SELECTION+1,8)? *(u8*)GP(screen+HOST_SELECTION) : 0; }
static int widget_slot(u64 widget, u64 player){
  if(player_slot(player)) return 1;
  u64 in=outer(outer(widget));
  if(!in) return 0;
  if(is_named(in,"PlayerReadyWidget1")) return lan_is_joiner();
  if(is_named(in,"PlayerReadyWidget2")) return !lan_is_joiner();
  int maki=is_named(in,"MakiReady"); u64 screen= maki || is_named(in,"OmuraReady")? outer(outer(in)) : 0;
  if(!screen) return 0;
  int first=first_character(screen);
  g_screen=screen; g_screen_index=gr32(screen+0xc); g_screen_first=first;
  return (first==1 || first==2) && (first==1)!=maki; }

/* EKeys (main's data, FKey 0x18 bytes, its FName first) */
enum { K_MOUSE=0x953b2c0, K_LMB=0x953b350, K_RMB=0x953b368, K_BACKSPACE=0x953b3c8, K_TAB=0x953b3e0, K_ENTER=0x953b3f8, K_SPACE=0x953b458,
       K_LEFT=0x953b4d0, K_UP=0x953b4e8, K_RIGHT=0x953b500, K_DOWN=0x953b518, K_1=0x953b578, K_3=0x953b5a8, K_A=0x953b650, K_SHIFT=0x953bb78 };
#define K_LETTER(c) (K_A+0x18*((c)-'A'))
/* the keyboard key Liftoff has on a gamepad key (keymap() of the two backends), 0 for none */
static u32 keyboard_key(u64 name){
  static const struct { u32 pad, natural, classic, mouse; } map[]={
    {0x953c040,K_SPACE,K_SPACE}, {0x953c028,K_SHIFT,K_LETTER('Z')},                        /* right (A), bottom (B) */
    {0x953c070,K_LETTER('E'),K_LETTER('C')}, {0x953c058,K_LETTER('F'),K_LETTER('V')},      /* top (X), left (Y) */
    {0x953c088,K_LETTER('Q'),K_LETTER('Q')}, {0x953c0a0,K_LETTER('R'),K_LETTER('E')},      /* L, R */
    {0x953c0b8,K_1,K_1,K_RMB}, {0x953bf50,K_1,K_1,K_RMB}, {0x953c0d0,K_3,K_3,K_LMB}, {0x953bf68,K_3,K_3,K_LMB},   /* ZL, ZR and their axes */
    {0x953c010,K_ENTER,K_ENTER}, {0x953bfb0,K_TAB,K_BACKSPACE},                            /* +, - */
    {0x953c0e8,K_UP,K_UP}, {0x953c100,K_DOWN,K_DOWN}, {0x953c118,K_RIGHT,K_RIGHT}, {0x953c130,K_LEFT,K_LEFT},
    {0x953c148,K_LETTER('W'),K_LETTER('W')}, {0x953c160,K_LETTER('S'),K_LETTER('S')},      /* left stick up, down, right, left */
    {0x953c178,K_LETTER('D'),K_LETTER('D')}, {0x953c190,K_LETTER('A'),K_LETTER('A')},
    {0x953bf08,0,0,K_MOUSE}, {0x953bf20,0,0,K_MOUSE}, {0x953bf38,0,0,K_MOUSE} };           /* right stick, its two axes */
  int natural=__atomic_load_n(&g_natural,__ATOMIC_RELAXED), mouse=__atomic_load_n(&g_mouse,__ATOMIC_RELAXED);
  for(unsigned i=0;name && i<sizeof map/sizeof *map;i++)
    if(gr64(g_base+map[i].pad)==name) return mouse && map[i].mouse? map[i].mouse : natural? map[i].natural : map[i].classic;
  return 0;
}

/* InputIcons of the asset, read as icon_pairs does. For each live key: its FName and its pictures */
typedef struct { u64 name, desktop, sw, rep; } IconRow;
enum { ICON_ROWS=256 };
static int icon_rows(u64 asset, int want, IconRow* t){   /* the number of rows, 0 when the table does not look right */
  if((asset&7) || !guest_span_readable(asset,0x88,8)) return 0;
  u64 data=gr64(asset+0x30); int bad, n=0;
  u32 num=gr32(asset+0x38), max=gr32(asset+0x3c), bits=gr32(asset+0x58), nfree=gr32(asset+0x64);
  if(!num || num>ICON_ROWS || !data || (data&7) || !guest_span_readable(data,0x70ull*num,8)) return 0;
  u64 words=icon_flags(asset+0x40,gr64(asset+0x50),bits,gr32(asset+0x5c),num,max,nfree,ICON_KEYS_MAX,&bad);
  if(!words) return 0;
  for(u32 i=0;i<bits;i++){
    if(!icon_live(words,i)) continue;
    u64 el=data+0x70ull*i; IconRow r={gr64(el),0,0,0};
    if(icon_plat_find(el,0,&r.desktop)<0 || icon_plat_find(el,3,&r.sw)<0 || (want<=PROMPT_XBOX && icon_plat_find(el,(u8)want,&r.rep)<0)) return 0;
    t[n++]=r;
  }
  return n;
}
static u64 desktop_icon(const IconRow* t, int n, u32 key){
  u64 name=gr64(g_base+key);
  for(int i=0;name && i<n;i++) if(t[i].name==name) return t[i].desktop;
  return 0; }

/* the prompts on screen, by object: refreshed when a device changes (game thread only) */
typedef struct { u64 widget; u32 index; } SeenWidget;
static SeenWidget g_seen[64]; static unsigned g_nseen;
static int seen_alive(const SeenWidget* s){ return object_at(s->index,0,0)==s->widget && guest_span_readable(s->widget,0x3b8,8); }
static void remember(u64 widget){
  if((widget&7) || !guest_span_readable(widget,0x3b8,8)) return;
  u32 index=gr32(widget+0xc); int spare=-1;
  for(int i=0;i<64;i++){
    if(g_seen[i].widget==widget){ g_seen[i].index=index; return; }
    if(spare<0 && (!g_seen[i].widget || !seen_alive(&g_seen[i]))) spare=i;
  }
  g_seen[spare>=0? (unsigned)spare : g_nseen++%64]=(SeenWidget){widget,index};
}

/* ---- the wrappers. x0..x7 are the arguments; after the original only the caller's own output slots are read and written */
static GuestFn prompt_orig, lookup_orig, tick_orig;

static void prompt(CPU* c, u64 entry){
  u64 action=c->x[0], asset=c->x[1], pad=c->x[2], kb=c->x[3], label=c->x[4], key=c->x[5], player=c->x[6], ret=c->x[30]-g_base;
  if(ret==WIDGET_PROMPT_RET) remember(c->x[19]);
  int slot= ret==WIDGET_PROMPT_RET? widget_slot(c->x[19],player) : player_slot(player), dev=slot_device(slot), n=0;
  IconRow t[ICON_ROWS];
  if(dev!=PROMPT_SWITCH && action && asset && !((pad|kb|key)&7) && guest_span_writable(pad,8,8) && guest_span_writable(kb,8,8) &&
     guest_span_writable(label,1,1) && guest_span_writable(key,0x18,8)) n=icon_rows(asset,dev,t);
  u64 empty= n? gr64(asset+ASSET_EMPTY_KEY) : 0;
  prompt_orig(c,entry);
  u64 sw= n? gr64(pad) : 0;
  if(!sw) return;
  if(dev!=PROMPT_KEYBOARD){   /* the same key's picture for this pad; keys that share a Switch picture have to agree */
    u64 rep=0;
    for(int i=0;i<n;i++) if(t[i].sw==sw){ if(!t[i].rep || (rep && rep!=t[i].rep)) return; rep=t[i].rep; }
    if(rep) memcpy(GP(pad),&rep,8);
    return;
  }
  u32 k=0;
  for(int i=0;i<n && !k;i++) if(t[i].sw==sw) k=keyboard_key(t[i].name);
  u64 zero=0, name= k? gr64(g_base+k) : 0, icon= k? desktop_icon(t,n,k) : 0;
  if(!name) return;
  if(ret!=WIDGET_PROMPT_RET){ if(icon) memcpy(GP(pad),&icon,8); return; }   /* an icon inside a text */
  if(!icon){   /* an empty key with this key's name on it */
    u64 ref=gr64(key+0x10);
    if(!empty) return;
    if(ref){   /* the key the game wrote there: let go of its details, which the game's own list of keys also holds */
      if((ref&7) || !guest_span_writable(ref,0x10,8) || (int32_t)gr32(ref+8)<2) return;
      __atomic_fetch_sub((u32*)GP(ref+8),1,__ATOMIC_ACQ_REL);
    }
    memcpy(GP(key),&name,8); memcpy(GP(key+8),&zero,8); memcpy(GP(key+0x10),&zero,8);   /* the game finds the details by the name */
    icon=empty; *(u8*)GP(label)=1;
  } else *(u8*)GP(label)=0;
  memcpy(GP(kb),&icon,8); memcpy(GP(pad),&zero,8);
}

/* (asset, const FKey*, platform, texture out) -> bool: the ring around a held button, and Blueprints (no player: player 1) */
static void lookup(CPU* c, u64 entry){
  u64 asset=c->x[0], key=c->x[1], out=c->x[3], lr=c->x[30], widget=c->x[19]; u8 plat=(u8)c->x[2]; int slot=0;
  if(lr-g_base==WIDGET_LOOKUP_RET && guest_span_readable(widget,WIDGET_PLAYER+8,8))
    slot=player_slot(object_at(gr32(widget+WIDGET_PLAYER),gr32(widget+WIDGET_PLAYER+4),1));
  int dev=slot_device(slot);
  if((plat!=3 && plat!=2) || dev==PROMPT_SWITCH || dev==plat || !guest_span_writable(out,8,8)){ lookup_orig(c,entry); return; }
  if(dev==PROMPT_KEYBOARD){
    IconRow t[ICON_ROWS]; int n= guest_span_readable(key,8,8)? icon_rows(asset,dev,t) : 0;
    u32 k= n? keyboard_key(gr64(key)) : 0; u64 icon= k? desktop_icon(t,n,k) : 0;
    lookup_orig(c,entry);
    if((c->x[0]&1) && icon) memcpy(GP(out),&icon,8);
    return;
  }
  u64 before=gr64(out);
  c->x[2]=(u64)dev;
  lookup_orig(c,entry);
  if((c->x[0]&1) && gr64(out)) return;
  memcpy(GP(out),&before,8);
  c->x[0]=asset; c->x[1]=key; c->x[2]=plat; c->x[3]=out; c->x[30]=lr;
  lookup_orig(c,entry);
}

static void tick(CPU* c, u64 entry){
  u64 lr=c->x[30];
  tick_orig(c,entry);
  static unsigned done; static int peer; int now=lan_peer_device();
  unsigned changes=__atomic_load_n(&g_changes,__ATOMIC_ACQUIRE);
  if(g_screen && object_at(g_screen_index,0,0)!=g_screen) g_screen=0;
  int chosen= g_screen && first_character(g_screen)!=g_screen_first;   /* the players swapped characters */
  if((changes==done && now==peer && !chosen) || c->pc!=lr) return;
  done=changes; peer=now;
  for(int i=0;i<64;i++){
    if(!g_seen[i].widget) continue;
    if(!seen_alive(&g_seen[i])){ g_seen[i].widget=0; continue; }
    const u64 stop=0xFFFFFFFFFFFF0000ull;   /* a guest call on this thread, as swr_nvn_guest_call */
    c->x[0]=g_seen[i].widget; c->x[30]=stop; c->pc=g_base+WIDGET_UPDATE;
    while(c->pc!=stop){ GuestFn f=swr_lookup(c,c->pc); f(c,c->pc); }
  }
  c->x[30]=lr; c->pc=lr;
}

static int same_code(const SwrModInfo* mod, u64 off, const u32* w, int n){
  u64 a=mod->base+off;
  if(a<g_code_lo || a+4ull*n>g_code_hi) return 0;
  for(int i=0;i<n;i++) if(gr32(a+4ull*i)!=w[i]) return 0;
  return 1; }
void orbitals_prompts_install(const SwrModInfo* mod){
  GuestFn *p=NULL, *l=NULL, p0=NULL, l0=NULL;
  if(mod->base+PROMPT_FN>=g_code_lo && mod->base+LOOKUP_FN<g_code_hi){
    p=&g_disp[(mod->base+PROMPT_FN-g_code_lo)/4]; l=&g_disp[(mod->base+LOOKUP_FN-g_code_lo)/4]; p0=*p; l0=*l; }
  orbitals_buttons_install(mod);
  if(!g_auto || !p || *p==p0 || *l==l0) return;   /* not the main module of 1.0.5, or the player chose one layout for both */
  static const u32 update[]={0xf941cc01,0xb4000081,0xb9400828,0x37f00048,0x140002e0,0xd65f03c0}, engine[]={0xd503237f,0xd10303ff,0xfd002be8,0x1e204008},
                   context[]={0xd503237f,0xa9be7bfd,0xf9000bf3,0xaa0003f3,0x910ca000};
  if(!same_code(mod,0x270c3c0,context,5) || !same_code(mod,WIDGET_PROMPT_RET-4,(const u32[]){0x94000054},1)){
    LOG("Orbitals: prompts for each player: not applied (the prompt's owner was not found)\n"); return; }
  g_base=mod->base; prompt_orig=p0; lookup_orig=l0; *p=prompt; *l=lookup; g_installed=1;
  GuestFn* e=&g_disp[(g_base+ENGINE_TICK-g_code_lo)/4];
  if(*e && same_code(mod,WIDGET_UPDATE,update,6) && same_code(mod,ENGINE_TICK,engine,4)){ tick_orig=*e; *e=tick; }
  const char* fixed=getenv("SWR_PROMPT_DEVICES"); if(fixed) sscanf(fixed,"%d,%d",&g_fixed[0],&g_fixed[1]);
  LOG("Orbitals: each player's prompts follow their own controller or keyboard\n");
}
