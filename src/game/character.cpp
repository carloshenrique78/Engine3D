#include "character.h"
#include "../core/parser.h"
#include <cstring>
#include <cmath>
#include <algorithm>

static void copy_cstr(char* dst, size_t dst_sz, Str s) {
    size_t n = s.len < dst_sz - 1 ? s.len : dst_sz - 1;
    if (n > 0 && s.data) std::memcpy(dst, s.data, n);
    dst[n] = '\0';
}

static i32 find_part_index(const Character* ch, Str name) {
    for (u32 i = 0; i < ch->part_count; ++i) {
        if (str_eq_lit(name, ch->parts[i].name)) return static_cast<i32>(i);
    }
    return -1;
}

static AABB compute_object_world_aabb(const SceneObject& obj) {
    if (!obj.mesh) return AABB{ obj.pos, obj.pos };
    Mat4 m = mat4_trs(obj.pos, obj.rot, obj.scale);
    Vec3 bmin = obj.mesh->bounds_min;
    Vec3 bmax = obj.mesh->bounds_max;

    Vec3 corners[8] = {
        { bmin.x, bmin.y, bmin.z }, { bmax.x, bmin.y, bmin.z },
        { bmin.x, bmax.y, bmin.z }, { bmax.x, bmax.y, bmin.z },
        { bmin.x, bmin.y, bmax.z }, { bmax.x, bmin.y, bmax.z },
        { bmin.x, bmax.y, bmax.z }, { bmax.x, bmax.y, bmax.z }
    };

    Vec3 wmin = mat4_transform_point(m, corners[0]);
    Vec3 wmax = wmin;
    for (i32 i = 1; i < 8; ++i) {
        Vec3 p = mat4_transform_point(m, corners[i]);
        wmin = vec3_min(wmin, p);
        wmax = vec3_max(wmax, p);
    }
    return AABB{ wmin, wmax };
}

static bool ray_intersect_aabb(Vec3 orig, Vec3 dir, Vec3 bmin, Vec3 bmax, f32 max_t, f32* out_t) {
    f32 tmin = 0.0f;
    f32 tmax = max_t;

    const f32 o[3] = { orig.x, orig.y, orig.z };
    const f32 d[3] = { dir.x, dir.y, dir.z };
    const f32 mn[3] = { bmin.x, bmin.y, bmin.z };
    const f32 mx[3] = { bmax.x, bmax.y, bmax.z };

    for (i32 axis = 0; axis < 3; ++axis) {
        if (std::fabs(d[axis]) < 1e-6f) {
            if (o[axis] < mn[axis] || o[axis] > mx[axis]) return false;
        } else {
            f32 inv_d = 1.0f / d[axis];
            f32 t1 = (mn[axis] - o[axis]) * inv_d;
            f32 t2 = (mx[axis] - o[axis]) * inv_d;
            if (t1 > t2) std::swap(t1, t2);
            if (t1 > tmin) tmin = t1;
            if (t2 < tmax) tmax = t2;
            if (tmin > tmax) return false;
        }
    }

    if (out_t) *out_t = tmin;
    return true;
}

bool character_load_from_str(Arena* arena, Str source, Character* out_char, SpringArmCamera* out_cam) {
    if (!arena || !out_char || !source.data) return false;
    *out_char = Character{};
    if (out_cam) *out_cam = SpringArmCamera{};

    out_char->meshes = arena_push_array<Mesh>(arena, CHAR_MAX_MESHES);
    if (!out_char->meshes) return false;

    register_builtin_meshes(arena, out_char->meshes, &out_char->mesh_count, CHAR_MAX_MESHES);

    struct RawPart {
        CharacterPart part{};
        char parent_name[32]{};
    };
    RawPart raw_parts[CHAR_MAX_PARTS]{};
    u32 raw_count = 0;

    Lexer lex = lexer_init(source);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) return false;

        if (str_eq_lit(top.text, "physics")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "radius")) lexer_read_f32(&lex, &out_char->phys.radius);
                else if (str_eq_lit(k.text, "height")) lexer_read_f32(&lex, &out_char->phys.height);
                else if (str_eq_lit(k.text, "walk_speed")) lexer_read_f32(&lex, &out_char->phys.walk_speed);
                else if (str_eq_lit(k.text, "run_speed")) lexer_read_f32(&lex, &out_char->phys.run_speed);
                else if (str_eq_lit(k.text, "jump_speed")) lexer_read_f32(&lex, &out_char->phys.jump_speed);
                else if (str_eq_lit(k.text, "gravity")) lexer_read_f32(&lex, &out_char->phys.gravity);
                else if (str_eq_lit(k.text, "step_height")) lexer_read_f32(&lex, &out_char->phys.step_height);
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
        } else if (str_eq_lit(top.text, "spring_arm")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            SpringArmCamera cam{};
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "shoulder_right")) lexer_read_f32(&lex, &cam.shoulder_right);
                else if (str_eq_lit(k.text, "shoulder_up")) lexer_read_f32(&lex, &cam.shoulder_up);
                else if (str_eq_lit(k.text, "ideal_dist")) {
                    lexer_read_f32(&lex, &cam.ideal_dist);
                    cam.current_dist = cam.ideal_dist;
                }
                else if (str_eq_lit(k.text, "min_dist")) lexer_read_f32(&lex, &cam.min_dist);
                else if (str_eq_lit(k.text, "max_dist")) lexer_read_f32(&lex, &cam.max_dist);
                else if (str_eq_lit(k.text, "collision_radius")) lexer_read_f32(&lex, &cam.collision_radius);
                else if (str_eq_lit(k.text, "pitch_min")) lexer_read_f32(&lex, &cam.pitch_min);
                else if (str_eq_lit(k.text, "pitch_max")) lexer_read_f32(&lex, &cam.pitch_max);
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
            if (out_cam) *out_cam = cam;
        } else if (str_eq_lit(top.text, "mesh")) {
            Mesh m{};
            if (!parse_mesh_block(arena, &lex, &m)) return false;
            if (out_char->mesh_count < CHAR_MAX_MESHES) {
                out_char->meshes[out_char->mesh_count++] = m;
            }
        } else if (str_eq_lit(top.text, "part")) {
            Token pname{};
            if (!lexer_expect_kind(&lex, TOK_IDENT, &pname)) return false;
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;

            RawPart rp{};
            copy_cstr(rp.part.name, sizeof(rp.part.name), pname.text);
            std::strcpy(rp.parent_name, "root");

            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "parent")) {
                    Str pstr{};
                    if (!lexer_read_str(&lex, &pstr)) return false;
                    copy_cstr(rp.parent_name, sizeof(rp.parent_name), pstr);
                } else if (str_eq_lit(k.text, "mesh")) {
                    Str mstr{};
                    if (!lexer_read_str(&lex, &mstr)) return false;
                    rp.part.mesh = find_mesh_by_name(out_char->meshes, out_char->mesh_count, mstr);
                } else if (str_eq_lit(k.text, "pivot")) {
                    parse_vec3(&lex, &rp.part.pivot);
                } else if (str_eq_lit(k.text, "offset")) {
                    parse_vec3(&lex, &rp.part.offset);
                } else if (str_eq_lit(k.text, "scale")) {
                    parse_vec3(&lex, &rp.part.scale);
                } else if (str_eq_lit(k.text, "color")) {
                    parse_rgb(&lex, &rp.part.color);
                }
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
            if (raw_count < CHAR_MAX_PARTS) {
                raw_parts[raw_count++] = rp;
            }
        } else {
            if (!lexer_skip_block(&lex)) return false;
        }
    }

    for (u32 i = 0; i < raw_count; ++i) {
        out_char->parts[out_char->part_count++] = raw_parts[i].part;
    }

    for (u32 i = 0; i < out_char->part_count; ++i) {
        if (std::strcmp(raw_parts[i].parent_name, "root") == 0) {
            out_char->parts[i].parent_idx = -1;
        } else {
            out_char->parts[i].parent_idx = find_part_index(out_char, str_lit(raw_parts[i].parent_name));
        }
    }

    out_char->idx_torso = find_part_index(out_char, str_lit("torso"));
    out_char->idx_head  = find_part_index(out_char, str_lit("head"));
    out_char->idx_arm_l = find_part_index(out_char, str_lit("arm_l"));
    out_char->idx_arm_r = find_part_index(out_char, str_lit("arm_r"));
    out_char->idx_leg_l = find_part_index(out_char, str_lit("leg_l"));
    out_char->idx_leg_r = find_part_index(out_char, str_lit("leg_r"));

    character_update_animation(out_char, 0.0f);
    return out_char->part_count > 0;
}

bool character_load_from_file(Arena* arena, const char* path, Character* out_char, SpringArmCamera* out_cam) {
    Str src = file_read_all(arena, path);
    if (!src.data) return false;
    return character_load_from_str(arena, src, out_char, out_cam);
}

void character_update_animation(Character* ch, f32 dt) {
    if (!ch) return;

    f32 horiz_speed = std::sqrt(ch->vel.x * ch->vel.x + ch->vel.z * ch->vel.z);
    f32 speed_norm = clampf(horiz_speed / std::max(0.1f, ch->phys.run_speed), 0.0f, 1.0f);

    if (!ch->grounded) {
        ch->state = CHAR_STATE_JUMP;
    } else if (horiz_speed > ch->phys.walk_speed * 1.15f) {
        ch->state = CHAR_STATE_RUN;
    } else if (horiz_speed > 0.25f) {
        ch->state = CHAR_STATE_WALK;
    } else {
        ch->state = CHAR_STATE_IDLE;
    }

    f32 target_blend = (ch->grounded && horiz_speed > 0.20f) ? clampf(horiz_speed / ch->phys.walk_speed, 0.25f, 1.45f) : 0.0f;
    ch->gait_blend = lerpf(ch->gait_blend, target_blend, clampf(dt * 12.0f, 0.0f, 1.0f));
    ch->idle_time += dt;

    if (ch->grounded && horiz_speed > 0.20f) {
        f32 freq = 6.5f + 5.5f * speed_norm;
        ch->gait_phase += freq * dt;
        if (ch->gait_phase > PI32 * 200.0f) {
            ch->gait_phase = std::fmod(ch->gait_phase, PI32 * 2.0f);
        }
    }

    for (u32 i = 0; i < ch->part_count; ++i) {
        ch->parts[i].anim_rot = Vec3{};
        ch->parts[i].anim_offset = Vec3{};
    }

    f32 s = std::sin(ch->gait_phase);
    f32 c = std::cos(ch->gait_phase);
    f32 breath = std::sin(ch->idle_time * 2.6f);

    // 1. Pernas (balanco oposto no eixo X local; frente do modelo eh +Z antes do yaw)
    f32 leg_amp = 0.62f * clampf(ch->gait_blend, 0.0f, 1.25f);
    if (ch->idx_leg_l >= 0) {
        ch->parts[ch->idx_leg_l].anim_rot.x = s * leg_amp;
        ch->parts[ch->idx_leg_l].anim_offset.y = std::max(0.0f, c) * 0.06f * ch->gait_blend;
    }
    if (ch->idx_leg_r >= 0) {
        ch->parts[ch->idx_leg_r].anim_rot.x = -s * leg_amp;
        ch->parts[ch->idx_leg_r].anim_offset.y = std::max(0.0f, -c) * 0.06f * ch->gait_blend;
    }

    // 2. Bracos (balanco em contra-fase com as pernas + abertura lateral sutil)
    f32 arm_amp = 0.54f * clampf(ch->gait_blend, 0.0f, 1.25f);
    if (ch->idx_arm_l >= 0) {
        ch->parts[ch->idx_arm_l].anim_rot.x = -s * arm_amp;
        ch->parts[ch->idx_arm_l].anim_rot.z = -0.07f - 0.03f * breath;
    }
    if (ch->idx_arm_r >= 0) {
        ch->parts[ch->idx_arm_r].anim_rot.x = s * arm_amp;
        ch->parts[ch->idx_arm_r].anim_rot.z = 0.07f + 0.03f * breath;
    }

    // 3. Tronco (bobbing vertical duplo, inclinacao para frente e torcao)
    if (ch->idx_torso >= 0) {
        f32 walk_bob = std::fabs(s) * 0.055f * clampf(ch->gait_blend, 0.0f, 1.2f);
        f32 idle_bob = breath * 0.015f * (1.0f - clampf(ch->gait_blend, 0.0f, 1.0f));
        ch->parts[ch->idx_torso].anim_offset.y = walk_bob + idle_bob;
        ch->parts[ch->idx_torso].anim_rot.x = 0.14f * speed_norm;
        ch->parts[ch->idx_torso].anim_rot.y = -s * 0.10f * clampf(ch->gait_blend, 0.0f, 1.0f);
    }

    // 4. Cabeca (estabiliza parcialmente a torcao do tronco)
    if (ch->idx_head >= 0) {
        ch->parts[ch->idx_head].anim_rot.y = s * 0.06f * clampf(ch->gait_blend, 0.0f, 1.0f);
        ch->parts[ch->idx_head].anim_rot.x = -0.08f * speed_norm + ch->pitch * 0.35f;
    }

    // 5. Pose no ar (pulo / queda)
    if (!ch->grounded) {
        f32 air_t = clampf(ch->vel.y / std::max(1.0f, ch->phys.jump_speed), -1.0f, 1.0f);
        if (ch->idx_leg_l >= 0) ch->parts[ch->idx_leg_l].anim_rot.x = -0.35f * air_t;
        if (ch->idx_leg_r >= 0) ch->parts[ch->idx_leg_r].anim_rot.x =  0.28f * air_t;
        if (ch->idx_arm_l >= 0) {
            ch->parts[ch->idx_arm_l].anim_rot.x = 0.25f * air_t;
            ch->parts[ch->idx_arm_l].anim_rot.z = -0.35f;
        }
        if (ch->idx_arm_r >= 0) {
            ch->parts[ch->idx_arm_r].anim_rot.x = -0.25f * air_t;
            ch->parts[ch->idx_arm_r].anim_rot.z = 0.35f;
        }
    }

    // Calcula matrizes globais hierarquicas
    // Modelo local tem frente em +Z; convertemos yaw (0 = +X, -PI/2 = -Z) para rotacao Y
    f32 model_yaw = (PI32 * 0.5f) - ch->yaw;
    Mat4 root_mat = mat4_mul(mat4_translate(ch->pos), mat4_rotate_y(model_yaw));

    Mat4 joint_mats[CHAR_MAX_PARTS]{};
    for (u32 i = 0; i < ch->part_count; ++i) {
        CharacterPart& p = ch->parts[i];
        Mat4 parent_m = (p.parent_idx >= 0 && p.parent_idx < static_cast<i32>(i))
            ? joint_mats[p.parent_idx]
            : root_mat;

        Vec3 jpos = vec3_add(p.pivot, p.anim_offset);
        Mat4 local_joint = mat4_trs(jpos, p.anim_rot, { 1.0f, 1.0f, 1.0f });
        joint_mats[i] = mat4_mul(parent_m, local_joint);

        Mat4 mesh_local = mat4_trs(p.offset, { 0.0f, 0.0f, 0.0f }, p.scale);
        p.world_transform = mat4_mul(joint_mats[i], mesh_local);
    }
}

void character_spawn(Character* ch, SpringArmCamera* cam, World* world, Vec3 pos, f32 yaw) {
    if (!ch) return;
    ch->pos = pos;
    ch->vel = Vec3{};
    ch->yaw = yaw;
    ch->grounded = false;

    if (world && ch->zone >= 0 && ch->zone < static_cast<i32>(world->zone_count)) {
        if (world->zones[ch->zone].is_exterior) {
            f32 gy = terrain_sample_height(&world->terrain, pos.x, pos.z);
            if (ch->pos.y < gy) ch->pos.y = gy;
            ch->grounded = true;
        }
    }

    if (cam) {
        cam->yaw = yaw;
        cam->current_dist = cam->ideal_dist;
        spring_arm_update(cam, ch, world, nullptr, 0.0f);
    }
    character_update_animation(ch, 0.0f);
}

static f32 sample_support_height(const Character* ch, const World* world, f32 x, f32 z, f32 current_y) {
    f32 best_y = -1e6f;
    if (!world || ch->zone < 0 || ch->zone >= static_cast<i32>(world->zone_count)) return best_y;

    const WorldZone& zone = world->zones[ch->zone];
    if (zone.is_exterior) {
        best_y = terrain_sample_height(&world->terrain, x, z);
    }

    f32 max_step_y = current_y + ch->phys.step_height;
    f32 r = ch->phys.radius * 0.85f;

    for (u32 oi = 0; oi < zone.object_count; ++oi) {
        const SceneObject& obj = zone.objects[oi];
        if (!obj.solid || !obj.mesh) continue;
        AABB box = compute_object_world_aabb(obj);

        if (x + r >= box.min.x && x - r <= box.max.x &&
            z + r >= box.min.z && z - r <= box.max.z) {
            if (box.max.y <= max_step_y && box.max.y > best_y) {
                best_y = box.max.y;
            }
        }
    }

    return best_y;
}

static void resolve_circle_aabb_xz(Vec3* pos, f32 radius, const AABB& box) {
    f32 closest_x = clampf(pos->x, box.min.x, box.max.x);
    f32 closest_z = clampf(pos->z, box.min.z, box.max.z);
    f32 dx = pos->x - closest_x;
    f32 dz = pos->z - closest_z;
    f32 dist_sq = dx * dx + dz * dz;

    if (dist_sq >= radius * radius) return;

    if (dist_sq > 1e-8f) {
        f32 dist = std::sqrt(dist_sq);
        f32 push = radius - dist;
        pos->x += (dx / dist) * push;
        pos->z += (dz / dist) * push;
    } else {
        // Centro dentro da caixa: empurra pela menor penetracao
        f32 pen_left  = std::fabs(pos->x - box.min.x);
        f32 pen_right = std::fabs(box.max.x - pos->x);
        f32 pen_back  = std::fabs(pos->z - box.min.z);
        f32 pen_front = std::fabs(box.max.z - pos->z);
        f32 min_pen = std::min({ pen_left, pen_right, pen_back, pen_front });

        if (min_pen == pen_left)       pos->x = box.min.x - radius;
        else if (min_pen == pen_right) pos->x = box.max.x + radius;
        else if (min_pen == pen_back)  pos->z = box.min.z - radius;
        else                           pos->z = box.max.z + radius;
    }
}

static void resolve_character_horizontal_collisions(Character* ch, const World* world) {
    if (!world || ch->zone < 0 || ch->zone >= static_cast<i32>(world->zone_count)) return;
    const WorldZone& zone = world->zones[ch->zone];

    f32 foot_y = ch->pos.y + ch->phys.step_height;
    f32 head_y = ch->pos.y + ch->phys.height;

    for (u32 oi = 0; oi < zone.object_count; ++oi) {
        const SceneObject& obj = zone.objects[oi];
        if (!obj.solid || !obj.mesh) continue;
        AABB box = compute_object_world_aabb(obj);

        // Ignora chao/degraus abaixo de step_height e tetos acima da cabeca
        if (box.max.y <= foot_y || box.min.y >= head_y) continue;
        resolve_circle_aabb_xz(&ch->pos, ch->phys.radius, box);
    }

    // Colisao com arvores e rochas procedurais dos chunks ativos
    if (zone.is_exterior) {
        for (i32 ci = 0; ci < TERRAIN_MAX_CHUNKS; ++ci) {
            const TerrainChunk& chunk = world->terrain.chunks[ci];
            if (!chunk.active) continue;
            for (u32 pi = 0; pi < chunk.prop_count; ++pi) {
                const ChunkProp& prop = chunk.props[pi];
                f32 prop_r = (prop.kind == 0 ? 0.30f : 0.72f) * prop.scale;
                f32 prop_h = (prop.kind == 0 ? 3.5f  : 1.4f)  * prop.scale;
                if (prop.pos.y + prop_h <= foot_y || prop.pos.y >= head_y) continue;

                f32 dx = ch->pos.x - prop.pos.x;
                f32 dz = ch->pos.z - prop.pos.z;
                f32 min_d = ch->phys.radius + prop_r;
                f32 d2 = dx * dx + dz * dz;
                if (d2 < min_d * min_d && d2 > 1e-8f) {
                    f32 d = std::sqrt(d2);
                    f32 push = min_d - d;
                    ch->pos.x += (dx / d) * push;
                    ch->pos.z += (dz / d) * push;
                }
            }
        }
    }
}

static bool check_character_portal_crossing(Character* ch, World* world, SpringArmCamera* cam, Vec3 prev_pos) {
    if (!world || ch->zone < 0 || ch->zone >= static_cast<i32>(world->zone_count)) return false;
    const WorldZone& zone = world->zones[ch->zone];

    Vec3 p0{ prev_pos.x, prev_pos.y + ch->phys.height * 0.5f, prev_pos.z };
    Vec3 p1{ ch->pos.x,  ch->pos.y  + ch->phys.height * 0.5f, ch->pos.z };

    for (u32 pi = 0; pi < zone.portal_count; ++pi) {
        const Portal& p = zone.portals[pi];
        if (p.dst_zone < 0 || p.dst_zone >= static_cast<i32>(world->zone_count)) continue;

        Vec3 n_src{ std::cos(p.yaw), 0.0f, std::sin(p.yaw) };
        Vec3 r_src{ -n_src.z, 0.0f, n_src.x };

        f32 d0 = (p0.x - p.pos.x) * n_src.x + (p0.z - p.pos.z) * n_src.z;
        f32 d1 = (p1.x - p.pos.x) * n_src.x + (p1.z - p.pos.z) * n_src.z;

        // Atravessou da frente (d0 >= 0) para dentro do portal (d1 < 0)
        if (d0 >= -0.05f && d1 < 0.0f && (d0 - d1) > 1e-5f) {
            f32 t = clampf(d0 / (d0 - d1), 0.0f, 1.0f);
            Vec3 hit{
                lerpf(p0.x, p1.x, t),
                lerpf(p0.y, p1.y, t),
                lerpf(p0.z, p1.z, t)
            };

            f32 lat = (hit.x - p.pos.x) * r_src.x + (hit.z - p.pos.z) * r_src.z;
            if (std::fabs(lat) <= p.half_w && hit.y >= p.pos.y - 0.25f && hit.y <= p.pos.y + p.height) {
                Vec3 n_dst{ std::cos(p.dst_yaw), 0.0f, std::sin(p.dst_yaw) };
                Vec3 r_dst{ -n_dst.z, 0.0f, n_dst.x };

                f32 delta_yaw = (p.dst_yaw + PI32) - p.yaw;
                ch->zone = p.dst_zone;
                world->active_zone = p.dst_zone;

                // Posiciona 0.40m alem do limiar na zona de destino mantendo deslocamento lateral
                ch->pos.x = p.dst_pos.x - r_dst.x * lat + n_dst.x * 0.40f;
                ch->pos.y = p.dst_pos.y;
                ch->pos.z = p.dst_pos.z - r_dst.z * lat + n_dst.z * 0.40f;
                ch->yaw += delta_yaw;

                f32 c = std::cos(delta_yaw);
                f32 s = std::sin(delta_yaw);
                f32 vx = ch->vel.x * c - ch->vel.z * s;
                f32 vz = ch->vel.x * s + ch->vel.z * c;
                ch->vel.x = vx;
                ch->vel.z = vz;

                if (cam) {
                    cam->yaw += delta_yaw;
                }
                if (world->zones[ch->zone].is_exterior) {
                    terrain_update_streaming(&world->terrain, ch->pos, false);
                }
                return true;
            }
        }
    }
    return false;
}

void spring_arm_update(SpringArmCamera* cam, const Character* ch, World* world, const InputState* in, f32 dt) {
    if (!cam || !ch || !world) return;

    if (in) {
        const f32 key_rot = 2.0f;
        if (in->down[KEY_LEFT])  cam->yaw -= key_rot * dt;
        if (in->down[KEY_RIGHT]) cam->yaw += key_rot * dt;
        if (in->down[KEY_UP])    cam->pitch += key_rot * dt;
        if (in->down[KEY_DOWN])  cam->pitch -= key_rot * dt;

        // Botao direito do mouse gira a camera ao redor do personagem
        if (in->mouse_down[1]) {
            cam->yaw += static_cast<f32>(in->mouse_dx) * 0.0065f;
            cam->pitch -= static_cast<f32>(in->mouse_dy) * 0.0065f;
        }

        if (in->mouse_wheel != 0) {
            cam->ideal_dist = clampf(cam->ideal_dist - static_cast<f32>(in->mouse_wheel) * 0.45f,
                                     cam->min_dist, cam->max_dist);
        }
    }

    cam->pitch = clampf(cam->pitch, cam->pitch_min, cam->pitch_max);

    Vec3 cam_forward{}, cam_right{}, cam_up{};
    camera_basis(cam->yaw, cam->pitch, &cam_forward, &cam_right, &cam_up);

    // Pivo no ombro direito do personagem
    Vec3 base_head{ ch->pos.x, ch->pos.y + cam->shoulder_up, ch->pos.z };
    Vec3 desired_pivot = vec3_add(base_head, vec3_mul(cam_right, cam->shoulder_right));

    // Evita que o proprio pivo do ombro entre em paredes estreitas
    f32 allowed_dist = cam->ideal_dist;
    Vec3 arm_dir = vec3_mul(cam_forward, -1.0f); // Da cabeca/ombro para tras

    if (ch->zone >= 0 && ch->zone < static_cast<i32>(world->zone_count)) {
        const WorldZone& zone = world->zones[ch->zone];
        f32 pad = cam->collision_radius;

        // Verifica colisao do deslocamento lateral do ombro
        Vec3 shoulder_vec = vec3_sub(desired_pivot, base_head);
        f32 shoulder_len = vec3_length(shoulder_vec);
        if (shoulder_len > 1e-4f) {
            Vec3 sdir = vec3_mul(shoulder_vec, 1.0f / shoulder_len);
            f32 best_s = shoulder_len;
            for (u32 oi = 0; oi < zone.object_count; ++oi) {
                const SceneObject& obj = zone.objects[oi];
                if (!obj.solid || !obj.mesh) continue;
                AABB b = compute_object_world_aabb(obj);
                Vec3 bmin{ b.min.x - pad, b.min.y - pad, b.min.z - pad };
                Vec3 bmax{ b.max.x + pad, b.max.y + pad, b.max.z + pad };
                f32 t = 0.0f;
                if (ray_intersect_aabb(base_head, sdir, bmin, bmax, best_s, &t)) {
                    best_s = std::max(0.0f, t);
                }
            }
            desired_pivot = vec3_add(base_head, vec3_mul(sdir, best_s));
        }

        // Raycast do spring-arm contra todos os objetos solidos da zona
        for (u32 oi = 0; oi < zone.object_count; ++oi) {
            const SceneObject& obj = zone.objects[oi];
            if (!obj.solid || !obj.mesh) continue;
            AABB b = compute_object_world_aabb(obj);
            // Ignora piso plano abaixo dos pes
            if (b.max.y <= ch->pos.y + 0.1f && (b.max.y - b.min.y) < 0.6f) continue;

            Vec3 bmin{ b.min.x - pad, b.min.y - pad, b.min.z - pad };
            Vec3 bmax{ b.max.x + pad, b.max.y + pad, b.max.z + pad };
            f32 t = 0.0f;
            if (ray_intersect_aabb(desired_pivot, arm_dir, bmin, bmax, allowed_dist, &t)) {
                if (t < allowed_dist) allowed_dist = t;
            }
        }

        // Impede a camera de mergulhar abaixo do terreno na zona exterior
        if (zone.is_exterior) {
            const i32 steps = 10;
            for (i32 s = 1; s <= steps; ++s) {
                f32 test_d = allowed_dist * (static_cast<f32>(s) / static_cast<f32>(steps));
                Vec3 p = vec3_add(desired_pivot, vec3_mul(arm_dir, test_d));
                f32 min_ground_y = terrain_sample_height(&world->terrain, p.x, p.z) + 0.35f;
                if (p.y < min_ground_y) {
                    allowed_dist = test_d * 0.85f;
                    break;
                }
            }
        }
    }

    allowed_dist = clampf(allowed_dist, cam->min_dist, cam->max_dist);
    cam->pivot_world = desired_pivot;

    // Encolhe instantaneamente ao bater em obstaculos; estende suavemente ao afastar
    if (allowed_dist < cam->current_dist || dt <= 0.0f) {
        cam->current_dist = allowed_dist;
    } else {
        cam->current_dist = lerpf(cam->current_dist, allowed_dist, clampf(dt * 10.0f, 0.0f, 1.0f));
    }

    world->camera.pos = vec3_add(cam->pivot_world, vec3_mul(arm_dir, cam->current_dist));
    world->camera.yaw = cam->yaw;
    world->camera.pitch = cam->pitch;
}

void character_update(Character* ch, World* world, SpringArmCamera* cam, const InputState& in, f32 dt) {
    if (!ch || !world) return;

    ch->frame_events = CHAR_EVT_NONE;
    Vec3 prev_pos = ch->pos;
    bool was_grounded = ch->grounded;
    f32 prev_vel_y = ch->vel.y;
    i32 prev_step_half = static_cast<i32>(ch->gait_phase / PI32);

    // Direcao de movimento no plano XZ baseada no yaw da camera
    f32 ref_yaw = cam ? cam->yaw : ch->yaw;
    Vec3 forward{ std::cos(ref_yaw), 0.0f, std::sin(ref_yaw) };
    Vec3 right{ -forward.z, 0.0f, forward.x };

    Vec3 move_dir{};
    if (in.down[KEY_W]) move_dir = vec3_add(move_dir, forward);
    if (in.down[KEY_S]) move_dir = vec3_sub(move_dir, forward);
    if (in.down[KEY_D]) move_dir = vec3_add(move_dir, right);
    if (in.down[KEY_A]) move_dir = vec3_sub(move_dir, right);

    f32 move_len = vec3_length(move_dir);
    f32 target_speed = in.down[KEY_SHIFT] ? ch->phys.run_speed : ch->phys.walk_speed;

    if (move_len > 1e-4f) {
        move_dir = vec3_mul(move_dir, 1.0f / move_len);
        f32 accel = ch->grounded ? 18.0f : 7.0f;
        ch->vel.x = lerpf(ch->vel.x, move_dir.x * target_speed, clampf(accel * dt, 0.0f, 1.0f));
        ch->vel.z = lerpf(ch->vel.z, move_dir.z * target_speed, clampf(accel * dt, 0.0f, 1.0f));

        // Gira suavemente o corpo na direcao do deslocamento
        f32 desired_yaw = std::atan2(move_dir.z, move_dir.x);
        f32 diff = desired_yaw - ch->yaw;
        while (diff > PI32)  diff -= PI32 * 2.0f;
        while (diff < -PI32) diff += PI32 * 2.0f;
        ch->yaw += diff * clampf(14.0f * dt, 0.0f, 1.0f);
    } else {
        f32 friction = ch->grounded ? 14.0f : 2.5f;
        ch->vel.x = lerpf(ch->vel.x, 0.0f, clampf(friction * dt, 0.0f, 1.0f));
        ch->vel.z = lerpf(ch->vel.z, 0.0f, clampf(friction * dt, 0.0f, 1.0f));
    }

    // Pulo
    if (in.pressed[KEY_SPACE] && ch->grounded) {
        ch->vel.y = ch->phys.jump_speed;
        ch->grounded = false;
        ch->frame_events |= CHAR_EVT_JUMP;
    }

    // Gravidade
    ch->vel.y -= ch->phys.gravity * dt;
    if (ch->vel.y < -35.0f) ch->vel.y = -35.0f;

    // Integracao e colisoes
    ch->pos.x += ch->vel.x * dt;
    ch->pos.z += ch->vel.z * dt;
    resolve_character_horizontal_collisions(ch, world);

    ch->pos.y += ch->vel.y * dt;

    f32 support_y = sample_support_height(ch, world, ch->pos.x, ch->pos.z, prev_pos.y);
    if (support_y > -1e5f && ch->pos.y <= support_y && ch->vel.y <= 0.0f) {
        ch->pos.y = support_y;
        ch->vel.y = 0.0f;
        ch->grounded = true;
        if (!was_grounded && prev_vel_y < -2.2f) {
            ch->frame_events |= CHAR_EVT_LAND;
        }
    } else {
        ch->grounded = false;
    }

    // Travessia de portais pelo personagem
    if (check_character_portal_crossing(ch, world, cam, prev_pos)) {
        ch->frame_events |= CHAR_EVT_PORTAL;
    }

    if (cam) {
        ch->pitch = cam->pitch;
        spring_arm_update(cam, ch, world, &in, dt);
    }

    character_update_animation(ch, dt);

    // Dispara som de passo a cada meio ciclo de caminhada/corrida no chao
    i32 cur_step_half = static_cast<i32>(ch->gait_phase / PI32);
    f32 horiz_speed = std::sqrt(ch->vel.x * ch->vel.x + ch->vel.z * ch->vel.z);
    if (ch->grounded && horiz_speed > 0.35f && cur_step_half != prev_step_half) {
        bool is_ext = (ch->zone >= 0 && ch->zone < static_cast<i32>(world->zone_count))
            ? world->zones[ch->zone].is_exterior : false;
        if (!is_ext) {
            ch->frame_events |= CHAR_EVT_STEP_STONE;
        } else if (world->terrain.cfg.has_water && ch->pos.y <= world->terrain.cfg.water_level + 0.10f) {
            ch->frame_events |= CHAR_EVT_STEP_WATER;
        } else if (ch->pos.y > world->terrain.cfg.height_scale * 0.42f) {
            ch->frame_events |= CHAR_EVT_STEP_STONE;
        } else {
            ch->frame_events |= CHAR_EVT_STEP_GRASS;
        }
    }
}

void character_render(const Character* ch, Renderer3D* r) {
    if (!ch || !r) return;
    for (u32 i = 0; i < ch->part_count; ++i) {
        const CharacterPart& p = ch->parts[i];
        if (!p.mesh) continue;
        renderer_submit_mesh(r, p.mesh, p.world_transform, p.color, 1.0f, TAG_CHARACTER, false, false);
    }
}

const char* character_state_name(CharMoveState state) {
    switch (state) {
        case CHAR_STATE_IDLE: return "IDLE";
        case CHAR_STATE_WALK: return "WALK";
        case CHAR_STATE_RUN:  return "RUN";
        case CHAR_STATE_JUMP: return "JUMP";
        default:              return "IDLE";
    }
}