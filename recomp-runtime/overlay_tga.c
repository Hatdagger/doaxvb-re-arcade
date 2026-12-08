/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "overlay_tga.h"

#include <stdlib.h>

bool recomp_overlay_read_portrait_tga(const uint8_t *data, size_t size, uint32_t max_width, uint32_t max_height,
    uint8_t **rgba, uint32_t *out_width, uint32_t *out_height)
{
    if (data == NULL || rgba == NULL || out_width == NULL || out_height == NULL || size < 18u || max_width == 0u ||
        max_height == 0u) {
        return false;
    }
    const uint32_t id_length = data[0], width = data[12] | (uint32_t)data[13] << 8,
                   height = data[14] | (uint32_t)data[15] << 8, depth = data[16];
    const bool top_down = (data[17] & 0x20u) != 0u;
    if (data[1] != 0u || data[2] != 2u || (depth != 24u && depth != 32u) || width == 0u || height == 0u) return false;
    const uint32_t bytes = depth / 8u;
    const size_t start = 18u + id_length;
    if (size < start || (size - start) / bytes / width < height) return false;

    /* The whole image, box-filtered down to fit max_width x max_height
       with its shape kept (never scaled up). */
    uint32_t ow = width, oh = height;
    if (ow > max_width) {
        oh = (uint32_t)(((uint64_t)oh * max_width + ow / 2u) / ow);
        ow = max_width;
    }
    if (oh > max_height) {
        ow = (uint32_t)(((uint64_t)ow * max_height + oh / 2u) / oh);
        oh = max_height;
    }
    if (ow == 0u) ow = 1u;
    if (oh == 0u) oh = 1u;
    uint8_t *pixels = malloc((size_t)ow * oh * 4u);
    if (pixels == NULL) return false;
    for (uint32_t oy = 0u; oy < oh; ++oy) {
        const uint32_t y0 = (uint32_t)((uint64_t)oy * height / oh), y1 = (uint32_t)((uint64_t)(oy + 1u) * height / oh);
        for (uint32_t ox = 0u; ox < ow; ++ox) {
            const uint32_t x0 = (uint32_t)((uint64_t)ox * width / ow), x1 = (uint32_t)((uint64_t)(ox + 1u) * width / ow);
            uint32_t sum[4] = {0u, 0u, 0u, 0u}, count = 0u;
            for (uint32_t y = y0; y < (y1 > y0 ? y1 : y0 + 1u); ++y) {
                const uint32_t row = top_down ? y : height - 1u - y;
                for (uint32_t x = x0; x < (x1 > x0 ? x1 : x0 + 1u); ++x) {
                    const uint8_t *p = data + start + ((size_t)row * width + x) * bytes;
                    sum[0] += p[2];
                    sum[1] += p[1];
                    sum[2] += p[0];
                    sum[3] += bytes == 4u ? p[3] : 255u;
                    ++count;
                }
            }
            uint8_t *q = pixels + ((size_t)oy * ow + ox) * 4u;
            for (unsigned k = 0u; k < 4u; ++k) q[k] = (uint8_t)((sum[k] + count / 2u) / count);
        }
    }
    *rgba = pixels;
    *out_width = ow;
    *out_height = oh;
    return true;
}
