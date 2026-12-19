// SPDX-License-Identifier: GPL-3.0-only
// Hunter Wardrobe for MHGU 1.4.0. Forge AArch32 guest plugin.
#include "api.h"
typedef unsigned U;
typedef unsigned char Byte;
typedef PurpleLibOptions Opt;
typedef PurpleLibApi Api;
typedef PurpleLibOptionRow Row;
static const Api *api;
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
typedef struct {
    char dir[256], name[64];
    U id, weapon, part[5], model;
} Look;
static Look looks[CAP + 1];
static U count, choices[4], weapons[15], keys = 1, run_plugins = 1;
static bool with_plugin[CAP + 1];
#include "expression.inc"
static const char *companion(const char *s);
static void select_files(U id);
static void select_outfit(U id);
#include "archive.inc"
#include "scan.inc"
#include "catalog.inc"
#include "hunter.inc"
#include "menu.inc"
#include "overlay.inc"
#include "modules.inc"
void forge_onLoad(ForgeInfo *p) {
    p->major = 1;
    p->minor = 3;
    p->patch = 0;
    cp(p->name, "Hunter Wardrobe", 16);
}
static bool active;
void forge_onInit(void) {
    base = forge_mem_getMainTextAddr();
    if (!base || AT(base + 0x27b34c) != 0xe92d41f0 || AT(base + 0x288d10) != 0xe92d4ff0) {
        LOG("unsupported game build");
        return;
    }
    scan();
    load();
    if (count && !install_routes()) {
        LOG("routing unavailable");
        return;
    }
    if (count)
        bind_files(true);
    active = true;
}
void purplelib_on_register(const Api *a) {
    if (active && a && a->version >= 5) {
        api = a;
        setup();
    }
}
void forge_onUpdate(float dt) {
    if (!active)
        return;
    module_frame(dt);
    expression_update(dt);
    controls();
}
