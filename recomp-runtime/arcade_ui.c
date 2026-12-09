/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Arcade mode's overlay screens; see arcade_ui.h. Freestanding: no C
   library calls, so the browser preview compiles this file unchanged. */
#include "arcade_ui.h"
#include "arcade_qr.h"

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

/* A portrait of any shape: the top-centred part of the picture that fits
   the box (the user's own are 4:5, so a 4:5 box shows all of it). */
static void portrait_box(RecompCanvas *c, uint8_t girl, float x, float y, float w, float h, float alpha)
{
    char initial[2] = {arcade_ui_girl_name(girl)[0], '\0'};
    recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_GIRL, girl, x, y, w, h, with_alpha(girl_color(girl), alpha), initial);
}

static void portrait(RecompCanvas *c, uint8_t girl, float x, float y, float size)
{
    char initial[2] = {arcade_ui_girl_name(girl)[0], '\0'};
    recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_GIRL, girl, x, y, size, size, girl_color(girl), initial);
}

/* Credits, bottom right; the coin count towards the next credit when a
   credit costs more than one coin. */
static void credit_line(Line *line, const ArcadeUiView *v)
{
    line_clear(line);
    if (v->free_play) {
        put(line, "FREE PLAY");
    } else {
        put_plain(put(line, "CREDIT "), v->credits);
        if (v->coins_per_credit > 1u && v->coins != 0u) {
            put(put_plain(put(put_plain(put(line, "  ("), v->coins), "/"), v->coins_per_credit), ")");
        }
    }
}

static void credits(RecompCanvas *c, const ArcadeUiView *v)
{
    Line line;
    credit_line(&line, v);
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
        /* Names only: the attract loop shows no girls. */
        line_clear(&line);
        team_name(&line, e->girl, e->partner);
        ink(c, rx + 126.0f, ry + 7.0f, 15.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), line.text);
        line_clear(&line);
        const uint8_t total = e->rounds_total != 0u ? e->rounds_total : ARCADE_ROUNDS;
        if (e->rounds_cleared >= total) {
            put_plain(put(&line, "ALL "), total);
        } else {
            put_plain(put(put_plain(&line, e->rounds_cleared), "/"), total);
        }
        ink(c, rx + 384.0f, ry + 7.0f, 15.0f, RECOMP_CANVAS_CENTER,
            with_alpha(e->rounds_cleared >= total ? CORAL : INK, a), line.text);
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

    /* Only the suits she owns, in item order (the game's own), and a
       count of the ones still to win at the end. */
    uint16_t suits[ARCADE_SUIT_END];
    unsigned total = 0u, owned = 0u;
    for (uint16_t id = 1u; id < ARCADE_SUIT_END; ++id) {
        if (v->catalog == NULL || (v->catalog->wear[id] & (1u << girl)) == 0u) continue;
        ++total;
        if (v->wardrobe != NULL && (v->wardrobe->owned[id] & (1u << girl)) != 0u) suits[owned++] = id;
    }
    const unsigned missing = total - owned;

    /* Her name only: the attract loop shows no girls. */
    Line line;
    line_clear(&line);
    put(&line, arcade_ui_girl_name(girl));
    heading(c, x + 8.0f, 14.0f, 30.0f, RECOMP_CANVAS_LEFT, with_alpha(WHITE, in), line.text);
    text(c, x + 10.0f, 46.0f, 14.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFFBFEAFFu, in), "SWIMSUIT COLLECTION");
    line_clear(&line);
    put_plain(put(put_plain(&line, owned), " / "), total);
    heading(c, x + w - 8.0f, 22.0f, 28.0f, RECOMP_CANVAS_RIGHT, with_alpha(GOLD, in), line.text);

    panel(c, x, y, w, h, in);
    /* Eight tiles a row, scrolling up after a pause so the whole grid,
       several hundred suits included, passes in about ten seconds. */
    const unsigned columns = 8u;
    const float tile_w = 60.0f, tile_h = 62.0f, gap = 6.0f;
    const float grid_x = x + (w - ((float)columns * tile_w + (float)(columns - 1u) * gap)) * 0.5f;
    /* A strip under the last row tells how many are left, when any are. */
    const unsigned tiles = owned;
    const unsigned rows = (tiles + columns - 1u) / columns;
    const float more_h = missing != 0u ? 40.0f : 0.0f;
    const float content = (float)rows * (tile_h + gap) - gap + (rows != 0u && more_h > 0.0f ? gap : 0.0f) + more_h;
    const float view = h - 24.0f;
    float scroll = 0.0f;
    if (content > view) {
        float speed = (content - view) / 540.0f;
        if (speed < 0.35f) speed = 0.35f;
        const float t = v->frame > 90u ? (float)(v->frame - 90u) * speed : 0.0f;
        scroll = t < content - view ? t : content - view;
    }
    recomp_canvas_clip(c, x + 4.0f, y + 12.0f, w - 8.0f, view);
    for (unsigned i = 0u; i < tiles; ++i) {
        const float tx = grid_x + (float)(i % columns) * (tile_w + gap);
        const float ty = y + 12.0f + (float)(i / columns) * (tile_h + gap) - scroll;
        if (ty + tile_h < y || ty > y + h) continue;
        const uint16_t id = suits[i];
        recomp_canvas_fill(c, tx, ty, tile_w, tile_h, 9.0f, with_alpha(0xFFFFFFFFu, in), with_alpha(0xFFE3F6FCu, in));
        recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_SUIT, id, tx + 11.0f, ty + 4.0f, 38.0f, 38.0f,
            with_alpha(0xFF000000u | ((uint32_t)id * 2654435761u >> 8), in), NULL);
        /* Who unlocked it first: their name entry initials. */
        const char *by = v->unlocked_by != NULL ? v->unlocked_by[id] : NULL;
        const bool signed_by = by != NULL && by[0] != '\0';
        char initials[ARCADE_NAME_LENGTH + 1] = {0};
        for (unsigned k = 0u; signed_by && k < ARCADE_NAME_LENGTH; ++k) initials[k] = by[k];
        ink(c, tx + tile_w * 0.5f, ty + 44.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(signed_by ? INK : GREY, in),
            signed_by ? initials : "---");
    }
    if (missing != 0u) {
        const float my = y + 12.0f + (float)rows * (tile_h + gap) - scroll;
        const float mw = (float)columns * tile_w + (float)(columns - 1u) * gap;
        if (my < y + h) {
            recomp_canvas_fill(c, grid_x, my, mw, more_h, 9.0f, with_alpha(0x80C3D3E0u, in), with_alpha(0x80A9BCCBu, in));
            line_clear(&line);
            put(put_plain(&line, missing), " MORE TO UNLOCK");
            ink(c, grid_x + mw * 0.5f, my + 10.0f, 18.0f, RECOMP_CANVAS_CENTER, with_alpha(INK, in), line.text);
        }
    }
    recomp_canvas_clip_end(c);
    if (owned == 0u && missing == 0u) {
        ink(c, SCREEN_W * 0.5f, y + h * 0.5f - 10.0f, 18.0f, RECOMP_CANVAS_CENTER, GREY, "NO SWIMSUITS");
    }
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

/* True when the operator lets the player pick the run's length. */
static bool run_choice(const ArcadeUiView *v)
{
    const uint8_t m = v->runs_offered & ARCADE_RUN_ALL;
    return (m & (m - 1u)) != 0u;
}

/* The step badge the picks share, top left. */
static void step_badge(RecompCanvas *c, const ArcadeUiView *v, unsigned step, uint32_t color, const char *title)
{
    const float slide = (1.0f - ease(v->frame, 0u, 24u)) * 200.0f;
    char number[2] = {(char)('0' + step), '\0'};
    char steps[16] = "STEP 1 OF 2";
    steps[5] = number[0];
    steps[10] = run_choice(v) ? '3' : '2';
    recomp_canvas_fill(c, 16.0f - slide, 18.0f, 290.0f, 50.0f, 25.0f, 0xE0FFFFFFu, 0xE0CFF1FBu);
    recomp_canvas_arc(c, 41.0f - slide, 43.0f, 19.0f, 0.0f, 1.0f, color);
    heading(c, 41.0f - slide, 30.0f, 24.0f, RECOMP_CANVAS_CENTER, WHITE, number);
    ink(c, 68.0f - slide, 24.0f, 12.0f, RECOMP_CANVAS_LEFT, SEA, steps);
    ink(c, 68.0f - slide, 38.0f, 20.0f, RECOMP_CANVAS_LEFT, INK, title);
}

/* The run length, the last pick, over a beach scene: three tall columns,
   the team along the bottom. Lengths the operator does not offer are
   left out. */
static void draw_pick_run(RecompCanvas *c, const ArcadeUiView *v)
{
    static const uint8_t lengths[3] = {ARCADE_ROUNDS_SHORT, ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS};
    static const char *const names[3] = {"WEEKEND TRIP", "NORMAL VACATION", "EXTENDED STAY"};
    static const char *const minutes[3] = {"ABOUT 10 MIN", "ABOUT 20 MIN", "ABOUT 30 MIN"};
    const float in = ease(v->frame, 0u, 24u);
    step_badge(c, v, 3u, GOLD, "CHOOSE YOUR TRIP");
    if (v->seconds_total != 0u) countdown_ring(c, SCREEN_W - 50.0f, 46.0f, 28.0f, v->seconds_left, v->seconds_total, v->frame);

    unsigned offered[3], count = 0u;
    for (unsigned i = 0u; i < 3u; ++i) {
        if ((v->runs_offered & arcade_run_bit(lengths[i])) != 0u || v->cursor == lengths[i]) offered[count++] = i;
    }
    if (count == 0u) return;

    const float col_w = 176.0f, col_h = 262.0f, gap = 20.0f;
    const float row_x = (SCREEN_W - ((float)count * col_w + (float)(count - 1u) * gap)) * 0.5f;
    for (unsigned k = 0u; k < count; ++k) {
        const unsigned i = offered[k];
        const uint8_t rounds = lengths[i];
        const float a = ease(v->frame, 6u + k * 4u, 16u);
        const bool here = v->cursor == rounds;
        const float lift = here ? 6.0f + 3.0f * pulse(v->frame, 50u) : 0.0f;
        const float cx = row_x + (float)k * (col_w + gap), cy = 96.0f - lift + (1.0f - a) * 60.0f;
        const float mid = cx + col_w * 0.5f;
        recomp_canvas_fill(c, cx + 3.0f, cy + 5.0f, col_w, col_h, 14.0f, with_alpha(SHADE, a), with_alpha(SHADE, a));
        recomp_canvas_fill(c, cx, cy, col_w, col_h, 14.0f, with_alpha(here ? 0xF8FFFFFFu : 0xD8F4FBFFu, a),
            with_alpha(here ? 0xF8FFDCE8u : 0xD8C8EAF6u, a));
        /* A coloured head band carries the trip's name. */
        const uint32_t band = here ? CORAL : SEA;
        recomp_canvas_fill(c, cx, cy, col_w, 42.0f, 14.0f, with_alpha(band, a), with_alpha(band, a));
        recomp_canvas_fill(c, cx, cy + 28.0f, col_w, 14.0f, 0.0f, with_alpha(band, a), with_alpha(band, a));
        heading(c, mid, cy + 11.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), names[i]);

        Line line;
        line_clear(&line);
        put_plain(&line, rounds);
        heading(c, mid, cy + 54.0f, 64.0f, RECOMP_CANVAS_CENTER, with_alpha(here ? CORAL : AQUA, a), line.text);
        ink(c, mid, cy + 128.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(INK, a), "ROUNDS");
        ink(c, mid, cy + 152.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF3A5A7Au, a), minutes[i]);

        /* One pip a round, then what clearing them all wins. */
        const float pip = 16.0f, px = mid - pip * (float)(rounds - 1u) * 0.5f;
        for (uint8_t r = 1u; r <= rounds; ++r) {
            recomp_canvas_arc(c, px + pip * (float)(r - 1u), cy + 176.0f, 4.5f, 0.0f, 1.0f,
                with_alpha(r == rounds ? CORAL : AQUA, a));
        }
        const unsigned per_round = v->config != NULL && v->config->suits_per_round != 0u ? v->config->suits_per_round : 1u;
        recomp_canvas_fill(c, cx + 10.0f, cy + 196.0f, col_w - 20.0f, 50.0f, 9.0f, with_alpha(0xFFFFF1C2u, a),
            with_alpha(0xFFFFE08Au, a));
        ink(c, mid, cy + 202.0f, 11.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFFB07800u, a), "FULL CLEAR PRIZE");
        line_clear(&line);
        put(put_plain(&line, rounds * per_round), " SWIMSUITS");
        ink(c, mid, cy + 218.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(INK, a), line.text);
        if (here) {
            recomp_canvas_frame(c, cx - 2.0f, cy - 2.0f, col_w + 4.0f, col_h + 4.0f, 16.0f, 3.0f, CORAL);
            recomp_canvas_arrow(c, mid - 8.0f, cy + col_h + 10.0f + 3.0f * pulse(v->frame, 50u), 16.0f, 10.0f,
                RECOMP_CANVAS_UP, CORAL);
        }
    }

    /* The team going on the trip. */
    if (v->girl < ARCADE_GIRLS && v->partner < ARCADE_GIRLS) {
        const float y = 402.0f + (1.0f - in) * 40.0f;
        recomp_canvas_fill(c, SCREEN_W * 0.5f - 150.0f, y, 300.0f, 52.0f, 26.0f, with_alpha(0xE0FFFFFFu, in),
            with_alpha(0xE0CFF1FBu, in));
        portrait(c, v->girl, SCREEN_W * 0.5f - 142.0f, y + 6.0f, 40.0f);
        portrait(c, v->partner, SCREEN_W * 0.5f + 102.0f, y + 6.0f, 40.0f);
        Line line;
        line_clear(&line);
        team_name(&line, v->girl, v->partner);
        ink(c, SCREEN_W * 0.5f, y + 16.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(INK, in), line.text);
    }
}

/* A summer sky over the sea, full width. */
static void draw_backdrop(RecompCanvas *c)
{
    RecompCanvasItem *sky = recomp_canvas_fill(c, 0.0f, 0.0f, SCREEN_W, 300.0f, 0.0f, 0xFF2A8FD8u, 0xFFBFE9FBu);
    if (sky != NULL) sky->flags |= RECOMP_CANVAS_FULL_WIDTH;
    RecompCanvasItem *sea = recomp_canvas_fill(c, 0.0f, 300.0f, SCREEN_W, 180.0f, 0.0f, 0xFF7FD6EEu, 0xFF0B5F8Fu);
    if (sea != NULL) sea->flags |= RECOMP_CANVAS_FULL_WIDTH;
}

static void draw_pick(RecompCanvas *c, const ArcadeUiView *v, bool partner)
{
    /* The airplane window stays in view: a step badge top left, a timer
       top right, the row of girls along the bottom. */
    const float in = ease(v->frame, 0u, 24u);
    if (v->cover && !v->backdrop) draw_backdrop(c); /* in place of the menu behind */
    step_badge(c, v, partner ? 2u : 1u, partner ? CORAL : AQUA, partner ? "CHOOSE YOUR PARTNER" : "CHOOSE YOUR GIRL");
    if (v->seconds_total != 0u) countdown_ring(c, SCREEN_W - 50.0f, 46.0f, 28.0f, v->seconds_left, v->seconds_total, v->frame);

    if (v->cursor < ARCADE_GIRLS) draw_profile(c, v);

    /* The girl under the cursor, large: her whole 4:5 portrait filling the
       space left of the profile, her name across its foot. */
    if (v->cursor < ARCADE_GIRLS) {
        const float pa = ease(v->frame, 4u, 20u);
        const float pw = 200.0f, ph = 250.0f, px = 118.0f - (1.0f - pa) * 40.0f, py = 84.0f;
        recomp_canvas_fill(c, px + 5.0f, py + 7.0f, pw, ph, 18.0f, with_alpha(SHADE, pa), with_alpha(SHADE, pa));
        portrait_box(c, v->cursor, px, py, pw, ph, pa);
        recomp_canvas_frame(c, px - 2.0f, py - 2.0f, pw + 4.0f, ph + 4.0f, 20.0f, 3.0f,
            with_alpha(partner ? CORAL : AQUA, pa));
        const float mid = px + pw * 0.5f;
        heading(c, mid, py + ph - 58.0f, 40.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, pa),
            arcade_ui_girl_name(v->cursor));
        if (partner && v->girl < ARCADE_GIRLS) {
            Line line;
            line_clear(&line);
            put(put(&line, "with "), arcade_ui_girl_name(v->girl));
            text(c, mid, py + ph - 18.0f, 15.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFFFFE3EEu, pa), line.text);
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

/* The run's length; 0 (an older view) is the extended 8. */
static uint8_t run_rounds(const ArcadeUiView *v)
{
    return v->rounds != 0u && v->rounds <= ARCADE_ROUNDS ? v->rounds : ARCADE_ROUNDS;
}

static void round_label(Line *line, const ArcadeUiView *v, uint8_t round)
{
    if (round + 1u >= run_rounds(v)) {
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
    round_label(&line, v, v->round);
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
    for (uint8_t r = 0u; r < run_rounds(v); ++r) {
        const float px = SCREEN_W * 0.5f - (float)(run_rounds(v) - 1u) * 11.0f + (float)r * 22.0f;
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
    put_plain(put(put_plain(put(&line, "R"), v->round + 1u), "/"), run_rounds(v));
    RecompCanvasItem *round = recomp_canvas_text_at(c, SCREEN_W - 16.0f, 10.0f, 16.0f, RECOMP_CANVAS_RIGHT,
        RECOMP_CANVAS_FONT_BODY, GOLD, INK_SOFT, line.text);
    if (round != NULL) round->flags |= RECOMP_CANVAS_ANCHOR_RIGHT;
}

static void draw_round_clear(RecompCanvas *c, const ArcadeUiView *v)
{
    /* A strip over the game's own results score panel (measured at y
       292..366; its buttons below are masked): the girls' comment stays in
       view above and its subtitle line (y 422..442) below. */
    const float in = ease(v->frame, 0u, 16u);
    const float y = 286.0f, h = 86.0f;
    banner(c, y, h, 0xF0FF7FA6u, 0xF8E8457Au, in); /* opaque enough to hide the menu */
    Line line;
    line_clear(&line);
    if (v->round + 1u >= run_rounds(v)) {
        put(&line, "ALL ROUNDS CLEAR!");
    } else {
        round_label(&line, v, v->round);
        put(&line, " CLEAR!");
    }
    const float slide = (1.0f - ease(v->frame, 0u, 18u)) * 200.0f;
    heading(c, 24.0f - slide, y + 12.0f, 32.0f, RECOMP_CANVAS_LEFT, with_alpha(WHITE, in), line.text);

    const bool award = v->new_suit != ARCADE_NO_SUIT;
    if (award) {
        const float sa = ease(v->frame, 90u, 20u);
        recomp_canvas_sprite(c, RECOMP_CANVAS_SPRITE_SUIT, v->new_suit, 24.0f, y + 54.0f, 22.0f, 22.0f,
            with_alpha(0xFF000000u | ((uint32_t)v->new_suit * 2654435761u >> 8), sa), NULL);
        line_clear(&line);
        put(put_plain(put(&line, "NEW SWIMSUIT No."), v->new_suit), " for ");
        team_name(&line, v->girl, v->partner);
        text(c, 52.0f, y + 57.0f, 15.0f, RECOMP_CANVAS_LEFT, with_alpha(GOLD, sa), line.text);
    }

    const float pa = ease(v->frame, 20u, 20u);
    const float right = SCREEN_W - 24.0f;
    text(c, right - 150.0f, y + 18.0f, 13.0f, RECOMP_CANVAS_RIGHT, with_alpha(0xFFFFE3EEu, pa), "PRIZE");
    line_clear(&line);
    put_number(put(&line, "+"), count_up(v->prize, v->frame, 30u, 50u));
    heading(c, right, y + 12.0f, 24.0f, RECOMP_CANVAS_RIGHT, with_alpha(GOLD, pa), line.text);
    text(c, right - 150.0f, y + 52.0f, 13.0f, RECOMP_CANVAS_RIGHT, with_alpha(0xFFFFE3EEu, pa), "SCORE");
    line_clear(&line);
    const uint32_t before = v->score >= v->prize ? v->score - v->prize : 0u;
    put_number(&line, before + count_up(v->score - before, v->frame, 30u, 50u));
    heading(c, right, y + 46.0f, 24.0f, RECOMP_CANVAS_RIGHT, with_alpha(WHITE, pa), line.text);
}

static void draw_continue(RecompCanvas *c, const ArcadeUiView *v)
{
    if (v->over_results) {
        /* Above the results' score panel (y 292..366) and its comment. */
        const float in = ease(v->frame, 0u, 20u);
        banner(c, 18.0f, 112.0f, 0xC0102A4Au, 0xD0081830u, in);
        heading(c, 40.0f, 30.0f, 40.0f, RECOMP_CANVAS_LEFT, with_alpha(WHITE, in), "CONTINUE?");
        countdown_ring(c, SCREEN_W - 84.0f, 74.0f, 40.0f * in + 1.0f, v->seconds_left, v->seconds_total, v->frame);
        if (blink(v->frame, 36u)) {
            text(c, 42.0f, 84.0f, 20.0f, RECOMP_CANVAS_LEFT, has_credit(v) ? GOLD : WHITE,
                has_credit(v) ? "PUSH START" : "INSERT COIN");
        }
        credits(c, v);
        return;
    }
    dim(c, 0.55f * ease(v->frame, 0u, 30u));
    const float in = ease(v->frame, 0u, 20u);
    heading(c, SCREEN_W * 0.5f, 92.0f, 52.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "CONTINUE?");
    countdown_ring(c, SCREEN_W * 0.5f, 232.0f, 74.0f * in + 1.0f, v->seconds_left, v->seconds_total, v->frame);
    coin_prompt(c, v, 330.0f, 30.0f);
    Line line;
    line_clear(&line);
    round_label(&line, v, v->round);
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

/* The casino bonus: the run's score is the stake, all on one hand or
   split into three hands played in turn (cursor 0 or 1). */
static void draw_bet(RecompCanvas *c, const ArcadeUiView *v)
{
    bonus_banner(c, v, casino_name(v->casino));
    const float a = ease(v->frame, 16u, 20u);
    Line line;
    line_clear(&line);
    put_number(put(&line, "YOUR STAKE: YOUR SCORE  "), v->score);
    text(c, SCREEN_W * 0.5f, 158.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), line.text);

    static const char *const titles[2] = {"ALL ON ONE HAND", "SPLIT INTO THREE"};
    static const char *const notes[2] = {"One hand: win big or nothing", "Three hands, played in turn"};
    for (unsigned k = 0u; k < 2u; ++k) {
        const bool here = v->cursor == k;
        const float ca = ease(v->frame, 20u + k * 6u, 18u);
        const float w = 220.0f, h = 168.0f, x = k == 0u ? SCREEN_W * 0.5f - w - 14.0f : SCREEN_W * 0.5f + 14.0f;
        const float y = 190.0f - (here ? 6.0f + 2.0f * pulse(v->frame, 50u) : 0.0f) + (1.0f - ca) * 30.0f;
        recomp_canvas_fill(c, x + 3.0f, y + 5.0f, w, h, 14.0f, with_alpha(SHADE, ca), with_alpha(SHADE, ca));
        recomp_canvas_fill(c, x, y, w, h, 14.0f, with_alpha(here ? 0xFFFFFFFFu : 0xE8F4FBFFu, ca),
            with_alpha(here ? 0xFFFFE9C2u : 0xE8C8EAF6u, ca));
        recomp_canvas_fill(c, x, y, w, 36.0f, 14.0f, with_alpha(here ? CORAL : SEA, ca), with_alpha(here ? CORAL : SEA, ca));
        recomp_canvas_fill(c, x, y + 22.0f, w, 14.0f, 0.0f, with_alpha(here ? CORAL : SEA, ca),
            with_alpha(here ? CORAL : SEA, ca));
        heading(c, x + w * 0.5f, y + 8.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, ca), titles[k]);
        /* The stake of each hand, and chips for the hands. */
        const unsigned hands = k == 0u ? 1u : 3u;
        for (unsigned h_i = 0u; h_i < hands; ++h_i) {
            const float cx = x + w * 0.5f + ((float)h_i - (float)(hands - 1u) * 0.5f) * 34.0f;
            recomp_canvas_arc(c, cx, y + 62.0f, 13.0f, 0.0f, 1.0f, with_alpha(GOLD, ca));
            recomp_canvas_arc(c, cx, y + 62.0f, 9.0f, 2.0f, 1.0f, with_alpha(WHITE, ca));
        }
        line_clear(&line);
        put_number(&line, v->score / hands);
        if (hands > 1u) put(&line, " x3");
        recomp_canvas_text_at(c, x + w * 0.5f, y + 86.0f, 28.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
            with_alpha(INK, ca), NONE, line.text);
        ink(c, x + w * 0.5f, y + 128.0f, 12.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF3A5A7Au, ca), notes[k]);
        if (here) recomp_canvas_frame(c, x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, 16.0f, 3.0f, with_alpha(CORAL, ca));
    }
    recomp_canvas_fill(c, SCREEN_W * 0.5f - 160.0f, 384.0f, 320.0f, 30.0f, 15.0f, with_alpha(0xFFDFF7EAu, a),
        with_alpha(0xFFC6EFD9u, a));
    ink(c, SCREEN_W * 0.5f, 391.0f, 14.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF1E7F4Fu, a),
        "A LOSS NEVER COSTS YOUR SCORE");
    if (v->seconds_total != 0u) countdown_ring(c, SCREEN_W - 50.0f, 150.0f, 24.0f, v->seconds_left, v->seconds_total, v->frame);
}

/* One hand's result; with three hands, which one and the running total. */
static void draw_payout(RecompCanvas *c, const ArcadeUiView *v)
{
    bonus_banner(c, v, casino_name(v->casino));
    const float a = ease(v->frame, 10u, 20u);
    const bool won = v->payout != 0u;
    const unsigned hands = v->hands > 1u ? v->hands : 1u;
    const float x = 150.0f, y = 160.0f, w = 340.0f, h = hands > 1u ? 236.0f : 200.0f;
    panel(c, x, y, w, h, a);
    Line line;
    if (hands > 1u) {
        /* Hand pips: played ones filled, this one ringed. */
        for (unsigned k = 0u; k < hands; ++k) {
            const float px = SCREEN_W * 0.5f + ((float)k - (float)(hands - 1u) * 0.5f) * 26.0f;
            const bool played = k + 1u <= v->hand;
            recomp_canvas_arc(c, px, y - 14.0f, 8.0f, played ? 0.0f : 2.0f, 1.0f, with_alpha(played ? GOLD : WHITE, a));
            if (k + 1u == v->hand) recomp_canvas_arc(c, px, y - 14.0f, 12.0f, 2.0f, 1.0f, with_alpha(CORAL, a));
        }
        line_clear(&line);
        put_plain(put(put_plain(put(&line, "HAND "), v->hand), " / "), hands);
        ink(c, SCREEN_W * 0.5f, y + 10.0f, 14.0f, RECOMP_CANVAS_CENTER, with_alpha(SEA, a), line.text);
    }
    const float top = hands > 1u ? y + 14.0f : y;
    heading(c, SCREEN_W * 0.5f, top + 18.0f, 40.0f, RECOMP_CANVAS_CENTER, with_alpha(won ? GOLD : WHITE, a),
        won ? "YOU WIN!" : "NO LUCK");
    line_clear(&line);
    if (won) {
        put_number(put(&line, "+"), count_up(v->payout, v->frame, 30u, 50u));
        ink(c, SCREEN_W * 0.5f, top + 76.0f, 34.0f, RECOMP_CANVAS_CENTER, with_alpha(CORAL, a), line.text);
    } else {
        ink(c, SCREEN_W * 0.5f, top + 84.0f, 17.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF1E7F4Fu, a), "YOUR SCORE IS SAFE");
    }
    if (hands > 1u) {
        line_clear(&line);
        put_number(put(&line, "+"), v->bonus_total);
        value_row(c, x, w, top + 126.0f, a, "BONUS SO FAR", line.text, v->bonus_total != 0u ? CORAL : GREY, false);
    }
    line_clear(&line);
    put_number(&line, v->score);
    value_row(c, x, w, top + (hands > 1u ? 162.0f : 140.0f), a, "SCORE", line.text, INK, false);
}

/* ---- The end of a run ------------------------------------------------------------ */

static void draw_name_entry(RecompCanvas *c, const ArcadeUiView *v)
{
    /* The beach stays in view: outlined lettering at the top, one card
       low down, the middle left clear. */
    const float in = ease(v->frame, 0u, 24u);
    heading(c, SCREEN_W * 0.5f, 34.0f, 40.0f, RECOMP_CANVAS_CENTER, with_alpha(v->cleared ? GOLD : WHITE, in),
        v->cleared ? "CONGRATULATIONS!" : "GAME OVER");
    Line line;
    line_clear(&line);
    team_name(&line, v->girl, v->partner);
    text(c, SCREEN_W * 0.5f, 100.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), line.text);

    const float a = ease(v->frame, 20u, 24u);
    const float x = 70.0f, y = 300.0f, w = 500.0f, h = 140.0f;
    /* As light as the finale's recap card, so the shore shows through. */
    recomp_canvas_panel(c, x, y, w, h, 16.0f, with_alpha(0xC8FFFFFFu, a), with_alpha(0xB8D5F1FAu, a));
    /* A run that did not rank still signs the suits it unlocked first. */
    line_clear(&line);
    if (v->rank >= 0) put_plain(put(&line, "RANK "), (uint32_t)(v->rank + 1));
    else put(&line, "SIGN YOUR UNLOCKS");
    heading(c, x + 24.0f, y + 14.0f, v->rank >= 0 ? 28.0f : 20.0f, RECOMP_CANVAS_LEFT, with_alpha(CORAL, a), line.text);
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
    /* Over the game's results score panel (y 292-366), which stays up
       behind it; the rest of the court stays visible. */
    dim(c, 0.25f * in);
    banner(c, 284.0f, 90.0f, 0xF4031A33u, 0xFA031A33u, in);
    heading(c, SCREEN_W * 0.5f, 290.0f, 46.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), "GAME OVER");
    score_line(c, SCREEN_W * 0.5f, 344.0f, 17.0f, RECOMP_CANVAS_CENTER, "SCORE", v->score, with_alpha(GOLD, in));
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
        "COINS PER CREDIT", "FREE PLAY", "CONTINUE TIME", "SWIMSUITS PER ROUND", "FIXED TRIP", "TRIPS OFFERED",
        "ATTRACT MOVIES", "GAMEPLAY DEMO", "RESET HIGH SCORES", "RESET UNLOCKS", "SAVE AND EXIT"};
    for (unsigned r = 0u; r < ARCADE_UI_OP_ROWS; ++r) {
        const float ry = y + 52.0f + (float)r * 24.0f + (r >= ARCADE_UI_OP_RESET_SCORES ? 8.0f : 0.0f);
        const bool here = r == v->cursor;
        if (here) recomp_canvas_fill(c, x + 16.0f, ry - 4.0f, w - 32.0f, 24.0f, 8.0f, 0xFFFFE3ECu, 0xFFFFCFDDu);
        ink(c, x + 34.0f, ry + 2.0f, 17.0f, RECOMP_CANVAS_LEFT, here ? CORAL : INK, labels[r]);
        Line line;
        line_clear(&line);
        if (v->config != NULL) {
            switch (r) {
            case ARCADE_UI_OP_COINS_PER_CREDIT: put_plain(&line, v->config->coins_per_credit); break;
            case ARCADE_UI_OP_FREE_PLAY: put(&line, v->config->free_play ? "ON" : "OFF"); break;
            case ARCADE_UI_OP_CLEAN_ATTRACT: put(&line, v->config->clean_attract ? "OFF" : "ON"); break;
            case ARCADE_UI_OP_ATTRACT_DEMO: put(&line, v->config->attract_demo ? "ON" : "OFF"); break;
            case ARCADE_UI_OP_CONTINUE_SECONDS: put(put_plain(&line, v->config->continue_seconds), " SEC"); break;
            case ARCADE_UI_OP_SUITS_PER_ROUND: put_plain(&line, v->config->suits_per_round); break;
            case ARCADE_UI_OP_RUN_LENGTH: {
                const uint8_t n = v->config->rounds != 0u ? v->config->rounds : ARCADE_ROUNDS;
                put(put(put_plain(put(&line, n <= 3u ? "WEEKEND " : n <= 6u ? "NORMAL " : "EXTENDED "), n), ""),
                    " ROUNDS");
                break;
            }
            case ARCADE_UI_OP_RUNS_OFFERED: {
                const uint8_t m = v->config->runs_offered & ARCADE_RUN_ALL;
                if (m == ARCADE_RUN_ALL) {
                    put(&line, "ALL THREE");
                } else if ((m & (m - 1u)) == 0u) {
                    put(&line, "FIXED ONLY");
                } else {
                    if (m & ARCADE_RUN_SHORT) put(&line, "3");
                    if (m & ARCADE_RUN_REGULAR) put(put(&line, line.length != 0u ? " + " : ""), "6");
                    if (m & ARCADE_RUN_EXTENDED) put(put(&line, line.length != 0u ? " + " : ""), "8");
                    put(&line, " ROUNDS");
                }
                break;
            }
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
    text(c, SCREEN_W * 0.5f, SCREEN_H - 36.0f, 13.0f, RECOMP_CANVAS_CENTER, WHITE,
        "STICK  UP/DOWN: CHOOSE    LEFT/RIGHT: CHANGE    START: OK");
    text(c, SCREEN_W * 0.5f, SCREEN_H - 19.0f, 13.0f, RECOMP_CANVAS_CENTER, GOLD, "F2 / B: SAVE AND EXIT");
}

/* ---- How to play ----------------------------------------------------------------- */

/* Four lessons share the attract loop with the scores and unlocks, one per
   pass. Each is a panel over the island: a moving side view of the court
   on the left, the steps on the right. Controls are the cabinet's: the
   stick, HIT (the game's return-to-opponent button) and PASS (its pass to
   your partner). Digital control mode has no pressure, so "hard" presses
   are holds; which of the cabinet's buttons wear HIT and PASS is the
   button mapper's call, so the lessons name them, not their colours. */

enum { LESSON_ROWS_MAX = 6, LESSON_FRAMES = 840 };

typedef enum LessonInput {
    INPUT_NONE = 0,
    INPUT_HIT,
    INPUT_PASS,
    INPUT_STICK_UPDOWN,
    INPUT_STICK_ALL,
    INPUT_STICK_TOWARD,
    INPUT_STICK_AWAY,
} LessonInput;

typedef struct LessonRow {
    uint8_t input;
    const char *title;
    const char *detail;
} LessonRow;

typedef struct Lesson {
    const char *topic;
    unsigned rows;
    LessonRow row[LESSON_ROWS_MAX];
} Lesson;

static const Lesson lessons[ARCADE_UI_LESSONS] = {
    {"SERVING", 6u, {
        {INPUT_STICK_UPDOWN, "LINE UP", "Move along the line before the toss"},
        {INPUT_HIT, "TOSS", "Throw the ball up"},
        {INPUT_HIT, "SERVE", "Hit it again on the way down"},
        {INPUT_NONE, "OVERHAND", "Stick centred: easy to time"},
        {INPUT_STICK_AWAY, "UNDERHAND", "Hold back: weak, but never misses"},
        {INPUT_STICK_TOWARD, "JUMP SERVE", "Hold forward: hard to time, powerful"},
    }},
    {"RECEIVE & TOSS", 4u, {
        {INPUT_HIT, "RECEIVE", "Press as the ball comes to you"},
        {INPUT_PASS, "TOSS", "Press as your partner receives"},
        {INPUT_PASS, "SET UP A SPIKE", "Hold it for a high toss to the net"},
        {INPUT_STICK_UPDOWN, "PLACE THE TOSS", "Push up or down to pick its spot"},
    }},
    {"SPIKE & BLOCK", 5u, {
        {INPUT_HIT, "SPIKE", "Press at the top of the jump"},
        {INPUT_STICK_ALL, "AIM", "Steer the spike into an open spot"},
        {INPUT_HIT, "FEINT", "A tap drops it softly over the block"},
        {INPUT_NONE, "BACK ATTACK", "Spike from deep in your own court"},
        {INPUT_HIT, "BLOCK", "At the net, press as they spike"},
    }},
    {"RULES & SCORING", 5u, {
        {INPUT_NONE, "RALLY POINT", "Every rally scores, whoever served"},
        {INPUT_NONE, "SERVE", "The team that won the point serves"},
        {INPUT_NONE, "NO LINES", "Land it anywhere on their side"},
        {INPUT_NONE, "WIN BY TWO", "Tied late? Lead by two, or hit the cap"},
        {INPUT_NONE, "ROUND CLEAR", "Prize money adds to your score"},
    }},
};

unsigned arcade_ui_lesson_of(ArcadeUiScreen screen)
{
    return screen >= ARCADE_UI_LESSON_SERVE && screen < ARCADE_UI_LESSON_SERVE + ARCADE_UI_LESSONS
        ? (unsigned)(screen - ARCADE_UI_LESSON_SERVE)
        : ARCADE_UI_LESSONS;
}

static void badge(RecompCanvas *c, float x, float y, uint8_t input, float a)
{
    const float w = 46.0f, h = 22.0f;
    switch (input) {
    case INPUT_HIT:
    case INPUT_PASS: {
        const uint32_t color = input == INPUT_HIT ? CORAL : SEA;
        recomp_canvas_fill(c, x, y, w, h, 11.0f, with_alpha(color, a), with_alpha(color, a));
        ink(c, x + w * 0.5f, y + 3.0f, 14.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a),
            input == INPUT_HIT ? "HIT" : "PASS");
        break;
    }
    case INPUT_STICK_UPDOWN:
    case INPUT_STICK_ALL:
    case INPUT_STICK_TOWARD:
    case INPUT_STICK_AWAY: {
        /* A ball top stick seen from above, with the way to push it. */
        const float cx = x + w * 0.5f, cy = y + h * 0.5f;
        recomp_canvas_arc(c, cx, cy, 11.0f, 0.0f, 1.0f, with_alpha(INK, a));
        recomp_canvas_arc(c, cx, cy, 5.0f, 0.0f, 1.0f, with_alpha(CORAL, a));
        const uint32_t arrow = with_alpha(INK, a);
        if (input == INPUT_STICK_UPDOWN || input == INPUT_STICK_ALL) {
            recomp_canvas_arrow(c, cx - 5.0f, y - 9.0f, 10.0f, 6.0f, RECOMP_CANVAS_UP, arrow);
            recomp_canvas_arrow(c, cx - 5.0f, y + h + 3.0f, 10.0f, 6.0f, RECOMP_CANVAS_DOWN, arrow);
        }
        if (input == INPUT_STICK_ALL || input == INPUT_STICK_AWAY) {
            recomp_canvas_arrow(c, cx - 20.0f, cy - 5.0f, 6.0f, 10.0f, RECOMP_CANVAS_LEFT, arrow);
        }
        if (input == INPUT_STICK_ALL || input == INPUT_STICK_TOWARD) {
            recomp_canvas_arrow(c, cx + 14.0f, cy - 5.0f, 6.0f, 10.0f, RECOMP_CANVAS_RIGHT, arrow);
        }
        break;
    }
    default: break;
    }
}

/* The side view: our court on the left, the net in the middle. */
typedef struct Court {
    float x, y, w, h, sand, net;
} Court;

static float lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

static float clamp01(float t)
{
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}

/* Where the ball is at t along a lob from (x0, y0) to (x1, y1) that rises
   `apex` above the straight line between them. */
static void lob(float x0, float y0, float x1, float y1, float apex, float t, float *x, float *y)
{
    *x = lerp(x0, x1, t);
    *y = lerp(y0, y1, t) - 4.0f * apex * t * (1.0f - t);
}

static void court_draw(RecompCanvas *c, const Court *k, float a)
{
    recomp_canvas_fill(c, k->x, k->y, k->w, k->h, 10.0f, with_alpha(0xFF8ED8F4u, a), with_alpha(0xFFD5F2FBu, a));
    recomp_canvas_fill(c, k->x, k->sand, k->w, k->y + k->h - k->sand, 0.0f, with_alpha(0xFFF6DFA8u, a),
        with_alpha(0xFFE9C67Eu, a));
    recomp_canvas_fill(c, k->net - 1.5f, k->sand - 74.0f, 3.0f, 74.0f, 0.0f, with_alpha(0xFF5E6B78u, a),
        with_alpha(0xFF5E6B78u, a));
    recomp_canvas_fill(c, k->net - 3.0f, k->sand - 74.0f, 6.0f, 30.0f, 1.0f, with_alpha(0xC0FFFFFFu, a),
        with_alpha(0x90FFFFFFu, a));
    recomp_canvas_frame(c, k->x, k->y, k->w, k->h, 10.0f, 2.0f, with_alpha(WHITE, a));
}

/* A player: feet at (x, foot), `lift` above the sand when jumping. */
static void player(RecompCanvas *c, float x, float foot, float lift, uint32_t color, float a)
{
    const float base = foot - lift;
    recomp_canvas_fill(c, x - 6.0f, base - 26.0f, 12.0f, 24.0f, 6.0f, with_alpha(color, a), with_alpha(color, a));
    recomp_canvas_arc(c, x, base - 33.0f, 7.0f, 0.0f, 1.0f, with_alpha(0xFFF5C9A8u, a));
    recomp_canvas_fill(c, x - 9.0f, foot - 2.0f, 18.0f, 4.0f, 2.0f, with_alpha(SHADE, a * (1.0f - lift / 60.0f)),
        with_alpha(SHADE, a * (1.0f - lift / 60.0f)));
}

static void ball(RecompCanvas *c, float x, float y, float a)
{
    recomp_canvas_arc(c, x, y, 6.0f, 0.0f, 1.0f, with_alpha(INK, a));
    recomp_canvas_arc(c, x, y, 4.5f, 0.0f, 1.0f, with_alpha(WHITE, a));
}

/* Dots behind the ball along the same lob. */
static void trail(RecompCanvas *c, float x0, float y0, float x1, float y1, float apex, float t, float a)
{
    for (int i = 1; i <= 6; ++i) {
        const float s = t - (float)i * 0.05f;
        if (s <= 0.0f) break;
        float x, y;
        lob(x0, y0, x1, y1, apex, s, &x, &y);
        recomp_canvas_arc(c, x, y, 2.5f, 0.0f, 1.0f, with_alpha(0xFFFFFFFFu, a * (0.7f - (float)i * 0.1f)));
    }
}

static void flight(RecompCanvas *c, float x0, float y0, float x1, float y1, float apex, float t, float a)
{
    float x, y;
    t = clamp01(t);
    trail(c, x0, y0, x1, y1, apex, t, a);
    lob(x0, y0, x1, y1, apex, t, &x, &y);
    ball(c, x, y, a);
}

static void caption(RecompCanvas *c, const Court *k, const char *s, float a)
{
    heading(c, k->x + k->w * 0.5f, k->y + 8.0f, 16.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), s);
}

/* Serving: each of the three serves in turn, 240 frames apiece. */
static unsigned scene_serve(RecompCanvas *c, const Court *k, uint32_t frame, float a)
{
    const unsigned kind = (frame / 240u) % 3u;
    const float t = (float)(frame % 240u) / 240.0f;
    static const char *const names[3] = {"OVERHAND", "UNDERHAND", "JUMP SERVE"};
    static const float toss_h[3] = {44.0f, 16.0f, 70.0f};
    static const float apex[3] = {26.0f, 70.0f, 4.0f};
    static const float land[3] = {0.55f, 0.50f, 0.40f};
    const float sx = k->x + 22.0f, hand = k->sand - 40.0f;
    const float toss = clamp01(t / 0.35f);
    const float u = (t - 0.2f) / 0.25f;
    const float jump = kind == 2u && u > 0.0f && u < 1.0f ? 120.0f * u * (1.0f - u) : 0.0f;
    player(c, sx, k->sand, jump, CORAL, a);
    player(c, k->net + 40.0f, k->sand, 0.0f, GREY, a);
    player(c, k->net + 78.0f, k->sand, 0.0f, GREY, a);
    const float lx = lerp(k->net, k->x + k->w, land[kind] + 0.25f);
    if (t < 0.35f) {
        /* Up and back down into the hand. */
        const float y = hand - toss_h[kind] * 4.0f * toss * (1.0f - toss);
        ball(c, sx + 6.0f, y - (kind == 2u ? jump : 0.0f), a);
    } else {
        const float speed = kind == 2u ? 0.25f : (kind == 1u ? 0.5f : 0.35f);
        const float ft = (t - 0.35f) / speed;
        flight(c, sx + 6.0f, hand - (kind == 2u ? 30.0f : 0.0f), lx, k->sand - 4.0f, apex[kind], ft, a);
    }
    caption(c, k, names[kind], a);
    return t < 0.18f ? 1u : (t < 0.36f ? 2u : 3u + kind);
}

/* Receive, then toss: first the serve comes to us and we dig it up to
   our partner; then it comes to our partner and we toss it high to the
   net, 300 frames each. */
static unsigned scene_pass(RecompCanvas *c, const Court *k, uint32_t frame, float a)
{
    const bool tossing = (frame / 300u) % 2u == 1u;
    const float t = (float)(frame % 300u) / 300.0f;
    const float back = k->x + 34.0f, front = k->net - 34.0f;
    player(c, tossing ? front : back, k->sand, 0.0f, CORAL, a);
    player(c, tossing ? back : front, k->sand, 0.0f, AQUA, a);
    player(c, k->net + 50.0f, k->sand, 0.0f, GREY, a);
    const float top = k->sand - 30.0f;
    if (t < 0.35f) {
        flight(c, k->x + k->w - 20.0f, k->sand - 70.0f, back, top, 30.0f, t / 0.35f, a);
        caption(c, k, tossing ? "YOUR PARTNER RECEIVES" : "THE SERVE COMES TO YOU", a);
        return tossing ? 1u : 0u;
    }
    if (t < 0.6f || !tossing) {
        flight(c, back, top, front, top - 30.0f, 56.0f, (t - 0.35f) / 0.25f, a);
        caption(c, k, tossing ? "PRESS PASS" : "RECEIVE", a);
        return tossing ? 1u : 0u;
    }
    flight(c, front, top - 30.0f, k->net - 10.0f, k->sand - 100.0f, 30.0f, (t - 0.6f) / 0.3f, a);
    caption(c, k, "HIGH TOSS TO THE NET", a);
    return t < 0.8f ? 2u : 3u;
}

/* Spike, feint, then block, 260 frames each. */
static unsigned scene_spike(RecompCanvas *c, const Court *k, uint32_t frame, float a)
{
    const unsigned phase = (frame / 260u) % 3u;
    const float t = (float)(frame % 260u) / 260.0f;
    const float sx = k->net - 22.0f, ox = k->net + 22.0f;
    const float rise = t < 0.5f ? clamp01((t - 0.2f) / 0.2f) : clamp01((0.75f - t) / 0.2f);
    const float lift = 38.0f * rise * (2.0f - rise);
    const float hit_y = k->sand - 96.0f;
    if (phase < 2u) {
        const bool feint = phase == 1u;
        player(c, k->x + 30.0f, k->sand, 0.0f, AQUA, a);
        player(c, sx, k->sand, lift, CORAL, a);
        player(c, ox, k->sand, feint ? lift : 0.0f, GREY, a);
        player(c, k->net + 90.0f, k->sand, 0.0f, GREY, a);
        if (t < 0.4f) {
            flight(c, k->x + 30.0f, k->sand - 40.0f, sx + 4.0f, hit_y, 40.0f, t / 0.4f, a);
        } else if (feint) {
            flight(c, sx + 4.0f, hit_y, ox + 30.0f, k->sand - 4.0f, 24.0f, (t - 0.4f) / 0.3f, a);
        } else {
            flight(c, sx + 4.0f, hit_y, k->net + 120.0f, k->sand - 4.0f, -6.0f, (t - 0.4f) / 0.15f, a);
        }
        caption(c, k, feint ? "FEINT" : "SPIKE", a);
        if (feint) return 2u;
        return t < 0.3f ? 1u : 0u;
    }
    player(c, sx, k->sand, lift, CORAL, a);
    player(c, k->x + 34.0f, k->sand, 0.0f, AQUA, a);
    player(c, ox, k->sand, lift, GREY, a);
    if (t < 0.4f) {
        flight(c, k->x + k->w - 30.0f, k->sand - 40.0f, ox - 4.0f, hit_y, 40.0f, t / 0.4f, a);
    } else if (t < 0.5f) {
        flight(c, ox - 4.0f, hit_y, k->net + 2.0f, hit_y + 8.0f, 0.0f, (t - 0.4f) / 0.1f, a);
    } else {
        flight(c, k->net + 4.0f, hit_y + 8.0f, k->net + 46.0f, k->sand - 4.0f, 6.0f, (t - 0.5f) / 0.15f, a);
    }
    caption(c, k, "BLOCK", a);
    return 4u;
}

static uint8_t ladder_points(const ArcadeUiView *v, unsigned round)
{
    static const uint8_t fallback[ARCADE_ROUNDS] = {7u, 7u, 7u, 7u, 11u, 11u, 11u, 11u}; /* regular run */
    if (v->config != NULL && v->config->ladder[round].points_to_win != 0u) {
        return v->config->ladder[round].points_to_win;
    }
    return fallback[round];
}

/* Rally point: a rally lands on one side or the other, the score ticks
   and the serve goes to whoever won it. */
static unsigned scene_rules(RecompCanvas *c, const Court *k, const ArcadeUiView *v, uint32_t frame, float a)
{
    /* Who wins each rally, ours first: they serve the next one. */
    static const uint8_t won[6] = {0u, 0u, 1u, 0u, 1u, 0u};
    const unsigned rally = (frame / 140u) % 6u;
    const float t = (float)(frame % 140u) / 140.0f;
    unsigned us = 0u, them = 0u;
    for (unsigned i = 0u; i < rally; ++i) won[i] == 0u ? ++us : ++them;
    const bool our_serve = rally == 0u || won[rally - 1u] == 0u;
    player(c, k->x + 26.0f, k->sand, 0.0f, CORAL, a);
    player(c, k->net - 34.0f, k->sand, 0.0f, AQUA, a);
    player(c, k->net + 34.0f, k->sand, 0.0f, GREY, a);
    player(c, k->x + k->w - 26.0f, k->sand, 0.0f, GREY, a);
    const float from = our_serve ? k->x + 30.0f : k->x + k->w - 30.0f;
    const float to = won[rally] == 0u ? k->x + k->w - 50.0f + 40.0f * (float)(rally % 2u) - 20.0f
                                      : k->x + 50.0f + 20.0f * (float)(rally % 2u);
    if (t < 0.6f) {
        flight(c, from, k->sand - 40.0f, to, k->sand - 4.0f, 60.0f, t / 0.6f, a);
    } else {
        ball(c, to, k->sand - 4.0f, a);
        recomp_canvas_arc(c, to, k->sand - 2.0f, 6.0f + 40.0f * (t - 0.6f), 2.0f, 1.0f,
            with_alpha(CORAL, a * (1.0f - (t - 0.6f) / 0.4f)));
        if (won[rally] == 0u) ++us; else ++them;
    }
    /* The board: points to win this round. */
    Line line;
    line_clear(&line);
    put_plain(put(put_plain(&line, us), "  -  "), them);
    heading(c, k->x + k->w * 0.5f, k->y + 8.0f, 24.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), line.text);
    line_clear(&line);
    const unsigned round = v->round >= 1u && v->round <= run_rounds(v) ? v->round - 1u : 0u;
    put(put_plain(put(&line, "FIRST TO "), ladder_points(v, round)), "");
    text(c, k->x + k->w * 0.5f, k->y + 38.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, a), line.text);
    return t < 0.6f ? 0u : (our_serve == (won[rally] == 0u) ? 0u : 1u);
}

/* Over the live CPU demo: a thin caption along the bottom edge, no court
   and no dimming, so the real match stays in view. It keeps below the
   players' feet and clear of the demo's logo at the bottom right. Two
   steps at a time, paging through the lesson in the 10 s it shows. */
enum { LIVE_ROWS = 2, LIVE_LESSON_FRAMES = 600, LIVE_STRIP_Y = 410, LIVE_STRIP_H = 60, LIVE_STRIP_W = 474 };

static void draw_lesson_live(RecompCanvas *c, const ArcadeUiView *v, unsigned n)
{
    const Lesson *lesson = &lessons[n];
    const float in = ease(v->frame, 0u, 18u);
    const float y = (float)LIVE_STRIP_Y + (1.0f - in) * 20.0f, h = (float)LIVE_STRIP_H;
    const float w = (float)LIVE_STRIP_W;
    /* A light card at the bottom left, the match showing through. */
    recomp_canvas_fill(c, 6.0f, y, w - 6.0f, h, 12.0f, with_alpha(0xB0FFFFFFu, in), with_alpha(0x98D5F1FAu, in));
    recomp_canvas_frame(c, 6.0f, y, w - 6.0f, h, 12.0f, 1.5f, with_alpha(0xE0FFFFFFu, in));

    /* Left: the topic, which of the four lessons, and the coin prompt. */
    const float lx = 18.0f;
    ink(c, lx, y + 5.0f, 11.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFFD08A00u, in), "HOW TO PLAY");
    for (unsigned i = 0u; i < ARCADE_UI_LESSONS; ++i) {
        recomp_canvas_arc(c, lx + 92.0f + 11.0f * (float)i, y + 12.0f, i == n ? 3.5f : 2.5f, 0.0f, 1.0f,
            with_alpha(i == n ? CORAL : GREY, in));
    }
    ink(c, lx, y + 19.0f, 17.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, in), lesson->topic);
    if (blink(v->frame, 36u)) {
        ink(c, lx, y + 41.0f, 13.0f, RECOMP_CANVAS_LEFT, with_alpha(has_credit(v) ? 0xFFD08A00u : CORAL, in),
            has_credit(v) ? "PUSH START" : "INSERT COIN");
    }
    /* The credits too live in the strip: the bottom right is the demo's logo. */
    Line line;
    credit_line(&line, v);
    ink(c, lx + 96.0f, y + 42.0f, 11.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFF2E4E6Eu, in), line.text);

    /* Right: the steps, two at a time, split evenly over the lesson. */
    const unsigned pages = (lesson->rows + LIVE_ROWS - 1u) / LIVE_ROWS;
    const unsigned per = (lesson->rows + pages - 1u) / pages;
    const uint32_t page_frames = LIVE_LESSON_FRAMES / pages;
    const unsigned page = (unsigned)(v->frame / page_frames) % pages;
    const uint32_t since = v->frame % page_frames;
    const unsigned first = page * per;
    const unsigned last = first + per < lesson->rows ? first + per : lesson->rows;
    bool any_input = false;
    for (unsigned i = 0u; i < lesson->rows; ++i) any_input = any_input || lesson->row[i].input != INPUT_NONE;
    const float rx = 184.0f, row_h = 27.0f;
    const float top = y + (h - row_h * (float)(last - first)) * 0.5f + 1.0f;
    for (unsigned i = first; i < last; ++i) {
        const LessonRow *row = &lesson->row[i];
        const float a = in * ease(since, (i - first) * 6u, 14u);
        const float ry = top + (float)(i - first) * row_h, ox = (1.0f - a) * 16.0f;
        badge(c, rx + ox, ry + 2.0f, row->input, a);
        const float tx = rx + ox + (any_input ? 56.0f : 12.0f);
        ink(c, tx, ry - 1.0f, 13.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), row->title);
        ink(c, tx, ry + 13.0f, 11.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFF2E4E6Eu, a), row->detail);
    }
}

static void draw_lesson(RecompCanvas *c, const ArcadeUiView *v)
{
    const unsigned n = arcade_ui_lesson_of(v->screen);
    if (n >= ARCADE_UI_LESSONS) return;
    if (v->live) {
        draw_lesson_live(c, v, n);
        return;
    }
    const Lesson *lesson = &lessons[n];
    dim(c, ease(v->frame, 0u, 20u));
    const float in = ease(v->frame, 6u, 24u);
    const float x = 30.0f, y = 40.0f + (1.0f - in) * 30.0f, w = 580.0f, h = 380.0f;
    panel(c, x, y, w, h, in);
    heading(c, SCREEN_W * 0.5f, y - 30.0f, 18.0f, RECOMP_CANVAS_CENTER, with_alpha(GOLD, in), "HOW TO PLAY");
    heading(c, SCREEN_W * 0.5f, y - 10.0f, 30.0f, RECOMP_CANVAS_CENTER, with_alpha(WHITE, in), lesson->topic);

    /* Lesson dots: which of the four this is. */
    for (unsigned i = 0u; i < ARCADE_UI_LESSONS; ++i) {
        recomp_canvas_arc(c, SCREEN_W * 0.5f - 21.0f + 14.0f * (float)i, y + h - 14.0f, i == n ? 4.5f : 3.0f, 0.0f,
            1.0f, with_alpha(i == n ? CORAL : GREY, in));
    }

    const Court k = {x + 18.0f, y + 40.0f, 236.0f, 190.0f, y + 40.0f + 162.0f, x + 18.0f + 118.0f};
    const float da = ease(v->frame, 24u, 20u);
    court_draw(c, &k, da);
    const uint32_t f = v->frame > 30u ? v->frame - 30u : 0u;
    unsigned active;
    switch (n) {
    case 0u: active = scene_serve(c, &k, f, da); break;
    case 1u: active = scene_pass(c, &k, f, da); break;
    case 2u: active = scene_spike(c, &k, f, da); break;
    default: active = scene_rules(c, &k, v, f, da); break;
    }
    if (n == 3u) {
        /* The arcade's ladder under the court. */
        ink(c, k.x, k.y + k.h + 14.0f, 12.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, in), "POINTS TO WIN, ROUND BY ROUND");
        for (unsigned r = 0u; r < run_rounds(v); ++r) {
            Line line;
            line_clear(&line);
            put_plain(&line, ladder_points(v, r));
            const float cx = k.x + 15.0f + 31.0f * (float)r;
            const bool now = v->round == r + 1u;
            recomp_canvas_fill(c, cx - 13.0f, k.y + k.h + 32.0f, 26.0f, 24.0f, 7.0f,
                with_alpha(now ? CORAL : 0xFFFFFFFFu, in), with_alpha(now ? 0xFFE8457Au : 0xFFE4F4FBu, in));
            ink(c, cx, k.y + k.h + 35.0f, 15.0f, RECOMP_CANVAS_CENTER, with_alpha(now ? WHITE : INK, in), line.text);
        }
    } else {
        static const char *const who[3] = {"YOU", "PARTNER", "THEM"};
        static const uint32_t shirt[3] = {CORAL, AQUA, GREY};
        for (unsigned i = 0u; i < 3u; ++i) {
            static const float at[3] = {6.0f, 70.0f, 170.0f};
            const float lx = k.x + at[i];
            player(c, lx + 8.0f, k.y + k.h + 58.0f, 0.0f, shirt[i], in);
            ink(c, lx + 22.0f, k.y + k.h + 30.0f, 13.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, in), who[i]);
        }
    }

    /* The steps, one after another, then the one the court shows is lit. */
    const float rx = k.x + k.w + 16.0f, rw = x + w - 14.0f - rx;
    bool any_input = false;
    for (unsigned i = 0u; i < lesson->rows; ++i) any_input = any_input || lesson->row[i].input != INPUT_NONE;
    const float row_h = lesson->rows > 5u ? 50.0f : 58.0f;
    const float top = k.y + (lesson->rows > 5u ? -6.0f : 6.0f);
    for (unsigned i = 0u; i < lesson->rows; ++i) {
        const LessonRow *row = &lesson->row[i];
        const float a = ease(v->frame, 30u + i * 10u, 18u);
        const float ry = top + (float)i * row_h, ox = (1.0f - a) * 30.0f;
        const bool lit = v->frame > 90u && i == active;
        recomp_canvas_fill(c, rx + ox, ry, rw, row_h - 6.0f, 9.0f, with_alpha(lit ? 0xFFFFF1C2u : 0x70FFFFFFu, a),
            with_alpha(lit ? 0xFFFFE08Au : 0x40FFFFFFu, a));
        if (lit) recomp_canvas_frame(c, rx + ox, ry, rw, row_h - 6.0f, 9.0f, 2.0f, with_alpha(CORAL, a));
        badge(c, rx + ox + 8.0f, ry + (row_h - 6.0f) * 0.5f - 11.0f, row->input, a);
        const float tx = rx + ox + (any_input ? 60.0f : 12.0f);
        ink(c, tx, ry + 5.0f, 16.0f, RECOMP_CANVAS_LEFT, with_alpha(INK, a), row->title);
        ink(c, tx, ry + 25.0f, 12.0f, RECOMP_CANVAS_LEFT, with_alpha(0xFF3A5A7Au, a), row->detail);
    }
    coin_prompt(c, v, SCREEN_H - 44.0f, 20.0f);
    credits(c, v);
}

/* ---- Credits ---------------------------------------------------------------------- */

/* A full clear ends on a still shot of the shore while the ending song
   plays: the credits roll up (the team, the cast, who made what), then
   the run's accomplishments settle in the middle (arcade_ui_credits_frames
   in all), then name entry. Nothing but outlined text and one light card,
   so the calm scene stays in view. */

typedef enum CreditKind { CREDIT_GAP = 0, CREDIT_HEADING, CREDIT_LINE, CREDIT_SMALL, CREDIT_CAST, CREDIT_TEAM,
    CREDIT_TRIP, CREDIT_QR, CREDIT_FINE } CreditKind;

typedef struct Credit {
    uint8_t kind;
    const char *text;
} Credit;

static const Credit credits_roll[] = {
    {CREDIT_TEAM, NULL},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "STARRING"},
    {CREDIT_CAST, NULL},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "ORIGINAL GAME"},
    {CREDIT_LINE, "DEAD OR ALIVE Xtreme Beach Volleyball"},
    {CREDIT_SMALL, "Team NINJA / Tecmo, 2003"},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "STATIC RECOMPILATION"},
    {CREDIT_LINE, "doaxvb-re"},
    {CREDIT_SMALL, "NoRain211 and contributors"},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "ARCADE MODE"},
    {CREDIT_LINE, "doaxvb-re-arcade"},
    {CREDIT_SMALL, "Rules, attract, overlays, bonus stages"},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "MUSIC"},
    {CREDIT_SMALL, "From the original game"},
    {CREDIT_GAP, NULL},
    /* The roll stops here a while so the codes can be scanned. */
    {CREDIT_QR, NULL},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "UNOFFICIAL FAN PROJECT"},
    {CREDIT_FINE, "Non-commercial. Not affiliated with or endorsed by"},
    {CREDIT_FINE, "Koei Tecmo Games or Team NINJA."},
    {CREDIT_FINE, "DEAD OR ALIVE and all game content are trademarks"},
    {CREDIT_FINE, "and copyrights of their respective owners."},
    {CREDIT_FINE, "Runs from the operator's own legally owned disc;"},
    {CREDIT_FINE, "no game files are distributed with this software."},
    {CREDIT_FINE, "Free play: no money is charged to play."},
    {CREDIT_FINE, "The recompilation and arcade mode are free software"},
    {CREDIT_FINE, "(GPL-3.0), provided as is, without any warranty."},
    {CREDIT_GAP, NULL},
    {CREDIT_HEADING, "AND YOU"},
    {CREDIT_LINE, "Thanks for playing!"},
};

/* Pixels a second: an easy read. */
static const float CREDITS_SPEED = 32.0f;
/* The accomplishments card holds this long before the roll starts. */
enum { CREDITS_HOLD_FRAMES = 12 * FPS };

/* A QR code as few filled rectangles as possible: each run of dark
   modules in a row, grown down while the rows below repeat it. */
static void draw_qr(RecompCanvas *c, const ArcadeQr *code, float x, float y, float module, uint32_t argb)
{
    uint64_t left[41];
    const unsigned n = code->size;
    for (unsigned r = 0u; r < n; ++r) left[r] = code->row[r];
    for (unsigned r = 0u; r < n; ++r) {
        unsigned col = 0u;
        while (col < n) {
            if ((left[r] >> col & 1u) == 0u) {
                ++col;
                continue;
            }
            unsigned w = 0u;
            while (col + w < n && (left[r] >> (col + w) & 1u) != 0u) ++w;
            const uint64_t run = (w >= 64u ? ~0ull : ((1ull << w) - 1u)) << col;
            unsigned h = 1u;
            while (r + h < n && (left[r + h] & run) == run) ++h;
            for (unsigned k = 0u; k < h; ++k) left[r + k] &= ~run;
            recomp_canvas_fill(c, x + (float)col * module, y + (float)r * module, (float)w * module,
                (float)h * module, 0.0f, argb, argb);
            col += w;
        }
    }
}

/* Fade near the top and bottom of the window. */
static float credit_edge(float y)
{
    return y < 60.0f ? clamp01((y + 20.0f) / 80.0f) : (y > SCREEN_H - 60.0f ? clamp01((SCREEN_H - y) / 60.0f) : 1.0f);
}

/* Outlined text whose outline fades with it. */
static void credit_text(RecompCanvas *c, float x, float y, float size, RecompCanvasAlign align, uint32_t color,
    float a, const char *s)
{
    recomp_canvas_text_at(c, x, y, size, align, RECOMP_CANVAS_FONT_BODY, with_alpha(color, a), with_alpha(INK, a), s);
}

static float credit_height(uint8_t kind)
{
    switch (kind) {
    case CREDIT_GAP: return 70.0f;
    case CREDIT_HEADING: return 30.0f;
    case CREDIT_LINE: return 30.0f;
    case CREDIT_SMALL: return 24.0f;
    case CREDIT_CAST: return 4.0f * 72.0f;
    case CREDIT_TEAM: return 74.0f;
    case CREDIT_TRIP: return 34.0f;
    case CREDIT_QR: return 266.0f;
    case CREDIT_FINE: return 19.0f;
    default: return 0.0f;
    }
}

static const char *trip_name(uint8_t rounds)
{
    return rounds <= ARCADE_ROUNDS_SHORT ? "WEEKEND TRIP" : rounds <= ARCADE_ROUNDS_REGULAR ? "NORMAL VACATION"
                                                                                         : "EXTENDED STAY";
}

static void credit_draw(RecompCanvas *c, const ArcadeUiView *v, uint8_t kind, const char *s, float y, float a)
{
    const float mid = SCREEN_W * 0.5f;
    Line line;
    /* Only what is on screen goes on the canvas. */
    const float last = kind == CREDIT_TEAM ? 58.0f : 0.0f;
    if (kind != CREDIT_CAST && kind != CREDIT_QR && (y < -50.0f || y + last > SCREEN_H - 10.0f)) return;
    switch (kind) {
    case CREDIT_HEADING:
        recomp_canvas_text_at(c, mid, y, 15.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY, with_alpha(GOLD, a),
            with_alpha(INK, a), s);
        break;
    case CREDIT_LINE:
        credit_text(c, mid, y, 20.0f, RECOMP_CANVAS_CENTER, WHITE, a, s);
        break;
    case CREDIT_SMALL:
        credit_text(c, mid, y, 14.0f, RECOMP_CANVAS_CENTER, 0xFFDDF3FFu, a, s);
        break;
    case CREDIT_TRIP: {
        const uint8_t rounds = v->rounds != 0u ? v->rounds : ARCADE_ROUNDS;
        line_clear(&line);
        put(put(put_plain(put(put(&line, trip_name(rounds)), "  -  "), rounds), " ROUNDS"), " CLEARED");
        credit_text(c, mid, y, 20.0f, RECOMP_CANVAS_CENTER, WHITE, a, line.text);
        break;
    }
    case CREDIT_TEAM:
        if (v->girl >= ARCADE_GIRLS || v->partner >= ARCADE_GIRLS) break;
        portrait(c, v->girl, mid - 120.0f, y, 56.0f);
        portrait(c, v->partner, mid + 64.0f, y, 56.0f);
        recomp_canvas_text_at(c, mid, y + 14.0f, 22.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
            with_alpha(WHITE, a), with_alpha(INK, a), "&");
        line_clear(&line);
        credit_text(c, mid - 92.0f, y + 58.0f, 13.0f, RECOMP_CANVAS_CENTER, WHITE, a, arcade_ui_girl_name(v->girl));
        credit_text(c, mid + 92.0f, y + 58.0f, 13.0f, RECOMP_CANVAS_CENTER, WHITE, a, arcade_ui_girl_name(v->partner));
        break;
    case CREDIT_FINE:
        credit_text(c, mid, y, 12.0f, RECOMP_CANVAS_CENTER, 0xFFE6F4FFu, a, s);
        break;
    case CREDIT_QR: {
        /* Two codes side by side on white, the repository under each. */
        static const char *const titles[ARCADE_QR_COUNT] = {"ORIGINAL PROJECT", "ARCADE EDITION"};
        static const char *const shown[ARCADE_QR_COUNT] = {"github.com/NoRain211/doaxvb-re",
            "github.com/Hatdagger/doaxvb-re-arcade"};
        if (y > -40.0f && y < SCREEN_H - 30.0f) {
            recomp_canvas_text_at(c, mid, y, 15.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
                with_alpha(GOLD, credit_edge(y)), with_alpha(INK, credit_edge(y)), "SCAN TO VISIT ON GITHUB");
        }
        for (unsigned q = 0u; q < ARCADE_QR_COUNT; ++q) {
            const ArcadeQr *code = &arcade_qr[q];
            /* Both cards the size of the larger code, each code centred. */
            const float module = 5.0f, side = 33.0f * module + 8.0f * module;
            const float inset = (side - (float)code->size * module) * 0.5f;
            const float qx = mid + (q == 0u ? -side - 24.0f : 24.0f), qy = y + 28.0f;
            const float qa = credit_edge(qy + side * 0.5f);
            if (qy + side > -20.0f && qy < SCREEN_H) {
                recomp_canvas_fill(c, qx, qy, side, side, 6.0f, with_alpha(WHITE, qa), with_alpha(WHITE, qa));
                draw_qr(c, code, qx + inset, qy + inset, module, with_alpha(0xFF000000u, qa));
            }
            const float ty = qy + side + 8.0f;
            if (ty > -40.0f && ty + 18.0f < SCREEN_H - 10.0f) {
                credit_text(c, qx + side * 0.5f, ty, 13.0f, RECOMP_CANVAS_CENTER, GOLD, credit_edge(ty), titles[q]);
                credit_text(c, qx + side * 0.5f, ty + 17.0f, 11.0f, RECOMP_CANVAS_CENTER, WHITE, credit_edge(ty), shown[q]);
            }
        }
        break;
    }
    case CREDIT_CAST:
        /* Two to a row, in character select's order. */
        for (unsigned slot = 0u; slot < ARCADE_GIRLS; ++slot) {
            const uint8_t g = arcade_ui_pick_girl_at(slot);
            const float row_y = y + (float)(slot / 2u) * 72.0f;
            if (row_y < -50.0f || row_y + 18.0f > SCREEN_H - 10.0f) continue;
            const bool left = slot % 2u == 0u;
            const float px = left ? mid - 150.0f : mid + 94.0f;
            portrait(c, g, px, row_y, 56.0f);
            credit_text(c, left ? px + 66.0f : px - 10.0f, row_y + 18.0f, 18.0f,
                left ? RECOMP_CANVAS_LEFT : RECOMP_CANVAS_RIGHT, WHITE, credit_edge(row_y), arcade_ui_girl_name(g));
        }
        break;
    default: break;
    }
}

static float credits_height(void)
{
    float total = 0.0f;
    for (unsigned i = 0u; i < sizeof credits_roll / sizeof credits_roll[0]; ++i) {
        total += credit_height(credits_roll[i].kind);
    }
    return total;
}

/* The roll pauses with the QR codes in the middle of the window. */
enum { CREDITS_QR_PAUSE_FRAMES = 15 * FPS };

/* How far the roll has moved by the start of the QR pause. */
static float credits_qr_stop(void)
{
    float top = 0.0f;
    for (unsigned i = 0u; i < sizeof credits_roll / sizeof credits_roll[0]; ++i) {
        if (credits_roll[i].kind == CREDIT_QR) {
            return SCREEN_H * 0.5f + top + credit_height(CREDIT_QR) * 0.5f;
        }
        top += credit_height(credits_roll[i].kind);
    }
    return SCREEN_H + top;
}

static uint32_t credits_roll_frames(void)
{
    return (uint32_t)((SCREEN_H + credits_height()) / CREDITS_SPEED * (float)FPS) + CREDITS_QR_PAUSE_FRAMES;
}

/* How far the roll has moved at `frame`. */
static float credits_scroll(uint32_t frame)
{
    const float per_frame = CREDITS_SPEED / (float)FPS, stop = credits_qr_stop();
    const uint32_t pause_at = (uint32_t)(stop / per_frame);
    if (frame >= credits_roll_frames()) frame = credits_roll_frames();
    if (frame < pause_at) return (float)frame * per_frame;
    if (frame < pause_at + CREDITS_QR_PAUSE_FRAMES) return (float)pause_at * per_frame;
    return (float)(frame - CREDITS_QR_PAUSE_FRAMES) * per_frame;
}

uint32_t arcade_ui_credits_frames(void)
{
    return credits_roll_frames() + CREDITS_HOLD_FRAMES;
}

static void draw_credits(RecompCanvas *c, const ArcadeUiView *v)
{
    /* After name entry: what the run achieved on one light card, then the
       roll, which the player may watch or walk away from. */
    const uint32_t roll_at = CREDITS_HOLD_FRAMES;
    const uint32_t roll_frame = v->frame > roll_at ? v->frame - roll_at : 0u;
    const float out = 1.0f - ease(v->frame, CREDITS_HOLD_FRAMES - 30u, 30u);

    const unsigned count = sizeof credits_roll / sizeof credits_roll[0];
    /* The roll enters at the bottom and leaves the top. */
    float y = SCREEN_H - credits_scroll(roll_frame);
    for (unsigned i = 0u; i < count; ++i) {
        const float h = credit_height(credits_roll[i].kind);
        if (y + h > -80.0f && y < SCREEN_H) {
            /* Fade at the top and bottom edges. */
            credit_draw(c, v, credits_roll[i].kind, credits_roll[i].text, y, credit_edge(y));
        }
        y += h;
    }

    const float hold = ease(v->frame, 0u, 40u) * out;
    if (hold <= 0.0f) return;
    const float x = 150.0f, w = 340.0f, top = 118.0f + (1.0f - hold) * 20.0f, h = 232.0f;
    recomp_canvas_panel(c, x, top, w, h, 16.0f, with_alpha(0xC8FFFFFFu, hold), with_alpha(0xB8D5F1FAu, hold));
    const uint8_t rounds = v->rounds != 0u ? v->rounds : ARCADE_ROUNDS;
    heading(c, SCREEN_W * 0.5f, top - 16.0f, 26.0f, RECOMP_CANVAS_CENTER, with_alpha(GOLD, hold), trip_name(rounds));
    Line line;
    const char *labels[3] = {"ROUNDS CLEARED", "SWIMSUITS WON", "CONTINUES"};
    for (unsigned r = 0u; r < 3u; ++r) {
        const float a = ease(v->frame, 20u + r * 30u, 24u) * out;
        const float ry = top + 30.0f + (float)r * 34.0f;
        ink(c, x + 24.0f, ry, 15.0f, RECOMP_CANVAS_LEFT, with_alpha(SEA, a), labels[r]);
        line_clear(&line);
        if (r == 0u) put_plain(put(put_plain(&line, rounds), " / "), rounds);
        if (r == 1u) put_plain(&line, v->suits_won);
        if (r == 2u) {
            if (v->continues == 0u) put(&line, "NONE!");
            else put_plain(&line, v->continues);
        }
        ink(c, x + w - 24.0f, ry, 17.0f, RECOMP_CANVAS_RIGHT,
            with_alpha(r == 2u && v->continues == 0u ? CORAL : INK, a), line.text);
    }
    const float sa = ease(v->frame, 100u, 24u) * out;
    recomp_canvas_fill(c, x + 20.0f, top + 132.0f, w - 40.0f, 2.0f, 0.0f, with_alpha(0x600B3C78u, sa),
        with_alpha(0x600B3C78u, sa));
    ink(c, SCREEN_W * 0.5f, top + 144.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(SEA, sa), "FINAL SCORE");
    line_clear(&line);
    put_number(&line, count_up(v->score, v->frame, 100u, 2u * FPS));
    recomp_canvas_text_at(c, SCREEN_W * 0.5f, top + 162.0f, 44.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
        with_alpha(INK, sa), NONE, line.text);
}

/* ---- Rating ------------------------------------------------------------------------ */

/* The age rating card, at boot and once a pass of the attract loop: the
   original game's ESRB rating and content descriptors (esrb.org, rating
   8572), and that this edition is unrated. Plain lettering, not the
   ESRB's own marks. */
static void draw_rating(RecompCanvas *c, const ArcadeUiView *v)
{
    const float in = ease(v->frame, 0u, 20u);
    if (v->cover) {
        /* Plain black behind the card: nothing of the game shows. */
        RecompCanvasItem *black = recomp_canvas_fill(c, 0.0f, 0.0f, SCREEN_W, SCREEN_H, 0.0f, 0xFF000000u, 0xFF000000u);
        if (black != NULL) black->flags |= RECOMP_CANVAS_FULL_WIDTH;
    } else {
        dim(c, in);
    }
    const float x = 90.0f, y = 70.0f, w = 460.0f, h = 320.0f;
    recomp_canvas_fill(c, x, y, w, h, 12.0f, with_alpha(0xF8FFFFFFu, in), with_alpha(0xF8EEF2F5u, in));
    recomp_canvas_frame(c, x + 8.0f, y + 8.0f, w - 16.0f, h - 16.0f, 8.0f, 3.0f, with_alpha(0xFF101418u, in));
    ink(c, SCREEN_W * 0.5f, y + 26.0f, 15.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF101418u, in), "THE ORIGINAL GAME IS RATED");
    recomp_canvas_text_at(c, SCREEN_W * 0.5f, y + 48.0f, 54.0f, RECOMP_CANVAS_CENTER, RECOMP_CANVAS_FONT_DISPLAY,
        with_alpha(0xFF101418u, in), NONE, "MATURE 17+");
    ink(c, SCREEN_W * 0.5f, y + 112.0f, 14.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF39424Au, in),
        "by the ESRB (DEAD OR ALIVE Xtreme Beach Volleyball, Xbox)");
    recomp_canvas_fill(c, x + 40.0f, y + 140.0f, w - 80.0f, 2.0f, 0.0f, with_alpha(0xFF101418u, in),
        with_alpha(0xFF101418u, in));
    ink(c, SCREEN_W * 0.5f, y + 154.0f, 13.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF39424Au, in), "CONTENT DESCRIPTORS");
    ink(c, SCREEN_W * 0.5f, y + 174.0f, 20.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF101418u, in), "Gambling");
    ink(c, SCREEN_W * 0.5f, y + 200.0f, 20.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF101418u, in), "Mature Sexual Themes");
    ink(c, SCREEN_W * 0.5f, y + 226.0f, 20.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF101418u, in), "Nudity");
    ink(c, SCREEN_W * 0.5f, y + 266.0f, 12.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF39424Au, in),
        "This fan-made arcade edition has not been rated.");
    ink(c, SCREEN_W * 0.5f, y + 282.0f, 12.0f, RECOMP_CANVAS_CENTER, with_alpha(0xFF39424Au, in),
        "For players 17 and older.");
    coin_prompt(c, v, SCREEN_H - 44.0f, 20.0f);
    credits(c, v);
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
    if (view->backdrop && view->screen != ARCADE_UI_NONE && view->screen != ARCADE_UI_TRANSITION) draw_backdrop(canvas);
    switch (view->screen) {
    case ARCADE_UI_TITLE: draw_title(canvas, view); break;
    case ARCADE_UI_HIGH_SCORES: draw_high_scores(canvas, view); break;
    case ARCADE_UI_UNLOCKS: draw_unlocks(canvas, view); break;
    case ARCADE_UI_PICK_GIRL: draw_pick(canvas, view, false); break;
    case ARCADE_UI_PICK_RUN: draw_pick_run(canvas, view); break;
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
    case ARCADE_UI_CREDITS: draw_credits(canvas, view); break;
    case ARCADE_UI_RATING: draw_rating(canvas, view); break;
    case ARCADE_UI_LESSON_SERVE:
    case ARCADE_UI_LESSON_PASS:
    case ARCADE_UI_LESSON_SPIKE:
    case ARCADE_UI_LESSON_RULES: draw_lesson(canvas, view); break;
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

void arcade_ui_operator_change(ArcadeConfig *config, uint8_t row, int direction)
{
    switch (row) {
    case ARCADE_UI_OP_COINS_PER_CREDIT: {
        int value = config->coins_per_credit + direction;
        config->coins_per_credit = (uint8_t)(value < 1 ? 1 : (value > 9 ? 9 : value));
        break;
    }
    case ARCADE_UI_OP_FREE_PLAY: config->free_play = !config->free_play; break;
    case ARCADE_UI_OP_CLEAN_ATTRACT: config->clean_attract = !config->clean_attract; break;
    case ARCADE_UI_OP_ATTRACT_DEMO: config->attract_demo = !config->attract_demo; break;
    case ARCADE_UI_OP_CONTINUE_SECONDS: {
        int value = config->continue_seconds + direction * 5;
        config->continue_seconds = (uint8_t)(value < 5 ? 5 : (value > 30 ? 30 : value));
        break;
    }
    case ARCADE_UI_OP_SUITS_PER_ROUND: config->suits_per_round = config->suits_per_round == 1u ? 2u : 1u; break;
    case ARCADE_UI_OP_RUNS_OFFERED: {
        /* All three, two of them, or none (the fixed trip only). */
        static const uint8_t sets[5] = {ARCADE_RUN_ALL, ARCADE_RUN_SHORT | ARCADE_RUN_REGULAR,
            ARCADE_RUN_REGULAR | ARCADE_RUN_EXTENDED, ARCADE_RUN_SHORT | ARCADE_RUN_EXTENDED, 0u};
        unsigned at = 0u;
        while (at < 5u && sets[at] != (config->runs_offered & ARCADE_RUN_ALL)) ++at;
        at = (at % 5u + (direction > 0 ? 1u : 4u)) % 5u;
        arcade_config_set_offered(config, sets[at]);
        break;
    }
    case ARCADE_UI_OP_RUN_LENGTH: {
        static const uint8_t lengths[3] = {ARCADE_ROUNDS_SHORT, ARCADE_ROUNDS_REGULAR, ARCADE_ROUNDS};
        unsigned at = config->rounds <= 3u ? 0u : config->rounds <= 6u ? 1u : 2u;
        at = (at + (direction > 0 ? 1u : 2u)) % 3u;
        arcade_config_set_rounds(config, lengths[at]);
        break;
    }
    default: break;
    }
}
