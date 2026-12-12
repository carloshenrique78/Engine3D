#include "renderer.h"
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <algorithm>
#include <cmath>

constexpr i32 TILE_SIZE = 32;
constexpr u32 MAX_SCREEN_TRIS = 32768;
constexpr u32 MAX_TRIS_PER_TILE = 2048;
constexpr u32 MAX_WORKER_THREADS = 15; // 15 workers + 1 main = ate 16 threads

struct ScreenVertex {
    f32 x = 0.0f;     // Coordenada X na tela [0, width]
    f32 y = 0.0f;     // Coordenada Y na tela [0, height]
    f32 z_ndc = 0.0f; // Profundidade normalizada [0, 1] para Z-Buffer
    f32 inv_w = 1.0f; // 1 / w_clip (profundidade linear inversa para neblina)
};

struct ScreenTri {
    ScreenVertex v0{}, v1{}, v2{};
    f32 area = 0.0f;
    f32 inv_area = 0.0f;
    // Cor ja iluminada (antes da neblina), em ponto flutuante [0..255]
    f32 lit_r = 0.0f;
    f32 lit_g = 0.0f;
    f32 lit_b = 0.0f;
};

struct TileBin {
    u32 tri_indices[MAX_TRIS_PER_TILE]{};
    u32 count = 0;
};

struct Renderer3D {
    i32 width = 0;
    i32 height = 0;
    f32* zbuffer = nullptr;

    ScreenTri* tris = nullptr;
    u32 tri_count = 0;

    i32 tiles_x = 0;
    i32 tiles_y = 0;
    i32 tile_count = 0;
    TileBin* tiles = nullptr;

    // Parametros do frame atual compartilhados entre threads
    Framebuffer* active_fb = nullptr;
    Environment active_env{};
    bool active_fog = true;

    // Pool de threads para rasterizacao paralela de tiles
    std::thread workers[MAX_WORKER_THREADS]{};
    u32 worker_count = 0;
    std::mutex mtx{};
    std::condition_variable cv_start{};
    std::condition_variable cv_done{};
    u64 job_generation = 0;
    u32 workers_finished = 0;
    bool stop_workers = false;
    std::atomic<i32> next_tile_idx{ 0 };
};

static inline f32 edge_fn(f32 ax, f32 ay, f32 bx, f32 by, f32 px, f32 py) {
    return (px - ax) * (by - ay) - (py - ay) * (bx - ax);
}

static void rasterize_single_tile(Renderer3D* r, i32 tile_idx) {
    i32 tx = tile_idx % r->tiles_x;
    i32 ty = tile_idx / r->tiles_x;

    i32 x0 = tx * TILE_SIZE;
    i32 y0 = ty * TILE_SIZE;
    i32 x1 = std::min(x0 + TILE_SIZE, r->width);
    i32 y1 = std::min(y0 + TILE_SIZE, r->height);

    u32 sky_packed = rgb_pack(r->active_env.sky_color.r, r->active_env.sky_color.g, r->active_env.sky_color.b);

    // Limpa cor e Z-Buffer apenas deste tile (100% local no cache L1/L2 do nucleo)
    for (i32 y = y0; y < y1; ++y) {
        u32* color_row = r->active_fb->pixels + y * r->width;
        f32* depth_row = r->zbuffer + y * r->width;
        for (i32 x = x0; x < x1; ++x) {
            color_row[x] = sky_packed;
            depth_row[x] = 1.0f;
        }
    }

    const TileBin& bin = r->tiles[tile_idx];
    if (bin.count == 0) return;

    f32 fog_start = r->active_env.fog_start;
    f32 fog_range = r->active_env.fog_end - fog_start;
    f32 inv_fog_range = fog_range > 1e-4f ? (1.0f / fog_range) : 0.0f;
    f32 fog_r = static_cast<f32>(r->active_env.fog_color.r);
    f32 fog_g = static_cast<f32>(r->active_env.fog_color.g);
    f32 fog_b = static_cast<f32>(r->active_env.fog_color.b);
    bool do_fog = r->active_fog && (fog_range > 1e-4f);

    for (u32 i = 0; i < bin.count; ++i) {
        const ScreenTri& tri = r->tris[bin.tri_indices[i]];

        // Bounding box do triangulo recortado ao retangulo do tile
        i32 min_x = std::max(x0, static_cast<i32>(std::floor(std::min({ tri.v0.x, tri.v1.x, tri.v2.x }))));
        i32 max_x = std::min(x1 - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.x, tri.v1.x, tri.v2.x }))));
        i32 min_y = std::max(y0, static_cast<i32>(std::floor(std::min({ tri.v0.y, tri.v1.y, tri.v2.y }))));
        i32 max_y = std::min(y1 - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.y, tri.v1.y, tri.v2.y }))));

        if (min_x > max_x || min_y > max_y) continue;

        f32 start_px = static_cast<f32>(min_x) + 0.5f;
        f32 start_py = static_cast<f32>(min_y) + 0.5f;

        f32 w0_row = edge_fn(tri.v1.x, tri.v1.y, tri.v2.x, tri.v2.y, start_px, start_py);
        f32 w1_row = edge_fn(tri.v2.x, tri.v2.y, tri.v0.x, tri.v0.y, start_px, start_py);
        f32 w2_row = edge_fn(tri.v0.x, tri.v0.y, tri.v1.x, tri.v1.y, start_px, start_py);

        f32 dw0_dx = (tri.v2.y - tri.v1.y);
        f32 dw1_dx = (tri.v0.y - tri.v2.y);
        f32 dw2_dx = (tri.v1.y - tri.v0.y);

        f32 dw0_dy = -(tri.v2.x - tri.v1.x);
        f32 dw1_dy = -(tri.v0.x - tri.v2.x);
        f32 dw2_dy = -(tri.v1.x - tri.v0.x);

        for (i32 y = min_y; y <= max_y; ++y) {
            f32 w0 = w0_row;
            f32 w1 = w1_row;
            f32 w2 = w2_row;

            u32* color_row = r->active_fb->pixels + y * r->width;
            f32* depth_row = r->zbuffer + y * r->width;

            for (i32 x = min_x; x <= max_x; ++x) {
                if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                    f32 b0 = w0 * tri.inv_area;
                    f32 b1 = w1 * tri.inv_area;
                    f32 b2 = w2 * tri.inv_area;

                    f32 z = b0 * tri.v0.z_ndc + b1 * tri.v1.z_ndc + b2 * tri.v2.z_ndc;
                    if (z >= 0.0f && z < depth_row[x]) {
                        depth_row[x] = z;

                        f32 out_r = tri.lit_r;
                        f32 out_g = tri.lit_g;
                        f32 out_b = tri.lit_b;

                        if (do_fog) {
                            f32 inv_w = b0 * tri.v0.inv_w + b1 * tri.v1.inv_w + b2 * tri.v2.inv_w;
                            f32 view_depth = inv_w > 1e-6f ? (1.0f / inv_w) : r->active_env.fog_end;
                            f32 fog_t = clampf((view_depth - fog_start) * inv_fog_range, 0.0f, 1.0f);
                            out_r = lerpf(out_r, fog_r, fog_t);
                            out_g = lerpf(out_g, fog_g, fog_t);
                            out_b = lerpf(out_b, fog_b, fog_t);
                        }

                        color_row[x] = rgb_pack(
                            static_cast<u8>(clampf(out_r, 0.0f, 255.0f)),
                            static_cast<u8>(clampf(out_g, 0.0f, 255.0f)),
                            static_cast<u8>(clampf(out_b, 0.0f, 255.0f))
                        );
                    }
                }
                w0 += dw0_dx;
                w1 += dw1_dx;
                w2 += dw2_dx;
            }

            w0_row += dw0_dy;
            w1_row += dw1_dy;
            w2_row += dw2_dy;
        }
    }
}

static void worker_thread_loop(Renderer3D* r) {
    u64 seen_gen = 0;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(r->mtx);
            r->cv_start.wait(lock, [&]() { return r->stop_workers || r->job_generation != seen_gen; });
            if (r->stop_workers) return;
            seen_gen = r->job_generation;
        }

        for (;;) {
            i32 t = r->next_tile_idx.fetch_add(1, std::memory_order_relaxed);
            if (t >= r->tile_count) break;
            rasterize_single_tile(r, t);
        }

        {
            std::lock_guard<std::mutex> lock(r->mtx);
            r->workers_finished++;
            if (r->workers_finished == r->worker_count) {
                r->cv_done.notify_one();
            }
        }
    }
}

Renderer3D* renderer_create(Arena* arena, i32 width, i32 height, u32 requested_threads) {
    Renderer3D* r = new Renderer3D();
    r->width = width;
    r->height = height;
    r->zbuffer = arena_push_array<f32>(arena, static_cast<size_t>(width) * static_cast<size_t>(height));
    r->tris = arena_push_array<ScreenTri>(arena, MAX_SCREEN_TRIS);

    r->tiles_x = (width + TILE_SIZE - 1) / TILE_SIZE;
    r->tiles_y = (height + TILE_SIZE - 1) / TILE_SIZE;
    r->tile_count = r->tiles_x * r->tiles_y;
    r->tiles = arena_push_array<TileBin>(arena, static_cast<size_t>(r->tile_count));

    u32 total_threads = requested_threads;
    if (total_threads == 0) {
        u32 hw = std::thread::hardware_concurrency();
        total_threads = hw > 0 ? hw : 4;
    }
    if (total_threads > MAX_WORKER_THREADS + 1) {
        total_threads = MAX_WORKER_THREADS + 1;
    }

    r->worker_count = total_threads > 1 ? (total_threads - 1) : 0;
    for (u32 i = 0; i < r->worker_count; ++i) {
        r->workers[i] = std::thread(worker_thread_loop, r);
    }

    return r;
}

void renderer_destroy(Renderer3D* r) {
    if (!r) return;
    {
        std::lock_guard<std::mutex> lock(r->mtx);
        r->stop_workers = true;
    }
    r->cv_start.notify_all();
    for (u32 i = 0; i < r->worker_count; ++i) {
        if (r->workers[i].joinable()) {
            r->workers[i].join();
        }
    }
    delete r;
}

u32 renderer_thread_count(const Renderer3D* r) {
    return r ? (r->worker_count + 1) : 1;
}

const f32* renderer_depth_buffer(const Renderer3D* r) {
    return r ? r->zbuffer : nullptr;
}

// Recorta poligono contra o plano near (z_clip >= 0) em espaco homogeneo
static i32 clip_polygon_near(const Vec4 in_verts[4], i32 in_count, Vec4 out_verts[4]) {
    i32 out_count = 0;
    for (i32 i = 0; i < in_count; ++i) {
        Vec4 curr = in_verts[i];
        Vec4 prev = in_verts[(i + in_count - 1) % in_count];
        bool curr_in = (curr.z >= 0.0f);
        bool prev_in = (prev.z >= 0.0f);

        if (curr_in != prev_in) {
            f32 t = prev.z / (prev.z - curr.z);
            Vec4 inter{
                lerpf(prev.x, curr.x, t),
                lerpf(prev.y, curr.y, t),
                0.0f,
                lerpf(prev.w, curr.w, t)
            };
            if (out_count < 4) out_verts[out_count++] = inter;
        }
        if (curr_in) {
            if (out_count < 4) out_verts[out_count++] = curr;
        }
    }
    return out_count;
}

static void submit_clipped_triangle(
    Renderer3D* r,
    Vec4 c0, Vec4 c1, Vec4 c2,
    f32 lit_r, f32 lit_g, f32 lit_b
) {
    if (r->tri_count >= MAX_SCREEN_TRIS) return;

    auto to_screen = [&](Vec4 c) -> ScreenVertex {
        f32 inv_w = 1.0f / c.w;
        f32 x_ndc = c.x * inv_w;
        f32 y_ndc = c.y * inv_w;
        f32 z_ndc = c.z * inv_w;
        return ScreenVertex{
            (x_ndc + 1.0f) * 0.5f * static_cast<f32>(r->width),
            (1.0f - y_ndc) * 0.5f * static_cast<f32>(r->height),
            z_ndc,
            inv_w
        };
    };

    ScreenTri tri{};
    tri.v0 = to_screen(c0);
    tri.v1 = to_screen(c1);
    tri.v2 = to_screen(c2);

    // Backface culling em espaco de tela (area positiva = frente CCW)
    tri.area = edge_fn(tri.v0.x, tri.v0.y, tri.v1.x, tri.v1.y, tri.v2.x, tri.v2.y);
    if (tri.area <= 1e-4f) return;

    tri.inv_area = 1.0f / tri.area;
    tri.lit_r = lit_r;
    tri.lit_g = lit_g;
    tri.lit_b = lit_b;

    // Calcula tiles cobertos pelo bounding box do triangulo
    i32 min_x = std::max(0, static_cast<i32>(std::floor(std::min({ tri.v0.x, tri.v1.x, tri.v2.x }))));
    i32 max_x = std::min(r->width - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.x, tri.v1.x, tri.v2.x }))));
    i32 min_y = std::max(0, static_cast<i32>(std::floor(std::min({ tri.v0.y, tri.v1.y, tri.v2.y }))));
    i32 max_y = std::min(r->height - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.y, tri.v1.y, tri.v2.y }))));

    if (min_x > max_x || min_y > max_y) return;

    u32 tri_idx = r->tri_count++;
    r->tris[tri_idx] = tri;

    i32 tx0 = min_x / TILE_SIZE;
    i32 tx1 = max_x / TILE_SIZE;
    i32 ty0 = min_y / TILE_SIZE;
    i32 ty1 = max_y / TILE_SIZE;

    for (i32 ty = ty0; ty <= ty1; ++ty) {
        for (i32 tx = tx0; tx <= tx1; ++tx) {
            TileBin& bin = r->tiles[ty * r->tiles_x + tx];
            if (bin.count < MAX_TRIS_PER_TILE) {
                bin.tri_indices[bin.count++] = tri_idx;
            }
        }
    }
}

RenderStats renderer_draw_scene(Renderer3D* r, Framebuffer* fb, const Scene* scene, bool enable_fog, bool use_multithread) {
    RenderStats stats{};
    if (!r || !fb || !scene) return stats;

    r->tri_count = 0;
    for (i32 i = 0; i < r->tile_count; ++i) {
        r->tiles[i].count = 0;
    }

    // Constroi matrizes View e Projection
    Vec3 forward = vec3_normalize({
        std::cos(scene->camera.yaw) * std::cos(scene->camera.pitch),
        std::sin(scene->camera.pitch),
        std::sin(scene->camera.yaw) * std::cos(scene->camera.pitch)
    });
    Vec3 target = vec3_add(scene->camera.pos, forward);
    Mat4 view = mat4_look_at(scene->camera.pos, target, { 0.0f, 1.0f, 0.0f });

    f32 aspect = static_cast<f32>(fb->width) / static_cast<f32>(fb->height);
    Mat4 proj = mat4_perspective(scene->camera.fov_deg * DEG2RAD, aspect, scene->camera.z_near, scene->camera.z_far);
    Mat4 vp = mat4_mul(proj, view);

    Vec3 to_sun = vec3_mul(vec3_normalize(scene->env.sun_dir), -1.0f);
    f32 sun_r = static_cast<f32>(scene->env.sun_color.r) / 255.0f;
    f32 sun_g = static_cast<f32>(scene->env.sun_color.g) / 255.0f;
    f32 sun_b = static_cast<f32>(scene->env.sun_color.b) / 255.0f;

    // 1. Geometria, Iluminacao Flat, Clipping e Binning em Tiles
    for (u32 oi = 0; oi < scene->object_count; ++oi) {
        const SceneObject& obj = scene->objects[oi];
        if (!obj.mesh) continue;

        Mat4 model = mat4_trs(obj.pos, obj.rot, obj.scale);
        Mat4 mvp = mat4_mul(vp, model);

        for (u32 fi = 0; fi < obj.mesh->face_count; ++fi) {
            const TriFace& face = obj.mesh->faces[fi];
            stats.triangles_submitted++;

            Vec3 lw0 = obj.mesh->vertices[face.i0];
            Vec3 lw1 = obj.mesh->vertices[face.i1];
            Vec3 lw2 = obj.mesh->vertices[face.i2];

            // Normal em espaco de mundo para iluminacao direcional
            Vec3 w0 = mat4_transform_point(model, lw0);
            Vec3 w1 = mat4_transform_point(model, lw1);
            Vec3 w2 = mat4_transform_point(model, lw2);
            Vec3 normal = vec3_normalize(vec3_cross(vec3_sub(w1, w0), vec3_sub(w2, w0)));

            f32 ndotl = std::max(0.0f, vec3_dot(normal, to_sun));
            f32 hemi = 0.5f + 0.5f * normal.y;
            f32 light = scene->env.ambient + 0.72f * ndotl + 0.14f * hemi;

            f32 base_r = (static_cast<f32>(face.color.r) * static_cast<f32>(obj.tint.r)) / 255.0f;
            f32 base_g = (static_cast<f32>(face.color.g) * static_cast<f32>(obj.tint.g)) / 255.0f;
            f32 base_b = (static_cast<f32>(face.color.b) * static_cast<f32>(obj.tint.b)) / 255.0f;

            f32 lit_r = base_r * sun_r * light;
            f32 lit_g = base_g * sun_g * light;
            f32 lit_b = base_b * sun_b * light;

            Vec4 clip_in[4] = {
                mat4_mul_vec4(mvp, { lw0.x, lw0.y, lw0.z, 1.0f }),
                mat4_mul_vec4(mvp, { lw1.x, lw1.y, lw1.z, 1.0f }),
                mat4_mul_vec4(mvp, { lw2.x, lw2.y, lw2.z, 1.0f }),
                Vec4{}
            };

            // Rejeicao rapida se todos os 3 vertices estao atras do near plane
            if (clip_in[0].z < 0.0f && clip_in[1].z < 0.0f && clip_in[2].z < 0.0f) {
                continue;
            }

            if (clip_in[0].z >= 0.0f && clip_in[1].z >= 0.0f && clip_in[2].z >= 0.0f) {
                submit_clipped_triangle(r, clip_in[0], clip_in[1], clip_in[2], lit_r, lit_g, lit_b);
            } else {
                Vec4 clipped[4]{};
                i32 count = clip_polygon_near(clip_in, 3, clipped);
                if (count >= 3) {
                    submit_clipped_triangle(r, clipped[0], clipped[1], clipped[2], lit_r, lit_g, lit_b);
                }
                if (count == 4) {
                    submit_clipped_triangle(r, clipped[0], clipped[2], clipped[3], lit_r, lit_g, lit_b);
                }
            }
        }
    }

    stats.triangles_drawn = r->tri_count;
    r->active_fb = fb;
    r->active_env = scene->env;
    r->active_fog = enable_fog;
    r->next_tile_idx.store(0, std::memory_order_relaxed);

    // 2. Rasterizacao de Tiles (Multithread ou Single-thread)
    if (use_multithread && r->worker_count > 0) {
        stats.threads_used = r->worker_count + 1;
        {
            std::lock_guard<std::mutex> lock(r->mtx);
            r->workers_finished = 0;
            r->job_generation++;
        }
        r->cv_start.notify_all();

        // Thread principal tambem processa tiles em paralelo
        for (;;) {
            i32 t = r->next_tile_idx.fetch_add(1, std::memory_order_relaxed);
            if (t >= r->tile_count) break;
            rasterize_single_tile(r, t);
        }

        std::unique_lock<std::mutex> lock(r->mtx);
        r->cv_done.wait(lock, [&]() { return r->workers_finished == r->worker_count; });
    } else {
        stats.threads_used = 1;
        for (i32 t = 0; t < r->tile_count; ++t) {
            rasterize_single_tile(r, t);
        }
    }

    return stats;
}