// SPDX-License-Identifier: GPL-3.0-only
// Hunter Wardrobe for GU 1.4.0, MHGUXX-Relink x64.
#include "runtime.inc"
#include "wardrobe_api.h"
#include "rows.h"
#include "resource_tag.h"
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
static bool truncated;
static U read_index(const char *s, const char **end) {
    U value = 0;
    for (; *s >= '0' && *s <= '9'; ++s) {
        U digit = *s - '0';
        if (value > (UINT32_MAX - digit) / 10) return 0;
        value = value * 10 + digit;
    }
    *end = s;
    return value;
}
static void *catalog_grow(void *data, size_t *capacity, size_t length, size_t item) {
    if (length <= *capacity) return data;
    if (length > SIZE_MAX / item) { truncated = true; return NULL; }
    size_t next = *capacity && *capacity <= SIZE_MAX / item / 2 ? *capacity * 2 : 16;
    if (next < length || next > SIZE_MAX / item) next = length;
    void *grown = realloc(data, next * item);
    if (!grown) { truncated = true; return NULL; }
    memset((char *)grown + *capacity * item, 0, (next - *capacity) * item);
    *capacity = next;
    return grown;
}
enum { PALICO = 16, CATEGORIES, WAIST = 2, CAT_SLOTS = 2 };
typedef struct {
    char dir[56], name[832];
    char tag[64];
    const char *category;
    U id, weapon, part[5], model;
} Look;
static Look *looks;
static size_t look_capacity;
static U *owner;
static U count, choices[4], weapons[15], keys = 1, run_plugins = 1, run_outfit_plugins = 1;
static U hide_sheathed, waist_keys = 1, preview_keys = 1;
static U cats[CAT_SLOTS], attendants[2];
// One pending menu preview. Keep it separate from all saved selections.
enum { MENU_HUNTER = 1, MENU_WEAPON = MENU_HUNTER + 4, MENU_CAT = MENU_WEAPON + 15,
       MENU_ATTENDANT = MENU_CAT + CAT_SLOTS };
static uint64_t menu_hover;
static U menu_look(U slot, U saved){
    uint64_t hover=__atomic_load_n(&menu_hover,__ATOMIC_ACQUIRE);
    return (hover>>32)==slot?(U)hover:saved;
}
// A temporary fitting must never modify the saved outfit/rules/visibility.
static U ft_editor;
static U weapon_look(U kind){
    return ft_editor & FT_WEAPON ? 0 : menu_look(MENU_WEAPON+kind,weapons[kind]);
}
static U visible_weapon_mode(void){
    return ft_editor & FT_WEAPON ? 0 : __atomic_load_n(&hide_sheathed,__ATOMIC_RELAXED);
}
static U cat_look(U seat){
    return ft_editor & (FT_CAT_1<<seat) ? 0 : menu_look(MENU_CAT+seat,cats[seat]);
}
static U attendant_look(U slot){
    return menu_look(MENU_ATTENDANT+slot,__atomic_load_n(&attendants[slot],__ATOMIC_ACQUIRE));
}
static bool *waist_hidden;
enum { SWITCH_OFF, SWITCH_OUTFIT, SWITCH_WAIST, SWITCH_BLOCK };
enum { FOLLOW_LOOK, SHOW_WAIST, HIDE_WAIST };
static bool *with_plugin;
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
