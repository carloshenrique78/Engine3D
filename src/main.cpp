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
#include "game/character.h"
#include "render/hud.h"
#include "audio/audio.h"
#include "game/rpg.h"


#include <cstdio>
#include <cstring>
#include <cmath>


i32 run_all_tests();

struct EngineConfig {
    char title[128] = "Engine3D - Fase 4 (Personagem)";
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

static void render_character_overlay_pass(
    const Character* ch,
    const RpgState* rpg,
    const World* world,
    Renderer3D* renderer,
    Framebuffer* fb,
    bool enable_fog,
    bool use_multithread
) {
    if (!ch || !world || !renderer || !fb) return;
    if (ch->zone != world->active_zone) return;
    if (world->active_zone < 0 || world->active_zone >= static_cast<i32>(world->zone_count)) return;

    RenderPassConfig pass{};
    pass.env = world->zones[world->active_zone].env;
    pass.camera = world->camera;
    pass.enable_fog = enable_fog;
    pass.clear_frame = false;
    pass.required_stencil = 0;

    renderer_begin_pass(renderer, fb, pass);
    character_render(ch, renderer);
    if (rpg) rpg_render_world(rpg, world, renderer);
    renderer_end_pass(renderer, use_multithread);
}

static void dispatch_character_audio(const Character* ch, const World* world, AudioSystem* audio) {
    if (!ch || !world || !audio) return;
    u32 ev = ch->frame_events;
    if (ev == CHAR_EVT_NONE) return;

    f32 pitch_var = 0.96f + static_cast<f32>((audio->stats.samples_mixed_total >> 6) & 7u) * 0.012f;
    if (ev & CHAR_EVT_STEP_GRASS) audio_play_sfx(audio, "step_grass", 1.0f, pitch_var, 0.0f);
    if (ev & CHAR_EVT_STEP_STONE) audio_play_sfx(audio, "step_stone", 1.0f, pitch_var, 0.0f);
    if (ev & CHAR_EVT_STEP_WATER) audio_play_sfx(audio, "step_water", 1.0f, pitch_var, 0.0f);
    if (ev & CHAR_EVT_JUMP)       audio_play_sfx(audio, "jump", 1.0f, 1.0f, 0.0f);
    if (ev & CHAR_EVT_LAND)       audio_play_sfx(audio, "land", 1.0f, 1.0f, 0.0f);
    if (ev & CHAR_EVT_PORTAL) {
        audio_play_sfx(audio, "portal", 1.0f, 1.0f, 0.0f);
        if (ch->zone >= 0 && ch->zone < static_cast<i32>(world->zone_count)) {
            if (std::strcmp(world->zones[ch->zone].name, "santuario") == 0) {
                audio_play_music(audio, "sanctuary_theme");
            } else {
                audio_play_music(audio, "exterior_theme");
            }
        }
    }
}

static void dispatch_rpg_audio(RpgState* rpg, AudioSystem* audio) {
    if (!rpg || !audio) return;
    u32 ev = rpg->frame_events;
    rpg->frame_events = RPG_EVT_NONE;
    if (ev == RPG_EVT_NONE) return;

    if (ev & RPG_EVT_QUEST_COMPLETE) audio_play_sfx(audio, "portal", 0.72f, 1.15f, 0.0f);
    else if (ev & RPG_EVT_QUEST_UPDATE) audio_play_sfx(audio, "ui_toggle", 0.95f, 1.45f, 0.0f);
    else if (ev & RPG_EVT_ITEM_PICKUP) audio_play_sfx(audio, "ui_toggle", 0.90f, 1.32f, 0.0f);
    else if (ev & RPG_EVT_ITEM_USE) audio_play_sfx(audio, "ui_toggle", 0.85f, 1.22f, 0.0f);
    else if (ev & RPG_EVT_SAVE_OK) audio_play_sfx(audio, "ui_toggle", 0.80f, 1.18f, 0.0f);
    else if (ev & RPG_EVT_LOAD_OK) audio_play_sfx(audio, "ui_toggle", 0.80f, 0.94f, 0.0f);
    else if (ev & RPG_EVT_INTERACT) audio_play_sfx(audio, "ui_toggle", 0.75f, 1.05f, 0.0f);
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

    // 32 MB de memoria permanente para mundo, personagem, Z-buffer, stencil e tiles
    Arena perm_arena = arena_create(32 * 1024 * 1024);
    if (!perm_arena.base) return 1;

    EngineConfig cfg{};
    load_engine_config(&perm_arena, "assets/config.txt", &cfg);

    const char* world_path = "assets/world_phase3.txt";
    World world{};
    if (!world_load_from_file(&perm_arena, world_path, &world)) {
        if (!headless) platform_show_error("Engine3D - Erro", "Falha ao carregar 'assets/world_phase3.txt'.");
        std::printf("[ERRO] Falha ao carregar '%s'.\n", world_path);
        arena_destroy(&perm_arena);
        return 1;
    }

    Character hero{};
    SpringArmCamera spring_cam{};
    if (!character_load_from_file(&perm_arena, "assets/character_hero.txt", &hero, &spring_cam)) {
        if (!headless) platform_show_error("Engine3D - Erro", "Falha ao carregar 'assets/character_hero.txt'.");
        std::printf("[ERRO] Falha ao carregar 'assets/character_hero.txt'.\n");
        arena_destroy(&perm_arena);
        return 1;
    }

    // Posiciona o heroi no plato em frente ao Santuario olhando para -Z
    character_spawn(&hero, &spring_cam, &world, { 0.0f, 1.5f, 2.5f }, -PI32 * 0.5f);

    RpgState* rpg = arena_push_array<RpgState>(&perm_arena, 1);
    if (!rpg || !rpg_load_from_file(&perm_arena, rpg, "assets/rpg_phase6.txt")) {
        if (!headless) platform_show_error("Engine3D - Erro", "Falha ao carregar 'assets/rpg_phase6.txt'.");
        std::printf("[ERRO] Falha ao carregar 'assets/rpg_phase6.txt'.\n");
        arena_destroy(&perm_arena);
        return 1;
    }
    rpg_bind_world_zones(rpg, &world);


    AudioSystem audio{};
    audio_init(&perm_arena, &audio, !headless);
    if (audio_load_from_file(&perm_arena, &audio, "assets/audio_phase5.txt")) {
        audio_play_music(&audio, "exterior_theme");
    }


    EditorState editor{};
    editor_init(&perm_arena, &editor, world_path);

    Framebuffer fb = fb_create(&perm_arena, cfg.internal_width, cfg.internal_height);
    Renderer3D* renderer = renderer_create(&perm_arena, fb.width, fb.height, 0);
    if (!fb.pixels || !renderer) {
        if (renderer) renderer_destroy(renderer);
        audio_shutdown(&audio);
        arena_destroy(&perm_arena);
        return 1;
    }

    char* text_buf = arena_push_array<char>(&perm_arena, 16384);

    if (headless) {
        
        const u32 frames_to_run = 60;
        const i32 samples_per_frame = AUDIO_SAMPLE_RATE / 60; // 735 samples/frame = 1.0s em 60 frames
        i16* headless_wav = arena_push_array<i16>(&perm_arena, static_cast<size_t>(frames_to_run * samples_per_frame * 2));

        f64 t0 = platform_time_seconds();
        WorldRenderStats last_stats{};
        InputState sim_input{};

        for (u32 f = 0; f < frames_to_run; ++f) {
            sim_input.down[KEY_W] = (f < 30);
            sim_input.pressed[KEY_SPACE] = (f == 32);
            character_update(&hero, &world, &spring_cam, sim_input, 1.0f / 60.0f);
            dispatch_character_audio(&hero, &world, &audio);
            if (headless_wav) {
                audio_mix_stereo_i16(&audio, headless_wav + f * samples_per_frame * 2, samples_per_frame);
            }
            rpg_update(rpg, &hero, &world, 1.0f / 60.0f);
            world_update(&world, world.camera.pos, 1.0f / 60.0f);
            last_stats = world_render(&world, renderer, &fb, true, true);
            render_character_overlay_pass(&hero, rpg, &world, renderer, &fb, true, true);

        }

        f64 elapsed = platform_time_seconds() - t0;
        const char* out_ppm = "build/headless_frame.ppm";
        const char* out_txt = "build/headless_frame.txt";
        const char* out_wav = "build/headless_audio.wav";
        bool ok_ppm = fb_save_ppm(&fb, out_ppm);
        bool ok_wav = headless_wav && audio_save_wav(out_wav, headless_wav, static_cast<i32>(frames_to_run * samples_per_frame), AUDIO_SAMPLE_RATE);

        size_t tlen = text_view_render_world(renderer, &fb, &world, last_stats, text_buf, 16384, &hero, &spring_cam, &audio);
        bool ok_txt = file_write_all(out_txt, text_buf, tlen);

        std::printf("[HEADLESS] %u frames em %.3f ms (%.1f FPS teorico) | Audio WAV: '%s' (%s)\n",
                    frames_to_run,
                    elapsed * 1000.0,
                    frames_to_run / (elapsed > 0.0 ? elapsed : 1e-6),
                    out_wav, ok_wav ? "OK" : "FALHA");
        std::printf("[HEADLESS] PPM: '%s' (%s) | Espelho Textual: '%s' (%s)\n",
                    out_ppm, ok_ppm ? "OK" : "FALHA",
                    out_txt, ok_txt ? "OK" : "FALHA");
        if (tlen > 0) {
            std::printf("\n%s", text_buf);
        }

        audio_shutdown(&audio);
        renderer_destroy(renderer);
        arena_destroy(&perm_arena);
        return (ok_ppm && ok_txt && ok_wav) ? 0 : 1;

    }

    PlatformWindow* win = platform_window_create(&perm_arena, cfg.title, cfg.window_width, cfg.window_height);
    if (!win) {
        renderer_destroy(renderer);
        audio_shutdown(&audio);
        arena_destroy(&perm_arena);
        return 1;
    }

InputState input{};
bool use_multithread = true;
bool enable_fog = true;
HudState hud{};
hud.visible = true;
hud.fps = static_cast<f32>(cfg.target_fps);
hud.free_cam_mode = false;

f64 target_dt = 1.0 / static_cast<f64>(cfg.target_fps);
f64 last_time = platform_time_seconds();
f64 fps_timer = last_time;
u32 fps_counter = 0;

platform_query_system_stats(&hud.sys);
f64 sys_stats_timer = last_time;


Arena world_arena = arena_create(16 * 1024 * 1024);

while (platform_poll_events(win, &input)) {
    f64 now = platform_time_seconds();
    f32 dt = static_cast<f32>(now - last_time);
    if (dt > 0.05f) dt = 0.05f;
    last_time = now;

    if (input.pressed[KEY_ESCAPE] && rpg->panel == RPG_PANEL_NONE) break;

    if (input.pressed[KEY_T]) {
        hud.visible = !hud.visible;
        audio_play_sfx(&audio, "ui_toggle", 0.8f, hud.visible ? 1.1f : 0.9f, 0.0f);
    }
    if (input.pressed[KEY_M]) {
    audio.muted = !audio.muted;
    hud.audio_enabled = !audio.muted;
    if (!audio.muted) {
        audio_play_sfx(&audio, "ui_toggle", 0.9f, 1.0f, 0.0f);
    }
    editor_set_status(&editor, audio.muted ? "SOM MUDO [M]" : "SOM ATIVADO [M]", 1.8f);
    }
    if (input.pressed[KEY_F]) enable_fog = !enable_fog;
        if (input.pressed[KEY_C] && !editor.active && rpg->panel == RPG_PANEL_NONE) {
        hud.free_cam_mode = !hud.free_cam_mode;
        if (!hud.free_cam_mode) {
            if (hero.zone != world.active_zone) {
                hero.zone = world.active_zone;
                character_spawn(&hero, &spring_cam, &world, world.camera.pos, world.camera.yaw);
            } else {
                spring_cam.yaw = world.camera.yaw;
                spring_arm_update(&spring_cam, &hero, &world, nullptr, 0.0f);
            }
        }
    }

    bool reload_world = input.pressed[KEY_R];
    bool editor_reload = false;
    editor_update(&editor, &world, input, fb.width, fb.height, dt, &editor_reload);

    bool rpg_blocks_move = rpg_handle_input(
    rpg, &hero, &spring_cam, &world, input,
    !editor.active && !hud.free_cam_mode
);

if (reload_world || editor_reload) {
    arena_reset(&world_arena);
    World reloaded{};
    if (world_load_from_file(&world_arena, world_path, &reloaded)) {
        world = reloaded;
        editor_init(&world_arena, &editor, world_path);
        character_spawn(&hero, &spring_cam, &world, { 0.0f, 1.5f, 2.5f }, -PI32 * 0.5f);
        rpg_bind_world_zones(rpg, &world);
        editor_set_status(&editor, "MUNDO RECARREGADO DO TEXTO", 2.0f);
    }
} else if (editor.active || hud.free_cam_mode) {
    Vec3 prev_cam = world.camera.pos;
    update_free_camera(&world.camera, input, dt);
    character_update_animation(&hero, dt);
    world_update(&world, prev_cam, dt);
} else if (rpg_blocks_move) {
    hero.vel = Vec3{};
    character_update_animation(&hero, dt);
    world_update(&world, world.camera.pos, dt);
} else {
    character_update(&hero, &world, &spring_cam, input, dt);
    rpg_resolve_hero_collision(rpg, &hero);
    dispatch_character_audio(&hero, &world, &audio);
    world_update(&world, world.camera.pos, dt);
}

rpg_update(rpg, &hero, &world, dt);
dispatch_rpg_audio(rpg, &audio);
audio_update(&audio, dt);

WorldRenderStats stats = world_render(&world, renderer, &fb, enable_fog, use_multithread);
render_character_overlay_pass(&hero, rpg, &world, renderer, &fb, enable_fog, use_multithread);

    if (input.pressed[KEY_V] && text_buf) {
        platform_attach_console();
        size_t tlen = text_view_render_world(renderer, &fb, &world, stats, text_buf, 16384, &hero, &spring_cam, &audio);
        file_write_all("build/live_text_view.txt", text_buf, tlen);
        std::printf("\n%s", text_buf);
        editor_set_status(&editor, "TEXTO ESPELHO SALVO EM build/live_text_view.txt", 2.5f);
    }

    editor_draw_overlay(&editor, &world, renderer, &fb);
    hud_draw(&hud, &world, &hero, &spring_cam, &editor, &fb);
    rpg_draw_ui(rpg, &world, &editor, hud.visible, hud.font_name, &fb);
    platform_present_framebuffer(win, &fb);

    fps_counter++;
    f64 after_present = platform_time_seconds();
    if (after_present - fps_timer >= 0.25) {
        hud.fps = static_cast<f32>(static_cast<f64>(fps_counter) / (after_present - fps_timer));
        fps_timer = after_present;
        fps_counter = 0;
    }

    if (after_present - sys_stats_timer >= 0.5) {
        platform_query_system_stats(&hud.sys);
        sys_stats_timer = after_present;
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
    audio_shutdown(&audio);
    platform_sys_stats_shutdown();
    arena_destroy(&perm_arena);
    return 0;
}
