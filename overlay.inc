// Index assets once. The game sees one read-only nativeNX layer for the current
// local weapon and one for the player. Open game handles remain valid when the layer changes.
#define NXROOT "app:/nativeNX/"
#define EXTRAS 4096
typedef struct {
    char *file;
    U rel, owner, next;
    bool plugin;
    Archive *merged;
} Asset;
static Asset assets[EXTRAS + 1];
static Archive banks[256];
static U bank_count, assets_used;
static Archive *side_archive(const char *path) {
    for (U j = 1; j <= assets_used; j++)
        if (assets[j].file == path)
            return assets[j].merged;
    return 0;
}
static U buckets[512], layer, suit_layer;
static bool indexed[CAP + 1];
static U key_asset(U id, const char *s) { return (crc(s) ^ id) & 511; }
static const char *from_pack(U id, const char *s) {
    if (!id || !prefix(s, NXROOT))
        return 0;
    s += sizeof(NXROOT) - 1;
    for (U i = buckets[key_asset(id, s)]; i; i = assets[i].next) {
        const Asset *a = &assets[i];
        if (a->owner == id && !a->plugin && equal(s, a->file + a->rel))
            return a->file;
    }
    return 0;
}
static const char *companion(const char *s) {
    const char *path = from_pack(__atomic_load_n(&layer, __ATOMIC_ACQUIRE), s);
    return path ? path : from_pack(__atomic_load_n(&suit_layer, __ATOMIC_ACQUIRE), s);
}
static void select_outfit(U id) { __atomic_store_n(&suit_layer, owner[id], __ATOMIC_RELEASE); }
static void select_files(U id) { __atomic_store_n(&layer, owner[id], __ATOMIC_RELEASE); }
// Keep the five equipment archives private to their tickets. Extra files in
// the same folder may be requested independently by an outfit plugin.
static bool armor_archive(const char *rel) {
    if (prefix(rel, "arc/otomo/mod/")) {
        const char *p = rel + sizeof("arc/otomo/mod/") - 1;
        return length(p) == 9 && (equal(p + 3, "/b.arc") || equal(p + 3, "/h.arc"));
    }
    if (!prefix(rel, "arc/player/com/f/") && !prefix(rel, "arc/player/com/m/"))
        return false;
    const char *p = rel + sizeof("arc/player/com/f/") - 1;
    if (length(p) < 5 || p[3] != '/')
        return false;
    for (U j = 0; j < 5; j++)
        if (equal(p + 4, parts[j]))
            return true;
    return false;
}
static void discover(U id, char *path, U root, U depth) {
    if (depth >= 12 || assets_used >= EXTRAS || total_scanned >= 40000)
        return;
    U h;
    U (*open_dir)(U *, char *, U) = (void *)GU(0x13f0478);
    U (*read_dir)(int64_t *, DirItem *, U, int64_t) = (void *)GU(0x13f0490);
    void (*close_dir)(U) = (void *)GU(0x13f03e8);
    if (open_dir(&h, path, 3))
        return;
    U n = length(path);
    int64_t num = 0;
    while (assets_used < EXTRAS && total_scanned < 40000 && !read_dir(&num, entries[depth], h, 1) &&
           num == 1) {
        total_scanned++;
        DirItem *it = &entries[depth][0];
        it->name[769] = 0;
        path[n] = 0;
        if (!it->name[0] || it->name[0] == '.' || !append(path, 384, it->name))
            continue;
        const char *rel = path + root;
        if (!it->kind) {
            if (!append(path, 384, "/") || prefix(rel, "skin/") || prefix(rel, "wardrobe/") ||
                prefix(rel, "anime_toon/"))
                continue;
            discover(id, path, root, depth + 1);
            continue;
        }
        bool plugin = prefix(rel, "plugins/") && depth == 1 && ends(rel, ".nro");

        if ((!plugin && ends(rel, ".nro")) || armor_archive(rel))
            continue;
        if (plugin && (equal(it->name, "hunter_expression.nro") || equal(it->name, "purple_lib.nro") ||
                       equal(it->name, "wardrobe.nro")))
            continue;
        if (plugin)
            with_plugin[id] = true;
        if (prefix(rel, "arc/weapon/") && depth == 3 && ends(rel, ".arc") && length(it->name) == 7 &&
            (U)(it->name[0] - '0') < 10 && (U)(it->name[1] - '0') < 10 && (U)(it->name[2] - '0') < 10)
            continue;
        U k = key_asset(id, rel);
        char *location = space(length(path) + 1);
        if (!location)
            break;
        Asset *a = assets + (++assets_used);
        a->file = location;
        cp(a->file, path, length(path) + 1);
        a->owner = id;
        a->plugin = plugin;
        a->rel = root;
        if (!plugin && ends(rel, ".arc") && bank_count < 256) {
            char original[384] = NXROOT;
            if (append(original, sizeof(original), rel) && side_plan(a->file, original, banks + bank_count))
                a->merged = &banks[bank_count++];
        }
        a->next = buckets[k];
        buckets[k] = assets_used;
    }
    path[n] = 0;
    close_dir(h);
}
static void index_files(void) {
    for (U i = 1; i <= count; i++) {
        owner[i] = i;
        for (U j = 1; j < i; j++)
            if (equal(looks[j].dir, looks[i].dir)) {
                owner[i] = owner[j];
                break;
            }
        if (owner[i] != i || looks[i].weapon == PALICO)
            continue;
        char path[384];
        U n = length(looks[i].dir);
        cp(path, looks[i].dir, n + 1);
        discover(i, path, n, 0);
    }
    for (U i = 1; i <= count; i++)
        if (looks[i].weapon != PALICO && owner[i] && with_plugin[owner[i]]) {
            with_plugin[i] = true;
            append(looks[i].name, sizeof(looks[i].name), " [NRO]");
        }
    LOG("outfit companions %u", assets_used);
}
