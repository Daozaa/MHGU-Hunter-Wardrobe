static void index_files(void);
enum { HWI1 = 0x31495748, HWI2 = 0x32495748 };
typedef struct { ConfigHeader header; U n; Identity ids[]; } Registry;
static bool registry_format(const ConfigHeader *header, unsigned size) {
    if (size < sizeof(Registry)) return false;
    const Registry *r = (const Registry *)header;
    size_t used = sizeof(Registry) + (size_t)r->n * sizeof(Identity);
    if (header->magic == HWI1) return size == sizeof(Registry) + 600*sizeof(Identity) && used <= size;
    return header->magic == HWI2 && size == used;
}
static const char *const registry_paths[]={"library_a.bin","library_b.bin"};
static bool same_key(Identity a,Identity b,U pass){
    if(a.resource!=b.resource)return false;
    if(!pass)return a.inode && a.volume==b.volume && a.inode==b.inode;
    if(pass==1)return a.relative==b.relative;
    return a.leaf==b.leaf;
}
static bool in_use(U key, const Registry *registry){
    if(!key)return true;
    for(U i=1;i<=count;i++)if(identities[i].id==key)return true;
    for(U i=0;registry && i<registry->n;i++)if(registry->ids[i].id==key)return true;
    return false;
}
static bool assign_ids(void){
    Registry *registry = (Registry *)record_load(registry_paths, registry_format);
    U previous = registry ? registry->n : 0;
    size_t max_size = sizeof(Registry) + ((size_t)count + previous)*sizeof(Identity);
    Registry *next = max_size <= UINT32_MAX ? calloc(1, max_size) : NULL;
    bool *taken = calloc(previous ? previous : 1, sizeof *taken);
    if (!next || !taken) {
        free(next); free(taken); disk_free(registry);
        return false;
    }
    if (registry) next->header = registry->header;
    // Match stable directory identities first, even if someone copied the
    // same skin into its original location. Never guess between duplicates.
    for(U pass=0;pass<3;pass++)for(U i=1;i<=count;i++){
        Identity *id=identities+i;
        if(id->id)continue;
        U j=0,found=0;
        for(U k=0;k<previous;k++)if(!taken[k]&&same_key(*id,registry->ids[k],pass)){j=k;found++;}
        if(found!=1)continue;
        if(pass==2)for(U k=1;k<=count;k++)if(i!=k && !identities[k].id && same_key(*id,identities[k],pass))found++;
        if(found==1){id->id=registry->ids[j].id;id->spare=registry->ids[j].spare;taken[j]=true;}
    }
    for(U i=1;i<=count;i++){
        Identity *id=identities+i;
        if(!id->id){
            U key=old_keys[i][0];
            while(in_use(key,registry))key=key*1664525u+1013904223u;
            id->id=key;
        }
        looks[i].id=id->id;
        if(!id->spare)id->spare=old_keys[i][1];
        next->ids[next->n++]=*id;
        LOG("library %03u key=%08x type=%u category=%s name=%s",i,id->id,looks[i].weapon,looks[i].category,looks[i].name);
    }
    for(U j=0;j<previous;j++)
        if(!taken[j])next->ids[next->n++]=registry->ids[j];
    size_t bytes = (size_t)next->n * sizeof(Identity);
    bool changed = !registry || next->n != previous || memcmp(next->ids, registry->ids, bytes);
    if (changed && count && !record_commit(registry_paths,&next->header,(U)(sizeof *next+bytes),HWI2))
        LOG("Could not persist library IDs");
    free(next); free(taken); disk_free(registry);
    return true;
}
static void candidate(const char *relative){
    if (npacks >= UINT32_MAX-1) { truncated = true; return; }
    Package *grown = catalog_grow(packs, &pack_capacity, (size_t)npacks+2, sizeof *packs);
    if (!grown) return;
    packs = grown;
    char *folder=strdup(relative);
    if(!folder)return;
    folder[strlen(folder)-1]=0;
    char *nx=strrchr(folder,'/');
    if(nx && !strcasecmp(nx+1,"nativeNX")){
        *nx=0;
        char *rom=strrchr(folder,'/');
        if(rom && !strcasecmp(rom+1,"romfs"))*rom=0;
    }
    char *root=concat(library_path,relative);
    char *leaf=strrchr(folder,'/');
    if(leaf)*leaf++=0;
    else leaf=folder;
    if(!root){free(folder);return;}
    Package *p=&packs[++npacks];
    *p=(Package){root,leaf==folder?"":folder,leaf,strdup(relative)};
    host_identity(root,p);
    char dir[sizeof looks[0].dir];
    snprintf(dir, sizeof dir, ROOT "%03u/", npacks);
    if(!p->relative || !scan_outfit(dir)){
        npacks--;free(root);free(folder);free((void*)p->relative);
    }
}
static bool scan(bool staging){
    if(!library_path && !root_path())return true;
    typedef struct Pending {char *relative;struct Pending *next;} Pending;
    Pending *stack=malloc(sizeof *stack);
    if(!stack)return false;
    *stack=(Pending){strdup(""),NULL};
    while(stack){
        Pending *node=stack;stack=node->next;
        char *rel=node->relative;free(node);
        if(!rel)continue;
        char *abs=concat(library_path,rel);
        if(!abs){truncated=true;free(rel);continue;}
        Listing ls=children(abs);free(abs);
        for(U j=ls.n;j;j--){
            Child child=ls.items[j-1];
            if(!child.folder)continue;
            if(!strcasecmp(child.name,"arc") && *rel){
                if(staging)stage_folder(rel);else candidate(rel);
                continue;
            }
            if(!strcasecmp(child.name,".git"))continue;
            char *path=concat(rel,child.name);
            char *full=path?concat(path,"/"):NULL;free(path);
            Pending *next=malloc(sizeof *next);
            if(!next){free(full);continue;}
            *next=(Pending){full,stack};stack=next;
        }
        release_list(ls);free(rel);
    }
    if(staging)return true;
    if (!assign_ids()) return false;
    LOG("catalog looks=%u files=%u bytes=%zu paths=%zu packages=%u",count,nfiles,cursor,path_bytes,npacks);
    return true;
}

