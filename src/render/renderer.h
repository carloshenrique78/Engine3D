#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "mesh.h"

struct RenderStats {
    u32 triangles_submitted = 0;
    u32 triangles_drawn = 0;
    u32 threads_used = 1;
};

struct RenderPassConfig {
    Environment env{};
    Camera camera{};
    bool enable_fog = true;
    bool clear_frame = true;
    u8 required_stencil = 0; // 0 = ignora stencil; >0 = desenha apenas onde stencil == required_stencil
    i32 clip_x0 = 0;
    i32 clip_y0 = 0;
    i32 clip_x1 = 0;         // Se <= clip_x0, usa largura inteira do framebuffer
    i32 clip_y1 = 0;         // Se <= clip_y0, usa altura inteira do framebuffer
};

struct PortalRect {
    bool visible = false;
    i32 x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

struct Renderer3D;

// Cria o renderer alocando Z-Buffer, stencil de portais, tags textuais, listas de tiles e pool de threads
Renderer3D* renderer_create(Arena* arena, i32 width, i32 height, u32 requested_threads = 0);
void renderer_destroy(Renderer3D* r);

u32 renderer_thread_count(const Renderer3D* r);
const f32* renderer_depth_buffer(const Renderer3D* r);
const u8*  renderer_tags_buffer(const Renderer3D* r);

// API de passes (usada por cena simples e pelo mundo com portais/agua)
void renderer_begin_pass(Renderer3D* r, Framebuffer* fb, const RenderPassConfig& cfg);
void renderer_submit_mesh(
    Renderer3D* r,
    const Mesh* mesh,
    const Mat4& model,
    ColorRGB tint,
    f32 alpha = 1.0f,
    PixelTag tag = TAG_OBJECT,
    bool auto_terrain_tag = false,
    bool double_sided = false
);
RenderStats renderer_end_pass(Renderer3D* r, bool use_multithread);

// Estampa uma abertura de portal no stencil e prepara a cor de fundo/ceu da zona de destino
PortalRect renderer_stamp_portal(
    Renderer3D* r,
    Framebuffer* fb,
    const Camera& current_cam,
    const Vec3 corners_world[4],
    u8 portal_stencil_id,
    const Environment& target_env,
    const Camera& target_cam
);

// Utilitarios de frustum, projecao e raycasting de tela (usados por chunks e editor)
Mat4 renderer_view_proj(const Camera& cam, i32 width, i32 height);
bool renderer_aabb_in_frustum(const Mat4& vp, Vec3 bmin, Vec3 bmax);
bool renderer_project_point(const Camera& cam, i32 width, i32 height, Vec3 world_pos, Vec3* out_screen_xyz);
void renderer_screen_ray(const Camera& cam, i32 width, i32 height, f32 sx, f32 sy, Vec3* out_origin, Vec3* out_dir);

// Renderiza uma cena simples (Fase 2) em um unico passe
RenderStats renderer_draw_scene(Renderer3D* r, Framebuffer* fb, const Scene* scene, bool enable_fog, bool use_multithread);