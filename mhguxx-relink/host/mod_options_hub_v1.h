#ifndef MOD_OPTIONS_HUB_V1_H
#define MOD_OPTIONS_HUB_V1_H

/*
 * mod_options_hub_v1.h — Mod-agnostic single-header drop-in implementing the
 * ModOptionsHub.v1 shared native Start->Options->Mod选项 hub protocol for
 * MHGUXX-Relink 1.4.0 Runtime Mods.
 *
 * Behavior:
 *   1. If Purple-lib (purple_lib.nro, API >= 6) is loaded, returns Purple-lib's
 *      guest addresses and installs ZERO Start-Menu hooks.
 *   2. Otherwise elects the first Runtime Mod calling moh_acquire() via Relink's
 *      mutex-locked hle_register("ModOptionsHub.v1.api_version", ...) to host:
 *        - 7 Start-Menu hooks (village/lobby 0x792490/0x7918d8 + quest 0x6786d0/0x6793d0)
 *        - cloned 9-slot cUIOOption vtable (inline <=8 & 3-slot carousel >8 choices)
 *      Subsequent Runtime Mods automatically join as clients sharing the same list.
 *
 * Requires: C99/C11, <stdbool.h>, <stdint.h>, <stdio.h>, <string.h>.
 * Target: MHGUXX-Relink Windows x64 (GUEST_BASE = 0x10000000000ull, game 1.4.0).
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifndef MOH_GUEST_BASE
#define MOH_GUEST_BASE 0x10000000000ull
#endif

#define MOH_API_VERSION   6u
#define MOH_MAX_PAGES     64u
#define MOH_MAX_STACK     8u
#define MOH_SLAB_SIZE     16384u
#define MOH_VTBL_SIZE     0xacu
#define MOH_VTBL_ORIG_OFF 0x1772c80u
#define MOH_VTBL_BASE_OFF 0x1772c88u
#define MOH_SM_LOBBY_VTBL 0x177e424u
#define MOH_SM_QUEST_VTBL 0x177aeb8u
#define MOH_ANY_ROW       0xffffffffu

#define MOH_SYM_VER       "ModOptionsHub.v1.api_version"
#define MOH_SYM_ADD       "ModOptionsHub.v1.add_options"
#define MOH_SYM_SHOWN     "ModOptionsHub.v1.options_shown"

typedef struct {
    uint32_t r[16];
    uint32_t cpsr;
} MohGuestCpu;

typedef void (*MohGuestFn)(MohGuestCpu *c);
typedef uint32_t (*MohHleRegisterFn)(const char *name, MohGuestFn fn);
typedef void (*MohGuestCallFn)(MohGuestCpu *c, uint32_t addr);
typedef uint32_t (*MohFnHookGetFn)(uint32_t addr);
typedef bool (*MohFnHookSetFn)(uint32_t addr, uint32_t detour);
typedef void (*MohFnHookCallOrigFn)(MohGuestCpu *c, uint32_t addr);
typedef uint32_t (*MohHleAllocFn)(uint32_t size);
typedef uint32_t (*MohFindSymFn)(const char *name);
typedef void (*MohLogFn)(const char *msg);

typedef struct {
    uint32_t game_base;               /* typically 0x00200000u */
    MohHleRegisterFn hle_register;
    MohGuestCallFn guest_call;
    MohFnHookGetFn fnhook_get;
    MohFnHookSetFn fnhook_set;
    MohFnHookCallOrigFn fnhook_call_original;
    MohHleAllocFn hle_alloc;
    MohFindSymFn find_symbol;         /* optional: enables Purple-lib detection */
    MohLogFn log;                     /* optional */
    void (*on_redraw_win)(uint32_t win); /* optional: track active cUIOOption */
    const char *submenu_title;        /* optional UTF-8 override, default "Mod选项" */
    const char *submenu_hint;         /* optional UTF-8 override */
    const char *empty_hint;           /* optional UTF-8 override */
} MohHostCtx;

/* Purple-lib API v6 compatible 32-bit guest structs */
typedef struct {
    uint32_t size, user, title, rows, row, get, set, save, text, open, help, parent, parentRow, rowsFn;
} MohPage15;

typedef struct {
    uint32_t title, hint, labels, count, kind, extra[4], flags;
} MohRow14;

typedef struct {
    uint32_t page_addr;
    uint32_t rows;
    uint32_t saved_cursor;
    uint32_t from_row;
} MohFrame;

static MohHostCtx g_moh_ctx;
static bool g_moh_won = false;
static bool g_moh_is_host = false;
static bool g_moh_installed = false;
static bool g_moh_using_purplelib = false;

static uint32_t g_moh_slab = 0, g_moh_vptr = 0;
static uint32_t g_moh_gs_title = 0, g_moh_gs_hint = 0, g_moh_gs_empty = 0;
static uint32_t g_moh_gs_title_buf = 0, g_moh_gs_hint_buf = 0, g_moh_gs_row = 0;
static uint32_t g_moh_gs_slot[8];

static uint32_t g_moh_pages[MOH_MAX_PAGES], g_moh_page_cnt = 0;
static uint32_t g_moh_roots[MOH_MAX_PAGES], g_moh_root_cnt = 0;

static uint32_t g_moh_win = 0, g_moh_depth = 0, g_moh_saved_root_cur = 0;
static MohFrame g_moh_stack[MOH_MAX_STACK];

static bool g_moh_editing = false;
static uint32_t g_moh_edit_row = 0, g_moh_edit_orig = 0, g_moh_edit_val = 0, g_moh_edit_cnt = 0;

static const uint32_t g_moh_sm_offs[7] = {
    0x792490u, 0x6786d0u, 0x7918d8u, 0x6793d0u, 0x66fd7cu, 0x674da0u, 0x674e7cu
};
static uint32_t g_moh_sm_prev[7];
static uint32_t g_moh_sm_inst[7];

static inline uint8_t *moh_g2h(uint32_t a) { return (uint8_t *)(uintptr_t)(MOH_GUEST_BASE + (uint64_t)a); }
static inline bool moh_sane(uint32_t a) { return a >= 0x01000000u && a < 0xf0000000u && !(a & 3u); }
static inline bool moh_sane_any(uint32_t a) { return a >= 0x00200000u && a < 0xf8000000u; }
static inline uint32_t moh_r32(uint32_t a) { return a ? *(const uint32_t *)moh_g2h(a) : 0u; }
static inline void moh_w32(uint32_t a, uint32_t v) { if (a) *(uint32_t *)moh_g2h(a) = v; }
static inline uint16_t moh_r16(uint32_t a) { return a ? *(const uint16_t *)moh_g2h(a) : 0u; }
static inline void moh_w16(uint32_t a, uint16_t v) { if (a) *(uint16_t *)moh_g2h(a) = v; }
static inline uint8_t moh_r8(uint32_t a) { return a ? *(const uint8_t *)moh_g2h(a) : 0u; }
static inline void moh_w8(uint32_t a, uint8_t v) { if (a) *(uint8_t *)moh_g2h(a) = v; }

static void moh_log_msg(const char *s) { if (g_moh_ctx.log && s) g_moh_ctx.log(s); }

/* Save/restore ONLY r[0..15] so Cpu.pc at offset 64 is never clobbered. */
static uint32_t moh_call(MohGuestCpu *c, uint32_t fn, int n, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3) {
    if (!c || !fn || !g_moh_ctx.guest_call) return 0u;
    uint32_t sr[16];
    memcpy(sr, c->r, sizeof(sr));
    if (n > 0) c->r[0] = a0;
    if (n > 1) c->r[1] = a1;
    if (n > 2) c->r[2] = a2;
    if (n > 3) c->r[3] = a3;
    g_moh_ctx.guest_call(c, fn);
    uint32_t ret = c->r[0];
    memcpy(c->r, sr, sizeof(sr));
    return ret;
}

static void moh_show_hint(MohGuestCpu *c, uint32_t gs_text) {
    if (!c || !gs_text || !g_moh_ctx.guest_call) return;
    uint32_t sr[16];
    memcpy(sr, c->r, sizeof(sr));
    uint32_t nsp = (c->r[13] - 0x10u) & ~7u;
    c->r[13] = nsp;
    moh_w32(nsp + 0u, 0u);
    moh_w32(nsp + 4u, 1u);
    moh_w32(nsp + 8u, gs_text);
    c->r[0] = 4u; c->r[1] = 0u; c->r[2] = 1u; c->r[3] = 0xeu;
    g_moh_ctx.guest_call(c, g_moh_ctx.game_base + 0x65e5bcu);
    memcpy(c->r, sr, sizeof(sr));
}

static void moh_sound(MohGuestCpu *c, uint32_t id) {
    /* NOTE: offset is main + 0x54f260u (runtime VA 0x74f260u). */
    moh_call(c, g_moh_ctx.game_base + 0x54f260u, 2, 0u, id, 0u, 0u);
}

static void moh_put_utf8(uint32_t dst_g, const char *s, uint32_t cap) {
    if (!dst_g || !cap) return;
    uint8_t *d = moh_g2h(dst_g);
    if (!s || !s[0]) { d[0] = 0; return; }
    size_t len = strlen(s);
    if (len >= cap) len = cap - 1u;
    while (len > 0 && ((uint8_t)s[len] & 0xc0u) == 0x80u) len--;
    memcpy(d, s, len);
    d[len] = 0;
}

static void moh_copy_gstr(uint32_t dst_g, uint32_t src_g, uint32_t cap) {
    if (!moh_sane_any(src_g)) { moh_w8(dst_g, 0); return; }
    moh_put_utf8(dst_g, (const char *)moh_g2h(src_g), cap);
}

static bool moh_read_page(uint32_t addr, MohPage15 *out) {
    if (!moh_sane_any(addr) || !out) return false;
    memcpy(out, moh_g2h(addr), sizeof(*out));
    return out->size >= 40u;
}

static uint32_t moh_lang(void) {
    uint32_t gm = moh_r32(g_moh_ctx.game_base + 0x188c670u);
    if (moh_sane(gm)) {
        uint32_t l = moh_r8(gm + 0x4cu);
        if (l >= 1u && l <= 8u) return l;
    }
    return 2u;
}

static bool moh_fetch_row(MohGuestCpu *c, const MohPage15 *p, uint32_t row, MohRow14 *out) {
    if (!p || !p->row || !out) return false;
    memset(moh_g2h(g_moh_gs_row), 0, sizeof(*out));
    if (!moh_call(c, p->row, 4, p->user, moh_lang(), row, g_moh_gs_row)) return false;
    memcpy(out, moh_g2h(g_moh_gs_row), sizeof(*out));
    return true;
}

static uint32_t moh_active_page(void) { return g_moh_depth ? g_moh_stack[g_moh_depth - 1u].page_addr : 0u; }
static uint32_t moh_active_rows(void) { return g_moh_depth ? g_moh_stack[g_moh_depth - 1u].rows : g_moh_root_cnt; }
static uint32_t moh_cursor(uint32_t win) { return moh_sane(win) ? (uint32_t)moh_r16(win + 0x5cu) * 8u + moh_r8(win + 0x59u) : 0u; }

static void moh_set_list(MohGuestCpu *c, uint32_t win, uint32_t cnt, uint32_t cur) {
    if (!moh_sane(win)) return;
    uint32_t sc = (cnt > 0 && cur < cnt) ? cur : 0u;
    moh_call(c, g_moh_ctx.game_base + 0x54ee34u, 3, win + 0x4cu, cnt, 3u, 0u);
    moh_w16(win + 0x5cu, (uint16_t)(sc / 8u));
    moh_w8(win + 0x59u, (uint8_t)(sc % 8u));
    moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
}

static void moh_exit_edit(MohGuestCpu *c, uint32_t win) {
    if (!moh_sane(win)) return;
    moh_call(c, g_moh_ctx.game_base + 0x54ecc0u, 2, win + 0x4cu, 0u, 0u, 0u);
    moh_w32(win + 0x74u, 1u);
    moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
}

static uint32_t moh_page_rows(MohGuestCpu *c, const MohPage15 *p, uint32_t from_row) {
    return (p->size >= 56u && p->rowsFn) ? moh_call(c, p->rowsFn, 2, p->user, from_row, 0u, 0u) : p->rows;
}

static uint32_t moh_find_child(uint32_t parent, uint32_t row) {
    uint32_t wild = 0u;
    for (uint32_t i = 0; i < g_moh_page_cnt; i++) {
        MohPage15 p;
        if (!moh_read_page(g_moh_pages[i], &p) || p.parent != parent) continue;
        if (p.parentRow == row) return g_moh_pages[i];
        if (p.parentRow == MOH_ANY_ROW && !wild) wild = g_moh_pages[i];
    }
    return wild;
}

static void moh_push_page(MohGuestCpu *c, uint32_t win, uint32_t paddr, uint32_t from_row) {
    if (g_moh_depth >= MOH_MAX_STACK) return;
    MohPage15 p;
    if (!moh_read_page(paddr, &p)) return;
    uint32_t cur = moh_cursor(win);
    if (g_moh_depth > 0) g_moh_stack[g_moh_depth - 1u].saved_cursor = cur;
    else g_moh_saved_root_cur = cur;
    uint32_t rows = moh_page_rows(c, &p, from_row);
    MohFrame *fr = &g_moh_stack[g_moh_depth++];
    fr->page_addr = paddr; fr->rows = rows; fr->saved_cursor = 0u; fr->from_row = from_row;
    g_moh_editing = false;
    moh_exit_edit(c, win);
    moh_set_list(c, win, rows, 0u);
}

static void moh_restore_vtable(uint32_t menu_obj) {
    if (!g_moh_win || !g_moh_vptr) return;
    if (menu_obj && moh_sane(menu_obj)) {
        uint32_t sub = moh_r32(menu_obj + 0x34u);
        uint32_t win = moh_sane(sub) ? moh_r32(sub + 0x7cu) : 0u;
        if (win != g_moh_win) return;
    }
    if (moh_r32(g_moh_win) == g_moh_vptr) moh_w32(g_moh_win, g_moh_ctx.game_base + MOH_VTBL_BASE_OFF);
    g_moh_win = 0u; g_moh_depth = 0u; g_moh_editing = false;
}

static void moh_hle_ver(MohGuestCpu *c) { g_moh_won = true; c->r[0] = MOH_API_VERSION; }
static void moh_hle_nop(MohGuestCpu *c) { c->r[0] = 0u; }

static void moh_hle_add(MohGuestCpu *c) {
    uint32_t addr = c->r[0];
    MohPage15 p;
    if (!moh_read_page(addr, &p) || g_moh_page_cnt >= MOH_MAX_PAGES) { c->r[0] = 0u; return; }
    for (uint32_t i = 0; i < g_moh_page_cnt; i++) if (g_moh_pages[i] == addr) { c->r[0] = 1u; return; }
    g_moh_pages[g_moh_page_cnt++] = addr;
    if (!p.parent && g_moh_root_cnt < MOH_MAX_PAGES) g_moh_roots[g_moh_root_cnt++] = addr;
    c->r[0] = 1u;
}

static void moh_hle_shown(MohGuestCpu *c) {
    c->r[0] = (g_moh_win && g_moh_depth > 0 && moh_active_page() == c->r[0]) ? 1u : 0u;
}

static inline void moh_chain_sm(MohGuestCpu *c, int i) {
    if (g_moh_sm_prev[i]) g_moh_ctx.guest_call(c, g_moh_sm_prev[i]);
    else g_moh_ctx.fnhook_call_original(c, g_moh_ctx.game_base + g_moh_sm_offs[i]);
}

static bool moh_sm_match(uint32_t s, uint32_t row) {
    if (!moh_sane(s)) return false;
    uint32_t vt = moh_r32(s);
    return (vt == g_moh_ctx.game_base + MOH_SM_LOBBY_VTBL && row == 0xeu) ||
           (vt == g_moh_ctx.game_base + MOH_SM_QUEST_VTBL && row == 0xau);
}

static bool moh_sm_ok(uint32_t s, uint32_t row) {
    return moh_sane(s) && moh_r32(s + 0xb4u) > 1u && moh_r32(s + 0xccu) > 1u &&
           moh_r32(s + 0xb0u) && moh_r32(s + 0xc8u) && moh_r32(s + 0xa8u) && moh_r32(s + 0xc0u) &&
           row < moh_r32(s + 0xacu);
}

static void moh_sm_size(MohGuestCpu *c, int i) {
    uint32_t s = c->r[0], row = c->r[1];
    moh_chain_sm(c, i);
    if (!c->r[0] && moh_sm_match(s, row) && moh_sm_ok(s, row)) {
        moh_call(c, g_moh_ctx.game_base + 0x670098u, 3, s, 2u, 1u, 0u);
        c->r[0] = 1u;
    }
}
static void moh_lobby_size(MohGuestCpu *c) { moh_sm_size(c, 0); }
static void moh_quest_size(MohGuestCpu *c) { moh_sm_size(c, 1); }

static void moh_sm_fill(MohGuestCpu *c, int i) {
    uint32_t s = c->r[0];
    moh_chain_sm(c, i);
    if (!moh_sane(s)) return;
    uint32_t row = moh_r32(s + 0x4cu);
    if (!moh_sm_match(s, row) || !moh_sm_ok(s, row)) return;
    uint32_t mf = moh_r32(s + 0xa8u), si = moh_r32(s + 0xb0u), mm = moh_r32(s + 0xc0u), sm = moh_r32(s + 0xc8u);
    moh_w8(si + 0u, moh_r8(mf + row * 8u));
    moh_w32(si + 4u, moh_r32(mf + row * 8u + 4u));
    *(uint64_t *)moh_g2h(sm + 4u) = *(const uint64_t *)moh_g2h(mm + row * 12u + 4u);
    moh_w8(si + 8u, g_moh_root_cnt > 0 ? 1u : 0u);
    moh_w32(si + 12u, g_moh_gs_title);
    moh_w8(sm + 16u, 0xffu);
}
static void moh_lobby_fill(MohGuestCpu *c) { moh_sm_fill(c, 2); }
static void moh_quest_fill(MohGuestCpu *c) { moh_sm_fill(c, 3); }

static void moh_submenu_help(MohGuestCpu *c) {
    uint32_t s = c->r[0];
    moh_chain_sm(c, 4);
    if (!moh_sane(s) || moh_r32(s + 0x48u) != 1u) return;
    uint32_t row = moh_r32(s + 0x4cu);
    if (!moh_sm_match(s, row) || !moh_sm_ok(s, row)) return;
    if (moh_r32(moh_r32(s + 0xb0u) + 12u) != g_moh_gs_title) return;
    uint32_t cur = (uint32_t)moh_r8(s + 0x109u) + (uint32_t)moh_r8(s + 0x10au) * (uint32_t)moh_r16(s + 0x10cu);
    if (cur == 1u) moh_show_hint(c, g_moh_gs_hint);
}

static void moh_options_run(MohGuestCpu *c) {
    uint32_t s = c->r[0];
    bool swapped = false;
    if (moh_sane(s) && moh_r32(s + 0x58u) == 0u) {
        uint32_t row = moh_r32(s + 0x4cu);
        if (moh_sm_match(s, row) && moh_sm_ok(s, row)) {
            uint32_t sub = moh_r32(s + 0x34u);
            uint32_t win = moh_sane(sub) ? moh_r32(sub + 0x7cu) : 0u;
            bool mod_options = moh_r32(s + 0x50u) == 1u &&
                moh_r32(moh_r32(s + 0xb0u) + 12u) == g_moh_gs_title;
            // GU can reuse this window after B without calling options_close.
            // Restore the stock table before the game opens either submenu.
            if (win == g_moh_win) moh_restore_vtable(s);
            if (mod_options && moh_sane(win) && moh_r32(win) == g_moh_ctx.game_base + MOH_VTBL_BASE_OFF) {
                moh_w32(win, g_moh_vptr);
                g_moh_win = win; g_moh_depth = 0u; g_moh_saved_root_cur = 0u; g_moh_editing = false;
                swapped = true;
            }
        }
    }
    moh_chain_sm(c, 5);
    if (swapped && c->r[0] != 0u) moh_restore_vtable(s);
}

static void moh_options_close(MohGuestCpu *c) {
    uint32_t s = c->r[0];
    moh_chain_sm(c, 6);
    moh_restore_vtable(s);
}

static void moh_win_update(MohGuestCpu *c) {
    uint32_t win = c->r[0];
    if (g_moh_editing && moh_sane(win) && moh_r32(win + 0x74u) != 2u) {
        MohPage15 p;
        if (moh_read_page(moh_active_page(), &p) && p.save) moh_call(c, p.save, 1, p.user, 0u, 0u, 0u);
        g_moh_editing = false;
        moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
    }
    g_moh_ctx.guest_call(c, g_moh_ctx.game_base + 0x5e5840u);
}

static void moh_win_count(MohGuestCpu *c) {
    uint32_t n = moh_active_rows();
    c->r[0] = n ? n : 1u;
}

static void moh_win_title(MohGuestCpu *c) {
    if (!g_moh_depth) { c->r[0] = g_moh_gs_title; return; }
    MohPage15 p;
    if (moh_read_page(moh_active_page(), &p) && p.title) {
        uint32_t s = moh_call(c, p.title, 1, p.user, 0u, 0u, 0u);
        if (moh_sane_any(s)) { moh_copy_gstr(g_moh_gs_title_buf, s, 128u); c->r[0] = g_moh_gs_title_buf; return; }
    }
    c->r[0] = g_moh_gs_title;
}

static void moh_win_describe(MohGuestCpu *c) {
    uint32_t out = c->r[1], pg = c->r[2] & 0xffffu, ip = c->r[3] & 0xffu;
    if (!moh_sane_any(out) || ip >= 8u) return;
    uint32_t row = pg * 8u + ip, sb = g_moh_gs_slot[ip];
    uint32_t tb = sb, l0 = sb + 128u, l1 = sb + 256u, l2 = sb + 384u;
    memset(moh_g2h(out), 0, 0x30);
    moh_w32(out + 4u, 8u);
    if (!g_moh_depth) {
        if (!g_moh_root_cnt) { moh_w32(out, g_moh_gs_empty); return; }
        if (row >= g_moh_root_cnt) return;
        MohPage15 p;
        if (!moh_read_page(g_moh_roots[row], &p)) return;
        uint32_t t = p.title ? moh_call(c, p.title, 1, p.user, 0u, 0u, 0u) : 0u;
        moh_copy_gstr(tb, t ? t : g_moh_gs_title, 128u);
        moh_w32(out, tb);
        return;
    }
    MohPage15 p; MohRow14 r14;
    if (!moh_read_page(moh_active_page(), &p) || !moh_fetch_row(c, &p, row, &r14)) {
        moh_w32(out, g_moh_gs_empty); return;
    }
    moh_copy_gstr(tb, r14.title, 128u);
    moh_w32(out, tb);
    if (r14.kind == 0u && !(r14.flags & 4u) && r14.count > 0u && moh_sane_any(r14.labels)) {
        uint32_t cnt = r14.count;
        if (cnt <= 8u) {
            moh_w16(out + 12u, (uint16_t)cnt); moh_w8(out + 14u, (uint8_t)cnt);
            for (uint32_t k = 0; k < cnt; k++) moh_w32(out + 16u + k * 4u, moh_r32(r14.labels + k * 4u));
        } else if (g_moh_editing && g_moh_edit_row == row) {
            uint32_t cur = g_moh_edit_val % cnt;
            moh_copy_gstr(l0, moh_r32(r14.labels + ((cur + cnt - 1u) % cnt) * 4u), 128u);
            moh_copy_gstr(l1, moh_r32(r14.labels + cur * 4u), 128u);
            moh_copy_gstr(l2, moh_r32(r14.labels + ((cur + 1u) % cnt) * 4u), 128u);
            moh_w16(out + 12u, 3u); moh_w8(out + 14u, 3u);
            moh_w32(out + 16u, l0); moh_w32(out + 20u, l1); moh_w32(out + 24u, l2);
        } else {
            uint32_t cur = p.get ? (moh_call(c, p.get, 2, p.user, row, 0u, 0u) % cnt) : 0u;
            moh_copy_gstr(l0, moh_r32(r14.labels + cur * 4u), 128u);
            moh_w16(out + 12u, 1u); moh_w8(out + 14u, 1u); moh_w32(out + 16u, l0);
        }
        return;
    }
    if (r14.count >= 1u && moh_sane_any(r14.labels)) {
        uint32_t lv = moh_r32(r14.labels);
        if (moh_sane_any(lv)) {
            moh_copy_gstr(l0, lv, 128u);
            moh_w16(out + 12u, 1u); moh_w8(out + 14u, 1u); moh_w32(out + 16u, l0);
        }
    }
}

static void moh_win_get(MohGuestCpu *c) {
    if (!g_moh_depth) { c->r[0] = 0u; return; }
    uint32_t row = (c->r[1] & 0xffffu) * 8u + (c->r[2] & 0xffu);
    MohPage15 p; MohRow14 r14;
    if (!moh_read_page(moh_active_page(), &p) || !moh_fetch_row(c, &p, row, &r14) ||
        r14.kind != 0u || (r14.flags & 4u) || !r14.count) { c->r[0] = 0u; return; }
    if (r14.count > 8u) { c->r[0] = (g_moh_editing && g_moh_edit_row == row) ? 1u : 0u; return; }
    uint32_t v = (g_moh_editing && g_moh_edit_row == row) ? g_moh_edit_val : (p.get ? moh_call(c, p.get, 2, p.user, row, 0u, 0u) : 0u);
    c->r[0] = v < r14.count ? v : 0u;
}

static void moh_win_set(MohGuestCpu *c) {
    if (!g_moh_editing || !g_moh_depth) return;
    uint32_t win = c->r[0], row = (c->r[1] & 0xffffu) * 8u + (c->r[2] & 0xffu);
    if (row != g_moh_edit_row) return;
    uint32_t val = c->r[13] ? moh_r32(c->r[13]) : 0u; /* stack arg [sp+0] */
    MohPage15 p; MohRow14 r14;
    if (!moh_read_page(moh_active_page(), &p) || !moh_fetch_row(c, &p, row, &r14) ||
        r14.kind != 0u || (r14.flags & 4u) || !r14.count) return;
    uint32_t nv = g_moh_edit_val;
    if (r14.count > 8u) {
        if (val == 0u) nv = (g_moh_edit_val + r14.count - 1u) % r14.count;
        else if (val == 2u) nv = (g_moh_edit_val + 1u) % r14.count;
        else if (val == 1u) nv = g_moh_edit_orig;
    } else if (val < r14.count) nv = val;
    if (nv != g_moh_edit_val) {
        g_moh_edit_val = nv;
        if (p.set) moh_call(c, p.set, 3, p.user, row, nv, 0u);
        if (moh_sane(win)) moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
    }
}

static void moh_win_state(MohGuestCpu *c) {
    uint32_t win = c->r[0];
    if (!moh_sane(win) || moh_r32(win + 0x74u) != 2u) return;
    uint32_t row = (c->r[1] & 0xffffu) * 8u + (c->r[2] & 0xffu);
    if (!g_moh_depth) {
        if (row < g_moh_root_cnt) {
            g_moh_saved_root_cur = row;
            moh_push_page(c, win, g_moh_roots[row], row);
            moh_sound(c, 1u);
        } else { moh_exit_edit(c, win); moh_sound(c, 2u); }
        return;
    }
    uint32_t pa = moh_active_page();
    MohPage15 p; MohRow14 r14;
    if (!moh_read_page(pa, &p) || !moh_fetch_row(c, &p, row, &r14) || (r14.flags & 4u)) {
        moh_exit_edit(c, win); moh_sound(c, 2u); return;
    }
    if (r14.kind == 4u) {
        uint32_t ch = moh_find_child(pa, row);
        if (ch) { moh_push_page(c, win, ch, row); moh_sound(c, 1u); }
        else { moh_exit_edit(c, win); moh_sound(c, 2u); }
        return;
    }
    if (r14.kind == 3u) {
        moh_exit_edit(c, win);
        if (p.open) moh_call(c, p.open, 2, p.user, row, 0u, 0u);
        moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
        return;
    }
    if (r14.kind == 0u && r14.count > 0u) {
        uint32_t cur = p.get ? moh_call(c, p.get, 2, p.user, row, 0u, 0u) : 0u;
        if (cur >= r14.count) cur = 0u;
        g_moh_editing = true; g_moh_edit_row = row; g_moh_edit_orig = cur; g_moh_edit_val = cur; g_moh_edit_cnt = r14.count;
        moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
        return;
    }
    moh_exit_edit(c, win);
}

static void moh_win_redraw(MohGuestCpu *c) {
    uint32_t win = c->r[0];
    if (g_moh_ctx.on_redraw_win && moh_sane(win)) g_moh_ctx.on_redraw_win(win);
    g_moh_ctx.guest_call(c, g_moh_ctx.game_base + 0x5e635cu);
    if (!moh_sane(win)) return;
    if (!g_moh_depth) { moh_show_hint(c, g_moh_root_cnt ? g_moh_gs_hint : g_moh_gs_empty); return; }
    MohPage15 p; MohRow14 r14;
    if (moh_read_page(moh_active_page(), &p) && moh_fetch_row(c, &p, moh_cursor(win), &r14) && moh_sane_any(r14.hint)) {
        moh_copy_gstr(g_moh_gs_hint_buf, r14.hint, 512u);
        moh_show_hint(c, g_moh_gs_hint_buf);
    }
}

static void moh_win_frame(MohGuestCpu *c) {
    uint32_t win = c->r[0];
    if (!moh_sane(win)) return;
    uint32_t st = moh_r32(win + 0x74u), sub = moh_r32(win + 0x80u);
    if (st == 8u && sub == 2u && g_moh_depth > 0u) {
        MohPage15 p;
        if (moh_read_page(moh_active_page(), &p) && p.save) moh_call(c, p.save, 1, p.user, 0u, 0u, 0u);
        g_moh_depth--; g_moh_editing = false;
        moh_sound(c, 0u);
        if (!g_moh_depth) moh_set_list(c, win, g_moh_root_cnt ? g_moh_root_cnt : 1u, g_moh_saved_root_cur);
        else {
            MohFrame *pf = &g_moh_stack[g_moh_depth - 1u];
            MohPage15 pp;
            if (moh_read_page(pf->page_addr, &pp)) pf->rows = moh_page_rows(c, &pp, pf->from_row);
            moh_set_list(c, win, pf->rows ? pf->rows : 1u, pf->saved_cursor);
        }
        moh_w32(win + 0x74u, 1u); moh_w32(win + 0x80u, 1u);
        moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
        return;
    }
    if (g_moh_editing && st == 2u && g_moh_edit_cnt > 8u) {
        uint32_t pad = moh_r32(g_moh_ctx.game_base + 0x188c670u);
        if (moh_sane(pad)) {
            uint32_t trig = moh_r32(pad + 0x6c34u) & ~moh_r32(pad + 0x6bfcu);
            if (trig & 0xa0u) {
                g_moh_edit_val = (trig & 0x80u)
                    ? (g_moh_edit_val + g_moh_edit_cnt - 1u) % g_moh_edit_cnt
                    : (g_moh_edit_val + 1u) % g_moh_edit_cnt;
                MohPage15 p;
                if (moh_read_page(moh_active_page(), &p) && p.set)
                    moh_call(c, p.set, 3, p.user, g_moh_edit_row, g_moh_edit_val, 0u);
                moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
                return;
            }
        }
    }
    if (g_moh_editing && st != 2u) {
        g_moh_editing = false;
        MohPage15 p;
        if (moh_read_page(moh_active_page(), &p) && p.save) moh_call(c, p.save, 1, p.user, 0u, 0u, 0u);
        moh_w8(win + 0x78u, (uint8_t)(moh_r8(win + 0x78u) | 1u));
    }
}

static bool moh_install_host(void) {
    if (g_moh_installed) return true;
    if (g_moh_ctx.fnhook_get(g_moh_ctx.game_base + g_moh_sm_offs[0]) != 0u) {
        moh_log_msg("[mod-hub] 0x792490 already hooked by a non-protocol mod; skipping standalone hub");
        return false;
    }
    g_moh_slab = g_moh_ctx.hle_alloc(MOH_SLAB_SIZE);
    if (!g_moh_slab) return false;
    memset(moh_g2h(g_moh_slab), 0, MOH_SLAB_SIZE);
    uint32_t off = 0;
    uint32_t vm = g_moh_slab + off; off += 0xb0u;
    memcpy(moh_g2h(vm), moh_g2h(g_moh_ctx.game_base + MOH_VTBL_ORIG_OFF), MOH_VTBL_SIZE);
    g_moh_vptr = vm + 8u;
    g_moh_gs_title = g_moh_slab + off; off += 32u;
    moh_put_utf8(g_moh_gs_title, g_moh_ctx.submenu_title ? g_moh_ctx.submenu_title : "Mod选项", 32u);
    g_moh_gs_hint = g_moh_slab + off; off += 128u;
    moh_put_utf8(g_moh_gs_hint, g_moh_ctx.submenu_hint ? g_moh_ctx.submenu_hint : "更改已安装 Mod 的设置。", 128u);
    g_moh_gs_empty = g_moh_slab + off; off += 128u;
    moh_put_utf8(g_moh_gs_empty, g_moh_ctx.empty_hint ? g_moh_ctx.empty_hint : "当前没有已注册的 Mod 设置。", 128u);
    g_moh_gs_title_buf = g_moh_slab + off; off += 128u;
    g_moh_gs_hint_buf = g_moh_slab + off; off += 512u;
    g_moh_gs_row = g_moh_slab + off; off += 64u;
    for (int i = 0; i < 8; i++) { g_moh_gs_slot[i] = g_moh_slab + off; off += 512u; }

    static const char *const wn[9] = {"win_update","win_count","win_title","win_describe","win_get","win_set","win_state","win_redraw","win_frame"};
    static const uint32_t wo[9] = {0x4cu,0x60u,0x64u,0x68u,0x6cu,0x74u,0x84u,0x90u,0x94u};
    MohGuestFn wf[9] = {moh_win_update,moh_win_count,moh_win_title,moh_win_describe,moh_win_get,moh_win_set,moh_win_state,moh_win_redraw,moh_win_frame};
    for (int i = 0; i < 9; i++) {
        char k[64]; snprintf(k, sizeof(k), "ModOptionsHub.v1.%s", wn[i]);
        uint32_t st = g_moh_ctx.hle_register(k, wf[i]);
        if (!st) return false;
        moh_w32(g_moh_vptr + wo[i], st);
    }
    static const char *const sn[7] = {"lobby_size","quest_size","lobby_fill","quest_fill","submenu_help","options_run","options_close"};
    MohGuestFn sf[7] = {moh_lobby_size,moh_quest_size,moh_lobby_fill,moh_quest_fill,moh_submenu_help,moh_options_run,moh_options_close};
    for (int i = 0; i < 7; i++) {
        uint32_t a = g_moh_ctx.game_base + g_moh_sm_offs[i];
        g_moh_sm_prev[i] = g_moh_ctx.fnhook_get(a);
        char k[64]; snprintf(k, sizeof(k), "ModOptionsHub.v1.%s", sn[i]);
        g_moh_sm_inst[i] = g_moh_ctx.hle_register(k, sf[i]);
        if (!g_moh_sm_inst[i] || !g_moh_ctx.fnhook_set(a, g_moh_sm_inst[i])) return false;
    }
    g_moh_ctx.hle_register(MOH_SYM_ADD, moh_hle_add);
    g_moh_ctx.hle_register(MOH_SYM_SHOWN, moh_hle_shown);
    g_moh_installed = true; g_moh_is_host = true;
    return true;
}

static bool moh_acquire(const MohHostCtx *ctx, MohGuestCpu *cpu,
                        uint32_t *out_ver, uint32_t *out_add, uint32_t *out_shown, const char **out_backend) {
    if (!ctx || !cpu || !ctx->guest_call) return false;
    g_moh_ctx = *ctx;
    if (ctx->find_symbol) {
        uint32_t pv = ctx->find_symbol("purplelib_api_version");
        uint32_t pa = ctx->find_symbol("purplelib_add_options");
        uint32_t ps = ctx->find_symbol("purplelib_options_shown");
        uint32_t ver = pv && pa && ps ? moh_call(cpu, pv, 1, 0u, 0u, 0u, 0u) : 0u;
        if (ver >= MOH_API_VERSION) {
            g_moh_using_purplelib = true;
            if (out_ver) *out_ver = ver;
            if (out_add) *out_add = pa;
            if (out_shown) *out_shown = ps;
            if (out_backend) *out_backend = "purple-lib";
            return true;
        }
    }
    if (!ctx->hle_register || !ctx->fnhook_get || !ctx->fnhook_set || !ctx->hle_alloc) return false;
    g_moh_won = false;
    uint32_t va = ctx->hle_register(MOH_SYM_VER, moh_hle_ver);
    uint32_t v = moh_call(cpu, va, 1, 0u, 0u, 0u, 0u);
    if (g_moh_won) {
        if (!moh_install_host()) return false;
        if (out_ver) *out_ver = MOH_API_VERSION;
        if (out_add) *out_add = ctx->hle_register(MOH_SYM_ADD, moh_hle_add);
        if (out_shown) *out_shown = ctx->hle_register(MOH_SYM_SHOWN, moh_hle_shown);
        if (out_backend) *out_backend = "ModOptionsHub.v1 (host)";
        return true;
    }
    if (v < MOH_API_VERSION) return false;
    uint32_t aa = ctx->hle_register(MOH_SYM_ADD, moh_hle_nop);
    uint32_t sa = ctx->hle_register(MOH_SYM_SHOWN, moh_hle_nop);
    if (!aa || !sa) return false;
    if (out_ver) *out_ver = v;
    if (out_add) *out_add = aa;
    if (out_shown) *out_shown = sa;
    if (out_backend) *out_backend = "ModOptionsHub.v1 (client)";
    return true;
}

static void moh_shutdown(void) {
    if (!g_moh_is_host || !g_moh_installed) return;
    moh_restore_vtable(0u);
    if (g_moh_ctx.fnhook_get && g_moh_ctx.fnhook_set) {
        for (int i = 0; i < 7; i++) {
            uint32_t a = g_moh_ctx.game_base + g_moh_sm_offs[i];
            if (g_moh_sm_inst[i] && g_moh_ctx.fnhook_get(a) == g_moh_sm_inst[i])
                g_moh_ctx.fnhook_set(a, g_moh_sm_prev[i]);
        }
    }
    g_moh_installed = false; g_moh_is_host = false;
}

#endif /* MOD_OPTIONS_HUB_V1_H */
