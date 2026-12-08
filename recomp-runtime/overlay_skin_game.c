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

/* Writes an image as an uncompressed 32-bit TGA, for looking at the pieces. */
static void dump_tga(const char *directory, unsigned sprite, const GameFontImage *image)
{
    char path[512];
    snprintf(path, sizeof path, "%s/panel-sprite-%u.tga", directory, sprite);
    FILE *file = fopen(path, "wb");
    if (file == NULL) return;
    const unsigned char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        (unsigned char)(image->width & 0xffu), (unsigned char)(image->width >> 8),
        (unsigned char)(image->height & 0xffu), (unsigned char)(image->height >> 8), 32, 0x28};
    fwrite(header, 1, sizeof header, file);
    for (uint32_t i = 0u; i < image->width * image->height; ++i) {
        const uint8_t *p = image->rgba + i * 4u;
        const unsigned char bgra[4] = {p[2], p[1], p[0], p[3]};
        fwrite(bgra, 1, 4, file);
    }
    fclose(file);
}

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
    /* The game's panel pieces still draw with artefacts (caps standing
       out from the body), so drawn panels are the default until the
       9-slice is understood; RECOMP_OVERLAY_GAME_PANELS=1 tries them, and
       RECOMP_OVERLAY_SKIN_DUMP=<folder> writes each piece as a TGA. */
    const char *panels = getenv("RECOMP_OVERLAY_GAME_PANELS");
    const char *dump = getenv("RECOMP_OVERLAY_SKIN_DUMP");
    for (unsigned i = 0u; i < 2u * RECOMP_OVERLAY_SKIN_PIECES; ++i) {
        if (!game_font_sprite_image(&font, PANEL_FIRST_SPRITE + i, &pieces[i])) {
            fprintf(stderr, "[overlay] panel piece %u was not read; using drawn panels\n", PANEL_FIRST_SPRITE + i);
            release();
            return NULL;
        }
        const GameFontSprite *sprite = &font.sprites[PANEL_FIRST_SPRITE + i];
        fprintf(stderr, "[overlay] panel sprite %u (%s %u): %ux%u from (%d,%d)-(%d,%d) texture %d flags 0x%x\n",
            PANEL_FIRST_SPRITE + i, i % 2u == 0u ? "fill" : "shadow", i / 2u, pieces[i].width, pieces[i].height,
            sprite->left, sprite->top, sprite->right, sprite->bottom, sprite->texture, (unsigned)sprite->flags);
        if (dump != NULL && dump[0] != '\0') dump_tga(dump, PANEL_FIRST_SPRITE + i, &pieces[i]);
        if (i % 2u == 0u) skin.panel_fill[i / 2u] = view(&pieces[i]);
        else skin.panel_shadow[i / 2u] = view(&pieces[i]);
    }
    skin.panel_border = panels != NULL && strcmp(panels, "1") == 0 ? PANEL_BORDER : 0.0f;
    fprintf(stderr, "[overlay] using the game's font%s from %s\n", skin.panel_border > 0.0f ? " and panels" : "", disc);
    return &skin;
}
