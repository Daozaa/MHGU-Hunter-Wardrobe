#include "material.inc"
#define TEX 0x241f5debu
#define MRL 0x2749c8a8u
#define MOD 0x58a15856u
#define CTC 0x535d969fu
#define CCL 0x0026e7ffu
#define XFS 0x66c89ed2u
typedef struct {
    char name[64];
    U type, packed, flags, offset;
} Entry;
typedef struct {
    U at, n, file;
    Byte *mem;
} Span;
typedef struct {
    const char *file, *stock;
    U span_count, size, hash[2], types, look;
    Span *spans;
} Archive;
static Archive *arcs;
static size_t arc_capacity;
static U nfiles;
// The high bit distinguishes private tickets from native equipment numbers.
// The low bit keeps temporary room variants separate from ordinary ARC files.
static U archive_ticket(U file, bool variant) {
    return 0x80000000u | (file << 1) | variant;
}
static U archive_file(U key) {
    return (key & 0x80000000u) ? (key & 0x7fffffffu) >> 1 : 0;
}
static bool room_ticket(U key) { return (key & 0x80000001u) == 0x80000001u; }
// Scan allocations are permanent after startup. Offsets track the used
// bytes and allow an archive plan to roll back without moving older data.
static Byte initial[512 * 1024] __attribute__((aligned(8)));
typedef struct Block {
    struct Block *prev;
    size_t start, size;
    Byte *bytes;
} Block;
static Block first_block = {0, 0, sizeof(initial), initial};
static Block *block = &first_block;
static size_t cursor;
static void rewind_catalog(size_t mark) {
    while (block->prev && mark <= block->start) {
        Block *old = block;
        block = old->prev;
        free(old);
    }
    cursor = mark;
}
static void *space(U n) {
    size_t needed = ((size_t)n + 7) & ~(size_t)7;
    if (needed > SIZE_MAX - cursor || needed > SIZE_MAX - sizeof(Block)) {
        truncated = true;
        return NULL;
    }
    if (needed > block->size - (cursor - block->start)) {
        size_t cap = 256 * 1024;
        if (cap < needed)
            cap = needed;
        Block *next = malloc(sizeof(Block) + cap);
        if (!next) {
            truncated = true;
            LOG("catalog allocation failed bytes=%zu", cap);
            return 0;
        }
        *next = (Block){block, cursor, cap, (Byte *)(next + 1)};
        block = next;
    }
    Byte *p = block->bytes + (cursor - block->start);
    cursor += needed;
    return p;
}
static bool read_at(U f, U offset, void *buf, U n) {
    U got = 0;
    U err = read_game(&got, f, offset, buf, n);
    if (err || got != n)
        LOG("read err=%x got=%x n=%x", err, got, n);
    return !err && got == n;
}
static void section(Archive *a, U file, Byte *mem, U size) {
    Span *s = &a->spans[a->span_count++];
    s->at = a->size;
    s->n = size;
    s->mem = mem;
    s->file = file;
    a->size += size;
}
static bool local_texture(const char *p) {
    return (prefix(p, "player\\mod\\") && !prefix(p + 11, "common\\")) || prefix(p, "weapon\\w") ||
           prefix(p, "otomo\\mod\\ot");
}
static bool tag(char *p, U id, bool marker) {
    U n = length(p);
    if (marker)
        n -= 4;
    char suffix[11] = "_HW000";
    if (id < 1000) digits(suffix+3, id);
    else {
        static const char alphabet[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        char reversed[7];
        unsigned used = 0;
        for (U value = id; value; value /= 36)
            reversed[used++] = alphabet[value % 36];
        while (used < 3) reversed[used++] = '0';
        suffix[2] = 'X';
        for (U i = 0; i < used; i++) suffix[3+i] = reversed[used-i-1];
        suffix[3+used] = 0;
    }
    if (n + length(suffix) + (marker ? 4 : 0) >= 64) return false;
    p[n] = 0;
    append(p, 64, suffix);
    if (marker)
        append(p, 64, "_ATN");
    return true;
}
static bool material(U f, Archive *a, Entry *e, U id) {
    static Byte tmp[65536], raw[65536];
    U len = e->flags & 0x1fffffff;
    if (len < 28 || len >= 65536 || e->packed >= 65536 || !read_at(f, e->offset, tmp, e->packed))
        return false;
    if (!unpack(tmp, e->packed, raw, len))
        return false;
    U num = LOCAL(raw + 12), start = LOCAL(raw + 20);
    if (LOCAL(raw) != 0x004c524d || start != 28 || num > (len - 28) / 76)
        return false;
    for (U j = 0; j < num; j++) {
        char *name = (char *)raw + start + j * 76 + 12;
        U l = 0;
        while (l < 64 && name[l])
            l++;
        if (l == 64)
            return false;
        if (local_texture(name) && !tag(name, id, ends(name, "_ATN")))
            return false;
    }
    Byte *data = space(len + 11);
    if (!data)
        return false;
    store_zlib(data, raw, len);
    e->packed = len + 11;
    section(a, 0, data, len + 11);
    return true;
}
// Keep only the paths in use, storing them separately from resource
// index. Blocks and the strings they own live for the lifetime of the catalog.
static size_t path_bytes;
static const char *keep_path(const char *src) {
    static char first[16384], *next = first;
    static U left = sizeof(first);
    U n = length(src) + 1;
    if (n > sizeof(first)) return 0;
    if (left < n) {
        char *extra = malloc(sizeof(first));
        if (!extra) return 0;
        next = extra;
        left = sizeof(first);
    }
    char *p = next;
    cp(p, src, n);
    next += n;
    left -= n;
    path_bytes += n;
    return p;
}
#include "merge.inc"
static bool plan(U f, Archive *a, U id, U stock) {
    U n = 0;
    Entry *e = directory(f, stock, a, &n);
    if (!e)
        return false;
    // A sparse weapon can add a texture missing from the original archive.
    // GU resolves texture references when it reads the material.
    if (stock && n > 1) {
        U pos = 0;
        for (U i = 0; i < n; i++)
            if (e[i].type == TEX) {
                Entry item = e[i];
                for (U j = i; j > pos; j--)
                    cp(e + j, e + j - 1, sizeof(Entry));
                cp(e + pos++, &item, sizeof(Entry));
            }
    }
    U models = 0;
    for (U i = 0; i < n; i++) {
        if (e[i].type == MOD) {
            if (models >= 2 || !tag(e[i].name, id, false))
                return false;
            const char *leaf = e[i].name;
            for (const char *p = leaf; *p; p++)
                if (*p == '\\')
                    leaf = p + 1;
            U side = prefix(leaf, "saya") || prefix(leaf, "sld") || prefix(leaf, "sou_r") ||
                     prefix(leaf, "ya");
            if (a->hash[side])
                side ^= 1;
            a->hash[side] = crc(e[i].name);
            models++;
        } else if (e[i].type == TEX && local_texture(e[i].name) && !tag(e[i].name, id, false))
            return false;
    }
    if (!models || !a->hash[0])
        return false;
    for (U i = 0; i < n; i++) {
        Entry *r = e + i;
        U start = a->size;
        if (r->type == MRL || r->type == CTC || r->type == CCL || r->type == XFS) {
            if (!tag(r->name, id, false))
                return false;
            a->types |= r->type == CTC ? 1 : r->type == CCL ? 2 : r->type == XFS ? 4 : 8;
        }
        if (r->type == MRL) {
            U src = r->offset & FROM_BASE ? stock : f;
            r->offset &= ~FROM_BASE;
            if (!material(src, a, r, id))
                return false;
        } else
            section(a, r->offset, 0, r->packed);
        r->offset = start;
    }
    return (a->types & 8) != 0;
}
static U add_file(const char *path, U id, U slot) {
    U f;
    if (nfiles >= 0x3fffffffu) { truncated = true; return 0; }
    if (open_game(&f, path, 1)) return 0;
    Archive *grown = catalog_grow(arcs, &arc_capacity, (size_t)nfiles+2, sizeof *arcs);
    if (!grown) { close_game(f); return 0; }
    arcs = grown;
    Archive *a = &arcs[nfiles + 1];
    size_t saved = cursor;
    a->size = a->types = a->span_count = a->hash[0] = a->hash[1] = 0;
    U stock = 0;
    a->stock = 0;
    char original[384] = "app:/nativeNX/";
    if ((looks[id].weapon && looks[id].weapon != PALICO) || armor_overlay(f)) {
        U root = length(looks[id].dir);
        if (!append(original, sizeof(original), path + root) || open_game(&stock, original, 1))
            stock = 0;
    }
    bool ok = plan(f, a, id, stock);
    if (stock) close_game(stock);
    if (ok) {
        for (U j = 0; j < a->span_count; j++)
            if (a->spans[j].file & FROM_BASE) {
                a->stock = keep_path(original);
                ok = a->stock != 0;
                break;
            }
        if (ok) {
            a->file = keep_path(path);
            ok = a->file != 0;
        }
    }
    close_game(f);
    if (!ok) {
        rewind_catalog(saved);
        LOG("unsupported ARC %u part %u", id, slot);
        return 0;
    }
    a->look = id;
    return ++nfiles;
}
#include "room.inc"
// A private virtual ARC streams all original payloads verbatim except its directory and MRL.
static struct {
    U h, stock;
    Archive *a;
    bool room;
} streams[80];
static Archive *file_by_path(const char *s) {
    if (!prefix(s, "app:/nativeNX/arc/hw/"))
        return 0;
    s += sizeof("app:/nativeNX/arc/hw/") - 1;
    const char *end = s;
    U n = read_index(s, &end);
    return n && n <= nfiles && equal(end, ".arc") ? &arcs[n] : 0;
}
static U live_count;
static Archive *file_for(U h) {
    if (!__atomic_load_n(&live_count, __ATOMIC_ACQUIRE))
        return 0;
    for (U i = 0; i < 80; i++)
        if (h && __atomic_load_n(&streams[i].h, __ATOMIC_ACQUIRE) == h)
            return streams[i].a;
    return 0;
}
static Archive *side_archive(const char *path);

static U virtual_open(U *out, const char *s, int mode) {
    Archive *room = mode == 1 ? open_room(s) : 0;
    Archive *a = room ? room : file_by_path(s);

    if (!a) {
        const char *alt = mode == 1 ? companion(s) : 0;
        if (alt) {
            LOG("sidecar %s", s);
            a = side_archive(alt);
        }
        if (!a) {
            if (alt && !open_game(out, alt, mode))
                return 0;
            return PASS;
        }
    }
    if (mode != 1)
        return 0x202;
    U result = open_game(out, a->file, mode);
    if (result && room) {
        free_room(room);
        return PASS;
    }
    if (result)
        return result;
    for (U i = 0; i < 80; i++) {
        U v = 0;
        if (__atomic_compare_exchange_n(&streams[i].h, &v, ~0u, false, __ATOMIC_ACQUIRE,
                                        __ATOMIC_RELAXED)) {
            streams[i].a = a;
            streams[i].room = !!room;
            streams[i].stock = 0;
            if (a->stock && open_game(&streams[i].stock, a->stock, 1)) {
                __atomic_store_n(&streams[i].h, 0, __ATOMIC_RELEASE);
                close_game(*out);
                if (room) {
                    free_room(room);
                    return PASS;
                }
                return 0x202;
            }
            __atomic_store_n(&streams[i].h, *out, __ATOMIC_RELEASE);
            __atomic_add_fetch(&live_count, 1, __ATOMIC_RELEASE);
            return 0;
        }
    }
    close_game(*out);
    if (room) {
        free_room(room);
        return PASS;
    }
    return 0x202;
}
static U virtual_kind(U *out, const char *s) {
    Archive *a = file_by_path(s);
    if (!a && room_live) {
        U f=variant_file(s);
        if (f) a=&arcs[f];
    }
    const char *alt = a ? 0 : companion(s);
    if (alt && !kind_game(out, alt))
        return 0;
    return a ? kind_game(out,a->file) : PASS;
}
static void virtual_close(U h) {
    if (__atomic_load_n(&live_count, __ATOMIC_ACQUIRE))
        for (U i = 0; i < 80; i++)
            if (h && __atomic_load_n(&streams[i].h, __ATOMIC_ACQUIRE) == h) {
                if (streams[i].stock)
                    close_game(streams[i].stock);
                if (streams[i].room) free_room(streams[i].a);
                __atomic_store_n(&streams[i].h, 0, __ATOMIC_RELEASE);
                __atomic_sub_fetch(&live_count, 1, __ATOMIC_RELEASE);
                break;
            }
    close_game(h);
}
static U virtual_size(uint64_t *out, U h) {
    Archive *a = file_for(h);
    if (!a)
        return size_game(out, h);
    *out = a->size;
    return 0;
}
static U virtual_read(U *got, U h, uint64_t off, void *buf, U n) {
    Archive *a = file_for(h);
    if (!a)
        return read_game(got, h, off, buf, n);
    *got = 0;
    if (off >= a->size)
        return 0;
    U pos = (U)off;
    Byte *out = buf;
    for (U i = 0; i < a->span_count && n; i++) {
        Span *s = a->spans + i;
        U q = pos - s->at;
        if (q >= s->n)
            continue;
        U z = s->n - q;
        if (z > n)
            z = n;
        if (s->mem)
            cp(out, s->mem + q, z);
        else {
            U src = h;
            if (s->file & FROM_BASE) {
                src = 0;
                for (U j = 0; j < 80; j++)
                    if (__atomic_load_n(&streams[j].h, __ATOMIC_ACQUIRE) == h) {
                        src = streams[j].stock;
                        break;
                    }
            }
            else if (s->file & ROOM_SECOND_SOURCE)
                src = room_secondary_file(a);
            if (!src || !read_at(src, (s->file & ~(FROM_BASE | ROOM_SECOND_SOURCE)) + q, out, z))
                return 0x202;
        }
        pos += z;
        out += z;
        n -= z;
        *got += z;
    }
    return 0;
}
