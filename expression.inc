#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint16_t major, minor, patch;
    char name[64];
} ForgeInfo;
typedef void (*Vertex)(uintptr_t, unsigned, uint64_t, unsigned);
typedef void (*Vertices)(uintptr_t, unsigned, unsigned, const uint64_t *);
extern uintptr_t forge_mem_getMainTextAddr(void);
extern bool forge_input_getKeyPressed(char *, uint32_t);
extern void forge_log_trace(const char *, ...);
extern bool igCollapsingHeader_TreeNodeFlags(const char *, int);
extern bool igCheckbox(const char *, bool *);
extern bool igSliderInt(const char *, int *, int, int, const char *, int);
extern void igTextUnformatted(const char *, const char *);

struct Section {
    unsigned offset;
    uint8_t start[32], inner[32];
};
struct Delta {
    unsigned offset;
    int16_t from, to, voice;
};
extern unsigned igImFileOpen(const char *, const char *);
extern uint64_t igImFileRead(void *, uint64_t, uint64_t, unsigned);
extern uint64_t igImFileWrite(const void *, uint64_t, uint64_t, unsigned);
extern uint64_t igImFileGetSize(unsigned);
extern bool igImFileClose(unsigned);
#define AUTO_BLINK_DEFAULT 1
#define HAS_VOICE_MOUTH 1
struct Model {
    unsigned bytes, ns, nd;
    struct Section *s;
    struct Delta *d;
    bool matched;
};
static struct Model models[200];
static unsigned nmodels, frame;
#define BLOB_BYTES (4u * 1024 * 1024 + 8)
#define POOL_BYTES (40u * 1024 * 1024)
#include "library.inc"

#define STEPS 4
#define MOUTH_STEPS 2
#define VARIANTS ((STEPS + 1) * (HAS_VOICE_MOUTH ? MOUTH_STEPS + 1 : 1) - 1)
#define TICKS_PER_MS 19200u
#define BLINK_CLOSE_MS 80u
#define BLINK_HOLD_MS 35u
#define BLINK_OPEN_MS 135u
static Vertex game_vertex;
static Vertices game_vertices;
static int strength;
static bool ready;
static bool attempted;
static bool seen;

#if AUTO_BLINK_DEFAULT || HAS_VOICE_MOUTH
static uint64_t system_tick(void) {
    // Recomp 0.20.5 implements the guest system clock at 19.2 MHz.
    register uint32_t low __asm__("r0");
    register uint32_t high __asm__("r1");
    __asm__ volatile("svc #0x1e" : "=r"(low), "=r"(high)::"memory");
    return ((uint64_t)high << 32) | low;
}
#endif

#if AUTO_BLINK_DEFAULT
static bool auto_blink = true;
static uint32_t blink_random = 0x10ce139bu;
static uint64_t next_blink;
static uint64_t blink_start;

static void schedule_blink(uint64_t now) {
    blink_random ^= blink_random << 13;
    blink_random ^= blink_random >> 17;
    blink_random ^= blink_random << 5;
    next_blink = now + (5000u + blink_random % 3001u) * TICKS_PER_MS;
}
#endif

static void set_strength(int value) { __atomic_store_n(&strength, value, __ATOMIC_RELAXED); }

#if AUTO_BLINK_DEFAULT
static void update_blink(void) {
    if (!__atomic_load_n(&seen, __ATOMIC_RELAXED))
        return;
    const uint64_t now = system_tick();
    if (!next_blink)
        schedule_blink(now);
    if (!blink_start) {
        if (now < next_blink)
            return;
        blink_start = now;
    }

    const unsigned hold_end = BLINK_CLOSE_MS + BLINK_HOLD_MS;
    const unsigned duration = hold_end + BLINK_OPEN_MS;
    const uint64_t age = now - blink_start;
    if (age >= duration * TICKS_PER_MS) {
        set_strength(0);
        schedule_blink(blink_start);
        blink_start = 0;
        if (next_blink <= now)
            schedule_blink(now);
        return;
    }
    const float ms = (float)(uint32_t)age / TICKS_PER_MS;
    float amount = ms < BLINK_CLOSE_MS ? ms / BLINK_CLOSE_MS
                   : ms < hold_end     ? 1.f
                                       : (duration - ms) / BLINK_OPEN_MS;
    const float eased = amount * amount * (3.f - 2.f * amount);
    set_strength((int)(eased * STEPS + .5f));
}

static void set_auto_blink(bool enabled) {
    auto_blink = enabled;
    next_blink = blink_start = 0;
    set_strength(0);
    forge_log_trace("[Expression] Auto blink is %s", enabled ? "on" : "off");
}
#endif

#if HAS_VOICE_MOUTH
typedef struct {
    uint32_t words[6];
} ForgeHook;
typedef void (*PlaySource)(const uint32_t *);
extern ForgeHook forge_hook_create(void *, void *, PlaySource *);

enum {
    PLAY_SOURCE = 0xc02910,
    GAME_CONTROL = 0x188ca48,
    PLAYER_MANAGER = 0x1885b58,
    QUEST_SELECTOR = 0x188ae38,
    HUNTER_SLOT = 0x30,
    AREA_TYPE = 0x4c,
    PLAYER_SLOTS = 0x1c,
    ACT_GROUP = 0x2506,
    QUEST_HUNTERS = 0xd750,
    SOURCE_PATH = 0x08,
    SOURCE_SECONDS = 0x78,
};
static PlaySource game_play_source;
static uintptr_t voice_base;
static bool voice_enabled = true;
static bool watch_voice;
static unsigned pending_ms;
static unsigned mouth_strength;
static unsigned last_mouth;
static unsigned voice_ms;
static uint64_t voice_start;

static uintptr_t ptr(uintptr_t address) { return *(const uintptr_t *)address; }

static void play_source(const uint32_t *job) {
    unsigned milliseconds = 0;
    if (__atomic_load_n(&watch_voice, __ATOMIC_RELAXED) && job[1] && job[2]) {
        const uint8_t *source = (const uint8_t *)(uintptr_t)job[2];
        const char prefix[] = "sound\\se\\pl\\vo\\";
        const char *path = (const char *)(source + SOURCE_PATH);
        unsigned n = 0;
        while (n < sizeof(prefix) - 1 && path[n] == prefix[n])
            ++n;
        if (n == sizeof(prefix) - 1) {
            const float seconds = *(const float *)(source + SOURCE_SECONDS);
            if (seconds >= .05f && seconds <= 4.f) {
                milliseconds = (unsigned)(seconds * 1000.f + .5f);
                forge_log_trace("[Expression] Attack vocal %s (%u ms)", path, milliseconds);
            }
        }
    }
    game_play_source(job);
    if (milliseconds)
        __atomic_store_n(&pending_ms, milliseconds, __ATOMIC_RELEASE);
}

static uintptr_t solo_quest_hunter(void) {
    const uintptr_t control = ptr(voice_base + GAME_CONTROL);
    const uintptr_t manager = ptr(voice_base + PLAYER_MANAGER);
    const uintptr_t selector = ptr(voice_base + QUEST_SELECTOR);
    if (!control || !manager || *(const uint8_t *)(control + AREA_TYPE) != 0xff)
        return 0;
    const unsigned slot = *(const uint32_t *)(control + HUNTER_SLOT);
    if (slot >= 4 || (selector && *(const uint32_t *)(selector + QUEST_HUNTERS) > 1))
        return 0;
    const uintptr_t *hunters = (const uintptr_t *)(manager + PLAYER_SLOTS);
    for (unsigned i = 0; i < 4; ++i)
        if (i != slot && hunters[i])
            return 0;
    return hunters[slot];
}

static void update_voice(void) {
    const uintptr_t player = voice_enabled ? solo_quest_hunter() : 0;
    const bool in_weapon_action = player && (*(const uint16_t *)(player + ACT_GROUP) & 0x7fffu) == 0x10u;
    __atomic_store_n(&watch_voice, in_weapon_action, __ATOMIC_RELAXED);
    const unsigned onset = __atomic_exchange_n(&pending_ms, 0, __ATOMIC_ACQUIRE);
    if (!player)
        voice_ms = 0;
    unsigned amount = 0;
    if (player && (onset || voice_ms)) {
        const uint64_t now = system_tick();
        if (onset) {
            voice_ms = onset;
            voice_start = now;
        }
        const uint64_t duration = voice_ms * TICKS_PER_MS;
        const uint64_t age = now - voice_start;
        if (age >= duration)
            voice_ms = 0;
        else {
            const uint64_t ramp = voice_ms < 240 ? duration / 4u : 55u * TICKS_PER_MS;
            amount = age >= ramp && duration - age >= ramp ? MOUTH_STEPS : 1;
        }
    }
    __atomic_store_n(&mouth_strength, amount, __ATOMIC_RELAXED);
}

static void install_voice(uintptr_t main) {
    const uint32_t *entry = (const uint32_t *)(main + PLAY_SOURCE);
    if (entry[0] != 0xe92d4ff0u || entry[1] != 0xe24ddf4fu)
        return;
    voice_base = main;
    forge_hook_create((void *)entry, (void *)play_source, &game_play_source);
    if (game_play_source)
        forge_log_trace("[Expression] Attack vocal hook ready");
}
#endif

static bool matches(const uint8_t *a, const uint8_t *b) {
    for (unsigned i = 0; i < 32; ++i)
        if (a[i] != b[i])
            return false;
    return true;
}

// Immutable while a draw can still reference it. Keep an eight-frame grace period.

struct Cache {
    unsigned key, length, last;
    uint8_t *raw;
};
static struct Cache cache[128];
static unsigned pose_bytes, pose_peak;
static uint8_t *vertices_for(const struct Cache *slot) {
    return (uint8_t *)(((uintptr_t)slot->raw + 15) & ~(uintptr_t)15);
}
// Called on misses only. Reuse same-size snapshots after their eight-frame
// grace period. Retire other expired sizes when switching models.
static struct Cache *pose_slot(unsigned size, unsigned now) {
    struct Cache *reuse = 0, *empty = 0;
    for (unsigned i = 0; i < 128; ++i) {
        struct Cache *c = &cache[i];
        if (c->raw) {
            if (now - c->last < 8)
                continue;
            if (c->length == size) {
                if (!reuse || now - c->last > now - reuse->last)
                    reuse = c;
                continue;
            }
            free(c->raw);
            pose_bytes -= c->length;
            *c = (struct Cache){0};
        }
        if (!empty)
            empty = c;
    }
    if (reuse)
        return reuse;
    if (!empty || size > POOL_BYTES - pose_bytes)
        return 0;
    empty->raw = malloc(size + 15);
    if (!empty->raw) {
        LOG("pose allocation failed bytes=%u", size);
        return 0;
    }
    pose_bytes += size;
    if (pose_bytes > pose_peak) {
        pose_peak = pose_bytes;
        LOG("pose cache peak=%u", pose_peak);
    }
    return empty;
}
static uint64_t redirect(uint64_t address, uint64_t size) {
    if (!address || address > UINT32_MAX || size < 288 || size > 8388608 || address + size > UINT32_MAX)
        return address;
    unsigned eye = __atomic_load_n(&strength, __ATOMIC_RELAXED),
             mouth = __atomic_load_n(&mouth_strength, __ATOMIC_RELAXED);
    if (eye > 4 || mouth > 2)
        return address;
    const uint8_t *source = (void *)(uintptr_t)address;
    for (unsigned mi = 0; mi < nmodels; mi++) {
        struct Model *m = &models[mi];
        if (size > m->bytes || (m->matched && !eye && !mouth))
            continue;
        for (unsigned j = 0; j < m->ns; j++) {
            struct Section *s = &m->s[j];
            if (s->offset > m->bytes - size || !matches(source, s->start) ||
                !matches(source + 256, s->inner))
                continue;
            if (!m->matched) {
                forge_log_trace("[Wardrobe] expression matched model=%u bytes=%u", mi, (unsigned)size);
                m->matched = true;
                __atomic_store_n(&seen, true, __ATOMIC_RELAXED);
            }
            if (mouth != last_mouth) {
                last_mouth = mouth;
                forge_log_trace("[Wardrobe] mouth %u model %u", mouth, mi);
            }
            if (!eye && !mouth)
                return address;
            unsigned key = (mi << 16) | (j << 8) | (eye + mouth * 5);
            unsigned now = __atomic_load_n(&frame, __ATOMIC_RELAXED);
            for (unsigned k = 0; k < 128; k++) {
                struct Cache *c = &cache[k];
                if (c->key == key && c->length == size) {
                    c->last = now;
                    return (uintptr_t)vertices_for(c);
                }
            }
            unsigned hits = 0;
            for (unsigned i = 0; i < m->nd; i++) {
                struct Delta *d = &m->d[i];
                unsigned q = d->offset - s->offset;
                if (q >= size - 1)
                    continue;
                if ((int16_t)(source[q] | source[q + 1] << 8) != d->from)
                    return address;
                hits++;
            }
            if (!hits)
                return address;
            struct Cache *slot = pose_slot((unsigned)size, now);
            if (!slot)
                return address;
            uint8_t *out = vertices_for(slot);
            unsigned i = 0;
            if (!(address & 3))
                for (; i + 4 <= size; i += 4)
                    *(uint32_t *)(out + i) = *(const uint32_t *)(source + i);
            for (; i < size; i++)
                out[i] = source[i];
            for (i = 0; i < m->nd; i++) {
                struct Delta *d = &m->d[i];
                unsigned q = d->offset - s->offset;
                if (q >= size - 1)
                    continue;
                int v =
                    d->from + (d->to - d->from) * (int)eye / 4 + (d->voice - d->from) * (int)mouth / 2;
                if (v > 32767)
                    v = 32767;
                if (v < -32768)
                    v = -32768;
                out[q] = v;
                out[q + 1] = (uint16_t)v >> 8;
            }
            *slot = (struct Cache){key, (unsigned)size, now, slot->raw};
            return (uintptr_t)out;
        }
    }
    return address;
}

static void vertex(uintptr_t cmd, unsigned index, uint64_t address, unsigned size) {
    game_vertex(cmd, index, index == 0 ? redirect(address, size) : address, size);
}

static void vertices(uintptr_t cmd, unsigned first, unsigned count, const uint64_t *ranges) {
    if (first || !count || count > 16 || !ranges) {
        game_vertices(cmd, first, count, ranges);
        return;
    }
    uint64_t replace = redirect(ranges[0], ranges[1]);
    if (replace == ranges[0]) {
        game_vertices(cmd, first, count, ranges);
        return;
    }
    uint64_t copy[32];
    for (unsigned i = 0; i < count * 2; ++i)
        copy[i] = ranges[i];
    copy[0] = replace;
    game_vertices(cmd, first, count, copy);
}

static void install(void) {
    uintptr_t main = forge_mem_getMainTextAddr();
    if (!main)
        return;
    const uint32_t *town = (const uint32_t *)(main + 0x2831e0);
    const uint32_t *quest = (const uint32_t *)(main + 0x2b6e94);
    if (town[0] != 0xe92d4800 || town[1] != 0xe3a0cc25 || quest[0] != 0xe92d4010 ||
        quest[1] != 0xe24dd010) {
        forge_log_trace("[Expression] Unsupported game build");
        return;
    }
    // The first update follows plugin initialization. Chain the current bindings,
    // including those of Character Render Fix when it registered first.
    uintptr_t *bind = (uintptr_t *)(main + 0x191fc7c);
    if (bind[0] < 0x03000000 || bind[1] < 0x03000000 || (bind[0] & 3) || (bind[1] & 3)) {
        forge_log_trace("[Expression] Incompatible NVN vertex entry points");
        return;
    }
    game_vertex = (Vertex)bind[0];
    game_vertices = (Vertices)bind[1];
    bind[0] = (uintptr_t)vertex;
    bind[1] = (uintptr_t)vertices;
    ready = true;
    forge_log_trace("[Expression] Vertex hooks ready");
#if HAS_VOICE_MOUTH
    install_voice(main);
#endif
}
static void config(bool write);
static void expression_update(float elapsed) {
    (void)elapsed;
    __atomic_add_fetch(&frame, 1, __ATOMIC_RELAXED);
    if (!attempted) {
        attempted = true;
        load_models();
        if (nmodels)
            install();
    }
    if (!ready)
        return;
    char key[32];
    if (forge_input_getKeyPressed(key, sizeof(key)) && key[0] == 'E' && key[1] == 'n' && key[2] == 'd' &&
        !key[3]) {
#if AUTO_BLINK_DEFAULT
        if (auto_blink)
            set_auto_blink(false);
#endif
        int selected = __atomic_load_n(&strength, __ATOMIC_RELAXED);
        selected = selected == 0 ? 2 : (selected < STEPS ? STEPS : 0);
        set_strength(selected);
        config(true);
        forge_log_trace("[Expression] Strength %u / 4", (unsigned)selected);
    }
#if AUTO_BLINK_DEFAULT
    if (auto_blink)
        update_blink();
#endif
#if HAS_VOICE_MOUTH
    if (game_play_source)
        update_voice();
#endif
}
static void module_gui(void);
static void wardrobe_gui(void);
void forge_onImGuiRender(void) {
    wardrobe_gui();
    module_gui();
    if (!nmodels)
        return;
    if (!igCollapsingHeader_TreeNodeFlags("人物表情##ShapeKeyDemo", 0))
        return;
    if (!ready)
        igTextUnformatted("当前版本或渲染插件占用了顶点流入口", 0);
    else {
#if AUTO_BLINK_DEFAULT
        bool enabled = auto_blink;
        if (igCheckbox("自动眨眼", &enabled)) {
            set_auto_blink(enabled);
            config(true);
        }
        if (auto_blink) {
            igTextUnformatted("约每 5–8 秒眨一次 · End 切到手动", 0);
        } else
#endif
        {
            int selected = __atomic_load_n(&strength, __ATOMIC_RELAXED);
            if (igSliderInt("表情强度", &selected, 0, STEPS, "%d / 4", 0)) {
                set_strength(selected);
                config(true);
            }
            igTextUnformatted("End：普通 → 半强度 → 全强度 → 普通", 0);
        }
        if (!__atomic_load_n(&seen, __ATOMIC_RELAXED))
            igTextUnformatted("等待对应的人物外观载入", 0);
#if HAS_VOICE_MOUTH
        if (game_play_source) {
            if (igCheckbox("攻击发声时动嘴", &voice_enabled))
                config(true);
        } else
            igTextUnformatted("当前版本无法读取猎人发声事件", 0);
#endif
    }
}
