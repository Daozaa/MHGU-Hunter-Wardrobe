static U total_scanned;
static bool truncated;
static void index_files(void);
typedef struct { ConfigHeader header; U n; Identity ids[CAP*3]; } Registry;
static Registry registry,verify_registry;
static const char *const registry_paths[]={"library_a.bin","library_b.bin"};
static bool same_key(Identity a,Identity b,U pass){
    if(a.resource!=b.resource)return false;
    if(!pass)return a.inode && a.volume==b.volume && a.inode==b.inode;
    if(pass==1)return a.relative==b.relative;
    return a.leaf==b.leaf;
}
static bool in_use(U key){
    if(!key)return true;
    for(U i=1;i<=count;i++)if(identities[i].id==key)return true;
    for(U i=0;i<registry.n;i++)if(registry.ids[i].id==key)return true;
    return false;
}
static void assign_ids(void){
    const U magic=0x31495748;
    bool loaded=record_load(registry_paths,&registry.header,&verify_registry.header,sizeof registry,magic);
    if(!loaded || registry.n>CAP*3)registry=(Registry){0};
    bool taken[CAP*3]={0};
    // Match stable directory identities first, even if someone copied the
    // same skin into its original location. Never guess between duplicates.
    for(U pass=0;pass<3;pass++)for(U i=1;i<=count;i++){
        Identity *id=identities+i;
        if(id->id)continue;
        U j=0,found=0;
        for(U k=0;k<registry.n;k++)if(!taken[k]&&same_key(*id,registry.ids[k],pass)){j=k;found++;}
        if(found!=1)continue;
        if(pass==2)for(U k=1;k<=count;k++)if(i!=k && !identities[k].id && same_key(*id,identities[k],pass))found++;
        if(found==1){id->id=registry.ids[j].id;id->spare=registry.ids[j].spare;taken[j]=true;}
    }
    bool changed=!loaded;
    Registry next={.header=registry.header};
    for(U i=1;i<=count;i++){
        Identity *id=identities+i;
        if(!id->id){
            U key=old_keys[i][0];
            while(in_use(key))key=key*1664525u+1013904223u;
            id->id=key;
        }
        looks[i].id=id->id;
        if(!id->spare)id->spare=old_keys[i][1];
        next.ids[next.n++]=*id;
        LOG("library %03u key=%08x type=%u category=%s name=%s",i,id->id,looks[i].weapon,looks[i].category,looks[i].name);
    }
    for(U j=0;j<registry.n && next.n<CAP*3;j++)
        if(!taken[j])next.ids[next.n++]=registry.ids[j];
    changed|=next.n!=registry.n || memcmp(next.ids,registry.ids,sizeof next.ids)!=0;
    if(changed && count && !record_commit(registry_paths,&next.header,&verify_registry.header,sizeof next,magic))
        LOG("Could not persist library IDs");
}
static void candidate(const char *relative){
    if(npacks>=CAP || count>=CAP || nfiles>=LIMIT){truncated=true;return;}
    char *folder=strdup(relative);
    if(!folder)return;
    folder[strlen(folder)-1]=0;
    char *nx=strrchr(folder,'/');
    if(nx && !_stricmp(nx+1,"nativeNX")){
        *nx=0;
        char *rom=strrchr(folder,'/');
        if(rom && !_stricmp(rom+1,"romfs"))*rom=0;
    }
    char *root=concat(library_path,relative);
    char *leaf=strrchr(folder,'/');
    if(leaf)*leaf++=0;
    else leaf=folder;
    if(!root){free(folder);return;}
    Package *p=&packs[++npacks];
    *p=(Package){root,leaf==folder?"":folder,leaf,strdup(relative)};
    // Extended Windows paths do not normalize a trailing "\.".
    wchar_t *path=full_path(root,"");
    if(path){
        size_t size=wcslen(path);
        if(size && path[size-1]=='\\')path[size-1]=0;
        HANDLE h=CreateFileW(path,FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                             NULL,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS,NULL);
        if(h!=INVALID_HANDLE_VALUE){
            BY_HANDLE_FILE_INFORMATION info;
            if(GetFileInformationByHandle(h,&info)){
                p->volume=info.dwVolumeSerialNumber;
                p->inode=((uint64_t)info.nFileIndexHigh<<32)|info.nFileIndexLow;
            }
            CloseHandle(h);
        }
        free(path);
    }
    char dir[]=ROOT "000/";
    digits(dir+strlen(ROOT),npacks);
    if(!p->relative || !scan_outfit(dir)){
        npacks--;free(root);free(folder);free((void*)p->relative);
    }
}
static void scan(bool staging){
    if(!library_path && !root_path())return;
    typedef struct Pending {char *relative;struct Pending *next;} Pending;
    Pending *stack=malloc(sizeof *stack);
    if(!stack)return;
    *stack=(Pending){strdup(""),NULL};
    while(stack){
        Pending *node=stack;stack=node->next;
        char *rel=node->relative;free(node);
        if(!rel)continue;
        char *abs=concat(library_path,rel);
        if(!abs){free(rel);continue;}
        Listing ls=children(abs);free(abs);
        for(U j=ls.n;j;j--){
            Child child=ls.items[j-1];
            if(!child.folder)continue;
            if(!_stricmp(child.name,"arc") && *rel){
                if(staging)stage_folder(rel);else candidate(rel);
                continue;
            }
            if(!_stricmp(child.name,".git"))continue;
            char *path=concat(rel,child.name);
            char *full=path?concat(path,"/"):NULL;free(path);
            Pending *next=malloc(sizeof *next);
            if(!next){free(full);continue;}
            *next=(Pending){full,stack};stack=next;
        }
        release_list(ls);free(rel);
    }
    if(staging)return;
    assign_ids();
    index_files();
    LOG("catalog looks=%u files=%u bytes=%u paths=%u packages=%u",count,nfiles,cursor,path_bytes,npacks);
}

