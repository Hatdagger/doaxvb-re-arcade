/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DOAXBV_RECOMP_OVERLAY_TGA_H
#define DOAXBV_RECOMP_OVERLAY_TGA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Reads an uncompressed 24- or 32-bit true-colour TGA (type 2, either row
   order) into top-down RGBA; 24-bit images are opaque. The whole image is
   kept, box-filtered down (never up) to fit max_width x max_height with
   its shape kept; the drawing side crops it to each box (a square card
   takes the top, where a portrait's face is). The caller frees *rgba.
   False for anything else. */
bool recomp_overlay_read_portrait_tga(const uint8_t *data, size_t size, uint32_t max_width, uint32_t max_height,
    uint8_t **rgba, uint32_t *out_width, uint32_t *out_height);

#ifdef __cplusplus
}
#endif

#endif
