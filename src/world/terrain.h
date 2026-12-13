#pragma once

#include "../core/types.h"
#include "../math/math3d.h"
#include "../render/mesh.h"

constexpr i32 TERRAIN_MAX_CHUNKS = 128;
constexpr u32 TERRAIN_MAX_EDITS = 4096;
constexpr u32 CHUNK_MAX_PROPS = 8;

struct TerrainConfig {
    u32 seed = 1337;
    i32 chunk_quads = 12;
    f32 quad_size = 2.0f;
    i32 stream_radius = 3;
    f32 height_scale = 13.5f;
    f32 water_level = 0.0f;
    bool has_water = true;
    ColorRGB water_shallow{ 56, 178, 198 };
    ColorRGB water_deep{ 20, 70, 128 };
    f32 water_alpha = 0.72f;
};

struct TerrainEdit {
    i32 gx = 0;
    i32 gz = 0;
    f32 height = 0.0f;
};

struct ChunkProp {
    u8 kind = 0; // 0 = pine_tree, 1 = rock
    Vec3 pos{};
    f32 rot_y = 0.0f;
    f32 scale = 1.0f;
};

struct TerrainChunk {
    bool active = false;
    bool dirty = false;
    i32 cx = 0;
    i32 cz = 0;
    f32 min_y = 0.0f;
    f32 max_y = 0.0f;

    f32* heights = nullptr;
    Mesh terrain_mesh{};
    Mesh water_mesh{};
    bool has_water_tris = false;

    ChunkProp props[CHUNK_MAX_PROPS]{};
    u32 prop_count = 0;
};

struct TerrainStats {
    u32 chunks_active = 0;
    u32 chunks_visible = 0;
    u32 chunks_culled = 0;
    u32 streamed_in_frame = 0;
    u32 streamed_out_frame = 0;
    u32 streamed_in_total = 0;
    u32 streamed_out_total = 0;
    i32 cam_cx = 0;
    i32 cam_cz = 0;
};

struct TerrainStreamer {
    TerrainConfig cfg{};
    TerrainChunk chunks[TERRAIN_MAX_CHUNKS]{};

    TerrainEdit* edits = nullptr;
    u32 edit_count = 0;

    TerrainStats stats{};
};

bool terrain_init(Arena* arena, TerrainStreamer* ts, const TerrainConfig& cfg);
void terrain_clear_edits(TerrainStreamer* ts);
bool terrain_set_edit(TerrainStreamer* ts, i32 gx, i32 gz, f32 height);
bool terrain_find_edit(const TerrainStreamer* ts, i32 gx, i32 gz, f32* out_height);

f32  terrain_sample_procedural(const TerrainConfig& cfg, f32 wx, f32 wz);
f32  terrain_get_grid_height(const TerrainStreamer* ts, i32 gx, i32 gz);
f32  terrain_sample_height(const TerrainStreamer* ts, f32 wx, f32 wz);

void terrain_update_streaming(TerrainStreamer* ts, Vec3 cam_pos, bool load_all_immediate);
void terrain_update_water_waves(TerrainStreamer* ts, f32 time_sec);
void terrain_mark_all_dirty(TerrainStreamer* ts);
void terrain_chunk_aabb(const TerrainStreamer* ts, const TerrainChunk& ch, AABB* out_aabb);

// Ferramentas de escultura (mode: 0 = raise/lower, 1 = flatten, 2 = smooth)
void terrain_apply_brush(TerrainStreamer* ts, Vec3 center, f32 radius, f32 strength, i32 mode, f32 flatten_y);
bool terrain_raycast(const TerrainStreamer* ts, Vec3 origin, Vec3 dir, f32 max_dist, Vec3* out_hit);