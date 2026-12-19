#include "rpg.h"
#include "../core/parser.h"
#include "../render/hud.h"

#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <cmath>
#include <algorithm>

static void rpg_copy_str(char* dst, size_t dst_sz, Str s) {
    if (!dst || dst_sz == 0) return;
    size_t n = (s.len < dst_sz - 1) ? s.len : (dst_sz - 1);
    if (n > 0 && s.data) std::memcpy(dst, s.data, n);
    dst[n] = '\0';
}

static void rpg_copy_cstr(char* dst, size_t dst_sz, const char* src) {
    if (!dst || dst_sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = std::strlen(src);
    size_t n = (len < dst_sz - 1) ? len : (dst_sz - 1);
    if (n > 0) std::memcpy(dst, src, n);
    dst[n] = '\0';
}

static bool read_token_text(Lexer* lex, Str* out) {
    TokenKind pk = lexer_peek(lex).kind;
    if (pk == TOK_STRING) return lexer_read_str(lex, out);
    if (pk == TOK_IDENT) {
        Token t = lexer_next(lex);
        if (out) *out = t.text;
        return true;
    }
    return false;
}

static f32 dist_xz(Vec3 a, Vec3 b) {
    f32 dx = a.x - b.x;
    f32 dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

static const char* item_kind_tag(ItemKind k) {
    switch (k) {
        case ITEM_CONSUMABLE: return "[CONS]";
        case ITEM_QUEST:      return "[MISS]";
        default:              return "[ITEM]";
    }
}

static const char* quest_status_tag(QuestStatus st) {
    switch (st) {
        case QUEST_ACTIVE:    return "ATIVA";
        case QUEST_READY:     return "PRONTA";
        case QUEST_COMPLETED: return "OK";
        default:              return "BLOQ";
    }
}

void rpg_set_toast(RpgState* rpg, const char* msg, f32 duration_sec) {
    if (!rpg || !msg) return;
    rpg_copy_cstr(rpg->toast_msg, sizeof(rpg->toast_msg), msg);
    rpg->toast_timer = duration_sec;
}

const ItemDef* rpg_find_item_def(const RpgState* rpg, const char* id) {
    if (!rpg || !id || id[0] == '\0') return nullptr;
    for (u32 i = 0; i < rpg->item_def_count; ++i) {
        if (std::strcmp(rpg->item_defs[i].id, id) == 0) return &rpg->item_defs[i];
    }
    return nullptr;
}

i32 rpg_find_quest_idx(const RpgState* rpg, const char* id) {
    if (!rpg || !id || id[0] == '\0') return -1;
    for (u32 i = 0; i < rpg->quest_count; ++i) {
        if (std::strcmp(rpg->quests[i].id, id) == 0) return static_cast<i32>(i);
    }
    return -1;
}

i32 rpg_find_dialogue_idx(const RpgState* rpg, const char* id) {
    if (!rpg || !id || id[0] == '\0') return -1;
    for (u32 i = 0; i < rpg->dialogue_count; ++i) {
        if (std::strcmp(rpg->dialogues[i].id, id) == 0) return static_cast<i32>(i);
    }
    return -1;
}

i32 rpg_find_npc_idx(const RpgState* rpg, const char* id) {
    if (!rpg || !id || id[0] == '\0') return -1;
    for (u32 i = 0; i < rpg->npc_count; ++i) {
        if (std::strcmp(rpg->npcs[i].id, id) == 0) return static_cast<i32>(i);
    }
    return -1;
}

bool rpg_get_flag(const RpgState* rpg, const char* name) {
    if (!rpg || !name || name[0] == '\0') return false;
    for (u32 i = 0; i < rpg->flag_count; ++i) {
        if (std::strcmp(rpg->flags[i].name, name) == 0) return rpg->flags[i].value;
    }
    return false;
}

void rpg_set_flag(RpgState* rpg, const char* name, bool value) {
    if (!rpg || !name || name[0] == '\0') return;
    for (u32 i = 0; i < rpg->flag_count; ++i) {
        if (std::strcmp(rpg->flags[i].name, name) == 0) {
            rpg->flags[i].value = value;
            return;
        }
    }
    if (rpg->flag_count < RPG_MAX_FLAGS) {
        RpgFlag& f = rpg->flags[rpg->flag_count++];
        rpg_copy_cstr(f.name, sizeof(f.name), name);
        f.value = value;
    }
}

i32 rpg_item_count(const RpgState* rpg, const char* item_id) {
    if (!rpg || !item_id || item_id[0] == '\0') return 0;
    for (u32 i = 0; i < rpg->inventory_count; ++i) {
        if (std::strcmp(rpg->inventory[i].item_id, item_id) == 0) {
            return rpg->inventory[i].count;
        }
    }
    return 0;
}

bool rpg_add_item(RpgState* rpg, const char* item_id, i32 qty) {
    if (!rpg || !item_id || item_id[0] == '\0' || qty <= 0) return false;
    if (!rpg_find_item_def(rpg, item_id)) return false;

    for (u32 i = 0; i < rpg->inventory_count; ++i) {
        if (std::strcmp(rpg->inventory[i].item_id, item_id) == 0) {
            rpg->inventory[i].count += qty;
            return true;
        }
    }
    if (rpg->inventory_count >= RPG_MAX_INVENTORY) return false;
    InventorySlot& s = rpg->inventory[rpg->inventory_count++];
    rpg_copy_cstr(s.item_id, sizeof(s.item_id), item_id);
    s.count = qty;
    return true;
}

bool rpg_remove_item(RpgState* rpg, const char* item_id, i32 qty) {
    if (!rpg || !item_id || qty <= 0) return false;
    for (u32 i = 0; i < rpg->inventory_count; ++i) {
        if (std::strcmp(rpg->inventory[i].item_id, item_id) == 0) {
            if (rpg->inventory[i].count < qty) return false;
            rpg->inventory[i].count -= qty;
            if (rpg->inventory[i].count <= 0) {
                for (u32 j = i; j + 1 < rpg->inventory_count; ++j) {
                    rpg->inventory[j] = rpg->inventory[j + 1];
                }
                rpg->inventory_count--;
                rpg->inventory[rpg->inventory_count] = InventorySlot{};
            }
            return true;
        }
    }
    return false;
}

void rpg_add_xp(RpgState* rpg, i32 amount) {
    if (!rpg || amount <= 0) return;
    rpg->hero_xp += amount;
    bool leveled = false;
    while (rpg->hero_xp >= rpg->hero_level * 100) {
        rpg->hero_xp -= rpg->hero_level * 100;
        rpg->hero_level++;
        rpg->hero_max_hp += 15;
        rpg->hero_hp = rpg->hero_max_hp;
        leveled = true;
    }
    if (leveled) {
        char msg[96]{};
        std::snprintf(msg, sizeof(msg), "SUBIU PARA O NIVEL %d!", rpg->hero_level);
        rpg_set_toast(rpg, msg, 3.0f);
    }
}

bool rpg_use_inventory_slot(RpgState* rpg, u32 slot_idx) {
    if (!rpg || slot_idx >= rpg->inventory_count) return false;
    const InventorySlot& slot = rpg->inventory[slot_idx];
    const ItemDef* def = rpg_find_item_def(rpg, slot.item_id);
    if (!def) return false;

    if (def->kind == ITEM_QUEST) {
        rpg_set_toast(rpg, "ITEM DE MISSAO NAO PODE SER USADO", 2.0f);
        return false;
    }
    if (def->kind != ITEM_CONSUMABLE) {
        rpg_set_toast(rpg, "ESTE ITEM NAO PODE SER USADO", 2.0f);
        return false;
    }
    if (def->heal_hp > 0) {
        if (rpg->hero_hp >= rpg->hero_max_hp) {
            rpg_set_toast(rpg, "HP JA ESTA CHEIO", 1.8f);
            return false;
        }
        i32 old_hp = rpg->hero_hp;
        rpg->hero_hp = std::min(rpg->hero_max_hp, rpg->hero_hp + def->heal_hp);
        i32 gained = rpg->hero_hp - old_hp;
        rpg_remove_item(rpg, slot.item_id, 1);
        rpg->frame_events |= RPG_EVT_ITEM_USE;
        char msg[96]{};
        std::snprintf(msg, sizeof(msg), "USOU %.30s (+%d HP)", def->name, gained);
        rpg_set_toast(rpg, msg, 2.2f);
        return true;
    }
    return false;
}

// === Parser de assets/rpg_phase6.txt ===

static bool parse_item_block(Lexer* lex, ItemDef* out) {
    Str id{};
    if (!read_token_text(lex, &id) || !lexer_expect_kind(lex, TOK_LBRACE)) return false;
    ItemDef d{};
    rpg_copy_str(d.id, sizeof(d.id), id);
    rpg_copy_str(d.name, sizeof(d.name), id);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "name")) {
            Str s{};
            if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(d.name, sizeof(d.name), s);
        } else if (str_eq_lit(k.text, "desc")) {
            Str s{};
            if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(d.desc, sizeof(d.desc), s);
        } else if (str_eq_lit(k.text, "kind")) {
            Str s{};
            if (!read_token_text(lex, &s)) return false;
            if (str_eq_lit(s, "consumable")) d.kind = ITEM_CONSUMABLE;
            else if (str_eq_lit(s, "quest")) d.kind = ITEM_QUEST;
            else d.kind = ITEM_MISC;
        } else if (str_eq_lit(k.text, "heal_hp")) {
            if (!lexer_read_i32(lex, &d.heal_hp)) return false;
        } else if (str_eq_lit(k.text, "value")) {
            if (!lexer_read_i32(lex, &d.value)) return false;
        } else if (str_eq_lit(k.text, "color")) {
            if (!parse_rgb(lex, &d.color)) return false;
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = d;
    return true;
}

static bool parse_quest_block(Lexer* lex, QuestDef* out) {
    Str id{};
    if (!read_token_text(lex, &id) || !lexer_expect_kind(lex, TOK_LBRACE)) return false;
    QuestDef q{};
    rpg_copy_str(q.id, sizeof(q.id), id);
    rpg_copy_str(q.title, sizeof(q.title), id);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "title")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(q.title, sizeof(q.title), s);
        } else if (str_eq_lit(k.text, "objective")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(q.objective, sizeof(q.objective), s);
        } else if (str_eq_lit(k.text, "ready_text")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(q.ready_text, sizeof(q.ready_text), s);
        } else if (str_eq_lit(k.text, "goal_type")) {
            Str s{}; if (!read_token_text(lex, &s)) return false;
            if (str_eq_lit(s, "collect_item")) q.goal_type = GOAL_COLLECT_ITEM;
            else if (str_eq_lit(s, "visit_zone")) q.goal_type = GOAL_VISIT_ZONE;
            else if (str_eq_lit(s, "talk_npc")) q.goal_type = GOAL_TALK_NPC;
            else q.goal_type = GOAL_NONE;
        } else if (str_eq_lit(k.text, "goal_target")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(q.goal_target, sizeof(q.goal_target), s);
        } else if (str_eq_lit(k.text, "goal_count")) {
            if (!lexer_read_i32(lex, &q.goal_count)) return false;
        } else if (str_eq_lit(k.text, "consume_goal_item")) {
            i32 v = 0; if (!lexer_read_i32(lex, &v)) return false;
            q.consume_goal_item = (v != 0);
        } else if (str_eq_lit(k.text, "reward_xp")) {
            if (!lexer_read_i32(lex, &q.reward_xp)) return false;
        } else if (str_eq_lit(k.text, "reward_gold")) {
            if (!lexer_read_i32(lex, &q.reward_gold)) return false;
        } else if (str_eq_lit(k.text, "reward_item")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(q.reward_item, sizeof(q.reward_item), s);
        } else if (str_eq_lit(k.text, "reward_item_qty")) {
            if (!lexer_read_i32(lex, &q.reward_item_qty)) return false;
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = q;
    return true;
}

static bool parse_choice_block(Lexer* lex, DialogueChoice* out) {
    if (!lexer_expect_kind(lex, TOK_LBRACE)) return false;
    DialogueChoice c{};
    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "text")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.text, sizeof(c.text), s);
        } else if (str_eq_lit(k.text, "next_node")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.next_node, sizeof(c.next_node), s);
        } else if (str_eq_lit(k.text, "req_flag")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.req_flag, sizeof(c.req_flag), s);
        } else if (str_eq_lit(k.text, "req_not_flag")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.req_not_flag, sizeof(c.req_not_flag), s);
        } else if (str_eq_lit(k.text, "req_quest")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.req_quest, sizeof(c.req_quest), s);
            if (!lexer_read_i32(lex, &c.req_quest_status)) return false;
        } else if (str_eq_lit(k.text, "start_quest")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.start_quest, sizeof(c.start_quest), s);
        } else if (str_eq_lit(k.text, "complete_quest")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.complete_quest, sizeof(c.complete_quest), s);
        } else if (str_eq_lit(k.text, "give_item")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.give_item, sizeof(c.give_item), s);
            if (!lexer_read_i32(lex, &c.give_qty)) return false;
        } else if (str_eq_lit(k.text, "set_flag")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(c.set_flag, sizeof(c.set_flag), s);
        } else if (str_eq_lit(k.text, "heal_hp")) {
            if (!lexer_read_i32(lex, &c.heal_hp)) return false;
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = c;
    return true;
}

static bool parse_dialogue_block(Lexer* lex, DialogueNode* out) {
    Str id{};
    if (!read_token_text(lex, &id) || !lexer_expect_kind(lex, TOK_LBRACE)) return false;
    DialogueNode d{};
    rpg_copy_str(d.id, sizeof(d.id), id);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "speaker")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(d.speaker, sizeof(d.speaker), s);
        } else if (str_eq_lit(k.text, "text")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(d.text, sizeof(d.text), s);
        } else if (str_eq_lit(k.text, "choice")) {
            DialogueChoice c{};
            if (!parse_choice_block(lex, &c)) return false;
            if (d.choice_count < RPG_MAX_CHOICES) {
                d.choices[d.choice_count++] = c;
            }
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = d;
    return true;
}

static bool parse_npc_block(Lexer* lex, NpcDef* out) {
    Str id{};
    if (!read_token_text(lex, &id) || !lexer_expect_kind(lex, TOK_LBRACE)) return false;
    NpcDef n{};
    rpg_copy_str(n.id, sizeof(n.id), id);
    rpg_copy_str(n.name, sizeof(n.name), id);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "name")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.name, sizeof(n.name), s);
        } else if (str_eq_lit(k.text, "zone")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.zone_name, sizeof(n.zone_name), s);
        } else if (str_eq_lit(k.text, "pos")) {
            if (!parse_vec3(lex, &n.pos)) return false;
        } else if (str_eq_lit(k.text, "yaw")) {
            if (!lexer_read_f32(lex, &n.yaw)) return false;
        } else if (str_eq_lit(k.text, "auto_ground")) {
            i32 v = 1; if (!lexer_read_i32(lex, &v)) return false;
            n.auto_ground = (v != 0);
        } else if (str_eq_lit(k.text, "interact_radius")) {
            if (!lexer_read_f32(lex, &n.interact_radius)) return false;
        } else if (str_eq_lit(k.text, "tunic_color")) {
            if (!parse_rgb(lex, &n.tunic_color)) return false;
        } else if (str_eq_lit(k.text, "accent_color")) {
            if (!parse_rgb(lex, &n.accent_color)) return false;
        } else if (str_eq_lit(k.text, "skin_color")) {
            if (!parse_rgb(lex, &n.skin_color)) return false;
        } else if (str_eq_lit(k.text, "quest")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.quest_id, sizeof(n.quest_id), s);
        } else if (str_eq_lit(k.text, "default_node")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.default_node, sizeof(n.default_node), s);
        } else if (str_eq_lit(k.text, "active_node")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.active_node, sizeof(n.active_node), s);
        } else if (str_eq_lit(k.text, "ready_node")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.ready_node, sizeof(n.ready_node), s);
        } else if (str_eq_lit(k.text, "done_node")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(n.done_node, sizeof(n.done_node), s);
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = n;
    return true;
}

static bool parse_world_item_block(Lexer* lex, WorldItemDef* out) {
    Str id{};
    if (!read_token_text(lex, &id) || !lexer_expect_kind(lex, TOK_LBRACE)) return false;
    WorldItemDef wi{};
    rpg_copy_str(wi.id, sizeof(wi.id), id);

    while (lexer_peek(lex).kind != TOK_RBRACE && lexer_peek(lex).kind != TOK_EOF) {
        Token k = lexer_next(lex);
        if (str_eq_lit(k.text, "item")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(wi.item_id, sizeof(wi.item_id), s);
        } else if (str_eq_lit(k.text, "zone")) {
            Str s{}; if (!lexer_read_str(lex, &s)) return false;
            rpg_copy_str(wi.zone_name, sizeof(wi.zone_name), s);
        } else if (str_eq_lit(k.text, "pos")) {
            if (!parse_vec3(lex, &wi.pos)) return false;
        } else if (str_eq_lit(k.text, "count")) {
            if (!lexer_read_i32(lex, &wi.count)) return false;
        } else if (str_eq_lit(k.text, "auto_ground")) {
            i32 v = 1; if (!lexer_read_i32(lex, &v)) return false;
            wi.auto_ground = (v != 0);
        } else if (lexer_peek(lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(lex)) return false;
        }
    }
    if (!lexer_expect_kind(lex, TOK_RBRACE)) return false;
    *out = wi;
    return true;
}

bool rpg_load_from_str(RpgState* rpg, Str source) {
    if (!rpg || !source.data) return false;
    *rpg = RpgState{};

    Lexer lex = lexer_init(source);
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) return false;

        if (str_eq_lit(top.text, "player_defaults")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) return false;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "hp")) lexer_read_i32(&lex, &rpg->hero_hp);
                else if (str_eq_lit(k.text, "max_hp")) lexer_read_i32(&lex, &rpg->hero_max_hp);
                else if (str_eq_lit(k.text, "level")) lexer_read_i32(&lex, &rpg->hero_level);
                else if (str_eq_lit(k.text, "gold")) lexer_read_i32(&lex, &rpg->hero_gold);
            }
            if (!lexer_expect_kind(&lex, TOK_RBRACE)) return false;
        } else if (str_eq_lit(top.text, "item")) {
            ItemDef def{};
            if (!parse_item_block(&lex, &def)) return false;
            if (rpg->item_def_count < RPG_MAX_ITEMS) rpg->item_defs[rpg->item_def_count++] = def;
        } else if (str_eq_lit(top.text, "quest")) {
            QuestDef q{};
            if (!parse_quest_block(&lex, &q)) return false;
            if (rpg->quest_count < RPG_MAX_QUESTS) rpg->quests[rpg->quest_count++] = q;
        } else if (str_eq_lit(top.text, "dialogue")) {
            DialogueNode d{};
            if (!parse_dialogue_block(&lex, &d)) return false;
            if (rpg->dialogue_count < RPG_MAX_DIALOGUES) rpg->dialogues[rpg->dialogue_count++] = d;
        } else if (str_eq_lit(top.text, "npc")) {
            NpcDef n{};
            if (!parse_npc_block(&lex, &n)) return false;
            n.bob_phase = static_cast<f32>(rpg->npc_count) * 1.7f;
            if (rpg->npc_count < RPG_MAX_NPCS) rpg->npcs[rpg->npc_count++] = n;
        } else if (str_eq_lit(top.text, "world_item")) {
            WorldItemDef wi{};
            if (!parse_world_item_block(&lex, &wi)) return false;
            wi.spin_angle = static_cast<f32>(rpg->world_item_count) * 1.3f;
            if (rpg->world_item_count < RPG_MAX_WORLD_ITEMS) rpg->world_items[rpg->world_item_count++] = wi;
        } else {
            if (!lexer_skip_block(&lex)) return false;
        }
    }

    if (rpg->hero_max_hp < 1) rpg->hero_max_hp = 100;
    if (rpg->hero_hp < 1) rpg->hero_hp = rpg->hero_max_hp;
    if (rpg->hero_hp > rpg->hero_max_hp) rpg->hero_hp = rpg->hero_max_hp;
    if (rpg->hero_level < 1) rpg->hero_level = 1;
    return true;
}

bool rpg_load_from_file(Arena* arena, RpgState* rpg, const char* path) {
    if (!arena || !rpg || !path) return false;
    Str src = file_read_all(arena, path);
    if (!src.data) return false;
    return rpg_load_from_str(rpg, src);
}

void rpg_bind_world_zones(RpgState* rpg, const World* world) {
    if (!rpg || !world) return;
    for (u32 i = 0; i < rpg->npc_count; ++i) {
        NpcDef& n = rpg->npcs[i];
        n.zone_idx = world_find_zone(world, str_lit(n.zone_name));
        if (n.zone_idx >= 0 && n.auto_ground && world->zones[n.zone_idx].is_exterior) {
            n.pos.y = terrain_sample_height(&world->terrain, n.pos.x, n.pos.z);
        }
    }
    for (u32 i = 0; i < rpg->world_item_count; ++i) {
        WorldItemDef& wi = rpg->world_items[i];
        wi.zone_idx = world_find_zone(world, str_lit(wi.zone_name));
        if (wi.zone_idx >= 0 && wi.auto_ground && world->zones[wi.zone_idx].is_exterior) {
            wi.pos.y = terrain_sample_height(&world->terrain, wi.pos.x, wi.pos.z);
        }
    }
}

// === Logica de Missoes e Dialogo ===

static bool is_choice_visible(const RpgState* rpg, const DialogueChoice& c) {
    if (c.req_flag[0] != '\0' && !rpg_get_flag(rpg, c.req_flag)) return false;
    if (c.req_not_flag[0] != '\0' && rpg_get_flag(rpg, c.req_not_flag)) return false;
    if (c.req_quest[0] != '\0' && c.req_quest_status >= 0) {
        i32 qi = rpg_find_quest_idx(rpg, c.req_quest);
        if (qi < 0 || static_cast<i32>(rpg->quests[qi].status) != c.req_quest_status) return false;
    }
    return true;
}

static u32 collect_visible_choices(const RpgState* rpg, const DialogueNode& node, i32 out_indices[RPG_MAX_CHOICES]) {
    u32 count = 0;
    for (u32 i = 0; i < node.choice_count; ++i) {
        if (is_choice_visible(rpg, node.choices[i])) {
            out_indices[count++] = static_cast<i32>(i);
        }
    }
    return count;
}

void rpg_update_quests(RpgState* rpg, i32 active_zone, const World* world) {
    if (!rpg) return;
    for (u32 i = 0; i < rpg->quest_count; ++i) {
        QuestDef& q = rpg->quests[i];
        if (q.status != QUEST_ACTIVE) continue;

        bool met = false;
        if (q.goal_type == GOAL_COLLECT_ITEM) {
            met = (rpg_item_count(rpg, q.goal_target) >= q.goal_count);
        } else if (q.goal_type == GOAL_VISIT_ZONE && world && active_zone >= 0 &&
                   active_zone < static_cast<i32>(world->zone_count)) {
            met = (std::strcmp(world->zones[active_zone].name, q.goal_target) == 0);
        }

        if (met) {
            q.status = QUEST_READY;
            rpg->frame_events |= RPG_EVT_QUEST_UPDATE;
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "MISSAO PRONTA: %.38s", q.title);
            rpg_set_toast(rpg, msg, 2.8f);
        }
    }
}

bool rpg_start_dialogue(RpgState* rpg, i32 npc_idx) {
    if (!rpg || npc_idx < 0 || npc_idx >= static_cast<i32>(rpg->npc_count)) return false;
    const NpcDef& npc = rpg->npcs[npc_idx];

    // Atualiza missoes do tipo talk_npc
    for (u32 i = 0; i < rpg->quest_count; ++i) {
        QuestDef& q = rpg->quests[i];
        if (q.status == QUEST_ACTIVE && q.goal_type == GOAL_TALK_NPC &&
            std::strcmp(q.goal_target, npc.id) == 0) {
            q.status = QUEST_READY;
            rpg->frame_events |= RPG_EVT_QUEST_UPDATE;
        }
    }

    const char* node_id = npc.default_node;
    if (npc.quest_id[0] != '\0') {
        i32 qi = rpg_find_quest_idx(rpg, npc.quest_id);
        if (qi >= 0) {
            QuestStatus qs = rpg->quests[qi].status;
            if (qs == QUEST_READY && npc.ready_node[0] != '\0') node_id = npc.ready_node;
            else if (qs == QUEST_ACTIVE && npc.active_node[0] != '\0') node_id = npc.active_node;
            else if (qs == QUEST_COMPLETED && npc.done_node[0] != '\0') node_id = npc.done_node;
        }
    }

    i32 di = rpg_find_dialogue_idx(rpg, node_id);
    if (di < 0) return false;

    rpg->panel = RPG_PANEL_DIALOGUE;
    rpg->active_npc_idx = npc_idx;
    rpg->active_dialogue_idx = di;
    rpg->selected_idx = 0;
    rpg->frame_events |= RPG_EVT_INTERACT;
    return true;
}

bool rpg_choose_dialogue_option(RpgState* rpg, i32 visible_option_idx) {
    if (!rpg || rpg->panel != RPG_PANEL_DIALOGUE) return false;
    if (rpg->active_dialogue_idx < 0 || rpg->active_dialogue_idx >= static_cast<i32>(rpg->dialogue_count)) {
        rpg->panel = RPG_PANEL_NONE;
        return false;
    }

    const DialogueNode& node = rpg->dialogues[rpg->active_dialogue_idx];
    i32 vis[RPG_MAX_CHOICES]{};
    u32 vis_count = collect_visible_choices(rpg, node, vis);
    if (vis_count == 0) {
        rpg->panel = RPG_PANEL_NONE;
        rpg->active_npc_idx = -1;
        rpg->active_dialogue_idx = -1;
        return true;
    }
    if (visible_option_idx < 0 || static_cast<u32>(visible_option_idx) >= vis_count) return false;

    DialogueChoice c = node.choices[vis[visible_option_idx]];

    if (c.set_flag[0] != '\0') {
        rpg_set_flag(rpg, c.set_flag, true);
    }
    if (c.give_item[0] != '\0' && c.give_qty > 0) {
        if (rpg_add_item(rpg, c.give_item, c.give_qty)) {
            const ItemDef* def = rpg_find_item_def(rpg, c.give_item);
            rpg->frame_events |= RPG_EVT_ITEM_PICKUP;
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "+%d %.32s", c.give_qty, def ? def->name : c.give_item);
            rpg_set_toast(rpg, msg, 2.4f);
        }
    }
    if (c.heal_hp != 0) {
        rpg->hero_hp = clampf(static_cast<f32>(rpg->hero_hp + c.heal_hp), 1.0f, static_cast<f32>(rpg->hero_max_hp)) > 0.0f
            ? std::max(1, std::min(rpg->hero_max_hp, rpg->hero_hp + c.heal_hp))
            : 1;
        if (c.heal_hp > 0) rpg_set_toast(rpg, "HP RESTAURADO!", 2.0f);
    }
    if (c.start_quest[0] != '\0') {
        i32 qi = rpg_find_quest_idx(rpg, c.start_quest);
        if (qi >= 0 && rpg->quests[qi].status == QUEST_LOCKED) {
            rpg->quests[qi].status = QUEST_ACTIVE;
            rpg->frame_events |= RPG_EVT_QUEST_UPDATE;
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "NOVA MISSAO: %.38s", rpg->quests[qi].title);
            rpg_set_toast(rpg, msg, 2.8f);
        }
    }
    if (c.complete_quest[0] != '\0') {
        i32 qi = rpg_find_quest_idx(rpg, c.complete_quest);
        if (qi >= 0 && rpg->quests[qi].status == QUEST_READY) {
            QuestDef& q = rpg->quests[qi];
            if (q.consume_goal_item && q.goal_type == GOAL_COLLECT_ITEM) {
                rpg_remove_item(rpg, q.goal_target, q.goal_count);
            }
            q.status = QUEST_COMPLETED;
            rpg->hero_gold += q.reward_gold;
            if (q.reward_item[0] != '\0' && q.reward_item_qty > 0) {
                rpg_add_item(rpg, q.reward_item, q.reward_item_qty);
            }
            rpg->frame_events |= RPG_EVT_QUEST_COMPLETE;
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "CONCLUIDA: %.32s (+%dXP +%dG)", q.title, q.reward_xp, q.reward_gold);
            rpg_set_toast(rpg, msg, 3.0f);
            rpg_add_xp(rpg, q.reward_xp);
        }
    }

    rpg_update_quests(rpg, -1, nullptr);

    if (c.next_node[0] != '\0') {
        i32 next_di = rpg_find_dialogue_idx(rpg, c.next_node);
        if (next_di >= 0) {
            rpg->active_dialogue_idx = next_di;
            rpg->selected_idx = 0;
            return true;
        }
    }

    rpg->panel = RPG_PANEL_NONE;
    rpg->active_npc_idx = -1;
    rpg->active_dialogue_idx = -1;
    rpg->selected_idx = 0;
    return true;
}

static void refresh_nearby_targets(RpgState* rpg, const Character* hero, const World* world) {
    rpg->nearby_npc_idx = -1;
    rpg->nearby_item_idx = -1;
    if (!hero || !world) return;

    f32 best_npc_dist = 1e9f;
    for (u32 i = 0; i < rpg->npc_count; ++i) {
        const NpcDef& n = rpg->npcs[i];
        if (n.zone_idx != hero->zone) continue;
        f32 d = dist_xz(hero->pos, n.pos);
        if (d <= n.interact_radius && std::fabs(hero->pos.y - n.pos.y) < 2.2f && d < best_npc_dist) {
            best_npc_dist = d;
            rpg->nearby_npc_idx = static_cast<i32>(i);
        }
    }

    f32 best_item_dist = 1e9f;
    for (u32 i = 0; i < rpg->world_item_count; ++i) {
        const WorldItemDef& wi = rpg->world_items[i];
        if (wi.collected || wi.zone_idx != hero->zone) continue;
        f32 d = dist_xz(hero->pos, wi.pos);
        if (d <= 2.3f && std::fabs(hero->pos.y - wi.pos.y) < 2.4f && d < best_item_dist) {
            best_item_dist = d;
            rpg->nearby_item_idx = static_cast<i32>(i);
        }
    }
}

bool rpg_interact_nearest(RpgState* rpg, const Character* hero, const World* world) {
    if (!rpg || !hero || !world) return false;
    refresh_nearby_targets(rpg, hero, world);

    if (rpg->nearby_npc_idx < 0 && rpg->nearby_item_idx < 0) return false;

    f32 d_npc = (rpg->nearby_npc_idx >= 0) ? dist_xz(hero->pos, rpg->npcs[rpg->nearby_npc_idx].pos) : 1e9f;
    f32 d_itm = (rpg->nearby_item_idx >= 0) ? dist_xz(hero->pos, rpg->world_items[rpg->nearby_item_idx].pos) : 1e9f;

    if (rpg->nearby_item_idx >= 0 && d_itm <= d_npc) {
        WorldItemDef& wi = rpg->world_items[rpg->nearby_item_idx];
        if (rpg_add_item(rpg, wi.item_id, wi.count)) {
            wi.collected = true;
            rpg->frame_events |= RPG_EVT_ITEM_PICKUP;
            const ItemDef* def = rpg_find_item_def(rpg, wi.item_id);
            char msg[96]{};
            std::snprintf(msg, sizeof(msg), "+%d %.32s", wi.count, def ? def->name : wi.item_id);
            rpg_set_toast(rpg, msg, 2.5f);
            rpg_update_quests(rpg, hero->zone, world);
            return true;
        }
        return false;
    }

    if (rpg->nearby_npc_idx >= 0) {
        return rpg_start_dialogue(rpg, rpg->nearby_npc_idx);
    }
    return false;
}

void rpg_resolve_hero_collision(const RpgState* rpg, Character* hero) {
    if (!rpg || !hero) return;
    const f32 min_dist = hero->phys.radius + 0.36f;

    for (u32 i = 0; i < rpg->npc_count; ++i) {
        const NpcDef& n = rpg->npcs[i];
        if (n.zone_idx != hero->zone) continue;
        if (std::fabs(hero->pos.y - n.pos.y) > 1.8f) continue;

        f32 dx = hero->pos.x - n.pos.x;
        f32 dz = hero->pos.z - n.pos.z;
        f32 d2 = dx * dx + dz * dz;
        if (d2 < min_dist * min_dist) {
            f32 d = std::sqrt(d2);
            if (d < 1e-4f) { dx = 0.0f; dz = 1.0f; d = 1.0f; }
            f32 push = min_dist - d;
            hero->pos.x += (dx / d) * push;
            hero->pos.z += (dz / d) * push;
        }
    }
}

bool rpg_handle_input(
    RpgState* rpg,
    Character* hero,
    SpringArmCamera* spring_cam,
    World* world,
    const InputState& in,
    bool allow_interactions
) {
    if (!rpg || !hero || !world) return false;
    if (!allow_interactions) return false;

    // Save / Load rapido (F6 / F7 - fora do editor)
    if (in.pressed[KEY_F6]) {
        if (rpg_save_to_file(rpg, hero, world, rpg->save_file_path)) {
            rpg->frame_events |= RPG_EVT_SAVE_OK;
            rpg_set_toast(rpg, "JOGO SALVO [F6]", 2.2f);
        } else {
            rpg_set_toast(rpg, "FALHA AO SALVAR", 2.2f);
        }
        return rpg->panel != RPG_PANEL_NONE;
    }
    if (in.pressed[KEY_F7]) {
        if (rpg_load_save_from_file(rpg, hero, spring_cam, world, rpg->save_file_path)) {
            rpg->frame_events |= RPG_EVT_LOAD_OK;
            rpg_set_toast(rpg, "JOGO CARREGADO [F7]", 2.2f);
            rpg->panel = RPG_PANEL_NONE;
        } else {
            rpg_set_toast(rpg, "NENHUM SAVE ENCONTRADO", 2.2f);
        }
        return true;
    }

    if (rpg->panel == RPG_PANEL_NONE) {
        if (in.pressed[KEY_I]) {
            rpg->panel = RPG_PANEL_INVENTORY;
            rpg->selected_idx = 0;
            rpg->frame_events |= RPG_EVT_INTERACT;
            return true;
        }
        if (in.pressed[KEY_J]) {
            rpg->panel = RPG_PANEL_JOURNAL;
            rpg->selected_idx = 0;
            rpg->frame_events |= RPG_EVT_INTERACT;
            return true;
        }
        if (in.pressed[KEY_E]) {
            return rpg_interact_nearest(rpg, hero, world);
        }
        return false;
    }

    // Painel aberto: intercepta navegacao e ESC (nao fecha o jogo)
    if (in.pressed[KEY_ESCAPE]) {
        rpg->panel = RPG_PANEL_NONE;
        rpg->active_npc_idx = -1;
        rpg->active_dialogue_idx = -1;
        return true;
    }

    if (rpg->panel == RPG_PANEL_INVENTORY) {
        if (in.pressed[KEY_I]) { rpg->panel = RPG_PANEL_NONE; return true; }
        if (in.pressed[KEY_J]) { rpg->panel = RPG_PANEL_JOURNAL; rpg->selected_idx = 0; return true; }

        if (rpg->inventory_count > 0) {
            if (in.pressed[KEY_UP] || in.pressed[KEY_W]) {
                rpg->selected_idx = (rpg->selected_idx <= 0)
                    ? static_cast<i32>(rpg->inventory_count) - 1 : rpg->selected_idx - 1;
            }
            if (in.pressed[KEY_DOWN] || in.pressed[KEY_S]) {
                rpg->selected_idx = (rpg->selected_idx + 1) % static_cast<i32>(rpg->inventory_count);
            }
            if (in.pressed[KEY_ENTER] || in.pressed[KEY_E] || in.pressed[KEY_SPACE]) {
                rpg_use_inventory_slot(rpg, static_cast<u32>(rpg->selected_idx));
                if (rpg->selected_idx >= static_cast<i32>(rpg->inventory_count) && rpg->inventory_count > 0) {
                    rpg->selected_idx = static_cast<i32>(rpg->inventory_count) - 1;
                }
            }
        }
        return true;
    }

    if (rpg->panel == RPG_PANEL_JOURNAL) {
        if (in.pressed[KEY_J]) { rpg->panel = RPG_PANEL_NONE; return true; }
        if (in.pressed[KEY_I]) { rpg->panel = RPG_PANEL_INVENTORY; rpg->selected_idx = 0; return true; }

        i32 shown = 0;
        for (u32 i = 0; i < rpg->quest_count; ++i) {
            if (rpg->quests[i].status != QUEST_LOCKED) shown++;
        }
        if (shown > 0) {
            if (in.pressed[KEY_UP] || in.pressed[KEY_W]) {
                rpg->selected_idx = (rpg->selected_idx <= 0) ? (shown - 1) : rpg->selected_idx - 1;
            }
            if (in.pressed[KEY_DOWN] || in.pressed[KEY_S]) {
                rpg->selected_idx = (rpg->selected_idx + 1) % shown;
            }
        }
        return true;
    }

    if (rpg->panel == RPG_PANEL_DIALOGUE) {
        if (rpg->active_dialogue_idx < 0 || rpg->active_dialogue_idx >= static_cast<i32>(rpg->dialogue_count)) {
            rpg->panel = RPG_PANEL_NONE;
            return true;
        }
        const DialogueNode& node = rpg->dialogues[rpg->active_dialogue_idx];
        i32 vis[RPG_MAX_CHOICES]{};
        u32 vis_count = collect_visible_choices(rpg, node, vis);

        if (vis_count == 0) {
            if (in.pressed[KEY_ENTER] || in.pressed[KEY_E] || in.pressed[KEY_SPACE]) {
                rpg->panel = RPG_PANEL_NONE;
                rpg->active_npc_idx = -1;
                rpg->active_dialogue_idx = -1;
            }
            return true;
        }

        if (rpg->selected_idx >= static_cast<i32>(vis_count)) rpg->selected_idx = 0;
        if (in.pressed[KEY_UP] || in.pressed[KEY_W]) {
            rpg->selected_idx = (rpg->selected_idx <= 0)
                ? static_cast<i32>(vis_count) - 1 : rpg->selected_idx - 1;
        }
        if (in.pressed[KEY_DOWN] || in.pressed[KEY_S]) {
            rpg->selected_idx = (rpg->selected_idx + 1) % static_cast<i32>(vis_count);
        }

        if (in.pressed[KEY_1] && vis_count >= 1) { rpg_choose_dialogue_option(rpg, 0); return true; }
        if (in.pressed[KEY_2] && vis_count >= 2) { rpg_choose_dialogue_option(rpg, 1); return true; }
        if (in.pressed[KEY_3] && vis_count >= 3) { rpg_choose_dialogue_option(rpg, 2); return true; }
        if (in.pressed[KEY_4] && vis_count >= 4) { rpg_choose_dialogue_option(rpg, 3); return true; }

        if (in.pressed[KEY_ENTER] || in.pressed[KEY_E] || in.pressed[KEY_SPACE]) {
            rpg_choose_dialogue_option(rpg, rpg->selected_idx);
        }
        return true;
    }

    return false;
}

void rpg_update(RpgState* rpg, const Character* hero, const World* world, f32 dt) {
    if (!rpg) return;
    rpg->time_sec += dt;

    if (rpg->toast_timer > 0.0f) {
        rpg->toast_timer -= dt;
        if (rpg->toast_timer <= 0.0f) {
            rpg->toast_timer = 0.0f;
            rpg->toast_msg[0] = '\0';
        }
    }

    for (u32 i = 0; i < rpg->npc_count; ++i) {
        NpcDef& n = rpg->npcs[i];
        n.bob_phase += dt * 2.2f;
        if (world && n.zone_idx >= 0 && n.zone_idx < static_cast<i32>(world->zone_count) &&
            n.auto_ground && world->zones[n.zone_idx].is_exterior) {
            n.pos.y = terrain_sample_height(&world->terrain, n.pos.x, n.pos.z);
        }
        // Olha suavemente para o heroi quando ele esta proximo
        if (hero && hero->zone == n.zone_idx && dist_xz(hero->pos, n.pos) < 5.0f) {
            f32 dx = hero->pos.x - n.pos.x;
            f32 dz = hero->pos.z - n.pos.z;
            if (dx * dx + dz * dz > 0.01f) {
                n.yaw = std::atan2(dz, dx);
            }
        }
    }

    for (u32 i = 0; i < rpg->world_item_count; ++i) {
        WorldItemDef& wi = rpg->world_items[i];
        wi.spin_angle += dt * 1.8f;
        if (world && wi.zone_idx >= 0 && wi.zone_idx < static_cast<i32>(world->zone_count) &&
            wi.auto_ground && world->zones[wi.zone_idx].is_exterior) {
            wi.pos.y = terrain_sample_height(&world->terrain, wi.pos.x, wi.pos.z);
        }
    }

    if (hero && world) {
        refresh_nearby_targets(rpg, hero, world);
        rpg_update_quests(rpg, hero->zone, world);
    }
}

// === Save / Load em texto ===

struct RpgTextWriter {
    char* buf = nullptr;
    size_t cap = 0;
    size_t len = 0;
};

static void rtw_printf(RpgTextWriter* tw, const char* fmt, ...) {
    if (!tw || !tw->buf || tw->len >= tw->cap) return;
    va_list args;
    va_start(args, fmt);
    int n = std::vsnprintf(tw->buf + tw->len, tw->cap - tw->len, fmt, args);
    va_end(args);
    if (n > 0) {
        size_t add = static_cast<size_t>(n);
        if (tw->len + add >= tw->cap) tw->len = tw->cap - 1;
        else tw->len += add;
    }
}

bool rpg_save_to_file(const RpgState* rpg, const Character* hero, const World* world, const char* path) {
    if (!rpg || !hero || !world || !path) return false;

    Arena scratch = arena_create(64 * 1024);
    char* buf = static_cast<char*>(arena_alloc(&scratch, 60 * 1024, 1));
    if (!buf) {
        arena_destroy(&scratch);
        return false;
    }

    const char* zname = (hero->zone >= 0 && hero->zone < static_cast<i32>(world->zone_count))
        ? world->zones[hero->zone].name : "exterior";

    RpgTextWriter tw{ buf, 60 * 1024, 0 };
    rtw_printf(&tw, "# Save Engine3D - Fase 6\n\n");

    rtw_printf(&tw, "player {\n");
    rtw_printf(&tw, "    zone \"%s\"\n", zname);
    rtw_printf(&tw, "    pos %.3f %.3f %.3f\n", hero->pos.x, hero->pos.y, hero->pos.z);
    rtw_printf(&tw, "    yaw %.5f\n", hero->yaw);
    rtw_printf(&tw, "    hp %d\n", rpg->hero_hp);
    rtw_printf(&tw, "    max_hp %d\n", rpg->hero_max_hp);
    rtw_printf(&tw, "    xp %d\n", rpg->hero_xp);
    rtw_printf(&tw, "    gold %d\n", rpg->hero_gold);
    rtw_printf(&tw, "    level %d\n", rpg->hero_level);
    rtw_printf(&tw, "}\n\n");

    rtw_printf(&tw, "inventory [\n");
    for (u32 i = 0; i < rpg->inventory_count; ++i) {
        rtw_printf(&tw, "    \"%s\" %d\n", rpg->inventory[i].item_id, rpg->inventory[i].count);
    }
    rtw_printf(&tw, "]\n\n");

    rtw_printf(&tw, "quests [\n");
    for (u32 i = 0; i < rpg->quest_count; ++i) {
        rtw_printf(&tw, "    \"%s\" %d\n", rpg->quests[i].id, static_cast<i32>(rpg->quests[i].status));
    }
    rtw_printf(&tw, "]\n\n");

    rtw_printf(&tw, "flags [\n");
    for (u32 i = 0; i < rpg->flag_count; ++i) {
        rtw_printf(&tw, "    \"%s\" %d\n", rpg->flags[i].name, rpg->flags[i].value ? 1 : 0);
    }
    rtw_printf(&tw, "]\n\n");

    rtw_printf(&tw, "collected_items [\n");
    for (u32 i = 0; i < rpg->world_item_count; ++i) {
        if (rpg->world_items[i].collected) {
            rtw_printf(&tw, "    \"%s\"\n", rpg->world_items[i].id);
        }
    }
    rtw_printf(&tw, "]\n");

    bool ok = file_write_all(path, tw.buf, tw.len);
    arena_destroy(&scratch);
    return ok;
}

bool rpg_load_save_from_str(RpgState* rpg, Character* hero, SpringArmCamera* cam, World* world, Str source) {
    if (!rpg || !hero || !world || !source.data) return false;

    struct SaveData {
        bool has_player = false;
        char zone[32]{};
        Vec3 pos{};
        f32 yaw = -PI32 * 0.5f;
        i32 hp = 100, max_hp = 100, xp = 0, gold = 10, level = 1;

        InventorySlot inv[RPG_MAX_INVENTORY]{};
        u32 inv_count = 0;

        char q_ids[RPG_MAX_QUESTS][32]{};
        i32 q_st[RPG_MAX_QUESTS]{};
        u32 q_count = 0;

        RpgFlag flags[RPG_MAX_FLAGS]{};
        u32 flag_count = 0;

        char collected[RPG_MAX_WORLD_ITEMS][32]{};
        u32 collected_count = 0;
    };

    Arena scratch = arena_create(32 * 1024);
    SaveData* sd = arena_push_array<SaveData>(&scratch, 1);
    if (!sd) {
        arena_destroy(&scratch);
        return false;
    }

    Lexer lex = lexer_init(source);
    bool ok = true;
    while (lexer_peek(&lex).kind != TOK_EOF) {
        Token top = lexer_next(&lex);
        if (top.kind != TOK_IDENT) { ok = false; break; }

        if (str_eq_lit(top.text, "player")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACE)) { ok = false; break; }
            sd->has_player = true;
            while (lexer_peek(&lex).kind != TOK_RBRACE && lexer_peek(&lex).kind != TOK_EOF) {
                Token k = lexer_next(&lex);
                if (str_eq_lit(k.text, "zone")) {
                    Str s{}; if (!lexer_read_str(&lex, &s)) { ok = false; break; }
                    rpg_copy_str(sd->zone, sizeof(sd->zone), s);
                } else if (str_eq_lit(k.text, "pos")) {
                    if (!parse_vec3(&lex, &sd->pos)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "yaw")) {
                    if (!lexer_read_f32(&lex, &sd->yaw)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "hp")) {
                    if (!lexer_read_i32(&lex, &sd->hp)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "max_hp")) {
                    if (!lexer_read_i32(&lex, &sd->max_hp)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "xp")) {
                    if (!lexer_read_i32(&lex, &sd->xp)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "gold")) {
                    if (!lexer_read_i32(&lex, &sd->gold)) { ok = false; break; }
                } else if (str_eq_lit(k.text, "level")) {
                    if (!lexer_read_i32(&lex, &sd->level)) { ok = false; break; }
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACE)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "inventory")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                Str id{}; i32 cnt = 0;
                if (!lexer_read_str(&lex, &id) || !lexer_read_i32(&lex, &cnt)) { ok = false; break; }
                if (sd->inv_count < RPG_MAX_INVENTORY && cnt > 0) {
                    rpg_copy_str(sd->inv[sd->inv_count].item_id, sizeof(sd->inv[0].item_id), id);
                    sd->inv[sd->inv_count].count = cnt;
                    sd->inv_count++;
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "quests")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                Str id{}; i32 st = 0;
                if (!lexer_read_str(&lex, &id) || !lexer_read_i32(&lex, &st)) { ok = false; break; }
                if (sd->q_count < RPG_MAX_QUESTS) {
                    rpg_copy_str(sd->q_ids[sd->q_count], sizeof(sd->q_ids[0]), id);
                    sd->q_st[sd->q_count] = st;
                    sd->q_count++;
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "flags")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                Str name{}; i32 v = 0;
                if (!lexer_read_str(&lex, &name) || !lexer_read_i32(&lex, &v)) { ok = false; break; }
                if (sd->flag_count < RPG_MAX_FLAGS) {
                    rpg_copy_str(sd->flags[sd->flag_count].name, sizeof(sd->flags[0].name), name);
                    sd->flags[sd->flag_count].value = (v != 0);
                    sd->flag_count++;
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (str_eq_lit(top.text, "collected_items")) {
            if (!lexer_expect_kind(&lex, TOK_LBRACKET)) { ok = false; break; }
            while (lexer_peek(&lex).kind != TOK_RBRACKET && lexer_peek(&lex).kind != TOK_EOF) {
                Str id{};
                if (!lexer_read_str(&lex, &id)) { ok = false; break; }
                if (sd->collected_count < RPG_MAX_WORLD_ITEMS) {
                    rpg_copy_str(sd->collected[sd->collected_count], sizeof(sd->collected[0]), id);
                    sd->collected_count++;
                }
            }
            if (!ok || !lexer_expect_kind(&lex, TOK_RBRACKET)) { ok = false; break; }
        } else if (lexer_peek(&lex).kind == TOK_LBRACE) {
            if (!lexer_skip_block(&lex)) { ok = false; break; }
        } else {
            ok = false;
            break;
        }
    }

    if (!ok || !sd->has_player) {
        arena_destroy(&scratch);
        return false;
    }

    // Aplica o save validado ao estado ativo
    rpg->hero_max_hp = std::max(1, sd->max_hp);
    rpg->hero_hp     = std::max(1, std::min(rpg->hero_max_hp, sd->hp));
    rpg->hero_xp     = std::max(0, sd->xp);
    rpg->hero_gold   = std::max(0, sd->gold);
    rpg->hero_level  = std::max(1, sd->level);

    rpg->inventory_count = 0;
    for (u32 i = 0; i < sd->inv_count; ++i) {
        rpg_add_item(rpg, sd->inv[i].item_id, sd->inv[i].count);
    }

    for (u32 i = 0; i < rpg->quest_count; ++i) rpg->quests[i].status = QUEST_LOCKED;
    for (u32 i = 0; i < sd->q_count; ++i) {
        i32 qi = rpg_find_quest_idx(rpg, sd->q_ids[i]);
        if (qi >= 0 && sd->q_st[i] >= 0 && sd->q_st[i] <= 3) {
            rpg->quests[qi].status = static_cast<QuestStatus>(sd->q_st[i]);
        }
    }

    rpg->flag_count = 0;
    for (u32 i = 0; i < sd->flag_count; ++i) {
        rpg_set_flag(rpg, sd->flags[i].name, sd->flags[i].value);
    }

    for (u32 i = 0; i < rpg->world_item_count; ++i) rpg->world_items[i].collected = false;
    for (u32 i = 0; i < sd->collected_count; ++i) {
        for (u32 j = 0; j < rpg->world_item_count; ++j) {
            if (std::strcmp(rpg->world_items[j].id, sd->collected[i]) == 0) {
                rpg->world_items[j].collected = true;
                break;
            }
        }
    }

    i32 zidx = world_find_zone(world, str_lit(sd->zone));
    if (zidx >= 0) {
        world->active_zone = zidx;
        hero->zone = zidx;
    }
    character_spawn(hero, cam, world, sd->pos, sd->yaw);

    arena_destroy(&scratch);
    return true;
}

bool rpg_load_save_from_file(RpgState* rpg, Character* hero, SpringArmCamera* cam, World* world, const char* path) {
    if (!rpg || !hero || !world || !path) return false;
    Arena scratch = arena_create(64 * 1024);
    Str src = file_read_all(&scratch, path);
    bool ok = src.data && rpg_load_save_from_str(rpg, hero, cam, world, src);
    arena_destroy(&scratch);
    return ok;
}

// === Renderizacao 3D de NPCs e Coletaveis ===

static void submit_npc_part(Renderer3D* r, const Mesh* box, const Mat4& root, Vec3 pos, Vec3 scale, ColorRGB color) {
    Mat4 m = mat4_mul(root, mat4_trs(pos, { 0.0f, 0.0f, 0.0f }, scale));
    renderer_submit_mesh(r, box, m, color, 1.0f, TAG_CHARACTER);
}

void rpg_render_world(const RpgState* rpg, const World* world, Renderer3D* r) {
    if (!rpg || !world || !r) return;

    const Mesh* box_mesh = find_mesh_by_name(world->meshes, world->mesh_count, str_lit("box"));
    if (!box_mesh) return;
    const Mesh* crystal_mesh = find_mesh_by_name(world->meshes, world->mesh_count, str_lit("crystal"));

    // 1. NPCs low-poly
    for (u32 i = 0; i < rpg->npc_count; ++i) {
        const NpcDef& n = rpg->npcs[i];
        if (n.zone_idx != world->active_zone) continue;

        f32 model_yaw = (PI32 * 0.5f) - n.yaw;
        f32 breath = std::sin(n.bob_phase) * 0.025f;
        Mat4 root = mat4_mul(mat4_translate(n.pos), mat4_rotate_y(model_yaw));

        ColorRGB pants{ 58, 52, 62 };
        ColorRGB eyes{ 25, 22, 28 };

        submit_npc_part(r, box_mesh, root, { -0.12f, 0.32f, 0.0f }, { 0.17f, 0.64f, 0.19f }, pants);
        submit_npc_part(r, box_mesh, root, {  0.12f, 0.32f, 0.0f }, { 0.17f, 0.64f, 0.19f }, pants);
        submit_npc_part(r, box_mesh, root, {  0.00f, 0.96f + breath, 0.0f }, { 0.48f, 0.64f, 0.28f }, n.tunic_color);
        submit_npc_part(r, box_mesh, root, {  0.00f, 1.24f + breath, 0.0f }, { 0.54f, 0.13f, 0.32f }, n.accent_color);
        submit_npc_part(r, box_mesh, root, { -0.34f, 0.95f + breath, 0.0f }, { 0.15f, 0.52f, 0.17f }, n.tunic_color);
        submit_npc_part(r, box_mesh, root, {  0.34f, 0.95f + breath, 0.0f }, { 0.15f, 0.52f, 0.17f }, n.tunic_color);
        submit_npc_part(r, box_mesh, root, {  0.00f, 1.46f + breath, 0.0f }, { 0.32f, 0.32f, 0.32f }, n.skin_color);
        submit_npc_part(r, box_mesh, root, {  0.00f, 1.65f + breath, 0.0f }, { 0.36f, 0.10f, 0.36f }, n.accent_color);
        // Olhos voltados para +Z (frente local)
        submit_npc_part(r, box_mesh, root, { -0.07f, 1.48f + breath, 0.165f }, { 0.05f, 0.05f, 0.03f }, eyes);
        submit_npc_part(r, box_mesh, root, {  0.07f, 1.48f + breath, 0.165f }, { 0.05f, 0.05f, 0.03f }, eyes);
    }

    // 2. Itens coletaveis no chao/altar
    for (u32 i = 0; i < rpg->world_item_count; ++i) {
        const WorldItemDef& wi = rpg->world_items[i];
        if (wi.collected || wi.zone_idx != world->active_zone) continue;

        const ItemDef* def = rpg_find_item_def(rpg, wi.item_id);
        ColorRGB col = def ? def->color : ColorRGB{ 255, 220, 80 };
        f32 hover_y = wi.pos.y + 0.38f + std::sin(wi.spin_angle * 2.2f) * 0.08f;

        if (crystal_mesh && def && def->kind == ITEM_QUEST) {
            Mat4 m = mat4_trs({ wi.pos.x, hover_y - 0.18f, wi.pos.z }, { 0.0f, wi.spin_angle, 0.0f }, { 0.32f, 0.36f, 0.32f });
            renderer_submit_mesh(r, crystal_mesh, m, col, 1.0f, TAG_OBJECT);
        } else {
            Mat4 m = mat4_trs({ wi.pos.x, hover_y, wi.pos.z }, { 0.25f, wi.spin_angle, 0.0f }, { 0.28f, 0.34f, 0.28f });
            renderer_submit_mesh(r, box_mesh, m, col, 1.0f, TAG_OBJECT);
        }
    }
}

// === UI 2D (HUD de RPG, Marcadores, Dialogo, Inventario e Diario) ===

static i32 wrap_text_lines(const char* src, i32 max_chars, char out_lines[][80], i32 max_lines) {
    if (!src || src[0] == '\0' || max_lines <= 0) return 0;
    if (max_chars > 79) max_chars = 79;

    i32 line_count = 0;
    const char* p = src;
    while (*p && line_count < max_lines) {
        while (*p == ' ') p++;
        if (*p == '\0') break;

        i32 len = 0;
        i32 last_space = -1;
        while (p[len] != '\0' && p[len] != '\n' && len < max_chars) {
            if (p[len] == ' ') last_space = len;
            len++;
        }

        i32 take = len;
        if (p[len] != '\0' && p[len] != '\n' && last_space > 0) {
            take = last_space;
        }
        std::memcpy(out_lines[line_count], p, static_cast<size_t>(take));
        out_lines[line_count][take] = '\0';
        line_count++;

        p += take;
        if (*p == '\n') p++;
    }
    return line_count;
}

static char npc_marker_char(const RpgState* rpg, const NpcDef& npc) {
    if (npc.quest_id[0] == '\0') return '\0';
    i32 qi = rpg_find_quest_idx(rpg, npc.quest_id);
    if (qi < 0) return '\0';
    QuestStatus st = rpg->quests[qi].status;
    if (st == QUEST_LOCKED) return '!';
    if (st == QUEST_READY)  return '?';
    return '\0';
}

static void draw_world_prompts(const RpgState* rpg, const World* world, const char* font_name, Framebuffer* fb) {
    const BitmapFont* font = hud_find_font(font_name);
    const u32 col_gold = rgb_pack(255, 224, 96);
    const u32 col_white = rgb_pack(245, 248, 252);

    // Marcadores "!" / "?" sobre NPCs
    for (u32 i = 0; i < rpg->npc_count; ++i) {
        const NpcDef& n = rpg->npcs[i];
        if (n.zone_idx != world->active_zone) continue;

        char mark = npc_marker_char(rpg, n);
        if (mark == '\0') continue;

        Vec3 sp{};
        Vec3 wp = { n.pos.x, n.pos.y + 2.08f + std::sin(n.bob_phase * 2.0f) * 0.08f, n.pos.z };
        if (renderer_project_point(world->camera, fb->width, fb->height, wp, &sp)) {
            if (sp.x >= 4 && sp.x < fb->width - 4 && sp.y >= 4 && sp.y < fb->height - 10) {
                char mbuf[2] = { mark, '\0' };
                i32 bx = static_cast<i32>(sp.x) - 4;
                i32 by = static_cast<i32>(sp.y) - 5;
                hud_draw_panel(fb, bx, by, 9, 9, 215);
                hud_draw_text(fb, bx + 3, by + 2, mbuf, col_gold, font_name);
            }
        }
    }

    // Prompt de interacao [E] proximo
    if (rpg->nearby_npc_idx >= 0 || rpg->nearby_item_idx >= 0) {
        char prompt[56]{};
        if (rpg->nearby_item_idx >= 0) {
            const WorldItemDef& wi = rpg->world_items[rpg->nearby_item_idx];
            const ItemDef* def = rpg_find_item_def(rpg, wi.item_id);
            std::snprintf(prompt, sizeof(prompt), "[E] PEGAR %.32s", def ? def->name : wi.item_id);
        } else {
            const NpcDef& n = rpg->npcs[rpg->nearby_npc_idx];
            std::snprintf(prompt, sizeof(prompt), "[E] %.32s", n.name);
        }
        i32 tw = hud_measure_text(font, prompt);
        i32 bw = tw + 8;
        i32 bh = font->height + 6;
        i32 bx = (fb->width - bw) / 2;
        i32 by = fb->height - bh - 22;
        hud_draw_panel(fb, bx, by, bw, bh, 224);
        hud_draw_text(fb, bx + 4, by + 3, prompt, col_white, font_name);
    }
}

void rpg_draw_ui(
    const RpgState* rpg,
    const World* world,
    const EditorState* editor,
    bool hud_visible,
    const char* font_name,
    Framebuffer* fb
) {
    if (!rpg || !world || !fb || !fb->pixels) return;
    if (editor && editor->active) return;

    const char* fname = (font_name && font_name[0] != '\0') ? font_name : "standart";
    const BitmapFont* font = hud_find_font(fname);

    const u32 col_white = rgb_pack(245, 248, 252);
    const u32 col_cyan  = rgb_pack(165, 225, 245);
    const u32 col_gold  = rgb_pack(255, 224, 96);
    const u32 col_green = rgb_pack(120, 232, 138);
    const u32 col_muted = rgb_pack(160, 178, 196);

    // 1. Prompts no mundo quando nenhum painel esta aberto
    if (rpg->panel == RPG_PANEL_NONE) {
        draw_world_prompts(rpg, world, fname, fb);
    }

    // 2. Cartao compacto de status RPG no canto superior direito
    if (hud_visible) {
        i32 total_items = 0;
        for (u32 i = 0; i < rpg->inventory_count; ++i) total_items += rpg->inventory[i].count;

        const QuestDef* tracked = nullptr;
        for (u32 i = 0; i < rpg->quest_count; ++i) {
            if (rpg->quests[i].status == QUEST_READY) { tracked = &rpg->quests[i]; break; }
            if (!tracked && rpg->quests[i].status == QUEST_ACTIVE) tracked = &rpg->quests[i];
        }

        char line1[48]{};
        char line2[48]{};
        char line3[48]{};
        std::snprintf(line1, sizeof(line1), "HP %d/%d", rpg->hero_hp, rpg->hero_max_hp);
        std::snprintf(line2, sizeof(line2), "NV.%d G:%d IT:%d", rpg->hero_level, rpg->hero_gold, total_items);
        if (tracked) {
            std::snprintf(line3, sizeof(line3), "%s: %.16s",
                          tracked->status == QUEST_READY ? "PRONTO" : "MISS",
                          tracked->title);
        }

        i32 bar_w = 34;
        i32 w1 = hud_measure_text(font, line1) + 4 + bar_w;
        i32 w2 = hud_measure_text(font, line2);
        i32 w3 = tracked ? hud_measure_text(font, line3) : 0;
        i32 lines_n = tracked ? 3 : 2;
        i32 box_w = std::max({ w1, w2, w3 }) + 8;
        i32 box_h = 6 + lines_n * font->line_height - (font->line_height - font->height);
        i32 box_x = fb->width - box_w - 4;
        i32 box_y = 4;

        hud_draw_panel(fb, box_x, box_y, box_w, box_h, 224);

        i32 y = box_y + 3;
        hud_draw_text(fb, box_x + 4, y, line1, col_white, fname);

        // Barra de HP
        i32 bx = box_x + box_w - 4 - bar_w;
        hud_fill_rect_alpha(fb, bx, y, bar_w, font->height, 22, 24, 30, 240);
        f32 hp_ratio = static_cast<f32>(rpg->hero_hp) / static_cast<f32>(std::max(1, rpg->hero_max_hp));
        i32 fill_w = static_cast<i32>(hp_ratio * static_cast<f32>(bar_w - 2));
        u8 br = (hp_ratio < 0.35f) ? 235 : 88;
        u8 bg = (hp_ratio < 0.35f) ? 72  : 210;
        u8 bb = (hp_ratio < 0.35f) ? 72  : 102;
        if (fill_w > 0) hud_fill_rect_alpha(fb, bx + 1, y + 1, fill_w, font->height - 2, br, bg, bb, 255);

        y += font->line_height;
        hud_draw_text(fb, box_x + 4, y, line2, col_cyan, fname);

        if (tracked) {
            y += font->line_height;
            hud_draw_text(fb, box_x + 4, y, line3,
                          tracked->status == QUEST_READY ? col_gold : col_green, fname);
        }
    }

    // 3. Toast temporario (itens, missoes, save/load)
    if (rpg->toast_timer > 0.0f && rpg->toast_msg[0] != '\0') {
        i32 tw = hud_measure_text(font, rpg->toast_msg);
        i32 bw = std::min(fb->width - 12, tw + 10);
        i32 bh = font->height + 6;
        i32 bx = (fb->width - bw) / 2;
        i32 by = (rpg->panel == RPG_PANEL_DIALOGUE) ? 88 : (fb->height - bh - 5);
        hud_draw_panel(fb, bx, by, bw, bh, 232);
        hud_draw_text(fb, bx + 5, by + 3, rpg->toast_msg, col_gold, fname);
    }

    // 4. Painel de Dialogo
    if (rpg->panel == RPG_PANEL_DIALOGUE &&
        rpg->active_dialogue_idx >= 0 &&
        rpg->active_dialogue_idx < static_cast<i32>(rpg->dialogue_count)) {
        const DialogueNode& node = rpg->dialogues[rpg->active_dialogue_idx];
        i32 vis[RPG_MAX_CHOICES]{};
        u32 vis_count = collect_visible_choices(rpg, node, vis);

        const i32 bx = 8;
        const i32 bw = fb->width - 16;
        const i32 bh = 70;
        const i32 by = fb->height - bh - 6;
        hud_draw_panel(fb, bx, by, bw, bh, 238);

        i32 y = by + 4;
        hud_draw_text(fb, bx + 6, y, node.speaker, col_gold, fname);
        y += font->line_height + 1;

        char wrapped[4][80]{};
        i32 nlines = wrap_text_lines(node.text, 68, wrapped, 3);
        for (i32 i = 0; i < nlines; ++i) {
            hud_draw_text(fb, bx + 6, y, wrapped[i], col_white, fname);
            y += font->line_height;
        }

        y = by + bh - 5 - static_cast<i32>(std::max<u32>(1, vis_count)) * font->line_height + 2;
        if (vis_count == 0) {
            hud_draw_text(fb, bx + 6, y, "[ENTER/E] FECHAR", col_cyan, fname);
        } else {
            for (u32 i = 0; i < vis_count; ++i) {
                const DialogueChoice& ch = node.choices[vis[i]];
                bool sel = (static_cast<i32>(i) == rpg->selected_idx);
                char line[64]{};
                std::snprintf(line, sizeof(line), "%s[%u] %.46s", sel ? "> " : "  ", i + 1u, ch.text);
                hud_draw_text(fb, bx + 6, y, line, sel ? col_gold : col_cyan, fname);
                y += font->line_height;
            }
        }
    }

    // 5. Painel de Inventario [I]
    if (rpg->panel == RPG_PANEL_INVENTORY) {
        const i32 bw = 248;
        const i32 bh = 128;
        const i32 bx = (fb->width - bw) / 2;
        const i32 by = (fb->height - bh) / 2;
        hud_draw_panel(fb, bx, by, bw, bh, 240);

        i32 y = by + 5;
        hud_draw_text(fb, bx + 6, y, "INVENTARIO  [I/ESC] FECHAR", col_gold, fname);
        y += font->line_height + 1;

        char stats_line[64]{};
        std::snprintf(stats_line, sizeof(stats_line), "NV.%d HP:%d/%d XP:%d/%d G:%d",
                      rpg->hero_level, rpg->hero_hp, rpg->hero_max_hp,
                      rpg->hero_xp, rpg->hero_level * 100, rpg->hero_gold);
        hud_draw_text(fb, bx + 6, y, stats_line, col_cyan, fname);
        y += font->line_height + 2;
        hud_fill_rect_alpha(fb, bx + 5, y - 1, bw - 10, 1, 98, 128, 158, 220);

        y += 2;
        if (rpg->inventory_count == 0) {
            hud_draw_text(fb, bx + 6, y, "Mochila vazia.", col_muted, fname);
        } else {
            for (u32 i = 0; i < rpg->inventory_count && i < 10; ++i) {
                const InventorySlot& sl = rpg->inventory[i];
                const ItemDef* def = rpg_find_item_def(rpg, sl.item_id);
                bool sel = (static_cast<i32>(i) == rpg->selected_idx);
                char row[64]{};
                std::snprintf(row, sizeof(row), "%s%.22s x%d %s",
                              sel ? "> " : "  ",
                              def ? def->name : sl.item_id,
                              sl.count,
                              def ? item_kind_tag(def->kind) : "[ITEM]");
                hud_draw_text(fb, bx + 6, y, row, sel ? col_gold : col_white, fname);
                y += font->line_height;
            }

            // Descricao do item selecionado no rodape
            if (rpg->selected_idx >= 0 && rpg->selected_idx < static_cast<i32>(rpg->inventory_count)) {
                const ItemDef* def = rpg_find_item_def(rpg, rpg->inventory[rpg->selected_idx].item_id);
                if (def) {
                    hud_fill_rect_alpha(fb, bx + 5, by + bh - 20, bw - 10, 1, 98, 128, 158, 220);
                    hud_draw_text(fb, bx + 6, by + bh - 16, def->desc, col_cyan, fname);
                    hud_draw_text(fb, bx + 6, by + bh - 9, "[ENTER/E] USAR ITEM", col_muted, fname);
                }
            }
        }
    }

    // 6. Painel de Diario de Missoes [J]
    if (rpg->panel == RPG_PANEL_JOURNAL) {
        const i32 bw = 264;
        const i32 bh = 128;
        const i32 bx = (fb->width - bw) / 2;
        const i32 by = (fb->height - bh) / 2;
        hud_draw_panel(fb, bx, by, bw, bh, 240);

        i32 y = by + 5;
        hud_draw_text(fb, bx + 6, y, "DIARIO DE MISSOES  [J/ESC] FECHAR", col_gold, fname);
        y += font->line_height + 2;
        hud_fill_rect_alpha(fb, bx + 5, y - 1, bw - 10, 1, 98, 128, 158, 220);
        y += 2;

        const QuestDef* shown_quests[RPG_MAX_QUESTS]{};
        i32 shown_count = 0;
        for (u32 i = 0; i < rpg->quest_count; ++i) {
            if (rpg->quests[i].status != QUEST_LOCKED) {
                shown_quests[shown_count++] = &rpg->quests[i];
            }
        }

        if (shown_count == 0) {
            hud_draw_text(fb, bx + 6, y, "Nenhuma missao ativa. Fale com NPCs.", col_muted, fname);
        } else {
            for (i32 i = 0; i < shown_count && i < 8; ++i) {
                const QuestDef* q = shown_quests[i];
                bool sel = (i == rpg->selected_idx);
                u32 qcol = (q->status == QUEST_READY) ? col_gold
                         : (q->status == QUEST_COMPLETED ? col_green : col_white);
                char row[64]{};
                std::snprintf(row, sizeof(row), "%s[%.6s] %.28s",
                              sel ? "> " : "  ", quest_status_tag(q->status), q->title);
                hud_draw_text(fb, bx + 6, y, row, qcol, fname);
                y += font->line_height;
            }

            if (rpg->selected_idx >= 0 && rpg->selected_idx < shown_count) {
                const QuestDef* q = shown_quests[rpg->selected_idx];
                hud_fill_rect_alpha(fb, bx + 5, by + bh - 26, bw - 10, 1, 98, 128, 158, 220);
                const char* desc = (q->status == QUEST_READY && q->ready_text[0] != '\0')
                    ? q->ready_text : q->objective;
                char wrapped[2][80]{};
                i32 nl = wrap_text_lines(desc, 60, wrapped, 2);
                i32 dy = by + bh - 22;
                for (i32 i = 0; i < nl; ++i) {
                    hud_draw_text(fb, bx + 6, dy, wrapped[i], col_cyan, fname);
                    dy += font->line_height;
                }
                char rew[48]{};
                std::snprintf(rew, sizeof(rew), "REC: +%dXP +%dG", q->reward_xp, q->reward_gold);
                hud_draw_text(fb, bx + 6, by + bh - 8, rew, col_gold, fname);
            }
        }
    }
}
