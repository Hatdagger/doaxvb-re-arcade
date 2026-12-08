#include "game_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Where the US disc keeps them; each is checked before use. */
#define UI_PACK_ENTRY 106u
#define SPRITE_TABLE 0x3177A0u
#define CHARACTER_MAP 0x31E578u
#define SPRITE_SIZE 12u
#define XBE_BASE_FIELD 0x104u
#define XBE_SECTION_COUNT_FIELD 0x11Cu
#define XBE_SECTION_SIZE 56u
#define XPR_FORMAT_P8 0x0Bu
#define XPR_FORMAT_A8 0x19u
#define XPR_KIND_PALETTE 3u
#define XPR_KIND_TEXTURE 4u

static uint32_t read_u32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static int16_t read_i16(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

static void fail(char *error, size_t size, const char *reason)
{
    if (error != NULL && size != 0u) snprintf(error, size, "%s", reason);
}

bool game_font_xbe_read(const uint8_t *xbe, size_t size, uint32_t address, void *out, size_t count)
{
    uint32_t base, sections, headers, i;

    if (size < 0x178u || memcmp(xbe, "XBEH", 4) != 0) return false;
    base = read_u32(xbe + XBE_BASE_FIELD);
    sections = read_u32(xbe + XBE_SECTION_COUNT_FIELD);
    headers = read_u32(xbe + XBE_SECTION_COUNT_FIELD + 4u);
    if (headers < base || sections > 256u) return false;
    headers -= base;
    if (headers > size || (size - headers) / XBE_SECTION_SIZE < sections) return false;
    for (i = 0u; i < sections; ++i) {
        const uint8_t *section = xbe + headers + i * XBE_SECTION_SIZE;
        const uint32_t virtual_address = read_u32(section + 4), virtual_size = read_u32(section + 8);
        const uint32_t raw_address = read_u32(section + 12), raw_size = read_u32(section + 16);

        if (address < virtual_address || address - virtual_address >= virtual_size) continue;
        if (address - virtual_address > raw_size || raw_size - (address - virtual_address) < count) return false;
        if (raw_address > size || size - raw_address < raw_size) return false;
        memcpy(out, xbe + raw_address + (address - virtual_address), count);
        return true;
    }
    return false;
}

/* XPR0: "XPR0", total size, header size, then resource records up to
   0xFFFFFFFF. Data offsets count from the end of the header. */
typedef struct XprRecord {
    uint32_t kind;
    const uint8_t *words;
} XprRecord;

static unsigned xpr_records(const uint8_t *xpr, size_t size, XprRecord *records, unsigned limit, uint32_t *header)
{
    static const uint8_t record_size[7] = {12, 12, 20, 12, 20, 24, 24};
    uint32_t position = 12u;
    unsigned count = 0u;

    if (size < 16u || memcmp(xpr, "XPR0", 4) != 0) return 0u;
    *header = read_u32(xpr + 8);
    if (*header < 16u || *header > size) return 0u;
    while (position + 4u <= *header) {
        const uint32_t common = read_u32(xpr + position);
        uint32_t kind, length;

        if (common == 0xFFFFFFFFu) return count;
        if (common & 0x80000000u) {
            if (position + 8u > *header) return 0u;
            position += 8u + read_u32(xpr + position + 4u);
            continue;
        }
        kind = (common >> 16) & 7u;
        if (kind > 6u) return 0u;
        length = record_size[kind];
        if (position + length > *header || read_u32(xpr + position + 4u) > size - *header) return 0u;
        if (count < limit) records[count] = (XprRecord){kind, xpr + position};
        ++count;
        position += length;
    }
    return 0u;
}

unsigned game_font_xpr_texture_count(const uint8_t *xpr, size_t size)
{
    XprRecord records[512];
    uint32_t header;
    const unsigned count = xpr_records(xpr, size, records, 512u, &header);
    unsigned i, textures = 0u;

    for (i = 0u; i < count && i < 512u; ++i) textures += records[i].kind == XPR_KIND_TEXTURE;
    return textures;
}

/* Xbox swizzle: x and y bits interleave from bit 0, x first, until the
   shorter side runs out. */
static uint32_t swizzle_offset(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    uint32_t offset = 0u, bit = 1u, axis;

    for (axis = 1u; axis < width || axis < height; axis <<= 1) {
        if (axis < width) {
            if (x & axis) offset |= bit;
            bit <<= 1;
        }
        if (axis < height) {
            if (y & axis) offset |= bit;
            bit <<= 1;
        }
    }
    return offset;
}

bool game_font_xpr_texture(const uint8_t *xpr, size_t size, unsigned index, GameFontImage *out)
{
    XprRecord records[512];
    uint32_t header, format_word, format, width, height, data, x, y;
    const unsigned count = xpr_records(xpr, size, records, 512u, &header);
    const uint8_t *palette = NULL;
    unsigned i, seen = 0u;

    memset(out, 0, sizeof(*out));
    for (i = 0u; i < count && i < 512u; ++i) {
        if (records[i].kind == XPR_KIND_TEXTURE && seen++ == index) break;
    }
    if (i >= count || i >= 512u) return false;
    format_word = read_u32(records[i].words + 12);
    if ((format_word & 4u) || ((format_word >> 4) & 15u) != 2u || read_u32(records[i].words + 16) != 0u) return false;
    format = (format_word >> 8) & 255u;
    width = 1u << ((format_word >> 20) & 15u);
    height = 1u << ((format_word >> 24) & 15u);
    data = read_u32(records[i].words + 4);
    if ((format != XPR_FORMAT_A8 && format != XPR_FORMAT_P8) || width > 4096u || height > 4096u) return false;
    if (size - header - data < (size_t)width * height) return false;
    if (format == XPR_FORMAT_P8) {
        uint32_t palette_data;

        if (i + 1u >= count || records[i + 1u].kind != XPR_KIND_PALETTE) return false;
        palette_data = read_u32(records[i + 1u].words + 4);
        if (size - header - palette_data < 1024u) return false;
        palette = xpr + header + palette_data;
    }
    out->rgba = malloc((size_t)width * height * 4u);
    if (out->rgba == NULL) return false;
    out->width = width;
    out->height = height;
    for (y = 0u; y < height; ++y) {
        for (x = 0u; x < width; ++x) {
            const uint8_t value = xpr[header + data + swizzle_offset(x, y, width, height)];
            uint8_t *pixel = out->rgba + ((size_t)y * width + x) * 4u;

            if (palette == NULL) {
                pixel[0] = pixel[1] = pixel[2] = 255u;
                pixel[3] = value;
            } else {
                const uint8_t *bgra = palette + value * 4u;

                pixel[0] = bgra[2];
                pixel[1] = bgra[1];
                pixel[2] = bgra[0];
                pixel[3] = bgra[3];
            }
        }
    }
    return true;
}

void game_font_build_glyphs(const uint16_t character_map[256], const GameFontSprite *sprites, unsigned sprite_count,
                            GameFontGlyph glyphs[256])
{
    unsigned code;

    for (code = 0u; code < 256u; ++code) {
        const uint16_t sprite = character_map[code];
        const GameFontSprite *s;
        uint32_t page_y;

        memset(&glyphs[code], 0, sizeof(glyphs[code]));
        if (code == ' ') {
            glyphs[code].advance = GAME_FONT_SPACE_ADVANCE;
            continue;
        }
        if (sprite >= sprite_count) continue;
        s = &sprites[sprite];
        if (s->texture == 0) page_y = 0u;
        else if (s->texture == 1) page_y = GAME_FONT_PAGE0_HEIGHT;
        else continue;
        if (s->left < 0 || s->top < 0 || s->right <= s->left || s->bottom <= s->top ||
            s->right > GAME_FONT_PAGE_WIDTH ||
            s->bottom > (s->texture == 0 ? GAME_FONT_PAGE0_HEIGHT : GAME_FONT_PAGE1_HEIGHT)) {
            continue;
        }
        glyphs[code].x = (uint16_t)s->left;
        glyphs[code].y = (uint16_t)(page_y + (uint32_t)s->top);
        glyphs[code].width = (uint16_t)(s->right - s->left);
        glyphs[code].height = (uint16_t)(s->bottom - s->top);
        glyphs[code].advance = glyphs[code].width;
        glyphs[code].present = true;
    }
}

static uint8_t *read_file(const char *path, size_t offset, size_t length, size_t *read_length)
{
    FILE *file = fopen(path, "rb");
    uint8_t *data = NULL;

    if (file == NULL) return NULL;
    if (length == 0u) {
        long end;

        if (fseek(file, 0, SEEK_END) != 0 || (end = ftell(file)) < 0) goto done;
        length = (size_t)end;
    }
    if (fseek(file, (long)offset, SEEK_SET) != 0) goto done;
    data = malloc(length != 0u ? length : 1u);
    if (data != NULL && fread(data, 1, length, file) != length) {
        free(data);
        data = NULL;
    }
    if (read_length != NULL) *read_length = length;
done:
    fclose(file);
    return data;
}

bool game_font_sprite_image(const GameFont *font, unsigned sprite, GameFontImage *out)
{
    const GameFontSprite *s;
    const GameFontImage *texture;
    uint32_t y, width, height;

    memset(out, 0, sizeof(*out));
    if (sprite >= GAME_FONT_SPRITE_COUNT) return false;
    s = &font->sprites[sprite];
    if (s->texture < 0 || (unsigned)s->texture >= font->pack_count) return false;
    texture = &font->pack[s->texture];
    if (s->left < 0 || s->top < 0 || s->right <= s->left || s->bottom <= s->top ||
        (uint32_t)s->right > texture->width || (uint32_t)s->bottom > texture->height) {
        return false;
    }
    width = (uint32_t)(s->right - s->left);
    height = (uint32_t)(s->bottom - s->top);
    out->rgba = malloc((size_t)width * height * 4u);
    if (out->rgba == NULL) return false;
    out->width = width;
    out->height = height;
    for (y = 0u; y < height; ++y) {
        memcpy(out->rgba + (size_t)y * width * 4u,
               texture->rgba + (((size_t)(s->top + (int32_t)y) * texture->width) + (size_t)s->left) * 4u,
               (size_t)width * 4u);
    }
    return true;
}

void game_font_free(GameFont *font)
{
    unsigned i;

    free(font->atlas.rgba);
    for (i = 0u; i < font->pack_count; ++i) free(font->pack[i].rgba);
    memset(font, 0, sizeof(*font));
}

static bool join(char *out, size_t size, const char *directory, const char *name)
{
    const int written = snprintf(out, size, "%s/%s", directory, name);

    return written > 0 && (size_t)written < size;
}

bool game_font_load(const char *disc_directory, GameFont *font, char *error, size_t error_size)
{
    char path[1024];
    uint8_t *table = NULL, *xbe = NULL, *pack = NULL;
    uint8_t raw_sprites[GAME_FONT_SPRITE_COUNT * SPRITE_SIZE], raw_map[512];
    uint16_t character_map[256];
    size_t xbe_size = 0u, pack_offset, pack_size;
    unsigned i;
    bool ok = false;

    memset(font, 0, sizeof(*font));
    if (!join(path, sizeof(path), disc_directory, "default.xbe") ||
        (xbe = read_file(path, 0u, 0u, &xbe_size)) == NULL) {
        fail(error, error_size, "cannot read default.xbe");
        goto done;
    }
    if (!game_font_xbe_read(xbe, xbe_size, SPRITE_TABLE, raw_sprites, sizeof(raw_sprites)) ||
        !game_font_xbe_read(xbe, xbe_size, CHARACTER_MAP, raw_map, sizeof(raw_map))) {
        fail(error, error_size, "default.xbe has no sprite table");
        goto done;
    }
    for (i = 0u; i < GAME_FONT_SPRITE_COUNT; ++i) {
        const uint8_t *r = raw_sprites + i * SPRITE_SIZE;

        font->sprites[i] = (GameFontSprite){read_i16(r), read_i16(r + 2), read_i16(r + 4),
                                            read_i16(r + 6), read_i16(r + 8), read_i16(r + 10)};
    }
    for (i = 0u; i < 256u; ++i) character_map[i] = (uint16_t)(raw_map[i * 2u] | raw_map[i * 2u + 1u] << 8);
    /* Only the build this was traced on: 'A' is sprite 5 and sprite 4
       spans font page 0. */
    if (character_map['A'] != 5u || font->sprites[4].texture != 0 || font->sprites[4].right != GAME_FONT_PAGE_WIDTH ||
        font->sprites[4].bottom != GAME_FONT_PAGE0_HEIGHT) {
        fail(error, error_size, "default.xbe is not the traced build");
        goto done;
    }

    if (!join(path, sizeof(path), disc_directory, "datadvd.afs") ||
        (table = read_file(path, 0u, 8u, NULL)) == NULL || memcmp(table, "AFS\0", 4) != 0 ||
        read_u32(table + 4) <= UI_PACK_ENTRY) {
        fail(error, error_size, "cannot read datadvd.afs");
        goto done;
    }
    free(table);
    table = read_file(path, 8u + UI_PACK_ENTRY * 8u, 8u, NULL);
    if (table == NULL) {
        fail(error, error_size, "cannot read datadvd.afs");
        goto done;
    }
    pack_offset = read_u32(table);
    pack_size = read_u32(table + 4);
    if (pack_size < 16u || (pack = read_file(path, pack_offset, pack_size, NULL)) == NULL) {
        fail(error, error_size, "cannot read the UI pack");
        goto done;
    }
    font->pack_count = game_font_xpr_texture_count(pack, pack_size);
    if (font->pack_count > GAME_FONT_PACK_TEXTURES) font->pack_count = GAME_FONT_PACK_TEXTURES;
    for (i = 0u; i < font->pack_count; ++i) {
        if (!game_font_xpr_texture(pack, pack_size, i, &font->pack[i])) {
            font->pack_count = i;
            break;
        }
    }
    if (font->pack_count < 2u || font->pack[0].width != GAME_FONT_PAGE_WIDTH ||
        font->pack[0].height != GAME_FONT_PAGE0_HEIGHT || font->pack[1].width != GAME_FONT_PAGE_WIDTH ||
        font->pack[1].height != GAME_FONT_PAGE1_HEIGHT) {
        fail(error, error_size, "the UI pack has no font pages");
        goto done;
    }
    font->atlas.width = GAME_FONT_PAGE_WIDTH;
    font->atlas.height = GAME_FONT_PAGE0_HEIGHT + GAME_FONT_PAGE1_HEIGHT;
    font->atlas.rgba = malloc((size_t)font->atlas.width * font->atlas.height * 4u);
    if (font->atlas.rgba == NULL) {
        fail(error, error_size, "out of memory");
        goto done;
    }
    memcpy(font->atlas.rgba, font->pack[0].rgba, (size_t)GAME_FONT_PAGE_WIDTH * GAME_FONT_PAGE0_HEIGHT * 4u);
    memcpy(font->atlas.rgba + (size_t)GAME_FONT_PAGE_WIDTH * GAME_FONT_PAGE0_HEIGHT * 4u, font->pack[1].rgba,
           (size_t)GAME_FONT_PAGE_WIDTH * GAME_FONT_PAGE1_HEIGHT * 4u);
    game_font_build_glyphs(character_map, font->sprites, GAME_FONT_SPRITE_COUNT, font->glyphs);
    ok = true;
done:
    free(table);
    free(xbe);
    free(pack);
    if (!ok) game_font_free(font);
    return ok;
}
