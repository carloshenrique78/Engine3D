#pragma once

#include "../core/types.h"
#include "../math/math3d.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include "terrain.h"

constexpr u32 WORLD_MAX_MESHES = 64;
constexpr u32 WORLD_MAX_ZONES = 8;
constexpr u32 ZONE_MAX_OBJECTS = 256;
constexpr u32 ZONE_MAX_PORTALS = 16;

struct Portal {
    char name[64]{};
    Vec3 pos{};          // Centro da base do portal na zona de origem
    f32 yaw = 0.0f;      // Direcao da normal frontal (aponta para quem se aproxima)
    f32 half_w = 1.1f;
    f32 height = 3.0f;
    ColorRGB frame_color{ 170, 150, 120 };

    char target_zone_name[64]{};
    i32 dst_zone = -1;
    Vec3 dst_pos{};
    f32 dst_yaw = 0.0f;
};

struct WorldZone {
    char name[64]{};
    bool is_exterior = false;
    Environment env{};

    SceneObject objects[ZONE_MAX_OBJECTS]{};
    u32 object_count = 0;

    Portal portals[ZONE_MAX_PORTALS]{};
    u32 portal_count = 0;
};

struct WorldRenderStats {
    RenderStats render{};
    u32 portals_visible = 0;
    u32 chunks_visible = 0;
    u32 chunks_culled = 0;
};

struct World {
    Arena* arena = nullptr;
    Camera camera{};
    i32 active_zone = 0;
    f32 time_sec = 0.0f;

    Mesh* meshes = nullptr;
    u32 mesh_count = 0;
    bool mesh_is_builtin[WORLD_MAX_MESHES]{};

    TerrainStreamer terrain{};

    WorldZone* zones = nullptr;
    u32 zone_count = 0;
};

bool world_load_from_str(Arena* arena, Str source, World* out_world);
bool world_load_from_file(Arena* arena, const char* path, World* out_world);
bool world_save_to_file(const World* world, const char* path);

i32  world_find_zone(const World* world, Str name);
void world_update(World* world, Vec3 prev_cam_pos, f32 dt);
WorldRenderStats world_render(World* world, Renderer3D* r, Framebuffer* fb, bool enable_fog, bool use_multithread);

// Helpers para calculo de portal (compartilhados entre renderizacao e travessia)
void portal_get_quad_corners(const Portal& p, Vec3 out_corners[4]);
Camera portal_transform_camera(const Portal& p, const Camera& cam);