#pragma once

#include "../core/types.h"
#include "../core/parser.h"
#include "../math/math3d.h"

enum PixelTag : u8 {
    TAG_SKY = 0,
    TAG_SUN,
    TAG_CLOUD,
    TAG_TERRAIN_LOW,
    TAG_TERRAIN_MID,
    TAG_TERRAIN_HIGH,
    TAG_WATER,
    TAG_OBJECT,
    TAG_PORTAL,
    TAG_INTERIOR,
    TAG_GIZMO,
    TAG_CHARACTER
};

struct ColorRGB {
    u8 r = 255;
    u8 g = 255;
    u8 b = 255;
};

struct TriFace {
    u32 i0 = 0, i1 = 0, i2 = 0;
    ColorRGB color{};
};

struct Mesh {
    char name[64]{};
    Vec3* vertices = nullptr;
    u32 vertex_count = 0;
    TriFace* faces = nullptr;
    u32 face_count = 0;
    Vec3 bounds_min{ -0.5f, -0.5f, -0.5f };
    Vec3 bounds_max{  0.5f,  0.5f,  0.5f };
};

struct SceneObject {
    const Mesh* mesh = nullptr;
    Vec3 pos{};
    Vec3 rot{};
    Vec3 scale{ 1.0f, 1.0f, 1.0f };
    ColorRGB tint{ 255, 255, 255 };
    f32 spin_y = 0.0f;
    bool solid = true;
};

struct Environment {
    ColorRGB sky_color{ 105, 160, 220 };
    ColorRGB horizon_color{ 175, 208, 235 };
    ColorRGB fog_color{ 155, 185, 215 };
    f32 fog_start = 15.0f;
    f32 fog_end = 50.0f;
    Vec3 sun_dir{ -0.5f, -0.8f, -0.3f };
    ColorRGB sun_color{ 255, 245, 225 };
    f32 ambient = 0.25f;
    bool sky_dome = false;
    f32 time_sec = 0.0f;
};

struct Camera {
    Vec3 pos{ 0.0f, 3.0f, 10.0f };
    f32 yaw = -PI32 * 0.5f;   // Olhando para -Z
    f32 pitch = -0.2f;
    f32 fov_deg = 60.0f;
    f32 z_near = 0.2f;
    f32 z_far = 80.0f;
};

struct Scene {
    Environment env{};
    Camera camera{};

    Mesh* meshes = nullptr;
    u32 mesh_count = 0;

    SceneObject* objects = nullptr;
    u32 object_count = 0;
};

// Primitivas procedurais
Mesh mesh_create_box(Arena* arena, const char* name);
Mesh mesh_create_ground_grid(Arena* arena, const char* name, i32 tiles_per_side);
Mesh mesh_create_rock(Arena* arena, const char* name);
Mesh mesh_create_sphere(Arena* arena, const char* name, i32 segments = 10);
void mesh_recompute_bounds(Mesh* m);
void register_builtin_meshes(Arena* arena, Mesh* meshes, u32* mesh_count, u32 max_meshes);
const Mesh* find_mesh_by_name(const Mesh* meshes, u32 count, Str name);

// Helpers de parsing compartilhados entre Scene e World
bool parse_rgb(Lexer* lex, ColorRGB* out);
bool parse_vec3(Lexer* lex, Vec3* out);
bool parse_environment_block(Lexer* lex, Environment* out_env);
bool parse_camera_block(Lexer* lex, Camera* out_cam, Vec3* out_target, bool* out_has_target);
bool parse_mesh_block(Arena* arena, Lexer* lex, Mesh* out_mesh);
bool parse_object_block(Lexer* lex, const Mesh* meshes, u32 mesh_count, SceneObject* out_obj);

// Carregador de cena completa a partir de texto
bool scene_load_from_str(Arena* arena, Str source, Scene* out_scene);
bool scene_load_from_file(Arena* arena, const char* path, Scene* out_scene);