#include "text_view.h"
#include <cstdio>
#include <cstdarg>
#include <algorithm>

struct TvWriter {
    char* buf = nullptr;
    size_t cap = 0;
    size_t len = 0;
};

static void tv_printf(TvWriter* w, const char* fmt, ...) {
    if (!w || !w->buf || w->len >= w->cap) return;
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(w->buf + w->len, w->cap - w->len, fmt, args);
    va_end(args);
    if (n > 0) {
        size_t add = static_cast<size_t>(n);
        if (w->len + add >= w->cap) w->len = w->cap - 1;
        else w->len += add;
    }
}

static char classify_cell_char(const Renderer3D* r, const Framebuffer* fb, i32 x0, i32 y0, i32 x1, i32 y1) {
    const u8* tags = renderer_tags_buffer(r);
    u32 counts[16]{};
    u64 luma_sum = 0;
    u32 total = 0;

    for (i32 y = y0; y < y1; ++y) {
        for (i32 x = x0; x < x1; ++x) {
            i32 idx = y * fb->width + x;
            u8 t = tags ? tags[idx] : static_cast<u8>(TAG_SKY);
            if (t < 16) counts[t]++;

            u32 c = fb->pixels[idx];
            u32 cr = (c >> 16) & 0xFF;
            u32 cg = (c >> 8)  & 0xFF;
            u32 cb = c & 0xFF;
            luma_sum += (cr * 30u + cg * 59u + cb * 11u) / 100u;
            total++;
        }
    }
    if (total == 0) return ' ';
    f32 avg_luma = static_cast<f32>(luma_sum) / static_cast<f32>(total);

    if (counts[TAG_GIZMO] >= 1) return 'X';
    if (counts[TAG_CHARACTER] >= 1) return '@';
    if (counts[TAG_SUN] >= 1) return '*';
    if (counts[TAG_INTERIOR] >= 2 || counts[TAG_PORTAL] >= 2) {
        return (counts[TAG_INTERIOR] >= counts[TAG_PORTAL]) ? '+' : 'P';
    }
    if (counts[TAG_OBJECT] >= std::max(2u, total / 6u)) {
        return (avg_luma > 180.0f) ? '$' : 'T';
    }

    u8 best_tag = TAG_SKY;
    u32 best_cnt = 0;
    for (u8 t = 0; t <= TAG_CHARACTER; ++t) {
        if (counts[t] > best_cnt) {
            best_cnt = counts[t];
            best_tag = t;
        }
    }

    switch (best_tag) {
        case TAG_SKY:          return (avg_luma > 165.0f) ? ' ' : '.';
        case TAG_CLOUD:        return '=';
        case TAG_SUN:          return '*';
        case TAG_TERRAIN_LOW:  return ',';
        case TAG_TERRAIN_MID:  return (avg_luma > 110.0f) ? '^' : ':';
        case TAG_TERRAIN_HIGH: return '#';
        case TAG_WATER:        return (avg_luma > 170.0f) ? '-' : '~';
        case TAG_OBJECT:       return 'T';
        case TAG_PORTAL:       return 'P';
        case TAG_INTERIOR:     return '+';
        case TAG_GIZMO:        return 'X';
        case TAG_CHARACTER:    return '@';
        default:               return '.';
    }
}

size_t text_view_render_world(
    const Renderer3D* r,
    const Framebuffer* fb,
    const World* world,
    const WorldRenderStats& stats,
    char* out_buf,
    size_t out_cap,
    const Character* character,
    const SpringArmCamera* spring_cam,
    const AudioSystem* audio
) {
    if (!r || !fb || !fb->pixels || !world || !out_buf || out_cap == 0) return 0;

    constexpr i32 COLS = 64;
    constexpr i32 ROWS = 20;

    TvWriter tw{ out_buf, out_cap, 0 };
    const char* zname = (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count))
        ? world->zones[world->active_zone].name : "?";

    tv_printf(&tw, "=== TEXT_VIEW (%dx%d -> %dx%d) ===\n", fb->width, fb->height, COLS, ROWS);
    tv_printf(&tw, "Zona: %s (%d) | Cam: (%.2f, %.2f, %.2f) yaw=%.2f pitch=%.2f\n",
              zname, world->active_zone,
              world->camera.pos.x, world->camera.pos.y, world->camera.pos.z,
              world->camera.yaw, world->camera.pitch);

    if (character) {
        f32 arm_dist = spring_cam ? spring_cam->current_dist : 0.0f;
        tv_printf(&tw, "Heroi: (%.2f, %.2f, %.2f) yaw=%.2f | Estado=%s | Chao=%s | SpringArm=%.2fm\n",
                  character->pos.x, character->pos.y, character->pos.z,
                  character->yaw, character_state_name(character->state),
                  character->grounded ? "SIM" : "NAO", arm_dist);
    }
    if (audio) {
        tv_printf(&tw, "Audio: %s | Musica=\"%s\" (compasso %d, batida %.1f) | Vozes SFX=%u Mus=%u | Pico=%.2f\n",
        audio->muted ? "MUDO" : "ATIVO",
        audio_active_track_name(audio),
        audio->stats.current_measure,
        audio->stats.current_beat,
        audio->stats.active_sfx_voices,
        audio->stats.active_music_voices,
        audio->stats.peak_level);
    }
    const TerrainStats& ts = world->terrain.stats;
    tv_printf(&tw, "Chunks: ativos=%u vis=%u culled=%u stream(+%u/-%u) | Portais vis=%u | Tris: %u/%u | Threads: %u\n",
              ts.chunks_active, stats.chunks_visible, stats.chunks_culled,
              ts.streamed_in_total, ts.streamed_out_total,
              stats.portals_visible, stats.render.triangles_drawn, stats.render.triangles_submitted,
              stats.render.threads_used);

    for (i32 row = 0; row < ROWS; ++row) {
        i32 y0 = (row * fb->height) / ROWS;
        i32 y1 = std::max(y0 + 1, ((row + 1) * fb->height) / ROWS);
        tv_printf(&tw, "|");
        for (i32 col = 0; col < COLS; ++col) {
            i32 x0 = (col * fb->width) / COLS;
            i32 x1 = std::max(x0 + 1, ((col + 1) * fb->width) / COLS);
            char ch = classify_cell_char(r, fb, x0, y0, x1, y1);
            if (tw.len + 2 < tw.cap) {
                tw.buf[tw.len++] = ch;
            }
        }
        tv_printf(&tw, "|\n");
    }

    tv_printf(&tw, "Legenda: [ ]/. ceu | = nuvem | * sol | ~ agua | ,:^# terreno | T obj | P portal | + interior | @ heroi\n");

    if (world->active_zone >= 0 && world->active_zone < static_cast<i32>(world->zone_count)) {
        const WorldZone& az = world->zones[world->active_zone];
        for (u32 pi = 0; pi < az.portal_count; ++pi) {
            const Portal& p = az.portals[pi];
            Vec3 center{ p.pos.x, p.pos.y + p.height * 0.5f, p.pos.z };
            f32 dist = vec3_length(vec3_sub(center, world->camera.pos));
            Vec3 sp{};
            bool in_front = renderer_project_point(world->camera, fb->width, fb->height, center, &sp);
            bool on_screen = in_front && sp.x >= 0 && sp.x < fb->width && sp.y >= 0 && sp.y < fb->height;
            tv_printf(&tw, "Portal \"%s\" -> \"%s\" | dist=%.1fm | tela=(%d,%d) %s\n",
                      p.name, p.target_zone_name, dist,
                      static_cast<i32>(sp.x), static_cast<i32>(sp.y),
                      on_screen ? "[ENQUADRADO]" : "[FORA]");
        }

        struct NearObj { u32 idx; f32 dist; i32 sx; i32 sy; };
        NearObj nearest[5]{};
        i32 ncount = 0;

        for (u32 oi = 0; oi < az.object_count; ++oi) {
            const SceneObject& o = az.objects[oi];
            if (!o.mesh) continue;
            f32 dist = vec3_length(vec3_sub(o.pos, world->camera.pos));
            Vec3 sp{};
            if (!renderer_project_point(world->camera, fb->width, fb->height, o.pos, &sp)) continue;
            if (sp.x < 0 || sp.x >= fb->width || sp.y < 0 || sp.y >= fb->height) continue;

            if (ncount < 5) {
                nearest[ncount++] = { oi, dist, static_cast<i32>(sp.x), static_cast<i32>(sp.y) };
            } else {
                i32 worst = 0;
                for (i32 k = 1; k < 5; ++k) {
                    if (nearest[k].dist > nearest[worst].dist) worst = k;
                }
                if (dist < nearest[worst].dist) {
                    nearest[worst] = { oi, dist, static_cast<i32>(sp.x), static_cast<i32>(sp.y) };
                }
            }
        }
        for (i32 i = 0; i < ncount; ++i) {
            const SceneObject& o = az.objects[nearest[i].idx];
            tv_printf(&tw, "Obj \"%s\" @ (%.1f, %.1f, %.1f) | dist=%.1fm | tela=(%d,%d)\n",
                      o.mesh->name, o.pos.x, o.pos.y, o.pos.z,
                      nearest[i].dist, nearest[i].sx, nearest[i].sy);
        }
    }

    if (tw.len < tw.cap) tw.buf[tw.len] = '\0';
    return tw.len;
}