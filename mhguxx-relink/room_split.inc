// A housekeeper has one model slot. Fold an exported accessory into the
// main mesh only when both parts use the same skeleton, quantization,
// vertex format, material slots and texture atlas. Keep the source files intact.
static U mesh_slot(const Archive *a) {
    const Entry *e = (const Entry *)(a->spans[0].mem+12);
    for (U i=1; i<a->span_count; ++i) if (e[i-1].type==MOD) return i;
    return 0;
}
static bool identical(const Byte *a,const Byte *b,U n) {
    for (U i=0;i<n;i++) if (a[i]!=b[i]) return false;
    return true;
}
static bool room_atlas(const Archive *a,const Archive *b) {
    const Entry *x=(const Entry *)(a->spans[0].mem+12), *y=(const Entry *)(b->spans[0].mem+12);
    U fa,fb;
    if (open_game(&fa,a->file,1)) return false;
    if (open_game(&fb,b->file,1)) { close_game(fa); return false; }
    bool ok=true;
    U i=1,j=1,matches=0;
    for (;;) {
        while (i<a->span_count && x[i-1].type!=TEX) ++i;
        while (j<b->span_count && y[j-1].type!=TEX) ++j;
        if (i==a->span_count || j==b->span_count) {
            ok = matches && i==a->span_count && j==b->span_count;
            break;
        }
        const Span *s=a->spans+i,*t=b->spans+j;
        U aa,bb;
        if (x[i-1].flags!=y[j-1].flags || s->n<6 || t->n<6 ||
            !read_at(fa,s->file+s->n-4,&aa,4) || !read_at(fb,t->file+t->n-4,&bb,4) || aa!=bb) {
            ok=false;
            break;
        }
        ++matches; ++i; ++j;
    }
    close_game(fa);
    close_game(fb);
    return ok;
}
static bool room_decode(const Archive *a,U slot,Byte *out,U size) {
    const Span *part=a->spans+slot;
    U f;
    if (part->n>size || open_game(&f,a->file,1)) return false;
    Byte *bytes=malloc(part->n);
    bool ok=bytes && read_at(f,part->file,bytes,part->n) && unpack(bytes,part->n,out,size);
    if (bytes) free(bytes);
    close_game(f);
    return ok;
}
#define ROOM16(p) (*(uint16_t *)(p))
static bool valid_geometry(Byte *p,U size) {
    if (size<132 || LOCAL(p)!=0x00444f4d || ROOM16(p+4)!=212 || LOCAL(p+36)!=132 ||
        !ROOM16(p+6) || !ROOM16(p+8) || !ROOM16(p+10) || LOCAL(p+12)>65535 ||
        LOCAL(p+16)>size/2 || LOCAL(p+24)!=28*LOCAL(p+12) || LOCAL(p+28)) return false;
    U meshes=LOCAL(p+48),v=LOCAL(p+52),i=LOCAL(p+56),end=LOCAL(p+60);
    if (v>size || i>size || end>size || end!=i+LOCAL(p+16)*2 || i!=v+LOCAL(p+24) ||
        LOCAL(p+44)<132 || LOCAL(p+44)>meshes || meshes>v ||
        meshes-LOCAL(p+44)!=128u*ROOM16(p+10) || meshes+48u*ROOM16(p+8)>v) return false;
    for (U k=0;k<ROOM16(p+8);k++) {
        Byte *m=p+meshes+k*48;
        if (m[10]!=28 || LOCAL(m+16) || LOCAL(m+32) || LOCAL(m+12)>=LOCAL(p+12) ||
            LOCAL(m+24)>LOCAL(p+16) || LOCAL(m+28)>LOCAL(p+16)-LOCAL(m+24) ||
            ROOM16(m+42)>=LOCAL(p+12) || (ROOM16(m+4)>>12)>=ROOM16(p+10)) return false;
    }
    return true;
}
static U join_geometry(Byte *a,U na,Byte *b,U nb) {
    if (!valid_geometry(a,na) || !valid_geometry(b,nb) || LOCAL(a+12)+LOCAL(b+12)>65535 ||
        LOCAL(a+44)!=LOCAL(b+44) || !identical(a+64,b+64,LOCAL(a+44)-64)) return 0;
    U n=ROOM16(a+8),m=ROOM16(b+8),tex=LOCAL(a+44),mat=ROOM16(a+10);
    U v=LOCAL(a+52),i=LOCAL(a+56),count=LOCAL(a+12),extra=LOCAL(b+24),faces=LOCAL(b+16);
    // The exporter keeps a fixed six-entry mesh table before weight bounds.
    if (n+m>6 || LOCAL(a+128)!=48 || v-LOCAL(a+48)!=7200) return 0;
    for (U j=0;j<m;j++) {
        Byte *src=b+LOCAL(b+48)+j*48;
        U k=ROOM16(src+4)>>12;
        if (k>=mat || !identical(a+tex+128*k,b+tex+128*k,128) || LOCAL(src+20)!=LOCAL(a+LOCAL(a+48)+20)) return 0;
        Byte *dst=a+LOCAL(a+48)+(n+j)*48;
        cp(dst,src,48);
        LOCAL(dst+12)+=count;
        LOCAL(dst+24)+=LOCAL(a+16);
        ROOM16(dst+40)+=count;
        ROOM16(dst+42)+=count;
    }
    U end=LOCAL(a+60),tail=na-end;
    for (U j=end;j>i;j--) a[j-1+extra]=a[j-1];
    cp(a+i,b+LOCAL(b+52),extra);
    for (U j=0;j<faces;j++) {
        U id=ROOM16(b+LOCAL(b+56)+j*2);
        if (id!=65535 && id>=LOCAL(b+12)) return 0;
        ROOM16(a+end+extra+j*2) = id==65535 ? id : id+count;
    }
    ROOM16(a+8)=n+m;
    LOCAL(a+12)+=LOCAL(b+12);
    LOCAL(a+16)+=faces;
    LOCAL(a+24)+=extra;
    LOCAL(a+56)+=extra;
    LOCAL(a+60)+=extra+faces*2;
    for (U j=0;j<tail;j++) a[LOCAL(a+60)+j]=0;
    return LOCAL(a+60)+tail;
}
#undef ROOM16
static U room_pack(Byte *dst,const Byte *src,U len) {
    U sum=adler(src,len),pos=2;
    dst[0]=0x78; dst[1]=1;
    while (len) {
        U n=len>65535 ? 65535 : len;
        dst[pos++]=n==len;
        dst[pos++]=n; dst[pos++]=n>>8;
        dst[pos++]=~n; dst[pos++]=~(n>>8);
        cp(dst+pos,src,n);
        pos+=n; src+=n; len-=n;
    }
    for (U j=0;j<4;j++) dst[pos++]=sum>>(24-j*8);
    return pos;
}
static Byte *room_split(const Archive *a,U waist,Entry *item) {
    if (!waist || a==arcs+waist || arcs[waist].stock || a->stock) return 0;
    Archive *b=arcs+waist;
    U sa=mesh_slot(a),sb=mesh_slot(b);
    if (!sa || !sb) return 0;
    U na=item->flags&0x1fffffff,nb=((Entry *)(b->spans[0].mem+12))[sb-1].flags&0x1fffffff;
    // Do not inflate empty placeholders or load a second permanent mesh.
    if (nb<=65536 || nb>1024*1024 || na>4*1024*1024 || na<nb || !room_atlas(a,b)) return 0;
    static U busy;
    if (__atomic_exchange_n(&busy,1,__ATOMIC_ACQUIRE)) return 0;
    Byte *buf=malloc(na+nb*2),*packed=0;
    if (buf && room_decode(a,sa,buf,na) && room_decode(b,sb,buf+na+nb,nb)) {
        U n=join_geometry(buf,na,buf+na+nb,nb);
        if (n && (packed=malloc(n+6+5*(n/65535+1)))) {
            item->packed=room_pack(packed,buf,n);
            item->flags=(item->flags&0xe0000000)|n;
            LOG("home split part=%u bytes=%u",waist,n);
        }
    }
    if (buf) free(buf);
    __atomic_store_n(&busy,0,__ATOMIC_RELEASE);
    return packed;
}
