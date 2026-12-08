#ifndef DOAXBV_RECOMP_FREE_CAMERA_ADAPTER_H
#define DOAXBV_RECOMP_FREE_CAMERA_ADAPTER_H

#include "input_adapter.h"
#include "runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The free camera's input stage: hand it the source the game would have
   read, and install recomp_free_camera_sample in its place. While the free
   camera flies, the game reads a neutral pad on port 0. */
void recomp_free_camera_set_source(RecompInputSampleSource source);
bool recomp_free_camera_sample(uint32_t port, RecompInputGamepad *gamepad);
RecompFunction recomp_free_camera_lookup_manual(uint32_t guest_address);
/* Switches the free camera on or off as its toggle does. */
void recomp_free_camera_set_active(bool active);
/* True when RECOMP_FREE_CAMERA turns the feature on for this run. */
bool recomp_free_camera_enabled(void);
bool recomp_free_camera_active(void);
/* Turns the camera to the chosen character at its next build. */
void recomp_free_camera_face_character(void);
/* Moves the camera close to the chosen character at its next build. */
void recomp_free_camera_frame_character(void);
/* Once a frame: fills the runtime overlay while the camera flies. */
void recomp_free_camera_overlay(bool viewer);

/* Holds the game's camera still at eye, looking at target, with the
   vertical field of view fov in radians (fov <= 0 keeps the game's). The
   pose is put in at every camera build until recomp_free_camera_release(),
   and calling it again, every frame if need be, moves it. While held the
   game's 2D overlay and the free camera's panel are hidden; the controller
   is left to the game and the arcade. Works with or without
   RECOMP_FREE_CAMERA in arcade mode (RECOMP_ARCADE=1). */
void recomp_free_camera_hold(const float eye[3], const float target[3], float fov);
/* Gives the camera back to the game and shows the game's overlay again. */
void recomp_free_camera_release(void);
bool recomp_free_camera_holding(void);
/* Hides the match slots whose bit is set in slot_mask (bit n is slot n:
   player, opponent, partner, opponent) by moving their skeletons far below
   the ground; 0 shows them all again. */
void recomp_scene_hide_girls(uint8_t slot_mask);

#ifdef __cplusplus
}
#endif

#endif
