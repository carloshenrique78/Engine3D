#include "../core/types.h"
#include "../core/parser.h"
#include "../platform/platform.h"
#include "../math/math3d.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include <cstdio>
#include <cmath>
#include <cstring>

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

    // Ponto no centro (0,0,0) a distancia 5: w_clip = 5.0, x_ndc = 0, y_ndc = 0
    Vec4 clip = mat4_mul_vec4(vp, { 0.0f, 0.0f, 0.0f, 1.0f });
    TEST_ASSERT(std::fabs(clip.w - 5.0f) < 1e-4f);
    TEST_ASSERT(std::fabs(clip.x / clip.w) < 1e-4f);
    TEST_ASSERT(std::fabs(clip.y / clip.w) < 1e-4f);

    // Profundidade NDC em [0, 1]: z_near=1 -> 0, z_far=11 -> 1, z=5 -> (5-1)/(11-1)*1.1/5 = 0.88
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
    // Dois cubos alinhados no eixo Z: um vermelho perto (z=0) e um azul atras (z=-3)
    const char* txt =
        "environment { sky_color 0 0 0 ambient 1.0 sun_dir 0 0 -1 sun_color 255 255 255 }\n"
        "camera { pos 0 0 4 target 0 0 0 fov 60 near 0.2 far 50 }\n"
        "object { mesh \"box\" pos 0 0 -3 scale 2 2 2 color 0 0 255 }\n"
        "object { mesh \"box\" pos 0 0  0 scale 1 1 1 color 255 0 0 }\n";

    Arena a = arena_create(1024 * 1024);
    Scene scene{};
    TEST_ASSERT(scene_load_from_str(&a, str_lit(txt), &scene));

    Framebuffer fb = fb_create(&a, 64, 64);
    Renderer3D* r = renderer_create(&a, 64, 64, 1);

    renderer_draw_scene(r, &fb, &scene, false, false);

    // Pixel central (32, 32) deve mostrar o cubo vermelho da frente, nao o azul de tras
    u32 center = fb.pixels[32 * 64 + 32];
    u8 red = static_cast<u8>((center >> 16) & 0xFF);
    u8 blue = static_cast<u8>(center & 0xFF);
    TEST_ASSERT(red > 150 && blue == 0);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

static bool test_multithread_determinism() {
    Arena a = arena_create(2 * 1024 * 1024);
    Scene scene{};
    TEST_ASSERT(scene_load_from_file(&a, "assets/scene_demo.txt", &scene));

    Framebuffer fb_single = fb_create(&a, 160, 90);
    Framebuffer fb_multi  = fb_create(&a, 160, 90);

    Renderer3D* r = renderer_create(&a, 160, 90, 4);
    renderer_draw_scene(r, &fb_single, &scene, true, false);
    renderer_draw_scene(r, &fb_multi,  &scene, true, true);

    size_t pixel_bytes = 160 * 90 * sizeof(u32);
    TEST_ASSERT(std::memcmp(fb_single.pixels, fb_multi.pixels, pixel_bytes) == 0);

    renderer_destroy(r);
    arena_destroy(&a);
    return true;
}

i32 run_all_tests() {
    std::printf("=== Executando Suite de Testes (Fase 1 + Fase 2) ===\n");

    struct TestCase { const char* name; bool (*fn)(); };
    TestCase cases[] = {
        { "Arena Allocator",               test_arena },
        { "Text Lexer/Parser",             test_parser },
        { "Framebuffer & PPM Dump",        test_framebuffer_and_ppm },
        { "Math 3D (Vec/Mat/Perspective)", test_math3d },
        { "Scene & Mesh Text Parser",      test_scene_parser },
        { "Z-Buffer Occlusion",            test_zbuffer_occlusion },
        { "Multithread Tile Determinism",  test_multithread_determinism }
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