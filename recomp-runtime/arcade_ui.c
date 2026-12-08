/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Arcade mode's overlay screens; see arcade_ui.h. Freestanding: no C
   library calls, so the browser preview compiles this file unchanged. */
#include "arcade_ui.h"

#include <stddef.h>

/* ---- Look ------------------------------------------------------------------ */

/* The game's menus are bright and airy: white panels washing into sea
   green, deep blue lettering outlines, coral for what is selected. */
#define WHITE 0xFFFFFFFFu
#define INK 0xFF0B3C78u
#define INK_SOFT 0xC00B3C78u
#define AQUA 0xFF22B4E6u
#define SEA 0xFF0E8FC4u
#define CORAL 0xFFFF5C8Au
#define GOLD 0xFFFFC933u
#define GREY 0xFF9AA8B8u
#define PANEL_TOP 0xEEFFFFFFu
#define PANEL_BOTTOM 0xE6C9EEF8u
#define DIM 0xB0031A33u
#define SHADE 0x55001020u
#define NONE 0x00000000u

enum { FPS = 60 };

static const float SCREEN_W = 640.0f;
static const float SCREEN_H = 480.0f;

/* ---- Strings and numbers ------------------------------------------------------- */

typedef struct Line {
    char text[96];
    unsigned length;
} Line;

static void line_clear(Line *line)
{
    line->length = 0u;
    line->text[0] = '\0';
}

static Line *put(Line *line, const char *text)
{
    while (text != NULL && *text != '\0' && line->length + 1u < sizeof line->text) {
        line->text[line->length++] = *text++;
    }
    line->text[line->length] = '\0';
    return line;
}

static Line *put_number(Line *line, uint32_t value)
{
    char digits[16];
    arcade_ui_format_number(digits, value);
    return put(line, digits);
}

static Line *put_plain(Line *line, uint32_t value)
{
    char digits[12];
    unsigned n = 0u;
    do {
        digits[n++] = (char)('0' + value % 10u);
        value /= 10u;
    } while (value != 0u && n < sizeof digits);
    char out[12];
    for (unsigned i = 0u; i < n; ++i) out[i] = digits[n - 1u - i];
    out[n] = '\0';
    return put(line, out);
}

unsigned arcade_ui_format_number(char *out, uint32_t value)
{
    char reversed[16];
    unsigned n = 0u, group = 0u;
    do {
        if (group == 3u) {
            reversed[n++] = ',';
            group = 0u;
        }
        reversed[n++] = (char)('0' + value % 10u);
        value /= 10u;
        ++group;
    } while (value != 0u);
    for (unsigned i = 0u; i < n; ++i) out[i] = reversed[n - 1u - i];
    out[n] = '\0';
    return n;
}

const char *arcade_ui_girl_name(uint8_t girl)
{
    static const char *const names[ARCADE_GIRLS] = {
        "Tina", "Kasumi", "Helena", "Leifang", "Ayane", "Hitomi", "Lisa", "Christie"};
    return girl < ARCADE_GIRLS ? names[girl] : "";
}

/* Stand-in colours for portraits until the game's own are mapped. */
static uint32_t girl_color(uint8_t girl)
{
    static const uint32_t colors[ARCADE_GIRLS] = {
        0xFFF29B38u, 0xFFFF7FAEu, 0xFFA486F0u, 0xFF4FC7A2u,
        0xFFB565DDu, 0xFFFFB04Cu, 0xFF62B4FFu, 0xFF8E96A3u};
    return girl < ARCADE_GIRLS ? colors[girl] : GREY;
}

/* ---- Motion ---------------------------------------------------------------------- */

static bool blink(uint32_t frame, uint32_t period)
{
    return (frame / period) % 2u == 0u;
}

/* 0 before `start`, 1 after `start + length`, eased between. */
static float ease(uint32_t frame, uint32_t start, uint32_t length)
{
    if (frame <= start) return 0.0f;
    if (frame >= start + length) return 1.0f;
    const float t = (float)(frame - start) / (float)length;
    return t * t * (3.0f - 2.0f * t);
}

/* 0..1..0 once every `period` frames. */
static float pulse(uint32_t frame, uint32_t period)
{
    const float t = (float)(frame % period) / (float)period;
    return t < 0.5f ? t * 2.0f : 2.0f - t * 2.0f;
}

static uint32_t with_alpha(uint32_t argb, float alpha)
{
    if (alpha < 0.0f) alpha = 0.0f;
    if (alpha > 1.0f) alpha = 1.0f;
    const uint32_t a = (uint32_t)((float)(argb >> 24) * alpha + 0.5f);
    return (a << 24) | (argb & 0x00FFFFFFu);
}

static uint32_t count_up(uint32_t value, uint32_t frame, uint32_t start, uint32_t length)
{
    const float t = ease(frame, start, length);
    return t >= 1.0f ? value : (uint32_t)((float)value * t);
}

/* ---- Pieces ------------------------------------------------------------------------ */

static void text(RecompCanvas *c, float x, float y, float size, RecompCanvasAlign align, uint32_t color,
    const char *s)
{
    recomp_canvas_text_at(c, x, y, size, align, RECOMP_CANVAS_FONT_BODY, color, INK_SOFT, s);
}

static void heading(RecompCanvas *c, float x, float y, float size, RecompCanvasAlign align, uint32_t color,
    const char *s)
{
    recomp_canvas_text_at(c, x, y, size, align, RECOMP_CANVAS_FONT_DISPLAY, color, INK, s);
}

/* Dark text on a light panel, no outline. */
static void ink(RecompCanvas *c, float x, float y, float size, RecompCanvasAlign align, uint32_t color,
    const char *s)
{
    recomp_canvas_text_at(c, x, y, size, align, RECOMP_CANVAS_FONT_BODY, color, NONE, s);
}

static void panel(RecompCanvas *c, float x, float y, float w, float h, float alpha)
{
    recomp_canvas_panel(c, x, y, w, h, 14.0f, with_alpha(PANEL_TOP, alpha), with_alpha(PANEL_BOTTOM, alpha));
}

/* A strip across the whole window, sea blue fading at its ends. */
static void banner(RecompCanvas *c, float y, float h, uint32_t top, uint32_t bottom, float alpha)
{
    RecompCanvasItem *strip = recomp_canvas_fill(c, 0.0f, y, SCREEN_W, h, 0.0f, with_alpha(top, alpha),
        with_alpha(bottom, alpha));
    if (strip != NULL) strip->flags |= RECOMP_CANVAS_FULL_WIDTH;
    RecompCanvasItem *edge = recomp_canvas_fill(c, 0.0f, y, SCREEN_W, 2.0f, 0.0f, with_alpha(WHITE, alpha * 0.9f),
        with_alpha(WHITE, alpha * 0.9f));
    if (edge != NULL) edge->flags |= RECOMP_CANVAS_FULL_WIDTH;
    edge = recomp_canvas_fill(c, 0.0f, y + h - 2.0f, SCREEN_W, 2.0f, 0.0f, with_alpha(WHITE, alpha * 0.9f),
        with_alpha(WHITE, alpha * 0.9f));
    if (edge != NULL) edge->flags |= RECOMP_CANVAS_FULL_WIDTH;
}

static void dim(RecompCanvas *c, float alpha)
{
    RecompCanvasItem *item = recomp_canvas_fill(c, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0.0f, with_alpha(DIM, alpha),
        with_alpha(0xD0021226u, alpha));
    if (item != NULL) item->flags |= RECOMP_CANVAS_FULL_WIDTH;
}

static void portrait(RecompCanvas *c, uint8_t girl, float x, float y, float size)
{
    char initial[2] = {arcade_ui_girl_name(girl)[0], '\0'};
    recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_GIRL, girl, x, y, size, size, girl_color(girl), initial);
}

/* Credits, bottom right; the coin count towards the next credit when a
   credit costs more than one coin. */
static void credits(RecompCanvas *c, const ArcadeUiView *v)
{
    Line line;
    line_clear(&line);
    if (v->free_play) {
        put(&line, "FREE PLAY");
    } else {
        put_plain(put(&line, "CREDIT "), v->credits);
        if (v->coins_per_credit > 1u && v->coins != 0u) {
            put(put_plain(put(put_plain(put(&line, "  ("), v->coins), "/"), v->coins_per_credit), ")");
        }
    }
    text(c, SCREEN_W - 18.0f, SCREEN_H - 26.0f, 15.0f, RECOMP_CANVAS_RIGHT, WHITE, line.text);
}

static bool has_credit(const ArcadeUiView *v)
{
    return v->free_play || v->credits != 0u;
}

/* INSERT COIN or PUSH START, blinking, centred at y. */
static void coin_prompt(RecompCanvas *c, const ArcadeUiView *v, float y, float size)
{
    if (!blink(v->frame, 36u)) return;
    heading(c, SCREEN_W * 0.5f, y, size, RECOMP_CANVAS_CENTER, has_credit(v) ? GOLD : WHITE,
        has_credit(v) ? "PUSH START" : "INSERT COIN");
}

static void score_line(RecompCanvas *c, float x, float y, float size, RecompCanvasAlign align, const char *label,
    uint32_t value, uint32_t color)
{
    Line line;
    line_clear(&line);
    put_number(put(put(&line, label), "  "), value);
    text(c, x, y, size, align, color, line.text);
}

static void team_name(Line *line, uint8_t girl, uint8_t partner)
{
    put(put(put(line, arcade_ui_girl_name(girl)), " & "), arcade_ui_girl_name(partner));
}

/* ---- Attract ---------------------------------------------------------------------- */

static void draw_title(RecompCanvas *c, const ArcadeUiView *v)
{
    /* The island flies around behind with the game's own logo; only the
       coin prompt blinks at the bottom centre, with nothing behind it. */
    coin_prompt(c, v, SCREEN_H - 62.0f, 26.0f);
}

static void draw_high_scores(RecompCanvas *c, const ArcadeUiView *v)
{
    dim(c, ease(v->frame, 0u, 20u));
    const float in = ease(v->frame, 6u, 24u);
    const float x = 40.0f, y = 34.0f + (1.0f - in) * 30.0f, w = 560.0f, h = 386.0f;
    panel(c, x, y, w, h, in);
    heading(c, SCREEN_W * 0.5f, y - 18.0f, 34.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "HIGH SCORES");

    const float top = y + 34.0f, row_h = 33.0f;
    ink(c, x + 34.0f, top - 4.0f, 12.0f, RECOMP_CANVAS_CENTER, with_alpha(SEA, in), "RANK");
    ink(c, x + 74.0f, top - 4.0f, 12.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, in), "NAME");
    ink(c, x + 140.0f, top - 4.0f, 12.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, in), "PLAYER & PARTNER");
    ink(c, x + 398.0f, top - 4.0f, 12.0f, RECOMP_CANVAS_CENTER, with_alpha(SEA, in), "ROUNDS");
    ink(c, x + w - 24.0f, top - 4.0f, 12.0f, RECOMP_CANVAS_RIGHT, with_alpha(SEA, in), "SCORE");

    const unsigned count = v->scores != NULL ? v->scores->count : 0u;
    for (unsigned i = 0u; i < ARCADE_HIGH_SCORES; ++i) {
        const float a = ease(v->frame, 20u + i * 5u, 18u);
        const float ry = top + 14.0f + (float)i * row_h, rx = x + 14.0f + (1.0f - a) * 40.0f;
        const bool lit = (int)i == v->highlight;
        const uint32_t base = i == 0u ? 0xFFFFF1C2u : (i % 2u == 0u ? 0x90FFFFFFu : 0x40FFFFFFu);
        recomp_canvas_fill(c, rx, ry, w - 28.0f, row_h - 4.0f, 8.0f, with_alpha(base, a),
            with_alpha(i == 0u ? 0xFFFFE08Au : base, a));
        if (lit) recomp_canvas_frame(c, rx, ry, w - 28.0f, row_h - 4.0f, 8.0f, 2.5f,
                with_alpha(CORAL, a * (0.5f + 0.5f * pulse(v->frame, 40u))));
        Line line;
        line_clear(&line);
        put_plain(&line, i + 1u);
        const uint32_t rank_color = i == 0u ? 0xFFD08A00u : (i < 3u ? SEA : INK);
        ink(c, rx + 20.0f, ry + 5.0f, 19.0f, RECOMP_CANVAS_CENTER, with_alpha(rank_color, a), line.text);
        if (i >= count) {
            ink(c, rx + 60.0f, ry + 6.0f, 17.0f, RECOMP_CANVAS_LEFT, with_alpha(GREY, a), "- - -");
            continue;
        }
        const ArcadeHighScore *e = &v->scores->entry[i];
        ink(c, rx + 60.0f, ry + 5.0f, 19.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), e->name);
        portrait(c, e->girl, rx + 124.0f, ry + 2.0f, 24.0f);
        portrait(c, e->partner, rx + 144.0f, ry + 2.0f, 24.0f);
        line_clear(&line);
        team_name(&line, e->girl, e->partner);
        ink(c, rx + 176.0f, ry + 7.0f, 15.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), line.text);
        line_clear(&line);
        if (e->rounds_cleared >= ARCADE_ROUNDS) {
            put(&line, "ALL");
        } else {
            put_plain(put(put_plain(&line, e->rounds_cleared), "/"), ARCADE_ROUNDS);
        }
        ink(c, rx + 384.0f, ry + 7.0f, 15.0f, RECOMP_CANVAS_CENTER,
            with_alpha(e->rounds_cleared >= ARCADE_ROUNDS ? CORAL : INK, a), line.text);
        line_clear(&line);
        put_number(&line, e->score);
        ink(c, rx + w - 40.0f, ry + 5.0f, 19.0f, RECOMP_CANVAS_RIGHT, with_alpha(INK, a), line.text);
    }
    coin_prompt(c, v, SCREEN_H - 44.0f, 20.0f);
    credits(c, v);
}

static void draw_unlocks(RecompCanvas *c, const ArcadeUiView *v)
{
    dim(c, ease(v->frame, 0u, 20u));
    const float in = ease(v->frame, 6u, 24u);
    const uint8_t girl = v->unlock_girl < ARCADE_GIRLS ? v->unlock_girl : 0u;
    const float x = 40.0f, y = 70.0f, w = 560.0f, h = 350.0f;

    /* The suits she can wear, in item order. */
    /* The suits she owns first, then the ones still locked, each in item order. */
    uint16_t suits[ARCADE_SUIT_END];
    unsigned total = 0u, owned = 0u;
    for (int pass = 0; pass < 2; ++pass) {
        for (uint16_t id = 1u; id < ARCADE_SUIT_END; ++id) {
            if (v->catalog == NULL || (v->catalog->wear[id] & (1u << girl)) == 0u) continue;
            const bool has = v->wardrobe != NULL && (v->wardrobe->owned[id] & (1u << girl)) != 0u;
            if (has != (pass == 0)) continue;
            suits[total++] = id;
            if (has) ++owned;
        }
    }

    portrait(c, girl, x + 8.0f, 14.0f, 48.0f);
    Line line;
    line_clear(&line);
    put(&line, arcade_ui_girl_name(girl));
    heading(c, x + 66.0f, 14.0f, 30.0f, RECOMP_CANVAS_LEFT, with_alpha(WHITE, in), line.text);
    text(c, x + 68.0f, 46.0f, 14.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFFBFEAFFu, in), "SWIMSUIT COLLECTION");
    line_clear(&line);
    put_plain(put(put_plain(&line, owned), " / "), total);
    heading(c, x + w - 8.0f, 22.0f, 28.0f, RECOMP_CANVAS_RIGHT, with_alpha(GOLD, in), line.text);

    panel(c, x, y, w, h, in);
    /* Eight tiles a row, scrolling up after a pause so the whole grid,
       several hundred suits included, passes in about ten seconds. */
    const unsigned columns = 8u;
    const float tile_w = 60.0f, tile_h = 62.0f, gap = 6.0f;
    const float grid_x = x + (w - ((float)columns * tile_w + (float)(columns - 1u) * gap)) * 0.5f;
    const unsigned rows = (total + columns - 1u) / columns;
    const float content = (float)rows * (tile_h + gap) - gap, view = h - 24.0f;
    float scroll = 0.0f;
    if (content > view) {
        float speed = (content - view) / 540.0f;
        if (speed < 0.35f) speed = 0.35f;
        const float t = v->frame > 90u ? (float)(v->frame - 90u) * speed : 0.0f;
        scroll = t < content - view ? t : content - view;
    }
    recomp_canvas_clip(c, x + 4.0f, y + 12.0f, w - 8.0f, view);
    for (unsigned i = 0u; i < total; ++i) {
        const float tx = grid_x + (float)(i % columns) * (tile_w + gap);
        const float ty = y + 12.0f + (float)(i / columns) * (tile_h + gap) - scroll;
        if (ty + tile_h < y || ty > y + h) continue;
        const uint16_t id = suits[i];
        const bool has = v->wardrobe != NULL && (v->wardrobe->owned[id] & (1u << girl)) != 0u;
        recomp_canvas_fill(c, tx, ty, tile_w, tile_h, 9.0f, with_alpha(has ? 0xFFFFFFFFu : 0x80C3D3E0u, in),
            with_alpha(has ? 0xFFE3F6FCu : 0x80A9BCCBu, in));
        if (has) {
            recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_SUIT, id, tx + 11.0f, ty + 4.0f, 38.0f, 38.0f,
                with_alpha(0xFF000000u | ((uint32_t)id * 2654435761u >> 8), in), NULL);
        } else {
            recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_LOCKED, id, tx + 11.0f, ty + 4.0f, 38.0f, 38.0f,
                with_alpha(0xFF8899AAu, in), "?");
        }
        line_clear(&line);
        put_plain(put(&line, "No."), id);
        ink(c, tx + tile_w * 0.5f, ty + 45.0f, 11.0f, RECOMP_CANVAS_CENTER, with_alpha(has ? INK : 0xFF6A7C8Cu, in),
            line.text);
    }
    recomp_canvas_clip_end(c);
    if (total == 0u) ink(c, SCREEN_W * 0.5f, y + h * 0.5f - 10.0f, 18.0f, RECOMP_CANVAS_CENTER, GREY, "NO SWIMSUITS");
    coin_prompt(c, v, SCREEN_H - 44.0f, 20.0f);
    credits(c, v);
}

/* ---- Team select ------------------------------------------------------------------- */

static void countdown_ring(RecompCanvas *c, float cx, float cy, float r, uint8_t left, uint8_t total,
    uint32_t frame)
{
    recomp_canvas_arc(c, cx, cy, r + 3.0f, 0.0f, 1.0f, 0x66001830u);
    recomp_canvas_arc(c, cx, cy, r, 0.0f, 1.0f, 0xEEFFFFFFu);
    const float part = total != 0u ? (float)left / (float)total : 0.0f;
    const bool hurry = left <= 3u;
    recomp_canvas_arc(c, cx, cy, r - 2.0f, r * 0.22f, part, hurry ? CORAL : AQUA);
    Line line;
    line_clear(&line);
    put_plain(&line, left);
    const float size = r * (hurry ? 1.05f + 0.15f * pulse(frame, 60u) : 1.05f);
    recomp_canvas_text_at(c, cx, cy - size * 0.52f, size, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
        hurry ? CORAL : INK, NONE, line.text);
}

const char *arcade_ui_stat_name(unsigned stat)
{
    static const char *const names[ARCADE_UI_STATS] = {"Power", "Serve", "Reach", "Speed"};
    return stat < ARCADE_UI_STATS ? names[stat] : "";
}

void arcade_ui_profile_extremes(const uint8_t rating[ARCADE_UI_STATS], unsigned *best, unsigned *worst)
{
    unsigned hi = 0u, lo = 0u;
    for (unsigned i = 1u; i < ARCADE_UI_STATS; ++i) {
        if (rating[i] > rating[hi]) hi = i;
        if (rating[i] < rating[lo]) lo = i;
    }
    *best = hi;
    *worst = lo;
}

/* The girl under the cursor: four rating bars, then her best and worst. */
static void draw_profile(RecompCanvas *c, const ArcadeUiView *v)
{
    const float in = ease(v->frame, 10u, 24u);
    const float x = 436.0f + (1.0f - in) * 220.0f, y = 92.0f, w = 188.0f, h = 206.0f;
    panel(c, x, y, w, h, 1.0f);
    ink(c, x + 16.0f, y + 12.0f, 12.0f, RECOMP_CANVAS_LEFT, SEA, "PROFILE");
    ink(c, x + w - 16.0f, y + 10.0f, 15.0f, RECOMP_CANVAS_RIGHT, INK, arcade_ui_girl_name(v->cursor));
    const float bar_x = x + 78.0f, seg_w = 8.8f, seg_gap = 1.6f;
    for (unsigned s = 0u; s < ARCADE_UI_STATS; ++s) {
        const float ry = y + 40.0f + (float)s * 30.0f;
        ink(c, x + 16.0f, ry, 13.0f, RECOMP_CANVAS_LEFT, INK, arcade_ui_stat_name(s));
        const uint8_t r = v->rating[s] > 10u ? 10u : v->rating[s];
        /* Bars fill in as the profile slides in. */
        const unsigned lit = v->ratings_known ? (unsigned)((float)r * ease(v->frame, 20u + s * 4u, 20u) + 0.5f) : 0u;
        for (unsigned k = 0u; k < 10u; ++k) {
            const uint32_t on = k < 4u ? AQUA : (k < 7u ? 0xFF3CC88Cu : (k < 9u ? GOLD : CORAL));
            recomp_canvas_fill(c, bar_x + (float)k * (seg_w + seg_gap), ry + 2.0f, seg_w, 11.0f, 2.0f,
                k < lit ? on : 0x33001830u, k < lit ? on : 0x33001830u);
        }
        if (!v->ratings_known) ink(c, bar_x + 52.0f, ry, 13.0f, RECOMP_CANVAS_CENTER, GREY, "?");
    }
    recomp_canvas_fill(c, x + 14.0f, y + 164.0f, w - 28.0f, 1.5f, 0.0f, 0x6022B4E6u, 0x6022B4E6u);
    if (v->ratings_known) {
        unsigned best, worst;
        arcade_ui_profile_extremes(v->rating, &best, &worst);
        Line line;
        line_clear(&line);
        put(put(&line, "Strong: "), arcade_ui_stat_name(best));
        ink(c, x + 16.0f, y + 170.0f, 12.0f, RECOMP_CANVAS_LEFT, 0xFF1E7F4Fu, line.text);
        line_clear(&line);
        put(put(&line, "Weak: "), arcade_ui_stat_name(worst));
        ink(c, x + 16.0f, y + 186.0f, 12.0f, RECOMP_CANVAS_LEFT, CORAL, line.text);
    } else {
        ink(c, x + 16.0f, y + 176.0f, 12.0f, RECOMP_CANVAS_LEFT, GREY, "Ratings to come");
    }
}

static void draw_pick(RecompCanvas *c, const ArcadeUiView *v, bool partner)
{
    /* The airplane window stays in view: a step badge top left, a timer
       top right, the row of girls along the bottom. */
    const float in = ease(v->frame, 0u, 24u);
    if (v->cover) {
        /* A summer sky over the sea in place of the menu behind. */
        RecompCanvasItem *sky = recomp_canvas_fill(c, 0.0f, 0.0f, SCREEN_W, 300.0f, 0.0f, 0xFF2A8FD8u, 0xFFBFE9FBu);
        if (sky != NULL) sky->flags |= RECOMP_CANVAS_FULL_WIDTH;
        RecompCanvasItem *sea = recomp_canvas_fill(c, 0.0f, 300.0f, SCREEN_W, 180.0f, 0.0f, 0xFF7FD6EEu, 0xFF0B5F8Fu);
        if (sea != NULL) sea->flags |= RECOMP_CANVAS_FULL_WIDTH;
    }
    recomp_canvas_fill(c, 16.0f - (1.0f - in) * 200.0f, 18.0f, 290.0f, 50.0f, 25.0f, 0xE0FFFFFFu, 0xE0CFF1FBu);
    recomp_canvas_arc(c, 41.0f - (1.0f - in) * 200.0f, 43.0f, 19.0f, 0.0f, 1.0f, partner ? CORAL : AQUA);
    heading(c, 41.0f - (1.0f - in) * 200.0f, 30.0f, 24.0f, RECOMP_CANVAS_CENTER, WHITE, partner ? "2" : "1");
    ink(c, 68.0f - (1.0f - in) * 200.0f, 24.0f, 12.0f, RECOMP_CANVAS_LEFT, SEA, partner ? "STEP 2 OF 2" : "STEP 1 OF 2");
    ink(c, 68.0f - (1.0f - in) * 200.0f, 38.0f, 20.0f, RECOMP_CANVAS_LEFT, INK,
        partner ? "CHOOSE YOUR PARTNER" : "CHOOSE YOUR GIRL");
    if (v->seconds_total != 0u) countdown_ring(c, SCREEN_W - 50.0f, 46.0f, 28.0f, v->seconds_left, v->seconds_total, v->frame);

    if (v->cursor < ARCADE_GIRLS) draw_profile(c, v);

    /* The girl under the cursor, large, above the row. */
    if (v->cursor < ARCADE_GIRLS) {
        heading(c, SCREEN_W * 0.5f, 292.0f, 46.0f, RECOMP_CANVAS_CENTER, WHITE, arcade_ui_girl_name(v->cursor));
        if (partner && v->girl < ARCADE_GIRLS) {
            Line line;
            line_clear(&line);
            put(put(&line, "with "), arcade_ui_girl_name(v->girl));
            text(c, SCREEN_W * 0.5f, 340.0f, 16.0f, RECOMP_CANVAS_CENTER, 0xFFFFE3EEu, line.text);
        }
    }

    const float card_w = 66.0f, card_h = 84.0f, gap = 8.0f;
    const float row_x = (SCREEN_W - (8.0f * card_w + 7.0f * gap)) * 0.5f;
    banner(c, 362.0f, 106.0f, 0x5022B4E6u, 0x900A5A90u, in);
    for (unsigned slot = 0u; slot < ARCADE_GIRLS; ++slot) {
        const uint8_t g = arcade_ui_pick_girl_at(slot);
        const float a = ease(v->frame, 6u + slot * 3u, 16u);
        const bool here = g == v->cursor, taken = partner && g == v->girl;
        const float lift = here ? 8.0f + 3.0f * pulse(v->frame, 50u) : 0.0f;
        const float cx = row_x + (float)slot * (card_w + gap), cy = 374.0f - lift + (1.0f - a) * 60.0f;
        recomp_canvas_fill(c, cx + 2.0f, cy + 4.0f, card_w, card_h, 10.0f, with_alpha(SHADE, a), with_alpha(SHADE, a));
        recomp_canvas_fill(c, cx, cy, card_w, card_h, 10.0f,
            with_alpha(here ? 0xFFFFFFFFu : (taken ? 0xA0B8C4D0u : 0xE8F4FBFFu), a),
            with_alpha(here ? 0xFFFFDCE8u : (taken ? 0xA097A8B8u : 0xE8C8EAF6u), a));
        portrait(c, g, cx + 7.0f, cy + 6.0f, card_w - 14.0f);
        ink(c, cx + card_w * 0.5f, cy + card_h - 22.0f, 12.0f, RECOMP_CANVAS_CENTER,
            with_alpha(taken ? 0xFF6A7C8Cu : INK, a), arcade_ui_girl_name(g));
        if (here) recomp_canvas_frame(c, cx - 2.0f, cy - 2.0f, card_w + 4.0f, card_h + 4.0f, 12.0f, 3.0f, CORAL);
        if (taken) {
            recomp_canvas_fill(c, cx + card_w - 30.0f, cy - 8.0f, 34.0f, 17.0f, 8.5f, AQUA, SEA);
            ink(c, cx + card_w - 13.0f, cy - 7.0f, 12.0f, RECOMP_CANVAS_CENTER, WHITE, "YOU");
        }
    }
    if (v->cursor < ARCADE_GIRLS) {
        const float ax = row_x + (float)arcade_ui_pick_slot_of(v->cursor) * (card_w + gap) + card_w * 0.5f;
        recomp_canvas_arrow(c, ax - 8.0f, 350.0f + 3.0f * pulse(v->frame, 50u), 16.0f, 10.0f, RECOMP_CANVAS_DOWN, CORAL);
    }
}

/* ---- Matches ---------------------------------------------------------------------- */

static void round_label(Line *line, uint8_t round)
{
    if (round + 1u >= ARCADE_ROUNDS) {
        put(line, "FINAL ROUND");
    } else {
        put_plain(put(line, "ROUND "), round + 1u);
    }
}

static void draw_round_intro(RecompCanvas *c, const ArcadeUiView *v)
{
    const float in = ease(v->frame, 0u, 18u);
    const float out = 1.0f - ease(v->frame, 150u, 20u);
    const float a = in * out;
    banner(c, 168.0f, 128.0f, 0xB022B4E6u, 0xD00A4F86u, a);
    Line line;
    line_clear(&line);
    round_label(&line, v->round);
    const float slide = (1.0f - ease(v->frame, 4u, 22u)) * 320.0f;
    heading(c, SCREEN_W * 0.5f - slide, 178.0f, 50.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), line.text);
    line_clear(&line);
    put(put_plain(put(&line, "FIRST TO "), v->points_to_win), " POINTS");
    text(c, SCREEN_W * 0.5f + slide, 234.0f, 18.0f, RECOMP_CANVAS_CENTER, with_alpha(GOLD, a), line.text);
    if (v->opponent[0] < ARCADE_GIRLS) {
        line_clear(&line);
        put(&line, "VS  ");
        team_name(&line, v->opponent[0], v->opponent[1]);
        text(c, SCREEN_W * 0.5f, 262.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), line.text);
    }
    /* Round pips along the top. */
    for (uint8_t r = 0u; r < ARCADE_ROUNDS; ++r) {
        const float px = SCREEN_W * 0.5f - 3.5f * 22.0f + (float)r * 22.0f;
        const uint32_t color = r < v->round ? GOLD : (r == v->round ? CORAL : 0x80FFFFFFu);
        recomp_canvas_arc(c, px, 150.0f, r == v->round ? 7.0f : 5.0f, 0.0f, 1.0f, with_alpha(color, a));
    }
}

static void draw_match(RecompCanvas *c, const ArcadeUiView *v)
{
    /* The game shows the match score itself: the run's score sits at the
       top centre and the round in the top right corner, with no backing. */
    Line line;
    line_clear(&line);
    put_number(&line, v->score);
    text(c, SCREEN_W * 0.5f, 10.0f, 18.0f, RECOMP_CANVAS_CENTER, WHITE, line.text);
    line_clear(&line);
    put_plain(put(put_plain(put(&line, "R"), v->round + 1u), "/"), ARCADE_ROUNDS);
    RecompCanvasItem *round = recomp_canvas_text_at(c, SCREEN_W - 16.0f, 10.0f, 16.0f, RECOMP_CANVAS_RIGHT,
        RECOMP_CANVAS_FONT_BODY, GOLD, INK_SOFT, line.text);
    if (round != NULL) round->flags |= RECOMP_CANVAS_ANCHOR_RIGHT;
}

static void draw_round_clear(RecompCanvas *c, const ArcadeUiView *v)
{
    const float in = ease(v->frame, 0u, 16u);
    banner(c, 70.0f, 70.0f, 0xC0FF7FA6u, 0xD0E8457Au, in);
    Line line;
    line_clear(&line);
    if (v->round + 1u >= ARCADE_ROUNDS) {
        put(&line, "ALL ROUNDS CLEAR!");
    } else {
        round_label(&line, v->round);
        put(&line, " CLEAR!");
    }
    const float pop = 1.0f + 0.25f * (1.0f - ease(v->frame, 0u, 14u));
    heading(c, SCREEN_W * 0.5f, 80.0f + (1.0f - pop) * 20.0f, 44.0f * pop, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in),
        line.text);

    const bool award = v->new_suit != ARCADE_NO_SUIT;
    const float pa = ease(v->frame, 20u, 20u);
    const float px = 150.0f, py = 168.0f, pw = 340.0f, ph = award ? 210.0f : 112.0f;
    panel(c, px, py, pw, ph, pa);
    ink(c, px + 28.0f, py + 22.0f, 17.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, pa), "PRIZE");
    line_clear(&line);
    put_number(put(&line, "+"), count_up(v->prize, v->frame, 30u, 50u));
    ink(c, px + pw - 28.0f, py + 18.0f, 24.0f, RECOMP_CANVAS_RIGHT, with_alpha(CORAL, pa), line.text);
    recomp_canvas_fill(c, px + 24.0f, py + 54.0f, pw - 48.0f, 1.5f, 0.0f, with_alpha(0x6022B4E6u, pa), with_alpha(0x6022B4E6u, pa));
    ink(c, px + 28.0f, py + 68.0f, 17.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, pa), "SCORE");
    line_clear(&line);
    const uint32_t before = v->score >= v->prize ? v->score - v->prize : 0u;
    put_number(&line, before + count_up(v->score - before, v->frame, 30u, 50u));
    ink(c, px + pw - 28.0f, py + 64.0f, 24.0f, RECOMP_CANVAS_RIGHT, with_alpha(INK, pa), line.text);
    if (award) {
        const float sa = ease(v->frame, 90u, 20u);
        const float sy = py + 112.0f;
        recomp_canvas_fill(c, px + 20.0f, sy, pw - 40.0f, 82.0f, 10.0f, with_alpha(0xFFFFF4D6u, sa), with_alpha(0xFFFFE4A3u, sa));
        recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_SUIT, v->new_suit, px + 32.0f, sy + 9.0f, 64.0f, 64.0f,
            with_alpha(0xFF000000u | ((uint32_t)v->new_suit * 2654435761u >> 8), sa), NULL);
        heading(c, px + 108.0f, sy + 12.0f, 22.0f, RECOMP_CANVAS_LEFT, with_alpha(GOLD, sa), "NEW SWIMSUIT!");
        line_clear(&line);
        put(put_plain(put(&line, "No."), v->new_suit), "  for ");
        team_name(&line, v->girl, v->partner);
        ink(c, px + 110.0f, sy + 46.0f, 14.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, sa), line.text);
    }
}

static void draw_continue(RecompCanvas *c, const ArcadeUiView *v)
{
    dim(c, 0.55f * ease(v->frame, 0u, 30u));
    const float in = ease(v->frame, 0u, 20u);
    heading(c, SCREEN_W * 0.5f, 92.0f, 52.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "CONTINUE?");
    countdown_ring(c, SCREEN_W * 0.5f, 232.0f, 74.0f * in + 1.0f, v->seconds_left, v->seconds_total, v->frame);
    coin_prompt(c, v, 330.0f, 30.0f);
    Line line;
    line_clear(&line);
    round_label(&line, v->round);
    put(&line, "   SCORE ");
    put_number(&line, v->score);
    text(c, SCREEN_W * 0.5f, 378.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFFDDF3FFu, in), line.text);
    credits(c, v);
}

/* ---- Bonus stages ---------------------------------------------------------------- */

static void bonus_banner(RecompCanvas *c, const ArcadeUiView *v, const char *name)
{
    const float in = ease(v->frame, 0u, 16u);
    banner(c, 50.0f, 74.0f, 0xC0FFC933u, 0xD0F08A1Fu, in);
    text(c, SCREEN_W * 0.5f, 56.0f, 15.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "BONUS STAGE");
    heading(c, SCREEN_W * 0.5f, 74.0f, 38.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), name);
}

static void value_row(RecompCanvas *c, float x, float w, float y, float a, const char *label, const char *value,
    uint32_t color, bool struck)
{
    ink(c, x + 28.0f, y + 4.0f, 17.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, a), label);
    ink(c, x + w - 28.0f, y, 24.0f, RECOMP_CANVAS_RIGHT, with_alpha(color, a), value);
    if (struck) recomp_canvas_fill(c, x + w - 110.0f, y + 13.0f, 84.0f, 2.0f, 0.0f, with_alpha(GREY, a), with_alpha(GREY, a));
}

static void draw_hopping(RecompCanvas *c, const ArcadeUiView *v)
{
    bonus_banner(c, v, "HOPPING");
    const float a = ease(v->frame, 16u, 20u);
    const float x = 150.0f, y = 156.0f, w = 340.0f, h = 236.0f;
    panel(c, x, y, w, h, a);
    Line line;
    line_clear(&line);
    put_number(&line, count_up(v->nice_points, v->frame, 30u, 40u));
    value_row(c, x, w, y + 18.0f, a, "NICE POINTS", line.text, INK, false);
    line_clear(&line);
    put_number(&line, v->fell ? 0u : count_up(v->clear_points, v->frame, 70u, 30u));
    value_row(c, x, w, y + 60.0f, ease(v->frame, 60u, 14u), "CLEAR POINTS", line.text, v->fell ? GREY : INK, v->fell);
    if (v->fell) {
        ink(c, x + 28.0f, y + 92.0f, 13.0f, RECOMP_CANVAS_LEFT, with_alpha(CORAL, ease(v->frame, 70u, 14u)),
            "FELL IN! NICE POINTS KEPT");
    }
    recomp_canvas_fill(c, x + 24.0f, y + 118.0f, w - 48.0f, 1.5f, 0.0f, with_alpha(0x6022B4E6u, a), with_alpha(0x6022B4E6u, a));
    const uint32_t bonus = v->nice_points + (v->fell ? 0u : v->clear_points);
    const float ta = ease(v->frame, 100u, 16u);
    line_clear(&line);
    put_number(put(&line, "+"), bonus);
    value_row(c, x, w, y + 130.0f, ta, "BONUS", line.text, CORAL, false);
    line_clear(&line);
    put_number(&line, v->score);
    value_row(c, x, w, y + 176.0f, ta, "SCORE", line.text, INK, false);
}

static const char *casino_name(uint8_t casino)
{
    return casino == ARCADE_UI_ROULETTE ? "ROULETTE" : "BLACKJACK";
}

static void draw_bet(RecompCanvas *c, const ArcadeUiView *v)
{
    bonus_banner(c, v, casino_name(v->casino));
    const float a = ease(v->frame, 16u, 20u);
    const float x = 140.0f, y = 150.0f, w = 360.0f, h = 248.0f;
    panel(c, x, y, w, h, a);
    ink(c, SCREEN_W * 0.5f, y + 18.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(SEA, a), "PLACE YOUR BET");
    Line line;
    line_clear(&line);
    put_number(&line, v->bet);
    const bool can_up = v->bet < v->score, can_down = v->bet > 0u;
    recomp_canvas_arrow(c, SCREEN_W * 0.5f - 12.0f, y + 48.0f, 24.0f, 14.0f, RECOMP_CANVAS_UP,
        with_alpha(can_up ? CORAL : 0x40000000u, a));
    recomp_canvas_text_at(c, SCREEN_W * 0.5f, y + 66.0f, 44.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
        with_alpha(INK, a), NONE, line.text);
    recomp_canvas_arrow(c, SCREEN_W * 0.5f - 12.0f, y + 118.0f, 24.0f, 14.0f, RECOMP_CANVAS_DOWN,
        with_alpha(can_down ? CORAL : 0x40000000u, a));
    /* How much of the score is on the table. */
    const float bar_x = x + 30.0f, bar_w = w - 60.0f, part = v->score != 0u ? (float)v->bet / (float)v->score : 0.0f;
    recomp_canvas_fill(c, bar_x, y + 148.0f, bar_w, 10.0f, 5.0f, with_alpha(0x40001830u, a), with_alpha(0x40001830u, a));
    recomp_canvas_fill(c, bar_x, y + 148.0f, bar_w * (part > 1.0f ? 1.0f : part), 10.0f, 5.0f, with_alpha(GOLD, a),
        with_alpha(0xFFF08A1Fu, a));
    line_clear(&line);
    put_number(put(&line, "MAX "), v->score);
    put(&line, "  (YOUR SCORE)");
    ink(c, SCREEN_W * 0.5f, y + 166.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(INK, a), line.text);
    recomp_canvas_fill(c, x + 30.0f, y + 194.0f, w - 60.0f, 30.0f, 15.0f, with_alpha(0xFFDFF7EAu, a), with_alpha(0xFFC6EFD9u, a));
    ink(c, SCREEN_W * 0.5f, y + 201.0f, 14.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF1E7F4Fu, a),
        "A LOSS NEVER COSTS YOUR SCORE");
    if (v->seconds_total != 0u) countdown_ring(c, x + w - 4.0f, y + 6.0f, 22.0f, v->seconds_left, v->seconds_total, v->frame);
}

static void draw_payout(RecompCanvas *c, const ArcadeUiView *v)
{
    bonus_banner(c, v, casino_name(v->casino));
    const float a = ease(v->frame, 10u, 20u);
    const bool won = v->payout != 0u;
    const float x = 150.0f, y = 160.0f, w = 340.0f, h = 200.0f;
    panel(c, x, y, w, h, a);
    heading(c, SCREEN_W * 0.5f, y + 18.0f, 40.0f, RECOMP_CANVAS_CENTER, with_alpha(won ? GOLD : WHITE, a),
        won ? "YOU WIN!" : "NO LUCK");
    Line line;
    line_clear(&line);
    if (won) {
        put_number(put(&line, "+"), count_up(v->payout, v->frame, 30u, 50u));
        ink(c, SCREEN_W * 0.5f, y + 76.0f, 34.0f, RECOMP_CANVAS_CENTER, with_alpha(CORAL, a), line.text);
    } else {
        ink(c, SCREEN_W * 0.5f, y + 84.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF1E7F4Fu, a), "YOUR SCORE IS SAFE");
    }
    line_clear(&line);
    put_number(&line, v->score);
    value_row(c, x, w, y + 140.0f, a, "SCORE", line.text, INK, false);
}

/* ---- The end of a run ------------------------------------------------------------ */

static void draw_name_entry(RecompCanvas *c, const ArcadeUiView *v)
{
    /* The run's girl stands on the beach behind: the top and bottom thirds
       only, the middle left clear. */
    const float in = ease(v->frame, 0u, 24u);
    banner(c, 26.0f, 66.0f, 0xB022B4E6u, 0xC00A4F86u, in);
    heading(c, SCREEN_W * 0.5f, 34.0f, 40.0f, RECOMP_CANVAS_CENTER, with_alpha(v->cleared ? GOLD : WHITE, in),
        v->cleared ? "CONGRATULATIONS!" : "GAME OVER");
    Line line;
    line_clear(&line);
    team_name(&line, v->girl, v->partner);
    text(c, SCREEN_W * 0.5f, 100.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), line.text);

    const float a = ease(v->frame, 20u, 24u);
    const float x = 70.0f, y = 300.0f, w = 500.0f, h = 140.0f;
    panel(c, x, y, w, h, a);
    line_clear(&line);
    put_plain(put(&line, "RANK "), (uint32_t)(v->rank + 1));
    heading(c, x + 24.0f, y + 14.0f, 28.0f, RECOMP_CANVAS_LEFT, with_alpha(CORAL, a), line.text);
    ink(c, x + 24.0f, y + 56.0f, 13.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, a), "SCORE");
    line_clear(&line);
    put_number(&line, v->score);
    ink(c, x + 24.0f, y + 72.0f, 26.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), line.text);
    ink(c, x + 24.0f, y + 110.0f, 12.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, a), "ENTER YOUR NAME");

    /* Three letter boxes; the one being set pulses, with arrows. */
    const float box = 56.0f, gap = 12.0f, bx = x + w - 3.0f * box - 2.0f * gap - 70.0f, by = y + 46.0f;
    for (unsigned i = 0u; i < ARCADE_NAME_LENGTH; ++i) {
        const bool here = v->name != NULL && !v->name->done && i == v->name->cursor;
        const float lx = bx + (float)i * (box + gap);
        recomp_canvas_fill(c, lx, by, box, box + 8.0f, 10.0f, with_alpha(here ? 0xFFFFFFFFu : 0xFFE9F7FCu, a),
            with_alpha(here ? 0xFFFFDCE8u : 0xFFCDEBF5u, a));
        if (here) recomp_canvas_frame(c, lx - 2.0f, by - 2.0f, box + 4.0f, box + 12.0f, 12.0f, 3.0f,
                with_alpha(CORAL, a * (0.55f + 0.45f * pulse(v->frame, 40u))));
        char letter[2] = {v->name != NULL ? v->name->name[i] : ' ', '\0'};
        if (letter[0] == ' ' || letter[0] == '\0') letter[0] = '_';
        recomp_canvas_text_at(c, lx + box * 0.5f, by + 8.0f, 44.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
            with_alpha(here ? CORAL : INK, a), NONE, letter);
        if (here) {
            recomp_canvas_arrow(c, lx + box * 0.5f - 9.0f, by - 18.0f, 18.0f, 11.0f, RECOMP_CANVAS_UP, with_alpha(CORAL, a));
            recomp_canvas_arrow(c, lx + box * 0.5f - 9.0f, by + box + 15.0f, 18.0f, 11.0f, RECOMP_CANVAS_DOWN,
                with_alpha(CORAL, a));
        }
    }
    if (v->seconds_total != 0u) countdown_ring(c, x + w - 34.0f, by + 32.0f, 24.0f, v->seconds_left, v->seconds_total, v->frame);
}

static void draw_game_over(RecompCanvas *c, const ArcadeUiView *v)
{
    const float in = ease(v->frame, 0u, 24u);
    dim(c, 0.4f * in);
    banner(c, 180.0f, 110.0f, 0xB0031A33u, 0xD0031A33u, in);
    heading(c, SCREEN_W * 0.5f, 192.0f, 52.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "GAME OVER");
    score_line(c, SCREEN_W * 0.5f, 252.0f, 18.0f, RECOMP_CANVAS_CENTER, "SCORE", v->score, with_alpha(GOLD, in));
    credits(c, v);
}

/* ---- Operator ----------------------------------------------------------------------- */

static void draw_operator(RecompCanvas *c, const ArcadeUiView *v)
{
    dim(c, 1.0f);
    const float x = 60.0f, y = 40.0f, w = 520.0f, h = 400.0f;
    panel(c, x, y, w, h, 1.0f);
    ink(c, SCREEN_W * 0.5f, y + 14.0f, 24.0f, RECOMP_CANVAS_CENTER, INK, "OPERATOR SETTINGS");
    static const char *const labels[ARCADE_UI_OP_ROWS] = {
        "COINS PER CREDIT", "FREE PLAY", "CONTINUE TIME", "SWIMSUITS PER ROUND",
        "RESET HIGH SCORES", "RESET UNLOCKS", "SAVE AND EXIT"};
    for (unsigned r = 0u; r < ARCADE_UI_OP_ROWS; ++r) {
        const float ry = y + 56.0f + (float)r * 34.0f + (r >= ARCADE_UI_OP_RESET_SCORES ? 12.0f : 0.0f);
        const bool here = r == v->cursor;
        if (here) recomp_canvas_fill(c, x + 16.0f, ry - 4.0f, w - 32.0f, 30.0f, 8.0f, 0xFFFFE3ECu, 0xFFFFCFDDu);
        ink(c, x + 34.0f, ry + 2.0f, 17.0f, RECOMP_CANVAS_LEFT, here ? CORAL : INK, labels[r]);
        Line line;
        line_clear(&line);
        if (v->config != NULL) {
            switch (r) {
            case ARCADE_UI_OP_COINS_PER_CREDIT: put_plain(&line, v->config->coins_per_credit); break;
            case ARCADE_UI_OP_FREE_PLAY: put(&line, v->config->free_play ? "ON" : "OFF"); break;
            case ARCADE_UI_OP_CONTINUE_SECONDS: put(put_plain(&line, v->config->continue_seconds), " SEC"); break;
            case ARCADE_UI_OP_SUITS_PER_ROUND: put_plain(&line, v->config->suits_per_round); break;
            default: break;
            }
        }
        if (line.length != 0u) {
            ink(c, x + w - 34.0f, ry + 2.0f, 17.0f, RECOMP_CANVAS_RIGHT, here ? CORAL : SEA, line.text);
            if (here) {
                recomp_canvas_arrow(c, x + w - 150.0f, ry + 5.0f, 9.0f, 12.0f, RECOMP_CANVAS_LEFT, CORAL);
                recomp_canvas_arrow(c, x + w - 30.0f, ry + 5.0f, 9.0f, 12.0f, RECOMP_CANVAS_RIGHT, CORAL);
            }
        }
    }
    const float by = y + h - 74.0f;
    recomp_canvas_fill(c, x + 16.0f, by, w - 32.0f, 56.0f, 8.0f, 0x30001830u, 0x30001830u);
    ink(c, x + 34.0f, by + 6.0f, 12.0f, RECOMP_CANVAS_LEFT, SEA, "BOOKKEEPING");
    Line line;
    line_clear(&line);
    put_plain(put(&line, "COINS "), v->total_coins);
    put_plain(put(&line, "     RUNS "), v->total_runs);
    put_plain(put(&line, "     CLEARS "), v->total_clears);
    ink(c, x + 34.0f, by + 26.0f, 17.0f, RECOMP_CANVAS_LEFT, INK, line.text);
    text(c, SCREEN_W * 0.5f, SCREEN_H - 30.0f, 13.0f, RECOMP_CANVAS_CENTER, WHITE,
        "STICK  UP/DOWN: CHOOSE    LEFT/RIGHT: CHANGE    START: OK");
}

/* ---- Transition --------------------------------------------------------------- */

/* Black over the whole window: fades in over 12 frames, then holds while
   the game loads behind it. */
static void draw_transition(RecompCanvas *c, const ArcadeUiView *v)
{
    const uint32_t black_now = with_alpha(0xFF000000u, ease(v->frame, 0u, 12u));
    RecompCanvasItem *black = recomp_canvas_fill(c, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0.0f, black_now, black_now);
    if (black != NULL) black->flags |= RECOMP_CANVAS_FULL_WIDTH;
}

/* ---- Entry points ---------------------------------------------------------------- */

void arcade_ui_view_init(ArcadeUiView *view)
{
    if (view == NULL) return;
    ArcadeUiView blank = {0};
    *view = blank;
    view->coins_per_credit = 1u;
    view->girl = view->partner = ARCADE_NO_GIRL;
    view->opponent[0] = view->opponent[1] = ARCADE_NO_GIRL;
    view->rank = -1;
    view->highlight = -1;
}

void arcade_ui_draw(const ArcadeUiView *view, RecompCanvas *canvas)
{
    recomp_canvas_clear(canvas);
    if (view == NULL || canvas == NULL) return;
    switch (view->screen) {
    case ARCADE_UI_TITLE: draw_title(canvas, view); break;
    case ARCADE_UI_HIGH_SCORES: draw_high_scores(canvas, view); break;
    case ARCADE_UI_UNLOCKS: draw_unlocks(canvas, view); break;
    case ARCADE_UI_PICK_GIRL: draw_pick(canvas, view, false); break;
    case ARCADE_UI_PICK_PARTNER: draw_pick(canvas, view, true); break;
    case ARCADE_UI_ROUND_INTRO: draw_round_intro(canvas, view); break;
    case ARCADE_UI_MATCH: draw_match(canvas, view); break;
    case ARCADE_UI_ROUND_CLEAR: draw_round_clear(canvas, view); break;
    case ARCADE_UI_CONTINUE: draw_continue(canvas, view); break;
    case ARCADE_UI_BONUS_HOPPING: draw_hopping(canvas, view); break;
    case ARCADE_UI_BONUS_BET: draw_bet(canvas, view); break;
    case ARCADE_UI_BONUS_PAYOUT: draw_payout(canvas, view); break;
    case ARCADE_UI_NAME_ENTRY: draw_name_entry(canvas, view); break;
    case ARCADE_UI_GAME_OVER: draw_game_over(canvas, view); break;
    case ARCADE_UI_OPERATOR: draw_operator(canvas, view); break;
    case ARCADE_UI_TRANSITION: draw_transition(canvas, view); break;
    default: break;
    }
}

static const uint8_t pick_order[ARCADE_GIRLS] = {1u, 5u, 2u, 3u, 7u, 6u, 0u, 4u};

uint8_t arcade_ui_pick_girl_at(unsigned slot)
{
    return pick_order[slot % ARCADE_GIRLS];
}

unsigned arcade_ui_pick_slot_of(uint8_t girl)
{
    for (unsigned slot = 0u; slot < ARCADE_GIRLS; ++slot) {
        if (pick_order[slot] == girl) return slot;
    }
    return 0u;
}

uint8_t arcade_ui_pick_move(uint8_t cursor, int step, uint8_t taken)
{
    if (cursor >= ARCADE_GIRLS) cursor = pick_order[0];
    if (step == 0) return cursor;
    const int dir = step > 0 ? 1 : -1;
    int at = (int)arcade_ui_pick_slot_of(cursor);
    for (int tries = 0; tries < ARCADE_GIRLS; ++tries) {
        at = (at + dir + ARCADE_GIRLS) % ARCADE_GIRLS;
        if (pick_order[at] != taken) return pick_order[at];
    }
    return cursor;
}

uint32_t arcade_ui_bet_step(uint32_t bet, int direction, uint32_t max)
{
    uint32_t step = max / 10u;
    step = (step + 500u) / 1000u * 1000u;
    if (step < 1000u) step = 1000u;
    if (bet > max) bet = max;
    if (direction > 0) return max - bet < step ? max : bet + step;
    if (direction < 0) return bet < step ? 0u : bet - step;
    return bet;
}
