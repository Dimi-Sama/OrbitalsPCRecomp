"""handheld_resolution (Orbitals.ini): run the real option, start-up and movie code of runtime/orbitals_settings.c."""
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = r'''
#include <assert.h>
#include "runtime/orbitals_settings.c"
u8* g_mem; GuestFn* g_disp; u64 g_code_lo, g_code_hi;
int g_opt_docked, g_opt_display_w, g_opt_display_h, g_display_w, g_display_h, g_frames;
static const SwrModule module; const SwrModule* g_mod=&module;
GuestFn swr_interp_entry;
int code_dynamic_call(u64 pc){ return 0; }
int guest_span_readable(u64 a,u64 n,u64 align){ return 0; }
int guest_span_writable(u64 a,u64 n,u64 align){ return 0; }
void logf_(int level,const char* fmt,...){}
static int movie, changes;
int swr_movie_playing(void){ return movie; }
void svc_display_changed(void){ changes++; }
uint64_t nxrt_nvn_presents(void){ return 0; }
u64 hle_symbol(const char* name){ return 0; }
void orbitals_input_install(const SwrModInfo* mod){}
#ifdef _WIN32
void backend_game_settings_show(void){}
#endif
static void sink(CPU* c,u64 pc){}

static void start(int docked,int tv_w,int tv_h,const char* handheld){
  g_opt_docked=docked; g_opt_display_w=tv_w; g_opt_display_h=tv_h;
  orbitals_handheld_ini(handheld); orbitals_scene_init();
}
int main(void){
  /* the default, and values that are not offered: handheld mode keeps ignoring display_resolution */
  const char* off[]={"0","","800","1280x720","1280x800x"};
  for(int i=0;i<5;i++){ start(0,0,0,off[i]); assert(!g_opt_display_h && !orbitals_display_mode_ok()); }
  start(0,3840,2160,"0"); assert(!orbitals_display_mode_ok());
  /* handheld mode takes it, whatever the TV resolution */
  start(0,0,0,"1280x800"); assert(g_opt_display_w==1280 && g_opt_display_h==800 && orbitals_display_mode_ok());
  start(0,3840,2160,"1280x800"); assert(g_opt_display_w==1280 && g_opt_display_h==800);
  /* TV mode does not */
  start(1,3840,2160,"1280x800"); assert(g_opt_display_w==3840 && g_opt_display_h==2160);
  start(1,0,0,"1280x800"); assert(!g_opt_display_w && !g_opt_display_h);
  /* a movie gets 16:9 at the same width, then the picture comes back */
  start(0,0,0,"1280x800"); setres_sink_orig=sink;
  movie=1; orbitals_movie_tick(); assert(g_display_w==1280 && g_display_h==720 && changes==1);
  movie=0; orbitals_movie_tick(); assert(g_display_w==1280 && g_display_h==800 && changes==2);
  puts("handheld_resolution: PASS");
}
'''


class HandheldResolutionTest(unittest.TestCase):
    def test_option_applies_in_handheld_mode_only(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d)
            (path / 'test.c').write_text(SOURCE)
            result = subprocess.run(['gcc', '-O1', '-w', '-I', str(ROOT), str(path / 'test.c'), '-lm', '-o', str(path / 'test')],
                                    capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            result = subprocess.run([str(path / 'test')], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('handheld_resolution: PASS', result.stdout)


if __name__ == '__main__':
    unittest.main()
