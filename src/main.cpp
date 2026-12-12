#include "core/types.h"
#include "core/parser.h"
#include "platform/platform.h"
#include "math/math3d.h"
#include "render/mesh.h"
#include "render/renderer.h"

#include <cstdio>
#include <cstring>
#include <cmath>

i32 run_all_tests();

struct EngineConfig {
    char title[128] = "Engine3D - Fase 2 (Renderer 3D)";
    i32 window_width = 1280;
    i32 window_height = 720;
    i32 internal_width = 320;
    i32 internal_height = 180;
    i32 target_fps = 60;
};

static void load_engine_config(Arena* scratch, const char* path, EngineConfig* cfg) {
    Str text = file_read_all(scratch, path);
    if (!text.data) return;

    Lexer lex = lexer_init(text);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token section = lexer_next(&lex);
        if (section.kind != TOK_IDENT) break;

        if (str_eq_lit(section.text, "window")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) break;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "width")) lexer_read_i32(&lex, &cfg->window_width);
                else if (str_eq_lit(k.text, "height")) lexer_read_i32(&lex, &cfg->window_height);
                else if (str_eq_lit(k.text, "title")) { Str tmp{}; lexer_read_str(&lex, &tmp); }
            }
            lexer_expect_kind(&lex, TOK_RBRACE);
        } else if (str_eq_lit(section.text, "render")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) break;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "internal_width")) lexer_read_i32(&lex, &cfg->internal_width);
                else if (str_eq_lit(k.text, "internal_height")) lexer_read_i32(&lex, &cfg->internal_height);
                else if (str_eq_lit(k.text, "target_fps")) lexer_read_i32(&lex, &cfg->target_fps);
            }
            lexer_expect_kind(&lex, TOK_RBRACE);
        } else {
            lexer_skip_block(&lex);
        }
    }
}

static void update_scene_animations(Scene* scene, f32 dt) {
    for (u32 i = 0; i < scene->object_count; ++i) {
        scene->objects[i].rot.y += scene->objects[i].spin_y * dt;
    }
}

static void update_free_camera(Camera* cam, const InputState& in, f32 dt) {
    const f32 rot_speed = 1.8f;
    if (in.down[KEY_LEFT])  cam->yaw -= rot_speed * dt;
    if (in.down[KEY_RIGHT]) cam->yaw += rot_speed * dt;
    if (in.down[KEY_UP])    cam->pitch += rot_speed * dt;
    if (in.down[KEY_DOWN])  cam->pitch -= rot_speed * dt;
    cam->pitch = clampf(cam->pitch, -1.45f, 1.45f);

    Vec3 forward = vec3_normalize({ std::cos(cam->yaw), 0.0f, std::sin(cam->yaw) });
    Vec3 right   = vec3_normalize(vec3_cross(forward, { 0.0f, 1.0f, 0.0f }));

    const f32 move_speed = 7.5f;
    if (in.down[KEY_W]) cam->pos = vec3_add(cam->pos, vec3_mul(forward, move_speed * dt));
    if (in.down[KEY_S]) cam->pos = vec3_sub(cam->pos, vec3_mul(forward, move_speed * dt));
    if (in.down[KEY_D]) cam->pos = vec3_add(cam->pos, vec3_mul(right, move_speed * dt));
    if (in.down[KEY_A]) cam->pos = vec3_sub(cam->pos, vec3_mul(right, move_speed * dt));
    if (in.down[KEY_E] || in.down[KEY_SPACE]) cam->pos.y += move_speed * dt;
    if (in.down[KEY_Q] || in.down[KEY_SHIFT]) cam->pos.y -= move_speed * dt;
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

    // Trecho sugerido no main.cpp antes de carregar config.txt e scene_demo.txt:
    const char* cfg_path = "assets/config.txt";
    const char* scene_path = "assets/scene_demo.txt";

    FILE* check = std::fopen(scene_path, "rb");
    if (!check) {
        FILE* check_parent = std::fopen("../assets/scene_demo.txt", "rb");
        if (check_parent) {
            std::fclose(check_parent);
            cfg_path = "../assets/config.txt";
            scene_path = "../assets/scene_demo.txt";
        }
    } else {
        std::fclose(check);
    }

    // 16 MB de memoria permanente para cena, malhas, Z-buffer e tiles
    Arena perm_arena = arena_create(16 * 1024 * 1024);
    EngineConfig cfg{};
    load_engine_config(&perm_arena, cfg_path, &cfg);

    Scene scene{};
    if (!scene_load_from_file(&perm_arena, "assets/scene_demo.txt", &scene)) {
        std::printf("[ERRO] Falha ao carregar 'assets/scene_demo.txt'.\n");
        arena_destroy(&perm_arena);
        return 1;
    }

    Framebuffer fb = fb_create(&perm_arena, cfg.internal_width, cfg.internal_height);
    Renderer3D* renderer = renderer_create(&perm_arena, fb.width, fb.height, 0);

    if (headless) {
        std::printf("[HEADLESS] Renderizando cena 3D (%dx%d) usando %u threads...\n",
                    fb.width, fb.height, renderer_thread_count(renderer));

        const u32 frames_to_run = 120;
        f64 t0 = platform_time_seconds();
        RenderStats last_stats{};

        for (u32 f = 0; f < frames_to_run; ++f) {
            update_scene_animations(&scene, 1.0f / 60.0f);
            last_stats = renderer_draw_scene(renderer, &fb, &scene, true, true);
        }

        f64 elapsed = platform_time_seconds() - t0;
        const char* out_path = "build/headless_frame.ppm";
        bool ok = fb_save_ppm(&fb, out_path);

        std::printf("[HEADLESS] %u frames em %.3f ms (%.1f FPS teorico) | Tris desenhados: %u/%u\n",
                    frames_to_run,
                    elapsed * 1000.0,
                    frames_to_run / (elapsed > 0.0 ? elapsed : 1e-6),
                    last_stats.triangles_drawn,
                    last_stats.triangles_submitted);
        std::printf("[HEADLESS] Frame 3D salvo em '%s': %s\n", out_path, ok ? "OK" : "FALHA");

        renderer_destroy(renderer);
        arena_destroy(&perm_arena);
        return ok ? 0 : 1;
    }

    PlatformWindow* win = platform_window_create(&perm_arena, cfg.title, cfg.window_width, cfg.window_height);
    if (!win) {
        renderer_destroy(renderer);
        arena_destroy(&perm_arena);
        return 1;
    }

    InputState input{};
    bool use_multithread = true;
    bool enable_fog = true;
    f64 target_dt = 1.0 / static_cast<f64>(cfg.target_fps);

    f64 last_time = platform_time_seconds();
    f64 fps_timer = last_time;
    u32 fps_counter = 0;

    while (platform_poll_events(win, &input)) {
        f64 now = platform_time_seconds();
        f32 dt = static_cast<f32>(now - last_time);
        if (dt > 0.05f) dt = 0.05f;
        last_time = now;

        if (input.pressed[KEY_ESCAPE]) break;
        if (input.pressed[KEY_T]) use_multithread = !use_multithread;
        if (input.pressed[KEY_F]) enable_fog = !enable_fog;

        update_free_camera(&scene.camera, input, dt);
        update_scene_animations(&scene, dt);

        RenderStats stats = renderer_draw_scene(renderer, &fb, &scene, enable_fog, use_multithread);
        platform_present_framebuffer(win, &fb);

        fps_counter++;
        f64 after_present = platform_time_seconds();
        if (after_present - fps_timer >= 0.4) {
            f64 fps = static_cast<f64>(fps_counter) / (after_present - fps_timer);
            char title_buf[220];
            std::snprintf(title_buf, sizeof(title_buf),
                          "Engine3D F2 | %dx%d | FPS: %.1f | Threads: %u [T] | Neblina: %s [F] | Tris: %u | WASD+Setas",
                          fb.width, fb.height, fps, stats.threads_used,
                          enable_fog ? "ON" : "OFF", stats.triangles_drawn);
            platform_set_title(win, title_buf);
            fps_timer = after_present;
            fps_counter = 0;
        }

        f64 work_time = platform_time_seconds() - now;
        if (work_time < target_dt) {
            u32 sleep_ms = static_cast<u32>((target_dt - work_time) * 1000.0);
            if (sleep_ms > 0) platform_sleep_ms(sleep_ms);
        }
    }

    platform_window_destroy(win);
    renderer_destroy(renderer);
    arena_destroy(&perm_arena);
    return 0;
}