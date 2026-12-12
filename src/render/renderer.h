#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "mesh.h"

struct RenderStats {
    u32 triangles_submitted = 0;
    u32 triangles_drawn = 0;
    u32 threads_used = 1;
};

struct Renderer3D;

// Cria o renderer alocando Z-Buffer, listas de tiles e pool de worker threads
Renderer3D* renderer_create(Arena* arena, i32 width, i32 height, u32 requested_threads = 0);
void renderer_destroy(Renderer3D* r);

u32 renderer_thread_count(const Renderer3D* r);
const f32* renderer_depth_buffer(const Renderer3D* r);

// Renderiza a cena inteira no Framebuffer (multithread por tiles se use_multithread = true)
RenderStats renderer_draw_scene(Renderer3D* r, Framebuffer* fb, const Scene* scene, bool enable_fog, bool use_multithread);