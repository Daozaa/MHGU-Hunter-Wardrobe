// Bounded zlib decoder for material tables and compatible split outfits.
typedef struct {
    const Byte *p;
    U bits, end;
    bool bad;
} Bits;
typedef struct {
    unsigned short freq[16], value[288];
    unsigned short fast[512];
} Codes;
static U take(Bits *b, U n) {
    if (b->bits + n > b->end) {
        b->bad = true;
        return 0;
    }
    // At most 16 bits. end excludes the four-byte zlib checksum.
    const Byte *p = b->p + (b->bits >> 3);
    U r = ((p[0] | p[1]<<8 | p[2]<<16) >> (b->bits & 7)) & ((1u<<n)-1);
    b->bits += n;
    return r;
}
static bool build(Codes *t, Byte *sizes, U n, bool fast) {
    U slots = 1, j = 0;
    if (fast) for (U i=0;i<512;i++) t->fast[i]=0;
    for (U b = 1; b < 16; b++) {
        U start = j;
        for (U i = 0; i < n; i++)
            if (sizes[i] == b) {
                if (fast && b<=9) {
                    U value=(1u<<b)-2u*slots+(j-start), rev=0;
                    for (U k=0;k<b;k++) rev=(rev<<1)|((value>>k)&1);
                    for (U k=rev;k<512;k+=1u<<b) t->fast[k]=(i<<4)|b;
                }
                t->value[j++] = i;
            }
        t->freq[b] = j - start;
        slots *= 2;
        if (slots < t->freq[b])
            return false;
        slots -= t->freq[b];
    }
    return true;
}
static U symbol(Bits *b, Codes *t) {
    if (b->end > 65535u*8 && b->bits+9 <= b->end) {
        const Byte *p = b->p + (b->bits >> 3);
        U word=t->fast[((p[0]|p[1]<<8)>>(b->bits&7))&511];
        if (word) {
            b->bits += word&15;
            return word>>4;
        }
    }
    U v = 0, i = 0;
    for (U n = 1; n <= 15; n++) {
        v = v * 2 + take(b, 1);
        if (v < t->freq[n])
            return t->value[i + v];
        v -= t->freq[n];
        i += t->freq[n];
    }
    b->bad = true;
    return 0;
}
static U adler(const Byte *p, U n) {
    U a = 1, b = 0;
    while (n--) {
        a += *p++;
        if (a >= 65521)
            a -= 65521;
        b += a;
        if (b >= 65521)
            b -= 65521;
    }
    return a | (b << 16);
}
static bool unpack(const Byte *in, U size, Byte *out, U len) {
    if (size < 6 || size > 5*1024*1024 || (in[0] & 15) != 8 || in[0] > 120 || in[1] & 32 ||
        ((U)in[0] * 256 + in[1]) % 31)
        return false;
    Bits b = {in, 16, (size - 4) * 8, false};
    bool fast = b.end > 65535u*8;
    U pos = 0, last;
    static Codes lit, dist, cl;
    static Byte seq[320];
    do {
        last = take(&b, 1);
        U mode = take(&b, 2);
        if (mode == 3 || b.bad)
            return false;
        if (!mode) {
            b.bits = (b.bits + 7) & ~7u;
            U n = take(&b, 16);
            if (take(&b, 16) + n != 65535 || n > len - pos)
                return false;
            while (n--)
                out[pos++] = take(&b, 8);
            continue;
        }
        U l = 288, d = 32;
        if (mode == 1) {
            for (U j = 0; j < 320; j++)
                seq[j] = j < 144 ? 8 : j < 256 ? 9 : j < 280 ? 7 : j < 288 ? 8 : 5;
        } else {
            l = 257 + take(&b, 5);
            d = 1 + take(&b, 5);
            U k = 4 + take(&b, 4);
            static const Byte perm[] = {16, 17, 18, 0, 8,  7, 9,  6, 10, 5,
                                        11, 4,  12, 3, 13, 2, 14, 1, 15};
            for (U j = 0; j < 19; j++)
                seq[perm[j]] = j < k ? take(&b, 3) : 0;
            if (!build(&cl, seq, 19, fast))
                return false;
            U i = 0;
            while (i < l + d) {
                U x = symbol(&b, &cl);
                if (b.bad || (!i && x == 16))
                    return false;
                U n = x < 16    ? 1
                      : x == 16 ? 3 + take(&b, 2)
                      : x == 17 ? 3 + take(&b, 3)
                                : 11 + take(&b, 7);
                if (n > l + d - i)
                    return false;
                Byte value = x < 16 ? x : x == 16 ? seq[i - 1] : 0;
                while (n--)
                    seq[i++] = value;
            }
        }
        if (!build(&lit, seq, l, fast) || !build(&dist, seq + l, d, fast))
            return false;
        for (;;) {
            U v = symbol(&b, &lit);
            if (b.bad || v > 285)
                return false;
            if (v == 256)
                break;
            if (pos >= len)
                return false;
            if (v < 256) {
                out[pos++] = v;
                continue;
            }
            static const unsigned short lens[] = {3,  4,  5,  6,   7,   8,   9,   10,  11, 13,
                                                  15, 17, 19, 23,  27,  31,  35,  43,  51, 59,
                                                  67, 83, 99, 115, 131, 163, 195, 227, 258};
            v -= 257;
            U n = lens[v] + take(&b, v < 8 || v == 28 ? 0 : (v >> 2) - 1);
            U h = symbol(&b, &dist);
            if (h > 29)
                return false;
            U e = h < 4 ? 0 : (h >> 1) - 1;
            U back = h < 4 ? h + 1 : 1 + ((2 + (h & 1)) << e) + take(&b, e);
            if (b.bad || back > pos || n > len - pos)
                return false;
            while (n--) {
                out[pos] = out[pos - back];
                pos++;
            }
        }
    } while (!last);
    if (pos != len || b.bad)
        return false;
    U sum = adler(out, len);
    for (U i = 0; i < 4; i++)
        if (in[size - 1 - i] != (Byte)(sum >> (8 * i)))
            return false;
    return true;
}
static void store_zlib(Byte *out, const Byte *data, U len) {
    out[0] = 0x78;
    out[1] = 1;
    out[2] = 1;
    out[3] = len;
    out[4] = len >> 8;
    out[5] = ~len;
    out[6] = ~(len >> 8);
    cp(out + 7, data, len);
    U sum = adler(data, len);
    for (U i = 0; i < 4; i++)
        out[10 + len - i] = sum >> (i * 8);
}
