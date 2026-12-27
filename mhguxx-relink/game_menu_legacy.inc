// SPDX-License-Identifier: GPL-3.0-only
// GU 1.4.0 start menu. Adapted from Purple-lib r40, menu.rs + core/src/menu.rs,
// Copyright (c) 2026 PurplefinNeptuna (GPL-3.0-or-later).
#include "game_window.inc"

enum { GU_LOBBY=0x177e424, GU_QUEST=0x177aeb8, GU_OPTIONS=0x1772c88 };
static bool purple_present;
static U wardrobe_row=1;
BRIDGE(0x792490,lobby_size,U,2)
BRIDGE(0x6786d0,quest_size,U,2)
BRIDGE(0x7918d8,lobby_fill,void,1)
BRIDGE(0x6793d0,quest_fill,void,1)
BRIDGE(0x66fd7c,submenu_help,void,1)
BRIDGE(0x674da0,options_run,U,1)
BRIDGE(0x674e7c,options_close,void,1)

static bool game_options(U m,U top){
    bool match=(AT(m)==GU(GU_LOBBY) && top==14) || (AT(m)==GU(GU_QUEST) && top==10);
    return game_menu_ready && match && AT(m+0xb4)>wardrobe_row && AT(m+0xcc)>wardrobe_row &&
           AT(m+0xb0) && AT(m+0xc8) && AT(m+0xa8) && AT(m+0xc0) && top<AT(m+0xac);
}
static U submenu_size(U m,U index,U has){
    if(!!has!=purple_present || !game_options(m,index))return has;
    CALL(GU(0x670098),m,wardrobe_row+1,1);
    return 1;
}
static U lobby_size(U m,U index){return submenu_size(m,index,prev_lobby_size(m,index));}
static U quest_size(U m,U index){return submenu_size(m,index,prev_quest_size(m,index));}
static void submenu_fill(U m){
    U top=AT(m+0x4c);
    if(!game_options(m,top))return;
    U items=AT(m+0xb0),help=AT(m+0xc8),entry=AT(m+0xa8)+top*8;
    if(!purple_present){
        BYTE(items)=BYTE(entry);
        AT(items+4)=AT(entry+4);
        memcpy(G2H(help+4),G2H(AT(m+0xc0)+top*12+4),8);
    }else if(wardrobe_row==1 && BYTE(items+8))return;
    BYTE(items+8*wardrobe_row)=1;AT(items+8*wardrobe_row+4)=H2G(ui->mod_name);
    BYTE(help+12*wardrobe_row+4)=0xff;
}
static void lobby_fill(U m){prev_lobby_fill(m);submenu_fill(m);}
static void quest_fill(U m){prev_quest_fill(m);submenu_fill(m);}
static void submenu_help(U m){
    prev_submenu_help(m);
    if(AT(m+0x48)==1 && game_options(m,AT(m+0x4c)) &&
       AT(AT(m+0xb0)+8*wardrobe_row+4)==H2G(ui->mod_name) &&
       BYTE(m+0x109)+BYTE(m+0x10a)*LD16(m+0x10c)==wardrobe_row)
        game_help("打开猎人衣橱，更改外观和变身配置。");
}
static U option_object(U m){
    U objects=AT(m+0x34);
    return objects?AT(objects+31*4):0;
}
static void restore_window(U m){
    if(!game_menu_open)return;
    set_menu_hover(0,0);
    U w=option_object(m);
    if(w && w==gm.window && AT(w)==window_table){
        game_colors(0);game_wrap(false);
        AT(w)=GU(GU_OPTIONS);
    }
    game_menu_open=false;
    if(pending_save)config(true);
    LOG("in-game options closed");
}
static U options_run(U m){
    if(!AT(m+0x58) && game_options(m,AT(m+0x4c)) && AT(m+0x50)==wardrobe_row &&
       AT(AT(m+0xb0)+8*wardrobe_row+4)==H2G(ui->mod_name)){
        U w=option_object(m);
        if(w && AT(w)==GU(GU_OPTIONS)){
            gm=(typeof(gm)){.window=w,.total=1};
            if(wardrobe_row==2){gm.current=&main_menu;gm.total=game_rows();reset_result=RESET_IDLE;}
            AT(w)=window_table;
            game_menu_open=true;
            game_wrap(true);
            LOG("in-game options opened (%s)",AT(m)==GU(GU_QUEST)?"quest":"village");
        }
    }
    U result=prev_options_run(m);
    if(result)restore_window(m);
    return result;
}
static void options_close(U m){prev_options_close(m);restore_window(m);}

// Guest virtual calls arrive on the game's own thread. No host pointer
// crosses the 32-bit ABI. Relink supplies the CPU for nested game calls.
#define MENU_SLOT(fn,result,n) \
    static void slot_##fn(Cpu *c){Cpu *prev=ctx_cpu;ctx_cpu=c; ASSIGN_##result fn(REG##n);ctx_cpu=prev;}
MENU_SLOT(window_update,void,1)
MENU_SLOT(window_count,U,1)
MENU_SLOT(window_title,U,1)
MENU_SLOT(window_describe,void,4)
MENU_SLOT(window_get,U,3)
MENU_SLOT(window_set,void,5)
MENU_SLOT(window_state,void,4)
MENU_SLOT(window_redraw,void,1)
MENU_SLOT(window_frame,void,1)
#undef MENU_SLOT
static bool install_legacy_game_menu(void){
    // Guard the two start menu classes and the original Options window.
    const U slots[][2]={
        {GU_LOBBY+0xb0,0x792490},{GU_QUEST+0xb0,0x6786d0},
        {GU_LOBBY+0x9c,0x7918d8},{GU_QUEST+0x9c,0x6793d0},
        {GU_OPTIONS+0x14,0x5e9098},{GU_OPTIONS+0x18,0x5e6f98},
        {GU_OPTIONS+0x4c,0x5e7000},{GU_OPTIONS+0x60,0x5e7534},
        {GU_OPTIONS+0x84,0x5e69cc},{GU_OPTIONS+0x90,0x5e87d0}
    };
    for(U i=0;i<sizeof slots/sizeof *slots;i++)if(AT(GU(slots[i][0]))!=GU(slots[i][1])){
        LOG("Options class differs at %x, using F1",slots[i][0]);return false;
    }
#define GAME_HOOK(off,first,fn) {off,first,"HunterWardrobe." #fn,wrap_##fn}
    const struct {U off,first;const char *name;GuestFn fn;} hooks[]={
        GAME_HOOK(0x792490,0xe92d4010,lobby_size),
        GAME_HOOK(0x6786d0,0xe92d4830,quest_size),
        GAME_HOOK(0x7918d8,0xe92d4bf0,lobby_fill),
        GAME_HOOK(0x6793d0,0xe92d41f0,quest_fill),
        GAME_HOOK(0x66fd7c,0xe3a01f43,submenu_help),
        GAME_HOOK(0x674da0,0xe92d4070,options_run),
        GAME_HOOK(0x674e7c,0xe92d4010,options_close)
    };
#undef GAME_HOOK
    // An existing Purple-lib may already own this submenu. Its r40 code
    // fits in the first 64 KiB of its aligned NRO. Only chain if all seven
    // detours belong to the same module as its public registration API.
    U (*symbol)(const char*)=(void*)host_symbol("loader_find_symbol");
    U purple=symbol?symbol("purplelib_add_options"):0;
    U region=purple&~0xffffu;
    purple_present=purple && hook_get(GU(hooks[0].off)) && AT(region+16)==0x304f524e &&
                   AT(region+36)<=0x10000 && purple-region<AT(region+36);
    if(purple_present && symbol("purplelib_on_register"))wardrobe_row=2;
    for(U i=0;i<sizeof hooks/sizeof *hooks;i++){
        U addr=GU(hooks[i].off);
        // Relink's prompts:melody_toggle observes the same quest menu
        // function. Keep its host callback in the chain (prev_quest_size).
        U previous=hook_get(addr);
        if(purple_present && previous-region<AT(region+36) && AT(addr)==0xe51ff004 &&
           AT(addr+4)==previous)continue;
        bool melody=hooks[i].off==0x6786d0 && previous>=0x03000000 && previous<0x03100000;
        if(purple_present || (previous && !melody) || AT(addr)!=hooks[i].first){
            LOG("Options entry %x already changed, using F1",addr);return false;
        }
    }
    U block=rm.guest_alloc(api,sizeof *ui);
    if(!block)return false;
    ui=G2H(block);
    strcpy(ui->mod_name,wardrobe_row==2?"猎人衣橱":"Mod 选项");
    memcpy(ui->table,G2H(GU(GU_OPTIONS)-8),sizeof ui->table);
    window_table=H2G(ui->table+2);
    U start=bound_count;
#define REPLACE_SLOT(slot,fn) if(!(AT(window_table+slot)=register_hle("HunterWardrobe." #fn,slot_##fn)))goto fail
    REPLACE_SLOT(0x4c,window_update);
    REPLACE_SLOT(0x60,window_count);
    REPLACE_SLOT(0x64,window_title);
    REPLACE_SLOT(0x68,window_describe);
    REPLACE_SLOT(0x6c,window_get);
    REPLACE_SLOT(0x74,window_set);
    REPLACE_SLOT(0x84,window_state);
    REPLACE_SLOT(0x90,window_redraw);
    REPLACE_SLOT(0x94,window_frame);
#undef REPLACE_SLOT
    for(U i=0;i<sizeof hooks/sizeof *hooks;i++)
        if(!attach(hooks[i].off,hooks[i].name,hooks[i].fn))goto fail;
    return true;
fail:
    detach_since(start);
    rm.guest_free(api,block);ui=NULL;
    return false;
}
