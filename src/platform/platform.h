#pragma once

#include "../core/types.h"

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

enum KeyCode : u8 {
    KEY_NONE = 0,
    KEY_ESCAPE,
    KEY_SPACE,
    KEY_SHIFT,
    KEY_ENTER,
    KEY_TAB,
    KEY_W,
    KEY_A,
    KEY_S,
    KEY_D,
    KEY_Q,
    KEY_E,
    KEY_T,
    KEY_F,
    KEY_G,
    KEY_C,
    KEY_V,
    KEY_Z,
    KEY_R,
    KEY_M,
    KEY_1,
    KEY_2,
    KEY_3,
    KEY_4,
    KEY_5,
    KEY_6,
    KEY_LBRACKET,
    KEY_RBRACKET,
    KEY_F5,
    KEY_F9,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_I,
    KEY_J,
    KEY_F6,
    KEY_F7,
    KEY_COUNT,
};

struct InputState {
    bool down[KEY_COUNT]{};
    bool pressed[KEY_COUNT]{};
    i32 mouse_x = 0;
    i32 mouse_y = 0;
    i32 mouse_dx = 0;
    i32 mouse_dy = 0;
    i32 window_width = 1;
    i32 window_height = 1;
    i32 mouse_wheel = 0;
    bool mouse_down[3]{};
    bool mouse_pressed[3]{};
};

struct PlatformWindow;

PlatformWindow* platform_window_create(Arena* arena, const char* title, i32 width, i32 height);
void platform_window_destroy(PlatformWindow* win);
bool platform_poll_events(PlatformWindow* win, InputState* input);
void platform_present_framebuffer(PlatformWindow* win, const Framebuffer* fb);
void platform_set_title(PlatformWindow* win, const char* title);

void platform_time_init();
f64  platform_time_seconds();
void platform_sleep_ms(u32 ms);

void platform_init_working_dir();
void platform_show_error(const char* title, const char* message);
void platform_attach_console();

struct PlatformAudio;
using PlatformAudioFillFn = void (*)(i16* dst, i32 frames, void* user);

PlatformAudio* platform_audio_open(Arena* arena, i32 sample_rate, i32 channels, i32 buffer_frames, i32 buffer_count);
void platform_audio_close(PlatformAudio* audio);
i32  platform_audio_pump(PlatformAudio* audio, PlatformAudioFillFn fill_fn, void* user);

struct SystemStats {
    f32 ram_mb = 0.0f;           // RAM fisica usada pelo processo (MB)
    f32 cpu_percent = 0.0f;      // Uso total de CPU do sistema (0..100%)
    f32 cpu_temp_c = 0.0f;       // Temperatura da CPU em Celsius (se disponivel)
    bool cpu_temp_valid = false; // true se o sensor ACPI respondeu
    bool cpu_temp_is_igpu = false;// true se a leitura veio da GPU integrada (fallback)
};

void platform_query_system_stats(SystemStats* out);
void platform_sys_stats_shutdown();