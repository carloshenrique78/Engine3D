#pragma once

#include "../core/types.h"

// Framebuffer em memoria RAM (formato 0x00RRGGBB)
struct Framebuffer {
    u32* pixels = nullptr;
    i32 width = 0;
    i32 height = 0;
};

inline Framebuffer fb_create(Arena* arena, i32 width, i32 height) {
    Framebuffer fb{};
    fb.width = width;
    fb.height = height;
    fb.pixels = arena_push_array<u32>(arena, static_cast<size_t>(width) * static_cast<size_t>(height));
    return fb;
}

inline u32 rgb_pack(u8 r, u8 g, u8 b) {
    return (static_cast<u32>(r) << 16) | (static_cast<u32>(g) << 8) | static_cast<u32>(b);
}

inline void fb_clear(Framebuffer* fb, u32 color) {
    size_t count = static_cast<size_t>(fb->width) * static_cast<size_t>(fb->height);
    for (size_t i = 0; i < count; ++i) {
        fb->pixels[i] = color;
    }
}

// Salva o framebuffer em PPM P6 (zero dependencias, verificavel no modo headless)
inline bool fb_save_ppm(const Framebuffer* fb, const char* path) {
    if (!fb || !fb->pixels) return false;
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;

    std::fprintf(f, "P6\n%d %d\n255\n", fb->width, fb->height);
    size_t count = static_cast<size_t>(fb->width) * static_cast<size_t>(fb->height);
    for (size_t i = 0; i < count; ++i) {
        u32 p = fb->pixels[i];
        u8 rgb[3] = {
            static_cast<u8>((p >> 16) & 0xFF),
            static_cast<u8>((p >> 8)  & 0xFF),
            static_cast<u8>(p & 0xFF)
        };
        std::fwrite(rgb, 1, 3, f);
    }
    std::fclose(f);
    return true;
}

// Codigos de tecla portaveis
enum KeyCode : u8 {
    KEY_NONE = 0,
    KEY_ESCAPE,
    KEY_SPACE,
    KEY_ENTER,
    KEY_W,
    KEY_A,
    KEY_S,
    KEY_D,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_COUNT
};

struct InputState {
    bool down[KEY_COUNT]{};
    bool pressed[KEY_COUNT]{};
};

struct PlatformWindow;

PlatformWindow* platform_window_create(Arena* arena, const char* title, i32 width, i32 height);
void platform_window_destroy(PlatformWindow* win);
bool platform_poll_events(PlatformWindow* win, InputState* input);
void platform_present_framebuffer(PlatformWindow* win, const Framebuffer* fb);
void platform_set_title(PlatformWindow* win, const char* title);

// Temporizacao de alta precisao
void platform_time_init();
f64  platform_time_seconds();
void platform_sleep_ms(u32 ms);