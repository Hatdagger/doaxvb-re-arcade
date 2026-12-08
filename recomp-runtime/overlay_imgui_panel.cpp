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

ImU32 color(uint32_t argb)
{
    return IM_COL32((argb >> 16) & 0xffu, (argb >> 8) & 0xffu, argb & 0xffu, argb >> 24);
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
            ImFont *font = canvas_font[it.font != 0u ? 1 : 0];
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
            /* Stand-in until the game's portraits and suit icons are mapped. */
            const ImVec2 centre((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            const float r = (b.x - a.x < b.y - a.y ? b.x - a.x : b.y - a.y) * 0.5f;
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
