// Private file handles never hold 64-bit host pointers in a guest word.
// An unclaimed path is forwarded unchanged to the game's own file service.
enum { PASS=~0u, FILE_TAG=0x68470000u, NATIVE_HANDLES=256 };
typedef struct { void *rom; uint64_t size,pos; U in_use; bool mapped; } LocalFile;
static LocalFile handles[NATIVE_HANDLES];
static bool our_file(U h){return h-FILE_TAG<NATIVE_HANDLES;}
typedef struct {
    const char *path,*category,*leaf,*relative;
    uint64_t inode;
    U volume;
} Package;
static Package packs[CAP+1];
static U npacks;
static const char *library_path;
static wchar_t *wide(const char *src,U encoding){
    int n=MultiByteToWideChar(encoding,MB_ERR_INVALID_CHARS,src,-1,NULL,0);
    if(!n || n>32760)return NULL;
    wchar_t *v=malloc(n*sizeof *v);
    if(v)MultiByteToWideChar(encoding,MB_ERR_INVALID_CHARS,src,-1,v,n);
    return v;
}
static char *narrow(const wchar_t *src,U encoding){
    BOOL bad=0,*flag=encoding==CP_UTF8?NULL:&bad;
    int n=WideCharToMultiByte(encoding,0,src,-1,NULL,0,NULL,flag);
    if(!n || bad)return NULL;
    char *v=malloc(n);
    if(v)WideCharToMultiByte(encoding,0,src,-1,v,n,NULL,flag);
    return v;
}
static char *concat(const char *a,const char *b){
    size_t m=strlen(a),n=strlen(b);
    char *dst=malloc(m+n+1);
    if(dst){memcpy(dst,a,m);memcpy(dst+m,b,n+1);}
    return dst;
}
static wchar_t *full_path(const char *a,const char *b){
    char *joined=concat(a,b);
    if(!joined)return NULL;
    for(char *p=joined;*p;p++)if(*p=='/')*p='\\';
    wchar_t *r=wide(joined,CP_UTF8);
    free(joined);return r;
}
static bool root_path(void){
    HMODULE m=NULL;
    wchar_t path[2048];
    if(!GetModuleHandleExW(6,(const wchar_t*)&root_path,&m))return false;
    U n=GetModuleFileNameW(m,path,2048);
    if(!n||n>1950)return false;
    wchar_t *p=wcsrchr(path,'\\');
    if(!p)return false;
    wcscpy(p+1,L"mods");
    CreateDirectoryW(path,NULL);
    wcscat(path,L"\\");
    char *utf=narrow(path,CP_UTF8);
    if(!utf)return false;
    if(!strncmp(utf,"\\\\?\\",4))library_path=utf;
    else {
        library_path=!strncmp(utf,"\\\\",2)?concat("\\\\?\\UNC\\",utf+2):concat("\\\\?\\",utf);
        free(utf);
    }
    return library_path!=NULL;
}
static U pack_index(const char *path){
    if(!prefix(path,ROOT))return 0;
    const char *s=path+strlen(ROOT);
    if(strlen(s)<4 || s[3]!='/')return 0;
    U id=0;
    for(U j=0;j<3;j++){
        U d=s[j]-'0';if(d>9)return 0;
        id=id*10+d;
    }
    return id<=npacks?id:0;
}
static wchar_t *package_path(const char *path){
    U i=pack_index(path);
    if(!i)return NULL;
    const char *s=path+strlen(ROOT)+4;
    if(strpbrk(s,"\\:") || strstr(s,"../") || *s=='/')return NULL;
    return full_path(packs[i].path,s);
}
static U open_game(U *out,const char *path,int mode){
    if(mode!=1)return 0x202;
    void *rom=NULL;uint64_t size=0;
    bool mapped=prefix(path,ROOT);
    if(mapped){
        wchar_t *p=package_path(path);
        if(!p)return 0x202;
        HANDLE file=CreateFileW(p,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,NULL,
                                OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
        free(p);
        if(file==INVALID_HANDLE_VALUE)return 0x202;
        LARGE_INTEGER bytes;
        if(GetFileSizeEx(file,&bytes) && bytes.QuadPart>0 && bytes.QuadPart<=512ll*1024*1024){
            size=bytes.QuadPart;
            HANDLE view=CreateFileMappingW(file,NULL,PAGE_READONLY,0,0,NULL);
            if(view){rom=MapViewOfFile(view,FILE_MAP_READ,0,0,0);CloseHandle(view);}
        }
        CloseHandle(file);
        if(!rom)return 0x202;
    }else{
        int bytes=0;
        if(!rm.romfs_exists(api,path) || rm.romfs_read(api,path,&rom,&bytes,64<<20))return 0x202;
        size=bytes;
    }
    for(U j=0;j<NATIVE_HANDLES;j++){
        LocalFile *s=handles+j;
        if(__atomic_exchange_n(&s->in_use,1,__ATOMIC_ACQUIRE))continue;
        s->mapped=mapped;s->rom=rom;s->size=size;s->pos=0;
        *out=FILE_TAG+j;return 0;
    }
    if(mapped)UnmapViewOfFile(rom);else rm.asset_free(rom);
    return 0x202;
}
static void close_game(U h){
    if(!our_file(h))return;
    LocalFile *s=handles+(h-FILE_TAG);
    if(s->rom){if(s->mapped)UnmapViewOfFile(s->rom);else rm.asset_free(s->rom);}
    s->rom=NULL;
    __atomic_store_n(&s->in_use,0,__ATOMIC_RELEASE);
}
static U size_game(uint64_t *out,U h){
    if(!our_file(h))return 0x202;
    *out=handles[h-FILE_TAG].size;return 0;
}
static U read_game(U *got,U h,uint64_t offset,void *buf,U n){
    if(!our_file(h))return 0x202;
    LocalFile *s=handles+(h-FILE_TAG);
    *got=0;
    if(offset>=s->size)return 0;
    if(n>s->size-offset)n=s->size-offset;
    if(s->rom)memcpy(buf,(Byte*)s->rom+offset,n);
    else return 0x202;
    *got=n;return 0;
}
static U kind_game(U *out,const char *s){
    wchar_t *path=package_path(s);
    if(!path)return PASS;
    DWORD flags=GetFileAttributesW(path);
    free(path);
    if(flags==INVALID_FILE_ATTRIBUTES)return PASS;
    *out=!(flags&FILE_ATTRIBUTE_DIRECTORY);return 0;
}
static U igImFileOpen(const char *path,const char *mode){
    (void)mode;U h;return open_game(&h,path,1)?0:h;
}
static uint64_t igImFileGetSize(U h){return handles[h-FILE_TAG].size;}
static U igImFileRead(void *to,U size,U n,U h){
    LocalFile *s=handles+(h-FILE_TAG);
    if((uint64_t)size*n>s->size-s->pos)return 0;
    memcpy(to,(Byte*)s->rom+s->pos,size*n);s->pos+=size*n;return n;
}
#define igImFileClose close_game

