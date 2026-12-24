// Public example. Logs changes only, never loads an appearance's plugins.
#include "../runtime.inc"
#include "../wardrobe_api.h"
static void observe(const RmHostApi *a,void *u,const char *name,double dt){
    (void)a;(void)u;(void)name;(void)dt;
    static HwSelectionV1 previous;
    static int seen;
    RmNativeQueryInterfaceFn find=(void*)GetProcAddress(GetModuleHandleW(NULL),"rm_native_query_interface");
    HwQueryV1 query=NULL;
    if(find){
        RmInterfaceQuery q={sizeof q,1,"hunter-wardrobe","wardrobe.selection",1,sizeof(HwSelectionService)};
        const HwSelectionService *service=(const HwSelectionService*)find(&q);
        if(service)query=service->query;
    }else{
        HMODULE mod=GetModuleHandleA("hunter_wardrobe.dll");
        if(mod)query=(HwQueryV1)GetProcAddress(mod,"hw_query_v1");
    }
    HwSelectionV1 s={0};
    if(!query || query(&s,sizeof s)!=1 || s.abi!=1 || s.size!=sizeof s){
        if(seen)trace("No current hunter, stop effects");
        seen=0;
        return;
    }
    if(seen && !memcmp(&s,&previous,sizeof s))return;
    previous=s;seen=1;
    trace("Selection flags=%x kind=%u weapon=%x (%s) model=%u outfit=%x (%s) mount=%u",
          s.flags,s.weapon_kind,s.weapon_key,s.weapon_tag,s.weapon_model,s.outfit_key,s.outfit_tag,s.mount_mode);
    // An effect provider should also compare its own weapon_tag, check the
    // weapon type and stop cleanly on unequip, on switching and on shutdown.
}
RM_NATIVE_EXPORT int rmod_init(const RmHostApi *a){
    int id;
    if(!bind_api(a))return -1;
    return rm.event_add(a,"host.frame",0,observe,NULL,&id);
}
