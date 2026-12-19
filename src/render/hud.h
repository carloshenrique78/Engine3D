#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "../world/world.h"
#include "../world/editor.h"
#include "../game/character.h"

constexpr u32 HUD_MAX_FONTS = 8;

struct BitmapGlyph {
    char ch;
    u8 rows[8]; // Suporta glifos manuais de ate 8x8 pixels
};

struct BitmapFont {
    const char* name = "standart";
    i32 width = 3;
    i32 height = 5;
    i32 advance_x = 4;
    i32 line_height = 7;
    const BitmapGlyph* glyphs = nullptr;
    u32 glyph_count = 0;
};

struct HudState {
    bool visible = true;
    f32 fps = 60.0f;
    SystemStats sys{};
    bool free_cam_mode = false;
    bool audio_enabled = true;
    const char* font_name = "standart";
};

bool hud_register_font(const BitmapFont* font);
const BitmapFont* hud_find_font(const char* name);

i32 hud_measure_text(const BitmapFont* font, const char* text);
void hud_draw_text(Framebuffer* fb, i32 x, i32 y, const char* text, u32 color, const char* font_name = "standart");

// Permite mesclar fontes na mesma linha usando tags como "{font:standart}FPS:60 {font:outra}OK"
i32 hud_measure_text_rich(const char* text, const char* default_font = "standart");
void hud_draw_text_rich(Framebuffer* fb, i32 x, i32 y, const char* text, u32 color, const char* default_font = "standart");

void hud_fill_rect_alpha(Framebuffer* fb, i32 x0, i32 y0, i32 w, i32 h, u8 r, u8 g, u8 b, u8 alpha);
void hud_draw_rect_border_alpha(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u8 r, u8 g, u8 b, u8 alpha);
void hud_draw_panel(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u8 fill_alpha = 226);

void hud_draw(
    const HudState* hud,
    const World* world,
    const Character* hero,
    const SpringArmCamera* spring_cam,
    const EditorState* editor,
    Framebuffer* fb
);