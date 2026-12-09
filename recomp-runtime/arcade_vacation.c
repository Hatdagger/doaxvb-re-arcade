#include "arcade_vacation.h"

#include <stdlib.h>

/* Parent of each island place, from the game's own goto calls (0xF2A90
   with a constant place) and live runs. The map's confirm (0xD1830) goes
   only to 5 (map cursor 7, Poolside: the pool by day, the hotel at night),
   9, 3, 4, 2, 7 and 11; never to 8 or 10. The hub's menu (0xD9020, option
   ids at context 0x9D60D0 + 0x14, chosen one at + 0x4E) sends id 6 to the
   Casino (8), 5 to hopping (16), 4 to 6 and 10 to 4; seen live at night:
   hotel menu -> Casino. A place entered from anywhere else keeps the old
   place's scene and panels (hopping -> place 10 drew the hopping HUD over
   a broken island; map -> hopping crashed). Leaving the island (10) is no
   jump target: its talk waits for an answer and then ends the visit.
   Volleyball (11) hangs off the map: its enter (0xCD5D0) builds the teams
   from the girl records (location +0xEE, partner +0xEF) and the map's
   cursor (0x3AF875), so a jump there needs those written first, as arcade
   mode does (arcade_adapter.c). */
static const uint8_t place_parent[ARCADE_PLACE_COUNT] = {
    [0] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_MAP] = ARCADE_PLACE_NONE,
    [2] = ARCADE_PLACE_NONE,
    [3] = ARCADE_PLACE_NONE,
    [4] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_POOL] = ARCADE_PLACE_MAP,
    [6] = ARCADE_PLACE_NONE,
    [7] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_CASINO] = ARCADE_PLACE_POOL,
    [9] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_LEAVE_ISLAND] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_VOLLEYBALL] = ARCADE_PLACE_MAP,
    [12] = ARCADE_PLACE_NONE,
    [13] = ARCADE_PLACE_NONE,
    [14] = ARCADE_PLACE_NONE,
    [15] = ARCADE_PLACE_NONE,
    [ARCADE_PLACE_HOPPING] = ARCADE_PLACE_POOL,
    [17] = ARCADE_PLACE_NONE,
};

uint8_t arcade_vacation_next_step(uint8_t current, uint8_t target)
{
    uint8_t step = target;
    unsigned guard;

    if (current >= ARCADE_PLACE_COUNT || target >= ARCADE_PLACE_COUNT || current == target) {
        return ARCADE_PLACE_NONE;
    }
    for (guard = 0u; guard < ARCADE_PLACE_COUNT; ++guard) {
        const uint8_t parent = place_parent[step];

        if (parent == current) return step;
        if (parent == ARCADE_PLACE_NONE) return ARCADE_PLACE_NONE;
        step = parent;
    }
    return ARCADE_PLACE_NONE;
}

bool arcade_vacation_is_above(uint8_t current, uint8_t target)
{
    uint8_t step = current;
    unsigned guard;

    if (current >= ARCADE_PLACE_COUNT || target >= ARCADE_PLACE_COUNT || current == target) return false;
    for (guard = 0u; guard < ARCADE_PLACE_COUNT; ++guard) {
        step = place_parent[step];
        if (step == target) return true;
        if (step == ARCADE_PLACE_NONE) return false;
    }
    return false;
}

uint8_t arcade_vacation_beach_for_court(uint8_t court)
{
    if (court <= 2u) return ARCADE_LOCATION_NIKI;
    if (court <= 5u) return ARCADE_LOCATION_PRIVATE;
    if (court <= 7u) return ARCADE_LOCATION_JUNGLE;
    if (court == 9u) return ARCADE_LOCATION_BASS;
    return ARCADE_PLACE_NONE;
}

#ifdef RECOMP_FULL_PROGRAM
#include "arcade_adapter.h"
#include "runtime.h"

/* The island place machine (0x9D9D80): byte 0 current place, +0x20 phase
   (2 leaving to a child, 3 going back, 0 entering, 1 running). */
#define PLACE_MACHINE 0x9D9D80u
#define PLACE_PHASE 0x9D9DA0u
#define PLACE_PHASE_RUNNING 1u
/* The vacation's menus run the same machine block with table 0x2A78B0;
   only the island's table makes its states places. */
#define PLACE_TABLE 0x9D9DB0u
#define ISLAND_PLACE_TABLE 0x2A8148u
/* The machine's frame count: a step waits for a frame on which it moved,
   since a conversation stops the machine's update. */
#define PLACE_FRAMES 0x9D9DA8u
/* (day - 1) * 4 + part; part 3 is the night. The night map opens with the
   partner's talks while the machine still runs; a step taken then left
   the talk on a black screen with nothing to close it (live). So no jumps
   at night. (0x5C5FED, the dialog flag ui_log.c reads, stays on after
   that talk closes, so it cannot gate this.) */
#define DAY_PART 0x9D9937u
#define DAY_PART_NIGHT 3u
/* Game-owned: void goto_place(int place) at 0xF2A90 is the wrapper every
   map and hub menu choice calls: it clears the transition kind
   (0x9D9D98) unless it is 4, then tail-calls enter_child_place (0xF2C10),
   which runs the current place's leave handler (table +0x14) and starts
   the fade; the machine's update (0xF27C0) then pushes the current place
   on its history and calls the new place's enter handler. Calling the
   wrapper makes a jump the same call as the menu's choice. Seam: called
   through recomp_dispatch until the place machine is decompiled. */
#define GOTO_PLACE 0xF2A90u
/* Game-owned: void back_place(int kind) at 0xF2B50, what hopping's place
   update (0xDE510) calls with 1 to return to the pool once the game is
   done: it leaves the current place for the one below it on the machine's
   history. Same seam as GOTO_PLACE. */
#define BACK_PLACE 0xF2B50u
#define BACK_KIND 1u

static uint8_t requested = ARCADE_PLACE_NONE;
static bool environment_read;

void arcade_vacation_request(uint8_t place)
{
    requested = place < ARCADE_PLACE_COUNT ? place : ARCADE_PLACE_NONE;
}

bool arcade_vacation_pending(void) { return requested != ARCADE_PLACE_NONE; }

bool arcade_vacation_call(uint32_t address, uint32_t argument)
{
    const RecompRegisters registers = recomp_runtime.registers;
    RecompFpuContext fpu;
    bool called;

    recomp_fpu_context_save(&fpu);
    recomp_runtime.registers.esp -= 8u;
    *recomp_memory_u32(recomp_runtime.registers.esp) = 0u;
    *recomp_memory_u32(recomp_runtime.registers.esp + 4u) = argument;
    called = recomp_dispatch(address);
    recomp_runtime.registers = registers;
    recomp_fpu_context_restore(&fpu);
    return called;
}

uint8_t arcade_vacation_place(void)
{
    const uint8_t current = *recomp_memory(PLACE_MACHINE, 1u);

    if (*recomp_memory_u32(PLACE_TABLE) != ISLAND_PLACE_TABLE || current >= ARCADE_PLACE_COUNT ||
        *recomp_memory_u32(PLACE_PHASE) != PLACE_PHASE_RUNNING) {
        return ARCADE_PLACE_NONE;
    }
    return current;
}

void arcade_vacation_frame(void)
{
    static uint32_t last_frames;
    uint32_t frames;
    bool updating;
    uint8_t current, step;

    /* RECOMP_ARCADE_VACATION_GOTO=N asks for one jump at start; it is a
       test switch of its own, since arcade mode keeps the title and so
       never reaches a vacation. */
    if (!environment_read) {
        const char *value = getenv("RECOMP_ARCADE_VACATION_GOTO");

        environment_read = true;
        if (value != NULL && value[0] != '\0') arcade_vacation_request((uint8_t)strtoul(value, NULL, 0));
    }
    if (requested == ARCADE_PLACE_NONE || *recomp_memory_u32(PLACE_TABLE) != ISLAND_PLACE_TABLE) return;
    current = *recomp_memory(PLACE_MACHINE, 1u);
    frames = *recomp_memory_u32(PLACE_FRAMES);
    updating = frames != last_frames;
    last_frames = frames;
    if (current >= ARCADE_PLACE_COUNT || *recomp_memory_u32(PLACE_PHASE) != PLACE_PHASE_RUNNING || !updating ||
        (*recomp_memory(DAY_PART, 1u) & 3u) == DAY_PART_NIGHT) {
        return;
    }
    if (current == requested) {
        requested = ARCADE_PLACE_NONE;
        return;
    }
    if (arcade_vacation_is_above(current, requested)) {
        if (!arcade_vacation_call(BACK_PLACE, BACK_KIND)) requested = ARCADE_PLACE_NONE;
        return;
    }
    step = arcade_vacation_next_step(current, requested);
    if (step == ARCADE_PLACE_NONE) {
        requested = ARCADE_PLACE_NONE;
        return;
    }
    if (!arcade_vacation_call(GOTO_PLACE, step)) requested = ARCADE_PLACE_NONE;
}
#else
void arcade_vacation_request(uint8_t place) { (void)place; }
bool arcade_vacation_pending(void) { return false; }
void arcade_vacation_frame(void) {}
uint8_t arcade_vacation_place(void) { return ARCADE_PLACE_NONE; }
bool arcade_vacation_call(uint32_t address, uint32_t argument)
{
    (void)address;
    (void)argument;
    return false;
}
#endif
