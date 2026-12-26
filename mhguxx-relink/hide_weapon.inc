// SPDX-License-Identifier: GPL-3.0-only
// Dual-layer weapon hiding (GU 1.4.0).
// Layer 1: hook cPlayer::updateParts (main + 0x27bdd8) and temporarily set
//          player + 0x2464 flags while calling the original function.
// Layer 2: per-frame fallback via sPlayerMgr (main + 0x1885b58) toggling bit 11
//          (0x800) on part_model + 0x0c for actors that did not invoke updateParts.
// Adapted from skin-loader src/hide_weapon.rs while preserving Hunter Wardrobe's
// Insect Glaive Kinsect exception (weapon_kind == 13 keeps secondary slot 8).
enum { HIDE_WEAP_OFF = 0, HIDE_WEAP_SHEATHED = 1, HIDE_WEAP_ALWAYS = 2 };

static U (*update_parts_orig)(U, U);
static U hw_updated_frame[4];
static U hw_prev_actor[6];
static U hw_hidden_part[6][9];

static bool hw_sane_ptr(U p) {
    return p >= 0x00200000u && p < 0x80000000u && (p & 3u) == 0u;
}

static uint16_t hw_compute_weapon_mask(U player) {
    U mode = __atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED);
    if (!hw_sane_ptr(player)) return 0;
    U vtbl = AT(player);
    if (!hw_sane_ptr(vtbl)) return 0;
    U fn_off = AT(vtbl + 0x28u) - base;
    bool is_preview = (fn_off == 0x28cdccu);
    bool is_player = (fn_off == 0x29c368u);
    if (!is_preview && !is_player) return 0;
    if (is_player && member(player) != 0) return 0;

    uint16_t mask = 0;
    if (mode != HIDE_WEAP_OFF) {
        uint16_t wmask = 0;
        if (is_preview || mode == HIDE_WEAP_ALWAYS) {
            wmask = 0x180u;
        } else if (!(BYTE(player + 0x2749u) & 1u)) {
            U weap = AT(player + 0x23a0u);
            if (!hw_sane_ptr(weap) || AT(weap + 0x30u) != player) {
                wmask = 0x180u;
            } else {
                U state = AT(weap + 0x34u);
                static const uint16_t state_tab[5] = {
                    0x000u, // state == 8  -> show
                    0x180u, // state == 9  -> hide
                    0x180u, // state == 10 -> hide
                    0x000u, // state == 11 -> show
                    0x000u, // state == 12 -> show
                };
                wmask = (state >= 8u && state <= 12u) ? state_tab[state - 8u] : 0x180u;
            }
        }
        // Keep the Insect Glaive Kinsect visible on secondary slot 8 (0x100).
        if (wmask == 0x180u && weapon_kind(player) == 13u) wmask = 0x080u;
        mask |= wmask;
    }
    return mask;
}

static U update_parts(U player, U r1) {
    if (r1 == 1u && hw_sane_ptr(player)) {
        for (U i = 0; i < 4u; ++i) {
            if (hw_updated_frame[i] == player) break;
            if (!hw_updated_frame[i]) {
                hw_updated_frame[i] = player;
                break;
            }
        }
        uint16_t mask = hw_compute_weapon_mask(player);
        if (mask) {
            const U addr = player + 0x2464u;
            uint16_t added = (uint16_t)(mask & ~LD16(addr));
            if (added) ST16(addr, LD16(addr) | added);
            U ret = update_parts_orig(player, r1);
            if (added) ST16(addr, LD16(addr) & ~added);
            return ret;
        }
    }
    return update_parts_orig(player, r1);
}

static void update_hidden_weapons(bool restoring) {
    if (!active || !update_parts_orig) return;

    U actors[6] = {0};
    U mgr = AT(GU(0x1885b58u));
    if (hw_sane_ptr(mgr)) {
        for (U i = 0; i < 5u; ++i) actors[i] = AT(mgr + 0x1cu + 4u * i);
    }
    if (card_open && frame - card_frame <= 2 && hw_sane_ptr(preview_actor)) {
        bool duplicate = false;
        for (U i = 0; i < 5u; ++i) {
            if (actors[i] == preview_actor) { duplicate = true; break; }
        }
        if (!duplicate) actors[5] = preview_actor;
    }

    for (U i = 0; i < 6u; ++i) {
        U player = actors[i];
        U *hidden = hw_hidden_part[i];
        if (hw_prev_actor[i] != player) {
            memset(hidden, 0, sizeof hw_hidden_part[i]);
            hw_prev_actor[i] = player;
        }
        if (!hw_sane_ptr(player)) continue;

        bool updated = false;
        for (U j = 0; j < 4u; ++j) {
            if (hw_updated_frame[j] == player) { updated = true; break; }
        }
        uint16_t mask = restoring ? 0 : hw_compute_weapon_mask(player);
        if (!mask && !hidden[7] && !hidden[8]) continue;
        for (U slot = 7u; slot < 9u; ++slot) {
            U part = AT(player + 0x2384u + 4u * slot);
            if (hidden[slot] != part) hidden[slot] = 0;
            if (!hw_sane_ptr(part)) continue;
            U bit = 1u << slot;
            if (!(mask & bit) && hidden[slot]) {
                if (!(LD16(player + 0x2464u) & bit)) AT(part + 0x0cu) |= 0x800u;
                hidden[slot] = 0;
            } else if ((mask & bit) && !updated && (AT(part + 0x0cu) & 0x800u)) {
                AT(part + 0x0cu) &= ~0x800u;
                hidden[slot] = part;
            }
        }
    }
    memset(hw_updated_frame, 0, sizeof hw_updated_frame);
}

static void hide_weapon_frame_tick(void) {
    update_hidden_weapons(false);
}

static void hide_weapon_shutdown(void) {
    update_hidden_weapons(true);
    update_parts_orig = NULL;
}
