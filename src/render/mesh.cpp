#include "mesh.h"
#include "../core/parser.h"
#include <cstring>
#include <cmath>

static void copy_str_to_buf(char* dst, size_t dst_size, Str s) {
    size_t n = s.len < dst_size - 1 ? s.len : dst_size - 1;
    if (n > 0 && s.data) std::memcpy(dst, s.data, n);
    dst[n] = '\0';
}

Mesh mesh_create_box(Arena* arena, const char* name) {
    Mesh m{};
    copy_str_to_buf(m.name, sizeof(m.name), str_lit(name));

    m.vertex_count = 8;
    m.vertices = arena_push_array<Vec3>(arena, 8);
    m.vertices[0] = { -0.5f, -0.5f,  0.5f };
    m.vertices[1] = {  0.5f, -0.5f,  0.5f };
    m.vertices[2] = {  0.5f,  0.5f,  0.5f };
    m.vertices[3] = { -0.5f,  0.5f,  0.5f };
    m.vertices[4] = { -0.5f, -0.5f, -0.5f };
    m.vertices[5] = {  0.5f, -0.5f, -0.5f };
    m.vertices[6] = {  0.5f,  0.5f, -0.5f };
    m.vertices[7] = { -0.5f,  0.5f, -0.5f };

    m.face_count = 12;
    m.faces = arena_push_array<TriFace>(arena, 12);
    ColorRGB w{ 255, 255, 255 };
    TriFace tris[12] = {
        { 0, 1, 2, w }, { 0, 2, 3, w }, // Frente (+Z)
        { 1, 5, 6, w }, { 1, 6, 2, w }, // Direita (+X)
        { 5, 4, 7, w }, { 5, 7, 6, w }, // Tras (-Z)
        { 4, 0, 3, w }, { 4, 3, 7, w }, // Esquerda (-X)
        { 3, 2, 6, w }, { 3, 6, 7, w }, // Topo (+Y)
        { 4, 5, 1, w }, { 4, 1, 0, w }  // Base (-Y)
    };
    std::memcpy(m.faces, tris, sizeof(tris));
    return m;
}

Mesh mesh_create_ground_grid(Arena* arena, const char* name, i32 tiles_per_side) {
    Mesh m{};
    copy_str_to_buf(m.name, sizeof(m.name), str_lit(name));

    i32 n = tiles_per_side < 1 ? 1 : tiles_per_side;
    i32 verts_per_row = n + 1;
    m.vertex_count = static_cast<u32>(verts_per_row * verts_per_row);
    m.vertices = arena_push_array<Vec3>(arena, m.vertex_count);

    f32 step = 1.0f / static_cast<f32>(n);
    for (i32 z = 0; z <= n; ++z) {
        for (i32 x = 0; x <= n; ++x) {
            u32 idx = static_cast<u32>(z * verts_per_row + x);
            m.vertices[idx] = {
                -0.5f + static_cast<f32>(x) * step,
                0.0f,
                -0.5f + static_cast<f32>(z) * step
            };
        }
    }

    m.face_count = static_cast<u32>(n * n * 2);
    m.faces = arena_push_array<TriFace>(arena, m.face_count);

    u32 f = 0;
    for (i32 z = 0; z < n; ++z) {
        for (i32 x = 0; x < n; ++x) {
            u32 i00 = static_cast<u32>(z * verts_per_row + x);
            u32 i10 = i00 + 1;
            u32 i01 = i00 + static_cast<u32>(verts_per_row);
            u32 i11 = i01 + 1;

            bool alt = ((x + z) & 1) != 0;
            ColorRGB c = alt ? ColorRGB{ 225, 235, 220 } : ColorRGB{ 255, 255, 255 };

            // CCW visto de cima (+Y)
            m.faces[f++] = { i00, i01, i11, c };
            m.faces[f++] = { i00, i11, i10, c };
        }
    }
    return m;
}

static bool parse_rgb(Lexer* lex, ColorRGB* out) {
    i32 r = 255, g = 255, b = 255;
    if (!lexer_read_i32(lex, &r)) return false;
    if (!lexer_read_i32(lex, &g)) return false;
    if (!lexer_read_i32(lex, &b)) return false;
    out->r = static_cast<u8>(r < 0 ? 0 : (r > 255 ? 255 : r));
    out->g = static_cast<u8>(g < 0 ? 0 : (g > 255 ? 255 : g));
    out->b = static_cast<u8>(b < 0 ? 0 : (b > 255 ? 255 : b));
    return true;
}

static bool parse_vec3(Lexer* lex, Vec3* out) {
    return lexer_read_f32(lex, &out->x) &&
           lexer_read_f32(lex, &out->y) &&
           lexer_read_f32(lex, &out->z);
}

static const Mesh* find_mesh_by_name(const Mesh* meshes, u32 count, Str name) {
    for (u32 i = 0; i < count; ++i) {
        if (str_eq_lit(name, meshes[i].name)) return &meshes[i];
    }
    return nullptr;
}

bool scene_load_from_str(Arena* arena, Str source, Scene* out_scene) {
    if (!out_scene || !source.data) return false;
    *out_scene = Scene{};

    constexpr u32 MAX_MESHES = 64;
    constexpr u32 MAX_OBJECTS = 512;

    out_scene->meshes = arena_push_array<Mesh>(arena, MAX_MESHES);
    out_scene->objects = arena_push_array<SceneObject>(arena, MAX_OBJECTS);
    if (!out_scene->meshes || !out_scene->objects) return false;

    // Registra primitivas embutidas
    out_scene->meshes[out_scene->mesh_count++] = mesh_create_box(arena, "box");
    out_scene->meshes[out_scene->mesh_count++] = mesh_create_ground_grid(arena, "ground", 16);

    Vec3 cam_target{ 0.0f, 0.0f, 0.0f };
    bool has_target = false;

    Lexer lex = lexer_init(source);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) return false;

        if (str_eq_lit(top.text, "environment")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "sky_color")) parse_rgb(&lex, &out_scene->env.sky_color);
                else if (str_eq_lit(k.text, "fog_color")) parse_rgb(&lex, &out_scene->env.fog_color);
                else if (str_eq_lit(k.text, "fog_start")) lexer_read_f32(&lex, &out_scene->env.fog_start);
                else if (str_eq_lit(k.text, "fog_end")) lexer_read_f32(&lex, &out_scene->env.fog_end);
                else if (str_eq_lit(k.text, "sun_dir")) parse_vec3(&lex, &out_scene->env.sun_dir);
                else if (str_eq_lit(k.text, "sun_color")) parse_rgb(&lex, &out_scene->env.sun_color);
                else if (str_eq_lit(k.text, "ambient")) lexer_read_f32(&lex, &out_scene->env.ambient);
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
            out_scene->env.sun_dir = vec3_normalize(out_scene->env.sun_dir);
        } else if (str_eq_lit(top.text, "camera")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "pos")) parse_vec3(&lex, &out_scene->camera.pos);
                else if (str_eq_lit(k.text, "target")) { parse_vec3(&lex, &cam_target); has_target = true; }
                else if (str_eq_lit(k.text, "fov")) lexer_read_f32(&lex, &out_scene->camera.fov_deg);
                else if (str_eq_lit(k.text, "near")) lexer_read_f32(&lex, &out_scene->camera.z_near);
                else if (str_eq_lit(k.text, "far")) lexer_read_f32(&lex, &out_scene->camera.z_far);
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
        } else if (str_eq_lit(top.text, "mesh")) {
            Token name_tok{};
            if (!lexer_expect_kind(&lex, TOK_IDENT, &name_tok)) return false;
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;

            Mesh m{};
            copy_str_to_buf(m.name, sizeof(m.name), name_tok.text);

            // Aloca buffers temporarios na arena
            Vec3* temp_verts = arena_push_array<Vec3>(arena, 2048);
            TriFace* temp_faces = arena_push_array<TriFace>(arena, 4096);

            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "vertices")) {
                    if (!lexer_expect_kind(&lex, TOK_LBRACKET)) return false;
                    while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                        Vec3 v{};
                        if (!parse_vec3(&lex, &v)) return false;
                        if (m.vertex_count < 2048) temp_verts[m.vertex_count++] = v;
                    }
                    if (!lexer_expect_kind(&lex, TOK_RBRACKET)) return false;
                } else if (str_eq_lit(k.text, "faces")) {
                    if (!lexer_expect_kind(&lex, TOK_LBRACKET)) return false;
                    while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                        i32 i0 = 0, i1 = 0, i2 = 0;
                        ColorRGB c{};
                        if (!lexer_read_i32(&lex, &i0) || !lexer_read_i32(&lex, &i1) || !lexer_read_i32(&lex, &i2)) return false;
                        if (!parse_rgb(&lex, &c)) return false;
                        if (m.face_count < 4096) {
                            temp_faces[m.face_count++] = {
                                static_cast<u32>(i0),
                                static_cast<u32>(i1),
                                static_cast<u32>(i2),
                                c
                            };
                        }
                    }
                    if (!lexer_expect_kind(&lex, TOK_RBRACKET)) return false;
                }
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;

            m.vertices = temp_verts;
            m.faces = temp_faces;
            if (out_scene->mesh_count < MAX_MESHES) {
                out_scene->meshes[out_scene->mesh_count++] = m;
            }
        } else if (str_eq_lit(top.text, "object")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            SceneObject obj{};
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "mesh")) {
                    Str mname{};
                    if (!lexer_read_str(&lex, &mname)) return false;
                    obj.mesh = find_mesh_by_name(out_scene->meshes, out_scene->mesh_count, mname);
                } else if (str_eq_lit(k.text, "pos")) {
                    parse_vec3(&lex, &obj.pos);
                } else if (str_eq_lit(k.text, "rot")) {
                    parse_vec3(&lex, &obj.rot);
                } else if (str_eq_lit(k.text, "scale")) {
                    parse_vec3(&lex, &obj.scale);
                } else if (str_eq_lit(k.text, "color")) {
                    parse_rgb(&lex, &obj.tint);
                } else if (str_eq_lit(k.text, "spin_y")) {
                    lexer_read_f32(&lex, &obj.spin_y);
                }
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
            if (obj.mesh && out_scene->object_count < MAX_OBJECTS) {
                out_scene->objects[out_scene->object_count++] = obj;
            }
        } else {
            if (!lexer_skip_block(&lex)) return false;
        }
    }

    if (has_target) {
        Vec3 dir = vec3_normalize(vec3_sub(cam_target, out_scene->camera.pos));
        out_scene->camera.yaw = std::atan2(dir.z, dir.x);
        out_scene->camera.pitch = std::asin(clampf(dir.y, -0.99f, 0.99f));
    }

    return true;
}

bool scene_load_from_file(Arena* arena, const char* path, Scene* out_scene) {
    Str src = file_read_all(arena, path);
    if (!src.data) return false;
    return scene_load_from_str(arena, src, out_scene);
}