typedef struct {
    char name[772];
    U kind;
    uint64_t size;
} DirItem;
static const char *parts[] = {"body.arc", "arm.arc", "wst.arc", "leg.arc", "helm.arc"};
// Keep native IDs and paths. A copied HWC2 can have used the other directory
// encoding. Only accept complete, lossless conversions as a fallback on read.
static U other_id[CAP + 1];
static U alternate_id(const char *dir, const char *rel) {
    static uint16_t reverse[65536];
    static bool built;
    const Byte *s = (const Byte *)dir;
    bool unicode = utf8(s), changed = false;
    char tmp[512];
    U n = 0;
    while (*s) {
        U a = *s++;
        if (a < 128) {
            tmp[n++] = a;
            continue;
        }
        changed = true;
        if (unicode) {
            if (a >= 240)
                return 0;
            U v = a < 224 ? a & 31 : a & 15;
            if (a >= 224)
                v = (v << 6) | (*s++ & 63);
            v = (v << 6) | (*s++ & 63);
            if (a >= 224 && v < 2048)
                return 0;
            if (!built) {
                for (U j = 0; j < 126 * 191; j++)
                    if (codepage[j] && !reverse[codepage[j]])
                        reverse[codepage[j]] = ((129 + j / 191) << 8) | (64 + j % 191);
                built = true;
            }
            if (!reverse[v])
                return 0;
            tmp[n++] = reverse[v] >> 8;
            tmp[n++] = reverse[v] & 255;
        } else {
            U b = *s++;
            if (a < 129 || a > 254 || b < 64 || b > 254)
                return 0;
            U v = codepage[(a - 129) * 191 + b - 64];
            if (!v)
                return 0;
            if (v >= 2048) {
                tmp[n++] = 224 | (v >> 12);
                tmp[n++] = 128 | ((v >> 6) & 63);
            } else
                tmp[n++] = 192 | (v >> 6);
            tmp[n++] = 128 | (v & 63);
        }
    }
    tmp[n] = 0;
    return changed ? crc(tmp) ^ crc(rel) : 0;
}
static void add_look(const char *dir, const char *rel, U wp) {
    if (count >= CAP || length(dir) > 255)
        return;
    U ix = count + 1;
    Look *l = &looks[ix];
    cp(l->dir, dir, length(dir) + 1);
    l->weapon = wp;
    l->model = ~0u;
    if (wp && wp != PALICO) {
        const char *n = rel;
        for (const char *p = rel; *p; p++)
            if (*p == '/')
                n = p + 1;
        if (length(n) == 7 && (U)(n[0] - '0') < 10 && (U)(n[1] - '0') < 10 && (U)(n[2] - '0') < 10)
            l->model = 100 * (n[0] - '0') + 10 * (n[1] - '0') + n[2] - '0';
    }
    other_id[ix] = alternate_id(dir, rel);
    l->id = crc(dir) ^ crc(rel);
    if (!l->id)
        l->id = ix;
    char file[360];
    for (U i = 0; i < 5; i++)
        l->part[i] = 0;
    U any = 0;
    for (U t = 0; t < 5; t++) {
        if (wp == PALICO && t != 0 && t != 4)
            continue;
        file[0] = 0;
        append(file, sizeof(file), dir);
        append(file, sizeof(file), rel);
        if (!wp && !append(file, sizeof(file), parts[t]))
            continue;
        if (wp == PALICO && !append(file, sizeof(file), t == 0 ? "b.arc" : "h.arc"))
            continue;
        l->part[t] = add_file(file, ix, t);
        if (l->part[t])
            any++;
        if (wp && wp != PALICO)
            break;
    }
    if (!any)
        return;
    if (!wp && !l->part[4] && any < 2)
        LOG("single part look %u", ix);
    const char *name = dir + sizeof(ROOT) - 1;
    char raw[256];
    U j = 0;
    while (name[j] && name[j] != '/') {
        raw[j] = name[j];
        j++;
    }
    raw[j] = 0;
    char txt[320] = ROOT;
    append(txt, 320, raw);
    append(txt, 320, "/name.txt");
    U f = igImFileOpen(txt, "rb");
    if (f) {
        U sz = igImFileGetSize(f);
        if (sz > 0 && sz <= 56 && igImFileRead(txt, sz, 1, f) == 1) {
            txt[sz] = 0;
            U k = prefix(txt, "\xef\xbb\xbf") ? 3 : 0;
            for (U r = k; r < sz; r++)
                if ((Byte)txt[r] < 32)
                    txt[r] = 0;
            if (txt[k])
                cp(raw, txt + k, length(txt + k) + 1);
        }
        igImFileClose(f);
    }
    display(l->name, raw);
    // Both source variants are selectable regardless of the hunter's sex.
    // Keep the path-based ID unchanged for existing choices and expressions.
    if (!wp)
        append(l->name, sizeof(l->name), prefix(rel, "arc/player/com/m/") ? " [男]" : " [女]");
    for (U i = 1; i < ix; i++)
        if (wp == looks[i].weapon && equal(l->name, looks[i].name)) {
            char num[5] = " 000";
            digits(num + 1, ix);
            append(l->name, sizeof(l->name), num);
            break;
        }
    count++;
    LOG("look %u %s weapon=%u parts=%u id=%x", ix, l->name, wp, any, l->id);
}
static bool scan_outfit(const char *dir) {
    if (length(dir) > 255)
        return false;
    U start = count;
    char path[360];
    U len = length(dir);
    cp(path, dir, len + 1);
    static const char *sub[] = {"arc/player/com/f/", "arc/player/com/m/", "arc/weapon/", "arc/otomo/mod/"};
    U (*open_dir)(U *, char *, U) = (void *)GU(0x13f0478);
    U (*read_dir)(int64_t *, DirItem *, U, int64_t) = (void *)GU(0x13f0490);
    void (*close_dir)(U) = (void *)GU(0x13f03e8);
    static DirItem entry[2];
    for (U g = 0; g < 4; g++) {
        U h;
        path[len] = 0;
        append(path, 360, sub[g]);
        U pos = length(path);
        if (open_dir(&h, path, 3))
            continue;
        int64_t num = 0;
        while (count < CAP && !read_dir(&num, entry, h, 1) && num == 1) {
            char *n = entry[0].name;
            n[769] = 0;
            if (entry[0].kind || length(n) != 3)
                continue;
            path[pos] = 0;
            append(path, 360, n);
            append(path, 360, "/");
            if (g == 3) {
                if ((U)(n[0]-'0') < 10 && (U)(n[1]-'0') < 10 && (U)(n[2]-'0') < 10)
                    add_look(dir, path + len, PALICO);
                continue;
            }
            if (g < 2) {
                add_look(dir, path + len, 0);
                continue;
            }
            if (n[0] != 'w' || (U)(n[1] - '0') > 1 || (U)(n[2] - '0') > 9)
                continue;
            U w = (n[1] - '0') * 10 + n[2] - '0';
            if (w > 14 || w == 5)
                continue;
            U subdir;
            if (open_dir(&subdir, path, 3))
                continue;
            U end = length(path);
            while (count < CAP && !read_dir(&num, entry + 1, subdir, 1) && num == 1) {
                entry[1].name[769] = 0;
                if (entry[1].kind && ends(entry[1].name, ".arc") &&
                    !(w == 13 && entry[1].name[0] == 'g')) {
                    path[end] = 0;
                    if (append(path, 360, entry[1].name))
                        add_look(dir, path + len, w + 1);
                }
            }
            close_dir(subdir);
        }
        close_dir(h);
    }
    return count != start;
}
