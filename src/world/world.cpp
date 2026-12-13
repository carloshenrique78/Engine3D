#include "world.h"
#include "../core/parser.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <algorithm>

static void copy_str_buf(char* dst, size_t dst_sz, Str s) {
    size_t n = s.len < dst_sz - 1 ? s.len : dst_sz - 1;
    if (n > 0 && s.data) std::memcpy(dst, s.data, n);
    dst[n] = '\0';
}

i32 world_find_zone(const World* world, Str name) {
    if (!world || !world->zones) return -1;
    for (u32 i = 0; i < world->zone_count; ++i) {
        if (str_eq_lit(name, world->zones[i].name)) return static_cast<i32>(i);
    }
    return -1;
}

static i32 get_or_create_zone(World* w, Str name, bool is_exterior) {
    i32 idx = world_find_zone(w, name);
    if (idx >= 0) return idx;
    if (w->zone_count >= WORLD_MAX_ZONES) return -1;
    idx = static_cast<i32>(w->zone_count++);
    WorldZone& z = w->zones[idx];
    z = WorldZone{};
    copy_str_buf(z.name, sizeof(z.name), name);
    z.is_exterior = is_exterior;
    z.env = w->zones[0].env;
    if (!is_exterior) {
        z.env.sky_dome = false;
        z.env.sky_color = { 22, 18, 24 };
        z.env.fog_color = { 28, 22, 26 };
        z.env.fog_start = 8.0f;
        z.env.fog_end = 36.0f;
        z.env.ambient = 0.36f;
    }
    return idx;
}

static bool parse_terrain_block(Lexer* lex, TerrainConfig* cfg) {
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "seed")) {
            i32 s = 1337;
            if (lexer_read_i32(lex, &s)) cfg->seed = static_cast<u32>(s);
        } else if (str_eq_lit(k.text, "chunk_quads")) {
            lexer_read_i32(lex, &cfg->chunk_quads);
        } else if (str_eq_lit(k.text, "quad_size")) {
            lexer_read_f32(lex, &cfg->quad_size);
        } else if (str_eq_lit(k.text, "stream_radius")) {
            lexer_read_i32(lex, &cfg->stream_radius);
        } else if (str_eq_lit(k.text, "height_scale")) {
            lexer_read_f32(lex, &cfg->height_scale);
        } else if (str_eq_lit(k.text, "water_level")) {
            lexer_read_f32(lex, &cfg->water_level);
        } else if (str_eq_lit(k.text, "has_water")) {
            i32 v = 1;
            if (lexer_read_i32(lex, &v)) cfg->has_water = (v != 0);
        } else if (str_eq_lit(k.text, "water_shallow")) {
            parse_rgb(lex, &cfg->water_shallow);
        } else if (str_eq_lit(k.text, "water_deep")) {
            parse_rgb(lex, &cfg->water_deep);
        } else if (str_eq_lit(k.text, "water_alpha")) {
            lexer_read_f32(lex, &cfg->water_alpha);
        }
    }
    return lexer_expect_kind(lex, TOK_RBRACE);
}

static bool parse_portal_block(Lexer* lex, Portal* out_p) {
    Token name_tok{};
    if (lexer_peek(lex).kind == TOK_STRING) {
        if (!lexer_read_str(lex, &name_tok.text)) return false;
    } else if (lexer_peek(lex).kind == TOK_IDENT) {
        if (!lexer_expect_kind(lex, TOK_IDENT, &name_tok)) return false;
    } else {
        return false;
    }
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;

    Portal p{};
    copy_str_buf(p.name, sizeof(p.name), name_tok.text);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "pos")) parse_vec3(lex, &p.pos);
        else if (str_eq_lit(k.text, "yaw")) lexer_read_f32(lex, &p.yaw);
        else if (str_eq_lit(k.text, "size")) {
            lexer_read_f32(lex, &p.half_w);
            lexer_read_f32(lex, &p.height);
        }
        else if (str_eq_lit(k.text, "frame_color")) parse_rgb(lex, &p.frame_color);
        else if (str_eq_lit(k.text, "target_zone")) {
            Str tz{};
            if (!lexer_read_str(lex, &tz)) return false;
            copy_str_buf(p.target_zone_name, sizeof(p.target_zone_name), tz);
        }
        else if (str_eq_lit(k.text, "target_pos")) parse_vec3(lex, &p.dst_pos);
        else if (str_eq_lit(k.text, "target_yaw")) lexer_read_f32(lex, &p.dst_yaw);
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out_p = p;
    return true;
}

static bool parse_zone_contents(World* w, Lexer* lex, i32 zone_idx) {
    WorldZone& z = w->zones[zone_idx];
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "environment")) {
            if (!parse_environment_block(lex, &z.env)) return false;
        } else if (str_eq_lit(k.text, "object")) {
            SceneObject obj{};
            if (!parse_object_block(lex, w->meshes, w->mesh_count, &obj)) return false;
            if (obj.mesh && z.object_count < ZONE_MAX_OBJECTS) {
                z.objects[z.object_count++] = obj;
            }
        } else if (str_eq_lit(k.text, "portal")) {
            Portal p{};
            if (!parse_portal_block(lex, &p)) return false;
            if (z.portal_count < ZONE_MAX_PORTALS) {
                z.portals[z.portal_count++] = p;
            }
        } else {
            if (lexer_peek(lex).kind == TOK_LBRACE) lexer_skip_block(lex);
        }
    }
    return lexer_expect_kind(lex, TOK_RBRACE);
}

bool world_load_from_str(Arena* arena, Str source, World* out_world) {
    if (!arena || !out_world || !source.data) return false;
    *out_world = World{};
    out_world->arena = arena;

    out_world->meshes = arena_push_array<Mesh>(arena, WORLD_MAX_MESHES);
    out_world->zones = arena_push_array<WorldZone>(arena, WORLD_MAX_ZONES);
    if (!out_world->meshes || !out_world->zones) return false;

    register_builtin_meshes(arena, out_world->meshes, &out_world->mesh_count, WORLD_MAX_MESHES);
    for (u32 i = 0; i < out_world->mesh_count; ++i) {
        out_world->mesh_is_builtin[i] = true;
    }

    // Zona 0 eh sempre o exterior
    get_or_create_zone(out_world, str_lit("exterior"), true);
    out_world->zones[0].env.sky_dome = true;

    TerrainConfig tcfg{};
    Vec3 cam_target{ 0.0f, 0.0f, 0.0f };
    bool has_target = false;
    Str start_zone_name{};

    struct RawEdit { i32 gx; i32 gz; f32 h; };
    Arena scratch = arena_create(128 * 1024);
    RawEdit* raw_edits = arena_push_array<RawEdit>(&scratch, TERRAIN_MAX_EDITS);
    u32 raw_edit_count = 0;

    Lexer lex = lexer_init(source);
    bool ok = true;
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) { ok = false; break; }

        if (str_eq_lit(top.text, "environment")) {
            if (!parse_environment_block(&lex, &out_world->zones[0].env)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "camera")) {
            if (!parse_camera_block(&lex, &out_world->camera, &cam_target, &has_target)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "active_zone")) {
            if (!lexer_read_str(&lex, &start_zone_name)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "terrain")) {
            if (!parse_terrain_block(&lex, &tcfg)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "terrain_edits")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                i32 gx = 0, gz = 0;
                f32 h = 0.0f;
                if (!lexer_read_i32(&lex, &gx) || !lexer_read_i32(&lex, &gz) || !lexer_read_f32(&lex, &h)) {
                    ok = false; break;
                }
                if (raw_edits && raw_edit_count < TERRAIN_MAX_EDITS) {
                    raw_edits[raw_edit_count++] = { gx, gz, h };
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "mesh")) {
            Mesh m{};
            if (!parse_mesh_block(arena, &lex, &m)) { ok = false; break; }
            if (out_world->mesh_count < WORLD_MAX_MESHES) {
                out_world->mesh_is_builtin[out_world->mesh_count] = false;
                out_world->meshes[out_world->mesh_count++] = m;
            }
        } else if (str_eq_lit(top.text, "object")) {
            SceneObject obj{};
            if (!parse_object_block(&lex, out_world->meshes, out_world->mesh_count, &obj)) { ok = false; break; }
            WorldZone& ext = out_world->zones[0];
            if (obj.mesh && ext.object_count < ZONE_MAX_OBJECTS) {
                ext.objects[ext.object_count++] = obj;
            }
        } else if (str_eq_lit(top.text, "portal")) {
            Portal p{};
            if (!parse_portal_block(&lex, &p)) { ok = false; break; }
            WorldZone& ext = out_world->zones[0];
            if (ext.portal_count < ZONE_MAX_PORTALS) {
                ext.portals[ext.portal_count++] = p;
            }
        } else if (str_eq_lit(top.text, "zone")) {
            Str zname{};
            if (!lexer_read_str(&lex, &zname)) { ok = false; break; }
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) { ok = false; break; }
            bool is_ext = str_eq_lit(zname, "exterior");
            i32 zidx = get_or_create_zone(out_world, zname, is_ext);
            if (zidx < 0 || !parse_zone_contents(out_world, &lex, zidx)) { ok = false; break; }
        } else {
            if (!lexer_skip_block(&lex)) { ok = false; break; }
        }
    }

    if (!ok) {
        arena_destroy(&scratch);
        return false;
    }

    if (!terrain_init(arena, &out_world->terrain, tcfg)) {
        arena_destroy(&scratch);
        return false;
    }
    for (u32 i = 0; i < raw_edit_count; ++i) {
        terrain_set_edit(&out_world->terrain, raw_edits[i].gx, raw_edits[i].gz, raw_edits[i].h);
    }
    arena_destroy(&scratch);

    if (has_target) {
        Vec3 dir = vec3_normalize(vec3_sub(cam_target, out_world->camera.pos));
        out_world->camera.yaw = std::atan2(dir.z, dir.x);
        out_world->camera.pitch = std::asin(clampf(dir.y, -0.99f, 0.99f));
    }

    // Resolve indices dos portais entre zonas
    for (u32 zi = 0; zi < out_world->zone_count; ++zi) {
        WorldZone& z = out_world->zones[zi];
        for (u32 pi = 0; pi < z.portal_count; ++pi) {
            Portal& p = z.portals[pi];
            p.dst_zone = world_find_zone(out_world, str_lit(p.target_zone_name));
        }
    }

    if (start_zone_name.len > 0) {
        i32 sz = world_find_zone(out_world, start_zone_name);
        if (sz >= 0) out_world->active_zone = sz;
    }

    terrain_update_streaming(&out_world->terrain, out_world->camera.pos, true);
    return true;
}

bool world_load_from_file(Arena* arena, const char* path, World* out_world) {
    Str src = file_read_all(arena, path);
    if (!src.data) return false;
    return world_load_from_str(arena, src, out_world);
}

struct TextWriter {
    char* buf = nullptr;
    size_t cap = 0;
    size_t len = 0;
};

static void tw_printf(TextWriter* tw, const char* fmt, ...) {
    if (!tw || !tw->buf || tw->len >= tw->cap) return;
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(tw->buf + tw->len, tw->cap - tw->len, fmt, args);
    va_end(args);
    if (n > 0) {
        size_t add = static_cast<size_t>(n);
        if (tw->len + add >= tw->cap) tw->len = tw->cap - 1;
        else tw->len += add;
    }
}

static void write_env_block(TextWriter* tw, const char* indent, const Environment& env) {
    tw_printf(tw, "%senvironment {\n", indent);
    tw_printf(tw, "%s    sky_dome %d\n", indent, env.sky_dome ? 1 : 0);
    tw_printf(tw, "%s    sky_color %u %u %u\n", indent, env.sky_color.r, env.sky_color.g, env.sky_color.b);
    tw_printf(tw, "%s    horizon_color %u %u %u\n", indent, env.horizon_color.r, env.horizon_color.g, env.horizon_color.b);
    tw_printf(tw, "%s    fog_color %u %u %u\n", indent, env.fog_color.r, env.fog_color.g, env.fog_color.b);
    tw_printf(tw, "%s    fog_start %.2f\n", indent, env.fog_start);
    tw_printf(tw, "%s    fog_end %.2f\n", indent, env.fog_end);
    tw_printf(tw, "%s    sun_dir %.4f %.4f %.4f\n", indent, env.sun_dir.x, env.sun_dir.y, env.sun_dir.z);
    tw_printf(tw, "%s    sun_color %u %u %u\n", indent, env.sun_color.r, env.sun_color.g, env.sun_color.b);
    tw_printf(tw, "%s    ambient %.3f\n", indent, env.ambient);
    tw_printf(tw, "%s}\n\n", indent);
}

bool world_save_to_file(const World* world, const char* path) {
    if (!world || !path) return false;

    Arena scratch = arena_create(512 * 1024);
    char* buf = static_cast<char*>(arena_alloc(&scratch, 500 * 1024, 1));
    if (!buf) {
        arena_destroy(&scratch);
        return false;
    }

    TextWriter tw{ buf, 500 * 1024, 0 };
    tw_printf(&tw, "# Mundo Engine3D - Fase 3 (formato textual compacto)\n\n");

    tw_printf(&tw, "camera {\n");
    tw_printf(&tw, "    pos %.3f %.3f %.3f\n", world->camera.pos.x, world->camera.pos.y, world->camera.pos.z);
    tw_printf(&tw, "    yaw %.5f\n", world->camera.yaw);
    tw_printf(&tw, "    pitch %.5f\n", world->camera.pitch);
    tw_printf(&tw, "    fov %.2f\n", world->camera.fov_deg);
    tw_printf(&tw, "    near %.2f\n", world->camera.z_near);
    tw_printf(&tw, "    far %.2f\n", world->camera.z_far);
    tw_printf(&tw, "}\n\n");

    if (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count)) {
        tw_printf(&tw, "active_zone \"%s\"\n\n", world->zones[world->active_zone].name);
    }

    const TerrainConfig& tc = world->terrain.cfg;
    tw_printf(&tw, "terrain {\n");
    tw_printf(&tw, "    seed %u\n", tc.seed);
    tw_printf(&tw, "    chunk_quads %d\n", tc.chunk_quads);
    tw_printf(&tw, "    quad_size %.2f\n", tc.quad_size);
    tw_printf(&tw, "    stream_radius %d\n", tc.stream_radius);
    tw_printf(&tw, "    height_scale %.2f\n", tc.height_scale);
    tw_printf(&tw, "    water_level %.2f\n", tc.water_level);
    tw_printf(&tw, "    has_water %d\n", tc.has_water ? 1 : 0);
    tw_printf(&tw, "    water_shallow %u %u %u\n", tc.water_shallow.r, tc.water_shallow.g, tc.water_shallow.b);
    tw_printf(&tw, "    water_deep %u %u %u\n", tc.water_deep.r, tc.water_deep.g, tc.water_deep.b);
    tw_printf(&tw, "    water_alpha %.2f\n", tc.water_alpha);
    tw_printf(&tw, "}\n\n");

    if (world->terrain.edit_count > 0) {
        tw_printf(&tw, "terrain_edits [\n");
        for (u32 i = 0; i < world->terrain.edit_count; ++i) {
            const TerrainEdit& e = world->terrain.edits[i];
            tw_printf(&tw, "    %d %d %.3f\n", e.gx, e.gz, e.height);
        }
        tw_printf(&tw, "]\n\n");
    }

    // Salva apenas malhas customizadas (primitivas embutidas nao gastam tokens)
    for (u32 i = 0; i < world->mesh_count; ++i) {
        if (world->mesh_is_builtin[i]) continue;
        const Mesh& m = world->meshes[i];
        tw_printf(&tw, "mesh %s {\n", m.name);
        tw_printf(&tw, "    vertices [\n");
        for (u32 vi = 0; vi < m.vertex_count; ++vi) {
            tw_printf(&tw, "        %.3f %.3f %.3f\n", m.vertices[vi].x, m.vertices[vi].y, m.vertices[vi].z);
        }
        tw_printf(&tw, "    ]\n");
        tw_printf(&tw, "    faces [\n");
        for (u32 fi = 0; fi < m.face_count; ++fi) {
            const TriFace& f = m.faces[fi];
            tw_printf(&tw, "        %u %u %u  %u %u %u\n", f.i0, f.i1, f.i2, f.color.r, f.color.g, f.color.b);
        }
        tw_printf(&tw, "    ]\n");
        tw_printf(&tw, "}\n\n");
    }

    for (u32 zi = 0; zi < world->zone_count; ++zi) {
        const WorldZone& z = world->zones[zi];
        tw_printf(&tw, "zone \"%s\" {\n", z.name);
        write_env_block(&tw, "    ", z.env);

        for (u32 oi = 0; oi < z.object_count; ++oi) {
            const SceneObject& o = z.objects[oi];
            if (!o.mesh) continue;
            tw_printf(&tw, "    object {\n");
            tw_printf(&tw, "        mesh \"%s\"\n", o.mesh->name);
            tw_printf(&tw, "        pos %.3f %.3f %.3f\n", o.pos.x, o.pos.y, o.pos.z);
            tw_printf(&tw, "        rot %.3f %.3f %.3f\n", o.rot.x, o.rot.y, o.rot.z);
            tw_printf(&tw, "        scale %.3f %.3f %.3f\n", o.scale.x, o.scale.y, o.scale.z);
            tw_printf(&tw, "        color %u %u %u\n", o.tint.r, o.tint.g, o.tint.b);
            if (std::fabs(o.spin_y) > 1e-5f) tw_printf(&tw, "        spin_y %.3f\n", o.spin_y);
            tw_printf(&tw, "    }\n");
        }

        for (u32 pi = 0; pi < z.portal_count; ++pi) {
            const Portal& p = z.portals[pi];
            tw_printf(&tw, "    portal \"%s\" {\n", p.name);
            tw_printf(&tw, "        pos %.3f %.3f %.3f\n", p.pos.x, p.pos.y, p.pos.z);
            tw_printf(&tw, "        yaw %.4f\n", p.yaw);
            tw_printf(&tw, "        size %.2f %.2f\n", p.half_w, p.height);
            tw_printf(&tw, "        frame_color %u %u %u\n", p.frame_color.r, p.frame_color.g, p.frame_color.b);
            tw_printf(&tw, "        target_zone \"%s\"\n", p.target_zone_name);
            tw_printf(&tw, "        target_pos %.3f %.3f %.3f\n", p.dst_pos.x, p.dst_pos.y, p.dst_pos.z);
            tw_printf(&tw, "        target_yaw %.4f\n", p.dst_yaw);
            tw_printf(&tw, "    }\n");
        }
        tw_printf(&tw, "}\n\n");
    }

    bool ok = file_write_all(path, tw.buf, tw.len);
    arena_destroy(&scratch);
    return ok;
}

static void portal_basis(f32 yaw, Vec3* out_front, Vec3* out_right) {
    Vec3 f = { std::cos(yaw), 0.0f, std::sin(yaw) };
    Vec3 r = { -f.z, 0.0f, f.x }; // cross(f, up)
    if (out_front) *out_front = f;
    if (out_right) *out_right = r;
}

void portal_get_quad_corners(const Portal& p, Vec3 out_corners[4]) {
    Vec3 front{}, right{};
    portal_basis(p.yaw, &front, &right);
    Vec3 screen_right = vec3_mul(right, -1.0f); // Olhando para -front, direita eh -right
    Vec3 up{ 0.0f, 1.0f, 0.0f };
    Vec3 center = { p.pos.x, p.pos.y + p.height * 0.5f, p.pos.z };

    out_corners[0] = vec3_sub(vec3_sub(center, vec3_mul(screen_right, p.half_w)), vec3_mul(up, p.height * 0.5f));
    out_corners[1] = vec3_sub(vec3_add(center, vec3_mul(screen_right, p.half_w)), vec3_mul(up, p.height * 0.5f));
    out_corners[2] = vec3_add(vec3_add(center, vec3_mul(screen_right, p.half_w)), vec3_mul(up, p.height * 0.5f));
    out_corners[3] = vec3_add(vec3_sub(center, vec3_mul(screen_right, p.half_w)), vec3_mul(up, p.height * 0.5f));
}

Camera portal_transform_camera(const Portal& p, const Camera& cam) {
    Vec3 a_front{}, a_right{};
    portal_basis(p.yaw, &a_front, &a_right);

    Vec3 rel = vec3_sub(cam.pos, p.pos);
    f32 local_x = vec3_dot(rel, a_right);
    f32 local_y = rel.y;
    f32 local_z = vec3_dot(rel, a_front);

    Vec3 b_forward{}, b_right{};
    portal_basis(p.dst_yaw, &b_forward, &b_right);

    Camera out = cam;
    out.pos = vec3_add(
        vec3_add(p.dst_pos, vec3_mul(b_right, -local_x)),
        vec3_add(Vec3{ 0.0f, local_y, 0.0f }, vec3_mul(b_forward, -local_z))
    );
    f32 delta_yaw = p.dst_yaw - (p.yaw + PI32);
    out.yaw = cam.yaw + delta_yaw;
    out.pitch = cam.pitch;
    return out;
}

void world_update(World* world, Vec3 prev_cam_pos, f32 dt) {
    if (!world || !world->zones) return;
    world->time_sec += dt;

    // Anima objetos em todas as zonas (ex: cristais girando)
    for (u32 zi = 0; zi < world->zone_count; ++zi) {
        WorldZone& z = world->zones[zi];
        z.env.time_sec = world->time_sec;
        for (u32 oi = 0; oi < z.object_count; ++oi) {
            z.objects[oi].rot.y += z.objects[oi].spin_y * dt;
        }
    }

    // Verifica travessia de portal a partir da zona ativa
    if (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count)) {
        const WorldZone& az = world->zones[world->active_zone];
        for (u32 pi = 0; pi < az.portal_count; ++pi) {
            const Portal& p = az.portals[pi];
            if (p.dst_zone < 0 || p.dst_zone >= static_cast<i32>(world->zone_count)) continue;

            Vec3 front{}, right{};
            portal_basis(p.yaw, &front, &right);
            f32 prev_z = vec3_dot(vec3_sub(prev_cam_pos, p.pos), front);
            f32 curr_z = vec3_dot(vec3_sub(world->camera.pos, p.pos), front);

            if (prev_z > 0.0f && curr_z <= 0.0f) {
                Vec3 rel = vec3_sub(world->camera.pos, p.pos);
                f32 lx = vec3_dot(rel, right);
                f32 ly = rel.y;
                if (std::fabs(lx) <= p.half_w + 0.25f && ly >= -0.4f && ly <= p.height + 0.4f) {
                    world->camera = portal_transform_camera(p, world->camera);
                    world->active_zone = p.dst_zone;
                    if (world->zones[world->active_zone].is_exterior) {
                        terrain_update_streaming(&world->terrain, world->camera.pos, true);
                    }
                    break;
                }
            }
        }
    }

    if (world->active_zone >= 0 && world->zones[world->active_zone].is_exterior) {
        terrain_update_streaming(&world->terrain, world->camera.pos, false);
        terrain_update_water_waves(&world->terrain, world->time_sec);
    }
}

static void submit_portal_frame(Renderer3D* r, const Mesh* box_mesh, const Portal& p, PixelTag tag) {
    if (!box_mesh) return;
    Vec3 front{}, right{};
    portal_basis(p.yaw, &front, &right);
    f32 pillar_w = 0.28f;
    f32 pillar_d = 0.42f;
    f32 rot_y = std::atan2(front.x, front.z); // Box local +Z alinhado com front
    // Nota: em mat4_rotate_y, rot_y gira +Z para (sin(ry), 0, cos(ry))
    // Mas frente do portal eh (cos(yaw), 0, sin(yaw)) -> sin(ry)=cos(yaw), cos(ry)=sin(yaw) -> ry = PI/2 - yaw
    rot_y = (PI32 * 0.5f) - p.yaw;

    Vec3 left_pos  = vec3_add(p.pos, vec3_mul(right, -(p.half_w + pillar_w * 0.5f)));
    left_pos.y += p.height * 0.5f;
    Vec3 right_pos = vec3_add(p.pos, vec3_mul(right, +(p.half_w + pillar_w * 0.5f)));
    right_pos.y += p.height * 0.5f;
    Vec3 top_pos   = p.pos;
    top_pos.y += p.height + pillar_w * 0.5f;

    Mat4 m_left  = mat4_trs(left_pos,  { 0.0f, rot_y, 0.0f }, { pillar_w, p.height, pillar_d });
    Mat4 m_right = mat4_trs(right_pos, { 0.0f, rot_y, 0.0f }, { pillar_w, p.height, pillar_d });
    Mat4 m_top   = mat4_trs(top_pos,   { 0.0f, rot_y, 0.0f }, { p.half_w * 2.0f + pillar_w * 2.0f, pillar_w, pillar_d });

    renderer_submit_mesh(r, box_mesh, m_left,  p.frame_color, 1.0f, tag);
    renderer_submit_mesh(r, box_mesh, m_right, p.frame_color, 1.0f, tag);
    renderer_submit_mesh(r, box_mesh, m_top,   p.frame_color, 1.0f, tag);
}

static void submit_zone_geometry(
    const World* world,
    Renderer3D* r,
    const WorldZone& z,
    const Camera& cam,
    i32 fb_w, i32 fb_h,
    u32* out_chunks_vis,
    u32* out_chunks_culled
) {
    PixelTag obj_tag = z.is_exterior ? TAG_OBJECT : TAG_INTERIOR;
    const Mesh* box_mesh = find_mesh_by_name(world->meshes, world->mesh_count, str_lit("box"));

    if (z.is_exterior) {
        Mat4 vp = renderer_view_proj(cam, fb_w, fb_h);
        const Mesh* pine_mesh = find_mesh_by_name(world->meshes, world->mesh_count, str_lit("pine_tree"));
        const Mesh* rock_mesh = find_mesh_by_name(world->meshes, world->mesh_count, str_lit("rock"));

        for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
            const TerrainChunk& ch = world->terrain.chunks[i];
            if (!ch.active) continue;
            AABB box{};
            terrain_chunk_aabb(&world->terrain, ch, &box);
            if (!renderer_aabb_in_frustum(vp, box.min, box.max)) {
                if (out_chunks_culled) (*out_chunks_culled)++;
                continue;
            }
            if (out_chunks_vis) (*out_chunks_vis)++;

            renderer_submit_mesh(r, &ch.terrain_mesh, mat4_identity(), { 255, 255, 255 }, 1.0f, TAG_TERRAIN_MID, true);
            if (world->terrain.cfg.has_water && ch.has_water_tris) {
                renderer_submit_mesh(r, &ch.water_mesh, mat4_identity(), { 255, 255, 255 }, world->terrain.cfg.water_alpha, TAG_WATER, false, true);
            }

            // Props procedurais deterministas do chunk
            for (u32 pi = 0; pi < ch.prop_count; ++pi) {
                const ChunkProp& cp = ch.props[pi];
                const Mesh* pm = (cp.kind == 0 && pine_mesh) ? pine_mesh : rock_mesh;
                if (!pm) continue;
                Mat4 m = mat4_trs(cp.pos, { 0.0f, cp.rot_y, 0.0f }, { cp.scale, cp.scale, cp.scale });
                renderer_submit_mesh(r, pm, m, { 255, 255, 255 }, 1.0f, TAG_OBJECT);
            }
        }
    }

    for (u32 oi = 0; oi < z.object_count; ++oi) {
        const SceneObject& obj = z.objects[oi];
        if (!obj.mesh) continue;
        Mat4 model = mat4_trs(obj.pos, obj.rot, obj.scale);
        renderer_submit_mesh(r, obj.mesh, model, obj.tint, 1.0f, obj_tag);
    }

    for (u32 pi = 0; pi < z.portal_count; ++pi) {
        submit_portal_frame(r, box_mesh, z.portals[pi], TAG_PORTAL);
    }
}

WorldRenderStats world_render(World* world, Renderer3D* r, Framebuffer* fb, bool enable_fog, bool use_multithread) {
    WorldRenderStats out{};
    if (!world || !r || !fb || world->active_zone < 0 || world->active_zone >= static_cast<i32>(world->zone_count)) {
        return out;
    }

    const WorldZone& active = world->zones[world->active_zone];

    // 1. Passe base: renderiza a zona onde a camera esta
    RenderPassConfig base_cfg{};
    base_cfg.env = active.env;
    base_cfg.camera = world->camera;
    base_cfg.enable_fog = enable_fog;
    base_cfg.clear_frame = true;
    base_cfg.required_stencil = 0;

    renderer_begin_pass(r, fb, base_cfg);
    submit_zone_geometry(world, r, active, world->camera, fb->width, fb->height, &out.chunks_visible, &out.chunks_culled);
    out.render = renderer_end_pass(r, use_multithread);

    if (active.is_exterior) {
        world->terrain.stats.chunks_visible = out.chunks_visible;
        world->terrain.stats.chunks_culled = out.chunks_culled;
    }

    // 2. Passes de Portais: estampa cada abertura visivel e renderiza o interior/exterior atraves dela
    for (u32 pi = 0; pi < active.portal_count; ++pi) {
        const Portal& p = active.portals[pi];
        if (p.dst_zone < 0 || p.dst_zone >= static_cast<i32>(world->zone_count)) continue;

        Vec3 front{};
        portal_basis(p.yaw, &front, nullptr);
        // So renderiza o portal se a camera estiver no lado frontal da abertura
        if (vec3_dot(vec3_sub(world->camera.pos, p.pos), front) <= 0.05f) continue;

        const WorldZone& target = world->zones[p.dst_zone];
        Camera vcam = portal_transform_camera(p, world->camera);

        // Garante que chunks do exterior estejam carregados caso o portal olhe para fora
        if (target.is_exterior) {
            terrain_update_streaming(&world->terrain, vcam.pos, true);
        }

        Vec3 corners[4]{};
        portal_get_quad_corners(p, corners);
        u8 stencil_id = static_cast<u8>(pi + 1);
        PortalRect prect = renderer_stamp_portal(r, fb, world->camera, corners, stencil_id, target.env, vcam);
        if (!prect.visible) continue;

        out.portals_visible++;

        RenderPassConfig pcfg{};
        pcfg.env = target.env;
        pcfg.camera = vcam;
        pcfg.enable_fog = enable_fog;
        pcfg.clear_frame = false;
        pcfg.required_stencil = stencil_id;
        pcfg.clip_x0 = prect.x0;
        pcfg.clip_y0 = prect.y0;
        pcfg.clip_x1 = prect.x1;
        pcfg.clip_y1 = prect.y1;

        renderer_begin_pass(r, fb, pcfg);
        submit_zone_geometry(world, r, target, vcam, fb->width, fb->height, nullptr, nullptr);
        RenderStats pstats = renderer_end_pass(r, use_multithread);
        out.render.triangles_submitted += pstats.triangles_submitted;
        out.render.triangles_drawn += pstats.triangles_drawn;
    }

    return out;
}