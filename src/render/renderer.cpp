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
    f32 lit_r = 0.0f;
    f32 lit_g = 0.0f;
    f32 lit_b = 0.0f;
    f32 alpha = 1.0f;
    PixelTag tag = TAG_OBJECT;
};

struct TileBin {
    u32 tri_indices[MAX_TRIS_PER_TILE]{};
    u32 count = 0;
};

struct SkyBasis {
    Vec3 forward{};
    Vec3 right{};
    Vec3 up{};
    Vec3 to_sun{};
    f32 tan_half_fov = 0.57735f;
    f32 aspect = 1.7777f;
};

struct Renderer3D {
    i32 width = 0;
    i32 height = 0;
    f32* zbuffer = nullptr;
    f32* portal_min_z = nullptr;
    u8*  stencil = nullptr;
    u8*  tags = nullptr;

    ScreenTri* tris = nullptr;
    u32 tri_count = 0;
    u32 tris_submitted = 0;

    i32 tiles_x = 0;
    i32 tiles_y = 0;
    i32 tile_count = 0;
    TileBin* tiles = nullptr;

    // Parametros do passe atual compartilhados entre threads
    Framebuffer* active_fb = nullptr;
    RenderPassConfig active_pass{};
    Mat4 active_vp{};
    Vec3 active_to_sun{};
    f32 active_sun_r = 1.0f;
    f32 active_sun_g = 1.0f;
    f32 active_sun_b = 1.0f;
    SkyBasis active_sky{};
    i32 pass_x0 = 0, pass_y0 = 0, pass_x1 = 0, pass_y1 = 0;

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

static SkyBasis make_sky_basis(const Camera& cam, const Environment& env, i32 width, i32 height) {
    SkyBasis sb{};
    camera_basis(cam.yaw, cam.pitch, &sb.forward, &sb.right, &sb.up);
    sb.to_sun = vec3_mul(vec3_normalize(env.sun_dir), -1.0f);
    sb.tan_half_fov = std::tan(cam.fov_deg * DEG2RAD * 0.5f);
    sb.aspect = height > 0 ? (static_cast<f32>(width) / static_cast<f32>(height)) : 1.0f;
    return sb;
}

static u32 eval_sky_pixel(
    const SkyBasis& sb,
    const Environment& env,
    i32 x, i32 y,
    i32 width, i32 height,
    PixelTag* out_tag
) {
    if (!env.sky_dome) {
        if (out_tag) *out_tag = TAG_SKY;
        return rgb_pack(env.sky_color.r, env.sky_color.g, env.sky_color.b);
    }

    f32 ndc_x = ((static_cast<f32>(x) + 0.5f) / static_cast<f32>(width)) * 2.0f - 1.0f;
    f32 ndc_y = 1.0f - ((static_cast<f32>(y) + 0.5f) / static_cast<f32>(height)) * 2.0f;

    Vec3 ray = vec3_normalize({
        sb.forward.x + sb.right.x * (ndc_x * sb.tan_half_fov * sb.aspect) + sb.up.x * (ndc_y * sb.tan_half_fov),
        sb.forward.y + sb.right.y * (ndc_x * sb.tan_half_fov * sb.aspect) + sb.up.y * (ndc_y * sb.tan_half_fov),
        sb.forward.z + sb.right.z * (ndc_x * sb.tan_half_fov * sb.aspect) + sb.up.z * (ndc_y * sb.tan_half_fov)
    });

    f32 r = 0.0f, g = 0.0f, b = 0.0f;
    PixelTag tag = TAG_SKY;

    if (ray.y >= 0.0f) {
        f32 t = std::sqrt(clampf(ray.y, 0.0f, 1.0f));
        r = lerpf(static_cast<f32>(env.horizon_color.r), static_cast<f32>(env.sky_color.r), t);
        g = lerpf(static_cast<f32>(env.horizon_color.g), static_cast<f32>(env.sky_color.g), t);
        b = lerpf(static_cast<f32>(env.horizon_color.b), static_cast<f32>(env.sky_color.b), t);

        // Nuvens procedurais suaves no domo do ceu
        if (ray.y > 0.03f) {
            f32 inv_h = 1.0f / (ray.y + 0.16f);
            f32 u = ray.x * inv_h * 0.72f + env.time_sec * 0.045f;
            f32 v = ray.z * inv_h * 0.72f + env.time_sec * 0.020f;
            f32 wave = 0.5f + 0.28f * std::sin(u * 1.9f + std::sin(v * 1.4f))
                            + 0.22f * std::cos(v * 2.3f - u * 1.1f);
            f32 horizon_fade = clampf((ray.y - 0.03f) * 5.0f, 0.0f, 1.0f);
            f32 cloud = clampf((wave - 0.62f) * 3.0f, 0.0f, 1.0f) * horizon_fade;
            if (cloud > 0.02f) {
                r = lerpf(r, 248.0f, cloud * 0.85f);
                g = lerpf(g, 250.0f, cloud * 0.85f);
                b = lerpf(b, 254.0f, cloud * 0.85f);
                if (cloud > 0.35f) tag = TAG_CLOUD;
            }
        }
    } else {
        f32 t = clampf(-ray.y * 3.2f, 0.0f, 1.0f);
        r = lerpf(static_cast<f32>(env.horizon_color.r), static_cast<f32>(env.fog_color.r), t);
        g = lerpf(static_cast<f32>(env.horizon_color.g), static_cast<f32>(env.fog_color.g), t);
        b = lerpf(static_cast<f32>(env.horizon_color.b), static_cast<f32>(env.fog_color.b), t);
    }

    // Disco solar e halo atmosferico
    f32 sun_dot = vec3_dot(ray, sb.to_sun);
    if (sun_dot > 0.9962f) {
        r = static_cast<f32>(env.sun_color.r);
        g = static_cast<f32>(env.sun_color.g);
        b = static_cast<f32>(env.sun_color.b);
        tag = TAG_SUN;
    } else if (sun_dot > 0.92f) {
        f32 h = (sun_dot - 0.92f) / 0.0762f;
        f32 glow = h * h * 0.55f;
        r = lerpf(r, static_cast<f32>(env.sun_color.r), glow);
        g = lerpf(g, static_cast<f32>(env.sun_color.g), glow);
        b = lerpf(b, static_cast<f32>(env.sun_color.b), glow);
        if (h > 0.65f) tag = TAG_SUN;
    }

    if (out_tag) *out_tag = tag;
    return rgb_pack(
        static_cast<u8>(clampf(r, 0.0f, 255.0f)),
        static_cast<u8>(clampf(g, 0.0f, 255.0f)),
        static_cast<u8>(clampf(b, 0.0f, 255.0f))
    );
}

static void rasterize_tri_pass_in_tile(
    Renderer3D* r,
    const TileBin& bin,
    i32 x0, i32 y0, i32 x1, i32 y1,
    bool water_pass
) {
    const Environment& env = r->active_pass.env;
    f32 fog_start = env.fog_start;
    f32 fog_range = env.fog_end - fog_start;
    f32 inv_fog_range = fog_range > 1e-4f ? (1.0f / fog_range) : 0.0f;
    f32 fog_r = static_cast<f32>(env.fog_color.r);
    f32 fog_g = static_cast<f32>(env.fog_color.g);
    f32 fog_b = static_cast<f32>(env.fog_color.b);
    bool do_fog = r->active_pass.enable_fog && (fog_range > 1e-4f);
    u8 req_stencil = r->active_pass.required_stencil;

    for (u32 i = 0; i < bin.count; ++i) {
        const ScreenTri& tri = r->tris[bin.tri_indices[i]];
        bool is_tri_water = (tri.alpha < 0.999f);
        if (is_tri_water != water_pass) continue;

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

            i32 row_off = y * r->width;
            u32* color_row = r->active_fb->pixels + row_off;
            f32* depth_row = r->zbuffer + row_off;
            f32* pmin_row  = r->portal_min_z + row_off;
            u8*  stenc_row = r->stencil + row_off;
            u8*  tag_row   = r->tags + row_off;

            for (i32 x = min_x; x <= max_x; ++x) {
                if (w0 >= 0.0f && w1 >= 0.0f && w2 >= 0.0f) {
                    if (req_stencil != 0 && stenc_row[x] != req_stencil) {
                        w0 += dw0_dx; w1 += dw1_dx; w2 += dw2_dx;
                        continue;
                    }

                    f32 b0 = w0 * tri.inv_area;
                    f32 b1 = w1 * tri.inv_area;
                    f32 b2 = w2 * tri.inv_area;

                    f32 z = b0 * tri.v0.z_ndc + b1 * tri.v1.z_ndc + b2 * tri.v2.z_ndc;
                    if (z >= 0.0f && z < depth_row[x] && (req_stencil == 0 || z >= pmin_row[x])) {
                        f32 out_r = tri.lit_r;
                        f32 out_g = tri.lit_g;
                        f32 out_b = tri.lit_b;

                        if (water_pass) {
                            // Mistura de profundidade rasa/funda + transparencia com fundo ja rasterizado
                            f32 depth_diff = clampf((depth_row[x] - z) * 28.0f, 0.0f, 1.0f);
                            f32 eff_alpha = clampf(tri.alpha * (0.58f + 0.42f * depth_diff), 0.35f, 0.94f);
                            u32 bg = color_row[x];
                            f32 bg_r = static_cast<f32>((bg >> 16) & 0xFF);
                            f32 bg_g = static_cast<f32>((bg >> 8)  & 0xFF);
                            f32 bg_b = static_cast<f32>(bg & 0xFF);

                            out_r = lerpf(bg_r, out_r, eff_alpha);
                            out_g = lerpf(bg_g, out_g, eff_alpha);
                            out_b = lerpf(bg_b, out_b, eff_alpha);
                        } else {
                            depth_row[x] = z;
                        }

                        if (do_fog) {
                            f32 inv_w = b0 * tri.v0.inv_w + b1 * tri.v1.inv_w + b2 * tri.v2.inv_w;
                            f32 view_depth = inv_w > 1e-6f ? (1.0f / inv_w) : env.fog_end;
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
                        tag_row[x] = static_cast<u8>(tri.tag);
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

static void rasterize_single_tile(Renderer3D* r, i32 tile_idx) {
    i32 tx = tile_idx % r->tiles_x;
    i32 ty = tile_idx / r->tiles_x;

    i32 x0 = std::max(tx * TILE_SIZE, r->pass_x0);
    i32 y0 = std::max(ty * TILE_SIZE, r->pass_y0);
    i32 x1 = std::min((tx + 1) * TILE_SIZE, r->pass_x1);
    i32 y1 = std::min((ty + 1) * TILE_SIZE, r->pass_y1);

    if (x0 >= x1 || y0 >= y1) return;

    if (r->active_pass.clear_frame) {
        const Environment& env = r->active_pass.env;
        if (!env.sky_dome) {
            u32 sky_packed = rgb_pack(env.sky_color.r, env.sky_color.g, env.sky_color.b);
            for (i32 y = y0; y < y1; ++y) {
                i32 row_off = y * r->width;
                u32* color_row = r->active_fb->pixels + row_off;
                f32* depth_row = r->zbuffer + row_off;
                f32* pmin_row  = r->portal_min_z + row_off;
                u8*  stenc_row = r->stencil + row_off;
                u8*  tag_row   = r->tags + row_off;
                for (i32 x = x0; x < x1; ++x) {
                    color_row[x] = sky_packed;
                    depth_row[x] = 1.0f;
                    pmin_row[x]  = 0.0f;
                    stenc_row[x] = 0;
                    tag_row[x]   = TAG_SKY;
                }
            }
        } else {
            for (i32 y = y0; y < y1; ++y) {
                i32 row_off = y * r->width;
                u32* color_row = r->active_fb->pixels + row_off;
                f32* depth_row = r->zbuffer + row_off;
                f32* pmin_row  = r->portal_min_z + row_off;
                u8*  stenc_row = r->stencil + row_off;
                u8*  tag_row   = r->tags + row_off;
                for (i32 x = x0; x < x1; ++x) {
                    PixelTag tag = TAG_SKY;
                    color_row[x] = eval_sky_pixel(r->active_sky, env, x, y, r->width, r->height, &tag);
                    depth_row[x] = 1.0f;
                    pmin_row[x]  = 0.0f;
                    stenc_row[x] = 0;
                    tag_row[x]   = static_cast<u8>(tag);
                }
            }
        }
    }

    const TileBin& bin = r->tiles[tile_idx];
    if (bin.count == 0) return;

    // Passo 1: Geometria opaca (escreve Z-buffer)
    rasterize_tri_pass_in_tile(r, bin, x0, y0, x1, y1, false);
    // Passo 2: Agua translucida (testa contra Z-buffer opaco e mistura cor)
    rasterize_tri_pass_in_tile(r, bin, x0, y0, x1, y1, true);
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
    if (!arena || width <= 0 || height <= 0) return nullptr;
    Renderer3D* r = new Renderer3D();
    r->width = width;
    r->height = height;
    size_t px_count = static_cast<size_t>(width) * static_cast<size_t>(height);
    r->zbuffer      = arena_push_array<f32>(arena, px_count);
    r->portal_min_z = arena_push_array<f32>(arena, px_count);
    r->stencil      = arena_push_array<u8>(arena, px_count);
    r->tags         = arena_push_array<u8>(arena, px_count);
    r->tris         = arena_push_array<ScreenTri>(arena, MAX_SCREEN_TRIS);

    r->tiles_x = (width + TILE_SIZE - 1) / TILE_SIZE;
    r->tiles_y = (height + TILE_SIZE - 1) / TILE_SIZE;
    r->tile_count = r->tiles_x * r->tiles_y;
    r->tiles = arena_push_array<TileBin>(arena, static_cast<size_t>(r->tile_count));

    if (!r->zbuffer || !r->portal_min_z || !r->stencil || !r->tags || !r->tris || !r->tiles) {
        delete r;
        return nullptr;
    }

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

const u8* renderer_tags_buffer(const Renderer3D* r) {
    return r ? r->tags : nullptr;
}

// Recorta poligono contra o plano near (z_clip >= 0) em espaco homogeneo
static i32 clip_polygon_near(const Vec4 in_verts[], i32 in_count, Vec4 out_verts[], i32 max_out) {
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
            if (out_count < max_out) out_verts[out_count++] = inter;
        }
        if (curr_in) {
            if (out_count < max_out) out_verts[out_count++] = curr;
        }
    }
    return out_count;
}

static inline ScreenVertex clip_to_screen(Vec4 c, i32 width, i32 height) {
    f32 inv_w = (std::fabs(c.w) > 1e-6f) ? (1.0f / c.w) : 1.0f;
    f32 x_ndc = c.x * inv_w;
    f32 y_ndc = c.y * inv_w;
    f32 z_ndc = c.z * inv_w;
    return ScreenVertex{
        (x_ndc + 1.0f) * 0.5f * static_cast<f32>(width),
        (1.0f - y_ndc) * 0.5f * static_cast<f32>(height),
        z_ndc,
        inv_w
    };
}

static void submit_clipped_triangle(
    Renderer3D* r,
    Vec4 c0, Vec4 c1, Vec4 c2,
    f32 lit_r, f32 lit_g, f32 lit_b,
    f32 alpha, PixelTag tag, bool double_sided
) {
    if (r->tri_count >= MAX_SCREEN_TRIS) return;
    if (c0.w <= 1e-4f || c1.w <= 1e-4f || c2.w <= 1e-4f) return;

    ScreenTri tri{};
    tri.v0 = clip_to_screen(c0, r->width, r->height);
    tri.v1 = clip_to_screen(c1, r->width, r->height);
    tri.v2 = clip_to_screen(c2, r->width, r->height);

    tri.area = edge_fn(tri.v0.x, tri.v0.y, tri.v1.x, tri.v1.y, tri.v2.x, tri.v2.y);
    if (tri.area < -1e-4f && double_sided) {
        std::swap(tri.v1, tri.v2);
        tri.area = -tri.area;
    }
    if (tri.area <= 1e-4f) return;

    tri.inv_area = 1.0f / tri.area;
    tri.lit_r = lit_r;
    tri.lit_g = lit_g;
    tri.lit_b = lit_b;
    tri.alpha = alpha;
    tri.tag = tag;

    i32 min_x = std::max(r->pass_x0, static_cast<i32>(std::floor(std::min({ tri.v0.x, tri.v1.x, tri.v2.x }))));
    i32 max_x = std::min(r->pass_x1 - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.x, tri.v1.x, tri.v2.x }))));
    i32 min_y = std::max(r->pass_y0, static_cast<i32>(std::floor(std::min({ tri.v0.y, tri.v1.y, tri.v2.y }))));
    i32 max_y = std::min(r->pass_y1 - 1, static_cast<i32>(std::ceil(std::max({ tri.v0.y, tri.v1.y, tri.v2.y }))));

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

Mat4 renderer_view_proj(const Camera& cam, i32 width, i32 height) {
    Vec3 forward{};
    camera_basis(cam.yaw, cam.pitch, &forward, nullptr, nullptr);
    Vec3 target = vec3_add(cam.pos, forward);
    Mat4 view = mat4_look_at(cam.pos, target, { 0.0f, 1.0f, 0.0f });
    f32 aspect = height > 0 ? (static_cast<f32>(width) / static_cast<f32>(height)) : 1.0f;
    Mat4 proj = mat4_perspective(cam.fov_deg * DEG2RAD, aspect, cam.z_near, cam.z_far);
    return mat4_mul(proj, view);
}

bool renderer_aabb_in_frustum(const Mat4& vp, Vec3 bmin, Vec3 bmax) {
    Vec4 corners[8] = {
        mat4_mul_vec4(vp, { bmin.x, bmin.y, bmin.z, 1.0f }),
        mat4_mul_vec4(vp, { bmax.x, bmin.y, bmin.z, 1.0f }),
        mat4_mul_vec4(vp, { bmin.x, bmax.y, bmin.z, 1.0f }),
        mat4_mul_vec4(vp, { bmax.x, bmax.y, bmin.z, 1.0f }),
        mat4_mul_vec4(vp, { bmin.x, bmin.y, bmax.z, 1.0f }),
        mat4_mul_vec4(vp, { bmax.x, bmin.y, bmax.z, 1.0f }),
        mat4_mul_vec4(vp, { bmin.x, bmax.y, bmax.z, 1.0f }),
        mat4_mul_vec4(vp, { bmax.x, bmax.y, bmax.z, 1.0f })
    };

    i32 out_left = 0, out_right = 0, out_bot = 0, out_top = 0, out_near = 0, out_far = 0;
    for (i32 i = 0; i < 8; ++i) {
        const Vec4& c = corners[i];
        if (c.x < -c.w) out_left++;
        if (c.x >  c.w) out_right++;
        if (c.y < -c.w) out_bot++;
        if (c.y >  c.w) out_top++;
        if (c.z <  0.0f) out_near++;
        if (c.z >  c.w) out_far++;
    }
    return !(out_left == 8 || out_right == 8 || out_bot == 8 || out_top == 8 || out_near == 8 || out_far == 8);
}

bool renderer_project_point(const Camera& cam, i32 width, i32 height, Vec3 world_pos, Vec3* out_screen_xyz) {
    Mat4 vp = renderer_view_proj(cam, width, height);
    Vec4 c = mat4_mul_vec4(vp, { world_pos.x, world_pos.y, world_pos.z, 1.0f });
    if (c.z < 0.0f || c.w <= 1e-4f) return false;
    ScreenVertex sv = clip_to_screen(c, width, height);
    if (out_screen_xyz) *out_screen_xyz = { sv.x, sv.y, sv.z_ndc };
    return true;
}

void renderer_screen_ray(const Camera& cam, i32 width, i32 height, f32 sx, f32 sy, Vec3* out_origin, Vec3* out_dir) {
    Vec3 forward{}, right{}, up{};
    camera_basis(cam.yaw, cam.pitch, &forward, &right, &up);
    f32 tan_half = std::tan(cam.fov_deg * DEG2RAD * 0.5f);
    f32 aspect = height > 0 ? (static_cast<f32>(width) / static_cast<f32>(height)) : 1.0f;

    f32 ndc_x = (sx / static_cast<f32>(width)) * 2.0f - 1.0f;
    f32 ndc_y = 1.0f - (sy / static_cast<f32>(height)) * 2.0f;

    Vec3 dir = vec3_normalize({
        forward.x + right.x * (ndc_x * tan_half * aspect) + up.x * (ndc_y * tan_half),
        forward.y + right.y * (ndc_x * tan_half * aspect) + up.y * (ndc_y * tan_half),
        forward.z + right.z * (ndc_x * tan_half * aspect) + up.z * (ndc_y * tan_half)
    });

    if (out_origin) *out_origin = cam.pos;
    if (out_dir)    *out_dir = dir;
}

void renderer_begin_pass(Renderer3D* r, Framebuffer* fb, const RenderPassConfig& cfg) {
    if (!r || !fb) return;
    r->tri_count = 0;
    r->tris_submitted = 0;
    for (i32 i = 0; i < r->tile_count; ++i) {
        r->tiles[i].count = 0;
    }

    r->active_fb = fb;
    r->active_pass = cfg;
    r->active_vp = renderer_view_proj(cfg.camera, fb->width, fb->height);
    r->active_to_sun = vec3_mul(vec3_normalize(cfg.env.sun_dir), -1.0f);
    r->active_sun_r = static_cast<f32>(cfg.env.sun_color.r) / 255.0f;
    r->active_sun_g = static_cast<f32>(cfg.env.sun_color.g) / 255.0f;
    r->active_sun_b = static_cast<f32>(cfg.env.sun_color.b) / 255.0f;
    r->active_sky = make_sky_basis(cfg.camera, cfg.env, fb->width, fb->height);

    if (cfg.clip_x1 > cfg.clip_x0 && cfg.clip_y1 > cfg.clip_y0) {
        r->pass_x0 = std::max(0, cfg.clip_x0);
        r->pass_y0 = std::max(0, cfg.clip_y0);
        r->pass_x1 = std::min(r->width, cfg.clip_x1);
        r->pass_y1 = std::min(r->height, cfg.clip_y1);
    } else {
        r->pass_x0 = 0;
        r->pass_y0 = 0;
        r->pass_x1 = r->width;
        r->pass_y1 = r->height;
    }
}

void renderer_submit_mesh(
    Renderer3D* r,
    const Mesh* mesh,
    const Mat4& model,
    ColorRGB tint,
    f32 alpha,
    PixelTag tag,
    bool auto_terrain_tag,
    bool double_sided
) {
    if (!r || !mesh || !mesh->vertices || !mesh->faces) return;

    Mat4 mvp = mat4_mul(r->active_vp, model);
    const Environment& env = r->active_pass.env;
    const Vec3 cam_pos = r->active_pass.camera.pos;
    bool is_water = (alpha < 0.999f);

    for (u32 fi = 0; fi < mesh->face_count; ++fi) {
        const TriFace& face = mesh->faces[fi];
        r->tris_submitted++;

        Vec3 lw0 = mesh->vertices[face.i0];
        Vec3 lw1 = mesh->vertices[face.i1];
        Vec3 lw2 = mesh->vertices[face.i2];

        Vec3 w0 = mat4_transform_point(model, lw0);
        Vec3 w1 = mat4_transform_point(model, lw1);
        Vec3 w2 = mat4_transform_point(model, lw2);
        Vec3 normal = vec3_normalize(vec3_cross(vec3_sub(w1, w0), vec3_sub(w2, w0)));

        f32 ndotl = std::max(0.0f, vec3_dot(normal, r->active_to_sun));
        f32 hemi = 0.5f + 0.5f * normal.y;
        f32 light = env.ambient + 0.72f * ndotl + 0.14f * hemi;

        f32 base_r = (static_cast<f32>(face.color.r) * static_cast<f32>(tint.r)) / 255.0f;
        f32 base_g = (static_cast<f32>(face.color.g) * static_cast<f32>(tint.g)) / 255.0f;
        f32 base_b = (static_cast<f32>(face.color.b) * static_cast<f32>(tint.b)) / 255.0f;

        f32 lit_r = base_r * r->active_sun_r * light;
        f32 lit_g = base_g * r->active_sun_g * light;
        f32 lit_b = base_b * r->active_sun_b * light;
        f32 out_alpha = alpha;

        if (is_water) {
            Vec3 center = vec3_mul(vec3_add(vec3_add(w0, w1), w2), 1.0f / 3.0f);
            Vec3 view_dir = vec3_normalize(vec3_sub(cam_pos, center));
            Vec3 half_v = vec3_normalize(vec3_add(r->active_to_sun, view_dir));
            f32 spec = std::pow(std::max(0.0f, vec3_dot(normal, half_v)), 26.0f) * 1.1f;
            f32 fresnel = std::pow(1.0f - std::max(0.0f, vec3_dot(normal, view_dir)), 3.0f);
            lit_r += spec * static_cast<f32>(env.sun_color.r) + fresnel * 35.0f;
            lit_g += spec * static_cast<f32>(env.sun_color.g) + fresnel * 45.0f;
            lit_b += spec * static_cast<f32>(env.sun_color.b) + fresnel * 60.0f;
            out_alpha = clampf(alpha + fresnel * 0.16f, 0.35f, 0.95f);
        }

        PixelTag face_tag = tag;
        if (auto_terrain_tag) {
            f32 avg_y = (w0.y + w1.y + w2.y) * (1.0f / 3.0f);
            if (avg_y < 0.8f) face_tag = TAG_TERRAIN_LOW;
            else if (avg_y > 5.8f) face_tag = TAG_TERRAIN_HIGH;
            else face_tag = TAG_TERRAIN_MID;
        }

        Vec4 clip_in[4] = {
            mat4_mul_vec4(mvp, { lw0.x, lw0.y, lw0.z, 1.0f }),
            mat4_mul_vec4(mvp, { lw1.x, lw1.y, lw1.z, 1.0f }),
            mat4_mul_vec4(mvp, { lw2.x, lw2.y, lw2.z, 1.0f }),
            Vec4{}
        };

        if (clip_in[0].z < 0.0f && clip_in[1].z < 0.0f && clip_in[2].z < 0.0f) {
            continue;
        }

        if (clip_in[0].z >= 0.0f && clip_in[1].z >= 0.0f && clip_in[2].z >= 0.0f) {
            submit_clipped_triangle(r, clip_in[0], clip_in[1], clip_in[2], lit_r, lit_g, lit_b, out_alpha, face_tag, double_sided);
        } else {
            Vec4 clipped[8]{};
            i32 count = clip_polygon_near(clip_in, 3, clipped, 8);
            for (i32 k = 1; k + 1 < count; ++k) {
                submit_clipped_triangle(r, clipped[0], clipped[k], clipped[k + 1], lit_r, lit_g, lit_b, out_alpha, face_tag, double_sided);
            }
        }
    }
}

RenderStats renderer_end_pass(Renderer3D* r, bool use_multithread) {
    RenderStats stats{};
    if (!r || !r->active_fb) return stats;

    stats.triangles_submitted = r->tris_submitted;
    stats.triangles_drawn = r->tri_count;
    r->next_tile_idx.store(0, std::memory_order_relaxed);

    if (use_multithread && r->worker_count > 0) {
        stats.threads_used = r->worker_count + 1;
        {
            std::lock_guard<std::mutex> lock(r->mtx);
            r->workers_finished = 0;
            r->job_generation++;
        }
        r->cv_start.notify_all();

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

PortalRect renderer_stamp_portal(
    Renderer3D* r,
    Framebuffer* fb,
    const Camera& current_cam,
    const Vec3 corners_world[4],
    u8 portal_stencil_id,
    const Environment& target_env,
    const Camera& target_cam
) {
    PortalRect rect{};
    if (!r || !fb || portal_stencil_id == 0) return rect;

    Mat4 vp = renderer_view_proj(current_cam, fb->width, fb->height);
    Vec4 clip_in[4]{};
    bool any_in = false;
    for (i32 i = 0; i < 4; ++i) {
        clip_in[i] = mat4_mul_vec4(vp, { corners_world[i].x, corners_world[i].y, corners_world[i].z, 1.0f });
        if (clip_in[i].z >= 0.0f) any_in = true;
    }
    if (!any_in) return rect;

    Vec4 clipped[8]{};
    i32 count = clip_polygon_near(clip_in, 4, clipped, 8);
    if (count < 3) return rect;

    SkyBasis target_sky = make_sky_basis(target_cam, target_env, fb->width, fb->height);
    u32 flat_bg = rgb_pack(target_env.sky_color.r, target_env.sky_color.g, target_env.sky_color.b);

    i32 out_x0 = fb->width, out_y0 = fb->height, out_x1 = 0, out_y1 = 0;
    bool stamped_any = false;

    for (i32 k = 1; k + 1 < count; ++k) {
        if (clipped[0].w <= 1e-4f || clipped[k].w <= 1e-4f || clipped[k + 1].w <= 1e-4f) continue;
        ScreenVertex v0 = clip_to_screen(clipped[0], fb->width, fb->height);
        ScreenVertex v1 = clip_to_screen(clipped[k], fb->width, fb->height);
        ScreenVertex v2 = clip_to_screen(clipped[k + 1], fb->width, fb->height);

        f32 area = edge_fn(v0.x, v0.y, v1.x, v1.y, v2.x, v2.y);
        if (area <= 1e-4f) continue;
        f32 inv_area = 1.0f / area;

        i32 min_x = std::max(0, static_cast<i32>(std::floor(std::min({ v0.x, v1.x, v2.x }))));
        i32 max_x = std::min(fb->width - 1, static_cast<i32>(std::ceil(std::max({ v0.x, v1.x, v2.x }))));
        i32 min_y = std::max(0, static_cast<i32>(std::floor(std::min({ v0.y, v1.y, v2.y }))));
        i32 max_y = std::min(fb->height - 1, static_cast<i32>(std::ceil(std::max({ v0.y, v1.y, v2.y }))));

        for (i32 y = min_y; y <= max_y; ++y) {
            for (i32 x = min_x; x <= max_x; ++x) {
                f32 px = static_cast<f32>(x) + 0.5f;
                f32 py = static_cast<f32>(y) + 0.5f;
                f32 w0 = edge_fn(v1.x, v1.y, v2.x, v2.y, px, py);
                f32 w1 = edge_fn(v2.x, v2.y, v0.x, v0.y, px, py);
                f32 w2 = edge_fn(v0.x, v0.y, v1.x, v1.y, px, py);
                if (w0 < 0.0f || w1 < 0.0f || w2 < 0.0f) continue;

                f32 z = (w0 * v0.z_ndc + w1 * v1.z_ndc + w2 * v2.z_ndc) * inv_area;
                i32 idx = y * r->width + x;
                if (z >= 0.0f && z < r->zbuffer[idx]) {
                    r->stencil[idx] = portal_stencil_id;
                    r->portal_min_z[idx] = z;
                    r->zbuffer[idx] = 1.0f;
                    if (target_env.sky_dome) {
                        PixelTag stag = TAG_SKY;
                        fb->pixels[idx] = eval_sky_pixel(target_sky, target_env, x, y, fb->width, fb->height, &stag);
                        r->tags[idx] = static_cast<u8>(stag);
                    } else {
                        fb->pixels[idx] = flat_bg;
                        r->tags[idx] = TAG_PORTAL;
                    }
                    out_x0 = std::min(out_x0, x);
                    out_y0 = std::min(out_y0, y);
                    out_x1 = std::max(out_x1, x + 1);
                    out_y1 = std::max(out_y1, y + 1);
                    stamped_any = true;
                }
            }
        }
    }

    if (stamped_any) {
        rect.visible = true;
        rect.x0 = out_x0;
        rect.y0 = out_y0;
        rect.x1 = out_x1;
        rect.y1 = out_y1;
    }
    return rect;
}

RenderStats renderer_draw_scene(Renderer3D* r, Framebuffer* fb, const Scene* scene, bool enable_fog, bool use_multithread) {
    RenderStats stats{};
    if (!r || !fb || !scene) return stats;

    RenderPassConfig cfg{};
    cfg.env = scene->env;
    cfg.camera = scene->camera;
    cfg.enable_fog = enable_fog;
    cfg.clear_frame = true;
    cfg.required_stencil = 0;

    renderer_begin_pass(r, fb, cfg);
    for (u32 oi = 0; oi < scene->object_count; ++oi) {
        const SceneObject& obj = scene->objects[oi];
        if (!obj.mesh) continue;
        Mat4 model = mat4_trs(obj.pos, obj.rot, obj.scale);
        renderer_submit_mesh(r, obj.mesh, model, obj.tint, 1.0f, TAG_OBJECT);
    }
    return renderer_end_pass(r, use_multithread);
}