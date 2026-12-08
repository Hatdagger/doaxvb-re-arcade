#ifndef DOAXBV_RECOMP_ARCADE_VACATION_H
#define DOAXBV_RECOMP_ARCADE_VACATION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Island places: the states of the vacation's place machine at 0x9D9D80
   (table 0x2A8148, 18 entries of 32 bytes). Only the ones seen live are
   named. */
enum {
    ARCADE_PLACE_MAP = 1,
    ARCADE_PLACE_POOL = 5,
    ARCADE_PLACE_CASINO = 8,
    ARCADE_PLACE_HOTEL = 10,
    ARCADE_PLACE_VOLLEYBALL = 11,
    ARCADE_PLACE_HOPPING = 16,
    ARCADE_PLACE_COUNT = 18,
    ARCADE_PLACE_NONE = 0xFF
};

/* The place a jump to target must enter next from current, walking down
   the parent chain: a place is entered only from its parent, whose scene
   and menus it reuses (hopping runs on the pool's scene). Returns
   ARCADE_PLACE_NONE when target is current, unknown, or not below
   current. */
uint8_t arcade_vacation_next_step(uint8_t current, uint8_t target);

/* Runtime side, RECOMP_ARCADE=1 only. Asks for a jump; the frame hook
   takes one step each time the place machine is idle. */
void arcade_vacation_request(uint8_t place);
bool arcade_vacation_pending(void);
void arcade_vacation_frame(void);

#ifdef __cplusplus
}
#endif

#endif
