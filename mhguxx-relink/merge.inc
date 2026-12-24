// Native ARC overlays are often sparse, especially sound banks. Preserve game
// order and replace by (resource name,type), then append new entries.
static U read_entries(U f, Entry *table, Byte *h) {
    uint64_t sz;
    if (size_game(&sz, f) || sz > 256u * 1024 * 1024 || sz < 12 || !read_at(f, 0, h, 12) ||
        LOCAL(h) != 0x435241)
        return 0;
    U n = LOCAL(h + 4) >> 16;
    if (!n || n > 512 || 12 + 80 * n > sz || !read_at(f, 12, table, n * 80))
        return 0;
    for (U i = 0; i < n; i++) {
        Entry *r = table + i;
        U l = 0;
        while (l < 64 && r->name[l])
            l++;
        if (!l || l == 64 || r->offset > sz || r->packed > sz - r->offset)
            return 0;
    }
    return n;
}
#define FROM_BASE 0x80000000u
static Entry mod_entries[512];
// Preserve complete custom outfits as authored (especially CTC). Only fall
// back to the corresponding game ARC for overlays without their own mesh.
static bool armor_overlay(U f) {
    Byte h[12];
    U n = read_entries(f, mod_entries, h);
    bool patch = false;
    for (U i = 0; i < n; i++) {
        U type = mod_entries[i].type;
        if (type == MOD)
            return false;
        if (type == TEX || type == MRL || type == CTC || type == CCL || type == XFS)
            patch = true;
    }
    return patch;
}
static Entry *directory(U f, U stock, Archive *a, U *num) {
    static Entry merged[512];
    Entry *mod = mod_entries;
    Byte h[12], h0[12];
    U n = read_entries(f, mod, h);
    if (!n)
        return 0;
    U m = stock ? read_entries(stock, merged, h0) : 0;
    if (m && LOCAL(h) != LOCAL(h0))
        m = 0;
    for (U i = 0; i < m; i++)
        merged[i].offset |= FROM_BASE;
    for (U i = 0; i < n; i++) {
        U j = 0;
        for (; j < m; j++)
            if (mod[i].type == merged[j].type && equal(mod[i].name, merged[j].name))
                break;
        if (j == 512)
            return 0;
        cp(merged + j, mod + i, 80);
        if (j == m)
            m++;
    }
    // Full replacements must retain the author's ordering (atlas before MRL).
    if (m == n)
        cp(merged, mod, n * 80);
    if (m > n)
        LOG("ARC merge %u -> %u entries", n, m);
    U first = m * 80 + 12;
    Byte *b = space(first);
    a->spans = space((m + 1) * sizeof(Span));
    if (!b || !a->spans)
        return 0;
    cp(b, h, 12);
    LOCAL(b + 4) = (LOCAL(b + 4) & 65535) | (m << 16);
    cp(b + 12, merged, m * 80);
    section(a, 0, b, first);
    *num = m;
    return (Entry *)(b + 12);
}
static bool side_plan(const char *file, const char *original, Archive *a) {
    U f, stock;
    if (open_game(&stock, original, 1))
        return false;
    if (open_game(&f, file, 1)) {
        close_game(stock);
        return false;
    }
    U n = 0, mark = cursor;
    a->size = a->span_count = 0;
    Entry *e = directory(f, stock, a, &n);
    close_game(stock);
    close_game(f);
    if (!e) {
        rewind_catalog(mark);
        return false;
    }
    a->file = file; // Reuse the persistent asset index string.
    a->stock = 0;
    for (U i = 0; i < n; i++) {
        U start = a->size;
        if (!a->stock && (e[i].offset & FROM_BASE)) {
            a->stock = keep_path(original);
            if (!a->stock) {
                rewind_catalog(mark);
                return false;
            }
        }
        section(a, e[i].offset, 0, e[i].packed);
        e[i].offset = start;
    }
    return true;
}
