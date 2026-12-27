// SPDX-License-Identifier: GPL-3.0-only
// Hunter Wardrobe for GU 1.4.0, MHGUXX-Relink x64.
#include "runtime.inc"
#include "wardrobe_api.h"
#include "rows.h"
typedef unsigned U;
typedef unsigned char Byte;
#define LOG trace
#define AT(a) (*(u32u*)G2H(a))
#define BYTE(a) (*(Byte*)G2H(a))
#define LOCAL(a) (*(u32u*)(a))
#define GU(o) (base + (o))
static U base;
static void cp(void *out, const void *in, U n) {
    if(n)memmove(out,in,n);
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
    char dir[56], name[832];
    char tag[64];
    const char *category;
    U id, weapon, part[5], model;
} Look;
static Look looks[CAP + 1];
static U owner[CAP + 1];
static U count, choices[4], weapons[15], keys = 1, run_plugins = 1, run_outfit_plugins = 1;
static U hide_sheathed, waist_keys = 1, preview_keys = 1;
static U cats[CAT_SLOTS], attendants[2];
// One pending menu preview. Keep it separate from all saved selections.
enum { MENU_HUNTER = 1, MENU_WEAPON = MENU_HUNTER + 4, MENU_CAT = MENU_WEAPON + 15,
       MENU_ATTENDANT = MENU_CAT + CAT_SLOTS };
static U menu_hover;
static U menu_look(U slot, U saved){
    U hover=__atomic_load_n(&menu_hover,__ATOMIC_ACQUIRE);
    return (hover>>16)==slot?(hover&0xffffu):saved;
}
static U weapon_look(U kind){return menu_look(MENU_WEAPON+kind,weapons[kind]);}
static U attendant_look(U slot){
    return menu_look(MENU_ATTENDANT+slot,__atomic_load_n(&attendants[slot],__ATOMIC_ACQUIRE));
}
static bool waist_hidden[CAP + 1];
enum { SWITCH_OFF, SWITCH_OUTFIT, SWITCH_WAIST, SWITCH_BLOCK };
enum { FOLLOW_LOOK, SHOW_WAIST, HIDE_WAIST };
static bool with_plugin[CAP + 1];
static bool game_menu_open, game_menu_ready, f1_menu_browsing;
static char game_menu_backend[48];
#include "bridge.inc"
#include "files.inc"
#include "expression.inc"
#include "storage.inc"
static const char *companion(const char *s);
static void select_files(U id);
static void select_outfit(U id);
#include "archive.inc"
#include "scan.inc"
#include "legacy.inc"
#include "catalog.inc"

static bool active,config_error;
static const char *failure="游戏数据不匹配";
#include "hunter.inc"
#include "room_live.inc"
#include "menu.inc"
#include "overlay.inc"
#include "plugin_frame.inc"
#include "stream.inc"
#include "panel_keys.inc"
#include "panel.inc"
#include "game_menu.inc"
#ifdef _WIN32
#include "f1_menu.inc"
#else
static void hw_f1_late_init(void){}
static void hw_f1_shutdown(void){}
#endif
#include "entry.inc"
