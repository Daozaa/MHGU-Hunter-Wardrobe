// MHGUXX-Relink, Windows x64. Keep host pointers out of the game's 32-bit structs.
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include "host/mod_native.h"
#include "host/cpu.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
static const RmHostApi *api;
static RmHostApi rm;
static char error_text[256];
static void trace(const char *fmt,...) {
    char s[640]; va_list args;
    va_start(args,fmt);vsnprintf(s,sizeof s,fmt,args);va_end(args);
    rm.log(api,1,s);
}
// v17 inserted hit_context, four shared state functions and guest_call_fp within
// the v13 table. Read the exact known layouts only. Pass the original ctx back.
static bool bind_api(const RmHostApi *a){
    if(!a)return false;
    if(a->version==13 && a->size==sizeof rm)rm=*a;
    else if(a->version==17 && a->size==sizeof rm+6*sizeof(void *)){
        size_t end[]={offsetof(RmHostApi,call_next),offsetof(RmHostApi,data_delete),
                      offsetof(RmHostApi,guest_scan),sizeof rm};
        size_t skipped[]={0,1,5,6},start=0;
        for(unsigned i=0;i<4;i++){
            memcpy((char*)&rm+start,(const char*)a+start+skipped[i]*sizeof(void*),end[i]-start);
            start=end[i];
        }
    }else{
        snprintf(error_text,sizeof error_text,"Unsupported Relink native ABI v%u (%u bytes). Expected v13 or v17.",a->version,a->size);
        return false;
    }
    api=a;return true;
}
