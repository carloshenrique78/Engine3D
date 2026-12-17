#pragma once

#include "../core/types.h"
#include "../platform/platform.h"
#include "renderer.h"
#include "../world/world.h"
#include "../game/character.h"
#include "../audio/audio.h"

size_t text_view_render_world(
    const Renderer3D* r,
    const Framebuffer* fb,
    const World* world,
    const WorldRenderStats& stats,
    char* out_buf,
    size_t out_cap,
    const Character* character = nullptr,
    const SpringArmCamera* spring_cam = nullptr,
    const AudioSystem* audio = nullptr
);