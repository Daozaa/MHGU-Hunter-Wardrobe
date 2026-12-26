#include <stdint.h>
#include <stdbool.h>
#ifndef _WIN32
#include <time.h>
#endif

struct Section {
    unsigned offset;
    uint8_t start[32], inner[32];
};
struct Delta {
    unsigned offset;
    int16_t from, to, voice;
};
#define AUTO_BLINK_DEFAULT 1
#define HAS_VOICE_MOUTH 1
enum { PRIMARY_SHAPE = 1, VOICE_SHAPE = 2 };
struct Model {
    unsigned bytes, ns, nd;
    struct Section *s;
    struct Delta *d;
    uint64_t bound, all;
    uint8_t channels[64];
    bool blink, voice;
};
static struct Model models[CAP], *expression_for[CAP+1];
static bool expression_present[CAP+1];
static U player_look(void);
static struct Model *current_expression(void) { return expression_for[owner[player_look()]]; }
static unsigned nmodels, frame;
#define BLOB_BYTES (4u * 1024 * 1024 + 8)
#define POOL_BYTES (16u * 1024 * 1024)
#include "library.inc"

#define STEPS 4
#define MOUTH_STEPS 2
#define VARIANTS ((STEPS + 1) * (HAS_VOICE_MOUTH ? MOUTH_STEPS + 1 : 1) - 1)
#define TICKS_PER_MS 19200u
#define BLINK_CLOSE_MS 80u
#define BLINK_HOLD_MS 35u
#define BLINK_OPEN_MS 135u
static int strength;
static bool ready;
static bool attempted;
static bool seen;

#if AUTO_BLINK_DEFAULT || HAS_VOICE_MOUTH
static uint64_t system_tick(void) {
#ifdef _WIN32
    return GetTickCount64()*TICKS_PER_MS;
#else
    struct timespec now={0};
    if(clock_gettime(CLOCK_MONOTONIC,&now)!=0)return 0;
    return ((uint64_t)now.tv_sec*1000+(uint64_t)now.tv_nsec/1000000)*TICKS_PER_MS;
#endif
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
    LOG("[Expression] Auto blink is %s", enabled ? "on" : "off");
}
#endif

#if HAS_VOICE_MOUTH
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
static void (*game_play_source)(U);
static U voice_base;
static bool voice_enabled = true;
static bool watch_voice;
static unsigned pending_ms;
static unsigned mouth_strength;
static unsigned voice_ms;
static uint64_t voice_start;

static U ptr(U address) { return AT(address); }

static void play_source(U arg) {
    const U *job=G2H(arg);
    unsigned milliseconds = 0;
    if (__atomic_load_n(&watch_voice, __ATOMIC_RELAXED) && job[1] && job[2]) {
        const uint8_t *source = G2H(job[2]);
        const char prefix[] = "sound\\se\\pl\\vo\\";
        const char *path = (const char *)(source + SOURCE_PATH);
        unsigned n = 0;
        while (n < sizeof(prefix) - 1 && path[n] == prefix[n])
            ++n;
        if (n == sizeof(prefix) - 1) {
            const float seconds = *(const float *)(source + SOURCE_SECONDS);
            if (seconds >= .05f && seconds <= 4.f) {
                milliseconds = (unsigned)(seconds * 1000.f + .5f);
                LOG("[Expression] Attack vocal %s (%u ms)", path, milliseconds);
            }
        }
    }
    game_play_source(arg);
    if (milliseconds)
        __atomic_store_n(&pending_ms, milliseconds, __ATOMIC_RELEASE);
}

static U solo_quest_hunter(void) {
    const U control = ptr(voice_base + GAME_CONTROL);
    const U manager = ptr(voice_base + PLAYER_MANAGER);
    const U selector = ptr(voice_base + QUEST_SELECTOR);
    if (!control || !manager || BYTE(control + AREA_TYPE) != 0xff)
        return 0;
    const unsigned slot = AT(control + HUNTER_SLOT);
    if (slot >= 4 || (selector && AT(selector + QUEST_HUNTERS) > 1))
        return 0;
    const U *hunters = G2H(manager + PLAYER_SLOTS);
    for (unsigned i = 0; i < 4; ++i)
        if (i != slot && hunters[i])
            return 0;
    return hunters[slot];
}

static void update_voice(void) {
    struct Model *m = current_expression();
    const U player = voice_enabled && m && m->voice ? solo_quest_hunter() : 0;
    const bool in_weapon_action = player && (LD16(player + ACT_GROUP) & 0x7fffu) == 0x10u;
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
    if (__atomic_exchange_n(&mouth_strength, amount, __ATOMIC_RELAXED) != amount)
        LOG("[Expression] Mouth strength %u / 2", amount);
}

static void install_voice(U main) {
    const uint32_t *entry = G2H(main + PLAY_SOURCE);
    if (entry[0] != 0xe92d4ff0u || entry[1] != 0xe24ddf4fu)
        return;
    voice_base = main;
    LINK(PLAY_SOURCE,play_source,game_play_source);
    if (game_play_source)
        LOG("[Expression] Attack vocal hook ready");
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
static void retire_pose(struct Cache *c){
    if(!rm.guest_free(api,H2G(c->raw))){
        pose_bytes-=c->length;
        *c=(struct Cache){0};
    }
}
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
            retire_pose(c);
            if(c->raw)continue;
        }
        if (!empty)
            empty = c;
    }
    if (reuse)
        return reuse;
    if (!empty || size > POOL_BYTES - pose_bytes) {
        static unsigned misses;
        if ((misses++ & 255u) == 0)
            LOG("pose cache busy bytes=%u request=%u misses=%u",pose_bytes,size,misses);
        return 0;
    }
    U addr=rm.guest_alloc(api,size+15);
    empty->raw=addr?G2H(addr):NULL;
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
    // Keep reclamation on the same thread as vertex submission. Retire cold
    // snapshots even if the next outfit never requests an expression.
    static unsigned swept;
    unsigned tick=__atomic_load_n(&frame,__ATOMIC_RELAXED);
    if(pose_bytes && tick-swept>=32){
        swept=tick;
        for(unsigned i=0;i<128;i++)
            if(cache[i].raw && tick-cache[i].last>=120)retire_pose(&cache[i]);
    }
    if (!address || address > UINT32_MAX || size < 288 || size > 8388608 || address + size > UINT32_MAX)
        return address;
    unsigned primary = __atomic_load_n(&strength, __ATOMIC_RELAXED),
             vocal = __atomic_load_n(&mouth_strength, __ATOMIC_RELAXED);
    if (primary > STEPS || vocal > MOUTH_STEPS)
        return address;
    const uint8_t *source = G2H(address);
    // Only equipped looks may supply a shape. Never take an expression from
    // an inactive copy of an outfit with the same underlying face mesh.
    for (unsigned pass=0; pass<5; pass++) {
        U look = !pass ? player_look() : pass<4 ? choices[pass] :
                 __atomic_load_n(&attendants[0],__ATOMIC_ACQUIRE);
        struct Model *m = expression_for[owner[look]];
        if (!m) continue;
        unsigned mi = (unsigned)(m-models);
        unsigned eye = auto_blink && !m->blink ? 0 : primary;
        unsigned mouth = !pass && m->voice ? vocal : 0;
        if (size > m->bytes || (m->bound==m->all && !eye && !mouth))
            continue;
        for (unsigned j = 0; j < m->ns; j++) {
            struct Section *s = &m->s[j];
            if (s->offset > m->bytes - size || !matches(source, s->start) ||
                !matches(source + 256, s->inner))
                continue;
            if (!m->bound) {
                LOG("[Wardrobe] expression matched model=%u bytes=%u", mi, (unsigned)size);
                __atomic_store_n(&seen, true, __ATOMIC_RELAXED);
            }
            m->bound |= UINT64_C(1)<<j;
            // Later meshes are often rebound from the same tail. Count their
            // deltas here only until we observe a separate binding for them.
            unsigned mask = m->channels[j];
            for (unsigned k=j+1; k<m->ns && !(m->bound & (UINT64_C(1)<<k)); ++k)
                mask |= m->channels[k];
            if (!(mask & PRIMARY_SHAPE)) eye=0;
            if (!(mask & VOICE_SHAPE)) mouth=0;
            if (!eye && !mouth)
                return address;
            unsigned key = (mi << 16) | (j << 8) | (eye + mouth * 5);
            unsigned now = __atomic_load_n(&frame, __ATOMIC_RELAXED);
            for (unsigned k = 0; k < 128; k++) {
                struct Cache *c = &cache[k];
                if (c->key == key && c->length == size) {
                    c->last = now;
                    return H2G(vertices_for(c));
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
                hits += (eye && d->from!=d->to) || (mouth && d->from!=d->voice);
            }
            if (!hits)
                return address;
            struct Cache *slot = pose_slot((unsigned)size, now);
            if (!slot)
                return address;
            uint8_t *out = vertices_for(slot);
            memcpy(out,source,(size_t)size);
            for (unsigned i = 0; i < m->nd; i++) {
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
#ifdef HW_FACE_QA
            LOG("QA pose frame=%u model=%u section=%u eye=%u mouth=%u",now,mi,j,eye,mouth);
#endif
            return H2G(out);
        }
    }
    return address;
}

#include "vertices.inc"
static void config(bool write);
static void expression_update(float elapsed) {
    (void)elapsed;
    __atomic_add_fetch(&frame, 1, __ATOMIC_RELAXED);
    if (!attempted && frame>=4 && AT(GU(0x2126AFC)) && AT(GU(0x191fc7c)) && AT(GU(0x191fc80))) {
        attempted = true;
        load_models();
        if (nmodels)
            install();
    }
    if (!ready)
        return;
    char key[32];
    if (!game_menu_open && current_expression() && rm.input_key_pressed(api,key, sizeof(key)) && key[0] == 'E' && key[1] == 'n' && key[2] == 'd' &&
        !key[3]) {
#if AUTO_BLINK_DEFAULT
        if (auto_blink)
            set_auto_blink(false);
#endif
        int selected = __atomic_load_n(&strength, __ATOMIC_RELAXED);
        selected = selected == 0 ? 2 : (selected < STEPS ? STEPS : 0);
        set_strength(selected);
        config(true);
        LOG("[Expression] Strength %u / 4", (unsigned)selected);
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
