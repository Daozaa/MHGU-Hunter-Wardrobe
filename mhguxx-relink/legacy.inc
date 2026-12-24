// Only the host loads guest code. Stage the bytes before guest threads
// exist, bind them to the final catalog owner after stock RomFS is ready.
#include "host/mod_native_scoped.h"
static const RmScopedForgeV1 *forge;
typedef struct {
    char *path;
    int handle, error;
    U owner;
    bool live;
} Companion;
static Companion modules[CAP];
static U module_count;
static bool reserved_plugin(const char *name){
    return !_stricmp(name,"hunter_expression.nro") || !_stricmp(name,"purple_lib.nro") ||
           !_stricmp(name,"wardrobe.nro") || !_stricmp(name,"hunter_wardrobe.nro") ||
           !_stricmp(name,"anime_toon.nro");
}
static void stage_folder(const char *rel){
    char *root=concat(library_path,rel);
    if(!root)return;
    char *dir=concat(root,"plugins/");free(root);
    if(!dir)return;
    wchar_t *loc=full_path(dir,"");
    DWORD attr=loc?GetFileAttributesW(loc):INVALID_FILE_ATTRIBUTES;free(loc);
    if(attr==INVALID_FILE_ATTRIBUTES || (attr&FILE_ATTRIBUTE_REPARSE_POINT)){free(dir);return;}
    Listing ls=children(dir);
    for(U i=0;i<ls.n && module_count<CAP;i++){
        const char *name=ls.items[i].name;
        size_t len=strlen(name);
        if(ls.items[i].folder || len<=4 || _stricmp(name+len-4,".nro") || reserved_plugin(name))continue;
        Companion *m=&modules[module_count];
        m->path=concat(dir,name);
        if(!m->path)continue;
        module_count++;
        m->error=RM_SCOPE_INVALID;
        wchar_t *p=full_path(dir,name);
        FILE *f=p?_wfopen(p,L"rb"):NULL;free(p);
        if(f){
            if(!_fseeki64(f,0,SEEK_END)){
                int64_t n=_ftelli64(f);
                if(n>8*1024*1024)m->error=RM_SCOPE_FULL;
                else if(n>=128 && !_fseeki64(f,0,SEEK_SET)){
                    void *data=malloc((size_t)n);
                    if(data && fread(data,1,(size_t)n,f)==(size_t)n){
                        int h=forge->stage(api,name,data,(U)n);
                        if(h>0){m->handle=h;m->error=0;}else m->error=h;
                    }
                    free(data);
                }
            }
            fclose(f);
        }
        if(m->error)LOG("NRO skipped %s status=%d",name,m->error);
    }
    release_list(ls);free(dir);
}
static void bind_companion(U id,const char *rel){
    if(!forge)return;
    char *path=concat(packs[pack_index(looks[id].dir)].path,rel);
    if(!path)return;
    for(U j=0;j<module_count;j++)if(!_stricmp(path,modules[j].path)){
        modules[j].owner=id;
        LOG("NRO owner=%u handle=%d file=%s",id,modules[j].handle,rel);
        break;
    }
    free(path);
}
static const char *module_status(U look){
    if(!forge)return "仅资源，需分支版启动器";
    U id=owner[look],live=0,total=0;int error=0;
    for(U j=0;j<module_count;j++)if(modules[j].owner==id){
        if(modules[j].error)error=modules[j].error;
        live+=modules[j].live;total++;
    }
    if(error && live)return "部分运行，请查看日志";
    if(error==RM_SCOPE_DUPLICATE)return "全局同名，已跳过";
    if(error==RM_SCOPE_FULL)return "插件空间或数量已满";
    if(error==RM_SCOPE_HOOK)return "挂钩不兼容，仅资源";
    if(error==RM_SCOPE_VERSION)return "Forge 版本不兼容";
    if(error || !total)return "未载入，仅资源";
    if(live)return "运行中";
    return (looks[look].weapon?run_plugins:run_outfit_plugins)?"等待装备":"已关闭";
}
