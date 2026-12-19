#pragma once

#include "../core/types.h"
#include "../math/math3d.h"
#include "../platform/platform.h"
#include "../render/mesh.h"
#include "../render/renderer.h"
#include "../world/world.h"
#include "../world/editor.h"
#include "character.h"

constexpr u32 RPG_MAX_ITEMS       = 24;
constexpr u32 RPG_MAX_INVENTORY   = 16;
constexpr u32 RPG_MAX_QUESTS      = 8;
constexpr u32 RPG_MAX_DIALOGUES   = 32;
constexpr u32 RPG_MAX_CHOICES     = 4;
constexpr u32 RPG_MAX_NPCS        = 12;
constexpr u32 RPG_MAX_WORLD_ITEMS = 16;
constexpr u32 RPG_MAX_FLAGS       = 32;

enum ItemKind : u8 {
    ITEM_MISC = 0,
    ITEM_CONSUMABLE,
    ITEM_QUEST
};

enum QuestStatus : u8 {
    QUEST_LOCKED = 0,
    QUEST_ACTIVE,
    QUEST_READY,
    QUEST_COMPLETED
};

enum QuestGoalType : u8 {
    GOAL_NONE = 0,
    GOAL_COLLECT_ITEM,
    GOAL_VISIT_ZONE,
    GOAL_TALK_NPC
};

enum RpgPanelMode : u8 {
    RPG_PANEL_NONE = 0,
    RPG_PANEL_DIALOGUE,
    RPG_PANEL_INVENTORY,
    RPG_PANEL_JOURNAL
};

enum RpgEventFlags : u32 {
    RPG_EVT_NONE           = 0,
    RPG_EVT_INTERACT       = 1u << 0,
    RPG_EVT_ITEM_PICKUP    = 1u << 1,
    RPG_EVT_ITEM_USE       = 1u << 2,
    RPG_EVT_QUEST_UPDATE   = 1u << 3,
    RPG_EVT_QUEST_COMPLETE = 1u << 4,
    RPG_EVT_SAVE_OK        = 1u << 5,
    RPG_EVT_LOAD_OK        = 1u << 6
};

struct ItemDef {
    char id[32]{};
    char name[32]{};
    char desc[64]{};
    ItemKind kind = ITEM_MISC;
    i32 heal_hp = 0;
    i32 value = 0;
    ColorRGB color{ 240, 200, 90 };
};

struct InventorySlot {
    char item_id[32]{};
    i32 count = 0;
};

struct QuestDef {
    char id[32]{};
    char title[40]{};
    char objective[64]{};
    char ready_text[64]{};
    QuestGoalType goal_type = GOAL_NONE;
    char goal_target[32]{};
    i32 goal_count = 1;
    bool consume_goal_item = false;
    i32 reward_xp = 25;
    i32 reward_gold = 10;
    char reward_item[32]{};
    i32 reward_item_qty = 0;
    QuestStatus status = QUEST_LOCKED;
};

struct DialogueChoice {
    char text[48]{};
    char next_node[32]{};
    char req_flag[32]{};
    char req_not_flag[32]{};
    char req_quest[32]{};
    i32  req_quest_status = -1; // -1 = ignora
    char start_quest[32]{};
    char complete_quest[32]{};
    char give_item[32]{};
    i32  give_qty = 0;
    char set_flag[32]{};
    i32  heal_hp = 0;
};

struct DialogueNode {
    char id[32]{};
    char speaker[32]{};
    char text[192]{};
    DialogueChoice choices[RPG_MAX_CHOICES]{};
    u32 choice_count = 0;
};

struct NpcDef {
    char id[32]{};
    char name[32]{};
    char zone_name[32]{};
    i32 zone_idx = -1;
    Vec3 pos{};
    f32 yaw = 0.0f;
    bool auto_ground = true;
    f32 interact_radius = 2.6f;
    ColorRGB tunic_color{ 70, 125, 165 };
    ColorRGB accent_color{ 215, 185, 95 };
    ColorRGB skin_color{ 230, 195, 165 };
    char quest_id[32]{};
    char default_node[32]{};
    char active_node[32]{};
    char ready_node[32]{};
    char done_node[32]{};
    f32 bob_phase = 0.0f;
};

struct WorldItemDef {
    char id[32]{};
    char item_id[32]{};
    char zone_name[32]{};
    i32 zone_idx = -1;
    Vec3 pos{};
    i32 count = 1;
    bool auto_ground = true;
    bool collected = false;
    f32 spin_angle = 0.0f;
};

struct RpgFlag {
    char name[32]{};
    bool value = false;
};

struct RpgState {
    // Catalogos e definicoes carregados de texto
    ItemDef item_defs[RPG_MAX_ITEMS]{};
    u32 item_def_count = 0;

    QuestDef quests[RPG_MAX_QUESTS]{};
    u32 quest_count = 0;

    DialogueNode dialogues[RPG_MAX_DIALOGUES]{};
    u32 dialogue_count = 0;

    NpcDef npcs[RPG_MAX_NPCS]{};
    u32 npc_count = 0;

    WorldItemDef world_items[RPG_MAX_WORLD_ITEMS]{};
    u32 world_item_count = 0;

    // Estado dinamico do jogador
    i32 hero_hp = 100;
    i32 hero_max_hp = 100;
    i32 hero_xp = 0;
    i32 hero_gold = 10;
    i32 hero_level = 1;

    InventorySlot inventory[RPG_MAX_INVENTORY]{};
    u32 inventory_count = 0;

    RpgFlag flags[RPG_MAX_FLAGS]{};
    u32 flag_count = 0;

    // UI e interacao
    RpgPanelMode panel = RPG_PANEL_NONE;
    i32 active_npc_idx = -1;
    i32 active_dialogue_idx = -1;
    i32 selected_idx = 0;

    i32 nearby_npc_idx = -1;
    i32 nearby_item_idx = -1;

    u32 frame_events = RPG_EVT_NONE;
    char toast_msg[96]{};
    f32 toast_timer = 0.0f;
    f32 time_sec = 0.0f;

    const char* save_file_path = "build/save_phase6.txt";
};

bool rpg_load_from_str(RpgState* rpg, Str source);
bool rpg_load_from_file(Arena* arena, RpgState* rpg, const char* path);
void rpg_bind_world_zones(RpgState* rpg, const World* world);

// Consultas e mutacoes de estado
const ItemDef* rpg_find_item_def(const RpgState* rpg, const char* id);
i32  rpg_find_quest_idx(const RpgState* rpg, const char* id);
i32  rpg_find_dialogue_idx(const RpgState* rpg, const char* id);
i32  rpg_find_npc_idx(const RpgState* rpg, const char* id);
bool rpg_get_flag(const RpgState* rpg, const char* name);
void rpg_set_flag(RpgState* rpg, const char* name, bool value);

i32  rpg_item_count(const RpgState* rpg, const char* item_id);
bool rpg_add_item(RpgState* rpg, const char* item_id, i32 qty);
bool rpg_remove_item(RpgState* rpg, const char* item_id, i32 qty);
bool rpg_use_inventory_slot(RpgState* rpg, u32 slot_idx);
void rpg_add_xp(RpgState* rpg, i32 amount);
void rpg_set_toast(RpgState* rpg, const char* msg, f32 duration_sec = 2.4f);

// Fluxo de interacao, dialogos e missoes
void rpg_update_quests(RpgState* rpg, i32 active_zone, const World* world);
bool rpg_start_dialogue(RpgState* rpg, i32 npc_idx);
bool rpg_choose_dialogue_option(RpgState* rpg, i32 visible_option_idx);
bool rpg_interact_nearest(RpgState* rpg, const Character* hero, const World* world);
void rpg_resolve_hero_collision(const RpgState* rpg, Character* hero);

// Retorna true se o RPG estiver com painel aberto ou consumiu a entrada no frame
bool rpg_handle_input(
    RpgState* rpg,
    Character* hero,
    SpringArmCamera* spring_cam,
    World* world,
    const InputState& in,
    bool allow_interactions
);
void rpg_update(RpgState* rpg, const Character* hero, const World* world, f32 dt);

// Save / Load em texto
bool rpg_save_to_file(const RpgState* rpg, const Character* hero, const World* world, const char* path);
bool rpg_load_save_from_str(RpgState* rpg, Character* hero, SpringArmCamera* cam, World* world, Str source);
bool rpg_load_save_from_file(RpgState* rpg, Character* hero, SpringArmCamera* cam, World* world, const char* path);

// Renderizacao 3D e UI 2D
void rpg_render_world(const RpgState* rpg, const World* world, Renderer3D* r);
void rpg_draw_ui(
    const RpgState* rpg,
    const World* world,
    const EditorState* editor,
    bool hud_visible,
    const char* font_name,
    Framebuffer* fb
);
