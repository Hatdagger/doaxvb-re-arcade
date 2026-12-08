/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef DOAXBV_RECOMP_OVERLAY_CANVAS_H
#define DOAXBV_RECOMP_OVERLAY_CANVAS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* A retained list of shapes and text the runtime draws over the game in the
   same 640 x 480 space as overlay_screen.h (kept 4:3 and centred on the
   window): rounded panels with a vertical gradient, outlines, arcs, arrows,
   clip rectangles, outlined text in a proportional font, and sprite slots.

   The list is plain data. Screens such as arcade_ui.c fill one a frame and
   hand it over with recomp_overlay_canvas_publish(); the presenter's ImGui
   drawer takes the latest and draws it. The same list can be drawn by any
   other painter, such as the browser preview in tools/arcade-ui-preview.

   Building a canvas needs no C library, so the screens that fill one also
   build freestanding (the preview compiles them to WebAssembly). */

enum {
    RECOMP_CANVAS_MAX_ITEMS = 1024u,
    RECOMP_CANVAS_TEXT_BYTES = 16384u,
};

typedef enum RecompCanvasKind {
    /* Rounded rectangle, argb at the top blending to argb2 at the bottom;
       size is the corner radius. */
    RECOMP_CANVAS_FILL = 0,
    /* Rounded outline; size is the corner radius, sweep the line width. */
    RECOMP_CANVAS_FRAME,
    /* Text at x, y (aligned by align), size pixels high, in argb with an
       outline of argb2 when its alpha is not 0. */
    RECOMP_CANVAS_TEXT,
    /* A ring or disc centred on x, y with radius w; size is the line width
       (0 fills it), sweep the part of the circle drawn clockwise from 12
       o'clock (1 is the whole circle). */
    RECOMP_CANVAS_ARC,
    /* A triangle filling the box x, y, w, h, pointing as align says. */
    RECOMP_CANVAS_ARROW,
    /* Clips later items to x, y, w, h; a clip with w == 0 ends it. */
    RECOMP_CANVAS_CLIP,
    /* A picture from the game's own files (RecompCanvasSprite + index), in
       the box x, y, w, h. A painter without it draws a stand-in: a disc in
       argb with the text, if any, on it. */
    RECOMP_CANVAS_SPRITE,
    /* A menu panel in the game's own style: its rounded 9-slice frame and
       drop shadow from the user's disc, the fill tinted argb at the top to
       argb2 at the bottom. A painter without the game's pieces draws a
       rounded gradient with a soft shadow; size is that corner radius. */
    RECOMP_CANVAS_PANEL,
} RecompCanvasKind;

/* Text alignment, or an arrow's direction. */
typedef enum RecompCanvasAlign {
    RECOMP_CANVAS_LEFT = 0,
    RECOMP_CANVAS_CENTER = 1,
    RECOMP_CANVAS_RIGHT = 2,
    RECOMP_CANVAS_UP = 3,
    RECOMP_CANVAS_DOWN = 4,
} RecompCanvasAlign;

typedef enum RecompCanvasFont {
    RECOMP_CANVAS_FONT_BODY = 0,
    /* Headings: bold italic where the painter has one. */
    RECOMP_CANVAS_FONT_DISPLAY = 1,
} RecompCanvasFont;

typedef enum RecompCanvasFlag {
    /* A fill that runs past the 4:3 space to the window's left and right
       edges, such as a banner or a dimmed backdrop. */
    RECOMP_CANVAS_FULL_WIDTH = 1u << 0,
    /* Placed from the window's right edge rather than the 4:3 space's:
       x keeps its distance from 640 as a distance from the window's edge. */
    RECOMP_CANVAS_ANCHOR_RIGHT = 1u << 1,
} RecompCanvasFlag;

typedef enum RecompCanvasSprite {
    RECOMP_CANVAS_SPRITE_GIRL = 0,   /* index: girl 0..7 (inventory order) */
    RECOMP_CANVAS_SPRITE_SUIT = 1,   /* index: swimsuit item id */
    RECOMP_CANVAS_SPRITE_LOCKED = 2, /* a suit not unlocked yet */
} RecompCanvasSprite;

typedef struct RecompCanvasItem {
    uint8_t kind;
    uint8_t align;
    uint8_t font;
    uint8_t flags;
    uint16_t text; /* offset into the text pool; 0xFFFF for none */
    uint16_t sprite;
    uint16_t index;
    uint16_t reserved;
    float x, y, w, h;
    float size;
    float sweep;
    uint32_t argb, argb2;
} RecompCanvasItem;

typedef struct RecompCanvas {
    RecompCanvasItem item[RECOMP_CANVAS_MAX_ITEMS];
    uint32_t count;
    uint32_t text_used;
    char text[RECOMP_CANVAS_TEXT_BYTES];
} RecompCanvas;

enum { RECOMP_CANVAS_NO_TEXT = 0xFFFFu };

void recomp_canvas_clear(RecompCanvas *canvas);
bool recomp_canvas_empty(const RecompCanvas *canvas);
/* The item's text, or "" when it has none. */
const char *recomp_canvas_text(const RecompCanvas *canvas, const RecompCanvasItem *item);

/* Builders. Each returns the item added, or NULL when the canvas is full. */
RecompCanvasItem *recomp_canvas_fill(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    uint32_t top, uint32_t bottom);
RecompCanvasItem *recomp_canvas_panel(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    uint32_t top, uint32_t bottom);
RecompCanvasItem *recomp_canvas_frame(RecompCanvas *canvas, float x, float y, float w, float h, float radius,
    float thickness, uint32_t argb);
RecompCanvasItem *recomp_canvas_text_at(RecompCanvas *canvas, float x, float y, float size, RecompCanvasAlign align,
    RecompCanvasFont font, uint32_t argb, uint32_t outline, const char *text);
RecompCanvasItem *recomp_canvas_arc(RecompCanvas *canvas, float cx, float cy, float radius, float thickness,
    float sweep, uint32_t argb);
RecompCanvasItem *recomp_canvas_arrow(RecompCanvas *canvas, float x, float y, float w, float h,
    RecompCanvasAlign direction, uint32_t argb);
RecompCanvasItem *recomp_canvas_clip(RecompCanvas *canvas, float x, float y, float w, float h);
RecompCanvasItem *recomp_canvas_clip_end(RecompCanvas *canvas);
RecompCanvasItem *recomp_canvas_sprite(RecompCanvas *canvas, RecompCanvasSprite sprite, uint16_t index, float x,
    float y, float w, float h, uint32_t argb, const char *label);

/* ---- Skin: the game's own lettering and panels ------------------------- */

/* Pictures a painter can draw the canvas with in place of its stand-ins,
   read from the user's disc at run time; nothing of the game ships. */
typedef struct RecompOverlaySkinImage {
    uint32_t width, height;
    const uint8_t *rgba; /* straight alpha */
} RecompOverlaySkinImage;

typedef struct RecompOverlaySkinGlyph {
    uint16_t x, y, width, height; /* in font.atlas */
    uint16_t advance;
    bool present;
} RecompOverlaySkinGlyph;

/* Panel pieces in 9-slice order: top-left, top, top-right, left, centre,
   right, bottom-left, bottom, bottom-right. */
enum { RECOMP_OVERLAY_SKIN_PIECES = 9 };

typedef struct RecompOverlaySkin {
    /* White glyphs with coverage as alpha, tinted when drawn; by Latin-1
       code. glyph_height is the common cell height. */
    RecompOverlaySkinImage atlas;
    RecompOverlaySkinGlyph glyph[256];
    float glyph_height;
    /* White masks tinted when drawn; border is the 9-slice inset in the
       640 x 480 space. */
    RecompOverlaySkinImage panel_fill[RECOMP_OVERLAY_SKIN_PIECES];
    RecompOverlaySkinImage panel_shadow[RECOMP_OVERLAY_SKIN_PIECES];
    float panel_border;
    /* Portraits by girl (inventory order) for RECOMP_CANVAS_SPRITE_GIRL,
       any shape (the user's are 4:5); each sprite box shows the top-centred
       part of the same shape as the box. rgba NULL where there is none. */
    RecompOverlaySkinImage portrait[8];
} RecompOverlaySkin;

/* The game side names a loader before the first overlay is drawn; the
   presenter's drawer calls it once, on its own thread, when it builds its
   fonts. A loader returns NULL when the pictures cannot be read, and the
   painter keeps its stand-ins. */
typedef const RecompOverlaySkin *(*RecompOverlaySkinLoader)(void);
void recomp_overlay_set_skin_loader(RecompOverlaySkinLoader loader);
/* The skin, loaded on first call; NULL when there is none. */
const RecompOverlaySkin *recomp_overlay_skin(void);

/* The game side hands a finished canvas over once a frame; the presenter's
   drawer takes a copy of the latest. Defined in overlay_text.c beside the
   other overlay channels. */
void recomp_overlay_canvas_publish(const RecompCanvas *canvas);
void recomp_overlay_canvas_take(RecompCanvas *canvas);
/* True when the last canvas published has something to draw. */
bool recomp_overlay_canvas_pending(void);

#ifdef __cplusplus
}
#endif

#endif
