/* Orbitals PC Recomp. GNU AGPL v3.0 with the additional terms of NOTICE.txt. */
/* Included by backend_x11.c. The window, saved settings and input drain belong to video_poll. */
enum PcRow { PC_DISPLAY, PC_SIZE, PC_TV, PC_VSYNC, PC_SCENE, PC_FOV, PC_COUNTER, PC_CORNER, PC_VOLUME, PC_ROWS };
static const char *const pc_keys[] = {"borderless","window_height","tv_resolution","vsync","scene_height","fov","fps_counter","fps_counter_corner","volume"};
static const char *const pc_labels[] = {"Window mode","Window resolution","TV resolution","VSync","3D resolution","Field of view","FPS counter","Counter position","Master volume"};
static const char *const pc_corners[] = {"Top left","Top right","Bottom left","Bottom right"};
static const int pc_sizes[] = {540,720,900,1080};
static int pc_saved[PC_ROWS] = {-1,-1,-1,-1,-1,-1,-1,-1,-1};
static char pc_path[sizeof g_exedir+32];
static Window pc_window;
static Cursor pc_cursor;
static GC pc_gc;
static int pc_width, pc_height, pc_row, pc_vsync, pc_fps_counter, pc_corner;
static int pc_choice=-1;
static struct { u64 deadline; int fullscreen,width,height,row,value; } pc_display;

extern int g_gpu_nvn;
void orbitals_camera_fov(int pct);
int orbitals_camera_fov_get(void);
int orbitals_camera_available(void);
int orbitals_camera_fov_from_ini(void);
int orbitals_display_available(void);
void orbitals_display_request(int w,int h);
static const int pc_tv_sizes[][2]={
  {1920,1080},{2560,1440},{2880,1620},{3200,1800},{3840,2160},
  {2560,1080},{3440,1440},{3840,1080},{5120,1440}
};

static int pc_valid(enum PcRow row, int value){
  switch(row){
  case PC_DISPLAY: case PC_VSYNC: case PC_COUNTER: return value==0 || value==1;
  case PC_SIZE: case PC_SCENE:
    if(row==PC_SCENE && value==0) return 1;
    for(unsigned i=0;i<sizeof pc_sizes/sizeof *pc_sizes;i++) if(pc_sizes[i]==value) return 1;
    return 0;
  case PC_CORNER: return value>=0 && value<4;
  case PC_FOV: return value>=70 && value<=150;
  case PC_VOLUME: return value>=0 && value<=100;
  default: return 0;
  }
}

static void pc_load(int *width,int *height){
  const char *present=getenv("NXRT_VK_PRESENT"), *counter=getenv("SWR_FPS_COUNTER"), *corner=getenv("SWR_FPS_COUNTER_CORNER");
  pc_vsync=!present || strcmp(present,"immediate");
  pc_fps_counter=counter && !strcmp(counter,"1");
  pc_corner=corner && corner[0]>='0' && corner[0]<='3' && !corner[1]?corner[0]-'0':0;
  snprintf(pc_path,sizeof pc_path,"%sorbitals-pc-settings.ini",g_exedir);
  FILE* f=fopen(pc_path,"r");
  if(f){
    char line[96], key[32], extra;
    int value;
    while(fgets(line,sizeof line,f)){
      if(sscanf(line," %31[a-z_] = %d %c",key,&value,&extra)!=2) continue;
      for(int i=0;i<PC_ROWS;i++) if(!strcmp(key,pc_keys[i]) && pc_valid(i,value)) pc_saved[i]=value;
    }
    fclose(f);
  }
  if(pc_saved[PC_DISPLAY]>=0) g_want_fs=pc_saved[PC_DISPLAY];
  if(pc_saved[PC_SIZE]>=0){ *height=pc_saved[PC_SIZE]; *width=*height*16/9; }
  if(pc_saved[PC_VSYNC]>=0){ pc_vsync=pc_saved[PC_VSYNC]; nvn_vsync_set(pc_vsync); }
  if(pc_saved[PC_SCENE]>=0) orbitals_scene_request(pc_saved[PC_SCENE]);
  if(pc_saved[PC_FOV]>=0 && !orbitals_camera_fov_from_ini()) orbitals_camera_fov(pc_saved[PC_FOV]);
  if(pc_saved[PC_COUNTER]>=0) pc_fps_counter=pc_saved[PC_COUNTER];
  if(pc_saved[PC_CORNER]>=0) pc_corner=pc_saved[PC_CORNER];
  if(pc_saved[PC_VOLUME]>=0){
    char volume[8];
    snprintf(volume,sizeof volume,"%d",pc_saved[PC_VOLUME]);
    setenv("SWR_AUDIO_VOLUME",volume,1);
    swr_audio_volume_set(pc_saved[PC_VOLUME]);
  }
  nvn_fps_counter_set(pc_fps_counter,pc_corner);
}

static void pc_save(enum PcRow row,int value){
  pc_saved[row]=value;
  char tmp[sizeof pc_path+16];
  snprintf(tmp,sizeof tmp,"%s.XXXXXX",pc_path);
  int fd=mkstemp(tmp), success=0;
  if(fd>=0){
    FILE* f=fdopen(fd,"w");
    if(f){
      int ok=fputs("[Settings]\n",f)!=EOF;
      for(int i=0;i<PC_ROWS;i++){
        if(pc_saved[i]>=0 && fprintf(f,"%s=%d\n",pc_keys[i],pc_saved[i])<0) ok=0;
      }
      if(fclose(f)==0 && ok && rename(tmp,pc_path)==0) success=1;
    }else close(fd);
    if(!success) unlink(tmp);
  }
  if(success) LOG("settings panel: saved %s=%d\n",pc_keys[row],value);
  else WARN("settings panel: could not save %s\n",pc_keys[row]);
}

static void pc_position(void){
  if(!pc_window) return;
  pc_width=g_ww>456?g_ww-32:g_ww;
  pc_height=g_wh>354?g_wh-24:g_wh;
  if(pc_width>640) pc_width=640;
  if(pc_height>446) pc_height=446;
  XMoveResizeWindow(dpy,pc_window,(g_ww-pc_width)/2,(g_wh-pc_height)/2,pc_width,pc_height);
}

static int pc_row_y(int row){ return (row+1)*pc_height/(PC_ROWS+3); }
static int pc_enabled(int row){
  if(row==PC_SIZE) return !g_fullscreen;
  if(row==PC_VSYNC || row==PC_COUNTER) return g_gpu_nvn;
  if(row==PC_SCENE) return orbitals_scene_available();
  if(row==PC_TV) return orbitals_display_available();
  if(row==PC_FOV) return orbitals_camera_available();
  if(row==PC_CORNER) return g_gpu_nvn && pc_fps_counter;
  if(row==PC_VOLUME){ const char* mute=getenv("SWR_AUDIO_MUTE"); return !mute || *mute!='1'; }
  return 1;
}

static int pc_choice_count(int row){
  if(row==PC_TV) return sizeof pc_tv_sizes/sizeof *pc_tv_sizes;
  if(row==PC_SIZE || row==PC_SCENE) return sizeof pc_sizes/sizeof *pc_sizes+(row==PC_SCENE);
  if(row==PC_CORNER) return sizeof pc_corners/sizeof *pc_corners;
  return 0;
}
static int pc_current_choice(int row){
  if(row==PC_CORNER) return pc_corner;
  if(row==PC_TV){
    int w=g_display_w?g_display_w:1920, h=g_display_h?g_display_h:1080;
    for(int i=0;i<pc_choice_count(row);i++) if(pc_tv_sizes[i][0]==w && pc_tv_sizes[i][1]==h) return i;
    return -1;
  }
  int h=row==PC_SCENE?orbitals_scene_requested():g_wh;
  if(row==PC_SCENE && !h) return 0;
  for(unsigned i=0;i<sizeof pc_sizes/sizeof *pc_sizes;i++)
    if(pc_sizes[i]==h && (row==PC_SCENE || g_ww==h*16/9)) return i+(row==PC_SCENE);
  return -1;
}
static void pc_choice_label(int row,int index,char* text,size_t size){
  if(row==PC_TV){
    int w=pc_tv_sizes[index][0], h=pc_tv_sizes[index][1];
    const char* aspect=w*9==h*16?"16:9":w>=3*h?"32:9":"21:9";
    snprintf(text,size,"%d x %d   %s",w,h,aspect);
  }else if(row==PC_CORNER) snprintf(text,size,"%s",pc_corners[index]);
  else if(row==PC_SCENE && !index) snprintf(text,size,"Launch setting");
  else{
    int h=pc_sizes[index-(row==PC_SCENE)];
    snprintf(text,size,"%d x %d",h*16/9,h);
  }
}
static void pc_value(int row,char* value,size_t size){
  switch(row){
  case PC_DISPLAY: snprintf(value,size,"%s",g_fullscreen?"Borderless":"Windowed"); break;
  case PC_SIZE: snprintf(value,size,"%d x %d",g_ww,g_wh); break;
  case PC_TV:
    if(!orbitals_display_available()) snprintf(value,size,"Unavailable for this build");
    else snprintf(value,size,"%d x %d (this session)",g_display_w? g_display_w : 1920,g_display_h? g_display_h : 1080);
    break;
  case PC_VSYNC: snprintf(value,size,"%s",!g_gpu_nvn?"Unavailable":pc_vsync?"On":"Off"); break;
  case PC_SCENE: {
    int h=orbitals_scene_requested();
    if(!orbitals_scene_available()) snprintf(value,size,"Unavailable for this build");
    else if(!h) snprintf(value,size,"Launch setting");
    else snprintf(value,size,"%d x %d",h*16/9,h);
    break;
  }
  case PC_FOV:
    if(!orbitals_camera_available()) snprintf(value,size,"Unavailable for this build");
    else snprintf(value,size,"%d%%",orbitals_camera_fov_get());
    break;
  case PC_COUNTER: snprintf(value,size,"%s",pc_fps_counter?"On":"Off"); break;
  case PC_CORNER: snprintf(value,size,"%s",pc_corners[pc_corner]); break;
  case PC_VOLUME: snprintf(value,size,"%d%%",swr_audio_volume()); break;
  }
}
static int pc_confirm_button(int x,int y){
  int top=pc_height/2+12;
  if(y<top || y>=top+60) return -1;
  if(x>=16 && x<pc_width/2-6) return 1;
  if(x>=pc_width/2+6 && x<pc_width-16) return 0;
  return -1;
}
static void pc_paint_confirmation(void){
  if(pc_width<52 || pc_height<160) return;
  XSetForeground(dpy,pc_gc,0x263645);
  XFillRectangle(dpy,pc_window,pc_gc,8,pc_height/2-77,pc_width-16,164);
  XSetForeground(dpy,pc_gc,0xeff4f6);
  static const char title[]="Keep these display changes?";
  XDrawString(dpy,pc_window,pc_gc,18,pc_height/2-52,title,sizeof title-1);
  char value[64], message[128];
  if(pc_display.row==PC_SIZE) snprintf(value,sizeof value,"%d x %d",pc_display.value*16/9,pc_display.value);
  else pc_value(pc_display.row,value,sizeof value);
  snprintf(message,sizeof message,"%s: %s",pc_labels[pc_display.row],value);
  XDrawString(dpy,pc_window,pc_gc,18,pc_height/2-30,message,(int)strlen(message));
  u64 now=plat_ns(), seconds=pc_display.deadline>now?(pc_display.deadline-now+999999999)/1000000000:0;
  snprintf(message,sizeof message,"Reverting automatically in %llu s.",(unsigned long long)seconds);
  XSetForeground(dpy,pc_gc,0xffd18c);
  XDrawString(dpy,pc_window,pc_gc,18,pc_height/2-9,message,(int)strlen(message));
  int top=pc_height/2+12, right=pc_width/2+6, width=pc_width/2-22;
  XSetForeground(dpy,pc_gc,0x8be4c1);
  XFillRectangle(dpy,pc_window,pc_gc,16,top,width,60);
  XSetForeground(dpy,pc_gc,0x121a26);
  XDrawString(dpy,pc_window,pc_gc,26,top+22,"Keep",4);
  XDrawString(dpy,pc_window,pc_gc,26,top+43,"Enter / South",13);
  XSetForeground(dpy,pc_gc,0x44576b);
  XFillRectangle(dpy,pc_window,pc_gc,right,top,width,60);
  XSetForeground(dpy,pc_gc,0xeff4f6);
  XDrawString(dpy,pc_window,pc_gc,right+10,top+22,"Revert",6);
  XDrawString(dpy,pc_window,pc_gc,right+10,top+43,"Esc / East",10);
}
static void pc_paint_choices(void){
  int current=pc_current_choice(pc_row);
  XSetForeground(dpy,pc_gc,0x8be4c1);
  XDrawString(dpy,pc_window,pc_gc,14,pc_row_y(0)-5,pc_labels[pc_row],(int)strlen(pc_labels[pc_row]));
  for(int i=0;i<pc_choice_count(pc_row);i++){
    int y=pc_row_y(i), height=pc_row_y(i+1)-y, middle=y+height/2+4;
    XSetForeground(dpy,pc_gc,i==pc_choice?0x293b44:0x1d2834);
    XFillRectangle(dpy,pc_window,pc_gc,10,y,pc_width>20?pc_width-20:0,height>1?height-1:0);
    XSetForeground(dpy,pc_gc,i==pc_choice?0x8be4c1:0xeff4f6);
    char label[64];
    pc_choice_label(pc_row,i,label,sizeof label);
    XDrawString(dpy,pc_window,pc_gc,18,middle,label,(int)strlen(label));
    if(i==current) XDrawString(dpy,pc_window,pc_gc,pc_width-66,middle,"Current",7);
  }
  XSetForeground(dpy,pc_gc,0xa8b9c2);
  static const char keys[]="Enter / South to select   Esc / East to go back";
  XDrawString(dpy,pc_window,pc_gc,14,pc_row_y(PC_ROWS+1)+14,keys,sizeof keys-1);
}
static void pc_paint(void){
  if(!pc_window) return;
  XSetForeground(dpy,pc_gc,0x121a26);
  XFillRectangle(dpy,pc_window,pc_gc,0,0,pc_width,pc_height);
  if(pc_display.deadline){ pc_paint_confirmation(); XFlush(dpy); return; }
  if(pc_choice>=0){ pc_paint_choices(); XFlush(dpy); return; }
  XSetForeground(dpy,pc_gc,0x8be4c1);
  XDrawString(dpy,pc_window,pc_gc,14,pc_row_y(0)-5,"PC settings",11);
  for(int i=0;i<PC_ROWS;i++){
    int height=pc_row_y(i+1)-pc_row_y(i), y=pc_row_y(i), middle=y+height/2+4;
    XSetForeground(dpy,pc_gc,i==pc_row?0x293b44:0x1d2834);
    XFillRectangle(dpy,pc_window,pc_gc,10,y,pc_width>20?pc_width-20:0,height>1?height-1:0);
    XSetForeground(dpy,pc_gc,0xeff4f6);
    XDrawString(dpy,pc_window,pc_gc,18,middle,pc_labels[i],(int)strlen(pc_labels[i]));
    char value[64];
    pc_value(i,value,sizeof value);
    XSetForeground(dpy,pc_gc,pc_enabled(i)?0x8be4c1:0xa8b9c2);
    XDrawString(dpy,pc_window,pc_gc,pc_width/2,middle,value,(int)strlen(value));
    if(pc_enabled(i)){
      if(pc_choice_count(i)) XDrawString(dpy,pc_window,pc_gc,pc_width-54,middle,"List >",6);
      else{
        XDrawString(dpy,pc_window,pc_gc,pc_width-50,middle,"<",1);
        XDrawString(dpy,pc_window,pc_gc,pc_width-24,middle,">",1);
      }
    }
  }
  XSetForeground(dpy,pc_gc,0xa8b9c2);
  static const char keys[]="Enter / South opens a list   Esc / East closes settings";
  static const char restart[]="TV resolution changes last for this session.";
  XDrawString(dpy,pc_window,pc_gc,14,pc_row_y(PC_ROWS)+14,keys,sizeof keys-1);
  XDrawString(dpy,pc_window,pc_gc,14,pc_row_y(PC_ROWS+1)+14,restart,sizeof restart-1);
  XFlush(dpy);
}

static void pc_display_finish(int keep){
  if(!pc_display.deadline) return;
  pc_display.deadline=0;
  if(pc_display.row==PC_TV){
    if(!keep) orbitals_display_request(pc_display.width,pc_display.height);
  }else if(keep) pc_save(pc_display.row,pc_display.value);
  else{
    if(g_fullscreen!=pc_display.fullscreen) set_fullscreen(pc_display.fullscreen);
    if(!g_fullscreen) XResizeWindow(dpy,win,pc_display.width,pc_display.height);
  }
  pc_paint();
}
static void pc_tick(void){
  if(!pc_display.deadline) return;
  u64 now=plat_ns();
  if(now>=pc_display.deadline){ pc_display_finish(0); return; }
  static u64 next_repaint;
  if(now>=next_repaint){ pc_paint(); next_repaint=now+250000000ull; }
}

static void pc_preview_display(int value,int width,int height){
  pc_display.fullscreen=g_fullscreen;
  pc_display.width=g_ww;
  pc_display.height=g_wh;
  pc_display.row=pc_row;
  pc_display.value=value;
  pc_display.deadline=plat_ns()+15000000000ull;
  if(pc_row==PC_DISPLAY) set_fullscreen(value);
  else if(pc_row==PC_SIZE) XResizeWindow(dpy,win,width,height);
  else{
    pc_display.width=g_display_w?g_display_w:1920;
    pc_display.height=g_display_h?g_display_h:1080;
    orbitals_display_request(width,height);
  }
}
static void pc_apply_choice(int index){
  pc_choice=-1;
  if(pc_enabled(pc_row) && index!=pc_current_choice(pc_row)){
    switch(pc_row){
    case PC_SIZE: {
      int height=pc_sizes[index];
      pc_preview_display(height,height*16/9,height);
      break;
    }
    case PC_TV: pc_preview_display(0,pc_tv_sizes[index][0],pc_tv_sizes[index][1]); break;
    case PC_SCENE: {
      int height=index?pc_sizes[index-1]:0;
      orbitals_scene_request(height);
      pc_save(PC_SCENE,height);
      break;
    }
    case PC_CORNER:
      pc_corner=index;
      nvn_fps_counter_set(pc_fps_counter,pc_corner);
      pc_save(PC_CORNER,pc_corner);
      break;
    }
  }
  pc_paint();
}
static void pc_open_choices(void){
  int index=pc_current_choice(pc_row);
  pc_choice=index<0?0:index;
  pc_paint();
}
static void pc_change(int direction){
  if(pc_display.deadline || !pc_enabled(pc_row)) return;
  int count=pc_choice_count(pc_row);
  if(count){
    int current=pc_current_choice(pc_row);
    pc_apply_choice(current<0?(direction>0?0:count-1):(current+direction+count)%count);
    return;
  }
  if(pc_row==PC_DISPLAY){ pc_preview_display(!g_fullscreen,0,0); pc_paint(); return; }
  int value=0;
  switch(pc_row){
  case PC_VSYNC: value=pc_vsync=!pc_vsync; nvn_vsync_set(value); break;
  case PC_FOV: orbitals_camera_fov(orbitals_camera_fov_get()+5*direction); value=orbitals_camera_fov_get(); break;
  case PC_COUNTER: value=pc_fps_counter=!pc_fps_counter; nvn_fps_counter_set(value,pc_corner); break;
  case PC_VOLUME:
    value=swr_audio_volume()+5*direction;
    value=value<0?0:value>100?100:value;
    swr_audio_volume_set(value);
    break;
  }
  pc_save(pc_row,value);
  pc_paint();
}

static void pc_toggle(void){
  if(pc_window){
    pc_display_finish(0);
    XFreeGC(dpy,pc_gc);
    if(pc_cursor) XFreeCursor(dpy,pc_cursor);
    XDestroyWindow(dpy,pc_window);
    pc_window=0;
    XSetInputFocus(dpy,win,RevertToParent,CurrentTime);
    XFlush(dpy);
    return;
  }
  pc_window=XCreateSimpleWindow(dpy,win,0,0,1,1,1,0x8be4c1,0x121a26);
  if(!pc_window) return;
  pc_gc=XCreateGC(dpy,pc_window,0,NULL);
  if(!pc_gc){ XDestroyWindow(dpy,pc_window); pc_window=0; return; }
  pc_cursor=XCreateFontCursor(dpy,XC_left_ptr);
  if(pc_cursor) XDefineCursor(dpy,pc_window,pc_cursor);
  XSelectInput(dpy,pc_window,ExposureMask|KeyPressMask|KeyReleaseMask|ButtonReleaseMask);
  pc_row=0;
  pc_choice=-1;
  keys_held=0;
  mouse_capture_update();
  pc_position();
  XMapRaised(dpy,pc_window);
  XSetInputFocus(dpy,pc_window,RevertToParent,CurrentTime);
  XFlush(dpy);
  LOG("settings panel: opened\n");
}
static void pc_key(KeySym key){
  if(pc_display.deadline){
    if(key==XK_Return || key==XK_KP_Enter) pc_display_finish(1);
    else if(key==XK_Escape || key==XK_F10) pc_display_finish(0);
    return;
  }
  if(pc_choice>=0){
    if(key==XK_F10){ pc_toggle(); return; }
    if(key==XK_Return || key==XK_KP_Enter){ pc_apply_choice(pc_choice); return; }
    int count=pc_choice_count(pc_row);
    if(key==XK_Escape) pc_choice=-1;
    else if(key==XK_Up || key==XK_Left) pc_choice=(pc_choice+count-1)%count;
    else if(key==XK_Down || key==XK_Right) pc_choice=(pc_choice+1)%count;
    else if(key==XK_Home) pc_choice=0;
    else if(key==XK_End) pc_choice=count-1;
    pc_paint();
    return;
  }
  if(key==XK_Escape || key==XK_F10){ pc_toggle(); return; }
  if(key==XK_Left) pc_change(-1);
  else if(key==XK_Right) pc_change(1);
  else if(key==XK_Return || key==XK_KP_Enter){
    if(pc_enabled(pc_row) && pc_choice_count(pc_row)) pc_open_choices();
    else pc_change(1);
  }
  else if(key==XK_Up || key==XK_Down){
    pc_row=(pc_row+PC_ROWS+(key==XK_Up?-1:1))%PC_ROWS;
    pc_paint();
  }
}
static void pc_event(XEvent* event){
  if(event->type==Expose && !event->xexpose.count) pc_paint();
  else if(event->type==KeyPress || event->type==KeyRelease){
    KeySym key=XLookupKeysym(&event->xkey,0);
    if(key_once(key,event->type==KeyPress)) pc_key(key);
  }else if(event->type==ButtonRelease && event->xbutton.button==Button1){
    int x=event->xbutton.x, y=event->xbutton.y;
    if(pc_display.deadline){
      int choice=pc_confirm_button(x,y);
      if(choice>=0) pc_display_finish(choice);
      return;
    }
    if(pc_choice>=0){
      if(x>=10 && x<pc_width-10){
        for(int i=0;i<pc_choice_count(pc_row);i++){
          if(y>=pc_row_y(i) && y<pc_row_y(i+1)){ pc_apply_choice(i); break; }
        }
      }
      return;
    }
    for(int row=0;row<PC_ROWS;row++){
      if(y<pc_row_y(row) || y>=pc_row_y(row+1)) continue;
      pc_row=row;
      if(pc_enabled(row) && pc_choice_count(row)) pc_open_choices();
      else if(x>=pc_width-66) pc_change(x<pc_width-33?-1:1);
      else pc_paint();
      break;
    }
  }
}
static void pc_controller(PadState pads[2]){
  enum { EAST=1<<0, SOUTH=1<<1, L=1<<6, R=1<<7, PLUS=1<<10, LEFT=1<<12, UP=1<<13, RIGHT=1<<14, DOWN=1<<15 };
  const unsigned chord=L|R|PLUS;
  static unsigned held[2];
  static int drain;
  int consume=pc_window!=0;
  for(int i=0;i<2;i++){
    unsigned buttons=pads[i].buttons&0xffff, previous=held[i];
    if(pads[i].lx<-16000) buttons|=LEFT;
    if(pads[i].lx>16000) buttons|=RIGHT;
    if(pads[i].ly<-16000) buttons|=DOWN;
    if(pads[i].ly>16000) buttons|=UP;
    held[i]=buttons;
    if(!pc_window && !consume && mouse_focused && (buttons&chord)==chord && (previous&chord)!=chord){
      pc_toggle();
      consume=pc_window!=0;
    }else if(pc_window){
      unsigned rising=buttons&~previous;
      if(rising&EAST) pc_key(XK_Escape);
      else if(rising&SOUTH) pc_key(XK_Return);
      else if(rising&LEFT) pc_key(XK_Left);
      else if(rising&RIGHT) pc_key(XK_Right);
      else if(rising&UP) pc_key(XK_Up);
      else if(rising&DOWN) pc_key(XK_Down);
    }
  }
  if(consume || pc_window) drain=1;
  else if(!(held[0]|held[1])) drain=0;
  if(drain) memset(pads,0,2*sizeof *pads);
}
