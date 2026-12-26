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
#include "filesystem.inc"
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
static char *package_path(const char *path){
    U i=pack_index(path);
    if(!i)return NULL;
    const char *s=path+strlen(ROOT)+4;
    if(strpbrk(s,"\\:") || *s=='/')return NULL;
    for(const char *component=s;*component;){
        size_t n=strcspn(component,"/");
        if(n==2 && component[0]=='.' && component[1]=='.')return NULL;
        component+=n;
        if(*component)component++;
    }
    return concat(packs[i].path,s);
}
static U open_game(U *out,const char *path,int mode){
    if(mode!=1)return 0x202;
    void *rom=NULL;uint64_t size=0;
    bool mapped=prefix(path,ROOT);
    if(mapped){
        char *p=package_path(path);
        if(!p)return 0x202;
        rom=map_host_file(p,&size);
        free(p);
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
    if(mapped)unmap_host_file(rom,size);else rm.asset_free(rom);
    return 0x202;
}
static void close_game(U h){
    if(!our_file(h))return;
    LocalFile *s=handles+(h-FILE_TAG);
    if(s->rom){if(s->mapped)unmap_host_file(s->rom,s->size);else rm.asset_free(s->rom);}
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
    char *path=package_path(s);
    if(!path)return PASS;
    int kind=host_kind(path);
    free(path);
    if(kind==HOST_MISSING)return PASS;
    *out=(U)kind;return 0;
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

