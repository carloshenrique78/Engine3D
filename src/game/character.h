#pragma once

#include "../core/types.h"
#include "../math/math3d.h"
#include "../platform/platform.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include "../world/world.h"

constexpr u32 CHAR_MAX_PARTS = 16;
constexpr u32 CHAR_MAX_MESHES = 16;

enum CharMoveState : u8 {
    CHAR_STATE_IDLE = 0,
    CHAR_STATE_WALK,
    CHAR_STATE_RUN,
    CHAR_STATE_JUMP
};

struct CharacterPart {
    char name[32]{};
    i32 parent_idx = -1; // -1 = raiz do personagem
    const Mesh* mesh = nullptr;
    Vec3 pivot{};        // Ponto de articulacao relativo ao pai
    Vec3 offset{};       // Deslocamento da geometria relativo ao pivo
    Vec3 scale{ 1.0f, 1.0f, 1.0f };
    ColorRGB color{ 255, 255, 255 };

    // Angulos animados no frame atual (radianos)
    Vec3 anim_rot{};
    Vec3 anim_offset{};
    Mat4 world_transform{};
};

struct CharacterPhysicsConfig {
    f32 radius = 0.35f;
    f32 height = 1.75f;
    f32 walk_speed = 4.6f;
    f32 run_speed = 7.6f;
    f32 jump_speed = 6.8f;
    f32 gravity = 18.5f;
    f32 step_height = 0.45f;
};

enum CharEventFlags : u32 {
    CHAR_EVT_NONE       = 0,
    CHAR_EVT_STEP_GRASS = 1u << 0,
    CHAR_EVT_STEP_STONE = 1u << 1,
    CHAR_EVT_STEP_WATER = 1u << 2,
    CHAR_EVT_JUMP       = 1u << 3,
    CHAR_EVT_LAND       = 1u << 4,
    CHAR_EVT_PORTAL     = 1u << 5
};


struct Character {
    Vec3 pos{};
    Vec3 vel{};
    f32 yaw = -PI32 * 0.5f; // Frente do personagem (-Z por padrao)
    f32 pitch = 0.0f;
    bool grounded = false;
    i32 zone = 0;
    CharMoveState state = CHAR_STATE_IDLE;

    f32 gait_phase = 0.0f;
    f32 gait_blend = 0.0f;
    f32 idle_time = 0.0f;
    u32 frame_events = CHAR_EVT_NONE;

    CharacterPhysicsConfig phys{};

    Mesh* meshes = nullptr;
    u32 mesh_count = 0;

    CharacterPart parts[CHAR_MAX_PARTS]{};
    u32 part_count = 0;

    // Indices rapidos para animacao procedural
    i32 idx_torso = -1;
    i32 idx_head = -1;
    i32 idx_arm_l = -1;
    i32 idx_arm_r = -1;
    i32 idx_leg_l = -1;
    i32 idx_leg_r = -1;
    
};

struct SpringArmCamera {
    f32 yaw = -PI32 * 0.5f;
    f32 pitch = -0.22f;
    f32 shoulder_right = 0.52f;
    f32 shoulder_up = 1.52f;
    f32 ideal_dist = 3.85f;
    f32 current_dist = 3.85f;
    f32 min_dist = 0.75f;
    f32 max_dist = 6.50f;
    f32 collision_radius = 0.25f;
    f32 pitch_min = -0.95f;
    f32 pitch_max = 0.85f;
    Vec3 pivot_world{};
};

bool character_load_from_str(Arena* arena, Str source, Character* out_char, SpringArmCamera* out_cam);
bool character_load_from_file(Arena* arena, const char* path, Character* out_char, SpringArmCamera* out_cam);

void character_spawn(Character* ch, SpringArmCamera* cam, World* world, Vec3 pos, f32 yaw);
void character_update_animation(Character* ch, f32 dt);
void character_update(Character* ch, World* world, SpringArmCamera* cam, const InputState& in, f32 dt);
void spring_arm_update(SpringArmCamera* cam, const Character* ch, World* world, const InputState* in, f32 dt);
void character_render(const Character* ch, Renderer3D* r);
const char* character_state_name(CharMoveState state);