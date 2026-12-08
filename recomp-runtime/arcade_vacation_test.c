#include "arcade_vacation.h"

#include <stdio.h>

static int failures;

static void expect(uint8_t current, uint8_t target, uint8_t want)
{
    const uint8_t got = arcade_vacation_next_step(current, target);

    if (got != want) {
        fprintf(stderr, "next_step(%u, %u) = %u, want %u\n", current, target, got, want);
        ++failures;
    }
}

int main(void)
{
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_POOL, ARCADE_PLACE_POOL);
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_HOTEL, ARCADE_PLACE_HOTEL);
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_LEAVE_ISLAND, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_HOPPING, ARCADE_PLACE_POOL);
    expect(ARCADE_PLACE_POOL, ARCADE_PLACE_HOPPING, ARCADE_PLACE_HOPPING);
    expect(ARCADE_PLACE_HOPPING, ARCADE_PLACE_LEAVE_ISLAND, ARCADE_PLACE_NONE);
    /* The Casino hangs off the hub's menu, never the map. */
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_CASINO, ARCADE_PLACE_POOL);
    expect(ARCADE_PLACE_POOL, ARCADE_PLACE_CASINO, ARCADE_PLACE_CASINO);
    expect(ARCADE_PLACE_HOPPING, ARCADE_PLACE_CASINO, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_CASINO, ARCADE_PLACE_POOL, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_POOL, ARCADE_PLACE_POOL, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_VOLLEYBALL, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_MAP, 200u, ARCADE_PLACE_NONE);
    expect(200u, ARCADE_PLACE_POOL, ARCADE_PLACE_NONE);
    return failures != 0;
}
