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
    void (*free_gui)(void);
    void (*init_gui)(U, U, U);
} Guest;
static Guest guests[GUEST_LIMIT];
static U gui_context, gui_alloc, gui_free;
extern U forge_fs_getRomFsMountPoint(void), forge_graphics_isMenuVisible(void);
extern U forge_input_isKeyDown(U), forge_input_isKeyPressed(U), forge_input_isKeyReleased(U);
extern U forge_input_getStickL(void), forge_input_getStickR(void);
static U used_guest, n_guest, current_pack, current_suit;
// Keep a diagnosis even when a rejected module's buffer is reused immediately.
typedef struct {
    const char *file, *reason;
    char symbol[48];
    U loaded;
    bool hook_failed;
} PackStatus;
static PackStatus report[CAP + 1];
static bool running(U id) { return id && (id == current_pack || id == current_suit); }
extern void forge_log(int, const char *, ...);
extern U forge_mem_getMainRodataAddr(void), forge_mem_getMainDataAddr(void),
    forge_mem_getMainBssAddr(void), forge_mem_getMainHeapAddr(void);
extern bool forge_input_isReleased(U);
extern U forge_fs_openFile(const char *, U, U *), forge_fs_readFile(U, uint64_t, void *, U),
    forge_fs_getFileSize(U, uint64_t *), forge_fs_closeFile(U), forge_fs_fileExists(const char *);
static const char *asset_path(const char *s, U caller) {
    for (U i = 0; i < n_guest; i++)
        if (caller - guests[i].start < guests[i].text && running(guests[i].id)) {
            const char *local = from_pack(guests[i].id, s);
            if (local)
                return local;
            break;
        }
    const char *a = companion(s);
    return a ? a : s;
}
static U guest_open(const char *s, U mode, U *h) {
    return forge_fs_openFile(asset_path(s, (U)__builtin_return_address(0)), mode, h);
}
static U guest_exists(const char *s) {
    return forge_fs_fileExists(asset_path(s, (U)__builtin_return_address(0)));
}
static U guest_img_open(const char *s, const char *mode) {
    return igImFileOpen(asset_path(s, (U)__builtin_return_address(0)), mode);
}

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
        __atomic_store_n(hw_targets + i, running(routes[i].id) ? routes[i].handler : routes[i].original,
                         __ATOMIC_RELEASE);
}
static ForgeHook guest_hook(void *target, void *handler, PlaySource *orig) {
    ForgeHook none = {{0}};
    if (orig)
        *orig = 0;
    U address = (U)handler, i = nroutes;
    U id = 0;
    for (U g = 0; g < n_guest; g++)
        if (running(guests[g].id) && address - guests[g].start < guests[g].text)
            id = guests[g].id;
    if (!id)
        return none;
    if (i >= ROUTES || !target) {
        report[id].hook_failed = true;
        LOG("module hook rejected pack=%u routes=%u", id, i);
        return none;
    }
    PlaySource previous = 0;
    hw_targets[i] = address;
    ForgeHook h = forge_hook_create(target, (void *)(hw_entries + 4 * i), &previous);
    if (!previous) {
        report[id].hook_failed = true;
        LOG("module hook unavailable pack=%u route=%u", id, i);
        return none;
    }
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
// Export addresses only. The caller uses the Forge ARM32 ImGui ABI.
typedef struct { float x, y; } ButtonSize;
extern bool igButton(const char *, ButtonSize);
extern bool igCombo_Str(const char *, int *, const char *, int);
extern bool igSmallButton(const char *), igColorEdit3(const char *, float *, int),
    igColorEdit4(const char *, float *, int), igSliderFloat(const char *, float *, float, float, const char *, int),
    igInputFloat(const char *, float *, float, float, const char *, int),
    igInputInt(const char *, int *, int, int, int), igRadioButton_Bool(const char *, bool),
    igRadioButton_IntPtr(const char *, int *, int), igTreeNode_Str(const char *);
extern void igSameLine(float, float), igSeparator(void), igSpacing(void), igTreePop(void),
    igPushID_Str(const char *), igPushID_Int(int), igPopID(void), igSetNextItemWidth(float);
extern U forge_log_getLevel(void);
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
    ABI(forge_log_getLevel);
    ABI(forge_fs_getRomFsMountPoint);
    ABI(forge_graphics_isMenuVisible);
    ABI(forge_input_isKeyDown);
    ABI(forge_input_isKeyPressed);
    ABI(forge_input_isKeyReleased);
    ABI(forge_input_getStickL);
    ABI(forge_input_getStickR);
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
    ABI(igButton);
    ABI(igCombo_Str);
    ABI(igSmallButton);
    ABI(igColorEdit3);
    ABI(igColorEdit4);
    ABI(igSliderFloat);
    ABI(igInputFloat);
    ABI(igInputInt);
    ABI(igRadioButton_Bool);
    ABI(igRadioButton_IntPtr);
    ABI(igTreeNode_Str);
    ABI(igTreePop);
    ABI(igSameLine);
    ABI(igSeparator);
    ABI(igSpacing);
    ABI(igPushID_Str);
    ABI(igPushID_Int);
    ABI(igPopID);
    ABI(igSetNextItemWidth);
    ABI(igCheckbox);
    ABI(igSliderInt);
    ABI(igTextUnformatted);
    ABI(igCollapsingHeader_TreeNodeFlags);
#undef ABI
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
static bool load_guest(Asset *a, PackStatus *status) {
    status->symbol[0] = 0;
    status->reason = "插件格式或重定位不兼容";
    if (n_guest >= GUEST_LIMIT || used_guest >= GUEST_SPACE) {
        status->reason = "本次启动的插件数量或空间已满";
        return false;
    }
    U f = igImFileOpen(a->file, "rb");
    if (!f) {
        status->reason = "无法打开插件";
        return false;
    }
    uint64_t size = igImFileGetSize(f);
    U room = GUEST_SPACE - used_guest;
    Byte *b = hw_modules + used_guest;
    bool ok = size >= 128 && size <= room && igImFileRead(b, size, 1, f) == 1;
    igImFileClose(f);
    if (size > room)
        status->reason = "插件超出本次启动的剩余空间";
    if (!ok || AT(b + 16) != 0x304f524e || AT(b + 32))
        return false;
    U text = AT(b + 36), ro = AT(b + 40), data = AT(b + 48), bss = AT(b + 56);
    if (text < 128 || text > ro || !span(ro, AT(b + 44), data) || !span(data, AT(b + 52), size) ||
        (ro | data) & 4095)
        return false;
    U end = data + AT(b + 52);
    if (!span(end, bss, room)) {
        status->reason = "插件超出本次启动的剩余空间";
        return false;
    }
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
    if (!tags[4] || !tags[5] || !tags[6] || ((tags[4] | tags[6]) & 3) || tags[11] != 16 ||
        !span(tags[4], 8, end) || !span(tags[5], tags[10], end) || tags[7] || tags[12] || tags[27] ||
        (tags[2] && tags[20] != 17))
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
            if (!values[j] && (sym->info >> 4) != 2) {
                LOG("unavailable guest import %.80s", s);
                status->reason = "缺少接口";
                append(status->symbol, sizeof(status->symbol), s);
                return false;
            }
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
                if (equal(s, "forge_onImGuiFreeRender"))
                    g->free_gui = (void *)values[j];
                if (equal(s, "forge_onImGuiInit"))
                    g->init_gui = (void *)values[j];
                if (equal(s, "forge_onImGuiRender"))
                    g->gui = (void *)values[j];
            }
        }
    }
    if (!(g->load && g->init) && !g->update && !g->gui && !g->free_gui)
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
    if (g->load)
        g->load(&g->info);
    g->info.name[63] = 0;
    if (g->info.major > 2 || (g->info.major == 2 && g->info.minor)) {
        status->reason = "需要更高版本的 Forge";
        g->id = 0;
        route_modules(current_pack);
        return false;
    }
    if (g->load && g->init)
        g->init();
    if (gui_context && g->init_gui)
        g->init_gui(gui_context, gui_alloc, gui_free);
    LOG("activated pack=%u %s", g->id, g->info.name);
    return true;
}

void forge_onImGuiInit(U ctx, U alloc, U release) {
    gui_context = ctx;
    gui_alloc = alloc;
    gui_free = release;
    for (U i = 0; i < n_guest; i++)
        if (guests[i].id && guests[i].init_gui)
            guests[i].init_gui(ctx, alloc, release);
}
void forge_onImGuiFreeRender(void) {
    for (U i = 0; i < n_guest; i++)
        if (running(guests[i].id) && guests[i].free_gui)
            guests[i].free_gui();
}
static void module_gui(void) {
    for (U i = 0; i < n_guest; i++)
        if (running(guests[i].id) && guests[i].gui)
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
        part[j] = j && weapon_kind(actor) == 13 ? 0 : AT(actor + 0x23a0 + 4 * j);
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
static void activate(U id) {
    if (!id || indexed[id])
        return;
    indexed[id] = true;
    PackStatus *p = &report[id];
    for (U j = 1; j <= assets_used; j++) {
        Asset *a = assets + j;
        if (a->owner != id || !a->plugin)
            continue;
        PackStatus attempt = {0};
        if (load_guest(a, &attempt))
            p->loaded++;
        else {
            p->file = a->file + a->rel;
            p->reason = attempt.reason;
            cp(p->symbol, attempt.symbol, sizeof(p->symbol));
            LOG("skipped unsupported module %s pack=%u %s %s", p->file, id, p->reason, p->symbol);
        }
    }
}
static void module_frame(float dt) {
    U control = AT(base + 0x188ca48), manager = AT(base + 0x1885b58);
    U slot = control ? AT(control + 0x30) : 4;
    U actor = manager && slot < 4 ? AT(manager + 0x1c + 4 * slot) : 0;
    // Only the save-card actor actually stepped by GU on the preceding
    // frame may drive its weapon pack. Never use this for shop or demo actors.
    bool preview = card_open && frame-card_frame<=1 && preview_actor &&
                   frame-preview_frame<=1 && preview_binding.actor==preview_actor &&
                   AT(preview_actor+0x13c8)==2 && !(BYTE(preview_actor+0x13cc)&8);
    if (preview)
        actor = preview_actor;
    Binding *bound_weapon = preview ? &preview_binding : bindings;
    U k = actor && (preview || member(actor) == 0) ? weapon_kind(actor) : 15;
    U look = k < 15 ? weapons[k] : 0;
    if (!run_plugins || !with_plugin[look] || bound_weapon->actor != actor ||
        bound_weapon->file[7] != looks[look].part[0])
        look = 0;
    U id = owner[look];
    U outfit = !preview && actor && member(actor) == 0 && bindings[0].actor == actor ? player_look() : 0;
    // Do not run a pack before the corresponding local equipment request.
    bool bound = false;
    for (U j = 0; j < 5; j++)
        if (looks[outfit].part[j] && bindings[0].file[j] == looks[outfit].part[j])
            bound = true;
    // The asset layer stays active even when callbacks from the outfit are off.
    U assets_id = bound ? owner[outfit] : 0;
    __atomic_store_n(&suit_layer, assets_id, __ATOMIC_RELEASE);
    U suit = run_outfit_plugins && with_plugin[outfit] ? assets_id : 0;
    static bool was_preview;
    if (preview) {
        select_files(k < 15 && preview_binding.file[7] == looks[weapons[k]].part[0] ? weapons[k] : 0);
        if (!was_preview)
            LOG("save preview weapon kind=%u look=%u pack=%u", k, look, id);
    } else if (was_preview)
        select_files(k < 15 && bindings[0].file[7] == looks[weapons[k]].part[0] ? weapons[k] : 0);
    bool same_context = was_preview==preview;
    was_preview=preview;
    if (!actor)
        __atomic_store_n(&layer, 0, __ATOMIC_RELEASE);
    if (current_look != look || actor != current_actor || current_suit != suit) {
        U old = current_pack, previous = current_suit;
        if (old && same_context && actor && current_actor == actor && k < 15 && current_look != look)
            present(actor, current_look, dt, true);
        current_suit = suit;
        route_modules(id);
        current_actor = actor;
        current_look = look;
        if (old && !running(old))
            LOG("deactivated pack=%u", old);
        if (previous && !running(previous))
            LOG("deactivated outfit=%u", previous);
        activate(suit);
        activate(id);
    }
    if (suit != id)
        tick_pack(suit, dt);
    if (id)
        present(actor, look, dt, false);
}
