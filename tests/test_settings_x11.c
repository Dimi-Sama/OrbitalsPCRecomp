/* Run with gcc -Iruntime tests/test_settings_x11.c -lX11 and xvfb-run -a ./a.out. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>

typedef uint64_t u64;
typedef struct { u64 buttons; int lx,ly,rx,ry; } PadState;
static Display* dpy;
static Window win;
static int g_ww=960,g_wh=540,g_fullscreen,g_want_fs,mouse_focused=1,volume=50;
int g_gpu_nvn=1;
static u64 keys_held;
static char g_exedir[1024];
static void nvn_vsync_set(int enabled){ (void)enabled; }
static void nvn_fps_counter_set(int enabled,int corner){ (void)enabled; (void)corner; }
static int orbitals_scene_available(void){ return 1; }
static int orbitals_scene_requested(void){ return 0; }
static void orbitals_scene_request(int height){ (void)height; }
static int swr_audio_volume(void){ return volume; }
static void swr_audio_volume_set(int value){ volume=value; }
static void set_fullscreen(int fullscreen){ g_fullscreen=fullscreen; }
static void mouse_capture_update(void){}
static int key_once(KeySym symbol,int down){ (void)symbol; return down; }
static u64 plat_ns(void){ return 1000000000ull; }
#define LOG(...) ((void)0)
#define WARN(...) ((void)0)

#include "settings_x11.inc"

int main(void){
  char temp[]="/tmp/orbitals-pc-settings-XXXXXX";
  assert(mkdtemp(temp));
  snprintf(g_exedir,sizeof g_exedir,"%s/",temp);
  dpy=XOpenDisplay(NULL);
  assert(dpy);
  win=XCreateSimpleWindow(dpy,DefaultRootWindow(dpy),0,0,g_ww,g_wh,0,0,0);
  XMapWindow(dpy,win);
  XSync(dpy,False);
  pc_load(&g_ww,&g_wh);

  const u64 chord=(1ull<<6)|(1ull<<7)|(1ull<<10);
  PadState pads[2]={{chord}};
  pc_controller(pads);
  assert(pc_window && pads[0].buttons==0);
  XSync(dpy,False);

  pc_row=PC_SIZE;
  pc_change(1);
  assert(pc_display.deadline && pc_saved[PC_SIZE]<0);
  pc_key(XK_Escape);
  XWindowAttributes attrs;
  assert(XGetWindowAttributes(dpy,win,&attrs));
  assert(attrs.width==960 && attrs.height==540 && !pc_display.deadline);
  assert(access(pc_path,F_OK)!=0);

  pc_change(1);
  pc_key(XK_Return);
  assert(pc_saved[PC_SIZE]==720);
  pc_row=PC_VOLUME;
  pc_change(1);
  assert(volume==55 && pc_saved[PC_VOLUME]==55);

  pads[0].buttons=1;
  pc_controller(pads);
  assert(!pc_window && pads[0].buttons==0);
  pads[0].buttons=1;
  pc_controller(pads);
  assert(pads[0].buttons==0);
  pc_controller(pads);
  pads[0].buttons=1;
  pc_controller(pads);
  assert(pads[0].buttons==1);
  XSync(dpy,False);

  FILE* f=fopen(pc_path,"r");
  assert(f);
  char saved[128]={0};
  assert(fread(saved,1,sizeof saved-1,f)>0);
  fclose(f);
  assert(strstr(saved,"window_height=720\n") && strstr(saved,"volume=55\n"));
  unlink(pc_path);
  rmdir(temp);
  XDestroyWindow(dpy,win);
  XCloseDisplay(dpy);
  puts("X11 PC settings input, rollback and persistence: ok");
  return 0;
}
