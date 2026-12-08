#ifndef DOAXBV_RECOMP_GAME_FONT_H
#define DOAXBV_RECOMP_GAME_FONT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game's own menu font and panel pieces, read at startup from the
   user's disc: no game data is stored in this tree.

   The UI pack is one XPR0 bundle in datadvd.afs (entry 106 on the US
   disc): texture 0 (512x256) and 1 (512x128) are the italic menu font as
   swizzled A8 coverage, 6-9 the A/B/X/Y button icons and 10-70 the white
   masks and shadows the rounded panels are drawn from (tinted by vertex
   colour), all P8. The XBE holds the sprite table (0x3177A0, 12 bytes a
   sprite: left, top, right, bottom, pack texture, flags; 0-3 the button
   icons, 4 the whole font page, 5- the glyphs, 168- the panel pieces) and
   the Latin-1 character map (0x31E578, 256 sprite numbers; 'A' is 5,
   unknown codes, the space included, map to sprite 93, a box; the text
   code steps over a space instead of drawing it). Text is single-byte
   Latin-1. Sprites 168-185 are the small rounded panel as a 9-slice
   with 16-pixel borders, (fill, shadow) pairs in the order top-left, top,
   top-right, left, centre, right, bottom-left, bottom, bottom-right; the
   fills are white masks the game tints. 192- hold a 32-pixel variant in
   threes. In its button mode the text code (0x96E10) maps A/B/X/Y to
   the icon sprites 0-3 instead; that is left to the caller. */

typedef struct GameFontImage {
    uint32_t width;
    uint32_t height;
    uint8_t *rgba; /* width * height * 4, straight alpha */
} GameFontImage;

/* advance is the pen step in atlas pixels: the glyph's width, or for a
   space the text code's 16 (0x93E6F: scale * 16). A space has no rect. */
typedef struct GameFontGlyph {
    uint16_t x, y, width, height; /* in the atlas */
    uint16_t advance;
    bool present;
} GameFontGlyph;

typedef struct GameFontSprite {
    int16_t left, top, right, bottom;
    int16_t texture; /* index in the UI pack */
    int16_t flags;
} GameFontSprite;

enum {
    GAME_FONT_PAGE_WIDTH = 512,
    GAME_FONT_PAGE0_HEIGHT = 256,
    GAME_FONT_PAGE1_HEIGHT = 128,
    GAME_FONT_SPRITE_COUNT = 243,
    GAME_FONT_PACK_TEXTURES = 71,
    GAME_FONT_SPACE_ADVANCE = 16
};

typedef struct GameFont {
    /* The two font pages stacked: page 0 at y 0, page 1 at y 256. */
    GameFontImage atlas;
    GameFontGlyph glyphs[256]; /* by Latin-1 code */
    GameFontSprite sprites[GAME_FONT_SPRITE_COUNT];
    /* Every texture of the UI pack, decoded; [0] and [1] repeat the
       atlas pages. Panel pieces are sprites whose texture is >= 10. */
    GameFontImage pack[GAME_FONT_PACK_TEXTURES];
    unsigned pack_count;
} GameFont;

/* Reads datadvd.afs and default.xbe from disc_directory. On failure
   writes a reason to error and leaves font empty. */
bool game_font_load(const char *disc_directory, GameFont *font, char *error, size_t error_size);
void game_font_free(GameFont *font);

/* A sprite of the UI pack as its own RGBA image (for panel pieces).
   The caller frees out->rgba. */
bool game_font_sprite_image(const GameFont *font, unsigned sprite, GameFontImage *out);

/* Pieces, exposed for tests. */
bool game_font_xbe_read(const uint8_t *xbe, size_t size, uint32_t address, void *out, size_t count);
/* Decodes texture `index` of an XPR0 bundle (A8 or P8 with the next
   record's palette, swizzled, level 0) to RGBA. */
bool game_font_xpr_texture(const uint8_t *xpr, size_t size, unsigned index, GameFontImage *out);
/* Number of textures in an XPR0 bundle, or 0 if it is not one. */
unsigned game_font_xpr_texture_count(const uint8_t *xpr, size_t size);
/* Fills glyphs from the character map and the sprite table. */
void game_font_build_glyphs(const uint16_t character_map[256], const GameFontSprite *sprites, unsigned sprite_count,
                            GameFontGlyph glyphs[256]);

#ifdef __cplusplus
}
#endif

#endif
