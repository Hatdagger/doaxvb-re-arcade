/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DOAXBV_RECOMP_OVERLAY_SKIN_GAME_H
#define DOAXBV_RECOMP_OVERLAY_SKIN_GAME_H

#include "overlay_canvas.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A RecompOverlaySkinLoader: the game's font and rounded panel from the
   imported disc (the working directory, or RECOMP_DISC_DIR). NULL when
   they cannot be read. The skin lives until the program ends. */
const RecompOverlaySkin *recomp_overlay_game_skin(void);

#ifdef __cplusplus
}
#endif

#endif
