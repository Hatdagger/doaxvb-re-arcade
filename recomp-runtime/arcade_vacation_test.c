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
    expect(ARCADE_PLACE_MAP, ARCADE_PLACE_VOLLEYBALL, ARCADE_PLACE_VOLLEYBALL);
    expect(ARCADE_PLACE_POOL, ARCADE_PLACE_VOLLEYBALL, ARCADE_PLACE_NONE);
    expect(ARCADE_PLACE_MAP, 200u, ARCADE_PLACE_NONE);
    expect(200u, ARCADE_PLACE_POOL, ARCADE_PLACE_NONE);
    /* Back up the chain, one place a step. */
    if (!arcade_vacation_is_above(ARCADE_PLACE_HOPPING, ARCADE_PLACE_POOL) ||
        !arcade_vacation_is_above(ARCADE_PLACE_HOPPING, ARCADE_PLACE_MAP) ||
        !arcade_vacation_is_above(ARCADE_PLACE_CASINO, ARCADE_PLACE_MAP) ||
        arcade_vacation_is_above(ARCADE_PLACE_MAP, ARCADE_PLACE_POOL) ||
        arcade_vacation_is_above(ARCADE_PLACE_POOL, ARCADE_PLACE_POOL) ||
        !arcade_vacation_is_above(ARCADE_PLACE_VOLLEYBALL, ARCADE_PLACE_MAP) ||
        arcade_vacation_is_above(ARCADE_PLACE_VOLLEYBALL, ARCADE_PLACE_POOL) ||
        arcade_vacation_is_above(ARCADE_PLACE_CASINO, ARCADE_PLACE_HOPPING) ||
        arcade_vacation_is_above(200u, ARCADE_PLACE_MAP)) {
        fprintf(stderr, "is_above wrong\n");
        ++failures;
    }
    /* Courts by beach: every court of a time of day has a beach. */
    {
        static const uint8_t want[10] = {0, 0, 0, 1, 1, 1, 2, 2, ARCADE_PLACE_NONE, 3};

        for (uint8_t court = 0; court < 10u; ++court) {
            if (arcade_vacation_beach_for_court(court) != want[court]) {
                fprintf(stderr, "beach_for_court(%u) = %u\n", court, arcade_vacation_beach_for_court(court));
                ++failures;
            }
        }
    }
    return failures != 0;
}
