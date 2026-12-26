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
static uint16_t hw_prev_mask[6];
static uint16_t hw_custom_hidden_parts;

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

    uint16_t mask = hw_custom_hidden_parts;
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
            uint16_t *flags = (uint16_t *)G2H(player + 0x2464u);
            uint16_t added = (uint16_t)(mask & (uint16_t)(~(*flags)));
            if (added) *flags |= added;
            U ret = update_parts_orig(player, r1);
            if (added) *flags &= (uint16_t)(~added);
            return ret;
        }
    }
    return update_parts_orig(player, r1);
}

static void hide_weapon_frame_tick(void) {
    if (!active || !update_parts_orig) return;
    U updated[4];
    for (U i = 0; i < 4u; ++i) {
        updated[i] = hw_updated_frame[i];
        hw_updated_frame[i] = 0;
    }

    U actors[6] = {0};
    U mgr = AT(GU(0x1885b58u));
    if (hw_sane_ptr(mgr)) {
        for (U i = 0; i < 5u; ++i) actors[i] = AT(mgr + 0x1cu + 4u * i);
    }
    if (card_open && frame - card_frame <= 2 && hw_sane_ptr(preview_actor)) {
        bool dup = false;
        for (U i = 0; i < 5u; ++i) {
            if (actors[i] == preview_actor) { dup = true; break; }
        }
        if (!dup) actors[5] = preview_actor;
    }

    for (U i = 0; i < 6u; ++i) {
        U p = actors[i];
        if (!hw_sane_ptr(p)) {
            hw_prev_actor[i] = 0;
            hw_prev_mask[i] = 0;
            continue;
        }
        bool seen = false;
        for (U j = 0; j < 4u; ++j) {
            if (updated[j] == p) { seen = true; break; }
        }
        if (seen) {
            hw_prev_actor[i] = 0;
            hw_prev_mask[i] = 0;
            continue;
        }

        uint16_t mask = hw_compute_weapon_mask(p);
        if (hw_prev_actor[i] == p && hw_prev_mask[i]) {
            uint16_t native_mask = *(uint16_t *)G2H(p + 0x2464u);
            uint16_t restore = (uint16_t)(hw_prev_mask[i] & (uint16_t)(~(native_mask | mask)));
            if (restore) {
                for (U slot = 0; slot < 9u; ++slot) {
                    if (restore & (1u << slot)) {
                        U part = AT(p + 0x2384u + 4u * slot);
                        if (hw_sane_ptr(part)) AT(part + 0x0cu) |= 0x800u;
                    }
                }
            }
        }
        if (mask) {
            for (U slot = 0; slot < 9u; ++slot) {
                if (mask & (1u << slot)) {
                    U part = AT(p + 0x2384u + 4u * slot);
                    if (hw_sane_ptr(part)) AT(part + 0x0cu) &= ~0x800u;
                }
            }
            hw_prev_actor[i] = p;
            hw_prev_mask[i] = mask;
        } else {
            hw_prev_actor[i] = 0;
            hw_prev_mask[i] = 0;
        }
    }
}

static void hide_weapon_shutdown(void) {
    for (U i = 0; i < 6u; ++i) {
        U p = hw_prev_actor[i];
        uint16_t prev = hw_prev_mask[i];
        if (hw_sane_ptr(p) && prev) {
            uint16_t native_mask = *(uint16_t *)G2H(p + 0x2464u);
            uint16_t restore = (uint16_t)(prev & (uint16_t)(~native_mask));
            for (U slot = 0; slot < 9u; ++slot) {
                if (restore & (1u << slot)) {
                    U part = AT(p + 0x2384u + 4u * slot);
                    if (hw_sane_ptr(part)) AT(part + 0x0cu) |= 0x800u;
                }
            }
        }
        hw_prev_actor[i] = 0;
        hw_prev_mask[i] = 0;
    }
    for (U i = 0; i < 4u; ++i) hw_updated_frame[i] = 0;
    update_parts_orig = NULL;
}
