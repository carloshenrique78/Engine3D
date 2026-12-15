#include "editor.h"
#include "../render/font_bitmap.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <algorithm>

static const char* PREFAB_NAMES[] = { "pine_tree", "rock", "box", "crystal" };
static constexpr i32 PREFAB_COUNT = 4;

static const char* TOOL_NAMES[] = {
    "1:TERR+",
    "2:TERR-",
    "3:PLAIN",
    "4:SUAVE",
    "5:OBJ",
    "6:PORTAL"
};

bool editor_init(Arena* arena, EditorState* ed, const char* world_path) {
    if (!arena || !ed) return false;
    *ed = EditorState{};
    ed->world_file_path = world_path ? world_path : "assets/world_phase3.txt";
    ed->undo_terrain.edits_snapshot = arena_push_array<TerrainEdit>(arena, TERRAIN_MAX_EDITS);
    return ed->undo_terrain.edits_snapshot != nullptr;
}

void editor_set_status(EditorState* ed, const char* msg, f32 duration_sec) {
    if (!ed || !msg) return;
    std::snprintf(ed->status_msg, sizeof(ed->status_msg), "%s", msg);
    ed->status_timer = duration_sec;
}

static void save_terrain_undo(EditorState* ed, const World* world) {
    if (!ed->undo_terrain.edits_snapshot) return;
    u32 count = world->terrain.edit_count;
    if (count > 0 && world->terrain.edits) {
        std::memcpy(ed->undo_terrain.edits_snapshot, world->terrain.edits, sizeof(TerrainEdit) * count);
    }
    ed->undo_terrain.edit_count = count;
    ed->undo_terrain.valid = true;
    ed->last_added_zone = -1;
}

static void perform_undo(EditorState* ed, World* world) {
    if (ed->last_added_zone >= 0 && ed->last_added_zone < static_cast<i32>(world->zone_count)) {
        WorldZone& z = world->zones[ed->last_added_zone];
        if (ed->last_was_portal && z.portal_count > 0) {
            z.portal_count--;
            editor_set_status(ed, "DESFEITO: PORTAL REMOVIDO");
        } else if (!ed->last_was_portal && z.object_count > 0) {
            z.object_count--;
            editor_set_status(ed, "DESFEITO: OBJETO REMOVIDO");
        }
        ed->last_added_zone = -1;
        return;
    }

    if (ed->undo_terrain.valid) {
        u32 c = ed->undo_terrain.edit_count;
        if (c > 0) {
            std::memcpy(world->terrain.edits, ed->undo_terrain.edits_snapshot, sizeof(TerrainEdit) * c);
        }
        world->terrain.edit_count = c;
        terrain_mark_all_dirty(&world->terrain);
        terrain_update_streaming(&world->terrain, world->camera.pos, false);
        ed->undo_terrain.valid = false;
        editor_set_status(ed, "DESFEITO: TERRENO RESTAURADO");
    }
}

static bool raycast_zone(const World* world, Vec3 origin, Vec3 dir, Vec3* out_hit) {
    if (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count) &&
        world->zones[world->active_zone].is_exterior) {
        return terrain_raycast(&world->terrain, origin, dir, 120.0f, out_hit);
    }
    // Em interiores, intercepta o plano do chao y = 0
    if (std::fabs(dir.y) > 1e-4f) {
        f32 t = -origin.y / dir.y;
        if (t > 0.2f && t < 80.0f) {
            if (out_hit) *out_hit = vec3_add(origin, vec3_mul(dir, t));
            return true;
        }
    }
    return false;
}

static void remove_nearest_object_or_portal(EditorState* ed, World* world) {
    if (world->active_zone < 0 || world->active_zone >= static_cast<i32>(world->zone_count)) return;
    WorldZone& z = world->zones[world->active_zone];
    f32 max_r2 = ed->brush_radius * ed->brush_radius;

    if (ed->tool == TOOL_PLACE_PORTAL) {
        i32 best = -1;
        f32 best_d2 = max_r2;
        for (u32 i = 0; i < z.portal_count; ++i) {
            Vec3 d = vec3_sub(z.portals[i].pos, ed->hit_pos);
            f32 d2 = vec3_dot(d, d);
            if (d2 < best_d2) { best_d2 = d2; best = static_cast<i32>(i); }
        }
        if (best >= 0) {
            for (u32 i = static_cast<u32>(best); i + 1 < z.portal_count; ++i) {
                z.portals[i] = z.portals[i + 1];
            }
            z.portal_count--;
            editor_set_status(ed, "PORTAL REMOVIDO");
        }
        return;
    }

    i32 best = -1;
    f32 best_d2 = max_r2;
    for (u32 i = 0; i < z.object_count; ++i) {
        Vec3 d = vec3_sub(z.objects[i].pos, ed->hit_pos);
        f32 d2 = vec3_dot(d, d);
        if (d2 < best_d2) { best_d2 = d2; best = static_cast<i32>(i); }
    }
    if (best >= 0) {
        for (u32 i = static_cast<u32>(best); i + 1 < z.object_count; ++i) {
            z.objects[i] = z.objects[i + 1];
        }
        z.object_count--;
        editor_set_status(ed, "OBJETO REMOVIDO");
    }
}

void editor_update(
    EditorState* ed,
    World* world,
    const InputState& in,
    i32 fb_w, i32 fb_h,
    f32 dt,
    bool* out_reloaded
) {
    if (!ed || !world) return;
    if (out_reloaded) *out_reloaded = false;

    if (ed->status_timer > 0.0f) {
        ed->status_timer -= dt;
        if (ed->status_timer < 0.0f) ed->status_timer = 0.0f;
    }

    if (in.pressed[KEY_TAB]) {
        ed->active = !ed->active;
        editor_set_status(ed, ed->active ? "MODO EDITOR ATIVO" : "MODO EXPLORACAO", 1.5f);
    }

    if (in.pressed[KEY_F5]) {
        if (world_save_to_file(world, ed->world_file_path)) {
            char msg[128];
            std::snprintf(msg, sizeof(msg), "SALVO: %s", ed->world_file_path);
            editor_set_status(ed, msg, 3.0f);
        } else {
            editor_set_status(ed, "ERRO AO SALVAR MUNDO", 3.0f);
        }
    }

    if (in.pressed[KEY_F9]) {
        if (out_reloaded) *out_reloaded = true;
        return;
    }

    if (!ed->active) return;

    if (in.pressed[KEY_1]) ed->tool = TOOL_TERRAIN_RAISE;
    if (in.pressed[KEY_2]) ed->tool = TOOL_TERRAIN_LOWER;
    if (in.pressed[KEY_3]) ed->tool = TOOL_TERRAIN_FLATTEN;
    if (in.pressed[KEY_4]) ed->tool = TOOL_TERRAIN_SMOOTH;
    if (in.pressed[KEY_5]) ed->tool = TOOL_PLACE_OBJECT;
    if (in.pressed[KEY_6]) ed->tool = TOOL_PLACE_PORTAL;

    if (in.pressed[KEY_G]) ed->prefab_idx = (ed->prefab_idx + 1) % PREFAB_COUNT;
    if (in.pressed[KEY_LBRACKET] || in.mouse_wheel < 0) ed->brush_radius = clampf(ed->brush_radius - 0.75f, 1.5f, 16.0f);
    if (in.pressed[KEY_RBRACKET] || in.mouse_wheel > 0) ed->brush_radius = clampf(ed->brush_radius + 0.75f, 1.5f, 16.0f);
    if (in.pressed[KEY_Z]) perform_undo(ed, world);

    // Mapeia mouse da janela para o framebuffer interno
    i32 win_w = in.window_width > 0 ? in.window_width : 1;
    i32 win_h = in.window_height > 0 ? in.window_height : 1;
    ed->cursor_fb_x = clampf(static_cast<f32>(in.mouse_x) * fb_w / static_cast<f32>(win_w), 0.0f, static_cast<f32>(fb_w - 1));
    ed->cursor_fb_y = clampf(static_cast<f32>(in.mouse_y) * fb_h / static_cast<f32>(win_h), 0.0f, static_cast<f32>(fb_h - 1));

    Vec3 ray_origin{}, ray_dir{};
    renderer_screen_ray(
        world->camera, fb_w, fb_h,
        static_cast<f32>(ed->cursor_fb_x) + 0.5f,
        static_cast<f32>(ed->cursor_fb_y) + 0.5f,
        &ray_origin, &ray_dir
    );
    ed->has_hit = raycast_zone(world, ray_origin, ray_dir, &ed->hit_pos);

    bool is_sculpt_tool = (ed->tool <= TOOL_TERRAIN_SMOOTH);
    bool is_exterior = (world->active_zone >= 0 && world->zones[world->active_zone].is_exterior);

    if (ed->has_hit && is_sculpt_tool && is_exterior) {
        if (in.mouse_pressed[0] || in.mouse_pressed[1]) {
            save_terrain_undo(ed, world);
            ed->flatten_y = ed->hit_pos.y;
            ed->stroke_active = true;
        }
        if (in.mouse_down[0] || in.mouse_down[1]) {
            f32 delta = ed->brush_strength * dt;
            if (ed->tool == TOOL_TERRAIN_RAISE) {
                terrain_apply_brush(&world->terrain, ed->hit_pos, ed->brush_radius, in.mouse_down[1] ? -delta : delta, 0, 0.0f);
            } else if (ed->tool == TOOL_TERRAIN_LOWER) {
                terrain_apply_brush(&world->terrain, ed->hit_pos, ed->brush_radius, -delta, 0, 0.0f);
            } else if (ed->tool == TOOL_TERRAIN_FLATTEN) {
                terrain_apply_brush(&world->terrain, ed->hit_pos, ed->brush_radius, dt * 3.5f, 1, ed->flatten_y);
            } else if (ed->tool == TOOL_TERRAIN_SMOOTH) {
                terrain_apply_brush(&world->terrain, ed->hit_pos, ed->brush_radius, dt * 3.5f, 2, 0.0f);
            }
            terrain_update_streaming(&world->terrain, world->camera.pos, false);
        } else {
            ed->stroke_active = false;
        }
    } else if (ed->has_hit && ed->tool == TOOL_PLACE_OBJECT) {
        if (in.mouse_pressed[0] && world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count)) {
            WorldZone& z = world->zones[world->active_zone];
            const char* pname = PREFAB_NAMES[ed->prefab_idx];
            const Mesh* m = find_mesh_by_name(world->meshes, world->mesh_count, str_lit(pname));
            if (m && z.object_count < ZONE_MAX_OBJECTS) {
                SceneObject obj{};
                obj.mesh = m;
                obj.pos = ed->hit_pos;
                if (std::strcmp(pname, "box") == 0) obj.pos.y += 0.5f;
                if (std::strcmp(pname, "crystal") == 0) {
                    obj.pos.y += 0.2f;
                    obj.spin_y = 0.8f;
                }
                obj.scale = { 1.0f, 1.0f, 1.0f };
                obj.tint = { 255, 255, 255 };
                z.objects[z.object_count++] = obj;
                ed->last_added_zone = world->active_zone;
                ed->last_was_portal = false;

                char msg[96];
                std::snprintf(msg, sizeof(msg), "INSERIDO: %s", pname);
                editor_set_status(ed, msg, 1.8f);
            }
        }
        if (in.mouse_pressed[1]) {
            remove_nearest_object_or_portal(ed, world);
        }
    } else if (ed->has_hit && ed->tool == TOOL_PLACE_PORTAL) {
        if (in.mouse_pressed[0] && world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count)) {
            WorldZone& z = world->zones[world->active_zone];
            if (z.portal_count < ZONE_MAX_PORTALS && world->zone_count >= 2) {
                Portal p{};
                std::snprintf(p.name, sizeof(p.name), "portal_%u", z.portal_count + 1);
                p.pos = ed->hit_pos;
                p.yaw = world->camera.yaw + PI32; // Normal apontada para a camera
                p.half_w = 1.1f;
                p.height = 2.8f;
                p.frame_color = { 195, 165, 105 };

                i32 target_z = (world->active_zone == 0) ? 1 : 0;
                std::snprintf(p.target_zone_name, sizeof(p.target_zone_name), "%s", world->zones[target_z].name);
                p.dst_zone = target_z;
                if (target_z == 1) {
                    p.dst_pos = { 0.0f, 0.0f, 5.5f };
                    p.dst_yaw = -PI32 * 0.5f;
                } else {
                    p.dst_pos = { 0.0f, 1.0f, -6.0f };
                    p.dst_yaw = PI32 * 0.5f;
                }
                z.portals[z.portal_count++] = p;
                ed->last_added_zone = world->active_zone;
                ed->last_was_portal = true;
                editor_set_status(ed, "PORTAL CRIADO", 2.0f);
            }
        }
        if (in.mouse_pressed[1]) {
            remove_nearest_object_or_portal(ed, world);
        }
    }
}

void editor_draw_overlay(
    const EditorState* ed,
    const World* world,
    const Renderer3D* r,
    Framebuffer* fb
) {
    if (!ed || !ed->active || !world || !fb || !fb->pixels) return;

    u32 white = rgb_pack(245, 248, 252);
    u32 yellow = rgb_pack(255, 224, 96);
    u32 cyan = rgb_pack(110, 235, 255);
    u32 bar_bg = rgb_pack(16, 20, 28);

    const char* zname = (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count))
        ? world->zones[world->active_zone].name : "?";

    if (!ed->active) {
        fb_fill_rect(fb, 2, 2, 168, 9, bar_bg, 165);
        char hint[64];
        std::snprintf(hint, sizeof(hint), "[TAB] EDITOR | ZONA:%s | [V] TEXTO", zname);
        fb_draw_text(fb, 5, 4, hint, white, 1);
        if (ed->status_timer > 0.0f) {
            fb_fill_rect(fb, 2, 13, 180, 9, bar_bg, 190);
            fb_draw_text(fb, 5, 15, ed->status_msg, yellow, 1);
        }
        return;
    }

    // 1. Gizmo 3D do pincel sobre o terreno/chao
    if (ed->has_hit) {
        constexpr i32 SEG = 16;
        bool is_ext = (world->active_zone >= 0 && world->zones[world->active_zone].is_exterior);
        f32 radius = (ed->tool <= TOOL_TERRAIN_SMOOTH) ? ed->brush_radius : 1.0f;

        Vec3 prev_s{};
        bool prev_ok = false;
        for (i32 i = 0; i <= SEG; ++i) {
            f32 ang = static_cast<f32>(i) / static_cast<f32>(SEG) * 2.0f * PI32;
            f32 wx = ed->hit_pos.x + std::cos(ang) * radius;
            f32 wz = ed->hit_pos.z + std::sin(ang) * radius;
            f32 wy = is_ext ? terrain_sample_height(&world->terrain, wx, wz) + 0.08f : 0.08f;

            Vec3 sp{};
            bool ok = renderer_project_point(world->camera, fb->width, fb->height, { wx, wy, wz }, &sp);
            if (ok && prev_ok) {
                fb_draw_line(
                    fb,
                    static_cast<i32>(prev_s.x), static_cast<i32>(prev_s.y),
                    static_cast<i32>(sp.x), static_cast<i32>(sp.y),
                    cyan
                );
            }
            prev_s = sp;
            prev_ok = ok;
        }

        // Haste vertical no ponto central
        Vec3 s0{}, s1{};
        if (renderer_project_point(world->camera, fb->width, fb->height, ed->hit_pos, &s0) &&
            renderer_project_point(world->camera, fb->width, fb->height, { ed->hit_pos.x, ed->hit_pos.y + 1.2f, ed->hit_pos.z }, &s1)) {
            fb_draw_line(fb, static_cast<i32>(s0.x), static_cast<i32>(s0.y), static_cast<i32>(s1.x), static_cast<i32>(s1.y), yellow);
        }
    }

    // Mira do cursor no framebuffer
    fb_draw_line(fb, ed->cursor_fb_x - 3, ed->cursor_fb_y, ed->cursor_fb_x + 3, ed->cursor_fb_y, white);
    fb_draw_line(fb, ed->cursor_fb_x, ed->cursor_fb_y - 3, ed->cursor_fb_x, ed->cursor_fb_y + 3, white);

    // 2. Barra superior e inferior com fonte embutida
    fb_fill_rect(fb, 0, 0, fb->width, 16, bar_bg, 200);
    char top1[128];
    std::snprintf(top1, sizeof(top1), "EDITOR [%s] R:%.1f ZONA:%s CH(%d,%d)",
                  TOOL_NAMES[ed->tool], ed->brush_radius, zname,
                  world->terrain.stats.cam_cx, world->terrain.stats.cam_cz);
    fb_draw_text(fb, 4, 2, top1, yellow, 1);

    char top2[128];
    if (ed->has_hit) {
        std::snprintf(top2, sizeof(top2), "ALVO:(%.1f,%.1f,%.1f) ITEM:%s EDITS:%u",
                      ed->hit_pos.x, ed->hit_pos.y, ed->hit_pos.z,
                      PREFAB_NAMES[ed->prefab_idx], world->terrain.edit_count);
    } else {
        std::snprintf(top2, sizeof(top2), "ALVO:--- ITEM:%s EDITS:%u",
                      PREFAB_NAMES[ed->prefab_idx], world->terrain.edit_count);
    }
    fb_draw_text(fb, 4, 9, top2, white, 1);

    fb_fill_rect(fb, 0, fb->height - 10, fb->width, 10, bar_bg, 200);
    fb_draw_text(fb, 4, fb->height - 7, "1-6:FERR [ ]:RAIO G:ITEM Z:DESF F5:SALVAR F9:RECARR", cyan, 1);

    if (ed->status_timer > 0.0f) {
        i32 sw = static_cast<i32>(std::strlen(ed->status_msg)) * 4 + 8;
        i32 sx = (fb->width - sw) / 2;
        fb_fill_rect(fb, sx, 19, sw, 9, bar_bg, 220);
        fb_draw_rect_outline(fb, sx, 19, sw, 9, yellow);
        fb_draw_text(fb, sx + 4, 21, ed->status_msg, yellow, 1);
    }
    (void)r;
}