#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "../render/renderer.h"
#include "../world/world.h"

// Gera espelho textual paralelo (ASCII semantico + telemetria) diretamente do framebuffer e tags reais
size_t text_view_render_world(
    const Renderer3D* r,
    const Framebuffer* fb,
    const World* world,
    const WorldRenderStats& stats,
    char* out_buf,
    size_t out_cap
);