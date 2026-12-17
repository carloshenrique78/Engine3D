#include "hud.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

// Fonte compacta 3x5: "standart"
static constexpr BitmapGlyph GLYPHS_STANDART_3X5[] = {
    { ' ', { 0x0, 0x0, 0x0, 0x0, 0x0 } },
    { '0', { 0x7, 0x5, 0x5, 0x5, 0x7 } },
    { '1', { 0x2, 0x6, 0x2, 0x2, 0x7 } },
    { '2', { 0x7, 0x1, 0x7, 0x4, 0x7 } },
    { '3', { 0x7, 0x1, 0x3, 0x1, 0x7 } },
    { '4', { 0x5, 0x5, 0x7, 0x1, 0x1 } },
    { '5', { 0x7, 0x4, 0x7, 0x1, 0x7 } },
    { '6', { 0x7, 0x4, 0x7, 0x5, 0x7 } },
    { '7', { 0x7, 0x1, 0x1, 0x2, 0x2 } },
    { '8', { 0x7, 0x5, 0x7, 0x5, 0x7 } },
    { '9', { 0x7, 0x5, 0x7, 0x1, 0x7 } },
    { 'A', { 0x2, 0x5, 0x7, 0x5, 0x5 } },
    { 'B', { 0x6, 0x5, 0x6, 0x5, 0x6 } },
    { 'C', { 0x3, 0x4, 0x4, 0x4, 0x3 } },
    { 'D', { 0x6, 0x5, 0x5, 0x5, 0x6 } },
    { 'E', { 0x7, 0x4, 0x6, 0x4, 0x7 } },
    { 'F', { 0x7, 0x4, 0x6, 0x4, 0x4 } },
    { 'G', { 0x3, 0x4, 0x5, 0x5, 0x3 } },
    { 'H', { 0x5, 0x5, 0x7, 0x5, 0x5 } },
    { 'I', { 0x7, 0x2, 0x2, 0x2, 0x7 } },
    { 'J', { 0x1, 0x1, 0x1, 0x5, 0x2 } },
    { 'K', { 0x5, 0x5, 0x6, 0x5, 0x5 } },
    { 'L', { 0x4, 0x4, 0x4, 0x4, 0x7 } },
    { 'M', { 0x5, 0x7, 0x7, 0x5, 0x5 } },
    { 'N', { 0x6, 0x5, 0x5, 0x5, 0x5 } },
    { 'O', { 0x2, 0x5, 0x5, 0x5, 0x2 } },
    { 'P', { 0x6, 0x5, 0x6, 0x4, 0x4 } },
    { 'Q', { 0x2, 0x5, 0x5, 0x7, 0x3 } },
    { 'R', { 0x6, 0x5, 0x6, 0x5, 0x5 } },
    { 'S', { 0x3, 0x4, 0x2, 0x1, 0x6 } },
    { 'T', { 0x7, 0x2, 0x2, 0x2, 0x2 } },
    { 'U', { 0x5, 0x5, 0x5, 0x5, 0x7 } },
    { 'V', { 0x5, 0x5, 0x5, 0x5, 0x2 } },
    { 'W', { 0x5, 0x5, 0x7, 0x7, 0x5 } },
    { 'X', { 0x5, 0x5, 0x2, 0x5, 0x5 } },
    { 'Y', { 0x5, 0x5, 0x2, 0x2, 0x2 } },
    { 'Z', { 0x7, 0x1, 0x2, 0x4, 0x7 } },
    { ':', { 0x0, 0x2, 0x0, 0x2, 0x0 } },
    { '.', { 0x0, 0x0, 0x0, 0x0, 0x2 } },
    { ',', { 0x0, 0x0, 0x0, 0x2, 0x4 } },
    { '-', { 0x0, 0x0, 0x7, 0x0, 0x0 } },
    { '+', { 0x0, 0x2, 0x7, 0x2, 0x0 } },
    { '/', { 0x1, 0x1, 0x2, 0x4, 0x4 } },
    { '(', { 0x1, 0x2, 0x2, 0x2, 0x1 } },
    { ')', { 0x4, 0x2, 0x2, 0x2, 0x4 } },
    { '[', { 0x3, 0x2, 0x2, 0x2, 0x3 } },
    { ']', { 0x6, 0x2, 0x2, 0x2, 0x6 } },
    { '|', { 0x2, 0x2, 0x2, 0x2, 0x2 } },
    { '%', { 0x5, 0x1, 0x2, 0x4, 0x5 } },
    { '>', { 0x4, 0x2, 0x1, 0x2, 0x4 } },
    { '!', { 0x2, 0x2, 0x2, 0x0, 0x2 } },
    { '_', { 0x0, 0x0, 0x0, 0x0, 0x7 } }
};

static constexpr BitmapFont FONT_STANDART = {
    "standart",
    3,
    5,
    4,
    7,
    GLYPHS_STANDART_3X5,
    static_cast<u32>(sizeof(GLYPHS_STANDART_3X5) / sizeof(GLYPHS_STANDART_3X5[0]))
};

static const BitmapFont* g_fonts[HUD_MAX_FONTS] = {
    &FONT_STANDART
};
static u32 g_font_count = 1;

bool hud_register_font(const BitmapFont* font) {
    if (!font || !font->name || !font->glyphs || font->glyph_count == 0) return false;
    for (u32 i = 0; i < g_font_count; ++i) {
        if (std::strcmp(g_fonts[i]->name, font->name) == 0) {
            g_fonts[i] = font;
            return true;
        }
    }
    if (g_font_count >= HUD_MAX_FONTS) return false;
    g_fonts[g_font_count++] = font;
    return true;
}

const BitmapFont* hud_find_font(const char* name) {
    if (!name || name[0] == '\0') return &FONT_STANDART;
    for (u32 i = 0; i < g_font_count; ++i) {
        if (g_fonts[i] && std::strcmp(g_fonts[i]->name, name) == 0) {
            return g_fonts[i];
        }
    }
    return &FONT_STANDART;
}

static const u8* find_glyph_rows(const BitmapFont* font, char c) {
    const BitmapFont* f = font ? font : &FONT_STANDART;
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - ('a' - 'A'));
    }
    for (u32 i = 0; i < f->glyph_count; ++i) {
        if (f->glyphs[i].ch == c) return f->glyphs[i].rows;
    }
    return f->glyphs[0].rows;
}

static void draw_glyph(Framebuffer* fb, const BitmapFont* font, i32 x, i32 y, char ch, u32 color) {
    const BitmapFont* f = font ? font : &FONT_STANDART;
    const u8* rows = find_glyph_rows(f, ch);
    for (i32 ry = 0; ry < f->height; ++ry) {
        i32 py = y + ry;
        if (py < 0 || py >= fb->height) continue;
        u8 bits = rows[ry];
        for (i32 rx = 0; rx < f->width; ++rx) {
            if (bits & (1u << (f->width - 1 - rx))) {
                i32 px = x + rx;
                if (px >= 0 && px < fb->width) {
                    fb->pixels[py * fb->width + px] = color;
                }
            }
        }
    }
}

i32 hud_measure_text(const BitmapFont* font, const char* text) {
    if (!text || text[0] == '\0') return 0;
    const BitmapFont* f = font ? font : &FONT_STANDART;
    i32 len = static_cast<i32>(std::strlen(text));
    return len * f->advance_x - (f->advance_x - f->width);
}

void hud_draw_text(Framebuffer* fb, i32 x, i32 y, const char* text, u32 color, const char* font_name) {
    if (!fb || !fb->pixels || !text) return;
    const BitmapFont* f = hud_find_font(font_name);
    i32 cx = x;
    for (const char* p = text; *p; ++p) {
        draw_glyph(fb, f, cx, y, *p, color);
        cx += f->advance_x;
    }
}

static bool try_parse_font_tag(const char* p, const BitmapFont** out_font, const char** out_next) {
    constexpr const char* PREFIX = "{font:";
    constexpr size_t PREFIX_LEN = 6;
    if (std::strncmp(p, PREFIX, PREFIX_LEN) != 0) return false;

    const char* end = std::strchr(p + PREFIX_LEN, '}');
    if (!end) return false;

    size_t name_len = static_cast<size_t>(end - (p + PREFIX_LEN));
    if (name_len == 0 || name_len >= 32) return false;

    char name_buf[32]{};
    std::memcpy(name_buf, p + PREFIX_LEN, name_len);
    name_buf[name_len] = '\0';

    if (out_font) *out_font = hud_find_font(name_buf);
    if (out_next) *out_next = end + 1;
    return true;
}

i32 hud_measure_text_rich(const char* text, const char* default_font) {
    if (!text || text[0] == '\0') return 0;
    const BitmapFont* cur_font = hud_find_font(default_font);
    i32 width = 0;
    i32 trailing_gap = 0;

    const char* p = text;
    while (*p) {
        const BitmapFont* switched = nullptr;
        const char* next_p = nullptr;
        if (try_parse_font_tag(p, &switched, &next_p)) {
            cur_font = switched;
            p = next_p;
            continue;
        }
        width += cur_font->advance_x;
        trailing_gap = cur_font->advance_x - cur_font->width;
        ++p;
    }
    return width > 0 ? (width - trailing_gap) : 0;
}

void hud_draw_text_rich(Framebuffer* fb, i32 x, i32 y, const char* text, u32 color, const char* default_font) {
    if (!fb || !fb->pixels || !text) return;
    const BitmapFont* base_font = hud_find_font(default_font);
    const BitmapFont* cur_font = base_font;

    // Descobre a maior altura na linha para alinhar fontes diferentes pela base (baseline)
    i32 max_h = base_font->height;
    for (const char* scan = text; *scan; ) {
        const BitmapFont* switched = nullptr;
        const char* next_scan = nullptr;
        if (try_parse_font_tag(scan, &switched, &next_scan)) {
            if (switched->height > max_h) max_h = switched->height;
            scan = next_scan;
        } else {
            ++scan;
        }
    }

    i32 cx = x;
    const char* p = text;
    while (*p) {
        const BitmapFont* switched = nullptr;
        const char* next_p = nullptr;
        if (try_parse_font_tag(p, &switched, &next_p)) {
            cur_font = switched;
            p = next_p;
            continue;
        }
        i32 baseline_offset = max_h - cur_font->height;
        draw_glyph(fb, cur_font, cx, y + baseline_offset, *p, color);
        cx += cur_font->advance_x;
        ++p;
    }
}

static void fill_rect_alpha(Framebuffer* fb, i32 x0, i32 y0, i32 w, i32 h, u8 r, u8 g, u8 b, u8 alpha) {
    if (!fb || !fb->pixels || w <= 0 || h <= 0) return;
    i32 x1 = std::min(fb->width, x0 + w);
    i32 y1 = std::min(fb->height, y0 + h);
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);

    u32 inv_a = 255u - static_cast<u32>(alpha);
    u32 sr = static_cast<u32>(r) * static_cast<u32>(alpha);
    u32 sg = static_cast<u32>(g) * static_cast<u32>(alpha);
    u32 sb = static_cast<u32>(b) * static_cast<u32>(alpha);

    for (i32 y = y0; y < y1; ++y) {
        u32* row = fb->pixels + y * fb->width;
        for (i32 x = x0; x < x1; ++x) {
            u32 dst = row[x];
            u32 dr = (dst >> 16) & 0xFFu;
            u32 dg = (dst >> 8) & 0xFFu;
            u32 db = dst & 0xFFu;
            u8 out_r = static_cast<u8>((sr + dr * inv_a) / 255u);
            u8 out_g = static_cast<u8>((sg + dg * inv_a) / 255u);
            u8 out_b = static_cast<u8>((sb + db * inv_a) / 255u);
            row[x] = rgb_pack(out_r, out_g, out_b);
        }
    }
}

void hud_draw(
    const HudState* hud,
    const World* world,
    const Character* hero,
    const SpringArmCamera* spring_cam,
    const EditorState* editor,
    Framebuffer* fb
) {
    if (!hud || !world || !fb || !fb->pixels) return;
    if (editor && editor->active) return;

    bool has_status = (editor && editor->status_timer > 0.0f && editor->status_msg[0] != '\0');
    if (!hud->visible && !has_status) return;

    const char* active_font_name = (hud->font_name && hud->font_name[0] != '\0') ? hud->font_name : "standart";
    const BitmapFont* font = hud_find_font(active_font_name);

    const char* zname = (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count))
        ? world->zones[world->active_zone].name : "?";

    char line1[128]{};
    char line2[128]{};
    char line3[160]{};

    i32 max_w = 0;
    i32 line_count = 0;

    if (hud->visible) {
        if (hud->free_cam_mode) {
            std::snprintf(line1, sizeof(line1),
                          "FPS:%.1f | ZONA:%s | CAM:LIVRE | SOM:%s",
                          hud->fps, zname, hud->audio_enabled ? "ON" : "OFF");
            std::snprintf(line2, sizeof(line2),
                          "POS (%.1f,%.1f,%.1f) | [T]HUD [M]SOM [C]CAM [TAB]ED",
                          world->camera.pos.x, world->camera.pos.y, world->camera.pos.z);
        } else {
            f32 dist = spring_cam ? spring_cam->current_dist : 0.0f;
            const char* st_name = hero ? character_state_name(hero->state) : "IDLE";
            Vec3 p = hero ? hero->pos : world->camera.pos;

            std::snprintf(line1, sizeof(line1),
                          "FPS:%.1f | ZONA:%s | CAM:OMBRO(%.1fM) | SOM:%s",
                          hud->fps, zname, dist, hud->audio_enabled ? "ON" : "OFF");
            std::snprintf(line2, sizeof(line2),
                          "HEROI:%s (%.1f,%.1f,%.1f) | [T]HUD [M]SOM [C]CAM [TAB]ED",
                          st_name, p.x, p.y, p.z);
        }


        max_w = std::max(hud_measure_text_rich(line1, active_font_name),
                         hud_measure_text_rich(line2, active_font_name));
        line_count = 2;
    }

    if (has_status) {
        std::snprintf(line3, sizeof(line3), "> %s", editor->status_msg);
        max_w = std::max(max_w, hud_measure_text_rich(line3, active_font_name));
        line_count++;
    }

    const i32 box_x = 2;
    const i32 box_y = 2;
    const i32 pad_x = 3;
    const i32 pad_y = 2;
    const i32 line_h = font->line_height;

    i32 box_w = std::min(fb->width - 4, max_w + pad_x * 2);
    i32 box_h = pad_y * 2 + line_count * line_h - (line_h - font->height);

    fill_rect_alpha(fb, box_x, box_y, box_w, box_h, 42, 58, 76, 224);
    fill_rect_alpha(fb, box_x, box_y + box_h, box_w, 1, 76, 102, 130, 220);

    i32 cur_y = box_y + pad_y;
    const u32 text_white = rgb_pack(245, 248, 252);
    const u32 text_cyan  = rgb_pack(165, 225, 245);
    const u32 text_warn  = rgb_pack(255, 232, 145);

    if (hud->visible) {
        hud_draw_text_rich(fb, box_x + pad_x, cur_y, line1, text_white, active_font_name);
        cur_y += line_h;
        hud_draw_text_rich(fb, box_x + pad_x, cur_y, line2, text_cyan, active_font_name);
        cur_y += line_h;
    }

    if (has_status) {
        hud_draw_text_rich(fb, box_x + pad_x, cur_y, line3, text_warn, active_font_name);
    }
}