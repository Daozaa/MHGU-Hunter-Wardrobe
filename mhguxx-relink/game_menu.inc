// SPDX-License-Identifier: GPL-3.0-only
// Unified native Start -> 选项 -> 选项 / Mod选项 menu adapter for MHGUXX-Relink 1.4.0.
// Defers automatically to Purple-lib API v6 when installed; otherwise elects/joins
// the shared ModOptionsHub.v1 protocol so multiple Runtime Mods coexist cleanly.
#define MOH_GUEST_BASE GUEST_BASE
#include "host/mod_options_hub_v1.h"
#include "game_menu_legacy.inc"

#define HW_GM_SLAB_SIZE 65536u
#define HW_GM_TITLE_RING 4u
#define HW_GM_ROW_RING 8u
#define HW_GM_INLINE_CAP 20u

enum {
    HW_PG_MAIN = 0,
    HW_PG_PARTY,
    HW_PG_GUNS,
    HW_PG_CATS,
    HW_PG_PROFILE,
    HW_PG_ROOM,
    HW_PG_SETTINGS,
    HW_PG_RESET,
    HW_PG_MOUNTS,
    HW_PG_ABOUT,
    HW_PG_RULE0,
    HW_PG_RULE1,
    HW_PG_RULE2,
    HW_PG_RULE3,
    HW_PG_RULE4,
    HW_PG_COUNT
};

static U (*hw_gm_find_sym)(const char *);
static U (*hw_gm_hle_alloc)(U);
static U hw_gm_upd_prev;
static U hw_gm_upd_inst;
static bool hw_gm_tick_installed;
static bool hw_gm_init_done;
static bool hw_gm_legacy;
static U hw_gm_add_fn;
static U hw_gm_shown_fn;
static U hw_opt_win;

static U hw_gm_slab;
static U hw_gm_slab_off;
static U hw_gm_pages_addr[HW_PG_COUNT];
static U hw_gm_title_ring[HW_GM_TITLE_RING];
static U hw_gm_title_idx;

typedef struct {
    U title;
    U hint;
    U val;
    U val_ptr;
    U inline_str[HW_GM_INLINE_CAP];
    U inline_ptr[HW_GM_INLINE_CAP];
} HwGmRowSlot;

static HwGmRowSlot hw_gm_row_ring[HW_GM_ROW_RING];
static U hw_gm_row_idx;

static U hw_gm_int_arr;
static U hw_gm_pct_arr;
static U hw_gm_cat_arr[CATEGORIES];
static U hw_gm_cat_str[CATEGORIES][CAP + 1];
static U hw_gm_parent_arr;
static U hw_gm_parent_none;
static U hw_gm_parent_self;
static U hw_gm_parent_loop;
static U hw_gm_parent_synced = CAP + 1;
static bool hw_gm_catalog_synced;

static void (*hw_opt_redraw_orig)(U);
static void (*hw_opt_forgame_orig)(U);

static Opt *hw_gm_page_opt(U user) {
    switch (user) {
        case HW_PG_MAIN:     return &main_menu;
        case HW_PG_PARTY:    return &party;
        case HW_PG_GUNS:     return &guns;
        case HW_PG_CATS:     return &cat_page;
        case HW_PG_PROFILE:  return &profile_page;
        case HW_PG_ROOM:     return &room_page;
        case HW_PG_SETTINGS: return &settings;
        case HW_PG_RESET:    return &reset_page;
        case HW_PG_MOUNTS:   return &mounts;
        case HW_PG_ABOUT:    return &about;
        case HW_PG_RULE0:
        case HW_PG_RULE1:
        case HW_PG_RULE2:
        case HW_PG_RULE3:
        case HW_PG_RULE4:    return &rule_pages[user - HW_PG_RULE0];
        default:             return NULL;
    }
}

static U hw_gm_alloc(U bytes, U align) {
    if (!hw_gm_slab || !align) return 0;
    U off = (hw_gm_slab_off + align - 1u) & ~(align - 1u);
    if (off + bytes > HW_GM_SLAB_SIZE) return 0;
    hw_gm_slab_off = off + bytes;
    return hw_gm_slab + off;
}

static void hw_gm_put_utf8(U dst_guest, const char *s, U cap) {
    if (!dst_guest || !cap) return;
    Byte *dst = (Byte *)G2H(dst_guest);
    if (!s || !s[0]) { dst[0] = 0; return; }
    size_t len = strlen(s);
    if (len >= cap) len = cap - 1u;
    while (len > 0 && (((Byte)s[len]) & 0xc0u) == 0x80u) len--;
    memcpy(dst, s, len);
    dst[len] = 0;
}

static U hw_gm_store_str(const char *s, U cap) {
    if (!s) s = "";
    size_t len = strlen(s) + 1u;
    if (cap && len > cap) len = cap;
    U addr = hw_gm_alloc((U)len, 4u);
    if (!addr) return 0;
    hw_gm_put_utf8(addr, s, (U)len);
    return addr;
}

/* Save/restore ONLY c->r[0..15] so Cpu.pc at offset 64 is never clobbered. */
static U hw_gm_call1(Cpu *c, U fn, U a0) {
    if (!c || !fn || !dispatch_fn) return 0;
    U sr[16];
    memcpy(sr, c->r, sizeof sr);
    c->r[0] = a0;
    dispatch_fn(c, fn);
    U ret = c->r[0];
    memcpy(c->r, sr, sizeof sr);
    return ret;
}

static void hw_gm_moh_log(const char *msg) {
    if (msg) LOG("%s", msg);
}

static inline bool hw_gm_valid_ptr(U p) {
    return p >= 0x00200000u && p < 0xf8000000u;
}

static void hw_gm_on_redraw_win(U win) {
    if (hw_gm_valid_ptr(win)) hw_opt_win = win;
}

static void hw_game_menu_refresh(void) {
    if (hw_gm_legacy) {
        if (game_menu_open) gm.refresh = true;
        return;
    }
    if (game_menu_open && hw_gm_valid_ptr(hw_opt_win)) {
        BYTE(hw_opt_win + 0x78u) |= 1u;
    }
}

static void hw_gm_sync_parent_arr(void);

static void hw_gm_sync_catalog_labels(void) {
    if (!hw_gm_slab || hw_gm_catalog_synced || !active) return;
    hw_gm_catalog_synced = true;
    for (U k = 0; k < CATEGORIES; ++k) {
        U cnt = rows[k] + 1u;
        for (U j = 1u; j < cnt && j <= CAP; ++j) {
            const char *nm = labels[k][j] ? labels[k][j] : "原版外观";
            U s = hw_gm_store_str(nm, 80u);
            if (!s) s = hw_gm_cat_str[k][0];
            hw_gm_cat_str[k][j] = s;
            AT(hw_gm_cat_arr[k] + j * 4u) = s;
        }
    }
    hw_gm_parent_synced = CAP + 1;
    hw_gm_sync_parent_arr();
}

static void hw_gm_sync_parent_arr(void) {
    if (!hw_gm_parent_arr) return;
    if (hw_gm_parent_synced == edit_look) return;
    hw_gm_parent_synced = edit_look;
    AT(hw_gm_parent_arr) = hw_gm_parent_none;
    for (U j = 1; j <= rows[0]; ++j) {
        U id = ids[0][j];
        U ptr = valid_parent(edit_look, id) ? hw_gm_cat_str[0][j]
              : (id == edit_look ? hw_gm_parent_self : hw_gm_parent_loop);
        AT(hw_gm_parent_arr + j * 4u) = ptr;
    }
}

static void hw_gm_title_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    Opt *opt = hw_gm_page_opt(c->r[0]);
    const char *s = opt ? title(opt, 0) : "猎人衣橱";
    U slot = hw_gm_title_ring[hw_gm_title_idx++ % HW_GM_TITLE_RING];
    hw_gm_put_utf8(slot, s, 128u);
    c->r[0] = slot;
    ctx_cpu = prev;
}

static void hw_gm_rows_fn_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    Opt *opt = hw_gm_page_opt(c->r[0]);
    U n = 0;
    if (opt) {
        Row r;
        while (n < 32u && row(opt, 0, n, &r)) n++;
    }
    c->r[0] = n ? n : 1u;
    ctx_cpu = prev;
}

static void hw_gm_row_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    U user = c->r[0], lang = c->r[1], idx = c->r[2], out_ptr = c->r[3];
    Opt *opt = hw_gm_page_opt(user);
    Row r = {0};
    if (!opt || !hw_gm_valid_ptr(out_ptr) || !row(opt, lang, idx, &r)) {
        c->r[0] = 0u;
        ctx_cpu = prev;
        return;
    }

    HwGmRowSlot *s = &hw_gm_row_ring[hw_gm_row_idx++ % HW_GM_ROW_RING];
    const char *t_str = r.name ? r.name : "";
    const char *h_str = r.help ? r.help : "";
    const char *val_override = NULL;
    char tmp_buf[384];

    if (opt == &reset_page && idx == 1u && reset_result != RESET_IDLE) {
        val_override = reset_message(reset_result);
        h_str = val_override;
    }
    if (config_error) {
        snprintf(tmp_buf, sizeof tmp_buf, "衣橱设置保存失败，请检查 data 目录。%s%s",
                 h_str[0] ? "  " : "", h_str);
        h_str = tmp_buf;
    }

    hw_gm_put_utf8(s->title, t_str, 128u);
    hw_gm_put_utf8(s->hint, h_str, 384u);

    MohRow14 out;
    memset(&out, 0, sizeof out);
    out.title = s->title;
    out.hint = s->hint;
    bool disabled = !!(r.flags & ROW_DISABLED);

    if (r.kind == ROW_PAGE || r.kind == ROW_ACTION) {
        out.kind = (r.kind == ROW_PAGE) ? 4u : 3u;
        out.flags = disabled ? 4u : 0u;
        const char *rv = val_override ? val_override
                       : (r.labels && r.label_count >= 1u && r.labels[0]) ? r.labels[0] : "";
        if (rv[0]) {
            hw_gm_put_utf8(s->val, rv, 128u);
            AT(s->val_ptr) = s->val;
            out.labels = s->val_ptr;
            out.count = 1u;
        }
    } else if (r.kind == ROW_NUMBERS) {
        out.kind = 0u;
        out.flags = disabled ? 6u : 2u;
        if (r.suffix && r.suffix[0] == '%' && r.value_count == 100u && r.first == 1 && r.step == 1) {
            out.labels = hw_gm_pct_arr;
            out.count = 100u;
        } else if ((!r.suffix || !r.suffix[0]) && r.value_count == (STEPS + 1u) && r.first == 0 && r.step == 1) {
            out.labels = hw_gm_int_arr;
            out.count = STEPS + 1u;
        } else {
            U cnt = r.value_count <= HW_GM_INLINE_CAP ? r.value_count : HW_GM_INLINE_CAP;
            for (U j = 0; j < cnt; ++j) {
                char nb[48];
                snprintf(nb, sizeof nb, "%d%s", r.first + (int)(j * (U)r.step), r.suffix ? r.suffix : "");
                hw_gm_put_utf8(s->inline_str[j], nb, 48u);
                AT(s->inline_ptr[j]) = s->inline_str[j];
            }
            out.labels = s->inline_ptr[0];
            out.count = cnt;
        }
    } else if (r.kind == ROW_LABELS && r.labels && r.label_count >= 1u) {
        out.kind = 0u;
        out.flags = disabled ? 6u : 2u;
        U matched_cat = CATEGORIES;
        for (U k = 0; k < CATEGORIES; ++k) {
            if (r.labels == labels[k]) { matched_cat = k; break; }
        }
        if (matched_cat < CATEGORIES) {
            hw_gm_sync_catalog_labels();
            out.labels = hw_gm_cat_arr[matched_cat];
            out.count = rows[matched_cat] + 1u;
        } else if (r.labels == parent_labels) {
            hw_gm_sync_catalog_labels();
            hw_gm_sync_parent_arr();
            out.labels = hw_gm_parent_arr;
            out.count = rows[0] + 1u;
        } else {
            U cnt = r.label_count <= HW_GM_INLINE_CAP ? r.label_count : HW_GM_INLINE_CAP;
            for (U j = 0; j < cnt; ++j) {
                hw_gm_put_utf8(s->inline_str[j], r.labels[j] ? r.labels[j] : "", 48u);
                AT(s->inline_ptr[j]) = s->inline_str[j];
            }
            out.labels = s->inline_ptr[0];
            out.count = cnt;
        }
    } else {
        out.kind = 3u;
        out.flags = 4u;
    }

    memcpy(G2H(out_ptr), &out, sizeof out);
    c->r[0] = 1u;
    ctx_cpu = prev;
}

static void hw_gm_get_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    Opt *opt = hw_gm_page_opt(c->r[0]);
    c->r[0] = opt ? get(opt, c->r[1]) : 0u;
    ctx_cpu = prev;
}

static void hw_gm_set_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    Opt *opt = hw_gm_page_opt(c->r[0]);
    if (opt) {
        choose(opt, c->r[1], c->r[2]);
        if (hw_gm_valid_ptr(hw_opt_win)) BYTE(hw_opt_win + 0x78u) |= 1u;
    }
    ctx_cpu = prev;
}

static void hw_gm_save_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    if (pending_save) config(true);
    ctx_cpu = prev;
}

static void hw_gm_open_cb(Cpu *c) {
    Cpu *prev = ctx_cpu;
    ctx_cpu = c;
    Opt *opt = hw_gm_page_opt(c->r[0]);
    if (opt) {
        if (opt == &main_menu && c->r[1] == RESET_ROW) reset_result = RESET_IDLE;
        page_action(opt, c->r[1]);
        if (pending_save) config(true);
        if (hw_gm_valid_ptr(hw_opt_win)) BYTE(hw_opt_win + 0x78u) |= 1u;
    }
    ctx_cpu = prev;
}

static bool hw_gm_build_slab(void) {
    hw_gm_slab = hw_gm_hle_alloc(HW_GM_SLAB_SIZE);
    if (!hw_gm_slab) return false;
    memset(G2H(hw_gm_slab), 0, HW_GM_SLAB_SIZE);
    hw_gm_slab_off = 0;

    for (U i = 0; i < HW_PG_COUNT; ++i)
        hw_gm_pages_addr[i] = hw_gm_alloc(sizeof(MohPage15), 4u);
    for (U i = 0; i < HW_GM_TITLE_RING; ++i)
        hw_gm_title_ring[i] = hw_gm_alloc(128u, 4u);
    for (U i = 0; i < HW_GM_ROW_RING; ++i) {
        hw_gm_row_ring[i].title = hw_gm_alloc(128u, 4u);
        hw_gm_row_ring[i].hint = hw_gm_alloc(384u, 4u);
        hw_gm_row_ring[i].val = hw_gm_alloc(128u, 4u);
        hw_gm_row_ring[i].val_ptr = hw_gm_alloc(4u, 4u);
        U inline_labels = hw_gm_alloc(HW_GM_INLINE_CAP * 4u, 4u);
        if (!inline_labels) return false;
        for (U j = 0; j < HW_GM_INLINE_CAP; ++j) {
            hw_gm_row_ring[i].inline_str[j] = hw_gm_alloc(48u, 4u);
            hw_gm_row_ring[i].inline_ptr[j] = inline_labels + j * 4u;
        }
    }

    hw_gm_int_arr = hw_gm_alloc((STEPS + 1u) * 4u, 4u);
    for (U j = 0; j <= STEPS; ++j) {
        char b[16];
        snprintf(b, sizeof b, "%u", j);
        AT(hw_gm_int_arr + j * 4u) = hw_gm_store_str(b, 16u);
    }
    hw_gm_pct_arr = hw_gm_alloc(100u * 4u, 4u);
    for (U j = 0; j < 100u; ++j) {
        char b[16];
        snprintf(b, sizeof b, "%u%%", j + 1u);
        AT(hw_gm_pct_arr + j * 4u) = hw_gm_store_str(b, 16u);
    }

    /* Pre-allocate fixed pointer arrays so registration can happen on frame 1
       (before Purple-lib closes its registration window). Strings are allocated
       lazily when catalog discovery completes. */
    for (U k = 0; k < CATEGORIES; ++k) {
        U stock = hw_gm_store_str("原版外观", 32u);
        hw_gm_cat_arr[k] = hw_gm_alloc((CAP + 1u) * 4u, 4u);
        for (U j = 0; j <= CAP; ++j) {
            hw_gm_cat_str[k][j] = stock;
            AT(hw_gm_cat_arr[k] + j * 4u) = stock;
        }
    }

    hw_gm_parent_none = hw_gm_store_str("不引用", 32u);
    hw_gm_parent_self = hw_gm_store_str("本套（不可引用）", 48u);
    hw_gm_parent_loop = hw_gm_store_str("循环（不可引用）", 48u);
    hw_gm_parent_arr = hw_gm_alloc((CAP + 1u) * 4u, 4u);
    hw_gm_parent_synced = CAP + 1;
    hw_gm_catalog_synced = false;
    hw_gm_sync_catalog_labels();

    return hw_gm_slab_off <= HW_GM_SLAB_SIZE;
}

static void hw_gm_try_register(Cpu *c) {
    if (hw_gm_init_done) return;
    hw_gm_init_done = true;

    if (!hw_gm_hle_alloc || !dispatch_fn || !register_hle) {
        LOG("in-game options missing Relink exports, using F1");
        return;
    }

    U purple_version = hw_gm_find_sym ? hw_gm_find_sym("purplelib_api_version") : 0u;
    if (purple_version && hw_gm_call1(c, purple_version, 0u) == 5u) {
        // API v5 validates fixed row shapes before the wardrobe catalog is ready.
        // Keep the existing window for r40, which builds its rows when it opens.
        hw_gm_legacy = true;
        return;
    }
    MohHostCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.game_base = base;
    ctx.hle_register = (MohHleRegisterFn)register_hle;
    ctx.guest_call = (MohGuestCallFn)dispatch_fn;
    ctx.fnhook_get = (MohFnHookGetFn)hook_get;
    ctx.fnhook_set = (MohFnHookSetFn)hook_set;
    ctx.fnhook_call_original = (MohFnHookCallOrigFn)original_fn;
    ctx.hle_alloc = (MohHleAllocFn)hw_gm_hle_alloc;
    ctx.find_symbol = (MohFindSymFn)hw_gm_find_sym;
    ctx.log = hw_gm_moh_log;
    ctx.on_redraw_win = hw_gm_on_redraw_win;

    U api_ver = 0;
    const char *backend = NULL;
    if (!moh_acquire(&ctx, (MohGuestCpu *)c, &api_ver, &hw_gm_add_fn, &hw_gm_shown_fn, &backend)) {
        LOG("in-game options unavailable, using F1");
        return;
    }

    if (!hw_gm_build_slab()) {
        LOG("in-game options slab alloc failed, using F1");
        return;
    }

    U cb_title = register_hle("HunterWardrobe.moh_title", hw_gm_title_cb);
    U cb_row   = register_hle("HunterWardrobe.moh_row", hw_gm_row_cb);
    U cb_get   = register_hle("HunterWardrobe.moh_get", hw_gm_get_cb);
    U cb_set   = register_hle("HunterWardrobe.moh_set", hw_gm_set_cb);
    U cb_save  = register_hle("HunterWardrobe.moh_save", hw_gm_save_cb);
    U cb_open  = register_hle("HunterWardrobe.moh_open", hw_gm_open_cb);
    U cb_rfn   = register_hle("HunterWardrobe.moh_rows_fn", hw_gm_rows_fn_cb);
    if (!cb_title || !cb_row || !cb_get || !cb_set || !cb_save || !cb_open || !cb_rfn) {
        LOG("in-game options callback registration failed");
        return;
    }

    static const struct { int parent; U parent_row; U static_rows; } meta[HW_PG_COUNT] = {
        { -1,            0u,                MAIN_COUNT    }, // HW_PG_MAIN
        { HW_PG_MAIN,    1u,                4u            }, // HW_PG_PARTY
        { HW_PG_MAIN,    2u,                14u           }, // HW_PG_GUNS
        { HW_PG_MAIN,    3u,                CAT_SLOTS     }, // HW_PG_CATS
        { HW_PG_MAIN,    4u,                PROFILE_COUNT }, // HW_PG_PROFILE
        { HW_PG_MAIN,    5u,                3u            }, // HW_PG_ROOM
        { HW_PG_MAIN,    6u,                SETTING_COUNT }, // HW_PG_SETTINGS
        { HW_PG_MAIN,    7u,                2u            }, // HW_PG_RESET
        { HW_PG_SETTINGS, WEAPON_MOUNT,     14u           }, // HW_PG_MOUNTS
        { HW_PG_SETTINGS, ABOUT,            2u            }, // HW_PG_ABOUT
        { HW_PG_PROFILE, FIRST_RULE + 0u,   9u            }, // HW_PG_RULE0 (LOW_HP)
        { HW_PG_PROFILE, FIRST_RULE + 1u,   8u            }, // HW_PG_RULE1
        { HW_PG_PROFILE, FIRST_RULE + 2u,   8u            }, // HW_PG_RULE2
        { HW_PG_PROFILE, FIRST_RULE + 3u,   8u            }, // HW_PG_RULE3
        { HW_PG_PROFILE, FIRST_RULE + 4u,   8u            }, // HW_PG_RULE4
    };

    for (U i = 0; i < HW_PG_COUNT; ++i) {
        MohPage15 p;
        memset(&p, 0, sizeof p);
        p.size = sizeof p;
        p.user = i;
        p.title = cb_title;
        p.rows = meta[i].static_rows;
        p.row = cb_row;
        p.get = cb_get;
        p.set = cb_set;
        p.save = cb_save;
        p.open = cb_open;
        p.parent = meta[i].parent >= 0 ? hw_gm_pages_addr[meta[i].parent] : 0u;
        p.parentRow = meta[i].parent >= 0 ? meta[i].parent_row : 0u;
        p.rowsFn = cb_rfn;
        memcpy(G2H(hw_gm_pages_addr[i]), &p, sizeof p);
        if (!hw_gm_call1(c, hw_gm_add_fn, hw_gm_pages_addr[i])) {
            LOG("in-game options page %u registration failed (%s)", i, backend ? backend : "?");
            return;
        }
    }

    snprintf(game_menu_backend, sizeof game_menu_backend, "%s", backend ? backend : "unknown");
    game_menu_ready = true;
    LOG("in-game options registered %u pages via %s (api=%u slab=%u/%u)",
        (U)HW_PG_COUNT, game_menu_backend, api_ver, hw_gm_slab_off, (U)HW_GM_SLAB_SIZE);
}

static void hw_gm_tick_hle(Cpu *c) {
    if (!hw_gm_init_done) {
        hw_gm_try_register(c);
    }
    if (active && !hw_gm_catalog_synced) {
        hw_gm_sync_catalog_labels();
    }
    if (game_menu_ready && hw_gm_shown_fn) {
        bool any = false;
        for (U i = 0; i < HW_PG_COUNT; ++i) {
            if (hw_gm_call1(c, hw_gm_shown_fn, hw_gm_pages_addr[i])) {
                any = true;
                break;
            }
        }
        game_menu_open = any;
    }
    if (hw_gm_upd_prev) dispatch_fn(c, hw_gm_upd_prev);
    else if (original_fn) original_fn(c, GU(0x3da8fcu));
}

static void hw_opt_redraw(U win) {
    if (hw_gm_valid_ptr(win)) hw_opt_win = win;
    hw_opt_redraw_orig(win);
}

static void hw_opt_forgame(U win) {
    U sd = AT(GU(0x1897f78u));
    bool guard = !hw_gm_legacy && game_menu_open && hw_gm_valid_ptr(sd) && BYTE(sd + 0x446cu) == 0;
    if (guard) BYTE(sd + 0x446cu) = 1;
    hw_opt_forgame_orig(win);
    if (guard) BYTE(sd + 0x446cu) = 0;
}

static bool install_game_menu(void) {
    hw_gm_find_sym = (U (*)(const char *))(void *)host_symbol("loader_find_symbol");
    hw_gm_hle_alloc = (U (*)(U))(void *)host_symbol("hle_alloc");
    if (!hw_gm_hle_alloc || !register_hle || !hook_get || !hook_set || !dispatch_fn) {
        LOG("in-game options missing Relink exports, using F1");
        return false;
    }

    if (AT(GU(0x5e635cu))) LINK(0x5e635c, hw_opt_redraw, hw_opt_redraw_orig);
    if (AT(GU(0x5e7000u))) LINK(0x5e7000, hw_opt_forgame, hw_opt_forgame_orig);

    U addr = GU(0x3da8fcu);
    hw_gm_upd_prev = hook_get(addr);
    hw_gm_upd_inst = register_hle("HunterWardrobe.gm_tick", hw_gm_tick_hle);
    if (hw_gm_upd_inst && hook_set(addr, hw_gm_upd_inst)) {
        hw_gm_tick_installed = true;
    }
    return hw_gm_tick_installed;
}

static void hw_game_menu_shutdown(void) {
    if (hw_gm_tick_installed && hook_get && hook_set) {
        U addr = GU(0x3da8fcu);
        if (hw_gm_upd_inst && hook_get(addr) == hw_gm_upd_inst)
            hook_set(addr, hw_gm_upd_prev);
        hw_gm_tick_installed = false;
    }
    moh_shutdown();
    game_menu_open = false;
    game_menu_ready = false;
}
