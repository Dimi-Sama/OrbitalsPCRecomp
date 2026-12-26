/* Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0, see LICENSE.txt and NOTICE.txt. */
/* Button prompts of each player's own controller or keyboard (button_layout=auto). */
#ifndef ORBITALS_PROMPTS_H
#define ORBITALS_PROMPTS_H
#include "rt.h"
/* the pictures' own platform numbers (EPlatformType), plus the keyboard */
enum { PROMPT_NONE=0, PROMPT_PLAYSTATION=1, PROMPT_XBOX=2, PROMPT_SWITCH=3, PROMPT_KEYBOARD=4 };
typedef struct {
  int keyboard_slot;       /* the player the keyboard and mouse drive */
  int natural, mouse;      /* keyboard_layout=natural; the mouse turns the camera and its buttons are ZL / ZR */
  u64 keyboard, pad[2];    /* what is held now: any bit counts as "used" */
} PromptInput;
void orbitals_prompts_ini(const char* key, const char* value);
/* wraps orbitals_buttons_install: the prompt hooks it places are replaced by the ones that know the player */
void orbitals_prompts_install(const SwrModInfo* mod);
void orbitals_prompts_pad(int slot, const char* name, unsigned vendor);   /* name NULL: disconnected */
void orbitals_prompts_poll(const PromptInput* in);
#endif
