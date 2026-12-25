// The hunter may be wearing the same outfit with the opposite waist setting.
// Give a joined mesh its own archive and model key. Keep the original tagged
// texture paths so Anime Toon can still find the outfit's maps.
static U variant_file(const char *s) {
    static const char root[]="app:/nativeNX/arc/hr/";
    if (!prefix(s,root)) return 0;
    s+=sizeof root-1;
    U f=0;
    for (U i=0;i<3;i++) {
        if(s[i]<'0'||s[i]>'9')return 0;
        f=f*10+s[i]-'0';
    }
    return f && f<=nfiles && equal(s+3,".arc") ? f : 0;
}
static bool variant_name(char name[64]) {
    U len=(U)strnlen(name,64);
    if(len<6 || len==64 || memcmp(name+len-6,"_HW",3))return false;
    name[len-4]='R';
    return true;
}
static U room_resource(const Archive *a,U type) {
    const Entry *entries=(const Entry *)(a->spans[0].mem+12);
    for(U i=1;i<a->span_count;i++)if(entries[i-1].type==type)return i;
    return 0;
}
// GU CTC v22: header, all group records, then all nodes. Only append
// independent chains on the identical skeleton accepted by join_geometry.
static bool room_chains(const Byte *p,U n,bool used[256]) {
    if(n<60 || LOCAL(p)!=0x435443 || LOCAL(p+4)!=22)return false;
    U groups=LOCAL(p+16),nodes=LOCAL(p+20);
    if(!groups || groups>255 || nodes>255 || n!=60+80*groups+96*nodes)return false;
    U total=0;
    for(U i=0;i<groups;i++){
        U count=LOCAL(p+60+80*i);
        if(!count || count>nodes-total)return false;
        total+=count;
    }
    if(total!=nodes)return false;
    for(U i=0;i<nodes;i++){
        const Byte *node=p+60+80*groups+i*96;
        if(node[1] || node[0]==255 || used[node[0]])return false;
        used[node[0]]=true;
    }
    return true;
}
static Byte *join_room_chains(const Archive *a, U waist, Entry *item) {
    const Archive *b=arcs+waist;
    U sa=room_resource(a,CTC),sb=room_resource(b,CTC);
    if(!sa || !sb)return NULL;
    U na=item->flags&0x1fffffff, nb=((Entry *)(b->spans[0].mem+12))[sb-1].flags&0x1fffffff;
    if(na<60 || nb<60 || na>49152 || nb>49152)return NULL;
    Byte *buf=malloc(2*(na+nb)),*packed=NULL;
    if(!buf)return NULL;
    Byte *other=buf+na,*out=other+nb;
    bool used[256]={0},waist_used[256]={0};
    if(room_decode(a,sa,buf,na) && room_decode(b,sb,other,nb) &&
       room_chains(buf,na,used) && room_chains(other,nb,waist_used) &&
       identical(buf,other,16) && identical(buf+24,other+24,36)){
        U g=LOCAL(buf+16),n=LOCAL(buf+20),total=LOCAL(other+16),h=0,m=0;
        // Exporters can repeat whole chains across parts. Keep the main
        // chain intact and skip any waist group that shares even one node.
        // Compact the accepted nodes in place, preserving their group order.
        cp(out,buf,60+80*g);
        Byte *nodes=other+60+80*total;
        U offset=0;
        for(U i=0;i<total;i++){
            Byte *group=other+60+80*i;
            U count=LOCAL(group);
            bool overlaps=false;
            for(U j=0;j<count;j++)if(used[nodes[96*(offset+j)]])overlaps=true;
            if(!overlaps){
                cp(out+60+80*(g+h),group,80);
                memmove(nodes+96*m,nodes+96*offset,96*count);
                h++;
                m+=count;
            }
            offset+=count;
        }
        U size=na+80*h+96*m;
        if(h && g+h<=255 && n+m<=255 && (packed=malloc(size+16))){
            cp(out+60+80*(g+h),buf+60+80*g,96*n);
            cp(out+60+80*(g+h)+96*n,nodes,96*m);
            LOCAL(out+16)=g+h; LOCAL(out+20)=n+m;
            item->packed=room_pack(packed,out,size);
            item->flags=(item->flags&0xe0000000)|size;
            LOG("housekeeper split CTC groups=%u nodes=%u skipped=%u",g+h,n+m,total-h);
        }
    }
    free(buf);
    return packed;
}
static Archive *open_variant(const char *path) {
    U f=variant_file(path);
    if(!f)return NULL;
    const Archive *a=&arcs[f];
    U waist=looks[a->look].part[WAIST];
    if(a->stock || !waist || a->span_count<2 || !a->spans[0].mem)return NULL;
    U size=a->spans[0].n,n=a->span_count;
    if(size!=12+(n-1)*sizeof(Entry))return NULL;
    RoomStream *r=calloc(1,sizeof(*r)+n*sizeof(Span)+size);
    if(!r)return NULL;
    Byte *hdr=(Byte *)(r->spans+n);
    cp(hdr,a->spans[0].mem,size);
    Entry *e=(Entry *)(hdr+12);
    Archive *v=&r->view;
    v->file=a->file;v->spans=r->spans;
    section(v,0,hdr,size);
    U mesh=mesh_slot(a);
    if(mesh)r->split_mesh=room_split(a,waist,e+mesh-1);
    U chains=room_resource(a,CTC);
    if(r->split_mesh && chains)r->split_chains=join_room_chains(a,waist,e+chains-1);
    for(U i=1;i<n;i++){
        Entry *item=e+i-1;
        if((item->type==MOD || item->type==MRL || item->type==CTC || item->type==CCL ||
            item->type==XFS) && !variant_name(item->name)){
            free_room(v);
            return NULL;
        }
        Byte *mem=a->spans[i].mem;
        if(i==mesh && r->split_mesh)mem=r->split_mesh;
        if(i==chains && r->split_chains)mem=r->split_chains;
        item->offset=v->size;
        section(v,a->spans[i].file,mem,item->packed);
    }
    return v;
}
