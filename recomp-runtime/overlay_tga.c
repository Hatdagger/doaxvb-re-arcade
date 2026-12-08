/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "overlay_tga.h"

#include <stdlib.h>

bool recomp_overlay_read_portrait_tga(const uint8_t *data, size_t size, uint32_t max_size, uint8_t **rgba,
    uint32_t *side)
{
    if (data == NULL || rgba == NULL || side == NULL || size < 18u || max_size == 0u) return false;
    const uint32_t id_length = data[0], width = data[12] | (uint32_t)data[13] << 8,
                   height = data[14] | (uint32_t)data[15] << 8, depth = data[16];
    const bool top_down = (data[17] & 0x20u) != 0u;
    if (data[1] != 0u || data[2] != 2u || (depth != 24u && depth != 32u) || width == 0u || height == 0u) return false;
    const uint32_t bytes = depth / 8u;
    const size_t start = 18u + id_length;
    if (size < start || (size - start) / bytes / width < height) return false;

    /* The top-centre square, then a box filter down to the output side. */
    const uint32_t square = width < height ? width : height;
    const uint32_t out = square < max_size ? square : max_size;
    const uint32_t left = (width - square) / 2u;
    uint8_t *pixels = malloc((size_t)out * out * 4u);
    if (pixels == NULL) return false;
    for (uint32_t oy = 0u; oy < out; ++oy) {
        const uint32_t y0 = (uint32_t)((uint64_t)oy * square / out), y1 = (uint32_t)((uint64_t)(oy + 1u) * square / out);
        for (uint32_t ox = 0u; ox < out; ++ox) {
            const uint32_t x0 = (uint32_t)((uint64_t)ox * square / out), x1 = (uint32_t)((uint64_t)(ox + 1u) * square / out);
            uint32_t sum[4] = {0u, 0u, 0u, 0u}, count = 0u;
            for (uint32_t y = y0; y < (y1 > y0 ? y1 : y0 + 1u); ++y) {
                const uint32_t row = top_down ? y : height - 1u - y;
                for (uint32_t x = x0; x < (x1 > x0 ? x1 : x0 + 1u); ++x) {
                    const uint8_t *p = data + start + ((size_t)row * width + left + x) * bytes;
                    sum[0] += p[2];
                    sum[1] += p[1];
                    sum[2] += p[0];
                    sum[3] += bytes == 4u ? p[3] : 255u;
                    ++count;
                }
            }
            uint8_t *q = pixels + ((size_t)oy * out + ox) * 4u;
            for (unsigned k = 0u; k < 4u; ++k) q[k] = (uint8_t)((sum[k] + count / 2u) / count);
        }
    }
    *rgba = pixels;
    *side = out;
    return true;
}
