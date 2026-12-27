// GU 1.4.0. Bind one model request to one ticket, keeping GU's native part lifecycle.
static U (*ticket)(U, U, U, U, U);
static U (*path_builder)(U, U, U, U, U);
static U (*prepare)(U, U, U);
static U (*lookup)(U, U);
static U (*step)(U);
static U revision = 1;
// Only the title-area update immediately following a save-card update may
// claim a type-2 actor. Title demos and shop/creation models share this type.
static U (*title_update)(U), (*card_update)(U);
static U card_frame;
static U preview_actor, preview_frame, local_actor;
static bool in_title, card_open;
static U title_tick(U area) {
    bool old = in_title;
    in_title = true;
    U r = title_update(area);
    in_title = old;
    return r;
}
static U card_directions(void);
static void stop_preview(void);
static U card_tick(U menu) {
    U phase = AT(menu + 0x3c);
    card_open = phase >= 10 && phase <= 17;
    if (!card_open) {
        preview_actor = 0;
        stop_preview();
    }
    card_frame = frame;
    // GU reads sFestaPad.menu.pressed before the library's hold takes effect.
    // Filter the chord only for this cursor update, leaving the pad intact.
    U pad = phase == 13 ? AT(GU(0x188c670)) : 0;
    U mask = pad && (AT(pad + 0x6bf4) & 0x100) ? card_directions() : 0;
    if (!mask) return card_update(menu);
    U pressed = AT(pad + 0x6bfc), repeat = AT(pad + 0x6c34);
    AT(pad + 0x6bfc) = pressed & ~mask;
    AT(pad + 0x6c34) = repeat & ~mask;
    U result = card_update(menu);
    AT(pad + 0x6bfc) = pressed;
    AT(pad + 0x6c34) = repeat;
    return result;
}
static bool save_preview(U actor) {
    return actor && in_title && card_open && frame - card_frame <= 2 && AT(actor + 0x13c8) == 2 &&
           !(BYTE(actor + 0x13cc) & 8);
}
static U weapon_kind(U actor) {
    U eq = AT(actor + 0x13c4);
    return eq ? BYTE(eq + 0x4d4) : 255;
}
// Slot 0 is always the local player. Keep vacant remote seats in the numbering.
static U seat(U local, U index) {
    if (index >= 4 || local >= 4 || local == index)
        return 4;
    return index + (index < local);
}
static U member(U actor) {
    if (!actor || AT(actor + 0x13c8) > 1 || (BYTE(actor + 0x13cc) & 8))
        return 4;
    if (BYTE(actor + 0x13cc) & 1)
        return 0;
    U index = BYTE(actor + 0x1051);
    if (index > 3)
        return 4;
    U manager = AT(base + 0x1885b58), control = AT(base + 0x188ca48);
    if (!manager || !control)
        return 4;
    U local = AT(control + 0x30);
    if (local >= 4)
        return 4;
    U me = AT(manager + 0x1c + local * 4);
    if (me == actor)
        return 0;
    if (me && BYTE(me + 0x1051) < 4)
        local = BYTE(me + 0x1051);
    return seat(local, index);
}
#include "appearance.inc"
static U pick(U actor, U slot) {
    U m = save_preview(actor) ? 0 : member(actor);
    if (m > 3)
        return 0;
    if (slot < 5)
        return looks[hunter_look(m)].part[slot];
    if (m == 0 && (slot == 7 || slot == 8)) {
        U k = weapon_kind(actor);
        if (k < 15)
            return looks[weapon_look(k)].part[0];
    }
    return 0;
}
// GU can finish an earlier asynchronous ticket after the player chooses another outfit.
// Keep the ticket's ARC until the corresponding part has consumed its resources.
typedef struct {
    U actor, file[9];
} Binding;
static Binding bindings[4], preview_binding;
static Binding *binding(U actor) {
    U m = member(actor);
    Binding *b = m < 4 ? bindings + m : save_preview(actor) ? &preview_binding : 0;
    if (!b)
        return 0;
    if (b->actor != actor) {
        b->actor = actor;
        for (U i = 0; i < 9; i++)
            b->file[i] = 0;
    }
    return b;
}
static U route_ticket(U actor, U ticket_no, U kind, U slot, U number) {
    if (!active)
        return ticket(actor, ticket_no, kind, slot, number);
    U q = 0;
    if (kind == 47 && (slot == 7 || slot == 11))
        q = cat_request(actor, slot, number);
    if ((kind == 42 || kind == 44) && slot < 5) {
        bool card = save_preview(actor);
        if (card || member(actor) == 0) {
            track_hunter(actor, card);
            select_outfit(player_look());
        }
        q = pick(actor, slot);
    }
    if (kind == 34) {
        q = pick(actor, 7);
        if (save_preview(actor) || member(actor) == 0) {
            U k = weapon_kind(actor);
            select_files(q && k < 15 ? weapon_look(k) : 0);
        }
    }
    if (kind == 34 || ((kind == 42 || kind == 44) && slot < 5)) {
        Binding *b = binding(actor);
        if (b) {
            if (kind == 34) {
                // The glaive uses an independent kind 36 ticket for the Kinsect.
                b->file[7] = q;
                b->file[8] = slot == 13 ? 0 : q;
            } else
                b->file[slot] = q;
        }
    }
    if (q) {
        LOG("request actor=%x ticket=%u slot=%u kind=%u model=%u file=%u", actor, ticket_no, slot, kind,
            number, q);
        number = archive_ticket(q, false);
    }
    return ticket(actor, ticket_no, kind, slot, number);
}
static U route_path(U mgr, U out, U kind, U slot, U number) {
    bool variant = room_live && kind == 44 && room_ticket(number);
    U q = number >> 31 && (variant || !(number & 1)) ? (number & 0x7fffffffu) >> 1 : 0;
    if (!q || q > nfiles || (kind != 42 && kind != 44 && kind != 34 && kind != 47))
        return path_builder(mgr, out, kind, slot, number);
    char name[20];
    snprintf(name, sizeof name, "arc\\h%c\\%03u", variant ? 'r' : 'w', q);
    memcpy(G2H(workbuf+16), name, strlen(name)+1);
    CALL(GU(0x7c8ce0),out,workbuf,workbuf+16);
    return 1;
}
#include "mount.inc"
static _Thread_local U active_file, active_slot, sequence, prepared_model;
static struct {
    U actor, file;
    RmScopedReadV1 name;
} model_views[9];
static void remember_model(U actor,U slot,U file,U resource){
    if(!forge || slot>=9 || !file || !resource || !with_plugin[arcs[file].look])return;
    const char *path=G2H(resource+8);
    size_t len=strnlen(path,64);
    if (len >= 64 || !hw_resource_id(path, &len)) return;
    RmScopedReadV1 alias={.address=resource+8,.size=64};
    memcpy(alias.data,path,len);
    model_views[slot]=(typeof(*model_views)){actor,file,alias};
    LOG("NRO model slot=%u %s",slot,(const char*)alias.data);
}
static U part_resources(U actor, U slot, U part) {
    U prev = active_file, old = active_slot, order = sequence;
    Binding *b = binding(actor);
    active_file = b && slot < 9 ? b->file[slot] : 0;
    if (!b && (slot == 0 || slot == 4)) {
        U i = cat_index(actor);
        if (i < CAT_SLOTS && cat_bindings[i].actor == actor)
            active_file = cat_bindings[i].file[slot / 4];
    }
    active_slot = slot;
    sequence = 0;
    U outer_model = prepared_model;
    prepared_model = 0;
    if (slot == 8 && weapon_kind(actor) == 13)
        active_file = 0;
    U r = prepare(actor, slot, part);
    remember_model(actor,slot,active_file,prepared_model);
    if (slot == 7 || slot == 8)
        apply_mount(actor, slot, part, active_file, prepared_model);
    prepared_model = outer_model;
    active_file = prev;
    active_slot = old;
    sequence = order;
    return r;
}
static U read_resource(U manager, U key) {
    if (!active_file)
        return lookup(manager, key);
    U type = (key && key <= 0x106d0) ? AT(base + 0x15a0ce4 + key * 8) : 0;
    Archive *a = arcs + active_file;
    U no = sequence++;
    if (!no)
        type = MOD;
    else if (active_slot <= 4) {
        if (type != CTC && type != CCL && type != XFS) {
            if (no == 1 && active_slot != 3)
                type = CTC;
            else if (active_slot == 4 && no == 2)
                type = CCL;
            else if (active_slot == 4 && no == 3)
                type = XFS;
        }
    }
    if (type != MOD && type != CTC && type != CCL && type != XFS)
        return lookup(manager, key);
    U hash = a->hash[active_slot == 8];
    if (!hash)
        return 0;
    U cache = AT(base + 0x2126a64);
    if (!cache)
        return 0;
    U fn = AT(AT(cache) + 56);
    U res = CALL(fn,cache, fn, hash, type);
    LOG("supply file=%u part=%u key=%x type=%x hash=%x result=%x", active_file, active_slot, key, type,
        hash, res);
    if (type == MOD)
        prepared_model = res;
    return res;
}
#include "effects.inc"
#include "swap.inc"
static HwSelectionV1 selection;
static bool selection_live;
static void capture_selection(U actor,U look,U k,U weapon,U mode,bool card,bool waiting){
    struct Model *m=expression_for[owner[look]];
    U bits=(card?HW_SAVE_CARD:in_quest?HW_QUEST:0) |
           (!card && BYTE(actor+0x114c)?HW_DRAWN:0) |
           (current_waist_hidden()?HW_WAIST_HIDDEN:0) |
           (waiting?HW_SWITCHING:0) | (with_plugin[weapon]?HW_LEGACY_NRO:0) |
           (hide_sheathed?HW_HIDE_SHEATHED:0) | (m?HW_EXPRESSION:0) | (m && m->voice?HW_VOICE:0);
    HwSelectionV1 v={.size=sizeof v,.abi=1,.flags=bits,.weapon_kind=k<15 && k!=5?k:UINT32_MAX,
        .weapon_model=weapon?looks[weapon].model:UINT32_MAX,.weapon_key=looks[weapon].id,
        .outfit_key=looks[look].id,.mount_mode=mode};
    // Actor updates can run between host.frame consumers. Keep the last
    // confirmed plugin state only for the same actor, scene and selection.
    static U captured_actor;
    if(selection_live && captured_actor==actor && !((bits^selection.flags)&(HW_SAVE_CARD|HW_QUEST))){
        if(selection.weapon_kind==v.weapon_kind && selection.weapon_key==v.weapon_key)
            v.flags|=selection.flags&HW_WEAPON_NRO_ACTIVE;
        if(selection.outfit_key==v.outfit_key)
            v.flags|=selection.flags&HW_OUTFIT_NRO_ACTIVE;
    }
    captured_actor=actor;
    memcpy(v.weapon_tag,looks[weapon].tag,sizeof v.weapon_tag);
    memcpy(v.outfit_tag,looks[look].tag,sizeof v.outfit_tag);
    selection=v;
    selection_live=true;
}
RM_NATIVE_EXPORT int hw_query_v1(HwSelectionV1 *out,U capacity){
    if(!out || capacity<sizeof(*out))return -1;
    if(!active || !selection_live || frame-local_frame>3){
        *out=(HwSelectionV1){.abi=1,.size=sizeof(*out),.weapon_kind=UINT32_MAX,.weapon_model=UINT32_MAX};
        return 0;
    }
    *out=selection;return 1;
}
static U update_actor(U a) {
    // The save model borrows local choices, never the live player's refresh
    // state. Type 2 is shared with other menus, so keep save_preview scoped.
    static U last[5], seen[5], w[5], armor[5], mount[5];
    static bool hidden[5];
    bool preview = save_preview(a);
    if (preview) {
        preview_frame = frame;
        preview_actor = a;
    }
    U m = preview ? 4 : member(a);
    if (preview || m < 4) {
        U player = preview ? 0 : m;
        if (!player) {
            bool was_playing=in_quest;
            track_hunter(a, preview);
            local_frame = frame;
            local_actor = a;
            if (fx_actor != a || frame-fx_seen > 3) {
                fx.kind = 0;
                fx_begin_quest = 0;
                if (!was_playing && in_quest && (player_look()!=choices[0] ||
                    (looks[player_look()].part[WAIST] && current_waist_hidden() != waist_hidden[choices[0]])))
                    fx_begin_quest = a;
            }
            fx_actor = preview ? 0 : a;
            fx_seen = frame;
        }
        U outfit = hunter_look(player);
        U kind = weapon_kind(a), weap = player == 0 && kind < 15 ? weapon_look(kind) : 0;
        U mode = weap ? mount_mode[kind] : 0;
        if(!player)capture_selection(a,outfit,kind,weap,mode,preview,
            (last[m]==a && seen[m]!=revision) || swaps[m].actor==a || part_state(a,7)>PART_READY);
        if (last[m] != a) {
            swaps[m] = (Swap){0};
            poses[m].owner = 0;
            last[m] = a;
            mount[m] = mode;
            w[m] = weap;
            armor[m] = outfit;
            seen[m] = revision;
            hidden[m] = !player && current_waist_hidden();
        }
        if (seen[m] != revision) {
            U dirty = (armor[m] != outfit ? 62 : 0) | (w[m] != weap || mount[m] != mode ? 1 : 0);
            // Refresh the arm attachment through GU after a full outfit swap.
            if (kind == 13 && (dirty & 62))
                dirty |= 1;
            bool idle = true;
            for (U slot = 0; slot < 9; slot++) {
                if (slot == 5 || slot == 6 || !(dirty & (slot < 5 ? 62 : 1)))
                    continue;
                U p = AT(a + 0x2384 + 4 * slot);
                if (p && AT(p + 0x1378) > 1)
                    idle = false;
            }
            if (idle) {
                if (dirty) begin_swap(a, m, dirty, hidden[m]);
                if (!player && !preview) {
                    if ((dirty & 62) && swaps[m].actor == a)
                        start_fx(a,next_effect,false,false);
                    else if (!(dirty & 62) && hidden[m] != current_waist_hidden())
                        start_fx(a,next_effect,true,false);
                }
                hidden[m] = !player && current_waist_hidden();
                AT(a + 0x2480) |= dirty;
                LOG("refresh %x member=%u bits=%x", a, m, dirty);
                mount[m] = mode;
                w[m] = weap;
                armor[m] = outfit;
                seen[m] = revision;
            }
        }
    } else if (BYTE(a + 0x13cc) & 8)
        update_cat(a);
    return step(a);
}
#include "hide_weapon.inc"
// First-draw initialization runs before visibility filtering so a hidden
// split waist will already have a pose if the player reveals it later.
static void (*draw_part)(U, U);
static void visible_part(U part, U context) {
    if (AT(part) == GU(0x1751ee0)) {
        U actor = AT(part + 0x30);
        first_armor_draw(actor,part);
        if (fx_begin_quest && actor == fx_begin_quest) {
            fx_begin_quest=0;
            if (!fx.kind) start_fx(actor,next_effect,player_look()==choices[0],true);
        }
        if (fx.kind && fx.actor == actor) capture_fx(actor,context);
        bool card = actor && actor == preview_actor && card_open && frame - card_frame <= 2;
        const Binding *bound = card ? &preview_binding : bindings;
        if (actor && bound->actor == actor && AT(actor + 0x2384 + 4 * WAIST) == part &&
            (card || member(actor) == 0)) {
            // Tickets already name the incoming files while GU is still
            // drawing the previous model. Keep its split part in sync.
            const Swap *job = &swaps[card ? 4 : 0];
            if (job->actor == actor && (job->mask & BODY_SLOTS)) {
                if (job->old_waist_hidden) return;
            } else if (current_waist_hidden() &&
                       bound->file[WAIST] == looks[player_look()].part[WAIST])
                return;
        }
    }
    U hw_mode = __atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED);
    if (!update_parts_orig && hw_mode && AT(part) == GU(0x1752088)) {
        U a = AT(part + 0x30);
        if ((member(a) == 0 || save_preview(a)) && (hw_mode == HIDE_WEAP_ALWAYS || !BYTE(a + 0x114c)) &&
            (AT(a + 0x23a0) == part || (AT(a + 0x23a4) == part && weapon_kind(a) != 13)))
            return;
    }
    draw_part(part, context);
}
static void install_visibility(void) {
    motion_supported = AT(GU(0x93a0a4))==0xe3800002 && AT(GU(0x95123c))==0xe92d4ff0 &&
                       AT(GU(0x951250))==0xe59944a4 && AT(GU(0x951578))==0xe58b1580;
    LOG("motion continuity ready=%u",motion_supported);
    if (AT(GU(0x303c0c)) == 0xea08d864 && AT(GU(0x539da4)) == 0xe92d4830)
        LINK(0x539da4, visible_part, draw_part);
    if (AT(GU(0x27bdd8)) == 0xe92d47f0u)
        LINK(0x27bdd8, update_parts, update_parts_orig);
    else
        LOG("cPlayer::updateParts unexpected prologue=%08x, using fallback", AT(GU(0x27bdd8)));
    pose_supported = draw_part && advance_parts && request_extra && pose_build();
    if (pose_supported && fx_build())
        LINK(0xbb0758,fx_commit,commit_scene);
    LOG("scene effects ready=%u",!!commit_scene);
    LOG("armor first pose ready=%u", pose_supported);
    LOG("weapon visibility ready=%u dual_layer=%u hide=%u", !!(update_parts_orig || draw_part), !!update_parts_orig, hide_sheathed);
}
static bool install_routes(void) {
    LINK(0x3da8fc, title_tick, title_update);
    LINK(0x3e21b8, card_tick, card_update);
    LINK(0x15339c, route_path, path_builder);
    LINK(0x152960, read_resource, lookup);
    LINK(0x288d10, part_resources, prepare);
    LINK(0x27b34c, route_ticket, ticket);
    LINK(0x2861f0, update_actor, step);
    if (AT(GU(0x288954)) == 0xe92d4ff0 && AT(GU(0x288958)) == 0xe24dd014 &&
        AT(GU(0x288c18)) == 0xe92d4070 && AT(GU(0x289a9c)) == 0xe7c9049f &&
        AT(GU(0x27b3c0)) == 0xe0800101 && AT(GU(0x27ba64)) == 0xe30103d0 &&
        AT(GU(0x27bacc)) == 0xe5901150 && AT(GU(0x27bb54)) == 0xe3a00003 &&
        AT(GU(0x27b410)) == 0xe92d4ff0 && AT(GU(0x27b414)) == 0xe24dd004) {
        LINK(0x27b410, request_once, request_extra);
        LINK(0x288954, finish_swap, advance_parts);
    }
    LOG("smooth swap ready=%u", advance_parts && request_extra);
    return path_builder && lookup && prepare && ticket && step;
}
