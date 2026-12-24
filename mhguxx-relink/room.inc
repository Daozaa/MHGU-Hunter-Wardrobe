// Private view of the small housekeeper bank. Each open stream owns its
// directory. Textures and geometry still stream from their original ARC.
static U home_hidden;
#include "room_split.inc"
enum { ROOM_CAP = 128 };
typedef struct {
    Archive view;
    Byte *extra;
    Span spans[ROOM_CAP + 1];
    U header[3];
    Entry entries[ROOM_CAP];
} RoomStream;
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
static bool fill_room(RoomStream *r, U source, U original, const char *path, U room, bool hidden) {
    static const char *const models[] = {"", "npc\\mod\\npc046\\npc046", "npc\\mod\\npc330\\npc330",
        "npc\\mod\\npc332\\npc332", "npc\\mod\\npc337\\npc337", "npc\\mod\\npc050\\npc050",
        "npc\\mod\\npc230\\npc230"};
    const char *model = models[room];
    Archive *a = &r->view, *src = &arcs[source];
    *a = (Archive){.file = src->file, .stock = path, .spans = r->spans};
    Entry *out = r->entries;
    uint64_t size;
    if (size_game(&size, original) || size < 12 || size > 32*1024*1024 ||
        !read_at(original,0,r->header,12) || r->header[0] != 0x435241) return false;
    U n = r->header[1] >> 16;
    if (!n || n + src->span_count > ROOM_CAP || size < 12+80*n) return false;
    Entry *stock = out + ROOM_CAP - n;
    if (!read_at(original,12,stock,80*n)) return false;
    const Entry *e = (const Entry *)(src->spans[0].mem + 12);
    section(a,0,(Byte *)r->header,0);
    U count = 0, found = 0, replaced = 0;
    // Resolve textures before reading the material even if a launcher
    // would otherwise append the extra textures after the stock mesh.
    static const U order[] = {TEX,MRL,MOD};
    for (U j = 0; j < 3; ++j)
        for (U i = 0; i+1 < src->span_count; ++i) {
            if (e[i].type != order[j]) continue;
            const Span *s = &src->spans[i+1];
            if (s->n != e[i].packed || (s->file & FROM_BASE)) return false;
            Entry *item = out + count++;
            cp(item, e+i, sizeof(*item));
            if (j) {
                if (found & (1u<<j)) return false;
                found |= 1u<<j;
                for (U b = 0; b < 64; ++b) item->name[b] = 0;
                cp(item->name,model,length(model));
            }
            section(a,s->file,s->mem,s->n);
        }
    if (found != 6) return false;
    for (U i = 0; i < n; ++i) {
        Entry *item = stock + i;
        if (item->offset > size || item->packed > size - item->offset) return false;
        if (item->type == MOD || item->type == MRL) {
            if (!equal(item->name,model)) return false;
            replaced |= item->type == MOD ? 1 : 2;
            continue;
        }
        if (item->type == TEX && prefix(item->name,model)) continue;
        cp(out + count++,item,sizeof(*item));
        section(a,item->offset | FROM_BASE,0,item->packed);
    }
    if (replaced != 3) return false;
    U look=src->look;
    if (!looks[look].weapon && !hidden) {
        for (U i=0;i<count;i++) if (out[i].type==MOD) {
            r->extra=room_split(src,looks[look].part[WAIST],out+i);
            if (r->extra) {
                a->spans[i+1].mem=r->extra;
                a->spans[i+1].n=out[i].packed;
            }
        }
    }
    r->header[1] = (r->header[1] & 65535) | (count<<16);
    a->size = a->spans[0].n = 12 + 80*count;
    for (U i = 0; i < count; ++i) {
        a->spans[i+1].at = out[i].offset = a->size;
        a->size += out[i].packed;
    }
    return true;
}
static Archive *open_room(const char *path) {
    static const char root[] = "app:/nativeNX/arc/npc/r0";
    if (!prefix(path,root)) return 0;
    const char *p = path + sizeof(root)-1;
    U room = p[0]-'0';
    if (room < 1 || room > 6 || !equal(p+1,".arc")) return 0;
    U look = __atomic_load_n(&attendants[room == 4 || room == 6],__ATOMIC_ACQUIRE);
    if (!look) return 0;
    bool hidden = __atomic_load_n(&home_hidden,__ATOMIC_ACQUIRE) != 0;
    U source = main_piece(look,hidden), original;
    if (!source || open_game(&original,path,1)) return 0;
    RoomStream *r = malloc(sizeof(*r));
    if (r) r->extra=0;
    bool ok = r && fill_room(r,source,original,path,room,hidden);
    close_game(original);
    LOG("room=%u look=%u piece=%u ready=%u",room,look,source,ok);
    if (!ok) {
        if (r) free(r);
        return 0;
    }
    return &r->view;
}

static void free_room(Archive *view) {
    RoomStream *r=(RoomStream *)view;
    if (r->extra) free(r->extra);
    free(r);
}
