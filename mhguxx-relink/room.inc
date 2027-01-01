// Stream the room archives and the matching NPC entries in shared village
// archives. The game can cache the village model before it opens r0x.arc.
static U home_hidden;
static bool room_live;
#include "room_split.inc"

typedef struct {
    const char *model;
    U village;
    U category;
} RoomNpc;

static const RoomNpc room_npcs[] = {
    {"npc\\mod\\npc046\\npc046", 1, 0},
    {"npc\\mod\\npc330\\npc330", 4, 0},
    {"npc\\mod\\npc332\\npc332", 4, 0},
    {"npc\\mod\\npc337\\npc337", 4, 1},
    {"npc\\mod\\npc050\\npc050", 2, 0},
    {"npc\\mod\\npc230\\npc230", 3, 1},
    // Keep r01-r06 in order. The default Palico uses a shared model,
    // so only the live housekeeper actor may use this entry (no village).
    {"npc\\mod\\npc010\\npc010", 0, 1},
};

enum { ROOM_NPCS = sizeof(room_npcs) / sizeof(*room_npcs), ROOM_STOCK_CAP = 1024 };
#define ROOM_SECOND_SOURCE 0x40000000u

typedef struct {
    Archive view;
    U second_file;
    Byte *split_mesh, *split_chains;
    Span spans[];
} RoomStream;

typedef struct {
    const Archive *archive;
    const Entry *entries;
    U material, mesh, extra_count;
} RoomSkin;

static U main_piece(U look, bool hidden) {
    U best = 0, largest = 0;
    for (U part = 0; part < 5; ++part) {
        U file = looks[look].part[part];
        if (!file || (part == WAIST && hidden)) continue;
        const Archive *a = arcs + file;
        if (a->stock || !a->span_count || !a->spans[0].mem) continue;
        const Entry *entries = (const Entry *)(a->spans[0].mem + 12);
        for (U j = 0; j+1 < a->span_count; ++j) {
            U bytes = entries[j].flags & 0x1fffffff;
            if (entries[j].type == MOD && bytes > largest) {
                best = file;
                largest = bytes;
            }
        }
    }
    return best;
}

static RoomSkin room_skin(U category, bool hidden) {
    U look = __atomic_load_n(&attendants[category], __ATOMIC_ACQUIRE);
    U source = look ? main_piece(look, hidden && category == 0) : 0;
    if (!source) return (RoomSkin){0};
    const Archive *a = &arcs[source];
    const Entry *entries = (const Entry *)(a->spans[0].mem + 12);
    RoomSkin skin = {.archive = a, .entries = entries};
    for (U i = 1; i < a->span_count; ++i) {
        U type = entries[i-1].type;
        if (type != TEX && type != MRL && type != MOD) continue;
        const Span *span = &a->spans[i];
        if (span->n != entries[i-1].packed || (span->file & (FROM_BASE | ROOM_SECOND_SOURCE)))
            return (RoomSkin){0};
        if (type == MRL) {
            if (skin.material) return (RoomSkin){0};
            skin.material = i;
        } else if (type == MOD) {
            if (skin.mesh) return (RoomSkin){0};
            skin.mesh = i;
        } else {
            ++skin.extra_count;
        }
    }
    return skin.material && skin.mesh ? skin : (RoomSkin){0};
}

static bool room_name(const Entry *entry, const RoomNpc *npc) {
    if (entry->type == MOD || entry->type == MRL) return equal(entry->name, npc->model);
    if (entry->type != TEX || !prefix(entry->name, npc->model)) return false;
    return entry->name[length(npc->model)] == '_';
}

static void room_add(Archive *a, Entry *entries, Entry item, U file, Byte *mem) {
    item.offset = a->size;
    entries[a->span_count-1] = item;
    section(a, file, mem, item.packed);
}

static U room_secondary_file(Archive *view) {
    return ((RoomStream *)view)->second_file;
}

static void free_room(Archive *view) {
    RoomStream *r = (RoomStream *)view;
    if (r->second_file) close_game(r->second_file);
    free(r->split_mesh);
    free(r->split_chains);
    free(r);
}

static RoomStream *build_room(const char *path, U original, U allowed, bool hidden) {
    U header[3];
    uint64_t length_bytes;
    if (size_game(&length_bytes, original) || length_bytes < sizeof(header) ||
        length_bytes > 32 * 1024 * 1024 || !read_at(original, 0, header, sizeof(header)) ||
        header[0] != 0x435241 || (header[1] & 65535) != 17) return 0;
    U n = header[1] >> 16;
    if (!n || n > ROOM_STOCK_CAP || sizeof(header) + sizeof(Entry)*n > length_bytes) return 0;
    Entry *stock = malloc(sizeof(*stock)*n);
    if (!stock) return 0;
    RoomStream *r = 0;
    if (!read_at(original, sizeof(header), stock, sizeof(*stock)*n)) goto done;
    U found[ROOM_NPCS] = {0}, categories = 0, replace = 0, count = n;
    for (U i = 0; i < n; ++i) {
        Entry *entry = &stock[i];
        if (!memchr(entry->name, 0, sizeof(entry->name)) ||
            entry->offset > length_bytes || entry->packed > length_bytes - entry->offset)
            goto done;
        for (U j = 0; j < ROOM_NPCS; ++j) {
            if (!(allowed & (1u << j)) || !room_name(entry, &room_npcs[j])) continue;
            U bit = entry->type == MOD ? 1 : entry->type == MRL ? 2 : 0;
            if (found[j] & bit) goto done;
            found[j] |= bit;
        }
    }
    RoomSkin skin[2] = {0};
    for (U j = 0; j < ROOM_NPCS; ++j) {
        if (found[j] != 3) continue;
        U category = room_npcs[j].category;
        if (!(categories & (1u << category))) {
            skin[category] = room_skin(category, hidden);
            categories |= 1u << category;
            count += skin[category].extra_count;
        }
        if (skin[category].archive) replace |= 1u << j;
    }
    if (!replace) goto done;

    // Reserve for the stock table plus the new textures. Models and
    // materials replace existing entries one for one.
    r = calloc(1, sizeof(*r) + sizeof(Span)*(count+1) + sizeof(header) + sizeof(Entry)*count);
    if (!r) goto done;
    const Archive *primary = skin[0].archive ? skin[0].archive : skin[1].archive;
    U second_tag = 0;
    if (skin[0].archive && skin[1].archive) {
        if (open_game(&r->second_file, skin[1].archive->file, 1)) {
            r->second_file = 0;
            free_room(&r->view);
            r = 0;
            goto done;
        }
        second_tag = ROOM_SECOND_SOURCE;
    }
    Archive *view = &r->view;
    *view = (Archive){.file = primary->file, .stock = path, .spans = r->spans};
    U *out_header = (U *)(r->spans + count + 1);
    Entry *out = (Entry *)(out_header + 3);

    U stock_count = n;
    for (U i = 0; i < n; ++i) {
        if (stock[i].type != TEX) continue;
        for (U j = 0; j < ROOM_NPCS; ++j)
            if ((replace & (1u << j)) && room_name(&stock[i], &room_npcs[j])) {
                --stock_count;
                break;
            }
    }
    U final_count = stock_count + count - n;
    section(view, 0, (Byte *)out_header, sizeof(header) + sizeof(Entry)*final_count);

    for (U kind = 0; kind < 2; ++kind) {
        const RoomSkin *s = &skin[kind];
        if (!s->archive) continue;
        U stream_tag = kind ? second_tag : 0;
        for (U i = 1; i < s->archive->span_count; ++i) {
            if (s->entries[i-1].type != TEX) continue;
            const Span *span = &s->archive->spans[i];
            room_add(view, out, s->entries[i-1], span->file | stream_tag, span->mem);
        }
    }
    // Keep the village's entry order for assets outside the wardrobe.
    // Only the exact housekeeper model and material names are redirected.
    Entry merged = {0};
    if (skin[0].archive && !hidden) {
        const Archive *a = skin[0].archive;
        merged = skin[0].entries[skin[0].mesh-1];
        r->split_mesh = room_split(a, looks[a->look].part[WAIST], &merged);
    }
    for (U i = 0; i < n; ++i) {
        const Entry *entry = &stock[i];
        U j = 0;
        for (; j < ROOM_NPCS; ++j)
            if ((replace & (1u << j)) && room_name(entry, &room_npcs[j])) break;
        if (j == ROOM_NPCS) {
            room_add(view, out, *entry, entry->offset | FROM_BASE, 0);
            continue;
        }
        if (entry->type == TEX) continue;
        U kind = room_npcs[j].category;
        const RoomSkin *s = &skin[kind];
        U which = entry->type == MRL ? s->material : s->mesh;
        const Span *span = &s->archive->spans[which];
        bool split = !kind && entry->type == MOD && r->split_mesh;
        Entry item = split ? merged : s->entries[which-1];
        cp(item.name, entry->name, sizeof(item.name));
        room_add(view, out, item, span->file | (kind ? second_tag : 0),
                 split ? r->split_mesh : span->mem);
    }
    cp(out_header, header, sizeof(header));
    out_header[1] = (header[1] & 65535) | (final_count << 16);
    LOG("housekeeper archive %s models=%x", path, replace);
done:
    free(stock);
    return r;
}

#include "room_variant.inc"
static Archive *open_room(const char *path) {
    if (room_live) return open_variant(path);
    static const char root[] = "app:/nativeNX/arc/npc/";
    if (!__atomic_load_n(&attendants[0], __ATOMIC_ACQUIRE) &&
        !__atomic_load_n(&attendants[1], __ATOMIC_ACQUIRE)) return 0;
    if (!prefix(path, root)) return 0;
    const char *p = path + sizeof(root)-1;
    if ((*p != 'r' && *p != 'v') || p[1] != '0' || p[2] < '1' || p[2] > '6' ||
        !equal(p+3, ".arc")) return 0;
    U id = p[2]-'0', allowed = 0;
    for (U j = 0; j < ROOM_NPCS; ++j)
        if (room_npcs[j].village &&
            ((*p == 'r' && id == j+1) || (*p == 'v' && id == room_npcs[j].village)))
            allowed |= 1u << j;
    if (!allowed) return 0;
    U original;
    if (open_game(&original, path, 1)) return 0;
    bool hidden = __atomic_load_n(&home_hidden, __ATOMIC_ACQUIRE) != 0;
    RoomStream *r = build_room(path, original, allowed, hidden);
    close_game(original);
    return r ? &r->view : 0;
}
