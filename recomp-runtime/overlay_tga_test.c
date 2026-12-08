/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "overlay_tga.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

static void check(bool condition, const char *what)
{
    if (!condition) {
        fprintf(stderr, "overlay tga test failed: %s\n", what);
        ++failures;
    }
}

int main(void)
{
    /* A 4 x 6 bottom-up 32-bit image: the top two rows red, the rest blue. */
    uint8_t file[18 + 4 * 6 * 4];
    memset(file, 0, sizeof file);
    file[2] = 2u;
    file[12] = 4u;
    file[14] = 6u;
    file[16] = 32u;
    for (unsigned y = 0u; y < 6u; ++y) {
        for (unsigned x = 0u; x < 4u; ++x) {
            uint8_t *p = file + 18 + (y * 4u + x) * 4u; /* bottom-up: y 4..5 are the top rows */
            const bool top = y >= 4u;
            p[0] = top ? 0u : 255u; /* B */
            p[1] = 0u;
            p[2] = top ? 255u : 0u; /* R */
            p[3] = 255u;
        }
    }
    uint8_t *rgba = NULL;
    uint32_t side = 0u;
    check(recomp_overlay_read_portrait_tga(file, sizeof file, 64u, &rgba, &side), "a plain TGA reads");
    check(side == 4u, "the square is as wide as the image");
    check(rgba != NULL && rgba[0] == 255u && rgba[2] == 0u, "the top row is the image's top");
    check(rgba != NULL && rgba[(3u * 4u) * 4u + 2u] == 255u, "the bottom of the square is blue");
    free(rgba);

    check(recomp_overlay_read_portrait_tga(file, sizeof file, 2u, &rgba, &side) && side == 2u, "it scales down");
    check(rgba[0] == 255u && rgba[2] == 0u, "a box of the top rows stays red");
    free(rgba);

    file[2] = 10u; /* RLE: not read */
    check(!recomp_overlay_read_portrait_tga(file, sizeof file, 64u, &rgba, &side), "compressed TGAs are refused");
    file[2] = 2u;
    check(!recomp_overlay_read_portrait_tga(file, 40u, 64u, &rgba, &side), "a short file is refused");

    if (failures == 0) printf("overlay tga test passed\n");
    return failures == 0 ? 0 : 1;
}
