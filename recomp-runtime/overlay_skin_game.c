/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The overlay's skin from the user's own disc: the game's italic menu font
   and its small rounded panel, read through game_font.c. */
#include "overlay_skin_game.h"

#include "game_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    /* game_font.h: the small rounded panel, (fill, shadow) pairs. */
    PANEL_FIRST_SPRITE = 168,
    PANEL_BORDER = 16,
};

static GameFont font;
static RecompOverlaySkin skin;
static GameFontImage pieces[2 * RECOMP_OVERLAY_SKIN_PIECES];

static RecompOverlaySkinImage view(const GameFontImage *image)
{
    RecompOverlaySkinImage out = {image->width, image->height, image->rgba};
    return out;
}

static void release(void)
{
    for (unsigned i = 0u; i < 2u * RECOMP_OVERLAY_SKIN_PIECES; ++i) {
        free(pieces[i].rgba);
        pieces[i].rgba = NULL;
    }
    game_font_free(&font);
}

const RecompOverlaySkin *recomp_overlay_game_skin(void)
{
    /* The runner's working directory is the imported disc. */
    const char *disc = getenv("RECOMP_DISC_DIR");
    char error[256] = "";

    if (disc == NULL || disc[0] == '\0') disc = ".";
    if (!game_font_load(disc, &font, error, sizeof error)) {
        fprintf(stderr, "[overlay] the game's font was not loaded (%s); using a system font\n", error);
        return NULL;
    }
    memset(&skin, 0, sizeof skin);
    skin.atlas = view(&font.atlas);
    for (unsigned code = 0u; code < 256u; ++code) {
        const GameFontGlyph *g = &font.glyphs[code];
        skin.glyph[code].x = g->x;
        skin.glyph[code].y = g->y;
        skin.glyph[code].width = g->width;
        skin.glyph[code].height = g->height;
        skin.glyph[code].advance = g->advance;
        skin.glyph[code].present = g->present;
        if (g->present && (float)g->height > skin.glyph_height) skin.glyph_height = (float)g->height;
    }
    for (unsigned i = 0u; i < 2u * RECOMP_OVERLAY_SKIN_PIECES; ++i) {
        if (!game_font_sprite_image(&font, PANEL_FIRST_SPRITE + i, &pieces[i])) {
            fprintf(stderr, "[overlay] panel piece %u was not read; using drawn panels\n", PANEL_FIRST_SPRITE + i);
            release();
            return NULL;
        }
        if (i % 2u == 0u) skin.panel_fill[i / 2u] = view(&pieces[i]);
        else skin.panel_shadow[i / 2u] = view(&pieces[i]);
    }
    skin.panel_border = PANEL_BORDER;
    fprintf(stderr, "[overlay] using the game's font and panels from %s\n", disc);
    return &skin;
}
