#pragma once

#include "../core/types.h"
#include "../math/math3d.h"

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
};

struct SceneObject {
    const Mesh* mesh = nullptr;
    Vec3 pos{};
    Vec3 rot{};
    Vec3 scale{ 1.0f, 1.0f, 1.0f };
    ColorRGB tint{ 255, 255, 255 };
    f32 spin_y = 0.0f;
};

struct Environment {
    ColorRGB sky_color{ 105, 160, 220 };
    ColorRGB fog_color{ 155, 185, 215 };
    f32 fog_start = 15.0f;
    f32 fog_end = 50.0f;
    Vec3 sun_dir{ -0.5f, -0.8f, -0.3f };
    ColorRGB sun_color{ 255, 245, 225 };
    f32 ambient = 0.25f;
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

// Carregador de cena completa a partir de texto
bool scene_load_from_str(Arena* arena, Str source, Scene* out_scene);
bool scene_load_from_file(Arena* arena, const char* path, Scene* out_scene);