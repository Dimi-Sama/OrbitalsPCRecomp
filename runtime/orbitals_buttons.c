/* Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
/* Optional button layouts; Nintendo defaults leave the game unchanged. */
#include "rt.h"
#include "orbitals_buttons.h"



/* ===================================================================== button layout
   Measured on the PC (2026-11-26, docs/BUTTON_LAYOUT.md):
   - Icons: DA_PlatformInputIcons maps each key to a texture per EPlatformType (Desktop 0, Playstation 1, Xbox 2, Switch 3) and the Switch 2
     build always asks for the Switch one. button_layout=xbox / playstation wraps the game's icon lookup (icon_lookup) and the action
     prompt that inlines its own Switch lookup (icon_prompt) so that a Switch icon becomes that controller's texture for the same key
     (observed in the original implementation). Buttons keep their
     places unless button_accept_bottom is on, and the icons follow the key either way.
   - Accept on the bottom button (button_accept_bottom=1, experimental): the Switch 2 build redirects six Enhanced Input mapping contexts
     to Switch versions (BP_Switch2InputPlatformData, MappingContextRedirects) and its UI lists those Switch versions
     (MoreporkDeveloperSettings PlatformMappingContexts). The redirect data does not come from the config at run time (a user Input.ini,
     the Generated platform layer and a replaced Switch2Input.ini inside the pak were all ignored), so as the redirect maps load the
     runtime points each redirect at its own source context (ei_virtual) and gives the UI the PC contexts (user Game.ini):
     the lobby, the pause menu and the game then accept on the bottom button. CommonUI's own buttons (title screen, main menu,
     "Comenzar") and Slate navigation use the platform's accept / back keys: those two EKeys globals are swapped at start (ekeys_init).
   nintendo changes nothing. auto (the default, also when Orbitals.ini has no button_layout line: the launcher's "Automatic" writes none) follows the controller. */
static int g_layout=1;   /* 0 nintendo, 1 xbox, 2 playstation (1 with g_layout_auto: the controller decides) */
static int g_layout_auto=1;   /* button_layout=auto: the prompts follow the controller (orbitals_buttons_pad) */
static int g_pad_present[2];   /* a pad is connected in that player slot */
static int g_pad_kind[2];   /* per player slot: 0 none or Nintendo, 1 PlayStation, 2 Xbox (and every other pad, the Steam Deck's included) */
static int g_layout_overlay_mounted;
static int g_accept_auto=1;   /* button_accept_bottom=auto: on when the first controller found at start is not a Nintendo one */
static int accept_resolve(void);
static int g_accept_bottom;   /* button_accept_bottom=1: Enhanced Input's Switch redirects taken out (experimental) */

static int write_text(const char* path, const char* text){
  FILE* f=fopen(path,"wb"); if(!f) return 0;
  int ok=fputs(text,f)>=0;
  if(fclose(f)) ok=0;
  if(!ok) remove(path);
  return ok;
}

const char* orbitals_layout_overlay(void){
  accept_resolve();
  if(!g_layout || !g_accept_bottom) return NULL;
  static char root[1200];
  const char* name= g_layout==1? "xbox" : "playstation";
  char dir[1400];
  snprintf(root,sizeof root,"%sbutton_layout",g_exedir); plat_mkdir(root);
  snprintf(root,sizeof root,"%sbutton_layout/%s",g_exedir,name); plat_mkdir(root);
  static const char* parts[]={"Orbitals","Saved","Config","Switch2"};
  size_t n=(size_t)snprintf(dir,sizeof dir,"%s",root);
  for(unsigned i=0;i<4 && n<sizeof dir;i++){ n+=(size_t)snprintf(dir+n,sizeof dir-n,"/%s",parts[i]); plat_mkdir(dir); }
  char path[1500];
  snprintf(path,sizeof path,"%s/Game.ini",dir);
  if(!write_text(path,
    "; written by the runtime (button_accept_bottom): the UI's input contexts are the PC version's ones\n"
    "[/Script/MoreporkUI.MoreporkDeveloperSettings]\n"
    "!PlatformMappingContexts=ClearArray\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/UI/IMC_UI_Default.IMC_UI_Default\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/IMC_Cutscene.IMC_Cutscene\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/IMC_SpiritJug.IMC_SpiritJug\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/IMC_SettlementGames.IMC_SettlementGames\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/UI/IMC_UI_CRU.IMC_UI_CRU\n"
    "+PlatformMappingContexts=/Game/Orbitals/Input/IMC_Default.IMC_Default\n")){
    LOG("Orbitals: button layout %s: could not write %s\n",name,dir); return NULL; }
  LOG("Orbitals: accept on the bottom button (Unreal user config from %s)\n",root);
  return root;
}

/* The Switch 2 mapping context redirects are not read from the config at run time (neither the user layer nor a replaced
   Switch2Input.ini changes them: measured 2026-11-26), so they are taken out of the loaded data instead. UEnhancedInputPlatformData
   (0x78 bytes) keeps MappingContextRedirects as a TMap at +0x28: TSparseArray data
   pointer +0x28, count +0x30, capacity +0x34, allocation bits (heap pointer +0x48 when set, else inline +0x38; bit count +0x50), first free +0x58,
   free count +0x5c. Each redirect's target is set to its source (IMC_UI_Default -> IMC_UI_Default): no element is added or removed, so
   the map's structure stays valid for its readers, and Enhanced Input keeps the PC version's contexts at its next rebuild. The game's own
   UI list (MoreporkDeveloperSettings PlatformMappingContexts, user Game.ini) is set to the same PC contexts so the prompts match. */
enum { EI_PLATFORM_DATA_VTABLE=0x8035b40, EI_COMPLETE_DTOR=0x1684a40, EI_DELETING_DTOR=0x1684af0 };
static u64 g_ei_vtable;
int mem_with_range(u64 addr, u64 len, void (*fn)(u64 addr, u64 len, void* ctx), void* ctx);
int mem_span_ok_locked(u64 addr, u64 size, u32 perm);   /* inside mem_with_range only */
#include "orbitals_buttons_internal.h"
/* Button icons: DA_PlatformInputIcons (UMoreporkInputIconDataAsset) keeps InputIcons, a TMap<FKey, entry> (0x70-byte elements at
   +0x30) whose entry holds a TMap<EPlatformType, UTexture2D*> (Desktop 0, Playstation 1, Xbox 2, Switch 3; 0x18-byte elements: key
   byte, texture at +8). The per-key lookup (asset, const FKey*, EPlatformType, UTexture2D** out) -> bool is called
   by the GetIconBrushForKey exec (Blueprint prompts) and the native icon widget, which asks for Switch 3 when it has an owning
   player and Xbox 2 otherwise. The action prompt inlines the same lookup (icon_prompt_install below). button_layout=xbox /
   playstation wraps that function: a Switch request (and, for playstation, the Xbox fallback) looks up the layout's entry first and
   falls back to the original request when the key has none or a NULL texture (icon_lookup, orbitals_buttons.h). Only the caller's output slot is written. Both callers reach it with a direct bl, which the generated code turns into a direct C call unless codegen.py lists the
   target in DYNAMIC_CALLS: then the call goes through g_disp, where the wrapper sits. The code module says which targets it built
   that way (swr_dynamic_calls); without it the wrapper would never run, so nothing is installed. */
enum { ICON_LOOKUP=SWR_ORBITALS_ICON_LOOKUP, ICON_CALL_BP=0x40b3f34, ICON_CALL_WIDGET=0x4658368 };
static void icon_install(const SwrModInfo* mod){
  /* entry pacibsp; stp x29, x30, [sp, #-0x40]!; mov w12, #0x70 (outer element); mov w10, #0x18 (inner element); ldrb w12, [x11]
     (platform key); ldr x8, [x11, #8] (texture); and the two callers' bl */
  static const struct { u32 off, w; } sig[]={ {ICON_LOOKUP,0xd503237f}, {0x40c8424,0xa9bc7bfd}, {0x40c84b8,0x52800e0c}, {0x40c8524,0x5280030a},
                                               {0x40c852c,0x3940016c}, {0x40c8550,0xf9400568}, {ICON_CALL_BP,0x9400513b}, {ICON_CALL_WIDGET,0x97e9c02e} };
  for(unsigned i=0;i<sizeof sig/sizeof sig[0];i++){
    u64 a=mod->base+sig[i].off;
    if(a<g_code_lo || a>=g_code_hi || gr32(a)!=sig[i].w){ LOG("Orbitals: button icons: not applied (icon lookup not found, %x)\n",sig[i].off); return; }
  }
  u64 pc=mod->base+ICON_LOOKUP;
  GuestFn* e=&g_disp[(pc-g_code_lo)/4];
  if(!*e){ LOG("Orbitals: button icons: not applied (icon lookup has no entry)\n"); return; }
  if(!code_dynamic_call(pc)){ LOG("Orbitals: button icons: not applied (the game code calls the icon lookup directly: generate it again with this SwitchRecomp)\n"); return; }
  icon_lookup_orig=*e; *e=icon_lookup;
  LOG("Orbitals: button icons: %s icons (icon lookup main+%x wrapped)\n",g_layout==1?"Xbox":"PlayStation",ICON_LOOKUP);
}
/* The action prompt (icon_prompt, orbitals_buttons.h) looks the action's keys up in the same InputIcons map with Switch 3 inlined.
   The title, menus, lobby, settings and co-op prompts reach it via two direct bl instructions. Installed on its own, with its own
   checks: the entry, the arguments it keeps (x2 into x20, then [sp+8]), both strides, the outer map fields, the inner map fields and
   hash mask, the platform compare (cmp w8, #3), the texture load and its store to the pad slot, and the two callers' bl words. */
enum { ICON_PROMPT=SWR_ORBITALS_ICON_PROMPT, ICON_PROMPT_CALL_A=0x40c7610, ICON_PROMPT_CALL_B=0x40d64b0 };
static void icon_prompt_install(const SwrModInfo* mod){
  static const struct { u32 off, w; } sig[]={
    {ICON_PROMPT,0xd503237f}, {0x40c7764,0xd10243ff},                         /* pacibsp; sub sp, sp, #0x90 */
    {0x40c77a0,0xaa0203f4}, {0x40c77c8,0xf90007f4},                          /* mov x20, x2; str x20, [sp, #8] */
    {0x40c77c4,0x52800e1a}, {0x40c7824,0xb9403b08}, {0x40c7828,0xb9406709},  /* mov w26, #0x70; ldr w8, [x24, #0x38]; ldr w9, [x24, #0x64] */
    {0x40c7860,0xf9401b09}, {0x40c7874,0xb9406908},                          /* ldr x9, [x24, #0x30]; ldr w8, [x8, #0x68] */
    {0x40c7904,0xb9402109}, {0x40c7908,0xb9404d0a}, {0x40c7914,0xf9402d0a},  /* inner count +0x20, free +0x4c, hash heap +0x58 */
    {0x40c7918,0x91014109}, {0x40c7924,0xb940610a}, {0x40c792c,0x1200054a},  /* hash inline +0x50, hash size +0x60, and w10, w10, #3 */
    {0x40c793c,0xf9400d09}, {0x40c7940,0x52800308}, {0x40c7948,0x39400148},  /* inner data +0x18; mov w8, #0x18; ldrb w8, [x10] */
    {0x40c794c,0x71000d1f}, {0x40c7954,0xb940114a},                          /* cmp w8, #3; ldr w10, [x10, #0x10] */
    {0x40c79d0,0xf9400548}, {0x40c79d4,0xf94007e9}, {0x40c79d8,0xf9000128},  /* ldr x8, [x10, #8]; ldr x9, [sp, #8]; str x8, [x9] */
    {ICON_PROMPT_CALL_A,0x94000054}, {ICON_PROMPT_CALL_B,0x97ffc4ac} };
  for(unsigned i=0;i<sizeof sig/sizeof sig[0];i++){
    u64 a=mod->base+sig[i].off;
    if(a<g_code_lo || a>=g_code_hi || gr32(a)!=sig[i].w){ LOG("Orbitals: button prompts: not applied (action prompt not found, %x)\n",sig[i].off); return; }
  }
  u64 pc=mod->base+ICON_PROMPT;
  GuestFn* e=&g_disp[(pc-g_code_lo)/4];
  if(!*e){ LOG("Orbitals: button prompts: not applied (action prompt has no entry)\n"); return; }
  if(!code_dynamic_call(pc)){ LOG("Orbitals: button prompts: not applied (the game code calls the action prompt directly: generate it again with this SwitchRecomp)\n"); return; }
  icon_prompt_orig=*e; *e=icon_prompt;
  LOG("Orbitals: button prompts: %s icons (action prompt main+%x wrapped)\n",g_layout==1?"Xbox":"PlayStation",ICON_PROMPT);
}
/* The platform's accept / back keys. Unreal builds EKeys::Virtual_Accept = FPlatformInput::GetGamepadAcceptKey() and Virtual_Back =
   GetGamepadBackKey() as copies of two face button FKeys at the end of the EKeys static initializer (called once from the init array).
   On Switch accept = FaceButton_Right, back = FaceButton_Bottom. Every runtime reader goes
   through those two globals (directly or via the GOT): FNavigationConfig's KeyActionRules (built later,
   when Slate starts), FAnalogCursor / FCommonAnalogCursor's click, CommonUI's action router accept / back. Enhanced Input mappings and
   the game's own bInvertFaceBottomFaceRight name the physical keys and are not touched, so jump stays on the bottom button.
   button_accept_bottom swaps the two 0x18-byte FKeys (FName, KeyDetails pointer, reference controller) right after the initializer
   returns, on the game's main thread before any other code reads them: each controller stays referenced once, by the other global,
   so the reference counts and the exit-time destructors are unchanged. Every check below must hold or nothing is written. */
enum { EKEYS_INIT=0x50dca0, EKEY_BOTTOM=0x953c028, EKEY_RIGHT=0x953c040, EKEY_ACCEPT=0x953d438, EKEY_BACK=0x953d450,
       GOT_ACCEPT=0x8ff8dc0, GOT_BACK=0x8ff8dc8 };
static GuestFn ekeys_init_orig; static u64 g_main_base;
static void ekeys_init(CPU* c, u64 entry){
  ekeys_init_orig(c,entry);
  u64 b=g_main_base, acc=b+EKEY_ACCEPT, back=b+EKEY_BACK, bot=b+EKEY_BOTTOM, right=b+EKEY_RIGHT;
  const char* why=NULL;
  if(!guest_span_readable(acc,0x30,8) || !guest_span_readable(bot,0x30,8) || !guest_span_readable(b+GOT_ACCEPT,16,8)) why="keys not readable";
  else if(gr64(b+GOT_ACCEPT)!=acc || gr64(b+GOT_BACK)!=back) why="GOT entries differ";
  else if(memcmp(GP(acc),GP(right),0x18) || memcmp(GP(back),GP(bot),0x18)) why="accept is not the right button";
  else if(!gr64(acc) || gr64(acc)==gr64(back)) why="key names";
  if(why){ LOG("Orbitals: accept on the bottom button: not applied (%s)\n",why); return; }
  u8 t[0x18]; memcpy(t,GP(acc),0x18); memcpy(GP(acc),GP(back),0x18); memcpy(GP(back),t,0x18);
  LOG("Orbitals: accept on the bottom button: platform accept key = bottom face button, back = right face button\n");
}
static void ekeys_install(const SwrModInfo* mod){
  u64 pc=mod->base+EKEYS_INIT;
  /* pacibsp at the entry; the two copies: ldp x8, x10, [x20]; adrp x9; add x9, x9, #0x438 / ldp x8, x10, [x19]; adrp x9; add x9, x9, #0x450 */
  static const struct { u32 off, w; } sig[]={ {EKEYS_INIT,0xd503237f}, {0x51192c,0xa9402a88}, {0x511934,0x9110e129},
                                               {0x51195c,0xa9402a68}, {0x511964,0x91114129} };
  for(unsigned i=0;i<sizeof sig/sizeof sig[0];i++){
    u64 a=mod->base+sig[i].off;
    if(a<g_code_lo || a>=g_code_hi || gr32(a)!=sig[i].w){ LOG("Orbitals: accept on the bottom button: EKeys initializer not found (%x)\n",sig[i].off); return; }
  }
  GuestFn* e=&g_disp[(pc-g_code_lo)/4];
  if(!*e){ LOG("Orbitals: accept on the bottom button: EKeys initializer has no entry\n"); return; }
  g_main_base=mod->base; ekeys_init_orig=*e; *e=ekeys_init;
}
static void ei_install(const SwrModInfo* mod){
  accept_resolve();
  if(!g_layout) return;
  g_icon_want= g_layout_auto? (g_pad_present[0]? g_pad_kind[0] : g_pad_kind[1]) : g_layout==1? 2 : 1; g_icon_base=mod->base;
  icon_install(mod);
  icon_prompt_install(mod);
  if(!g_accept_bottom) return;
  if(!g_layout_overlay_mounted){
    LOG("Orbitals: accept-on-bottom layout requires the RomFS configuration overlay; keeping the original buttons\n");
    return;
  }
  ekeys_install(mod);
  u64 vtable=mod->base+EI_PLATFORM_DATA_VTABLE;
  if(!guest_span_readable(vtable,16,8) || gr64(vtable)!=EI_COMPLETE_DTOR || gr64(vtable+8)!=EI_DELETING_DTOR){
    LOG("Orbitals: accept on the bottom button: input platform data vtable not found\n");
    return;
  }
  g_ei_vtable=vtable;
  ei_wrap_vtable(g_ei_vtable,mod->base,mod->size,g_code_lo,g_code_hi,g_disp);
  LOG("Orbitals: button layout: %d virtual functions of the input platform data watched (vtable %llx: %llx %llx, code %llx-%llx)\n",g_neiw,
      (unsigned long long)g_ei_vtable,(unsigned long long)gr64(g_ei_vtable),(unsigned long long)gr64(g_ei_vtable+8),(unsigned long long)g_code_lo,(unsigned long long)g_code_hi);
}

/* Orbitals game update 1.0.5. */
static const u8 orbitals_build[16] = {0xd6,0xef,0xcc,0x0a,0x51,0xc1,0xc7,0x92,0xe1,0xa8,0x3d,0x98,0x60,0x77,0xce,0x97};

void orbitals_buttons_ini(const char* k, const char* v){
  if(!strcmp(k,"button_layout")){ g_layout_auto=!strcmp(v,"auto"); g_layout= g_layout_auto? 1 : !strcmp(v,"xbox")? 1 : !strcmp(v,"playstation")? 2 : 0; }
  else if(!strcmp(k,"button_accept_bottom")){ g_accept_auto=!strcmp(v,"auto"); g_accept_bottom=atoi(v)==1; }
}
void orbitals_layout_overlay_mounted(int mounted){ g_layout_overlay_mounted=mounted; }

static int pad_kind(const char* name, unsigned vendor){
  if(vendor==0x054c) return 1;   /* Sony */
  if(vendor==0x057e) return 0;   /* Nintendo */
  if(name){
    static const char* const sony[]={"PS3","PS4","PS5","DualShock","DualSense","PlayStation","Sony"};
    static const char* const nin[]={"Nintendo","Joy-Con","Pro Controller","Switch"};
    for(unsigned i=0;i<sizeof sony/sizeof *sony;i++) if(strstr(name,sony[i])) return 1;
    for(unsigned i=0;i<sizeof nin/sizeof *nin;i++) if(strstr(name,nin[i])) return 0;
  }
  return 2;
}
/* button_accept_bottom=auto is decided at start, before the game reads its first controller (the UI contexts and the accept key are
   built once): the first gamepad the system lists decides, by its USB vendor like pad_kind. -1 when there is none. */
#ifdef _WIN32
static int probe_first_pad(void){
  UINT n=0; if(GetRawInputDeviceList(NULL,&n,sizeof(RAWINPUTDEVICELIST))!=0 || !n) return -1;
  RAWINPUTDEVICELIST* l=(RAWINPUTDEVICELIST*)malloc(n*sizeof *l); if(!l) return -1;
  int kind=-1;
  if(GetRawInputDeviceList(l,&n,sizeof *l)!=(UINT)-1)
    for(UINT i=0;i<n && kind<0;i++){
      if(l[i].dwType!=RIM_TYPEHID) continue;
      RID_DEVICE_INFO info; info.cbSize=sizeof info; UINT sz=sizeof info;
      if(GetRawInputDeviceInfoA(l[i].hDevice,RIDI_DEVICEINFO,&info,&sz)==(UINT)-1) continue;
      if(info.hid.usUsagePage!=1 || (info.hid.usUsage!=4 && info.hid.usUsage!=5)) continue;
      kind=pad_kind(NULL,info.hid.dwVendorId);
    }
  free(l); return kind;
}
#else
static int probe_first_pad(void){
  FILE* f=fopen("/proc/bus/input/devices","r"); if(!f) return -1;
  char line[512]; unsigned vendor=0; int kind=-1;
  while(kind<0 && fgets(line,sizeof line,f)){
    if(line[0]=='I' && line[1]==':'){ const char* v=strstr(line,"Vendor="); vendor= v? (unsigned)strtoul(v+7,NULL,16) : 0; }
    else if(line[0]=='H' && strstr(line," js")) kind=pad_kind(NULL,vendor);
  }
  fclose(f); return kind;
}
#endif
static int accept_resolve(void){
  static int done;
  if(!g_accept_auto || done) return g_accept_bottom;
  done=1;
  int k=probe_first_pad();
  g_accept_bottom= g_layout && k>=1;
  LOG("Orbitals: accept on the bottom button (auto): first controller %s -> %s\n",k<0? "none" : k==0? "Nintendo" : k==1? "PlayStation" : "Xbox / other",g_accept_bottom? "on" : "off");
  return g_accept_bottom;
}
void orbitals_buttons_pad(int slot, const char* name, unsigned vendor){
  if(!g_layout_auto || slot<0 || slot>1) return;
  g_pad_present[slot]= name!=NULL;
  g_pad_kind[slot]= name? pad_kind(name,vendor) : 0;
  int want= g_pad_present[0]? g_pad_kind[0] : g_pad_kind[1];   /* player 1's pad decides (a Switch pad: the game's own prompts) */
  if(want!=g_icon_want) LOG("Orbitals: button layout auto: %s prompts (P%d %s)\n",want==1?"PlayStation":want==2?"Xbox":"Nintendo",slot+1,name?name:"disconnected");
  __atomic_store_n(&g_icon_want,want,__ATOMIC_RELAXED);
}

void orbitals_buttons_install(const SwrModInfo* mod){
  if(strcmp(mod->name,"main") || memcmp(mod->build_id,orbitals_build,sizeof orbitals_build)) return;
  ei_install(mod);
}
