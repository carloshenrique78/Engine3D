#include "../core/types.h"
#include "../core/parser.h"
#include "../platform/platform.h"
#include "../math/math3d.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include "../render/text_view.h"
#include "../world/terrain.h"
#include "../world/world.h"
#include "../world/editor.h"
#include "../game/rpg.h"

#include <cstdio>
#include <cmath>
#include <cstring>
#include "../game/character.h"
#include "../audio/audio.h"

#define TEST_ASSERT(cond) do { \
    if (!(cond)) { \
        std::printf("[FALHA] %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        return false; \
    } \
} while (0)

static bool test_arena() {
    Arena a = arena_create(1024);
    TEST_ASSERT(a.base != nullptr);

    i32* nums = arena_push_array<i32>(&a, 10);
    TEST_ASSERT(nums != nullptr);
    for (i32 i = 0; i < 10; ++i) {
        TEST_ASSERT(nums[i] == 0);
        nums[i] = i * 7;
    }
    TEST_ASSERT(nums[9] == 63);

    arena_reset(&a);
    TEST_ASSERT(a.offset == 0);
    TEST_ASSERT(arena_alloc(&a, 2048) == nullptr);

    arena_destroy(&a);
    return true;
}

static bool test_parser() {
    const char* sample =
        "# Comentario de teste\n"
        "entity player {\n"
        "    name \"Heroi\"\n"
        "    hp 100\n"
        "    speed -4.5\n"
        "    unknown_block { nested { 1 2 3 } }\n"
        "    tags [ warrior agile ]\n"
        "}\n";

    Lexer lex = lexer_init(str_lit(sample));
    Token t = lexer_next(&lex);
    TEST_ASSERT(t.kind == TOK_IDENT && str_eq_lit(t.text, "entity"));
    t = lexer_next(&lex);
    TEST_ASSERT(t.kind == TOK_IDENT && str_eq_lit(t.text, "player"));
    TEST_ASSERT(lexer_expect_kind(&lex, TOK_LBRACE));

    Str name{};
    i32 hp = 0;
    f32 speed = 0.0f;
    i32 tag_count = 0;

    while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
        Token key = lexer_next(&lex);
        if (str_eq_lit(key.text, "name")) TEST_ASSERT(lexer_read_str(&lex, &name));
        else if (str_eq_lit(key.text, "hp")) TEST_ASSERT(lexer_read_i32(&lex, &hp));
        else if (str_eq_lit(key.text, "speed")) TEST_ASSERT(lexer_read_f32(&lex, &speed));
        else if (str_eq_lit(key.text, "unknown_block")) TEST_ASSERT(lexer_skip_block(&lex));
        else if (str_eq_lit(key.text, "tags")) {
            TEST_ASSERT(lexer_expect_kind(&lex, TOK_LBRACKET));
            while (lexer_peek(&lex).kind != TOK_RBRACKET) {
                lexer_next(&lex);
                tag_count++;
            }
            TEST_ASSERT(lexer_expect_kind(&lex, TOK_RBRACKET));
        }
    }

    TEST_ASSERT(lexer_expect_kind(&lex, TOK_RBRACE));
    TEST_ASSERT(str_eq_lit(name, "Heroi"));
    TEST_ASSERT(hp == 100);
    TEST_ASSERT(std::fabs(speed + 4.5f) < 1e-4f);
    TEST_ASSERT(tag_count == 2);
    return true;
}

static bool test_framebuffer_and_ppm() {
    Arena a = arena_create(64 * 1024);
    Framebuffer fb = fb_create(&a, 16, 16);
    TEST_ASSERT(fb.pixels != nullptr);

    fb_clear(&fb, rgb_pack(255, 128, 64));
    TEST_ASSERT(fb.pixels[0] == 0x00FF8040);

    TEST_ASSERT(fb_save_ppm(&fb, "build/test_out.ppm"));
    Str ppm = file_read_all(&a, "build/test_out.ppm");
    TEST_ASSERT(ppm.len == 13 + (16 * 16 * 3));
    TEST_ASSERT(static_cast<u8>(ppm.data[13]) == 255);
    TEST_ASSERT(static_cast<u8>(ppm.data[14]) == 128);
    TEST_ASSERT(static_cast<u8>(ppm.data[15]) == 64);

    arena_destroy(&a);
    return true;
}

static bool test_math3d() {
    Vec3 a{ 1.0f, 0.0f, 0.0f };
    Vec3 b{ 0.0f, 1.0f, 0.0f };
    Vec3 c = vec3_cross(a, b);
    TEST_ASSERT(std::fabs(c.z - 1.0f) < 1e-5f);

    Mat4 view = mat4_look_at({ 0.0f, 0.0f, 5.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f });
    Mat4 proj = mat4_perspective(90.0f * DEG2RAD, 1.0f, 1.0f, 11.0f);
    Mat4 vp = mat4_mul(proj, view);

    Vec4 clip = mat4_mul_vec4(vp, { 0.0f, 0.0f, 0.0f, 1.0f });
    TEST_ASSERT(std::fabs(clip.w - 5.0f) < 1e-4f);
    TEST_ASSERT(std::fabs(clip.x / clip.w) < 1e-4f);
    TEST_ASSERT(std::fabs(clip.y / clip.w) < 1e-4f);

    f32 z_ndc = clip.z / clip.w;
    TEST_ASSERT(z_ndc > 0.0f && z_ndc < 1.0f);
    return true;
}

static bool test_scene_parser() {
    const char* txt =
        "environment { sky_color 10 20 30 fog_start 5.0 fog_end 25.0 }\n"
        "camera { pos 0 2 5 target 0 0 0 fov 60 near 0.1 far 50 }\n"
        "mesh tri { vertices [ 0 1 0  -1 0 0  1 0 0 ] faces [ 0 1 2  200 100 50 ] }\n"
        "object { mesh \"tri\" pos 1 2 3 scale 2 2 2 }\n";

    Arena a = arena_create(256 * 1024);
    Scene scene{};
    TEST_ASSERT(scene_load_from_str(&a, str_lit(txt), &scene));
    TEST_ASSERT(scene.env.sky_color.r == 10 && scene.env.sky_color.b == 30);
    TEST_ASSERT(scene.object_count == 1);
    TEST_ASSERT(scene.objects[0].mesh->face_count == 1);
    TEST_ASSERT(scene.objects[0].mesh->faces[0].color.r == 200);

    arena_destroy(&a);
    return true;
}

static bool test_zbuffer_occlusion() {
    const char* txt =
        "environment { sky_color 0 0 0 ambient 1.0 sun_dir 0 0 -1 sun_color 255 255 255 }\n"
        "camera { pos 0 0 4 target 0 0 0 fov 60 near 0.2 far 50 }\n"
        "object { mesh \"box\" pos 0 0 -3 scale 2 2 2 color 0 0 255 }\n"
        "object { mesh \"box\" pos 0 0  0 scale 1 1 1 color 255 0 0 }\n";

    Arena a = arena_create(6 * 1024 * 1024);
    Scene scene{};
    TEST_ASSERT(scene_load_from_str(&a, str_lit(txt), &scene));

    Framebuffer fb = fb_create(&a, 64, 64);
    Renderer3D* r = renderer_create(&a, 64, 64, 1);
    TEST_ASSERT(r != nullptr);

    renderer_draw_scene(r, &fb, &scene, false, false);

    u32 center = fb.pixels[32 * 64 + 32];
    u8 red = static_cast<u8>((center >> 16) & 0xFF);
    u8 blue = static_cast<u8>(center & 0xFF);
    TEST_ASSERT(red > 150 && blue == 0);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

static bool test_multithread_determinism() {
    Arena a = arena_create(6 * 1024 * 1024);
    Scene scene{};
    TEST_ASSERT(scene_load_from_file(&a, "assets/scene_demo.txt", &scene));

    Framebuffer fb_single = fb_create(&a, 160, 90);
    Framebuffer fb_multi  = fb_create(&a, 160, 90);

    Renderer3D* r = renderer_create(&a, 160, 90, 4);
    TEST_ASSERT(r != nullptr);
    renderer_draw_scene(r, &fb_single, &scene, true, false);
    renderer_draw_scene(r, &fb_multi,  &scene, true, true);

    size_t pixel_bytes = 160 * 90 * sizeof(u32);
    TEST_ASSERT(std::memcmp(fb_single.pixels, fb_multi.pixels, pixel_bytes) == 0);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

// === Testes da Fase 3 (Mundo) ===

static bool test_terrain_streaming_and_edits() {
    Arena a = arena_create(6 * 1024 * 1024);
    TerrainConfig cfg{};
    cfg.chunk_quads = 12;
    cfg.quad_size = 2.0f;
    cfg.stream_radius = 2; // 5x5 = 25 chunks

    TerrainStreamer ts{};
    TEST_ASSERT(terrain_init(&a, &ts, cfg));
    terrain_update_streaming(&ts, { 0.0f, 5.0f, 0.0f }, true);

    TEST_ASSERT(ts.stats.chunks_active == 25);
    TEST_ASSERT(ts.stats.streamed_in_total == 25);
    TEST_ASSERT(ts.stats.streamed_out_total == 0);

    // Verifica presenca de agua na bacia do lago
    bool found_water = false;
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        if (ts.chunks[i].active && ts.chunks[i].has_water_tris) {
            found_water = true;
            break;
        }
    }
    TEST_ASSERT(found_water);

    // Escultura no terreno e persistencia apos streaming out -> streaming in
    f32 before_h = terrain_sample_height(&ts, 4.0f, 4.0f);
    terrain_apply_brush(&ts, { 4.0f, before_h, 4.0f }, 4.0f, 7.5f, 0, 0.0f);
    terrain_update_streaming(&ts, { 0.0f, 5.0f, 0.0f }, true);
    f32 sculpted_h = terrain_sample_height(&ts, 4.0f, 4.0f);
    TEST_ASSERT(sculpted_h > before_h + 4.0f);

    // Move camera para longe: descarrega chunks antigos
    terrain_update_streaming(&ts, { 160.0f, 5.0f, 160.0f }, true);
    TEST_ASSERT(ts.stats.streamed_out_total > 0);
    TEST_ASSERT(ts.stats.chunks_active == 25);

    // Retorna para origem: chunk volta a carregar mantendo a edicao
    terrain_update_streaming(&ts, { 0.0f, 5.0f, 0.0f }, true);
    f32 reloaded_h = terrain_sample_height(&ts, 4.0f, 4.0f);
    TEST_ASSERT(std::fabs(reloaded_h - sculpted_h) < 1e-4f);

    arena_destroy(&a);
    return true;
}

static bool test_world_sky_water_portals_determinism() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));
    TEST_ASSERT(w.zone_count >= 2);
    TEST_ASSERT(w.active_zone == 0);

    Framebuffer fb_single = fb_create(&a, 160, 90);
    Framebuffer fb_multi  = fb_create(&a, 160, 90);
    Renderer3D* r = renderer_create(&a, 160, 90, 4);
    TEST_ASSERT(r != nullptr);

    WorldRenderStats s1 = world_render(&w, r, &fb_single, true, false);
    WorldRenderStats s2 = world_render(&w, r, &fb_multi, true, true);

    TEST_ASSERT(s1.portals_visible >= 1);
    TEST_ASSERT(s1.chunks_visible > 0);
    TEST_ASSERT(s2.portals_visible == s1.portals_visible);
    TEST_ASSERT(std::memcmp(fb_single.pixels, fb_multi.pixels, 160 * 90 * sizeof(u32)) == 0);

    // Verifica que o framebuffer contem ceu, agua, terreno e interior visto atraves do portal
    const u8* tags = renderer_tags_buffer(r);
    bool has_sky = false, has_water = false, has_terrain = false, has_interior = false;
    for (i32 i = 0; i < 160 * 90; ++i) {
        u8 t = tags[i];
        if (t == TAG_SKY || t == TAG_CLOUD || t == TAG_SUN) has_sky = true;
        if (t == TAG_WATER) has_water = true;
        if (t == TAG_TERRAIN_LOW || t == TAG_TERRAIN_MID || t == TAG_TERRAIN_HIGH) has_terrain = true;
        if (t == TAG_INTERIOR) has_interior = true;
    }
    TEST_ASSERT(has_sky && has_water && has_terrain && has_interior);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

static bool test_portal_traversal_and_exit_view() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    // Posiciona na frente do portal "entrada_santuario" (0, 1.0, -6.0) e atravessa para -Z
    Vec3 prev_pos = { 0.0f, 2.3f, -5.2f };
    w.camera.pos  = { 0.0f, 2.3f, -6.4f };
    w.camera.yaw  = -PI32 * 0.5f;
    w.camera.pitch = 0.0f;

    world_update(&w, prev_pos, 1.0f / 60.0f);
    TEST_ASSERT(w.active_zone == 1);

    // Gira camera para tras (+Z) para enxergar o mundo exterior atraves de "saida_exterior"
    w.camera.pos = { 0.0f, 1.4f, 3.0f };
    w.camera.yaw = PI32 * 0.5f;
    w.camera.pitch = 0.0f;

    Framebuffer fb = fb_create(&a, 160, 90);
    Renderer3D* r = renderer_create(&a, 160, 90, 2);
    TEST_ASSERT(r != nullptr);

    WorldRenderStats st = world_render(&w, r, &fb, true, true);
    TEST_ASSERT(st.portals_visible >= 1);

    const u8* tags = renderer_tags_buffer(r);
    bool sees_exterior_through_portal = false;
    for (i32 i = 0; i < 160 * 90; ++i) {
        if (tags[i] == TAG_SKY || tags[i] == TAG_TERRAIN_MID || tags[i] == TAG_TERRAIN_LOW) {
            sees_exterior_through_portal = true;
            break;
        }
    }
    TEST_ASSERT(sees_exterior_through_portal);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

static bool test_editor_save_load_and_text_view() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w1{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w1));

    u32 base_objs = w1.zones[0].object_count;
    f32 before_h = terrain_sample_height(&w1.terrain, 6.0f, 6.0f);
    terrain_apply_brush(&w1.terrain, { 6.0f, before_h, 6.0f }, 3.5f, 5.0f, 0, 0.0f);
    terrain_update_streaming(&w1.terrain, w1.camera.pos, false);
    f32 edited_h = terrain_sample_height(&w1.terrain, 6.0f, 6.0f);

    const Mesh* rock = find_mesh_by_name(w1.meshes, w1.mesh_count, str_lit("rock"));
    TEST_ASSERT(rock != nullptr);
    w1.zones[0].objects[w1.zones[0].object_count++] = SceneObject{
        rock, { 6.0f, edited_h, 6.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }, { 255, 255, 255 }, 0.0f
    };

    const char* saved_path = "build/test_world_saved.txt";
    TEST_ASSERT(world_save_to_file(&w1, saved_path));

    World w2{};
    TEST_ASSERT(world_load_from_file(&a, saved_path, &w2));
    TEST_ASSERT(w2.terrain.edit_count == w1.terrain.edit_count);
    TEST_ASSERT(w2.zones[0].object_count == base_objs + 1);
    TEST_ASSERT(std::fabs(terrain_sample_height(&w2.terrain, 6.0f, 6.0f) - edited_h) < 1e-2f);

    Framebuffer fb = fb_create(&a, 160, 90);
    Renderer3D* r = renderer_create(&a, 160, 90, 2);
    TEST_ASSERT(r != nullptr);
    WorldRenderStats st = world_render(&w2, r, &fb, true, true);

    char tbuf[8192]{};
    size_t tlen = text_view_render_world(r, &fb, &w2, st, tbuf, sizeof(tbuf));
    TEST_ASSERT(tlen > 100);
    TEST_ASSERT(std::strstr(tbuf, "=== TEXT_VIEW") != nullptr);
    TEST_ASSERT(std::strstr(tbuf, "exterior") != nullptr);
    TEST_ASSERT(std::strstr(tbuf, "Portal") != nullptr);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

// === Testes da Fase 4 (Personagem, Caminhada Procedural, Colisao e Spring-Arm) ===

static bool test_character_text_model_hierarchy() {
    Arena a = arena_create(2 * 1024 * 1024);
    Character ch{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &ch, &cam));
    TEST_ASSERT(ch.part_count == 6);
    TEST_ASSERT(ch.idx_torso >= 0 && ch.idx_head >= 0);
    TEST_ASSERT(ch.idx_arm_l >= 0 && ch.idx_arm_r >= 0);
    TEST_ASSERT(ch.idx_leg_l >= 0 && ch.idx_leg_r >= 0);
    TEST_ASSERT(ch.parts[ch.idx_head].parent_idx == ch.idx_torso);
    TEST_ASSERT(ch.parts[ch.idx_leg_l].parent_idx == -1);
    TEST_ASSERT(cam.ideal_dist > cam.min_dist);

    arena_destroy(&a);
    return true;
}

static bool test_character_procedural_walk() {
    Arena a = arena_create(2 * 1024 * 1024);
    Character ch{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &ch, &cam));

    ch.grounded = true;
    ch.vel = { 0.0f, 0.0f, -4.5f };

    // Avanca varios passos da simulacao de animacao
    for (i32 i = 0; i < 15; ++i) {
        character_update_animation(&ch, 1.0f / 60.0f);
    }

    TEST_ASSERT(ch.state == CHAR_STATE_WALK);
    f32 leg_l_rx = ch.parts[ch.idx_leg_l].anim_rot.x;
    f32 leg_r_rx = ch.parts[ch.idx_leg_r].anim_rot.x;
    f32 arm_l_rx = ch.parts[ch.idx_arm_l].anim_rot.x;
    f32 arm_r_rx = ch.parts[ch.idx_arm_r].anim_rot.x;

    // Pernas oscilam em oposicao e bracos oscilam em contra-fase com as pernas
    TEST_ASSERT(std::fabs(leg_l_rx) > 0.1f);
    TEST_ASSERT(std::fabs(leg_l_rx + leg_r_rx) < 1e-4f);
    TEST_ASSERT((leg_l_rx * arm_l_rx) < 0.0f);
    TEST_ASSERT(std::fabs(arm_l_rx + arm_r_rx) < 1e-4f);

    arena_destroy(&a);
    return true;
}

static bool test_character_collision_and_portal() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    Character ch{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &ch, &cam));

    // 1. Testa queda por gravidade ate repousar exatamente no solo
    character_spawn(&ch, &cam, &w, { 0.0f, 6.0f, 2.5f }, -PI32 * 0.5f);
    ch.grounded = false;
    InputState empty_in{};
    for (i32 i = 0; i < 90; ++i) {
        character_update(&ch, &w, &cam, empty_in, 1.0f / 60.0f);
    }
    f32 ground_y = terrain_sample_height(&w.terrain, 0.0f, 2.5f);
    TEST_ASSERT(ch.grounded);
    TEST_ASSERT(std::fabs(ch.pos.y - ground_y) < 0.05f);

    // 2. Testa colisao horizontal contra parede solida da fachada do Santuario (x=-2.4, z=-6.6)
    ch.pos = { -2.4f, 1.2f, -4.5f };
    ch.yaw = -PI32 * 0.5f;
    cam.yaw = -PI32 * 0.5f;
    InputState walk_in{};
    walk_in.down[KEY_W] = true;
    for (i32 i = 0; i < 60; ++i) {
        character_update(&ch, &w, &cam, walk_in, 1.0f / 60.0f);
    }
    // A parede esta em z = -5.4 (-6.6 + 1.2); com raio 0.35 o heroi nao pode passar de z = -5.05
    TEST_ASSERT(ch.pos.z >= -5.10f);

    // 3. Testa travessia do vao da porta ("entrada_santuario" em x=0, z=-6.0)
    ch.pos = { 0.0f, 1.0f, -5.2f };
    ch.vel = Vec3{};
    for (i32 i = 0; i < 30; ++i) {
        character_update(&ch, &w, &cam, walk_in, 1.0f / 60.0f);
    }
    TEST_ASSERT(ch.zone == 1 && w.active_zone == 1);

    arena_destroy(&a);
    return true;
}

static bool test_spring_arm_wall_avoidance() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    Character ch{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &ch, &cam));

    // Entra no santuario e coloca o heroi de costas bem perto da parede frontal (z=6.0), olhando para -Z
    ch.zone = 1;
    w.active_zone = 1;
    ch.pos = { -3.5f, 0.0f, 4.8f };
    ch.yaw = -PI32 * 0.5f;
    cam.yaw = -PI32 * 0.5f;
    cam.pitch = 0.0f;
    cam.current_dist = cam.ideal_dist;

    spring_arm_update(&cam, &ch, &w, nullptr, 1.0f / 60.0f);

    // Parede esta em z = 5.7 (6.0 - 0.3); camera deve ter recolhido para menos de 1.2m (vs 3.85m ideal)
    TEST_ASSERT(cam.current_dist < 1.2f);
    TEST_ASSERT(w.camera.pos.z < 5.65f);

    arena_destroy(&a);
    return true;
}

// === Testes da Fase 5 (Audio: Sintetizador, Mixer, Partitura em Texto e SFX) ===

static bool test_audio_text_parser_and_notes() {
    Arena a = arena_create(256 * 1024);
    AudioSystem audio{};
    TEST_ASSERT(audio_init(&a, &audio, false));
    TEST_ASSERT(audio_load_from_file(&a, &audio, "assets/audio_phase5.txt"));

    TEST_ASSERT(audio.sfx_count >= 7);
    TEST_ASSERT(audio.track_count >= 2);
    TEST_ASSERT(audio_find_sfx(&audio, "step_grass") >= 0);
    TEST_ASSERT(audio_find_sfx(&audio, "portal") >= 0);
    TEST_ASSERT(audio_find_track(&audio, "exterior_theme") >= 0);

    // Verifica afinacao padrao A4 = 440 Hz e pausa "-" = 0 Hz
    TEST_ASSERT(std::fabs(audio_note_to_freq(str_lit("A4")) - 440.0f) < 0.05f);
    TEST_ASSERT(std::fabs(audio_note_to_freq(str_lit("C4")) - 261.63f) < 0.15f);
    TEST_ASSERT(audio_note_to_freq(str_lit("-")) == 0.0f);

    arena_destroy(&a);
    return true;
}

static bool test_audio_synth_determinism_and_wav() {
    Arena a = arena_create(512 * 1024);
    AudioSystem a1{};
    AudioSystem a2{};
    TEST_ASSERT(audio_init(&a, &a1, false));
    TEST_ASSERT(audio_init(&a, &a2, false));
    TEST_ASSERT(audio_load_from_file(&a, &a1, "assets/audio_phase5.txt"));
    TEST_ASSERT(audio_load_from_file(&a, &a2, "assets/audio_phase5.txt"));

    TEST_ASSERT(audio_play_music(&a1, "exterior_theme"));
    TEST_ASSERT(audio_play_music(&a2, "exterior_theme"));
    TEST_ASSERT(audio_play_sfx(&a1, "jump"));
    TEST_ASSERT(audio_play_sfx(&a2, "jump"));

    constexpr i32 FRAMES = 4410; // 0.1s a 44100 Hz
    i16* buf1 = arena_push_array<i16>(&a, FRAMES * 2);
    i16* buf2 = arena_push_array<i16>(&a, FRAMES * 2);

    audio_mix_stereo_i16(&a1, buf1, FRAMES);
    audio_mix_stereo_i16(&a2, buf2, FRAMES);

    // Sintese deve ser deterministica bit a bit e produzir sinal audivel
    TEST_ASSERT(std::memcmp(buf1, buf2, FRAMES * 2 * sizeof(i16)) == 0);
    TEST_ASSERT(a1.stats.peak_level > 0.02f);

    // Exportacao WAV valida (44 bytes de cabecalho + amostras PCM)
    const char* wav_path = "build/test_audio.wav";
    TEST_ASSERT(audio_save_wav(wav_path, buf1, FRAMES, AUDIO_SAMPLE_RATE));
    Str wav_file = file_read_all(&a, wav_path);
    TEST_ASSERT(wav_file.len == 44 + static_cast<size_t>(FRAMES) * 4);
    TEST_ASSERT(std::memcmp(wav_file.data, "RIFF", 4) == 0);

    arena_destroy(&a);
    return true;
}

static bool test_character_audio_events() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    Character ch{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &ch, &cam));
    character_spawn(&ch, &cam, &w, { 0.0f, 1.5f, 2.5f }, -PI32 * 0.5f);

    // Simula caminhada por ate 90 frames (1.5s) para completar pelo menos meio ciclo de passada
    InputState walk_in{};
    walk_in.down[KEY_W] = true;
    bool got_step = false;
    for (i32 i = 0; i < 90; ++i) {
        character_update(&ch, &w, &cam, walk_in, 1.0f / 60.0f);
        if (ch.frame_events & (CHAR_EVT_STEP_GRASS | CHAR_EVT_STEP_STONE | CHAR_EVT_STEP_WATER)) {
            got_step = true;
            break;
        }
    }
    TEST_ASSERT(got_step);

    // Garante que o personagem esteja no chao antes de testar o pulo
    InputState idle_in{};
    for (i32 i = 0; i < 30 && !ch.grounded; ++i) {
        character_update(&ch, &w, &cam, idle_in, 1.0f / 60.0f);
    }

    // Simula pulo para gerar CHAR_EVT_JUMP
    InputState jump_in{};
    jump_in.pressed[KEY_SPACE] = true;
    character_update(&ch, &w, &cam, jump_in, 1.0f / 60.0f);
    TEST_ASSERT((ch.frame_events & CHAR_EVT_JUMP) != 0);

    arena_destroy(&a);
    return true;
}

// === Testes da Fase 6 (RPG: NPCs, Dialogos, Inventario, Missoes e Save/Load) ===

static bool test_rpg_text_parser() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    RpgState* rpg = arena_push_array<RpgState>(&a, 1);
    TEST_ASSERT(rpg != nullptr);
    TEST_ASSERT(rpg_load_from_file(&a, rpg, "assets/rpg_phase6.txt"));
    rpg_bind_world_zones(rpg, &w);

    TEST_ASSERT(rpg->item_def_count >= 3);
    TEST_ASSERT(rpg->quest_count >= 2);
    TEST_ASSERT(rpg->npc_count >= 2);
    TEST_ASSERT(rpg->world_item_count >= 3);
    TEST_ASSERT(rpg->dialogue_count >= 12);
    TEST_ASSERT(rpg->npcs[0].zone_idx == 0);
    TEST_ASSERT(rpg->npcs[1].zone_idx == 1);

    arena_destroy(&a);
    return true;
}

static bool test_rpg_dialogue_and_inventory() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    RpgState* rpg = arena_push_array<RpgState>(&a, 1);
    TEST_ASSERT(rpg_load_from_file(&a, rpg, "assets/rpg_phase6.txt"));
    rpg_bind_world_zones(rpg, &w);

    // Fala com Anciao Lira -> escolhe suprimentos -> recebe pocao e flag
    i32 anciao_idx = rpg_find_npc_idx(rpg, "anciao");
    TEST_ASSERT(anciao_idx >= 0);
    TEST_ASSERT(rpg_start_dialogue(rpg, anciao_idx));
    TEST_ASSERT(rpg->panel == RPG_PANEL_DIALOGUE);

    // Opcao 1 = "Preciso de suprimentos antes."
    TEST_ASSERT(rpg_choose_dialogue_option(rpg, 1));
    TEST_ASSERT(rpg_get_flag(rpg, "pegou_suprimento"));
    TEST_ASSERT(rpg_item_count(rpg, "pocao_vida") == 1);

    // Testa uso da pocao no inventario
    rpg->hero_hp = 50;
    TEST_ASSERT(rpg_use_inventory_slot(rpg, 0));
    TEST_ASSERT(rpg->hero_hp == 95);
    TEST_ASSERT(rpg_item_count(rpg, "pocao_vida") == 0);

    arena_destroy(&a);
    return true;
}

static bool test_rpg_quest_completion_and_levelup() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    Character hero{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &hero, &cam));

    RpgState* rpg = arena_push_array<RpgState>(&a, 1);
    TEST_ASSERT(rpg_load_from_file(&a, rpg, "assets/rpg_phase6.txt"));
    rpg_bind_world_zones(rpg, &w);

    // 1. Aceita missao principal com Anciao Lira
    i32 anciao_idx = rpg_find_npc_idx(rpg, "anciao");
    TEST_ASSERT(rpg_start_dialogue(rpg, anciao_idx));
    TEST_ASSERT(rpg_choose_dialogue_option(rpg, 0));
    i32 qi = rpg_find_quest_idx(rpg, "luz_do_santuario");
    TEST_ASSERT(qi >= 0 && rpg->quests[qi].status == QUEST_ACTIVE);

    // 2. Entra no santuario e coleta Reliquia Solar no altar
    hero.zone = 1;
    w.active_zone = 1;
    hero.pos = { 0.0f, 0.0f, -2.0f };
    TEST_ASSERT(rpg_interact_nearest(rpg, &hero, &w));
    TEST_ASSERT(rpg_item_count(rpg, "reliquia_solar") == 1);
    TEST_ASSERT(rpg->quests[qi].status == QUEST_READY);

    // 3. Retorna para Anciao Lira e entrega a Reliquia -> Nivel 2
    hero.zone = 0;
    w.active_zone = 0;
    TEST_ASSERT(rpg_start_dialogue(rpg, anciao_idx));
    TEST_ASSERT(rpg_choose_dialogue_option(rpg, 0));
    TEST_ASSERT(rpg->quests[qi].status == QUEST_COMPLETED);
    TEST_ASSERT(rpg_item_count(rpg, "reliquia_solar") == 0);
    TEST_ASSERT(rpg->hero_level == 2);
    TEST_ASSERT(rpg->hero_gold == 60);

    arena_destroy(&a);
    return true;
}

static bool test_rpg_save_and_load_roundtrip() {
    Arena a = arena_create(16 * 1024 * 1024);
    World w{};
    TEST_ASSERT(world_load_from_file(&a, "assets/world_phase3.txt", &w));

    Character hero{};
    SpringArmCamera cam{};
    TEST_ASSERT(character_load_from_file(&a, "assets/character_hero.txt", &hero, &cam));

    RpgState* rpg = arena_push_array<RpgState>(&a, 1);
    TEST_ASSERT(rpg_load_from_file(&a, rpg, "assets/rpg_phase6.txt"));
    rpg_bind_world_zones(rpg, &w);

    // Modifica estado e salva em texto
    hero.zone = 1;
    w.active_zone = 1;
    hero.pos = { 1.5f, 0.0f, 2.25f };
    rpg->hero_hp = 65;
    rpg->hero_gold = 77;
    rpg->hero_xp = 30;
    rpg_add_item(rpg, "erva_azul", 2);
    rpg_set_flag(rpg, "pegou_suprimento", true);
    rpg->world_items[0].collected = true;
    i32 qi = rpg_find_quest_idx(rpg, "luz_do_santuario");
    rpg->quests[qi].status = QUEST_ACTIVE;

    const char* save_path = "build/test_rpg_save.txt";
    TEST_ASSERT(rpg_save_to_file(rpg, &hero, &w, save_path));

    // Altera tudo para valores diferentes e recarrega do save
    hero.zone = 0;
    w.active_zone = 0;
    hero.pos = { 0.0f, 1.0f, 0.0f };
    rpg->hero_hp = 10;
    rpg->hero_gold = 0;
    rpg->hero_xp = 0;
    rpg->inventory_count = 0;
    rpg->flag_count = 0;
    rpg->world_items[0].collected = false;
    rpg->quests[qi].status = QUEST_LOCKED;

    TEST_ASSERT(rpg_load_save_from_file(rpg, &hero, &cam, &w, save_path));
    TEST_ASSERT(hero.zone == 1 && w.active_zone == 1);
    TEST_ASSERT(std::fabs(hero.pos.x - 1.5f) < 1e-2f && std::fabs(hero.pos.z - 2.25f) < 1e-2f);
    TEST_ASSERT(rpg->hero_hp == 65 && rpg->hero_gold == 77 && rpg->hero_xp == 30);
    TEST_ASSERT(rpg_item_count(rpg, "erva_azul") == 2);
    TEST_ASSERT(rpg_get_flag(rpg, "pegou_suprimento"));
    TEST_ASSERT(rpg->world_items[0].collected);
    TEST_ASSERT(rpg->quests[qi].status == QUEST_ACTIVE);

    arena_destroy(&a);
    return true;
}


i32 run_all_tests() {
    std::printf("=== Executando Suite de Testes (Fase 1 + Fase 2 + Fase 3 + Fase 4) ===\n");

    struct TestCase { const char* name; bool (*fn)(); };
    TestCase cases[] = {
        { "Arena Allocator",                 test_arena },
        { "Text Lexer/Parser",               test_parser },
        { "Framebuffer & PPM Dump",          test_framebuffer_and_ppm },
        { "Math 3D (Vec/Mat/Perspective)",   test_math3d },
        { "Scene & Mesh Text Parser",        test_scene_parser },
        { "Z-Buffer Occlusion",              test_zbuffer_occlusion },
        { "Multithread Tile Determinism",    test_multithread_determinism },
        { "Terrain Streaming & Edits",       test_terrain_streaming_and_edits },
        { "Sky, Water, Portals & Determin.", test_world_sky_water_portals_determinism },
        { "Portal Traversal & Exit View",    test_portal_traversal_and_exit_view },
        { "Editor Save/Load & Text View",    test_editor_save_load_and_text_view },
        { "Character Text Model Hierarchy",  test_character_text_model_hierarchy },
        { "Character Procedural Walk",       test_character_procedural_walk },
        { "Character Collision & Portal",    test_character_collision_and_portal },
        { "Spring-Arm Camera Wall Avoid",    test_spring_arm_wall_avoidance },
        { "Audio Text Parser & Notes",       test_audio_text_parser_and_notes },
        { "Audio Synth Determinism & WAV",   test_audio_synth_determinism_and_wav },
        { "Character Audio Events",          test_character_audio_events },
        { "RPG Text Parser & Bindings",      test_rpg_text_parser },
        { "RPG Dialogue & Inventory",        test_rpg_dialogue_and_inventory },
        { "RPG Quest Complete & Level Up",   test_rpg_quest_completion_and_levelup },
        { "RPG Save/Load Roundtrip",         test_rpg_save_and_load_roundtrip }


    };

    i32 passed = 0;
    i32 total = static_cast<i32>(sizeof(cases) / sizeof(cases[0]));

    for (i32 i = 0; i < total; ++i) {
        if (cases[i].fn()) {
            std::printf("[OK]   %s\n", cases[i].name);
            passed++;
        } else {
            std::printf("[ERRO] %s\n", cases[i].name);
        }
    }

    std::printf("Resultado: %d/%d testes passaram.\n", passed, total);
    return (passed == total) ? 0 : 1;
}