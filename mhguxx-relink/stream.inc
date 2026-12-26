static U fs_previous[5],fs_installed[5];
static const U fs_offsets[]={0x1838280,0x183825c,0x1838258,0x1838268,0x1838278};
static void on_open(Cpu *c){
    U *r=c->r;
    if(r[2]==1 && r[0] && r[1]){
        const char *s=G2H(r[1]);
        if(prefix(s,"app:/nativeNX/")){
            U handle=0,rc=virtual_open(&handle,s,1);
            if(rc!=PASS){
                if(!rc)ST32(r[0],handle);
                r[0]=rc;return;
            }
        }
    }
    dispatch_fn(c,fs_previous[0]);
}
static void on_read(Cpu *c){
    U *r=c->r;
    if(!our_file(r[1])){dispatch_fn(c,fs_previous[1]);return;}
    U got=0,rc=virtual_read(&got,r[1],((uint64_t)r[3]<<32)|r[2],G2H(LD32(r[13])),LD32(r[13]+4));
    if(r[0])ST32(r[0],got);
    r[0]=rc;
}
static void on_size(Cpu *c){
    U *r=c->r;
    if(!our_file(r[1])){dispatch_fn(c,fs_previous[2]);return;}
    uint64_t size=0;
    U rc=virtual_size(&size,r[1]);
    if(r[0])ST64(r[0],size);
    r[0]=rc;
}
static void on_close(Cpu *c){
    if(!our_file(c->r[0])){dispatch_fn(c,fs_previous[3]);return;}
    virtual_close(c->r[0]);c->r[0]=0;
}
static void on_kind(Cpu *c){
    U *r=c->r;
    if(r[0] && r[1]){
        const char *s=G2H(r[1]);
        if(prefix(s,"app:/nativeNX/")){
            U type=0,rc=virtual_kind(&type,s);
            if(rc!=PASS){
                if(!rc)ST32(r[0],type);
                r[0]=rc;return;
            }
        }
    }
    dispatch_fn(c,fs_previous[4]);
}
static bool bind_files(void){
    GuestFn funcs[]={on_open,on_read,on_size,on_close,on_kind};
    for(U i=0;i<5;i++){
        fs_previous[i]=AT(GU(fs_offsets[i]));
        char key[64];snprintf(key,sizeof key,"HunterWardrobe.fs.%u",i);
        fs_installed[i]=register_hle(key,funcs[i]);
        if(!fs_previous[i] || !fs_installed[i])return false;
    }
    for(U i=0;i<5;i++)AT(GU(fs_offsets[i]))=fs_installed[i];
    return true;
}
static void release_files(void){
    for(U i=0;i<5;i++)if(fs_installed[i] && AT(GU(fs_offsets[i]))==fs_installed[i])
        AT(GU(fs_offsets[i]))=fs_previous[i];
}
// Read-only Anime Toon integration. No absolute paths or cross-CRT ownership.
#include <ctype.h>
static U open_sidecar(U id,const char *rel){
    if(!id || id>count || !rel || strlen(rel)>180 ||
       (!(prefix(rel,"anime_toon/normals/") && ends(rel,".atn")) &&
       !(prefix(rel,"anime_toon/masks/") && ends(rel,".atm"))))return 0;
    for(const char *s=rel;*s;s++)if(!isalnum((Byte)*s) && *s!='_' && *s!='/' && *s!='.')return 0;
    if(strstr(rel,".."))return 0;
    char path[256];snprintf(path,sizeof path,"%s%s",looks[id].dir,rel);
    return igImFileOpen(path,"rb");
}
RM_NATIVE_EXPORT int hw_asset_visit_v2(U id,const char *rel,HwVisitFn fn,void *user){
    if(!fn)return -1;
    U h=open_sidecar(id,rel);if(!h)return -1;
    uint64_t n=igImFileGetSize(h);
    int result=n && n<=32u*1024*1024?fn(user,handles[h-FILE_TAG].rom,(U)n):-1;
    close_game(h);return result;
}
RM_NATIVE_EXPORT int hw_asset_read_v1(U id,const char *rel,void *dst,U capacity){
    U h=open_sidecar(id,rel);if(!h)return -1;
    uint64_t n=igImFileGetSize(h);
    int result=n>0 && n<=32u*1024*1024 && (!dst || (capacity==n && igImFileRead(dst,n,1,h)))?(int)n:-1;
    close_game(h);return result;
}

