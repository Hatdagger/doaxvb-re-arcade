#ifndef DOAXBV_RECOMP_ARCADE_VACATION_H
#define DOAXBV_RECOMP_ARCADE_VACATION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Island places: the states of the vacation's place machine at 0x9D9D80
   (table 0x2A8148, 18 entries of 32 bytes). Only the ones seen live or
   read from the game's own goto calls are named. Place 5 is one place with
   a menu: the pool by day, the hotel at night. Place 10 is not the hotel:
   it is leaving the island (the hub's Quit, or any day past 14), a talk
   whose callback is 0xE0230 and which then returns to the map. */
enum {
    ARCADE_PLACE_MAP = 1,
    ARCADE_PLACE_POOL = 5,
    ARCADE_PLACE_HOTEL = ARCADE_PLACE_POOL,
    ARCADE_PLACE_CASINO = 8,
    ARCADE_PLACE_LEAVE_ISLAND = 10,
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

/* True when target is above current on the parent chain: a jump there
   goes back, one place a step (the pool from hopping, the map from the
   Casino). */
bool arcade_vacation_is_above(uint8_t current, uint8_t target);

/* Map locations (the map's cursor, 0x3AF875): the beaches with a court. */
enum {
    ARCADE_LOCATION_NIKI = 0,
    ARCADE_LOCATION_PRIVATE = 1,
    ARCADE_LOCATION_JUNGLE = 2,
    ARCADE_LOCATION_BASS = 3,
    ARCADE_LOCATION_POOLSIDE = 7
};
/* The beach of an Exhibition court (table 0x2A7A40, three times of day a
   beach: 0-2 Niki, 3-5 Private, 6-7 Jungle, 9 Bass Island);
   ARCADE_PLACE_NONE for another. */
uint8_t arcade_vacation_beach_for_court(uint8_t court);

/* Runtime side, RECOMP_ARCADE=1 only. Asks for a jump, down to a child
   place or back up towards the map; the frame hook takes one step each
   time the place machine is idle. */
void arcade_vacation_request(uint8_t place);
bool arcade_vacation_pending(void);
void arcade_vacation_frame(void);
/* The island place running now (its machine idle on it), or
   ARCADE_PLACE_NONE off the island, between places or in its menus. */
uint8_t arcade_vacation_place(void);
/* Calls a game function, cdecl with one argument, as the game would.
   False when there is no code at address. */
bool arcade_vacation_call(uint32_t address, uint32_t argument);

#ifdef __cplusplus
}
#endif

#endif
