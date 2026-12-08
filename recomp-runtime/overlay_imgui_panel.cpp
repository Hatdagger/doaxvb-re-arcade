#include "overlay_imgui_panel.h"

#include "overlay_canvas.h"

#include "imgui.h"

#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace {

/* The panel's text is sized for the target's height, as the game's own is:
   ImGui's 13-pixel font at kReferenceHeight lines. The font is built at that
   size once, so it stays sharp. */
constexpr float kReferenceHeight = 600.0f;
constexpr float kFontPixels = 13.0f;
constexpr float kMargin = 12.0f;
float panel_scale = 1.0f;

/* The canvas's fonts (overlay_canvas.h): body and display. Nothing is
   shipped: a font comes from RECOMP_OVERLAY_FONT / RECOMP_OVERLAY_FONT_DISPLAY,
   else from the system's own fonts, else ImGui's built-in one. The game's own
   lettering replaces these once its font texture is mapped. */
ImFont *canvas_font[2] = {nullptr, nullptr};

bool readable(const char *path)
{
    if (path == nullptr || path[0] == '\0') return false;
    std::FILE *file = std::fopen(path, "rb");
    if (file == nullptr) return false;
    std::fclose(file);
    return true;
}

ImFont *load_font(const char *variable, const char *const *candidates, float pixels)
{
    ImGuiIO &io = ImGui::GetIO();
    const char *chosen = std::getenv(variable);
    if (!readable(chosen)) {
        chosen = nullptr;
        for (const char *const *path = candidates; *path != nullptr; ++path) {
            if (readable(*path)) {
                chosen = *path;
                break;
            }
        }
    }
    return chosen != nullptr ? io.Fonts->AddFontFromFileTTF(chosen, pixels) : nullptr;
}

void load_canvas_fonts(float target_height)
{
    static const char *const body[] = {
        "C:\\Windows\\Fonts\\segoeuib.ttf", "C:\\Windows\\Fonts\\arialbd.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", nullptr};
    static const char *const display[] = {
        "C:\\Windows\\Fonts\\segoeuiz.ttf", "C:\\Windows\\Fonts\\arialbi.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold Italic.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-BoldOblique.ttf",
        "/usr/share/fonts/TTF/DejaVuSans-BoldOblique.ttf", nullptr};
    /* Baked near the size the largest headings reach, so they stay sharp. */
    float pixels = target_height / 480.0f * 40.0f;
    pixels = pixels < 32.0f ? 32.0f : (pixels > 96.0f ? 96.0f : pixels);
    canvas_font[0] = load_font("RECOMP_OVERLAY_FONT", body, pixels);
    canvas_font[1] = load_font("RECOMP_OVERLAY_FONT_DISPLAY", display, pixels);
    if (canvas_font[1] == nullptr) canvas_font[1] = canvas_font[0];
}

/* The game's own lettering and panel (overlay_canvas.h's skin), baked
   into ImGui's font atlas as custom rectangles when there is one. */
ImFont *skin_font = nullptr;
struct SkinPiece {
    int rect = -1;
    float width = 0.0f, height = 0.0f;
    ImVec2 uv0, uv1;
};
SkinPiece panel_fill[RECOMP_OVERLAY_SKIN_PIECES], panel_shadow[RECOMP_OVERLAY_SKIN_PIECES];
float panel_border = 0.0f;
bool skin_panels = false;
SkinPiece portrait[8];

void copy_into_atlas(unsigned char *atlas, int atlas_width, int x, int y, const RecompOverlaySkinImage &image, int sx,
    int sy, int width, int height)
{
    for (int row = 0; row < height; ++row) {
        const uint8_t *from = image.rgba + ((size_t)(sy + row) * image.width + (size_t)sx) * 4u;
        unsigned char *to = atlas + ((size_t)(y + row) * (size_t)atlas_width + (size_t)x) * 4u;
        for (int i = 0; i < width * 4; ++i) to[i] = from[i];
    }
}

void add_skin(const RecompOverlaySkin &skin)
{
    ImGuiIO &io = ImGui::GetIO();
    skin_font = nullptr;
    skin_panels = false;
    const bool has_font = skin.atlas.rgba != nullptr && skin.glyph_height > 0.0f;

    /* A host font with only a space; every other glyph is the game's. */
    static const ImWchar space_only[] = {0x20, 0x20, 0};
    ImFontConfig config{};
    config.SizePixels = has_font ? skin.glyph_height : 16.0f;
    config.GlyphRanges = space_only;
    if (has_font) skin_font = io.Fonts->AddFontDefault(&config);

    /* Codes the game has no letter for share its "unknown" box; lower case
       borrows the capital so names read as written. */
    const RecompOverlaySkinGlyph &box = skin.glyph[0x01];
    auto real = [&](unsigned code) {
        const RecompOverlaySkinGlyph &g = skin.glyph[code];
        return g.present && g.width != 0u && !(box.present && g.x == box.x && g.y == box.y);
    };
    int glyph_rect[256];
    unsigned glyph_from[256];
    for (unsigned code = 0u; code < 256u; ++code) {
        glyph_rect[code] = -1;
        glyph_from[code] = code;
        if (!has_font) continue;
        unsigned from = code;
        if (!real(from) && code >= 'a' && code <= 'z') from = code - 'a' + 'A';
        glyph_from[code] = from;
        if (code == 0x20u) {
            glyph_rect[code] = io.Fonts->AddCustomRectFontGlyph(skin_font, 0x20, 1, 1,
                skin.glyph[0x20].advance != 0u ? skin.glyph[0x20].advance : 16.0f);
        } else if (code > 0x20u && real(from)) {
            const RecompOverlaySkinGlyph &g = skin.glyph[from];
            glyph_rect[code] = io.Fonts->AddCustomRectFontGlyph(skin_font, (ImWchar)code, g.width, g.height,
                (float)(g.advance != 0u ? g.advance : g.width));
        }
    }
    bool pieces = skin.panel_border > 0.0f;
    for (unsigned i = 0u; i < RECOMP_OVERLAY_SKIN_PIECES && pieces; ++i) {
        pieces = skin.panel_fill[i].rgba != nullptr && skin.panel_shadow[i].rgba != nullptr;
    }
    if (pieces) {
        for (unsigned i = 0u; i < RECOMP_OVERLAY_SKIN_PIECES; ++i) {
            panel_fill[i].rect = io.Fonts->AddCustomRectRegular((int)skin.panel_fill[i].width, (int)skin.panel_fill[i].height);
            panel_shadow[i].rect =
                io.Fonts->AddCustomRectRegular((int)skin.panel_shadow[i].width, (int)skin.panel_shadow[i].height);
        }
    }

    for (unsigned girl = 0u; girl < 8u; ++girl) {
        portrait[girl] = SkinPiece{};
        if (skin.portrait[girl].rgba != nullptr) {
            portrait[girl].rect =
                io.Fonts->AddCustomRectRegular((int)skin.portrait[girl].width, (int)skin.portrait[girl].height);
        }
    }

    io.Fonts->Build();
    unsigned char *pixels = nullptr;
    int atlas_width = 0, atlas_height = 0;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &atlas_width, &atlas_height);
    if (pixels == nullptr) return;
    for (unsigned code = 0x21u; code < 256u && has_font; ++code) {
        if (glyph_rect[code] < 0) continue;
        const ImFontAtlasCustomRect *rect = io.Fonts->GetCustomRectByIndex(glyph_rect[code]);
        const RecompOverlaySkinGlyph &g = skin.glyph[glyph_from[code]];
        copy_into_atlas(pixels, atlas_width, rect->X, rect->Y, skin.atlas, g.x, g.y, g.width, g.height);
    }
    auto place = [&](SkinPiece &piece, const RecompOverlaySkinImage &image) {
        const ImFontAtlasCustomRect *rect = io.Fonts->GetCustomRectByIndex(piece.rect);
        copy_into_atlas(pixels, atlas_width, rect->X, rect->Y, image, 0, 0, (int)image.width, (int)image.height);
        io.Fonts->CalcCustomRectUV(rect, &piece.uv0, &piece.uv1);
        piece.width = (float)image.width;
        piece.height = (float)image.height;
    };
    for (unsigned girl = 0u; girl < 8u; ++girl) {
        if (portrait[girl].rect >= 0) place(portrait[girl], skin.portrait[girl]);
    }
    if (pieces) {
        for (unsigned i = 0u; i < RECOMP_OVERLAY_SKIN_PIECES; ++i) {
            place(panel_fill[i], skin.panel_fill[i]);
            place(panel_shadow[i], skin.panel_shadow[i]);
        }
        panel_border = skin.panel_border;
        skin_panels = true;
    }
}

ImU32 color(uint32_t argb)
{
    return IM_COL32((argb >> 16) & 0xffu, (argb >> 8) & 0xffu, argb & 0xffu, argb >> 24);
}

/* A piece of the atlas stretched over a box, tinted top to bottom. */
void image_quad(ImDrawList *list, ImVec2 a, ImVec2 b, ImVec2 uv0, ImVec2 uv1, ImU32 top, ImU32 bottom)
{
    if (b.x <= a.x || b.y <= a.y) return;
    list->PrimReserve(6, 4);
    const ImDrawIdx base = (ImDrawIdx)list->_VtxCurrentIdx;
    list->PrimWriteIdx(base);
    list->PrimWriteIdx((ImDrawIdx)(base + 1));
    list->PrimWriteIdx((ImDrawIdx)(base + 2));
    list->PrimWriteIdx(base);
    list->PrimWriteIdx((ImDrawIdx)(base + 2));
    list->PrimWriteIdx((ImDrawIdx)(base + 3));
    list->PrimWriteVtx(a, uv0, top);
    list->PrimWriteVtx(ImVec2(b.x, a.y), ImVec2(uv1.x, uv0.y), top);
    list->PrimWriteVtx(b, uv1, bottom);
    list->PrimWriteVtx(ImVec2(a.x, b.y), ImVec2(uv0.x, uv1.y), bottom);
}

ImU32 blend(uint32_t from, uint32_t to, float t)
{
    auto mix = [&](unsigned shift) {
        const float x = (float)((from >> shift) & 0xffu), y = (float)((to >> shift) & 0xffu);
        return (uint32_t)(x + (y - x) * t + 0.5f) << shift;
    };
    return color(mix(24) | mix(16) | mix(8) | mix(0));
}

/* The texture rectangle a 9-slice piece is drawn from. Corners keep the
   whole piece, inset half a texel so the atlas's neighbours never bleed
   in; a piece that stretches samples only its middle texel along the
   stretch, so the mask's own edge shading cannot smear into bands. */
void slice_uv(const SkinPiece &piece, int row, int column, ImVec2 &uv0, ImVec2 &uv1)
{
    const ImVec2 half(ImGui::GetIO().Fonts->TexUvScale.x * 0.5f, ImGui::GetIO().Fonts->TexUvScale.y * 0.5f);
    uv0 = ImVec2(piece.uv0.x + half.x, piece.uv0.y + half.y);
    uv1 = ImVec2(piece.uv1.x - half.x, piece.uv1.y - half.y);
    if (column == 1) uv0.x = uv1.x = (piece.uv0.x + piece.uv1.x) * 0.5f;
    if (row == 1) uv0.y = uv1.y = (piece.uv0.y + piece.uv1.y) * 0.5f;
}

/* The game's rounded panel: its shadow, then the white fill tinted. The
   corners keep the pieces' own size; the edges and centre stretch. The
   tint runs top to bottom over the whole panel, so the caps and the body
   share one gradient. */
void draw_skin_panel(ImDrawList *list, ImVec2 a, ImVec2 b, float sy, uint32_t top, uint32_t bottom)
{
    float left = panel_fill[0].width * sy, right = panel_fill[2].width * sy;
    float upper = panel_fill[0].height * sy, lower = panel_fill[6].height * sy;
    if (left <= 0.0f) left = right = upper = lower = panel_border * sy;
    /* A panel smaller than its corners shrinks them evenly. */
    const float fit_x = b.x - a.x < left + right ? (b.x - a.x) / (left + right) : 1.0f;
    const float fit_y = b.y - a.y < upper + lower ? (b.y - a.y) / (upper + lower) : 1.0f;
    const float xs[4] = {a.x, a.x + left * fit_x, b.x - right * fit_x, b.x};
    const float ys[4] = {a.y, a.y + upper * fit_y, b.y - lower * fit_y, b.y};
    const float height = b.y - a.y > 0.0f ? b.y - a.y : 1.0f;
    const uint32_t shade = (uint32_t)(((top >> 24) * 0x60u) / 0xffu) << 24;
    list->PushTextureID(ImGui::GetIO().Fonts->TexID);
    for (int pass = 0; pass < 2; ++pass) {
        const SkinPiece *pieces = pass == 0 ? panel_shadow : panel_fill;
        for (int row = 0; row < 3; ++row) {
            for (int column = 0; column < 3; ++column) {
                const SkinPiece &piece = pieces[row * 3 + column];
                const ImVec2 p0(xs[column], ys[row]), p1(xs[column + 1], ys[row + 1]);
                ImVec2 uv0, uv1;
                slice_uv(piece, row, column, uv0, uv1);
                const ImU32 c0 = pass == 0 ? color(shade) : blend(top, bottom, (p0.y - a.y) / height);
                const ImU32 c1 = pass == 0 ? color(shade) : blend(top, bottom, (p1.y - a.y) / height);
                image_quad(list, p0, p1, uv0, uv1, c0, c1);
            }
        }
    }
    list->PopTextureID();
}

/* The stand-in panel: a soft shadow, a rounded gradient and a light rim. */
void draw_drawn_panel(ImDrawList *list, ImVec2 a, ImVec2 b, float sy, float radius, uint32_t top, uint32_t bottom)
{
    const uint32_t shade = (uint32_t)(((top >> 24) * 0x55u) / 0xffu) << 24 | 0x001020u;
    list->AddRectFilled(ImVec2(a.x + 3.0f * sy, a.y + 5.0f * sy), ImVec2(b.x + 3.0f * sy, b.y + 5.0f * sy), color(shade), radius);
    if (b.y - a.y <= 2.0f * radius) {
        list->AddRectFilled(a, b, color(top), radius);
    } else {
        list->AddRectFilled(a, ImVec2(b.x, a.y + radius), color(top), radius, ImDrawFlags_RoundCornersTop);
        list->AddRectFilledMultiColor(ImVec2(a.x, a.y + radius), ImVec2(b.x, b.y - radius), color(top), color(top),
            color(bottom), color(bottom));
        list->AddRectFilled(ImVec2(a.x, b.y - radius), b, color(bottom), radius, ImDrawFlags_RoundCornersBottom);
    }
    const uint32_t rim = (top & 0xff000000u) | 0x9fdff5u;
    list->AddRect(ImVec2(a.x + 2.0f * sy, a.y + 2.0f * sy), ImVec2(b.x - 2.0f * sy, b.y - 2.0f * sy), color(rim),
        radius - 2.0f * sy, 0, 1.5f * sy);
}

RecompCanvas canvas;

/* Draws the published canvas in the 640 x 480 space at left, top, scale sy. */
void draw_canvas(ImDrawList *list, float width, float left, float top, float sy)
{
    recomp_overlay_canvas_take(&canvas);
    int clips = 0;
    for (uint32_t i = 0u; i < canvas.count; ++i) {
        const RecompCanvasItem &it = canvas.item[i];
        const char *text = it.text != RECOMP_CANVAS_NO_TEXT && it.text < canvas.text_used ? canvas.text + it.text : "";
        /* Right-anchored items keep their distance from the window's edge. */
        const float origin = (it.flags & RECOMP_CANVAS_ANCHOR_RIGHT) != 0u ? width - 640.0f * sy : left;
        const ImVec2 a(origin + it.x * sy, top + it.y * sy), b(origin + (it.x + it.w) * sy, top + (it.y + it.h) * sy);
        switch (it.kind) {
        case RECOMP_CANVAS_FILL: {
            const float x0 = (it.flags & RECOMP_CANVAS_FULL_WIDTH) != 0u ? 0.0f : a.x;
            const float x1 = (it.flags & RECOMP_CANVAS_FULL_WIDTH) != 0u ? width : b.x;
            const float r = it.size * sy;
            if (it.argb == it.argb2) {
                list->AddRectFilled(ImVec2(x0, a.y), ImVec2(x1, b.y), color(it.argb), r);
            } else if (r <= 0.0f || b.y - a.y <= 2.0f * r) {
                list->AddRectFilledMultiColor(ImVec2(x0, a.y), ImVec2(x1, b.y), color(it.argb), color(it.argb),
                    color(it.argb2), color(it.argb2));
            } else {
                /* Rounded caps in the end colours, the gradient between. */
                list->AddRectFilled(ImVec2(x0, a.y), ImVec2(x1, a.y + r), color(it.argb), r, ImDrawFlags_RoundCornersTop);
                list->AddRectFilledMultiColor(ImVec2(x0, a.y + r), ImVec2(x1, b.y - r), color(it.argb), color(it.argb),
                    color(it.argb2), color(it.argb2));
                list->AddRectFilled(ImVec2(x0, b.y - r), ImVec2(x1, b.y), color(it.argb2), r,
                    ImDrawFlags_RoundCornersBottom);
            }
            break;
        }
        case RECOMP_CANVAS_FRAME:
            list->AddRect(a, b, color(it.argb), it.size * sy, 0, it.sweep * sy);
            break;
        case RECOMP_CANVAS_TEXT: {
            ImFont *font = skin_font != nullptr ? skin_font : canvas_font[it.font != 0u ? 1 : 0];
            if (font == nullptr) font = ImGui::GetFont();
            const float size = it.size * sy;
            const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
            ImVec2 at = a;
            if (it.align == RECOMP_CANVAS_CENTER) at.x -= extent.x * 0.5f;
            if (it.align == RECOMP_CANVAS_RIGHT) at.x -= extent.x;
            if ((it.argb2 >> 24) != 0u) {
                const float o = size * 0.07f > 1.0f ? size * 0.07f : 1.0f;
                static const float dirs[8][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}, {-0.7f, -0.7f}, {0.7f, -0.7f},
                    {-0.7f, 0.7f}, {0.7f, 0.7f}};
                for (const auto &d : dirs) {
                    list->AddText(font, size, ImVec2(at.x + d[0] * o, at.y + d[1] * o), color(it.argb2), text);
                }
            }
            list->AddText(font, size, at, color(it.argb), text);
            break;
        }
        case RECOMP_CANVAS_ARC: {
            const float sweep = it.sweep < 0.0f ? 0.0f : (it.sweep > 1.0f ? 1.0f : it.sweep);
            const float pi = 3.14159265f, a0 = -pi * 0.5f, a1 = a0 + 2.0f * pi * sweep;
            if (it.size > 0.0f) {
                list->PathArcTo(a, (it.w - it.size * 0.5f) * sy, a0, a1, 48);
                list->PathStroke(color(it.argb), 0, it.size * sy);
            } else if (sweep >= 1.0f) {
                list->AddCircleFilled(a, it.w * sy, color(it.argb), 48);
            } else {
                list->PathLineTo(a);
                list->PathArcTo(a, it.w * sy, a0, a1, 48);
                list->PathFillConvex(color(it.argb));
            }
            break;
        }
        case RECOMP_CANVAS_ARROW: {
            const float mx = (a.x + b.x) * 0.5f, my = (a.y + b.y) * 0.5f;
            if (it.align == RECOMP_CANVAS_UP) {
                list->AddTriangleFilled(ImVec2(mx, a.y), ImVec2(b.x, b.y), ImVec2(a.x, b.y), color(it.argb));
            } else if (it.align == RECOMP_CANVAS_DOWN) {
                list->AddTriangleFilled(ImVec2(a.x, a.y), ImVec2(b.x, a.y), ImVec2(mx, b.y), color(it.argb));
            } else if (it.align == RECOMP_CANVAS_LEFT) {
                list->AddTriangleFilled(ImVec2(b.x, a.y), ImVec2(b.x, b.y), ImVec2(a.x, my), color(it.argb));
            } else {
                list->AddTriangleFilled(ImVec2(a.x, a.y), ImVec2(b.x, my), ImVec2(a.x, b.y), color(it.argb));
            }
            break;
        }
        case RECOMP_CANVAS_PANEL:
            if (skin_panels) draw_skin_panel(list, a, b, sy, it.argb, it.argb2);
            else draw_drawn_panel(list, a, b, sy, it.size * sy, it.argb, it.argb2);
            break;
        case RECOMP_CANVAS_CLIP:
            if (it.w > 0.0f) {
                list->PushClipRect(a, b, true);
                ++clips;
            } else if (clips > 0) {
                list->PopClipRect();
                --clips;
            }
            break;
        case RECOMP_CANVAS_SPRITE: {
            const ImVec2 centre((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const float r = (b.x - a.x < b.y - a.y ? b.x - a.x : b.y - a.y) * 0.5f;
            if (it.sprite == RECOMP_CANVAS_SPRITE_GIRL && it.index < 8u && portrait[it.index].width > 0.0f) {
                /* The user's own portrait, in a rounded frame: the top-centred
                   part of the box's shape (a square card shows the face,
                   a 4:5 box the whole picture). */
                const SkinPiece &pic = portrait[it.index];
                ImVec2 uv0 = pic.uv0, uv1 = pic.uv1;
                const float box = (b.x - a.x) / (b.y - a.y > 0.0f ? b.y - a.y : 1.0f);
                const float image = pic.width / (pic.height > 0.0f ? pic.height : 1.0f);
                if (box > image) {
                    uv1.y = uv0.y + (uv1.y - uv0.y) * image / box;
                } else if (box < image) {
                    const float keep = box / image, du = uv1.x - uv0.x;
                    uv0.x += du * (1.0f - keep) * 0.5f;
                    uv1.x = uv0.x + du * keep;
                }
                const ImU32 tint = IM_COL32(255, 255, 255, it.argb >> 24);
                const float corner = (b.x - a.x > b.y - a.y ? b.y - a.y : b.x - a.x) * 0.15f;
                list->AddImageRounded(ImGui::GetIO().Fonts->TexID, a, b, uv0, uv1, tint, corner);
                list->AddRect(a, b, IM_COL32(255, 255, 255, (it.argb >> 24) * 220u / 255u), corner, 0,
                    r * 0.08f > 3.0f ? 3.0f : r * 0.08f);
                break;
            }
            /* Stand-in until the game's portraits and suit icons are mapped. */
            if (it.sprite == RECOMP_CANVAS_SPRITE_SUIT) {
                list->AddRectFilled(a, b, IM_COL32(255, 255, 255, 140), r * 0.36f);
                list->AddRectFilled(ImVec2(centre.x - r * 0.5f, centre.y - r * 0.5f),
                    ImVec2(centre.x + r * 0.5f, centre.y + r * 0.5f), color(it.argb), r * 0.2f);
            } else {
                list->AddCircleFilled(centre, r, color(it.argb), 40);
                list->AddCircle(centre, r, IM_COL32(255, 255, 255, 220), 40, r * 0.08f);
            }
            if (text[0] != '\0') {
                ImFont *font = canvas_font[1] != nullptr ? canvas_font[1] : ImGui::GetFont();
                const float size = r * 1.1f;
                const ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
                list->AddText(font, size, ImVec2(centre.x - extent.x * 0.5f, centre.y - extent.y * 0.5f),
                    IM_COL32(255, 255, 255, 255), text);
            }
            break;
        }
        default:
            break;
        }
    }
    while (clips-- > 0) list->PopClipRect();
}

}  // namespace

void recomp_overlay_imgui_style(float target_height)
{
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.LogFilename = nullptr;
    panel_scale = target_height > kReferenceHeight ? target_height / kReferenceHeight : 1.0f;
    ImFontConfig font{};
    font.SizePixels = kFontPixels * panel_scale;
    io.Fonts->AddFontDefault(&font);
    load_canvas_fonts(target_height);
    if (const RecompOverlaySkin *skin = recomp_overlay_skin()) add_skin(*skin);
    ImGui::StyleColorsDark();
    ImGuiStyle &style = ImGui::GetStyle();
    style.WindowRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.02f, 0.06f, 0.10f, 0.62f);
    style.ScaleAllSizes(panel_scale);
}

void recomp_overlay_imgui_build(const RecompOverlayText &text, const RecompOverlayQuad *screen,
    uint32_t screen_count, float width, float height)
{
    const float scale = panel_scale;
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    // The screen's 640 x 480 space fits the window, centered, as the presenters letterbox the game.
    const float sy = width * 480.0f < height * 640.0f ? width / 640.0f : height / 480.0f;
    const float left = (width - 640.0f * sy) * 0.5f, top = (height - 480.0f * sy) * 0.5f;
    ImDrawList *list = ImGui::GetBackgroundDrawList();
    for (uint32_t i = 0u; i < screen_count; ++i) {
        const RecompOverlayQuad &q = screen[i];
        const ImU32 fill = IM_COL32((q.argb >> 16) & 0xffu, (q.argb >> 8) & 0xffu, q.argb & 0xffu, q.argb >> 24);
        list->AddRectFilled(ImVec2(left + q.x * sy, top + q.y * sy),
            ImVec2(left + (q.x + q.width) * sy, top + (q.y + q.height) * sy), fill);
    }
    draw_canvas(list, width, left, top, sy);
    if (text.title[0] != '\0' || text.count != 0u) {
        ImGui::SetNextWindowPos(ImVec2(kMargin * scale, kMargin * scale));
        ImGui::Begin("recomp-overlay-panel", nullptr, flags);
        if (text.title[0] != '\0') {
            ImGui::TextColored(ImVec4(1.0f, 0.86f, 0.35f, 1.0f), "%s", text.title);
        }
        for (unsigned i = 0u; i < text.count; ++i) ImGui::TextUnformatted(text.line[i]);
        ImGui::End();
    }
    if (text.hint[0] != '\0') {
        ImGui::SetNextWindowPos(ImVec2(width * 0.5f, height - kMargin * scale), 0, ImVec2(0.5f, 1.0f));
        ImGui::Begin("recomp-overlay-hint", nullptr, flags);
        /* Each line of the hint is centred on its own. */
        const char *line = text.hint;
        while (*line != '\0') {
            const char *end = line;
            while (*end != '\0' && *end != '\n') ++end;
            const float line_width = ImGui::CalcTextSize(line, end).x;
            const float room = ImGui::GetContentRegionAvail().x;
            if (room > line_width) ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (room - line_width) * 0.5f);
            ImGui::TextUnformatted(line, end);
            line = *end == '\n' ? end + 1 : end;
        }
        ImGui::End();
    }
}
