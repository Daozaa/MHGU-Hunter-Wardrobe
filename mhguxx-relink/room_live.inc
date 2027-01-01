// GU 1.4.0 housekeeper. The stock room actor remains the animation, AI and
// dialogue owner. Never replace the village's shared NPC resource in this mode.
enum { HOUSE_VT=0x177d5c0, ROOM_MANAGER=0x18571e8, ROOM_WAIT=600 };
typedef struct {
    U actor, original, model, npc, manager;
    U current, ticket, requested, pending, since, failed, solver;
    uint64_t selection;
    U target;
} RoomActor;
static RoomActor house;
static U room_groups, room_capsules, room_status;
enum { HOME_IDLE, HOME_WAIT, HOME_READY, HOME_FAILED };

static void room_unref(U resource){
    if(resource) CALL(GU(0x887660),resource);
}
static void room_drop(U *ticket){
    if(*ticket && house.manager && house.manager==AT(GU(ROOM_MANAGER)))
        CALL(GU(0x152f6c),house.manager,*ticket,house.actor);
    *ticket=0;
}
static void room_retire(void){
    if(!house.actor)return;
    room_drop(&house.pending);
    room_drop(&house.ticket);
    room_unref(house.original);
    LOG("housekeeper retired npc=%u",house.npc+1);
    house=(RoomActor){0};
    room_status=HOME_IDLE;
    room_groups=room_capsules=0;
}
// Use the same cloth teardown as GU's native housekeeper change (6dab9c).
static void room_stop_cloth(U a){
    U solver=house.solver;
    if(!solver || AT(a+0x1114)!=solver)return;
    CALL(GU(0x539e50),a);
    BYTE(a+0x1118)=0;
    house.solver=0;
}
// Model binding creates fresh material instances. Replay just the stock
// NPC's tint and visibility records, as GU does after binding (6dac3c).
static void room_restore_appearance(U a){
    U index=AT(a+0x1c6c);
    if(index>=7 || LD16(a+0x1a9c+40*index)!=LD16(a+0x16c0))return;
    U items=AT(a+0x1bb4+8*index),n=AT(a+0x1bb8+8*index);
    if(!items || n>256)return;
    for(U i=0;i<n;i++)CALL(GU(0x6c1dcc),a,items+12*i);
}
static void room_bind(U a,U model,U chains,U collisions){
    room_stop_cloth(a);
    CALL(GU(0x939da4),a,model);
    house.model=AT(a+0xf0);
    room_groups=room_capsules=0;
    if(house.model!=model || !chains || !AT(a+0x494) || AT(a+0x1114))return;
    CALL(GU(0x53a7c4),a);
    U solver=AT(a+0x1114);
    if(!solver)return;
    house.solver=solver;
    CALL(GU(0x53a8a4),a,a,chains,collisions,0);
    CALL(GU(0x53a958),a);
    room_groups=AT(solver+0x64);
    if(collisions && AT(solver+0xa8)==collisions)room_capsules=AT(collisions+0x6c);
}
static U room_key(U look,bool hidden){
    U f=main_piece(look,hidden);
    if(!f)return 0;
    U waist=looks[look].part[WAIST];
    if(!hidden && waist && waist!=f && !arcs[waist].stock){
        U slot=mesh_slot(arcs+waist);
        if(slot && (((Entry *)(arcs[waist].spans[0].mem+12))[slot-1].flags&0x1fffffff)>65536)
            return archive_ticket(f, true);
    }
    return archive_ticket(f, false);
}
static U room_model_hash(const Archive *a,U key) {
    if(!room_ticket(key))return a->hash[0];
    U slot=mesh_slot(a);
    if(!slot)return 0;
    Entry e=((Entry *)(a->spans[0].mem+12))[slot-1];
    return variant_name(e.name)?crc(e.name):0;
}
static void room_failed(U key){
    room_drop(&house.pending);
    house.failed=key;
    room_status=HOME_FAILED;
    LOG("housekeeper load failed key=%x, keeping previous model",key);
}
static void room_change(U a,U key){
    if(house.pending && key!=house.requested)room_drop(&house.pending);
    if(key!=house.failed)house.failed=0;
    if(key==house.current){
        room_status=key?HOME_READY:HOME_IDLE;
        return;
    }
    if(!key){
        room_bind(a,house.original,0,0);
        if(house.model==house.original)room_restore_appearance(a);
        room_drop(&house.ticket);
        house.current=0;
        room_status=HOME_IDLE;
        LOG("housekeeper restored npc=%u",house.npc+1);
        return;
    }
    if(key==house.failed)return;
    U file=archive_file(key);
    if(!file || file>nfiles){room_failed(key);return;}
    if(!house.pending){
        house.requested=key;
        house.since=frame;
        house.pending=CALL(GU(0x1529a8),house.manager,44,4,key,a);
        if(!house.pending){room_failed(key);return;}
        room_status=HOME_WAIT;
        return;
    }
    if(CALL(GU(0x153078),house.manager,house.pending)){
        if(frame-house.since>ROOM_WAIT)room_failed(key);
        return;
    }
    U cache=AT(GU(0x2126a64)),hash=room_model_hash(&arcs[file],key);
    if(!cache || !hash){room_failed(key);return;}
    U fn=AT(AT(cache)+56);
    U model=CALL(fn,cache,fn,hash,MOD);
    if(!model){room_failed(key);return;}
    U types=arcs[file].types;
    U chains=(types&1)?CALL(fn,cache,fn,hash,CTC):0;
    U collisions=chains && (types&2)?CALL(fn,cache,fn,hash,CCL):0;
    room_bind(a,model,chains,collisions);
    room_unref(collisions);room_unref(chains);room_unref(model);
    if(house.model!=model){room_failed(key);return;}
    room_drop(&house.ticket);
    house.ticket=house.pending;
    house.pending=0;
    house.current=key;
    room_status=HOME_READY;
    LOG("housekeeper live npc=%u key=%x joints=%u CTC=%u CCL=%u frames=%u",
        house.npc+1,key,AT(a+0x490),room_groups,room_capsules,frame-house.since);
}
static void room_tick(U a){
    U model=AT(a+0xf0),manager=AT(GU(ROOM_MANAGER));
    if(!model || !manager)return;
    if(a==house.actor && (model!=house.model || manager!=house.manager)){
        room_stop_cloth(a);
        room_retire();
    }
    if(!house.actor){
        U npc=0;
        while(npc<ROOM_NPCS && strncmp(G2H(model+8),room_npcs[npc].model,64))npc++;
        if(npc==ROOM_NPCS || AT(a+0x1114))return;
        CALL(GU(0x887648),model);
        house=(RoomActor){.actor=a,.original=model,.model=model,.npc=npc,.manager=manager};
        LOG("housekeeper found npc=%u actor=%x",npc+1,a);
    }
    if(a!=house.actor)return;
    U category=room_npcs[house.npc].category;
    U look=attendant_look(category);
    bool hidden=!category && __atomic_load_n(&home_hidden,__ATOMIC_ACQUIRE);
    // The catalog is immutable after launch. Scan the mesh table once per
    // choice, including when the player toggles only the waist.
    uint64_t selection=look | ((uint64_t)hidden<<32);
    if(house.selection!=selection){
        house.selection=selection;
        house.target=look?room_key(look,hidden):0;
        house.failed=0;
        if(look && !house.target){
            room_drop(&house.pending);
            room_status=HOME_FAILED;
            LOG("housekeeper unsupported look=%u, keeping previous model",look);
        }
    }
    if(!look || house.target)room_change(a,house.target);
}
BRIDGE(0x6c1c40,house_update,void,1)
static void house_update(U a){
    if(active && room_live && AT(a)==GU(HOUSE_VT))room_tick(a);
    prev_house_update(a);
}
BRIDGE(0x6c0c94,house_close,void,1)
static void house_close(U a){
    // The normal NPC close method also destroys its inherited cloth slot.
    prev_house_close(a);
    if(a==house.actor)room_retire();
}
BRIDGE(0x6c0abc,house_destroy,void,1)
static void house_destroy(U a){
    if(a==house.actor)room_retire();
    prev_house_destroy(a);
}
static bool install_room_live(void){
    const U checks[][2]={
        {0x6c1c40,0xe92d4830},{0x6c0c94,0xe92d4070},{0x6c0abc,0xe92d41f0},
        {0x6c2580,0xebea40f6},{0x939da4,0xe92d4ff0},{0x53a7c4,0xe92d4010},
        {0x53a8a4,0xe92d41f0},{0x53a958,0xe92d4010},{0x1529a8,0xe92d4ff0},
        {0x152f6c,0xe92d4830},{0x153078,0xe3510000},{0x9ee6a4,0xe59920a8},
        {0x539e50,0xe92d4010},{0x6dab68,0xe3010c6c},{0x6dac40,0xe3012bb8},
        {0x6dac54,0xe3011bb4},{0x6dac70,0xebff9c55},{0x6c1dcc,0xe92d4ff0}
    };
    for(U i=0;i<sizeof checks/sizeof *checks;i++)if(AT(GU(checks[i][0]))!=checks[i][1])return false;
    if(AT(GU(HOUSE_VT+0x28))!=GU(0x6c1c40) || AT(GU(HOUSE_VT+0x40))!=GU(0x6c0c94) ||
       AT(GU(HOUSE_VT+0x58))!=GU(0x939da4))return false;
    U start=bound_count;
    if(attach(0x6c0abc,"HunterWardrobe.house_destroy",wrap_house_destroy) &&
       attach(0x6c0c94,"HunterWardrobe.house_close",wrap_house_close) &&
       attach(0x6c1c40,"HunterWardrobe.house_update",wrap_house_update))return true;
    detach_since(start);
    return false;
}
