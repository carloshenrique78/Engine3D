#include "core/types.h"
#include "core/parser.h"
#include "platform/platform.h"
#include "math/math3d.h"
#include "render/mesh.h"
#include "render/renderer.h"
#include "render/text_view.h"
#include "world/terrain.h"
#include "world/world.h"
#include "world/editor.h"

#include <cstdio>
#include <cstring>
#include <cmath>

i32 run_all_tests();

struct EngineConfig {
    char title[128] = "Engine3D - Fase 3 (Mundo)";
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
                else if (str_eq_lit(k.text, "title")) {
                    Str t{};
                    if (lexer_read_str(&lex, &t) && t.len > 0) {
                        size_t n = t.len < sizeof(cfg->title) - 1 ? t.len : sizeof(cfg->title) - 1;
                        std::memcpy(cfg->title, t.data, n);
                        cfg->title[n] = '\0';
                    }
                }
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

static void update_free_camera(Camera* cam, const InputState& in, f32 dt) {
    const f32 rot_speed = 1.8f;
    if (in.down[KEY_LEFT])  cam->yaw -= rot_speed * dt;
    if (in.down[KEY_RIGHT]) cam->yaw += rot_speed * dt;
    if (in.down[KEY_UP])    cam->pitch += rot_speed * dt;
    if (in.down[KEY_DOWN])  cam->pitch -= rot_speed * dt;
    cam->pitch = clampf(cam->pitch, -1.45f, 1.45f);

    Vec3 forward = vec3_normalize({ std::cos(cam->yaw), 0.0f, std::sin(cam->yaw) });
    Vec3 right   = vec3_normalize(vec3_cross(forward, { 0.0f, 1.0f, 0.0f }));

    const f32 move_speed = 9.0f;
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

    if (run_tests || headless) {
        platform_attach_console();
    }

    platform_time_init();
    platform_init_working_dir();

    if (run_tests) {
        return run_all_tests();
    }

    // 32 MB de memoria permanente para mundo, chunks de terreno, interiores, Z-buffer, stencil e tiles
    Arena perm_arena = arena_create(32 * 1024 * 1024);
    if (!perm_arena.base) return 1;

    EngineConfig cfg{};
    load_engine_config(&perm_arena, "assets/config.txt", &cfg);

    const char* world_path = "assets/world_phase3.txt";
    World world{};
    if (!world_load_from_file(&perm_arena, world_path, &world)) {
        std::printf("[ERRO] Falha ao carregar '%s'.\n", world_path);
        arena_destroy(&perm_arena);
        return 1;
    }

    EditorState editor{};
    editor_init(&perm_arena, &editor, world_path);

    Framebuffer fb = fb_create(&perm_arena, cfg.internal_width, cfg.internal_height);
    Renderer3D* renderer = renderer_create(&perm_arena, fb.width, fb.height, 0);
    if (!fb.pixels || !renderer) {
        if (renderer) renderer_destroy(renderer);
        arena_destroy(&perm_arena);
        return 1;
    }

    char* text_buf = arena_push_array<char>(&perm_arena, 16384);

    if (headless) {
        std::printf("[HEADLESS] Renderizando Mundo Fase 3 (%dx%d) usando %u threads...\n",
                    fb.width, fb.height, renderer_thread_count(renderer));

        const u32 frames_to_run = 60;
        f64 t0 = platform_time_seconds();
        WorldRenderStats last_stats{};

        for (u32 f = 0; f < frames_to_run; ++f) {
            Vec3 prev = world.camera.pos;
            world_update(&world, prev, 1.0f / 60.0f);
            last_stats = world_render(&world, renderer, &fb, true, true);
        }

        f64 elapsed = platform_time_seconds() - t0;
        const char* out_ppm = "build/headless_frame.ppm";
        const char* out_txt = "build/headless_frame.txt";
        bool ok_ppm = fb_save_ppm(&fb, out_ppm);

        size_t tlen = text_view_render_world(renderer, &fb, &world, last_stats, text_buf, 16384);
        bool ok_txt = file_write_all(out_txt, text_buf, tlen);

        std::printf("[HEADLESS] %u frames em %.3f ms (%.1f FPS teorico) | Chunks vis: %u/%u | Portais vis: %u | Tris: %u/%u\n",
                    frames_to_run,
                    elapsed * 1000.0,
                    frames_to_run / (elapsed > 0.0 ? elapsed : 1e-6),
                    last_stats.chunks_visible,
                    world.terrain.stats.chunks_active,
                    last_stats.portals_visible,
                    last_stats.render.triangles_drawn,
                    last_stats.render.triangles_submitted);
        std::printf("[HEADLESS] PPM: '%s' (%s) | Espelho Textual: '%s' (%s)\n",
                    out_ppm, ok_ppm ? "OK" : "FALHA",
                    out_txt, ok_txt ? "OK" : "FALHA");
        if (tlen > 0) {
            std::printf("\n%s", text_buf);
        }

        renderer_destroy(renderer);
        arena_destroy(&perm_arena);
        return (ok_ppm && ok_txt) ? 0 : 1;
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

    // Arena dedicada para recarga de mundo (F9) sem vazar memoria na arena de renderer/fb
    Arena world_arena = arena_create(16 * 1024 * 1024);

    while (platform_poll_events(win, &input)) {
        f64 now = platform_time_seconds();
        f32 dt = static_cast<f32>(now - last_time);
        if (dt > 0.05f) dt = 0.05f;
        last_time = now;

        if (input.pressed[KEY_ESCAPE]) break;
        if (input.pressed[KEY_T]) use_multithread = !use_multithread;
        if (input.pressed[KEY_F]) enable_fog = !enable_fog;

        Vec3 prev_cam = world.camera.pos;
        update_free_camera(&world.camera, input, dt);

        bool reload_world = input.pressed[KEY_R];
        bool editor_reload = false;
        editor_update(&editor, &world, input, fb.width, fb.height, dt, &editor_reload);

        if (reload_world || editor_reload) {
            arena_reset(&world_arena);
            World reloaded{};
            if (world_load_from_file(&world_arena, world_path, &reloaded)) {
                world = reloaded;
                editor_init(&world_arena, &editor, world_path);
                editor_set_status(&editor, "MUNDO RECARREGADO DO TEXTO", 2.0f);
            }
        } else {
            world_update(&world, prev_cam, dt);
        }

        WorldRenderStats stats = world_render(&world, renderer, &fb, enable_fog, use_multithread);

        if (input.pressed[KEY_V] && text_buf) {
            platform_attach_console();
            size_t tlen = text_view_render_world(renderer, &fb, &world, stats, text_buf, 16384);
            file_write_all("build/live_text_view.txt", text_buf, tlen);
            std::printf("\n%s", text_buf);
            editor_set_status(&editor, "TEXTO ESPELHO SALVO EM build/live_text_view.txt", 2.5f);
        }

        editor_draw_overlay(&editor, &world, renderer, &fb);
        platform_present_framebuffer(win, &fb);

        fps_counter++;
        f64 after_present = platform_time_seconds();
        if (after_present - fps_timer >= 0.4) {
            f64 fps = static_cast<f64>(fps_counter) / (after_present - fps_timer);
            const char* zname = (world.active_zone >= 0 && world.active_zone < static_cast<i32>(world.zone_count))
                ? world.zones[world.active_zone].name : "?";
            char title_buf[240];
            std::snprintf(title_buf, sizeof(title_buf),
                          "Engine3D F3 | Zona:%s | FPS:%.1f | Chunks:%u/%u | Portais:%u | Tris:%u | [TAB]Editor [V]Texto [T]MT:%u [F]Fog:%s",
                          zname, fps, stats.chunks_visible, world.terrain.stats.chunks_active,
                          stats.portals_visible, stats.render.triangles_drawn,
                          stats.render.threads_used, enable_fog ? "ON" : "OFF");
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

    arena_destroy(&world_arena);
    platform_window_destroy(win);
    renderer_destroy(renderer);
    arena_destroy(&perm_arena);
    return 0;
}