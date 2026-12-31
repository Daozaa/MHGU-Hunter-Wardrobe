// Relink fills romfs_host_path only after rmod_init. Delaying discovery
// keeps sparse weapon, audio and equipment archives mergeable with stock.
static void initialize_catalog(void){
    if (!scan(false)) { failure="无法读取外观索引"; return; }
    if (!looks) looks = calloc(1, sizeof *looks);
    size_t slots = (size_t)count+1;
    owner = calloc(slots, sizeof *owner);
    waist_hidden = calloc(slots, sizeof *waist_hidden);
    with_plugin = calloc(slots, sizeof *with_plugin);
    profiles = calloc(slots, sizeof *profiles);
    visited = calloc(count/32+1, sizeof *visited);
    expression_for = calloc(slots, sizeof *expression_for);
    expression_present = calloc(slots, sizeof *expression_present);
    legacy_file = calloc(slots, sizeof *legacy_file);
    parent_labels = calloc(slots, sizeof *parent_labels);
    if (!looks || !owner || !waist_hidden || !with_plugin || !profiles || !visited ||
        !expression_for || !expression_present || !legacy_file || !parent_labels) {
        failure="无法分配衣橱索引";
        return;
    }
    index_files();
    if (!load()) { failure="无法分配外观菜单"; return; }
    if(count && (!install_routes() || !bind_files())){
        detach_all();failure="装备接口冲突，衣橱已暂停。";LOG("routing failed");return;
    }
    install_visibility();
    room_live=count && install_room_live();
    LOG("housekeeper live ready=%u",room_live);
    active=true;
    if(hw_gm_legacy && install_legacy_game_menu()){
        game_menu_ready=true;
        strcpy(game_menu_backend,"Purple-lib r40");
    }
    LOG("in-game options ready=%u backend=%s",game_menu_ready,game_menu_ready?game_menu_backend:"none");
    LOG("active, looks=%u",count);
}
// Poll on the game thread only. Never hold a peer's table across frames.
static RmNativeQueryInterfaceFn ft_resolve;
static void poll_editor(void){
    U state=0;
    if(ft_resolve && !shown() && !in_quest && !was_card &&
       (!count || (selection_live && frame-local_frame<=3))){
        RmInterfaceQuery q={sizeof q,1,"free-transmog","transmog.editor",1,sizeof(FtEditorService)};
        const FtEditorService *svc=(const FtEditorService *)ft_resolve(&q);
        if(svc && svc->header.size>=sizeof *svc && svc->header.abi==1 && svc->state){
            U s=svc->state();
            if((s&FT_OPEN) && !(s&~(FT_OPEN|FT_ARMOR|FT_WEAPON|FT_CAT_1|FT_CAT_2)))state=s;
        }
    }
    if(state==ft_editor)return;
    if((state^ft_editor)&(FT_ARMOR|FT_WEAPON)){
        next_effect=FX_OFF;
        ++revision;
    }
    ft_editor=state;
    LOG("transmog.editor v1 mask=%x",state);
}
static int hw_coverage_v1(HwCoverageV1 *out,U capacity){
    if(!out || capacity<sizeof *out)return -1;
    *out=(HwCoverageV1){.size=sizeof *out,.abi=1,.weapon_kind=UINT32_MAX};
    if(!active)return 0;
    out->hide_mode=visible_weapon_mode();
    if(!selection_live || frame-local_frame>3)return 0;
    U k=selection.weapon_kind;
    out->flags=selection.flags;
    out->weapon_kind=k;
    U look=player_look();
    for(U i=0;i<5;i++)if(looks[look].part[i])out->hunter_mask|=1u<<i;
    if(k<15 && weapon_look(k))out->hunter_mask|=1u<<7;
    if((ft_editor&FT_ARMOR) && displayed.look)out->suspended|=FT_ARMOR;
    if((ft_editor&FT_WEAPON) && k<15 && (weapons[k] || hide_sheathed))out->suspended|=FT_WEAPON;
    for(U i=0;i<CAT_SLOTS;i++){
        U cat=cat_look(i);
        out->palico_mask[i]=(looks[cat].part[0]?1u:0)|(looks[cat].part[4]?16u:0);
        if((ft_editor&(FT_CAT_1<<i)) && cats[i])out->suspended|=FT_CAT_1<<i;
    }
    return 1;
}
static void frame_cb(const RmHostApi *a,void *u,const char *event,double dt){
    (void)a;(void)u;(void)event;
    static bool started;
    static U host_frames;
    host_frames++;
    if(!started && workbuf){started=true;initialize_catalog();}
    if(host_frames==2)hw_f1_late_init();
    if(panel_focus){
        if(panel_id && !panel_focus(a,panel_id,0)){panel_id=0;navigate(&main_menu);}
    }else if(menu_back())hw_close_panel_v1();
    if(!active)return;
    if(panel_tick && !--panel_tick){
        text_release();
        hw_game_menu_refresh();
        if(pending_save)config(true);
    }
    if(game_menu_open){
        static U prev_rs,prev_rg,prev_rc;
        if(prev_rs!=room_status || prev_rg!=room_groups || prev_rc!=room_capsules){
            prev_rs=room_status;prev_rg=room_groups;prev_rc=room_capsules;
            hw_game_menu_refresh();
        }
    }
    if((pending_save && !--pending_save) || (choices_loaded && config_error && !(frame%180)))config(true);
    poll_editor();
    expression_update(dt);
    plugin_frame((float)dt);
    // Drop sidecars when the local hunter has left the scene.
    if(frame-local_frame==5 && !(card_open && frame-card_frame<=2)){
        select_files(0);
        select_outfit(0);
    }
    tick_fx(dt);
    hide_weapon_frame_tick();
    controls();
}
RM_NATIVE_EXPORT const RmInterfaceHeader *rmod_query_interface(const char *name,U abi){
    static const PanelControls panel={{sizeof panel,1},hw_close_panel_v1};
    static const HwSelectionService selection_api={{sizeof selection_api,1},hw_query_v1};
    static const HwCoverageService coverage_api={{sizeof coverage_api,1},hw_coverage_v1};
    static const HwAssetService assets={
        {sizeof assets,HW_ASSET_INTERFACE_ABI},hw_asset_visit_v2,hw_asset_read_v1
    };
    if(!api || abi!=1 || !name)return NULL;
    if(!strcmp(name,"settings.panel"))return &panel.header;
    if(!strcmp(name,"wardrobe.selection"))return &selection_api.header;
    if(!strcmp(name,"wardrobe.coverage"))return &coverage_api.header;
    if(!strcmp(name,HW_ASSET_INTERFACE))return &assets.header;
    return NULL;
}
RM_NATIVE_EXPORT const char *rmod_last_error(void){return error_text;}
RM_NATIVE_EXPORT int rmod_init(const RmHostApi *a){
    if(!bind_api(a))return -1;
    base=rm.game_base(a);
    LOG("Hunter Wardrobe v3.2-Relink (local) / Relink v%u base=%x",a->version,base);
    if(base!=0x200000 || AT(GU(0x27b34c))!=0xe92d41f0 || AT(GU(0x27b354))!=0xe1a06000 ||
       AT(GU(0x288d18))!=0xe1a0a002 || AT(GU(0x288d1c))!=0xe1a05000 ||
       AT(GU(0x288d20))!=0xe301037c || AT(GU(0x289328))!=0xebfad8a9){
        strcpy(error_text,"Unsupported GU build. Expected GU 1.4.0");return -1;
    }
    pad_state=(void*)host_symbol("input_npad_state");
    ft_resolve=(RmNativeQueryInterfaceFn)host_symbol("rm_native_query_interface");
#define RESOLVE(v,n) if(!(v=(void*)host_symbol(n))){strcpy(error_text,"Relink missing " n);return -1;}
    RESOLVE(register_hle,"hle_register")
    RESOLVE(hook_get,"fnhook_get")
    RESOLVE(hook_set,"fnhook_set")
    RESOLVE(original_fn,"fnhook_call_original")
    RESOLVE(dispatch_fn,"guest_call")
#undef RESOLVE
    int id;
    if(rm.event_add(a,"host.frame",0,frame_cb,NULL,&id) ||
       rm.setting_action(a,"hunter-wardrobe.open","mods","猎人换装 · 打开面板","人物、武器、随从和变身配置。更改自动保存。",show_panel,NULL)<0){
        snprintf(error_text,sizeof error_text,"Registration: %s",rm.last_error(a));return -1;
    }
    workbuf=rm.guest_alloc(a,4608);
    if(!workbuf){failure="无法分配换装缓冲区";LOG("alloc failed");return 0;}
    memcpy(G2H(workbuf),"%s",3);
    RmNativeForgeV1 service=(RmNativeForgeV1)host_symbol("rm_native_forge_v1");
    if(service){
        forge=service();
        if(forge && forge->abi==1 && forge->size>=sizeof *forge && forge->stage && forge->tick && forge->stop && forge->views)
            scan(true);
        else forge=NULL;
    }
    panel_keys_start();
    install_game_menu();
    return 0;
}
RM_NATIVE_EXPORT void rmod_shutdown(void){
    hw_f1_shutdown();
    hide_weapon_shutdown();
    panel_keys_stop();
    stop_except(0,0);
    for(U j=0;j<module_count;j++)free(modules[j].path);
    release_padding();
    if(pending_save)config(true);
    active=false;
    text_shutdown();
    release_vertices();
    release_files();detach_all();
    hw_game_menu_shutdown();
    for (U i=0; i<CATEGORIES; i++) { free(labels[i]); free(ids[i]); }
    for (U i=1; i<=npacks; i++) {
        free((void *)packs[i].path);
        free((void *)(*packs[i].category ? packs[i].category : packs[i].leaf));
        free((void *)packs[i].relative);
    }
    for (U i=1; i<=assets_used; i++) free(assets[i].merged);
    for (U i=0; i<nmodels; i++) free(models[i].s);
    free(looks); free(packs); free(arcs); free(assets); free(modules);
    free(identities); free(old_keys); free(owner); free(waist_hidden); free(with_plugin);
    free(profiles); free(visited); free(parent_labels); free(game_items);
    free(models); free(expression_for); free(expression_present); free(legacy_file);
    rewind_catalog(0);
    api=NULL;
}
