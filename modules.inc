// Optional guest Forge modules. Link only the supported game ABI in a reserved
// region of the wardrobe guest NRO. Never load a host DLL or run a build script.
extern Byte hw_modules[] __attribute__((visibility("hidden")));
#define GUEST_SPACE (2 * 1024 * 1024)
#define GUEST_LIMIT 64
#define ROUTES 32
typedef struct {
    U id, start, text;
    ForgeInfo info;
    void (*load)(ForgeInfo *);
    void (*init)(void);
    void (*update)(float);
    void (*gui)(void);
} Guest;
static Guest guests[GUEST_LIMIT];
static U used_guest, n_guest, current_pack;
extern void forge_log(int, const char *, ...);
extern U forge_mem_getMainRodataAddr(void), forge_mem_getMainDataAddr(void),
    forge_mem_getMainBssAddr(void), forge_mem_getMainHeapAddr(void);
extern bool forge_input_isReleased(U);
extern U forge_fs_openFile(const char *, U, U *), forge_fs_readFile(U, uint64_t, void *, U),
    forge_fs_getFileSize(U, uint64_t *), forge_fs_closeFile(U), forge_fs_fileExists(const char *);
static const char *asset_path(const char *s) {
    const char *a = companion(s);
    return a ? a : s;
}
static U guest_open(const char *s, U mode, U *h) { return forge_fs_openFile(asset_path(s), mode, h); }
static U guest_exists(const char *s) { return forge_fs_fileExists(asset_path(s)); }
static U guest_img_open(const char *s, const char *mode) { return igImFileOpen(asset_path(s), mode); }

// Each ordinary Forge hook receives a permanent, ABI-neutral forwarding entry.
// Deactivated entries go to their own original. Never free a callback while a
// renderer may still hold it. Forge supports chaining multiple hooks per target.
U hw_targets[ROUTES] __attribute__((visibility("hidden"), used));
extern const U hw_entries[] __attribute__((visibility("hidden")));
__asm__(".pushsection .text.hw_routes,\"ax\",%progbits\n"
        ".arm\n.balign 4\n.hidden hw_entries\n.global hw_entries\nhw_entries:\n"
        ".set hw_offset,0\n.rept 32\n"
        "ldr ip,[pc,#4]\nadd ip,pc,ip\nldr pc,[ip]\n.word hw_targets + hw_offset - .\n"
        ".set hw_offset,hw_offset+4\n.endr\n.popsection\n");
static struct {
    U id, handler, original;
} routes[ROUTES];
static U nroutes;
static void route_modules(U id) {
    current_pack = id;
    for (U i = 0; i < nroutes; i++)
        __atomic_store_n(hw_targets + i, routes[i].id == id ? routes[i].handler : routes[i].original,
                         __ATOMIC_RELEASE);
}
static ForgeHook guest_hook(void *target, void *handler, PlaySource *orig) {
    ForgeHook none = {{0}};
    if (orig)
        *orig = 0;
    U address = (U)handler, i = nroutes;
    if (i >= ROUTES || !current_pack || !target || !handler)
        return none;
    U id = 0;
    for (U g = 0; g < n_guest; g++)
        if (guests[g].id == current_pack && address - guests[g].start < guests[g].text)
            id = current_pack;
    if (!id)
        return none;
    PlaySource previous = 0;
    hw_targets[i] = address;
    ForgeHook h = forge_hook_create(target, (void *)(hw_entries + 4 * i), &previous);
    if (!previous)
        return none;
    routes[i].id = id;
    routes[i].handler = address;
    routes[i].original = (U)previous;
    nroutes++;
    if (orig)
        *orig = previous;
    h.words[1] = address;
    LOG("module hook pack=%u route=%u", id, i);
    return h;
}
static U guest_symbol(const char *s) {
    if (equal(s, "forge_hook_create"))
        return (U)guest_hook;
    if (equal(s, "forge_fs_openFile"))
        return (U)guest_open;
    if (equal(s, "forge_fs_fileExists"))
        return (U)guest_exists;
    if (equal(s, "igImFileOpen"))
        return (U)guest_img_open;
#define ABI(f)                                                                                          \
    if (equal(s, #f))                                                                                   \
    return (U)f
    ABI(forge_log);
    ABI(forge_log_trace);
    ABI(forge_mem_getMainTextAddr);
    ABI(forge_mem_getMainRodataAddr);
    ABI(forge_mem_getMainDataAddr);
    ABI(forge_mem_getMainBssAddr);
    ABI(forge_mem_getMainHeapAddr);
    ABI(forge_input_isDown);
    ABI(forge_input_isReleased);
    ABI(forge_input_isPressed);
    ABI(forge_input_getKeyPressed);
    ABI(forge_fs_readFile);
    ABI(forge_fs_getFileSize);
    ABI(forge_fs_closeFile);
    ABI(igImFileRead);
    ABI(igImFileWrite);
    ABI(igImFileClose);
    ABI(igImFileGetSize);
    ABI(igCheckbox);
    ABI(igSliderInt);
    ABI(igTextUnformatted);
    ABI(igCollapsingHeader_TreeNodeFlags);
#undef ABI
    LOG("unavailable guest import %.80s", s);
    return 0;
}
static bool span(U p, U n, U size) { return p <= size && n <= size - p; }
static bool has_end(const char *p, U n) {
    for (U i = 0; i < n && i < 256; i++)
        if (!p[i])
            return true;
    return false;
}
typedef struct {
    U name, value, size;
    Byte info, visibility;
    uint16_t section;
} Symbol;
static bool load_guest(Asset *a) {
    if (n_guest >= GUEST_LIMIT || used_guest >= GUEST_SPACE)
        return false;
    U f = igImFileOpen(a->file, "rb");
    if (!f)
        return false;
    uint64_t size = igImFileGetSize(f);
    U room = GUEST_SPACE - used_guest;
    Byte *b = hw_modules + used_guest;
    bool ok = size >= 128 && size <= room && igImFileRead(b, size, 1, f) == 1;
    igImFileClose(f);
    if (!ok || AT(b + 16) != 0x304f524e || AT(b + 32))
        return false;
    U text = AT(b + 36), ro = AT(b + 40), data = AT(b + 48), bss = AT(b + 56);
    if (text < 128 || text > ro || !span(ro, AT(b + 44), data) || !span(data, AT(b + 52), size) ||
        (ro | data) & 4095)
        return false;
    U end = data + AT(b + 52);
    if (!span(end, bss, room))
        return false;
    U mod = AT(b + 4);
    if ((mod & 3) || !span(mod, 8, end) || AT(b + mod) != 0x30444f4d)
        return false;
    U dyn = mod + AT(b + mod + 4), tags[32] = {0};
    if ((dyn & 3) || dyn < mod)
        return false;
    for (U j = 0;; j++, dyn += 8) {
        if (j >= 256 || !span(dyn, 8, end))
            return false;
        U key = AT(b + dyn);
        if (!key)
            break;
        if (key < 32)
            tags[key] = AT(b + dyn + 4);
    }
    if (!tags[4] || !tags[5] || !tags[6] || tags[11] != 16 || !span(tags[4], 8, end) ||
        !span(tags[5], tags[10], end) || tags[7] || tags[12] || tags[27] || (tags[2] && tags[20] != 17))
        return false;
    U ns = AT(b + tags[4] + 4);
    static U values[2048];
    if (!ns || ns > 2048 || !span(tags[6], ns * 16, end))
        return false;
    Guest *g = guests + n_guest;
    Byte *clear = (Byte *)g;
    for (U j = 0; j < sizeof(*g); j++)
        clear[j] = 0;
    g->start = (U)b;
    g->text = text;
    values[0] = 0;
    for (U j = 1; j < ns; j++) {
        Symbol *sym = (void *)(b + tags[6] + 16 * j);
        if (sym->name >= tags[10])
            return false;
        const char *s = (char *)b + tags[5] + sym->name;
        if (!has_end(s, tags[10] - sym->name))
            return false;
        if (!sym->section) {
            values[j] = guest_symbol(s);
            if (!values[j] && (sym->info >> 4) != 2)
                return false;
        } else {
            if (sym->value > end + bss)
                return false;
            values[j] = (U)b + sym->value;
            if (sym->value < text && sym->value >= 128 && !(sym->value & 3)) {
                if (equal(s, "forge_onLoad"))
                    g->load = (void *)values[j];
                if (equal(s, "forge_onInit"))
                    g->init = (void *)values[j];
                if (equal(s, "forge_onUpdate"))
                    g->update = (void *)values[j];
                if (equal(s, "forge_onImGuiRender"))
                    g->gui = (void *)values[j];
            }
        }
    }
    if (!g->load || (!g->init && !g->update))
        return false;
    for (U t = 0; t < 2; t++) {
        U pos = tags[t ? 23 : 17], n = tags[t ? 2 : 18];
        if ((n & 7) || (pos & 3))
            return false;
        if (!span(pos, n, end))
            return false;
        for (U off = pos; off < pos + n; off += 8) {
            U dst = AT(b + off), r = AT(b + off + 4), index = r >> 8, k = r & 255;
            if (k == 0)
                continue;
            if (index >= ns || dst < data || (dst & 3) || !span(dst, 4, end))
                return false;
            U val = values[index];
            if (k == 23) {
                if (AT(b + dst) > end + bss)
                    return false;
                val = (U)b + AT(b + dst);
            } else if (k == 2)
                val += AT(b + dst);
            else if (k != 21 && k != 22)
                return false;
            AT(b + dst) = val;
        }
    }
    for (U j = end; j < end + bss; j++)
        b[j] = 0;
    used_guest += (end + bss + 4095) & ~4095u;
    g->id = a->owner;
    n_guest++;
    g->load(&g->info);
    g->info.name[63] = 0;
    if (g->info.major > 2 || (g->info.major == 2 && g->info.minor)) {
        g->id = 0;
        route_modules(current_pack);
        return false;
    }
    if (g->init)
        g->init();
    LOG("activated pack=%u %s", g->id, g->info.name);
    return true;
}

static void module_gui(void) {
    for (U i = 0; i < n_guest; i++)
        if (current_pack && guests[i].id == current_pack && guests[i].gui)
            guests[i].gui();
}
static void tick_pack(U id, float dt) {
    if (id)
        for (U j = 0; j < n_guest; j++)
            if (guests[j].id == id && guests[j].update)
                guests[j].update(dt);
}
// Give update-driven plugins the same transitions as sheathing and removing
// a weapon before the old model goes away. Keep the real save/equipment data.
static U current_look, current_actor;
static void present(U actor, U look, float dt, bool retire) {
    U id = owner[look], model = looks[look].model;
    U part[2], saved[2];
    Byte drawn = BYTE(actor + 0x114c);
    if (retire)
        BYTE(actor + 0x114c) = 0;
    for (U j = 0; j < 2; j++) {
        part[j] = AT(actor + 0x23a0 + 4 * j);
        if (part[j]) {
            saved[j] = AT(part[j] + 0x1380);
            if (model != ~0u)
                AT(part[j] + 0x1380) = model;
        }
    }
    tick_pack(id, dt);
    if (retire) {
        for (U j = 0; j < 2; j++)
            if (part[j] && part[j] == AT(actor + 0x23a0 + 4 * j))
                AT(part[j] + 0x1380) = ~0u;
        tick_pack(id, dt);
        BYTE(actor + 0x114c) = drawn;
    }
    for (U j = 0; j < 2; j++)
        if (part[j] && part[j] == AT(actor + 0x23a0 + 4 * j))
            AT(part[j] + 0x1380) = saved[j];
}
static void module_frame(float dt) {
    U control = AT(base + 0x188ca48), manager = AT(base + 0x1885b58);
    U slot = control ? AT(control + 0x30) : 4;
    U actor = manager && slot < 4 ? AT(manager + 0x1c + 4 * slot) : 0;
    U k = actor && member(actor) == 0 ? weapon_kind(actor) : 15;
    U look = k < 15 ? weapons[k] : 0;
    if (!run_plugins || !with_plugin[look] || bindings[0].actor != actor ||
        bindings[0].file[7] != looks[look].part[0])
        look = 0;
    U id = owner[look];
    if (current_look != look || actor != current_actor) {
        U old = current_pack;
        if (old && actor && current_actor == actor && k < 15)
            present(actor, current_look, dt, true);
        route_modules(id);
        current_actor = actor;
        current_look = look;
        if (old)
            LOG("deactivated pack=%u", old);
        if (id && !indexed[id]) {
            indexed[id] = true;
            for (U j = 1; j <= assets_used; j++)
                if (assets[j].owner == id && assets[j].plugin)
                    if (!load_guest(assets + j))
                        LOG("skipped unsupported module %s", assets[j].file + assets[j].rel);
        }
    }
    if (id)
        present(actor, look, dt, false);
}
