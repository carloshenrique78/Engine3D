#include "terrain.h"
#include <cmath>
#include <cstring>
#include <algorithm>

static inline u32 hash2d(i32 x, i32 z, u32 seed) {
    u32 h = static_cast<u32>(x) * 374761393u + static_cast<u32>(z) * 668265263u + seed * 1442695041u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static inline f32 hash2d_01(i32 x, i32 z, u32 seed) {
    return static_cast<f32>(hash2d(x, z, seed) & 0xFFFFu) / 65535.0f;
}

static inline f32 smoothstepf(f32 t) {
    return t * t * (3.0f - 2.0f * t);
}

static f32 value_noise_2d(f32 x, f32 z, u32 seed) {
    i32 ix = static_cast<i32>(std::floor(x));
    i32 iz = static_cast<i32>(std::floor(z));
    f32 fx = smoothstepf(x - static_cast<f32>(ix));
    f32 fz = smoothstepf(z - static_cast<f32>(iz));

    f32 v00 = hash2d_01(ix,     iz,     seed);
    f32 v10 = hash2d_01(ix + 1, iz,     seed);
    f32 v01 = hash2d_01(ix,     iz + 1, seed);
    f32 v11 = hash2d_01(ix + 1, iz + 1, seed);

    f32 nx0 = lerpf(v00, v10, fx);
    f32 nx1 = lerpf(v01, v11, fx);
    return lerpf(nx0, nx1, fz);
}

static f32 fbm_2d(f32 x, f32 z, u32 seed) {
    f32 sum = 0.0f;
    f32 amp = 0.55f;
    f32 freq = 1.0f;
    for (i32 oct = 0; oct < 4; ++oct) {
        sum += amp * (value_noise_2d(x * freq, z * freq, seed + static_cast<u32>(oct) * 97u) * 2.0f - 1.0f);
        freq *= 2.05f;
        amp *= 0.48f;
    }
    return sum;
}

f32 terrain_sample_procedural(const TerrainConfig& cfg, f32 wx, f32 wz) {
    // Relevo base em multiplas oitavas
    f32 n = fbm_2d(wx * 0.024f, wz * 0.024f, cfg.seed);
    f32 ridge = 1.0f - std::fabs(fbm_2d(wx * 0.012f + 17.3f, wz * 0.012f - 9.1f, cfg.seed + 777u));
    ridge = ridge * ridge;

    f32 h = n * (cfg.height_scale * 0.55f) + ridge * (cfg.height_scale * 0.45f) - 1.4f;

    // Bacia de lago natural a sudoeste/frente da area inicial para evidenciar agua translucida
    f32 lake_dx = (wx + 8.0f) / 14.0f;
    f32 lake_dz = (wz - 7.0f) / 11.0f;
    f32 lake_d2 = lake_dx * lake_dx + lake_dz * lake_dz;
    if (lake_d2 < 2.2f) {
        f32 basin = std::exp(-lake_d2 * 1.45f);
        h = lerpf(h, cfg.water_level - 2.6f, basin * 0.92f);
    }

    // Plato suave ao redor do santuario inicial (0, -6) para o portal apoiar firme no chao
    f32 pad_dx = wx - 0.0f;
    f32 pad_dz = wz + 6.0f;
    f32 pad_d = std::sqrt(pad_dx * pad_dx + pad_dz * pad_dz);
    if (pad_d < 9.0f) {
        f32 t = clampf((9.0f - pad_d) / 5.0f, 0.0f, 1.0f);
        h = lerpf(h, 1.0f, smoothstepf(t));
    }

    return h;
}

bool terrain_init(Arena* arena, TerrainStreamer* ts, const TerrainConfig& cfg) {
    if (!arena || !ts) return false;
    *ts = TerrainStreamer{};
    ts->cfg = cfg;
    if (ts->cfg.chunk_quads < 4) ts->cfg.chunk_quads = 4;
    if (ts->cfg.chunk_quads > 24) ts->cfg.chunk_quads = 24;
    if (ts->cfg.quad_size < 0.5f) ts->cfg.quad_size = 0.5f;
    if (ts->cfg.stream_radius < 1) ts->cfg.stream_radius = 1;
    if (ts->cfg.stream_radius > 5) ts->cfg.stream_radius = 5;

    ts->edits = arena_push_array<TerrainEdit>(arena, TERRAIN_MAX_EDITS);
    if (!ts->edits) return false;

    i32 n = ts->cfg.chunk_quads;
    u32 vcount = static_cast<u32>((n + 1) * (n + 1));
    u32 fcount = static_cast<u32>(n * n * 2);

    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        TerrainChunk& ch = ts->chunks[i];
        ch.heights = arena_push_array<f32>(arena, vcount);

        ch.terrain_mesh.vertex_count = vcount;
        ch.terrain_mesh.vertices = arena_push_array<Vec3>(arena, vcount);
        ch.terrain_mesh.face_count = fcount;
        ch.terrain_mesh.faces = arena_push_array<TriFace>(arena, fcount);

        ch.water_mesh.vertex_count = vcount;
        ch.water_mesh.vertices = arena_push_array<Vec3>(arena, vcount);
        ch.water_mesh.face_count = 0; // Preenchido apenas quando ha agua abaixo do nivel
        ch.water_mesh.faces = arena_push_array<TriFace>(arena, fcount);

        if (!ch.heights || !ch.terrain_mesh.vertices || !ch.terrain_mesh.faces ||
            !ch.water_mesh.vertices || !ch.water_mesh.faces) {
            return false;
        }
        std::snprintf(ch.terrain_mesh.name, sizeof(ch.terrain_mesh.name), "chunk_%d", i);
        std::snprintf(ch.water_mesh.name, sizeof(ch.water_mesh.name), "water_%d", i);
    }
    return true;
}

void terrain_clear_edits(TerrainStreamer* ts) {
    if (!ts) return;
    ts->edit_count = 0;
    terrain_mark_all_dirty(ts);
}

bool terrain_find_edit(const TerrainStreamer* ts, i32 gx, i32 gz, f32* out_height) {
    if (!ts || !ts->edits) return false;
    for (u32 i = 0; i < ts->edit_count; ++i) {
        if (ts->edits[i].gx == gx && ts->edits[i].gz == gz) {
            if (out_height) *out_height = ts->edits[i].height;
            return true;
        }
    }
    return false;
}

bool terrain_set_edit(TerrainStreamer* ts, i32 gx, i32 gz, f32 height) {
    if (!ts || !ts->edits) return false;
    bool updated = false;
    for (u32 i = 0; i < ts->edit_count; ++i) {
        if (ts->edits[i].gx == gx && ts->edits[i].gz == gz) {
            ts->edits[i].height = height;
            updated = true;
            break;
        }
    }
    if (!updated) {
        if (ts->edit_count >= TERRAIN_MAX_EDITS) return false;
        ts->edits[ts->edit_count++] = TerrainEdit{ gx, gz, height };
    }

    // Marca como sujos todos os chunks carregados que tocam o vertice global (gx, gz)
    i32 n = ts->cfg.chunk_quads;
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        TerrainChunk& ch = ts->chunks[i];
        if (!ch.active) continue;
        i32 gx0 = ch.cx * n;
        i32 gz0 = ch.cz * n;
        if (gx >= gx0 && gx <= gx0 + n && gz >= gz0 && gz <= gz0 + n) {
            ch.dirty = true;
        }
    }
    return true;
}

f32 terrain_get_grid_height(const TerrainStreamer* ts, i32 gx, i32 gz) {
    f32 edited = 0.0f;
    if (terrain_find_edit(ts, gx, gz, &edited)) return edited;
    f32 wx = static_cast<f32>(gx) * ts->cfg.quad_size;
    f32 wz = static_cast<f32>(gz) * ts->cfg.quad_size;
    return terrain_sample_procedural(ts->cfg, wx, wz);
}

static ColorRGB terrain_biome_color(const TerrainConfig& cfg, f32 avg_y, f32 slope_y, bool alt) {
    ColorRGB c{};
    f32 rel_water = avg_y - cfg.water_level;
    if (rel_water < -0.5f) {
        c = { 96, 112, 92 }; // Fundo submerso
    } else if (rel_water < 0.7f) {
        c = { 210, 192, 140 }; // Areia da margem
    } else if (slope_y < 0.74f) {
        c = { 132, 128, 120 }; // Encosta rochosa
    } else if (avg_y > 6.8f) {
        c = { 236, 240, 246 }; // Neve nos picos
    } else if (avg_y > 4.2f) {
        c = { 96, 126, 78 };   // Prado alpino
    } else {
        c = { 74, 142, 66 };   // Grama verdejante
    }

    if (alt) {
        c.r = static_cast<u8>(c.r > 6 ? c.r - 6 : 0);
        c.g = static_cast<u8>(c.g > 4 ? c.g - 4 : 0);
        c.b = static_cast<u8>(c.b > 4 ? c.b - 4 : 0);
    }
    return c;
}

static void rebuild_chunk_geometry(TerrainStreamer* ts, TerrainChunk* ch, bool regenerate_props) {
    const TerrainConfig& cfg = ts->cfg;
    i32 n = cfg.chunk_quads;
    i32 vrow = n + 1;

    ch->min_y = 1e9f;
    ch->max_y = -1e9f;

    i32 gx0 = ch->cx * n;
    i32 gz0 = ch->cz * n;

    for (i32 lz = 0; lz <= n; ++lz) {
        for (i32 lx = 0; lx <= n; ++lx) {
            i32 gx = gx0 + lx;
            i32 gz = gz0 + lz;
            f32 h = terrain_get_grid_height(ts, gx, gz);
            u32 idx = static_cast<u32>(lz * vrow + lx);
            ch->heights[idx] = h;
            ch->terrain_mesh.vertices[idx] = {
                static_cast<f32>(gx) * cfg.quad_size,
                h,
                static_cast<f32>(gz) * cfg.quad_size
            };
            ch->water_mesh.vertices[idx] = {
                static_cast<f32>(gx) * cfg.quad_size,
                cfg.water_level,
                static_cast<f32>(gz) * cfg.quad_size
            };
            if (h < ch->min_y) ch->min_y = h;
            if (h > ch->max_y) ch->max_y = h;
        }
    }

    u32 tf = 0;
    u32 wf = 0;
    for (i32 lz = 0; lz < n; ++lz) {
        for (i32 lx = 0; lx < n; ++lx) {
            u32 i00 = static_cast<u32>(lz * vrow + lx);
            u32 i10 = i00 + 1;
            u32 i01 = i00 + static_cast<u32>(vrow);
            u32 i11 = i01 + 1;

            const Vec3& p00 = ch->terrain_mesh.vertices[i00];
            const Vec3& p10 = ch->terrain_mesh.vertices[i10];
            const Vec3& p01 = ch->terrain_mesh.vertices[i01];
            const Vec3& p11 = ch->terrain_mesh.vertices[i11];

            Vec3 n1 = vec3_normalize(vec3_cross(vec3_sub(p01, p00), vec3_sub(p11, p00)));
            Vec3 n2 = vec3_normalize(vec3_cross(vec3_sub(p11, p00), vec3_sub(p10, p00)));
            f32 avg_y1 = (p00.y + p01.y + p11.y) * (1.0f / 3.0f);
            f32 avg_y2 = (p00.y + p11.y + p10.y) * (1.0f / 3.0f);

            bool alt = ((lx + lz) & 1) != 0;
            ch->terrain_mesh.faces[tf++] = { i00, i01, i11, terrain_biome_color(cfg, avg_y1, n1.y, alt) };
            ch->terrain_mesh.faces[tf++] = { i00, i11, i10, terrain_biome_color(cfg, avg_y2, n2.y, !alt) };

            if (cfg.has_water) {
                f32 min_quad_h = std::min({ p00.y, p10.y, p01.y, p11.y });
                if (min_quad_h < cfg.water_level + 0.45f) {
                    f32 depth = clampf((cfg.water_level - min_quad_h) * 0.35f, 0.0f, 1.0f);
                    ColorRGB wc{
                        static_cast<u8>(lerpf(static_cast<f32>(cfg.water_shallow.r), static_cast<f32>(cfg.water_deep.r), depth)),
                        static_cast<u8>(lerpf(static_cast<f32>(cfg.water_shallow.g), static_cast<f32>(cfg.water_deep.g), depth)),
                        static_cast<u8>(lerpf(static_cast<f32>(cfg.water_shallow.b), static_cast<f32>(cfg.water_deep.b), depth))
                    };
                    ch->water_mesh.faces[wf++] = { i00, i01, i11, wc };
                    ch->water_mesh.faces[wf++] = { i00, i11, i10, wc };
                }
            }
        }
    }
    ch->terrain_mesh.face_count = tf;
    ch->water_mesh.face_count = wf;
    ch->has_water_tris = (wf > 0);
    ch->dirty = false;

    if (regenerate_props) {
        ch->prop_count = 0;
        u32 base_h = hash2d(ch->cx, ch->cz, cfg.seed ^ 0x5A17u);
        u32 candidates = 3 + (base_h % 4);
        f32 span = static_cast<f32>(n) * cfg.quad_size;

        for (u32 i = 0; i < candidates && ch->prop_count < CHUNK_MAX_PROPS; ++i) {
            u32 ph = hash2d(ch->cx * 31 + static_cast<i32>(i), ch->cz * 17 + static_cast<i32>(i * 7), cfg.seed + 91u);
            f32 fx = static_cast<f32>(ph & 0xFFu) / 255.0f;
            f32 fz = static_cast<f32>((ph >> 8) & 0xFFu) / 255.0f;
            f32 wx = static_cast<f32>(ch->cx) * span + (0.1f + 0.8f * fx) * span;
            f32 wz = static_cast<f32>(ch->cz) * span + (0.1f + 0.8f * fz) * span;

            // Mantem a clareira central do portal/santuario desobstruida
            f32 dist_shrine = std::sqrt(wx * wx + (wz + 6.0f) * (wz + 6.0f));
            if (dist_shrine < 9.5f) continue;

            f32 wy = terrain_sample_height(ts, wx, wz);
            if (wy < cfg.water_level + 0.55f || wy > 5.8f) continue;

            ChunkProp prop{};
            prop.kind = ((ph >> 16) % 4 == 0) ? 1 : 0; // 75% pinheiro, 25% rocha
            prop.pos = { wx, wy - 0.05f, wz };
            prop.rot_y = static_cast<f32>((ph >> 20) & 0xFFu) / 255.0f * (2.0f * PI32);
            prop.scale = 0.85f + static_cast<f32>((ph >> 24) & 0x3Fu) / 63.0f * 0.65f;
            ch->props[ch->prop_count++] = prop;
        }
    }
}

static const TerrainChunk* find_chunk(const TerrainStreamer* ts, i32 cx, i32 cz) {
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        if (ts->chunks[i].active && ts->chunks[i].cx == cx && ts->chunks[i].cz == cz) {
            return &ts->chunks[i];
        }
    }
    return nullptr;
}

f32 terrain_sample_height(const TerrainStreamer* ts, f32 wx, f32 wz) {
    if (!ts) return 0.0f;
    f32 q = ts->cfg.quad_size;
    f32 gx_f = wx / q;
    f32 gz_f = wz / q;
    i32 gx = static_cast<i32>(std::floor(gx_f));
    i32 gz = static_cast<i32>(std::floor(gz_f));
    f32 fx = gx_f - static_cast<f32>(gx);
    f32 fz = gz_f - static_cast<f32>(gz);

    i32 n = ts->cfg.chunk_quads;
    i32 cx = static_cast<i32>(std::floor(static_cast<f32>(gx) / static_cast<f32>(n)));
    i32 cz = static_cast<i32>(std::floor(static_cast<f32>(gz) / static_cast<f32>(n)));
    const TerrainChunk* ch = find_chunk(ts, cx, cz);

    f32 h00, h10, h01, h11;
    if (ch) {
        i32 lx = gx - cx * n;
        i32 lz = gz - cz * n;
        i32 vrow = n + 1;
        h00 = ch->heights[lz * vrow + lx];
        h10 = ch->heights[lz * vrow + lx + 1];
        h01 = ch->heights[(lz + 1) * vrow + lx];
        h11 = ch->heights[(lz + 1) * vrow + lx + 1];
    } else {
        h00 = terrain_get_grid_height(ts, gx,     gz);
        h10 = terrain_get_grid_height(ts, gx + 1, gz);
        h01 = terrain_get_grid_height(ts, gx,     gz + 1);
        h11 = terrain_get_grid_height(ts, gx + 1, gz + 1);
    }

    return lerpf(lerpf(h00, h10, fx), lerpf(h01, h11, fx), fz);
}

void terrain_update_streaming(TerrainStreamer* ts, Vec3 cam_pos, bool load_all_immediate) {
    if (!ts) return;
    f32 chunk_span = static_cast<f32>(ts->cfg.chunk_quads) * ts->cfg.quad_size;
    i32 cam_cx = static_cast<i32>(std::floor(cam_pos.x / chunk_span));
    i32 cam_cz = static_cast<i32>(std::floor(cam_pos.z / chunk_span));

    ts->stats.cam_cx = cam_cx;
    ts->stats.cam_cz = cam_cz;
    ts->stats.streamed_in_frame = 0;
    ts->stats.streamed_out_frame = 0;

    i32 unload_r = ts->cfg.stream_radius + 1; // Histerese de 1 chunk evita thrashing na borda

    // 1. Descarrega chunks distantes
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        TerrainChunk& ch = ts->chunks[i];
        if (!ch.active) continue;
        i32 dx = std::abs(ch.cx - cam_cx);
        i32 dz = std::abs(ch.cz - cam_cz);
        if (std::max(dx, dz) > unload_r) {
            ch.active = false;
            ch.dirty = false;
            ts->stats.streamed_out_frame++;
            ts->stats.streamed_out_total++;
        }
    }

    // 2. Carrega chunks necessarios ao redor da camera (priorizando os mais proximos)
    i32 load_budget = load_all_immediate ? TERRAIN_MAX_CHUNKS : 8;
    for (i32 r = 0; r <= ts->cfg.stream_radius && load_budget > 0; ++r) {
        for (i32 dz = -r; dz <= r && load_budget > 0; ++dz) {
            for (i32 dx = -r; dx <= r && load_budget > 0; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != r) continue;
                i32 cx = cam_cx + dx;
                i32 cz = cam_cz + dz;
                if (find_chunk(ts, cx, cz)) continue;

                for (i32 s = 0; s < TERRAIN_MAX_CHUNKS; ++s) {
                    if (!ts->chunks[s].active) {
                        TerrainChunk& slot = ts->chunks[s];
                        slot.active = true;
                        slot.cx = cx;
                        slot.cz = cz;
                        rebuild_chunk_geometry(ts, &slot, true);
                        ts->stats.streamed_in_frame++;
                        ts->stats.streamed_in_total++;
                        load_budget--;
                        break;
                    }
                }
            }
        }
    }

    // 3. Reconstroi chunks marcados como dirty pelo editor e contabiliza ativos
    u32 active_count = 0;
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        TerrainChunk& ch = ts->chunks[i];
        if (!ch.active) continue;
        active_count++;
        if (ch.dirty) {
            rebuild_chunk_geometry(ts, &ch, false);
        }
    }
    ts->stats.chunks_active = active_count;
}

void terrain_update_water_waves(TerrainStreamer* ts, f32 time_sec) {
    if (!ts || !ts->cfg.has_water) return;
    i32 n = ts->cfg.chunk_quads;
    i32 vrow = n + 1;
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        TerrainChunk& ch = ts->chunks[i];
        if (!ch.active || !ch.has_water_tris) continue;
        for (i32 lz = 0; lz <= n; ++lz) {
            for (i32 lx = 0; lx <= n; ++lx) {
                u32 idx = static_cast<u32>(lz * vrow + lx);
                Vec3& v = ch.water_mesh.vertices[idx];
                v.y = ts->cfg.water_level
                    + 0.08f * std::sin(v.x * 0.65f + time_sec * 2.2f)
                    + 0.06f * std::cos(v.z * 0.80f + time_sec * 1.7f);
            }
        }
    }
}

void terrain_mark_all_dirty(TerrainStreamer* ts) {
    if (!ts) return;
    for (i32 i = 0; i < TERRAIN_MAX_CHUNKS; ++i) {
        if (ts->chunks[i].active) ts->chunks[i].dirty = true;
    }
}

void terrain_chunk_aabb(const TerrainStreamer* ts, const TerrainChunk& ch, AABB* out_aabb) {
    f32 span = static_cast<f32>(ts->cfg.chunk_quads) * ts->cfg.quad_size;
    f32 x0 = static_cast<f32>(ch.cx) * span;
    f32 z0 = static_cast<f32>(ch.cz) * span;
    f32 min_y = ch.min_y;
    f32 max_y = ch.max_y;
    if (ts->cfg.has_water && ch.has_water_tris) {
        if (ts->cfg.water_level - 0.2f < min_y) min_y = ts->cfg.water_level - 0.2f;
        if (ts->cfg.water_level + 0.2f > max_y) max_y = ts->cfg.water_level + 0.2f;
    }
    out_aabb->min = { x0, min_y - 0.1f, z0 };
    out_aabb->max = { x0 + span, max_y + 0.1f, z0 + span };
}

void terrain_apply_brush(TerrainStreamer* ts, Vec3 center, f32 radius, f32 strength, i32 mode, f32 flatten_y) {
    if (!ts || radius <= 0.1f) return;
    f32 q = ts->cfg.quad_size;
    i32 gx_min = static_cast<i32>(std::floor((center.x - radius) / q));
    i32 gx_max = static_cast<i32>(std::ceil((center.x + radius) / q));
    i32 gz_min = static_cast<i32>(std::floor((center.z - radius) / q));
    i32 gz_max = static_cast<i32>(std::ceil((center.z + radius) / q));

    for (i32 gz = gz_min; gz <= gz_max; ++gz) {
        for (i32 gx = gx_min; gx <= gx_max; ++gx) {
            f32 wx = static_cast<f32>(gx) * q;
            f32 wz = static_cast<f32>(gz) * q;
            f32 dx = wx - center.x;
            f32 dz = wz - center.z;
            f32 dist = std::sqrt(dx * dx + dz * dz);
            if (dist > radius) continue;

            f32 falloff = smoothstepf(1.0f - dist / radius);
            f32 cur = terrain_get_grid_height(ts, gx, gz);
            f32 next_h = cur;

            if (mode == 0) {
                next_h = cur + strength * falloff;
            } else if (mode == 1) {
                f32 t = clampf(std::fabs(strength) * falloff, 0.0f, 1.0f);
                next_h = lerpf(cur, flatten_y, t);
            } else if (mode == 2) {
                f32 avg = 0.25f * (
                    terrain_get_grid_height(ts, gx - 1, gz) +
                    terrain_get_grid_height(ts, gx + 1, gz) +
                    terrain_get_grid_height(ts, gx, gz - 1) +
                    terrain_get_grid_height(ts, gx, gz + 1)
                );
                f32 t = clampf(std::fabs(strength) * falloff, 0.0f, 1.0f);
                next_h = lerpf(cur, avg, t);
            }
            terrain_set_edit(ts, gx, gz, clampf(next_h, -12.0f, 32.0f));
        }
    }
}

bool terrain_raycast(const TerrainStreamer* ts, Vec3 origin, Vec3 dir, f32 max_dist, Vec3* out_hit) {
    if (!ts) return false;
    Vec3 d = vec3_normalize(dir);
    const f32 step = 0.45f;
    f32 prev_t = 0.0f;
    f32 prev_diff = origin.y - terrain_sample_height(ts, origin.x, origin.z);
    if (prev_diff <= 0.0f) {
        if (out_hit) *out_hit = origin;
        return true;
    }

    for (f32 t = step; t <= max_dist; t += step) {
        Vec3 p = vec3_add(origin, vec3_mul(d, t));
        f32 h = terrain_sample_height(ts, p.x, p.z);
        f32 diff = p.y - h;
        if (diff <= 0.0f) {
            // Refinamento binario entre prev_t e t
            f32 lo = prev_t, hi = t;
            for (i32 it = 0; it < 6; ++it) {
                f32 mid = 0.5f * (lo + hi);
                Vec3 mp = vec3_add(origin, vec3_mul(d, mid));
                if (mp.y - terrain_sample_height(ts, mp.x, mp.z) <= 0.0f) hi = mid;
                else lo = mid;
            }
            Vec3 hit = vec3_add(origin, vec3_mul(d, 0.5f * (lo + hi)));
            hit.y = terrain_sample_height(ts, hit.x, hit.z);
            if (out_hit) *out_hit = hit;
            return true;
        }
        prev_t = t;
        prev_diff = diff;
    }
    return false;
}