// SPDX-License-Identifier: GPL-3.0-only
// Hunter Wardrobe for MHGU 1.4.0. Forge AArch32 guest plugin.
#include "api.h"
typedef unsigned U;
typedef unsigned char Byte;
typedef PurpleLibOptions Opt;
typedef PurpleLibApi Api;
typedef PurpleLibOptionRow Row;
static const Api *api;
extern void *malloc(U);
extern void free(void *);
extern void forge_log_trace(const char *, ...);
extern bool forge_input_isPressed(U), forge_input_isDown(U);
#define LOG(s, ...) forge_log_trace("[Wardrobe] " s, ##__VA_ARGS__)
#define AT(a) (*(U *)(uintptr_t)(a))
#define BYTE(a) (*(Byte *)(uintptr_t)(a))
#define GU(o) (base + (o))
static U base;
static void cp(void *out, const void *in, U n) {
    Byte *d = out;
    const Byte *s = in;
    while (n--)
        *d++ = *s++;
}
static U length(const char *p) {
    U n = 0;
    while (p[n])
        n++;
    return n;
}
static bool equal(const char *a, const char *b) {
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}
static bool prefix(const char *a, const char *b) {
    while (*b)
        if (*a++ != *b++)
            return false;
    return true;
}
static bool ends(const char *a, const char *b) {
    U n = length(a), m = length(b);
    return m <= n && equal(a + n - m, b);
}
static bool append(char *out, U max, const char *s) {
    U n = length(out);
    while (*s && n + 1 < max)
        out[n++] = *s++;
    out[n] = 0;
    return !*s;
}
static void digits(char *s, U v) {
    s[0] = '0' + v / 100;
    s[1] = '0' + v / 10 % 10;
    s[2] = '0' + v % 10;
}
static U crc(const char *s) {
    U v = ~0u;
    while (*s) {
        v ^= (Byte)*s++;
        for (U i = 0; i < 8; i++)
            v = (v >> 1) ^ ((0 - (v & 1)) & 0xedb88320u);
    }
    return v;
}
#define ROOT "app:/nativeNX/skin/mods/"
#define CAP 200
#define LIMIT 999
enum { PALICO = 16, CATEGORIES, WAIST = 2, CAT_SLOTS = 2 };
typedef struct {
    char dir[256], name[80];
    U id, weapon, part[5], model;
} Look;
static Look looks[CAP + 1];
static U owner[CAP + 1];
static U count, choices[4], weapons[15], keys = 1, run_plugins = 1, run_outfit_plugins = 1;
static U hide_sheathed, waist_keys = 1, preview_keys = 1;
static U cats[CAT_SLOTS];
static bool waist_hidden[CAP + 1];
enum { SWITCH_OFF, SWITCH_OUTFIT, SWITCH_WAIST, SWITCH_BLOCK };
enum { FOLLOW_LOOK, SHOW_WAIST, HIDE_WAIST };
static bool with_plugin[CAP + 1];
#include "expression.inc"
#include "storage.inc"
static const char *companion(const char *s);
static void select_files(U id);
static void select_outfit(U id);
#include "archive.inc"
#include "scan.inc"
#include "catalog.inc"
static bool active, menu_registered, config_error;
static const char *failure = "等待 Forge 初始化";
static const char *menu_status = "未收到 Purple-lib 注册回调，可直接在此设置。";
#include "hunter.inc"
#include "menu.inc"
#include "overlay.inc"
#include "modules.inc"
void forge_onLoad(ForgeInfo *p) {
    // Required Forge ABI, independent of the wardrobe release.
    p->major = 1;
    p->minor = 6;
    p->patch = 3;
    cp(p->name, "Hunter Wardrobe", 16);
}
#include "forge_menu.inc"
// Forge hook_create can chain the SDK's existing part-prepare callback.
// Verify the untouched GU 1.4.0 body independently of the entry stub.
static bool equipment_build(void) {
    if (!base || AT(GU(0x27b34c)) != 0xe92d41f0 || AT(GU(0x27b354)) != 0xe1a06000 ||
        AT(GU(0x288d18)) != 0xe1a0a002 || AT(GU(0x288d1c)) != 0xe1a05000 ||
        AT(GU(0x288d20)) != 0xe301037c || AT(GU(0x289328)) != 0xebfad8a9)
        return false;
    U head = AT(GU(0x288d10)), next = AT(GU(0x288d14));
    if (head == 0xe92d4ff0)
        return next == 0xe24dd004;
    // A32 ldr pc, [pc, #-4] followed by an aligned callback in either
    // Recomp Forge region. Do not follow arbitrary redirects or rewrite GU.
    if (head != 0xe51ff004 || (next & 3) ||
        !((next >= 0x03200000 && next < 0x03e00000) ||
          (next >= 0xf0100000 && next < 0xf8100000)))
        return false;
    LOG("existing Forge prepare hook target=%x, chaining", next);
    return true;
}
void forge_onInit(void) {
    base = forge_mem_getMainTextAddr();
    if (!equipment_build()) {
        failure = "游戏入口不匹配。请检查 GU 1.4.0 数据和其他装备插件。";
        LOG("unsupported game build base=%x ticket=%x prepare=%x", base,
            base ? AT(base + 0x27b34c) : 0, base ? AT(base + 0x288d10) : 0);
        return;
    }
    scan();
    load();

    if (count && !install_routes()) {
        failure = "装备接口不可用。请停用冲突的换装插件后重启。";
        LOG("routing unavailable path=%u lookup=%u prepare=%u ticket=%u step=%u",
            !!path_builder, !!lookup, !!prepare, !!ticket, !!step);
        return;
    }
    if (count)
        bind_files(true);
    install_visibility();
    if (AT(GU(0x5e7000)) == 0xe5d01085 && AT(GU(0x5e7004)) == 0xe351000a &&
        AT(GU(0x5e5910)) == 0xe3061bfc && AT(GU(0x5e5928)) == 0xe3100901)
        LINK(0x5e7000, reset_window_update, options_update);
    LOG("reset menu return=%u", !!options_update);
    active = true;
    LOG("2.2.1 active, looks=%u", count);
}
void purplelib_on_register(const Api *a) {
    if (api)
        return;
    if (!a || a->version < 5 || !a->add_options || !a->options_shown || !a->hold_input) {
        menu_status = "菜单库接口不兼容，请仅保留随包的 Purple-lib r40。";
        LOG("unsupported menu API %u", a ? a->version : 0);
        return;
    }
    api = a;
    setup();
}
void forge_onUpdate(float dt) {
    if (!active)
        return;
    static U ticks;
    if (ticks < 2 && ++ticks == 2 && !menu_registered)
        LOG("native menu unavailable: %s Use Forge > Plugin UI > Hunter Wardrobe", menu_status);
    if (!choices_loaded && (frame < 3 || !(frame % 60))) {
        config(false);
        if (choices_loaded)revision++;
    }
    update_reset_page();
    // Coalesce continuous slider updates. The native menu also flushes on close.
    if ((pending_save && !--pending_save) || (choices_loaded && config_error && !(frame % 180)))
        config(true);
    module_frame(dt);
    expression_update(dt);
    tick_fx(dt);
    controls();
}
