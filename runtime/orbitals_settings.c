/* Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
#include "rt.h"
#include "orbitals_buttons.h"

/* Each executable reads its secondary screen percentage from a float returned by AsVariableFloat.
   The instruction address and the slot that holds the float pointer move between builds. */
typedef struct {
  u8 build_id[32];
  u32 load, slot, adrp, ldr;
} OrbitalsSceneLayout;
static const OrbitalsSceneLayout scene_layouts[] = {
  {{0x0f,0x8e,0xf5,0x2c,0xf4,0xee,0xe3,0x76,0x28,0xf3,0x66,0xa5,0x39,0xd5,0xd6,0xad},
    0x2ddc5bc,0x9c48a30,0x90037368,0xf9451908},
  {{0xd6,0xef,0xcc,0x0a,0x51,0xc1,0xc7,0x92,0xe1,0xa8,0x3d,0x98,0x60,0x77,0xce,0x97},
    0x2ddd2c0,0x9c98a50,0xf00375c8,0xf9452908},
};
static u64 scene_slot, scene_target;
static int scene_request;
static int scene_applied;
static u32 scene_original;

#ifdef _WIN32
/* The validated guest build's native base of the Blueprint settings screen. CommonUI calls slot 171
   through the AOT dispatch table when it activates the widget. Filter by the object's primary vtable. */
enum { SETTINGS_VTABLE=0x8890a38, SETTINGS_ACTIVATE_SLOT=171, SETTINGS_ACTIVE=992 };
static u64 settings_guest_vtable;
static GuestFn settings_guest_activate;
void backend_game_settings_show(void);

static void orbitals_widget_activate(CPU* c,u64 pc){
  u64 widget=c->x[0];
  int settings=guest_span_readable(widget,SETTINGS_ACTIVE+1,8) && gr64(widget)==settings_guest_vtable &&
               !(*GP(widget+SETTINGS_ACTIVE)&1);
  settings_guest_activate(c,pc);
  if(settings && guest_span_readable(widget,SETTINGS_ACTIVE+1,8) && gr64(widget)==settings_guest_vtable &&
     (*GP(widget+SETTINGS_ACTIVE)&1)) backend_game_settings_show();
}

/* SWR_MODULE_INTERFACE_BEGIN */
static void orbitals_widget_install(const SwrModInfo* mod){
  u64 vtable=mod->base+SETTINGS_VTABLE;
  u64 slot=vtable+SETTINGS_ACTIVATE_SLOT*sizeof(u64);
  if(slot-mod->base+sizeof(u64)>mod->size || !guest_span_readable(slot,sizeof(u64),8)) return;
  u64 relative=gr64(slot);
  if(relative<mod->text_off || relative-mod->text_off>=mod->text_size || (relative&3)) return;
  u64 pc=mod->base+relative;
  if(pc<g_code_lo || pc>=g_code_hi) return;
  GuestFn* entry=&g_disp[(pc-g_code_lo)/4];
  if(!*entry) return;
  settings_guest_vtable=vtable;
  settings_guest_activate=*entry;
  *entry=orbitals_widget_activate;
  LOG("Orbitals: PC Settings bound to the CommonUI widget activation\n");
}
/* SWR_MODULE_INTERFACE_END */
#endif

/* The docked platform code sets r.SetRes to 1920x1080. Its sink parses that string
   before resizing the viewport, so changing the result also resizes the HUD and composite. */
enum { PARSE_RES=SWR_ORBITALS_PARSE_RES };
static GuestFn parse_res_orig;

static void orbitals_parse_res(CPU* c,u64 pc){
  u64 px=c->x[1], py=c->x[2];
  parse_res_orig(c,pc);
  if(c->pc!=c->x[30] || !(c->x[0]&1) || !guest_span_writable(px,4,4) || !guest_span_writable(py,4,4)) return;
  if(gr32(px)!=1920 || gr32(py)!=1080) return;
  u32 w=(u32)g_opt_display_w, h=(u32)g_opt_display_h;
  memcpy(GP(px),&w,sizeof w);
  memcpy(GP(py),&h,sizeof h);
  static unsigned reported;
  if(!__atomic_exchange_n(&reported,1,__ATOMIC_RELAXED))
    LOG("Orbitals: system resolution 1920x1080 -> %ux%u (display_resolution)\n",w,h);
}

/* SWR_MODULE_INTERFACE_BEGIN */
static void orbitals_parse_res_install(const SwrModInfo* mod){
  if(!g_opt_display_h || !g_opt_docked || PARSE_RES<mod->text_off ||
     PARSE_RES-mod->text_off+8>mod->text_size) return;
  u64 pc=mod->base+PARSE_RES;
  if(pc<g_code_lo || pc>=g_code_hi || !guest_span_readable(pc,8,4)) return;
  if(gr32(pc)!=SWR_ORBITALS_PARSE_RES_INSN1 || gr32(pc+4)!=SWR_ORBITALS_PARSE_RES_INSN2) return;
  GuestFn* entry=&g_disp[(pc-g_code_lo)/4];
  if(!*entry || *entry==orbitals_parse_res || !code_dynamic_call(pc)) return;
  parse_res_orig=*entry;
  *entry=orbitals_parse_res;
  g_display_w=g_opt_display_w; g_display_h=g_opt_display_h;
  LOG("Orbitals: TV resolution %dx%d bound to r.SetRes\n",g_opt_display_w,g_opt_display_h);
}
/* SWR_MODULE_INTERFACE_END */

static u64 orbitals_scene_slot(const SwrModInfo* mod, const OrbitalsSceneLayout* layout){
  if(layout->load<mod->text_off || layout->load-mod->text_off+12>mod->text_size ||
     layout->slot+8>mod->size) return 0;
  u64 load=mod->base+layout->load, slot=mod->base+layout->slot;
  if(!guest_span_readable(load,12,4) || !guest_span_readable(slot,8,8)) return 0;
  if(gr32(load)!=layout->adrp || gr32(load+4)!=layout->ldr || gr32(load+8)!=0xbd400100) return 0;
  return slot;
}

void orbitals_scene_init(void){
  int base_build=0;
  for(u32 i=0;i<g_mod->nmods;i++){
    const SwrModInfo* mod=&g_mod->mods[i];
    if(strcmp(mod->name,"main")) continue;
    const OrbitalsSceneLayout* base=&scene_layouts[0];
    base_build=!memcmp(mod->build_id,base->build_id,sizeof base->build_id);
    if(base_build){
#ifdef _WIN32
      orbitals_widget_install(mod);
#endif
      orbitals_parse_res_install(mod);
      if(g_opt_docked && g_opt_display_h && !parse_res_orig)
        WARN("Orbitals: the requested TV resolution could not be bound to this module. Rebuild code if it came from an older kit.\n");
      { extern void orbitals_input_install(const SwrModInfo*); orbitals_input_install(mod); }
    }
    for(unsigned j=0;j<sizeof scene_layouts/sizeof scene_layouts[0];j++){
      const OrbitalsSceneLayout* layout=&scene_layouts[j];
      if(memcmp(mod->build_id,layout->build_id,sizeof layout->build_id)) continue;
      scene_slot=orbitals_scene_slot(mod,layout);
      if(scene_slot) LOG("Orbitals: internal 3D resolution control available\n");
      break;
    }
    break;
  }
  if(g_opt_docked && g_opt_display_h && !base_build)
    WARN("Orbitals: native TV resolution changes are unavailable for this game build. The game uses its original TV resolution.\n");
}

int orbitals_scene_available(void){ return scene_slot!=0; }
int orbitals_scene_requested(void){ return __atomic_load_n(&scene_request,__ATOMIC_RELAXED); }

void orbitals_scene_request(int height){
  if(height==0 || height==540 || height==720 || height==900 || height==1080)
    __atomic_store_n(&scene_request,height,__ATOMIC_RELAXED);
}

void orbitals_scene_poll(void){
  int height=orbitals_scene_requested();
  if(!scene_slot || !g_frames) return;
  u64 value=__atomic_load_n((const u64*)GP(scene_slot),__ATOMIC_ACQUIRE);
  if(!guest_span_writable(value,sizeof(u32),sizeof(u32))) return;
  u32* bits=(u32*)GP(value);
  if(value!=scene_target){
    // Unreal can replace the live variable when it reinitializes its viewport.
    // Keep this variable's default separate from the previous object's value.
    scene_target=value;
    scene_applied=0;
  }
  if(height==scene_applied) return;
  if(!scene_applied) scene_original=__atomic_load_n(bits,__ATOMIC_RELAXED);
  u32 next=scene_original;
  if(height){
    float percent=height==540? 50.0f : height==720? 66.6667f : height==900? 83.3333f : 100.0f;
    memcpy(&next,&percent,sizeof next);
  }
  __atomic_store_n(bits,next,__ATOMIC_RELEASE);
  scene_applied=height;
  if(height) LOG("Orbitals: internal 3D resolution set to %dp\n",height);
  else LOG("Orbitals: restored the starting 3D resolution\n");
}
