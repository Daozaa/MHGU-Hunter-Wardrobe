// Index assets once. The game sees one read-only nativeNX layer for the current
// local weapon and one for the player. Open game handles remain valid when the layer changes.
#define NXROOT "app:/nativeNX/"
#define EXTRAS 4096
typedef struct {
    char *file;
    U rel, owner, next;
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
static const char *legacy_file[CAP+1];
static U key_asset(U id, const char *s) { return (crc(s) ^ id) & 511; }
static const char *from_pack(U id, const char *s) {
    if (!id || !prefix(s, NXROOT))
        return 0;
    s += sizeof(NXROOT) - 1;
    for (U i = buckets[key_asset(id, s)]; i; i = assets[i].next) {
        const Asset *a = &assets[i];
        if (a->owner == id && equal(s, a->file + a->rel))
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
    if (assets_used >= EXTRAS || total_scanned >= 40000)
        return;
    U h;
    if (open_dir(&h, path, 3))
        return;
    U n = length(path);
    int64_t num = 0;
    DirItem item, *it=&item;
    while (assets_used < EXTRAS && total_scanned < 40000 && !read_dir(&num, it, h, 1) &&
           num == 1) {
        total_scanned++;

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
        bool nro = strlen(rel)>4 && !_stricmp(rel+strlen(rel)-4,".nro");
        bool plugin = !_strnicmp(rel,"plugins/",8) && depth == 1 && nro;

        if ((!plugin && nro) || armor_archive(rel) || !_stricmp(rel,"wardrobe_id.txt"))
            continue;
        if (plugin && reserved_plugin(it->name))
            continue;
        if (plugin){
            with_plugin[id] = true;
            if(!legacy_file[id])legacy_file[id]=keep_path(it->name);
            bind_companion(id,rel);
            continue;
        }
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
        a->rel = root;
        if (ends(rel, ".arc") && bank_count < 256) {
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
            // Keep the name exactly as supplied. Indicate optional plug-ins in Settings.
        }
    if(forge && forge->asset)for(U k=1;k<=assets_used;k++){
        Asset *a=&assets[k];
        const char *rel=a->file+a->rel;
        for(U j=0;j<module_count;j++){
            Companion *m=modules+j;
            if(m->owner!=a->owner || !m->handle)continue;
            char guest[420]=NXROOT;
            if(!append(guest,sizeof guest,rel))continue;
            wchar_t *path=package_path(a->file);
            char *host=path?narrow(path,CP_UTF8):NULL;free(path);
            if(host){
                if(forge->asset(api,m->handle,guest,host))LOG("asset registration failed %s",guest);
                free(host);
            }
        }
    }
    LOG("outfit companions %u", assets_used);
}
