static uint16_t codepage[126 * 191];

static void init_text(void) {
    unsigned f = igImFileOpen("app:/nativeNX/wardrobe/cp936.bin", "rb");
    if (f) {
        igImFileRead(codepage, sizeof(codepage), 1, f);
        igImFileClose(f);
    }
}
static bool utf8(const uint8_t *s) {
    while (*s) {
        unsigned v = *s++;
        if (v < 128)
            continue;
        if (v < 194 || v > 244)
            return false;
        for (unsigned n = v < 224 ? 1 : v < 240 ? 2 : 3; n; n--)
            if ((*s++ & 192) != 128)
                return false;
    }
    return true;
}
static const char *display(char *dst, const char *src) {
    const uint8_t *s = (const uint8_t *)src;
    unsigned n = 0;
    bool valid = utf8(s);
    while (*s && n < 58) {
        if (n && (*s == '_' || *s == ' ' || (s[0] == 'm' && s[1] == 'o' && s[2] == 'd')))
            break;
        unsigned v = *s++;
        if (v < 128) {
            dst[n++] = v;
            continue;
        }
        if (valid) {
            dst[n++] = v;
            while ((*s & 192) == 128)
                dst[n++] = *s++;
            continue;
        }
        unsigned b = *s;
        if (v < 129 || v > 254 || b < 64 || b > 254) {
            dst[n++] = '?';
            continue;
        }
        v = codepage[(v - 129) * 191 + b - 64];
        s++;
        if (!v) {
            dst[n++] = '?';
            continue;
        }
        if (v >= 2048) {
            dst[n++] = 224 | (v >> 12);
            dst[n++] = 128 | ((v >> 6) & 63);
        } else
            dst[n++] = 192 | (v >> 6);
        dst[n++] = 128 | (v & 63);
    }
    dst[n] = 0;
    return dst;
}

static bool source_file(U ix, char *out, const char *file) {
    out[0] = 0;
    return append(out, 512, looks[ix].dir) && append(out, 512, file + 1);
}
// Read only the constant data from workflow expressions. No embedded plugin is run.
// A section is 68 bytes, followed by sorted 12-byte coordinate changes.

static unsigned used;
static void parse_expression(unsigned ix, const uint32_t *temp, unsigned size) {
    if (temp[4] != 0x304f524e || temp[10] >= size || temp[11] > size - temp[10] || (temp[10] & 3))
        return;
    const uint8_t *data = (void *)temp;
    unsigned start = temp[10], end = start + temp[11], sig = 0;
    for (unsigned pos = start + 16; pos + 104 < end && pos < start + 8192; pos += 4) {
        if (!temp[pos / 4] && prefix((const char *)data + pos - 16, "al %s (%u ms)")) {
            sig = pos;
            break;
        }
    }
    if (!sig)
        return;
    unsigned best = 0, ns = 0;
    for (unsigned count = 1; count <= 64 && sig + count * 68 + 12 <= end; count++) {
        unsigned off = sig + 68 * count;
        struct Section *ss = (void *)(data + sig);
        if (ss[count - 1].offset >= 8388608 ||
            (count > 1 && ss[count - 1].offset <= ss[count - 2].offset))
            break;
        struct Delta *delta = (void *)(data + off);
        unsigned k = 0;
        while (k < (end - off) / 12) {
            unsigned q = delta[k].offset;
            if (q >= 8388608 || q % 28 > 4 || (q & 1) || (k && q <= delta[k - 1].offset) ||
                (delta[k].from == delta[k].to && delta[k].from == delta[k].voice) ||
                data[off + 12 * k + 10] || data[off + 12 * k + 11])
                break;
            k++;
        }
        if (k > best) {
            best = k;
            ns = count;
        }
    }
    unsigned len = ns * 68 + best * 12;
    if (best < 3 || len > BLOB_BYTES - used)
        return;
    uint8_t *p = malloc(len);
    if (!p) {
        LOG("expression allocation failed bytes=%u", len);
        return;
    }
    for (unsigned i = 0; i < len; i++)
        p[i] = data[sig + i];
    used += len;
    models[nmodels++] = (struct Model){8388608, ns, best, (void *)p, (void *)(p + ns * 68), false};
    LOG("expression index=%u sections=%u changes=%u", ix, ns, best);
}

static void import_expression(unsigned ix) {
    char path[512];
    if (!source_file(ix, path, "/plugins/hunter_expression.nro") || nmodels >= 200)
        return;
    unsigned f = igImFileOpen(path, "rb");
    if (!f)
        return;
    uint64_t size = igImFileGetSize(f);
    if (size >= 128 && size <= 4u * 1024 * 1024) {
        uint32_t *temp = malloc((U)size);
        if (temp) {
            // Keep file reads inside a fixed plugin buffer, including on hosts
            // that restrict ImGui I/O destinations. This runs only at startup.
            static uint32_t stage[16384];
            U copied = 0;
            while (copied < size) {
                U bytes = (U)size - copied;
                if (bytes > sizeof(stage))
                    bytes = sizeof(stage);
                if (igImFileRead(stage, bytes, 1, f) != 1)
                    break;
                cp((Byte *)temp + copied, stage, bytes);
                copied += bytes;
            }
            if (copied == size)
                parse_expression(ix, temp, (U)size);
            free(temp);
        } else
            LOG("expression scratch unavailable bytes=%u", (U)size);
    }
    igImFileClose(f);
}

static void load_models(void) {
    for (U i = 1; i <= count; i++)
        // Female and male variants in one folder share the same expression file.
        if (!looks[i].weapon && owner[i] == i)
            import_expression(i);
    LOG("expression models=%u bytes=%u", nmodels, used);
}
