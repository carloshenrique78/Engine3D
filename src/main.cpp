#include "core/types.h"
#include "core/parser.h"
#include "platform/platform.h"

#include <cstdio>
#include <cstring>

i32 run_all_tests();

struct EngineConfig {
    char title[128] = "Engine3D - Fase 1";
    i32 window_width = 1280;
    i32 window_height = 720;
    i32 internal_width = 320;
    i32 internal_height = 180;
    i32 target_fps = 60;
};

static void load_engine_config(Arena* scratch, const char* path, EngineConfig* cfg) {
    Str text = file_read_all(scratch, path);
    if (!text.data) {
        std::printf("[CFG] Arquivo '%s' nao encontrado, usando valores padrao.\n", path);
        return;
    }

    Lexer lex = lexer_init(text);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token section = lexer_next(&lex);
        if (section.kind != TOK_IDENT) break;

        if (str_eq_lit(section.text, "window")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) break;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "title")) {
                    Str t{};
                    if (lexer_read_str(&lex, &t)) {
                        size_t n = t.len < sizeof(cfg->title) - 1 ? t.len : sizeof(cfg->title) - 1;
                        std::memcpy(cfg->title, t.data, n);
                        cfg->title[n] = '\0';
                    }
                } else if (str_eq_lit(k.text, "width")) {
                    lexer_read_i32(&lex, &cfg->window_width);
                } else if (str_eq_lit(k.text, "height")) {
                    lexer_read_i32(&lex, &cfg->window_height);
                }
            }
            lexer_expect_kind(&lex, TOK_RBRACE);
        } else if (str_eq_lit(section.text, "render")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) break;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "internal_width")) {
                    lexer_read_i32(&lex, &cfg->internal_width);
                } else if (str_eq_lit(k.text, "internal_height")) {
                    lexer_read_i32(&lex, &cfg->internal_height);
                } else if (str_eq_lit(k.text, "target_fps")) {
                    lexer_read_i32(&lex, &cfg->target_fps);
                }
            }
            lexer_expect_kind(&lex, TOK_RBRACE);
        } else {
            lexer_skip_block(&lex);
        }
    }
}

// Padrao de teste de software rendering para validar o pipeline de pixels
static void render_test_pattern(Framebuffer* fb, u32 frame_idx, i32 mode) {
    for (i32 y = 0; y < fb->height; ++y) {
        u32* row = fb->pixels + y * fb->width;
        for (i32 x = 0; x < fb->width; ++x) {
            if (mode == 0) {
                // Gradiente XOR retro animado
                u8 r = static_cast<u8>((x + frame_idx) ^ (y + frame_idx));
                u8 g = static_cast<u8>((x * 2 + frame_idx) & 0xFF);
                u8 b = static_cast<u8>((y * 2 + frame_idx) & 0xFF);
                row[x] = rgb_pack(r, g, b);
            } else {
                // Grade quadriculada low-res para inspecionar nitidez do upscaling
                bool checker = (((x + static_cast<i32>(frame_idx)) / 8) + (y / 8)) & 1;
                row[x] = checker ? rgb_pack(220, 180, 90) : rgb_pack(35, 45, 65);
            }
        }
    }
}

int main(int argc, char** argv) {
    bool run_tests = false;
    bool headless = false;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--test") == 0) run_tests = true;
        if (std::strcmp(argv[i], "--headless") == 0) headless = true;
    }

    if (run_tests) {
        return run_all_tests();
    }

    platform_time_init();

    // 4 MB de memoria permanente para a Fase 1
    Arena perm_arena = arena_create(4 * 1024 * 1024);
    EngineConfig cfg{};
    load_engine_config(&perm_arena, "assets/config.txt", &cfg);

    Framebuffer fb = fb_create(&perm_arena, cfg.internal_width, cfg.internal_height);
    if (!fb.pixels) {
        std::printf("[ERRO] Falha ao alocar framebuffer.\n");
        return 1;
    }

    if (headless) {
        std::printf("[HEADLESS] Iniciando simulacao (%dx%d)...\n", fb.width, fb.height);
        const u32 frames_to_run = 60;
        f64 t0 = platform_time_seconds();

        for (u32 f = 0; f < frames_to_run; ++f) {
            render_test_pattern(&fb, f, 0);
        }

        f64 elapsed = platform_time_seconds() - t0;
        const char* out_path = "build/headless_frame.ppm";
        bool ok = fb_save_ppm(&fb, out_path);

        std::printf("[HEADLESS] %u frames renderizados em %.3f ms (%.1f FPS teorico).\n",
                    frames_to_run, elapsed * 1000.0, frames_to_run / (elapsed > 0.0 ? elapsed : 1e-6));
        std::printf("[HEADLESS] Frame salvo em '%s': %s\n", out_path, ok ? "OK" : "FALHA");

        arena_destroy(&perm_arena);
        return ok ? 0 : 1;
    }

    PlatformWindow* win = platform_window_create(&perm_arena, cfg.title, cfg.window_width, cfg.window_height);
    if (!win) {
        std::printf("[ERRO] Falha ao criar janela Win32.\n");
        arena_destroy(&perm_arena);
        return 1;
    }

    InputState input{};
    u32 frame_idx = 0;
    i32 pattern_mode = 0;
    f64 target_dt = 1.0 / static_cast<f64>(cfg.target_fps);

    f64 fps_timer = platform_time_seconds();
    u32 fps_counter = 0;

    while (platform_poll_events(win, &input)) {
        f64 frame_start = platform_time_seconds();

        if (input.pressed[KEY_ESCAPE]) break;
        if (input.pressed[KEY_SPACE]) pattern_mode = 1 - pattern_mode;

        render_test_pattern(&fb, frame_idx++, pattern_mode);
        platform_present_framebuffer(win, &fb);

        fps_counter++;
        f64 now = platform_time_seconds();
        if (now - fps_timer >= 0.5) {
            f64 fps = static_cast<f64>(fps_counter) / (now - fps_timer);
            char title_buf[192];
            std::snprintf(title_buf, sizeof(title_buf), "%s | Interno: %dx%d | FPS: %.1f | [ESPACO] Modo [ESC] Sair",
                          cfg.title, fb.width, fb.height, fps);
            platform_set_title(win, title_buf);
            fps_timer = now;
            fps_counter = 0;
        }

        f64 work_time = platform_time_seconds() - frame_start;
        if (work_time < target_dt) {
            u32 sleep_ms = static_cast<u32>((target_dt - work_time) * 1000.0);
            if (sleep_ms > 0) platform_sleep_ms(sleep_ms);
        }
    }

    platform_window_destroy(win);
    arena_destroy(&perm_arena);
    return 0;
}