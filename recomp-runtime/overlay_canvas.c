/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Builders for the overlay canvas. Freestanding on purpose: no C library
   calls, so the screens that use it also compile to WebAssembly for the
   browser preview. */
#include "overlay_canvas.h"

#include <stddef.h>

void recomp_canvas_clear(RecompCanvas *canvas)
{
    if (canvas == NULL) return;
    canvas->count = 0u;
    canvas->text_used = 0u;
    canvas->text[0] = '\0';
}

bool recomp_canvas_empty(const RecompCanvas *canvas)
{
    return canvas == NULL || canvas->count == 0u;
}

const char *recomp_canvas_text(const RecompCanvas *canvas, const RecompCanvasItem *item)
{
    if (canvas == NULL || item == NULL || item->text == RECOMP_CANVAS_NO_TEXT ||
        item->text >= canvas->text_used) {
        return "";
    }
    return canvas->text + item->text;
}

static RecompCanvasItem *add(RecompCanvas *canvas, RecompCanvasKind kind)
{
    if (canvas == NULL || canvas->count >= RECOMP_CANVAS_MAX_ITEMS) return NULL;
    RecompCanvasItem *item = &canvas->item[canvas->count++];
    RecompCanvasItem blank = {0};
    *item = blank;
    item->kind = (uint8_t)kind;
    item->text = RECOMP_CANVAS_NO_TEXT;
    return item;
}

/* Copies text into the pool; the whole string or nothing. */
static uint16_t keep_text(RecompCanvas *canvas, const char *text)
{
    if (text == NULL) return RECOMP_CANVAS_NO_TEXT;
    uint32_t length = 0u;
    while (text[length] != '\0') ++length;
    if (canvas->text_used + length + 1u > RECOMP_CANVAS_TEXT_BYTES || canvas->text_used >= RECOMP_CANVAS_NO_TEXT) {
        return RECOMP_CANVAS_NO_TEXT;
    }
    const uint32_t at = canvas->text_used;
    for (uint32_t i = 0u; i <= length; ++i) canvas->text[at + i] = text[i];
    canvas->text_used += length + 1u;
    return (uint16_t)at;
}

static void box(RecompCanvasItem *item, float x, float y, float w, float h)
{
    item->x = x;
    item->y = y;
    item->w = w;
    item->h = h;
}

RecompCanvasItem *recomp_canvas_fill(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    uint32_t top, uint32_t bottom)
{
    if (w <= 0.0f || h <= 0.0f) return NULL;
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_FILL);
    if (item == NULL) return NULL;
    box(item, x, y, w, h);
    item->size = radius;
    item->argb = top;
    item->argb2 = bottom;
    return item;
}

RecompCanvasItem *recomp_canvas_panel(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    uint32_t top, uint32_t bottom)
{
    RecompCanvasItem *item = recomp_canvas_fill(canvas, x, y, w, h, radius, top, bottom);
    if (item != NULL) item->kind = RECOMP_CANVAS_PANEL;
    return item;
}

RecompCanvasItem *recomp_canvas_frame(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    float thickness, uint32_t argb)
{
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_FRAME);
    if (item == NULL) return NULL;
    box(item, x, y, w, h);
    item->size = radius;
    item->sweep = thickness;
    item->argb = argb;
    return item;
}

RecompCanvasItem *recomp_canvas_text_at(RecompCanvas *canvas, float x, float y, float size, RecompCanvasAlign align,
    RecompCanvasFont font, uint32_t argb, uint32_t outline, const char *text)
{
    if (text == NULL || text[0] == '\0') return NULL;
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_TEXT);
    if (item == NULL) return NULL;
    item->text = keep_text(canvas, text);
    if (item->text == RECOMP_CANVAS_NO_TEXT) {
        --canvas->count;
        return NULL;
    }
    box(item, x, y, 0.0f, size);
    item->size = size;
    item->align = (uint8_t)align;
    item->font = (uint8_t)font;
    item->argb = argb;
    item->argb2 = outline;
    return item;
}

RecompCanvasItem *recomp_canvas_arc(RecompCanvas *canvas, float cx, float cy, float radius, float thickness,
    float sweep, uint32_t argb)
{
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_ARC);
    if (item == NULL) return NULL;
    box(item, cx, cy, radius, radius);
    item->size = thickness;
    item->sweep = sweep;
    item->argb = argb;
    return item;
}

RecompCanvasItem *recomp_canvas_arrow(RecompCanvas *canvas, float x, float y, float w, float h,
    RecompCanvasAlign direction, uint32_t argb)
{
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_ARROW);
    if (item == NULL) return NULL;
    box(item, x, y, w, h);
    item->align = (uint8_t)direction;
    item->argb = argb;
    return item;
}

RecompCanvasItem *recomp_canvas_clip(RecompCanvas *canvas, float x, float y, float w, float h)
{
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_CLIP);
    if (item != NULL) box(item, x, y, w, h);
    return item;
}

RecompCanvasItem *recomp_canvas_clip_end(RecompCanvas *canvas)
{
    return add(canvas, RECOMP_CANVAS_CLIP);
}

RecompCanvasItem *recomp_canvas_sprite(RecompCanvas *canvas, RecompCanvasSprite sprite, uint16_t index, float x,
    float y, float w, float h, uint32_t argb, const char *label)
{
    RecompCanvasItem *item = add(canvas, RECOMP_CANVAS_SPRITE);
    if (item == NULL) return NULL;
    box(item, x, y, w, h);
    item->sprite = (uint16_t)sprite;
    item->index = index;
    item->argb = argb;
    item->text = keep_text(canvas, label);
    return item;
}
