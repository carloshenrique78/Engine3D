#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "../render/renderer.h"
#include "world.h"

enum EditorTool : u8 {
    TOOL_TERRAIN_RAISE = 0,
    TOOL_TERRAIN_LOWER,
    TOOL_TERRAIN_FLATTEN,
    TOOL_TERRAIN_SMOOTH,
    TOOL_PLACE_OBJECT,
    TOOL_PLACE_PORTAL,
    TOOL_COUNT
};

struct EditorUndoTerrain {
    TerrainEdit* edits_snapshot = nullptr;
    u32 edit_count = 0;
    bool valid = false;
};

struct EditorState {
    bool active = false;
    EditorTool tool = TOOL_TERRAIN_RAISE;
    f32 brush_radius = 4.5f;
    f32 brush_strength = 4.5f;
    f32 flatten_y = 1.0f;
    i32 prefab_idx = 0; // 0: pine_tree, 1: rock, 2: box, 3: crystal

    bool has_hit = false;
    Vec3 hit_pos{};
    i32 cursor_fb_x = 160;
    i32 cursor_fb_y = 90;

    bool stroke_active = false;
    EditorUndoTerrain undo_terrain{};
    i32 last_added_zone = -1;
    bool last_was_portal = false;

    char status_msg[128]{};
    f32 status_timer = 0.0f;
    const char* world_file_path = "assets/world_phase3.txt";
};

bool editor_init(Arena* arena, EditorState* ed, const char* world_path);
void editor_set_status(EditorState* ed, const char* msg, f32 duration_sec = 2.5f);
void editor_update(
    EditorState* ed,
    World* world,
    const InputState& in,
    i32 fb_w, i32 fb_h,
    f32 dt,
    bool* out_reloaded = nullptr
);
void editor_draw_overlay(
    const EditorState* ed,
    const World* world,
    const Renderer3D* r,
    Framebuffer* fb
);