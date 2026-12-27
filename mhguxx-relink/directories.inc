// Enumerate and sort one directory at a time. No recursion limit on
// user categories. Reparse points never enter the pending list.
typedef struct { char *name; bool folder; } Child;
typedef struct { Child *items; U n,pos; } Listing;
static int by_name(const void *a,const void *b){
    return strcmp(((const Child*)a)->name,((const Child*)b)->name);
}
static bool add_child(Listing *list,U *capacity,char *name,bool folder){
    if(!name)return false;
    if(list->n==*capacity){
        U next=*capacity?*capacity*2:16;
        Child *items=realloc(list->items,next*sizeof *items);
        if(!items){free(name);return false;}
        *capacity=next;list->items=items;
    }
    list->items[list->n++]=(Child){name,folder};
    return true;
}
static Listing children(const char *path){
    Listing list={0};
    U capacity=0;
#ifdef _WIN32
    wchar_t *pattern=full_path(path,"*");
    if(!pattern)return list;
    WIN32_FIND_DATAW d;
    HANDLE h=FindFirstFileW(pattern,&d);
    free(pattern);
    if(h==INVALID_HANDLE_VALUE)return list;
    do{
        if(!wcscmp(d.cFileName,L".") || !wcscmp(d.cFileName,L"..") ||
           (d.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))continue;
        if(!add_child(&list,&capacity,narrow(d.cFileName,CP_UTF8),
                      !!(d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)))break;
    }while(FindNextFileW(h,&d));
    FindClose(h);
#else
    DIR *dir=opendir(path);
    if(!dir)return list;
    struct dirent *entry;
    while((entry=readdir(dir))!=NULL){
        const char *name=entry->d_name;
        if(!strcmp(name,".") || !strcmp(name,".."))continue;
        struct stat info;
        if(fstatat(dirfd(dir),name,&info,AT_SYMLINK_NOFOLLOW))continue;
        if(!S_ISDIR(info.st_mode) && !S_ISREG(info.st_mode))continue;
        if(!add_child(&list,&capacity,strdup(name),S_ISDIR(info.st_mode)))break;
    }
    closedir(dir);
#endif
    if(list.n>1)qsort(list.items,list.n,sizeof(Child),by_name);
    return list;
}
static void release_list(Listing list){
    for(U i=0;i<list.n;i++)free(list.items[i].name);
    free(list.items);
}
static Listing dirs[128];
static U open_dir(U *out,char *path,U flags){
    (void)flags;
    char *real=package_path(path);
    if(!real)return 1;
    Listing ls=children(real);free(real);
    if(!ls.n){release_list(ls);return 1;}
    for(U j=0;j<128;j++)if(!dirs[j].n){dirs[j]=ls;*out=j;return 0;}
    release_list(ls);return 1;
}
static void close_dir(U h){release_list(dirs[h]);dirs[h]=(Listing){0};}
static U read_dir(int64_t *num,DirItem *item,U h,int64_t n){
    Listing *d=dirs+h;
    *num=0;
    if(n!=1 || d->pos==d->n)return 0;
    Child c=d->items[d->pos++];
    if(strlen(c.name)>=sizeof item->name)return 1;
    strcpy(item->name,c.name);
    item->kind=!c.folder;*num=1;return 0;
}
typedef struct { uint64_t inode; U volume,relative,leaf,resource,id,spare; } Identity;
static Identity *identities;
static size_t identity_capacity;
static U (*old_keys)[4];
static size_t key_capacity;
static void legacy_id(U ix,const char *relative,const char *rel,U slot){
    char *s=concat(ROOT,relative);
    if(!s)return;
    old_keys[ix][slot]=crc(s)^crc(rel);
#ifdef _WIN32
    wchar_t *u=wide(s,CP_UTF8);
    if(u){
        char *gb=narrow(u,936);
        if(gb){old_keys[ix][slot+1]=crc(gb)^crc(rel);free(gb);}
        free(u);
    }
#endif
    free(s);
}
static bool legacy_match(U ix,U key){
    if(identities[ix].spare==key)return true;
    for(U j=0;j<4;j++)if(old_keys[ix][j]==key)return true;
    return false;
}
static void short_name(char *out,const char *src,U max){
    size_t n=strlen(src);
    if(n>max){n=max;while(((Byte)src[n]&192)==128)n--;}
    memcpy(out,src,n);out[n]=0;
}
static void identify(U ix,const char *dir,const char *rel){
    Package p=packs[pack_index(dir)];
    Look *l=looks+ix;
    l->category=p.category;
    char idpath[128],tag[66]={0};
    snprintf(idpath,sizeof idpath,"%swardrobe_id.txt",dir);
    U hf=igImFileOpen(idpath,"rb");
    if(hf){
        uint64_t n=igImFileGetSize(hf);
        if(n>0 && n<sizeof tag && igImFileRead(tag,(U)n,1,hf)==1 && !memchr(tag,0,n)){
            while(n && (tag[n-1]=='\n' || tag[n-1]=='\r'))tag[--n]=0;
            if(n && n<sizeof l->tag && strspn(tag,"abcdefghijklmnopqrstuvwxyz0123456789-_.")==n)
                memcpy(l->tag,tag,n+1);
        }
        if(!l->tag[0])LOG("invalid wardrobe_id.txt at index=%u",ix);
        igImFileClose(hf);
    }
    short_name(l->name,p.leaf,768);
    legacy_id(ix,p.relative,rel,0);
    legacy_id(ix,p.relative+(*p.category?strlen(p.category)+1:0),rel,2);
    identities[ix]=(Identity){p.inode,p.volume,crc(p.relative),crc(p.leaf),crc(rel)};
    char *folder=concat(p.category,*p.category?"/":"");
    char *at=folder?concat(folder,p.leaf):NULL;
    char *leaf=at?concat(at,"/name.txt"):NULL;
    char *name=leaf?concat(library_path,leaf):NULL;
    free(folder);free(at);free(leaf);
    if(!name)return;
    FILE *f=open_host_file(name);free(name);
    if(!f)return;
    char txt[1024]={0};
    if(fgets(txt,sizeof txt,f)){
        txt[strcspn(txt,"\r\n")]=0;
        const char *v=txt+(prefix(txt,"\xef\xbb\xbf")?3:0);
        if(*v){
#ifdef _WIN32
            wchar_t *u=wide(v,CP_UTF8);
            if(!u)u=wide(v,936);
            if(u){
                char *s=narrow(u,CP_UTF8);
                if(s){short_name(l->name,s,768);free(s);}
                free(u);
            }
#else
            short_name(l->name,v,768);
#endif
        }
    }
    fclose(f);
}

