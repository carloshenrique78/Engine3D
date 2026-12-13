#include "mesh.h"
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
    if (!m.vertices) return m;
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
    if (!m.faces) { m.face_count = 0; return m; }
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
    if (!m.vertices) { m.vertex_count = 0; return m; }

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
    if (!m.faces) { m.face_count = 0; return m; }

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

Mesh mesh_create_rock(Arena* arena, const char* name) {
    Mesh m{};
    copy_str_to_buf(m.name, sizeof(m.name), str_lit(name));

    m.vertex_count = 7;
    m.vertices = arena_push_array<Vec3>(arena, 7);
    if (!m.vertices) { m.vertex_count = 0; return m; }
    m.vertices[0] = {  0.0f,  0.95f,  0.05f }; // Pico
    m.vertices[1] = { -0.7f,  0.0f,   0.55f };
    m.vertices[2] = {  0.65f, 0.0f,   0.60f };
    m.vertices[3] = {  0.80f, 0.15f, -0.35f };
    m.vertices[4] = { -0.10f, 0.25f, -0.80f };
    m.vertices[5] = { -0.75f, 0.10f, -0.30f };
    m.vertices[6] = {  0.0f, -0.15f,  0.0f  }; // Base

    m.face_count = 10;
    m.faces = arena_push_array<TriFace>(arena, 10);
    if (!m.faces) { m.face_count = 0; return m; }
    TriFace tris[10] = {
        { 0, 1, 2, { 158, 155, 148 } },
        { 0, 2, 3, { 142, 138, 132 } },
        { 0, 3, 4, { 126, 124, 120 } },
        { 0, 4, 5, { 134, 132, 126 } },
        { 0, 5, 1, { 150, 146, 140 } },
        { 6, 2, 1, { 100,  98,  95 } },
        { 6, 3, 2, { 100,  98,  95 } },
        { 6, 4, 3, { 100,  98,  95 } },
        { 6, 5, 4, { 100,  98,  95 } },
        { 6, 1, 5, { 100,  98,  95 } }
    };
    std::memcpy(m.faces, tris, sizeof(tris));
    return m;
}

void register_builtin_meshes(Arena* arena, Mesh* meshes, u32* mesh_count, u32 max_meshes) {
    if (!meshes || !mesh_count) return;
    if (*mesh_count < max_meshes) meshes[(*mesh_count)++] = mesh_create_box(arena, "box");
    if (*mesh_count < max_meshes) meshes[(*mesh_count)++] = mesh_create_ground_grid(arena, "ground", 16);
    if (*mesh_count < max_meshes) meshes[(*mesh_count)++] = mesh_create_rock(arena, "rock");
}

bool parse_rgb(Lexer* lex, ColorRGB* out) {
    i32 r = 255, g = 255, b = 255;
    if (!lexer_read_i32(lex, &r)) return false;
    if (!lexer_read_i32(lex, &g)) return false;
    if (!lexer_read_i32(lex, &b)) return false;
    out->r = static_cast<u8>(r < 0 ? 0 : (r > 255 ? 255 : r));
    out->g = static_cast<u8>(g < 0 ? 0 : (g > 255 ? 255 : g));
    out->b = static_cast<u8>(b < 0 ? 0 : (b > 255 ? 255 : b));
    return true;
}

bool parse_vec3(Lexer* lex, Vec3* out) {
    return lexer_read_f32(lex, &out->x) &&
           lexer_read_f32(lex, &out->y) &&
           lexer_read_f32(lex, &out->z);
}

const Mesh* find_mesh_by_name(const Mesh* meshes, u32 count, Str name) {
    for (u32 i = 0; i < count; ++i) {
        if (str_eq_lit(name, meshes[i].name)) return &meshes[i];
    }
    return nullptr;
}

bool parse_environment_block(Lexer* lex, Environment* out_env) {
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "sky_color")) parse_rgb(lex, &out_env->sky_color);
        else if (str_eq_lit(k.text, "horizon_color")) parse_rgb(lex, &out_env->horizon_color);
        else if (str_eq_lit(k.text, "fog_color")) parse_rgb(lex, &out_env->fog_color);
        else if (str_eq_lit(k.text, "fog_start")) lexer_read_f32(lex, &out_env->fog_start);
        else if (str_eq_lit(k.text, "fog_end")) lexer_read_f32(lex, &out_env->fog_end);
        else if (str_eq_lit(k.text, "sun_dir")) parse_vec3(lex, &out_env->sun_dir);
        else if (str_eq_lit(k.text, "sun_color")) parse_rgb(lex, &out_env->sun_color);
        else if (str_eq_lit(k.text, "ambient")) lexer_read_f32(lex, &out_env->ambient);
        else if (str_eq_lit(k.text, "sky_dome")) {
            i32 v = 0;
            if (lexer_read_i32(lex, &v)) out_env->sky_dome = (v != 0);
        } else {
            if (lexer_peek(lex).kind == TOK_LBRACE) lexer_skip_block(lex);
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    out_env->sun_dir = vec3_normalize(out_env->sun_dir);
    return true;
}

bool parse_camera_block(Lexer* lex, Camera* out_cam, Vec3* out_target, bool* out_has_target) {
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "pos")) parse_vec3(lex, &out_cam->pos);
        else if (str_eq_lit(k.text, "target")) {
            if (out_target && parse_vec3(lex, out_target) && out_has_target) *out_has_target = true;
        }
        else if (str_eq_lit(k.text, "yaw")) lexer_read_f32(lex, &out_cam->yaw);
        else if (str_eq_lit(k.text, "pitch")) lexer_read_f32(lex, &out_cam->pitch);
        else if (str_eq_lit(k.text, "fov")) lexer_read_f32(lex, &out_cam->fov_deg);
        else if (str_eq_lit(k.text, "near")) lexer_read_f32(lex, &out_cam->z_near);
        else if (str_eq_lit(k.text, "far")) lexer_read_f32(lex, &out_cam->z_far);
    }
    return lexer_expect_kind(lex, TOK_RBRACE);
}

bool parse_mesh_block(Arena* arena, Lexer* lex, Mesh* out_mesh) {
    Token name_tok{};
    if (!lexer_expect_kind(lex, TOK_IDENT, &name_tok)) return false;
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;

    Mesh m{};
    copy_str_to_buf(m.name, sizeof(m.name), name_tok.text);

    // Scratch temporario para nao desperdicarmos memoria na arena permanente
    Arena scratch = arena_create(256 * 1024);
    Vec3* temp_verts = arena_push_array<Vec3>(&scratch, 2048);
    TriFace* temp_faces = arena_push_array<TriFace>(&scratch, 4096);
    if (!temp_verts || !temp_faces) {
        arena_destroy(&scratch);
        return false;
    }

    bool ok = true;
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "vertices")) {
            if (!lexer_expect_kind(lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(lex).kind != TOK_RBRACKET && lexer_peek(lex).kind != TOK_EOF) {
                Vec3 v{};
                if (!parse_vec3(lex, &v)) { ok = false; break; }
                if (m.vertex_count < 2048) temp_verts[m.vertex_count++] = v;
            }
            if (!ok || !lexer_expect_kind(lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (str_eq_lit(k.text, "faces")) {
            if (!lexer_expect_kind(lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(lex).kind != TOK_RBRACKET && lexer_peek(lex).kind != TOK_EOF) {
                i32 i0 = 0, i1 = 0, i2 = 0;
                ColorRGB c{};
                if (!lexer_read_i32(lex, &i0) || !lexer_read_i32(lex, &i1) || !lexer_read_i32(lex, &i2)) { ok = false; break; }
                if (!parse_rgb(lex, &c)) { ok = false; break; }
                if (m.face_count < 4096) {
                    temp_faces[m.face_count++] = {
                        static_cast<u32>(i0),
                        static_cast<u32>(i1),
                        static_cast<u32>(i2),
                        c
                    };
                }
            }
            if (!ok || !lexer_expect_kind(lex, TOK_RBRACKET)) { ok = false; break; }
        }
    }

    if (!ok || !lexer_expect_kind(lex, TOK_RBRACE)) {
        arena_destroy(&scratch);
        return false;
    }

    if (m.vertex_count > 0) {
        m.vertices = arena_push_array<Vec3>(arena, m.vertex_count);
        if (!m.vertices) { arena_destroy(&scratch); return false; }
        std::memcpy(m.vertices, temp_verts, sizeof(Vec3) * m.vertex_count);
    }
    if (m.face_count > 0) {
        m.faces = arena_push_array<TriFace>(arena, m.face_count);
        if (!m.faces) { arena_destroy(&scratch); return false; }
        std::memcpy(m.faces, temp_faces, sizeof(TriFace) * m.face_count);
    }

    arena_destroy(&scratch);
    *out_mesh = m;
    return true;
}

bool parse_object_block(Lexer* lex, const Mesh* meshes, u32 mesh_count, SceneObject* out_obj) {
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
    SceneObject obj{};
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "mesh")) {
            Str mname{};
            if (!lexer_read_str(lex, &mname)) return false;
            obj.mesh = find_mesh_by_name(meshes, mesh_count, mname);
        } else if (str_eq_lit(k.text, "pos")) {
            parse_vec3(lex, &obj.pos);
        } else if (str_eq_lit(k.text, "rot")) {
            parse_vec3(lex, &obj.rot);
        } else if (str_eq_lit(k.text, "scale")) {
            parse_vec3(lex, &obj.scale);
        } else if (str_eq_lit(k.text, "color")) {
            parse_rgb(lex, &obj.tint);
        } else if (str_eq_lit(k.text, "spin_y")) {
            lexer_read_f32(lex, &obj.spin_y);
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out_obj = obj;
    return true;
}

bool scene_load_from_str(Arena* arena, Str source, Scene* out_scene) {
    if (!out_scene || !source.data) return false;
    *out_scene = Scene{};

    constexpr u32 MAX_MESHES = 64;
    constexpr u32 MAX_OBJECTS = 512;

    out_scene->meshes = arena_push_array<Mesh>(arena, MAX_MESHES);
    out_scene->objects = arena_push_array<SceneObject>(arena, MAX_OBJECTS);
    if (!out_scene->meshes || !out_scene->objects) return false;

    register_builtin_meshes(arena, out_scene->meshes, &out_scene->mesh_count, MAX_MESHES);

    Vec3 cam_target{ 0.0f, 0.0f, 0.0f };
    bool has_target = false;

    Lexer lex = lexer_init(source);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) return false;

        if (str_eq_lit(top.text, "environment")) {
            if (!parse_environment_block(&lex, &out_scene->env)) return false;
        } else if (str_eq_lit(top.text, "camera")) {
            if (!parse_camera_block(&lex, &out_scene->camera, &cam_target, &has_target)) return false;
        } else if (str_eq_lit(top.text, "mesh")) {
            Mesh m{};
            if (!parse_mesh_block(arena, &lex, &m)) return false;
            if (out_scene->mesh_count < MAX_MESHES) {
                out_scene->meshes[out_scene->mesh_count++] = m;
            }
        } else if (str_eq_lit(top.text, "object")) {
            SceneObject obj{};
            if (!parse_object_block(&lex, out_scene->meshes, out_scene->mesh_count, &obj)) return false;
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