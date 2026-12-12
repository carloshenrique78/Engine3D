#include "../core/types.h"
#include "../core/parser.h"
#include "../platform/platform.h"
#include <cstdio>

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

    // Deve retornar nullptr se exceder capacidade
    void* too_big = arena_alloc(&a, 2048);
    TEST_ASSERT(too_big == nullptr);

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
        TEST_ASSERT(key.kind == TOK_IDENT);

        if (str_eq_lit(key.text, "name")) {
            TEST_ASSERT(lexer_read_str(&lex, &name));
        } else if (str_eq_lit(key.text, "hp")) {
            TEST_ASSERT(lexer_read_i32(&lex, &hp));
        } else if (str_eq_lit(key.text, "speed")) {
            TEST_ASSERT(lexer_read_f32(&lex, &speed));
        } else if (str_eq_lit(key.text, "unknown_block")) {
            TEST_ASSERT(lexer_skip_block(&lex));
        } else if (str_eq_lit(key.text, "tags")) {
            TEST_ASSERT(lexer_expect_kind(&lex, TOK_LBRACKET));
            while (lexer_peek(&lex).kind != TOK_RBRACKET) {
                Token tag = lexer_next(&lex);
                TEST_ASSERT(tag.kind == TOK_IDENT);
                tag_count++;
            }
            TEST_ASSERT(lexer_expect_kind(&lex, TOK_RBRACKET));
        }
    }

    TEST_ASSERT(lexer_expect_kind(&lex, TOK_RBRACE));
    TEST_ASSERT(str_eq_lit(name, "Heroi"));
    TEST_ASSERT(hp == 100);
    TEST_ASSERT(speed < -4.49f && speed > -4.51f);
    TEST_ASSERT(tag_count == 2);
    return true;
}

static bool test_framebuffer_and_ppm() {
    Arena a = arena_create(64 * 1024);
    Framebuffer fb = fb_create(&a, 16, 16);
    TEST_ASSERT(fb.pixels != nullptr);

    fb_clear(&fb, rgb_pack(255, 128, 64));
    TEST_ASSERT(fb.pixels[0] == 0x00FF8040);

    bool saved = fb_save_ppm(&fb, "build/test_out.ppm");
    TEST_ASSERT(saved);

    Str ppm = file_read_all(&a, "build/test_out.ppm");
    TEST_ASSERT(ppm.len == 13 + (16 * 16 * 3)); // "P6\n16 16\n255\n" = 12 bytes
    TEST_ASSERT(static_cast<u8>(ppm.data[13]) == 255);
    TEST_ASSERT(static_cast<u8>(ppm.data[14]) == 128);
    TEST_ASSERT(static_cast<u8>(ppm.data[15]) == 64);

    arena_destroy(&a);
    return true;
}

i32 run_all_tests() {
    std::printf("=== Executando Suite de Testes (Fase 1) ===\n");

    struct TestCase { const char* name; bool (*fn)(); };
    TestCase cases[] = {
        { "Arena Allocator",        test_arena },
        { "Text Lexer/Parser",      test_parser },
        { "Framebuffer & PPM Dump", test_framebuffer_and_ppm }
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