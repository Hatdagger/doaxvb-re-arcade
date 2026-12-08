#include "game_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            ++failures;                                                      \
        }                                                                    \
    } while (0)

static void put_u32(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

/* Format word of a swizzled 2D texture: dimensionality 2, one mip. */
static uint32_t format_word(uint32_t format, uint32_t log_width, uint32_t log_height)
{
    return 0x20u | format << 8 | 1u << 16 | log_width << 20 | log_height << 24;
}

/* XPR0 with a 4x2 A8 texture and a 2x2 P8 texture plus palette. The A8
   bytes are stored swizzled: value = 10 * y + x at the swizzled offset. */
static size_t make_xpr(uint8_t *xpr)
{
    const uint32_t header = 0x80u;
    /* 4x2 swizzle: x bit0, y bit0, x bit1 -> offsets of (x, y). */
    static const uint8_t a8[8] = {0, 1, 10, 11, 2, 3, 12, 13};
    uint8_t *r = xpr + 12;
    unsigned i;

    memset(xpr, 0, 0x80 + 8 + 4 + 1024);
    memcpy(xpr, "XPR0", 4);
    put_u32(xpr + 4, 0x80 + 8 + 4 + 1024);
    put_u32(xpr + 8, header);
    put_u32(r, 0x00040001u); /* texture */
    put_u32(r + 4, 0u);
    put_u32(r + 12, format_word(0x19u, 2u, 1u));
    r += 20;
    put_u32(r, 0x00040001u);
    put_u32(r + 4, 8u);
    put_u32(r + 12, format_word(0x0Bu, 1u, 1u));
    r += 20;
    put_u32(r, 0x00830001u); /* palette */
    put_u32(r + 4, 12u);
    r += 12;
    put_u32(r, 0xFFFFFFFFu);
    memcpy(xpr + header, a8, sizeof(a8));
    for (i = 0u; i < 4u; ++i) xpr[header + 8 + i] = (uint8_t)i;
    for (i = 0u; i < 256u; ++i) {
        uint8_t *bgra = xpr + header + 12 + i * 4u;

        bgra[0] = (uint8_t)i;        /* blue */
        bgra[1] = (uint8_t)(i + 1u); /* green */
        bgra[2] = (uint8_t)(i + 2u); /* red */
        bgra[3] = 0xFF;
    }
    return 0x80 + 8 + 4 + 1024;
}

static void test_xpr(void)
{
    static uint8_t xpr[0x80 + 8 + 4 + 1024];
    const size_t size = make_xpr(xpr);
    GameFontImage image;
    unsigned x, y;

    CHECK(game_font_xpr_texture_count(xpr, size) == 2u);
    CHECK(game_font_xpr_texture(xpr, size, 0u, &image));
    CHECK(image.width == 4u && image.height == 2u);
    for (y = 0u; y < 2u && image.rgba != NULL; ++y) {
        for (x = 0u; x < 4u; ++x) {
            const uint8_t *pixel = image.rgba + (y * 4u + x) * 4u;

            CHECK(pixel[0] == 255u && pixel[3] == 10u * y + x);
        }
    }
    free(image.rgba);
    CHECK(game_font_xpr_texture(xpr, size, 1u, &image));
    CHECK(image.width == 2u && image.height == 2u);
    /* Index 3 sits at swizzled offset 3 = (1, 1): red 5, green 4, blue 3. */
    CHECK(image.rgba != NULL && image.rgba[12] == 5u && image.rgba[13] == 4u && image.rgba[14] == 3u);
    free(image.rgba);
    CHECK(!game_font_xpr_texture(xpr, size, 2u, &image));
    xpr[0] = 'Y';
    CHECK(game_font_xpr_texture_count(xpr, size) == 0u);
}

static void test_xbe(void)
{
    static uint8_t xbe[0x400];
    uint8_t out[4];

    memcpy(xbe, "XBEH", 4);
    put_u32(xbe + 0x104, 0x10000u);
    put_u32(xbe + 0x11C, 1u);
    put_u32(xbe + 0x120, 0x10000u + 0x200u);
    /* One section: VA 0x20000, 0x100 bytes, raw at 0x300. */
    put_u32(xbe + 0x200 + 4, 0x20000u);
    put_u32(xbe + 0x200 + 8, 0x100u);
    put_u32(xbe + 0x200 + 12, 0x300u);
    put_u32(xbe + 0x200 + 16, 0x100u);
    put_u32(xbe + 0x310, 0xA1B2C3D4u);
    CHECK(game_font_xbe_read(xbe, sizeof(xbe), 0x20010u, out, 4u));
    CHECK(out[0] == 0xD4u && out[3] == 0xA1u);
    CHECK(!game_font_xbe_read(xbe, sizeof(xbe), 0x200FEu, out, 4u));
    CHECK(!game_font_xbe_read(xbe, sizeof(xbe), 0x30000u, out, 4u));
}

static void test_glyphs(void)
{
    GameFontSprite sprites[8];
    uint16_t map[256];
    GameFontGlyph glyphs[256];
    unsigned i;

    memset(sprites, 0, sizeof(sprites));
    for (i = 0u; i < 256u; ++i) map[i] = 7u; /* fallback: not a font sprite */
    sprites[5] = (GameFontSprite){0, 0, 29, 35, 0, 0};
    sprites[6] = (GameFontSprite){242, 53, 268, 88, 1, 0};
    sprites[7] = (GameFontSprite){0, 0, 16, 16, 10, 0};
    map['A'] = 5u;
    map['$'] = 6u;
    map['B'] = 99u;
    game_font_build_glyphs(map, sprites, 8u, glyphs);
    CHECK(glyphs['A'].present && glyphs['A'].x == 0u && glyphs['A'].width == 29u && glyphs['A'].height == 35u);
    CHECK(glyphs['$'].present && glyphs['$'].x == 242u && glyphs['$'].y == 256u + 53u && glyphs['$'].width == 26u);
    CHECK(!glyphs['B'].present);
    CHECK(!glyphs['C'].present);
    CHECK(glyphs['A'].advance == 29u);
    CHECK(!glyphs[' '].present && glyphs[' '].advance == GAME_FONT_SPACE_ADVANCE);
}

static void test_sprite_image(void)
{
    GameFont font;
    GameFontImage image;
    unsigned i;

    memset(&font, 0, sizeof(font));
    font.pack_count = 1u;
    font.pack[0].width = 4u;
    font.pack[0].height = 4u;
    font.pack[0].rgba = malloc(64u);
    for (i = 0u; i < 64u && font.pack[0].rgba != NULL; ++i) font.pack[0].rgba[i] = (uint8_t)i;
    font.sprites[3] = (GameFontSprite){1, 2, 3, 4, 0, 0};
    font.sprites[4] = (GameFontSprite){0, 0, 5, 1, 0, 0};
    CHECK(game_font_sprite_image(&font, 3u, &image));
    CHECK(image.width == 2u && image.height == 2u);
    /* (1, 2) is pixel 9, byte 36. */
    CHECK(image.rgba != NULL && image.rgba[0] == 36u && image.rgba[8] == 52u);
    free(image.rgba);
    CHECK(!game_font_sprite_image(&font, 4u, &image));
    game_font_free(&font);
}

int main(void)
{
    test_xpr();
    test_xbe();
    test_glyphs();
    test_sprite_image();
    if (failures == 0) puts("game_font: ok");
    return failures != 0;
}
