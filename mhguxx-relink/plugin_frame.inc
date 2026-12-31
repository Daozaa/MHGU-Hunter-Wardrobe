static bool tick_modules(U id,float dt,bool live_only){
    if(!id)return false;
    bool running=false;
    for(U j=0;j<module_count;j++){
        Companion *m=modules+j;
        if(m->owner!=id || m->error || (live_only && !m->live))continue;
        int rc=forge->tick(api,m->handle,dt);
        if(rc){
            forge->stop(api,m->handle);
            m->error=rc;
            LOG("NRO failed owner=%u handle=%d status=%d",id,m->handle,rc);
        }
        m->live=!rc;
        running|=m->live;
    }
    return running;
}
// Make the unsuffixed resource paths and visual weapon IDs visible to
// the companion only. Game, save data and other mods always see real IDs.
static void module_views(U actor,const Binding *b,U id,U look,U suit,bool retire){
    if(!id)return;
    RmScopedReadV1 views[RM_SCOPE_VIEWS];
    U n=0;
    for(U i=0;i<9;i++){
        if((i<5?id!=suit:i<7 || !look || (i==8 && weapon_kind(actor)==13)))continue;
        if(model_views[i].actor==actor && model_views[i].file==b->file[i] && b->file[i])
            views[n++]=model_views[i].name;
        if(i>=7 && looks[look].model!=~0u){
            U part=AT(actor+0x2384+4*i);
            if(!part)continue;
            RmScopedReadV1 v={.address=part+0x1380,.size=4};
            memcpy(v.data,&looks[look].model,4);
            views[n++]=v;
        }
    }
    if(retire)views[n++]=(RmScopedReadV1){.address=actor+0x114c,.size=1};
    for(U j=0;j<module_count;j++){
        Companion *m=modules+j;
        if(m->owner!=id || m->error)continue;
        if(forge->views(api,m->handle,views,n))forge->views(api,m->handle,NULL,0);
    }
}
static void retire_weapon(U actor,const Binding *b,U look,float dt){
    module_views(actor,b,owner[look],look,0,true);
    tick_modules(owner[look],dt,true);
    RmScopedReadV1 gone[3]={{.address=actor+0x114c,.size=1}};
    U n=1;
    for(U i=0;i<2;i++){
        if(i && weapon_kind(actor)==13)continue;
        U p=AT(actor+0x23a0+4*i);
        if(p)gone[n++]=(RmScopedReadV1){.address=p+0x1380,.size=4,.data={255,255,255,255}};
    }
    for(U j=0;j<module_count;j++)if(modules[j].live && modules[j].owner==owner[look])
        forge->views(api,modules[j].handle,gone,n);
    tick_modules(owner[look],dt,true);
}
static void stop_except(U weapon,U suit){
    for(U j=0;j<module_count;j++){
        Companion *m=modules+j;
        if(m->live && m->owner!=weapon && m->owner!=suit){
            forge->stop(api,m->handle);
            m->live=false;
        }
    }
}
static void plugin_frame(float dt){
    if(!forge || !module_count)return;
    static U old_actor,old_look,old_suit;
    static bool old_card;
    bool card=selection.flags&HW_SAVE_CARD;
    U a=selection_live && frame-local_frame==1?local_actor:0;
    Binding *b=card?&preview_binding:bindings;
    if(!a || b->actor!=a || (card?(!card_open || frame-card_frame>1 || a!=preview_actor ||
            frame-preview_frame!=1 || AT(a+0x13c8)!=2 || (BYTE(a+0x13cc)&8)):member(a)!=0))a=0;
    // A ticket identifies the requested ARC before GU has attached its model.
    // Legacy hooks can read weapon joints and resources as soon as they run.
    // Suspend them while GU is rebuilding the actor or its equipment.
    bool ready=a && !(selection.flags&HW_SWITCHING) &&
        (AT(a+0x2500)&ACTOR_READY) && AT(a+0x13d0)==3 && !AT(a+0x2480);
    U k=a?weapon_kind(a):15;
    U look=ready && k<15 && !(ft_editor & FT_WEAPON)?weapons[k]:0;
    if(!run_plugins || !with_plugin[look] || !b->file[7] || b->file[7]!=looks[look].part[0] ||
       model_views[7].actor!=a || model_views[7].file!=b->file[7])look=0;
    U outfit=ready?player_look():0,suit=0;
    if(run_outfit_plugins && with_plugin[outfit] && (__atomic_load_n(&menu_hover,__ATOMIC_ACQUIRE)>>32)!=MENU_HUNTER)
        for(U j=0;j<5;j++)if(b->file[j] && b->file[j]==looks[outfit].part[j])suit=owner[outfit];
    U id=owner[look];
    if(old_actor!=a || old_look!=look || old_suit!=suit || old_card!=card){
        if(ready && old_look && a==old_actor && card==old_card && old_look!=look && k<15 &&
           looks[old_look].weapon==k+1 && owner[old_look]!=suit)
            retire_weapon(a,b,old_look,dt);
        stop_except(id,suit);
        if(old_look || old_suit || look || suit)
            LOG("NRO %s actor=%x weapon=%u model=%u outfit=%u",card?"card":in_quest?"quest":"town",a,look,look?looks[look].model:0,suit);
        old_actor=a;old_look=look;old_suit=suit;old_card=card;
    }
    selection.flags&=~(HW_WEAPON_NRO_ACTIVE|HW_OUTFIT_NRO_ACTIVE);
    if(suit!=id)module_views(a,b,suit,0,suit,false);
    module_views(a,b,id,look,suit,false);
    if(suit!=id && tick_modules(suit,dt,false))selection.flags|=HW_OUTFIT_NRO_ACTIVE;
    if(id && tick_modules(id,dt,false)){
        selection.flags|=HW_WEAPON_NRO_ACTIVE;
        if(suit==id)selection.flags|=HW_OUTFIT_NRO_ACTIVE;
    }
}
