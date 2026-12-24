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
    // Both workflow builds put the shape tables after their last log/slider
    // string. Eye-only builds compile out all voice code and strings.
    static const char label[] = "MHGU Hunter Expressions";
    static const char blink[] = "[Expression] Auto blink";
    static const char voice[] = "[Expression] Attack vocal %s (%u ms)";
    static const char slider[] = "%d / 4";
    bool named = false, automatic = false;
    for (unsigned pos = start; pos + 104 <= end && pos < start + 8192; pos++) {
        const uint8_t *p = data + pos;
        if (!memcmp(p,label,sizeof label)) named = true;
        if (!memcmp(p,blink,sizeof blink-1)) automatic = true;
        if (!named) continue;
        unsigned n = !memcmp(p,voice,sizeof voice) ? sizeof voice :
                     !memcmp(p,slider,sizeof slider) ? sizeof slider : 0;
        if (!n) continue;
        unsigned at = (pos+n+3)&~3u;
        if (at+104 <= end && !temp[at/4]) { sig = at; break; }
    }
    if (!sig)
        return;
    unsigned best = 0, ns = 0;
    for (unsigned count = 1; count <= 64 && sig + count * 68 + 12 <= end; count++) {
        unsigned off = sig + 68 * count;
        struct Section *ss = (void *)(data + sig);
        if (ss[count - 1].offset > 8388608-288 || ss[count - 1].offset % 28 ||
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
    memcpy(p, data + sig, len);
    used += len;
    struct Model *m = &models[nmodels++];
    *m = (struct Model){.bytes=8388608, .ns=ns, .nd=best, .s=(void *)p, .d=(void *)(p+ns*68),
                        .all=UINT64_MAX >> (64-ns), .blink=automatic};
    // A GU vertex binding covers the entire tail, even for a mesh that
    // contains no expression vertices. Index the authored mesh ranges once.
    for (unsigned i=0,j=0; i<best; i++) {
        struct Delta *d = &m->d[i];
        while (j+1<ns && d->offset>=m->s[j+1].offset) ++j;
        if (d->to!=d->from) m->channels[j]|=PRIMARY_SHAPE;
        if (d->voice!=d->from) { m->channels[j]|=VOICE_SHAPE; m->voice=true; }
    }
    expression_for[ix] = m;
    LOG("expression index=%u sections=%u changes=%u blink=%u voice=%u", ix, ns, best, m->blink, m->voice);
}

static void import_expression(unsigned ix) {
    char path[512];
    if (!source_file(ix, path, "/plugins/hunter_expression.nro") || nmodels >= CAP)
        return;
    unsigned f = igImFileOpen(path, "rb");
    if (!f)
        return;
    expression_present[ix] = true;
    uint64_t size = igImFileGetSize(f);
    // The local file is already mapped read-only. Retain only validated tables.
    if (size >= 128 && size <= 4u * 1024 * 1024)
        parse_expression(ix, handles[f-FILE_TAG].rom, (U)size);
    if (!expression_for[ix]) LOG("expression data unsupported index=%u",ix);
    igImFileClose(f);
}

static void load_models(void) {
    for (U i = 1; i <= count; i++)
        // Female and male variants in one folder share the same expression file.
        if (!looks[i].weapon && owner[i] == i)
            import_expression(i);
    LOG("expression models=%u bytes=%u", nmodels, used);
}
