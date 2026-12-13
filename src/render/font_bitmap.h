#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include <algorithm>
#include <cctype>

// Fonte bitmap 3x5 embutida em codigo (15 bits por glifo, zero arquivos de fonte externos)
// Cada linha tem 3 bits (MSB = esquerda). Bit layout: row0(14..12) .. row4(2..0)
inline u16 font_glyph_3x5(char ch) {
    char c = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    switch (c) {
        case 'A': return 0b010'101'111'101'101;
        case 'B': return 0b110'101'110'101'110;
        case 'C': return 0b011'100'100'100'011;
        case 'D': return 0b110'101'101'101'110;
        case 'E': return 0b111'100'110'100'111;
        case 'F': return 0b111'100'110'100'100;
        case 'G': return 0b011'100'101'101'011;
        case 'H': return 0b101'101'111'101'101;
        case 'I': return 0b111'010'010'010'111;
        case 'J': return 0b001'001'001'101'010;
        case 'K': return 0b101'101'110'101'101;
        case 'L': return 0b100'100'100'100'111;
        case 'M': return 0b101'111'111'101'101;
        case 'N': return 0b101'111'111'111'101;
        case 'O': return 0b010'101'101'101'010;
        case 'P': return 0b110'101'110'100'100;
        case 'Q': return 0b010'101'101'111'011;
        case 'R': return 0b110'101'110'101'101;
        case 'S': return 0b011'100'010'001'110;
        case 'T': return 0b111'010'010'010'010;
        case 'U': return 0b101'101'101'101'111;
        case 'V': return 0b101'101'101'101'010;
        case 'W': return 0b101'101'111'111'101;
        case 'X': return 0b101'101'010'101'101;
        case 'Y': return 0b101'101'010'010'010;
        case 'Z': return 0b111'001'010'100'111;

        case '0': return 0b111'101'101'101'111;
        case '1': return 0b010'110'010'010'111;
        case '2': return 0b110'001'010'100'111;
        case '3': return 0b110'001'010'001'110;
        case '4': return 0b101'101'111'001'001;
        case '5': return 0b111'100'110'001'110;
        case '6': return 0b011'100'111'101'111;
        case '7': return 0b111'001'001'010'010;
        case '8': return 0b111'101'111'101'111;
        case '9': return 0b111'101'111'001'110;

        case '+': return 0b000'010'111'010'000;
        case '-': return 0b000'000'111'000'000;
        case '_': return 0b000'000'000'000'111;
        case '.': return 0b000'000'000'000'010;
        case ',': return 0b000'000'000'010'100;
        case ':': return 0b000'010'000'010'000;
        case '/': return 0b001'001'010'100'100;
        case '[': return 0b110'100'100'100'110;
        case ']': return 0b011'001'001'001'011;
        case '(': return 0b010'100'100'100'010;
        case ')': return 0b010'001'001'001'010;
        case '|': return 0b010'010'010'010'010;
        case '=': return 0b000'111'000'111'000;
        case '>': return 0b100'010'001'010'100;
        case '<': return 0b001'010'100'010'001;
        case '!': return 0b010'010'010'000'010;
        case '*': return 0b101'010'111'010'101;
        case ' ': return 0b000'000'000'000'000;
        default:  return 0b111'001'010'000'010;
    }
}

inline void fb_blend_pixel(Framebuffer* fb, i32 x, i32 y, u32 color, u8 alpha) {
    if (!fb || !fb->pixels || x < 0 || y < 0 || x >= fb->width || y >= fb->height) return;
    if (alpha == 255) {
        fb->pixels[y * fb->width + x] = color;
        return;
    }
    if (alpha == 0) return;
    u32 dst = fb->pixels[y * fb->width + x];
    u32 dr = (dst >> 16) & 0xFF, dg = (dst >> 8) & 0xFF, db = dst & 0xFF;
    u32 sr = (color >> 16) & 0xFF, sg = (color >> 8) & 0xFF, sb = color & 0xFF;
    u32 a = alpha;
    u32 inv = 255u - a;
    u8 rr = static_cast<u8>((sr * a + dr * inv) / 255u);
    u8 rg = static_cast<u8>((sg * a + dg * inv) / 255u);
    u8 rb = static_cast<u8>((sb * a + db * inv) / 255u);
    fb->pixels[y * fb->width + x] = rgb_pack(rr, rg, rb);
}

inline void fb_fill_rect(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u32 color, u8 alpha = 255) {
    if (!fb || !fb->pixels) return;
    i32 x0 = std::max(0, x);
    i32 y0 = std::max(0, y);
    i32 x1 = std::min(fb->width, x + w);
    i32 y1 = std::min(fb->height, y + h);
    for (i32 py = y0; py < y1; ++py) {
        for (i32 px = x0; px < x1; ++px) {
            fb_blend_pixel(fb, px, py, color, alpha);
        }
    }
}

inline void fb_draw_rect_outline(Framebuffer* fb, i32 x, i32 y, i32 w, i32 h, u32 color) {
    fb_fill_rect(fb, x, y, w, 1, color);
    fb_fill_rect(fb, x, y + h - 1, w, 1, color);
    fb_fill_rect(fb, x, y, 1, h, color);
    fb_fill_rect(fb, x + w - 1, y, 1, h, color);
}

inline void fb_draw_line(Framebuffer* fb, i32 x0, i32 y0, i32 x1, i32 y1, u32 color) {
    i32 dx = std::abs(x1 - x0);
    i32 sx = x0 < x1 ? 1 : -1;
    i32 dy = -std::abs(y1 - y0);
    i32 sy = y0 < y1 ? 1 : -1;
    i32 err = dx + dy;
    for (;;) {
        fb_blend_pixel(fb, x0, y0, color, 255);
        if (x0 == x1 && y0 == y1) break;
        i32 e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

inline void fb_draw_char(Framebuffer* fb, i32 x, i32 y, char ch, u32 color, i32 scale = 1) {
    u16 bits = font_glyph_3x5(ch);
    for (i32 row = 0; row < 5; ++row) {
        for (i32 col = 0; col < 3; ++col) {
            i32 shift = (4 - row) * 3 + (2 - col);
            if ((bits >> shift) & 1u) {
                fb_fill_rect(fb, x + col * scale, y + row * scale, scale, scale, color, 255);
            }
        }
    }
}

inline void fb_draw_text(Framebuffer* fb, i32 x, i32 y, const char* text, u32 color, i32 scale = 1) {
    if (!text) return;
    i32 cx = x;
    i32 cy = y;
    for (const char* p = text; *p; ++p) {
        if (*p == '\n') {
            cx = x;
            cy += 6 * scale;
            continue;
        }
        fb_draw_char(fb, cx, cy, *p, color, scale);
        cx += 4 * scale;
    }
}