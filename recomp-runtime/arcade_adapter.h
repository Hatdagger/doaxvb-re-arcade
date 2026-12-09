#ifndef DOAXBV_RECOMP_ARCADE_ADAPTER_H
#define DOAXBV_RECOMP_ARCADE_ADAPTER_H

#include "input_adapter.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Arcade mode, opt-in with RECOMP_ARCADE=1: drives a vacation (or
   Exhibition) from the rules in arcade_model.c. See docs/arcade-mode.md. */
bool recomp_arcade_enabled(void);
/* The game a run is played in: a vacation (the default), or Exhibition
   with RECOMP_ARCADE_BASE=exhibition. A vacation run plays from saves of
   its own (the runner's "arcade" save session), never the player's. */
bool recomp_arcade_vacation_base(void);

/* The arcade input filter sits between the game and the host's pads: it
   reads the raw pads for coins, START and name entry, and hides buttons
   from the game where arcade mode owns the screen. */
void recomp_arcade_set_source(RecompInputSampleSource source);
bool recomp_arcade_sample(uint32_t port, RecompInputGamepad *gamepad);

/* Once per presented frame. */
void recomp_arcade_frame(void);

#ifdef __cplusplus
}
#endif

#endif
