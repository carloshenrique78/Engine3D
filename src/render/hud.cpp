#include "hud.h"
#include <cstdio>
#include <cstring>
#include <algorithm>

// Fonte compacta 3x5: "standart" (1 = pixel aceso, 0 = pixel vazio)
static constexpr BitmapGlyph GLYPHS_STANDART_3X5[] = {
    { ' ', { 0b000, 0b000, 0b000, 0b000, 0b000 } },
    { '0', { 0b111, 0b101, 0b101, 0b101, 0b111 } },
    { '1', { 0b010, 0b110, 0b010, 0b010, 0b111 } },
    { '2', { 0b111, 0b001, 0b111, 0b100, 0b111 } },
    { '3', { 0b111, 0b001, 0b011, 0b001, 0b111 } },
    { '4', { 0b101, 0b101, 0b111, 0b001, 0b001 } },
    { '5', { 0b111, 0b100, 0b111, 0b001, 0b111 } },
    { '6', { 0b111, 0b100, 0b111, 0b101, 0b111 } },
    { '7', { 0b111, 0b001, 0b001, 0b010, 0b010 } },
    { '8', { 0b111, 0b101, 0b111, 0b101, 0b111 } },
    { '9', { 0b111, 0b101, 0b111, 0b001, 0b111 } },
    { 'A', { 0b111,     // # # #
             0b101,     // # . #
             0b111,     // # # #
             0b101,     // # . #
             0b101 } }, // # . #
    { 'B', { 0b110, 0b101, 0b110, 0b101, 0b110 } },
    { 'C', { 0b011, 0b100, 0b100, 0b100, 0b011 } },
    { 'D', { 0b110, 0b101, 0b101, 0b101, 0b110 } },
    { 'E', { 0b111, 0b100, 0b110, 0b100, 0b111 } },
    { 'F', { 0b111, 0b100, 0b110, 0b100, 0b100 } },
    { 'G', { 0b011, 0b100, 0b101, 0b101, 0b011 } },
    { 'H', { 0b101, 0b101, 0b111, 0b101, 0b101 } },
    { 'I', { 0b111, 0b010, 0b010, 0b010, 0b111 } },
    { 'J', { 0b001, 0b001, 0b001, 0b101, 0b010 } },
    { 'K', { 0b101, 0b101, 0b110, 0b101, 0b101 } },
    { 'L', { 0b100, 0b100, 0b100, 0b100, 0b111 } },
    { 'M', { 0b101, 0b111, 0b111, 0b101, 0b101 } },
    { 'N', { 0b110, 0b101, 0b101, 0b101, 0b101 } },
    { 'O', { 0b010, 0b101, 0b101, 0b101, 0b010 } },
    { 'P', { 0b111, 0b101, 0b111, 0b100, 0b100 } },
    { 'Q', { 0b010, 0b101, 0b101, 0b111, 0b011 } },
    { 'R', { 0b111, 0b101, 0b110, 0b101, 0b101 } },
    { 'S', { 0b111, 0b100, 0b010, 0b001, 0b111 } },
    { 'T', { 0b111, 0b010, 0b010, 0b010, 0b010 } },
    { 'U', { 0b101, 0b101, 0b101, 0b101, 0b111 } },
    { 'V', { 0b101, 0b101, 0b101, 0b101, 0b010 } },
    { 'W', { 0b101, 0b101, 0b111, 0b111, 0b101 } },
    { 'X', { 0b101, 0b101, 0b010, 0b101, 0b101 } },
    { 'Y', { 0b101, 0b101, 0b010, 0b010, 0b010 } },
    { 'Z', { 0b111, 0b001, 0b010, 0b100, 0b111 } },
    { ':', { 0b000, 0b010, 0b000, 0b010, 0b000 } },
    { '.', { 0b000, 0b000, 0b000, 0b000, 0b010 } },
    { ',', { 0b000, 0b000, 0b000, 0b010, 0b100 } },
    { '-', { 0b000, 0b000, 0b111, 0b000, 0b000 } },
    { '+', { 0b000, 0b010, 0b111, 0b010, 0b000 } },
    { '/', { 0b001, 0b001, 0b010, 0b100, 0b100 } },
    { '(', { 0b001, 0b010, 0b010, 0b010, 0b001 } },
    { ')', { 0b100, 0b010, 0b010, 0b010, 0b100 } },
    { '[', { 0b011, 0b010, 0b010, 0b010, 0b011 } },
    { ']', { 0b110, 0b010, 0b010, 0b010, 0b110 } },
    { '|', { 0b010, 0b010, 0b010, 0b010, 0b010 } },
    { '%', { 0b101, 0b001, 0b010, 0b100, 0b101 } },
    { '>', { 0b100, 0b010, 0b001, 0b010, 0b100 } },
    { '!', { 0b010, 0b010, 0b010, 0b000, 0b010 } },
    { '_', { 0b000, 0b000, 0b000, 0b000, 0b111 } },
    { '?', { 0b111, 0b001, 0b010, 0b000, 0b010 } },
    { '*', { 0b101, 0b010, 0b101, 0b000, 0b000 } },
    { '=', { 0b000, 0b111, 0b000, 0b111, 0b000 } }

};

static constexpr BitmapFont FONT_STANDART = {
    "standart",
    3, // width
    5, // height
    4, // advance_x (3px glifo + 1px espaco)
    7, // line_height (5px glifo + 2px entre linhas)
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
    const i32 h = std::min(f->height, 8);
    for (i32 ry = 0; ry < h; ++ry) {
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

void hud_fill_rect_alpha(Framebuffer* fb, i32 x0, i32 y0, i32 w, i32 h, u8 r, u8 g, u8 b, u8 alpha) {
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

void hud_draw_rect_border_alpha(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u8 r, u8 g, u8 b, u8 alpha) {
    if (w < 2 || h < 2) return;
    hud_fill_rect_alpha(fb, x, y, w, 1, r, g, b, alpha);                 // Topo
    hud_fill_rect_alpha(fb, x, y + h - 1, w, 1, r, g, b, alpha);         // Base
    hud_fill_rect_alpha(fb, x, y + 1, 1, h - 2, r, g, b, alpha);         // Esquerda
    hud_fill_rect_alpha(fb, x + w - 1, y + 1, 1, h - 2, r, g, b, alpha); // Direita
}

void hud_draw_panel(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u8 fill_alpha) {
    hud_draw_rect_border_alpha(fb, x - 1, y - 1, w + 2, h + 2, 20, 28, 38, 220);
    hud_draw_rect_border_alpha(fb, x, y, w, h, 98, 128, 158, 238);
    hud_fill_rect_alpha(fb, x + 1, y + 1, w - 2, h - 2, 38, 52, 68, fill_alpha);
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

    const u32 text_white = rgb_pack(245, 248, 252);
    const u32 text_cyan  = rgb_pack(165, 225, 245);
    const u32 text_warn  = rgb_pack(255, 232, 145);

    struct HudLine {
        char text[96];
        u32 color;
    };

    constexpr i32 MAX_HUD_LINES = 12;
    HudLine lines[MAX_HUD_LINES]{};
    i32 line_count = 0;

    if (hud->visible) {
        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "FPS: %.1f", hud->fps);
        lines[line_count++].color = text_white;

        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "RAM: %.1fMB", hud->sys.ram_mb);
        lines[line_count++].color = text_white;

        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "CPU: %.1f%%", hud->sys.cpu_percent);
        lines[line_count++].color = text_white;

        if (hud->sys.cpu_temp_valid) {
            if (hud->sys.cpu_temp_is_igpu) {
                std::snprintf(lines[line_count].text, sizeof(lines[0].text), "IGPU: %.1fC", hud->sys.cpu_temp_c);
            } else {
                std::snprintf(lines[line_count].text, sizeof(lines[0].text), "TEMP: %.1fC", hud->sys.cpu_temp_c);
            }
            lines[line_count++].color = (hud->sys.cpu_temp_c >= 80.0f) ? text_warn : text_white;
        } else {
            std::snprintf(lines[line_count].text, sizeof(lines[0].text), "TEMP: N/A");
            lines[line_count++].color = text_white;
        }


        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "ZONA: %s", zname);
        lines[line_count++].color = text_white;

        if (hud->free_cam_mode) {
            std::snprintf(lines[line_count].text, sizeof(lines[0].text), "CAM: LIVRE");
        } else {
            f32 dist = spring_cam ? spring_cam->current_dist : 0.0f;
            std::snprintf(lines[line_count].text, sizeof(lines[0].text), "CAM: OMBRO (%.1fM)", dist);
        }
        lines[line_count++].color = text_white;

        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "SOM: %s", hud->audio_enabled ? "ATIVADO" : "MUDO");
        lines[line_count++].color = text_white;

        if (!hud->free_cam_mode) {
            const char* st_name = hero ? character_state_name(hero->state) : "IDLE";
            std::snprintf(lines[line_count].text, sizeof(lines[0].text), "HEROI: %s", st_name);
            lines[line_count++].color = text_cyan;
        }

        Vec3 p = (!hud->free_cam_mode && hero) ? hero->pos : world->camera.pos;
        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "POS: (%.1f,%.1f,%.1f)", p.x, p.y, p.z);
        lines[line_count++].color = text_cyan;
    }

    if (has_status && line_count < MAX_HUD_LINES) {
        std::snprintf(lines[line_count].text, sizeof(lines[0].text), "> %s", editor->status_msg);
        lines[line_count++].color = text_warn;
    }

    i32 max_w = 0;
    for (i32 i = 0; i < line_count; ++i) {
        max_w = std::max(max_w, hud_measure_text_rich(lines[i].text, active_font_name));
    }

    const i32 box_x = 4;
    const i32 box_y = 4;
    const i32 pad_x = 4;
    const i32 pad_y = 3;
    const i32 line_h = font->line_height;

    i32 box_w = std::min(fb->width - 8, max_w + pad_x * 2);
    i32 box_h = pad_y * 2 + line_count * line_h - (line_h - font->height);

    hud_draw_panel(fb, box_x, box_y, box_w, box_h, 226);


    i32 cur_y = box_y + pad_y;
    for (i32 i = 0; i < line_count; ++i) {
        hud_draw_text_rich(fb, box_x + pad_x, cur_y, lines[i].text, lines[i].color, active_font_name);
        cur_y += line_h;
    }
}
