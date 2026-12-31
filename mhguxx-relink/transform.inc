// Each outfit owns its rules. Configuration contains only catalogue indices
// in memory, translated to persistent IDs in the settings record.
enum { LOW_HP, VALOR, QUEST_START, FAINT_1, FAINT_2, TRIGGER_COUNT };
enum { PREVIEW_OFF, PREVIEW_NORMAL, PREVIEW_HP, PREVIEW_VALOR, PREVIEW_BOTH,
       PREVIEW_START, PREVIEW_FIRST, PREVIEW_SECOND, PREVIEW_COUNT };
enum { DEFAULT_THRESHOLD = 40, MAX_FAINTS = 2 };
enum { FX_INHERIT, FX_BURST, FX_CLOTH, FX_OFF };
static U default_effect = FX_OFF, next_effect;
typedef struct {
    U mode, target, waist, effect;
} Rule;
typedef struct {
    Rule rules[TRIGGER_COUNT];
    U threshold, parent, effect;
} Profile;
static Profile *profiles;
static U *visited;
static U edit_look, preview_mode, preview_hp = DEFAULT_THRESHOLD;
static bool in_quest, was_card, valor_active, fainting, alive_seen;
static U local_frame, hp, max_hp, faints;
static U faint_sources[MAX_FAINTS];

// A live reference inherits only conditions that have no local override.
// A local block also suppresses a quest-stage fallback.
typedef struct {
    const Rule *rule;
    U subject, owner, event;
} RuleRef;
static bool valid_parent(U subject, U parent) {
    for (U depth = 0; parent; ++depth) {
        if (parent == subject || depth >= count) return false;
        parent = profiles[parent].parent;
    }
    return true;
}
static RuleRef rule_for(U subject, U event) {
    U id = subject;
    for (U depth = 0; depth < count && !profiles[id].rules[event].mode && profiles[id].parent; ++depth)
        id = profiles[id].parent;
    return (RuleRef){&profiles[id].rules[event],subject,id,event};
}
static bool enabled_rule(const Rule *rule) {
    return rule->mode == SWITCH_OUTFIT || rule->mode == SWITCH_WAIST;
}
// An outfit chosen by the quest stage may specialize the base profile.
// Only the first temporary step falls back to the base. Later steps
// must be defined by the transformed outfit (or its explicit parent).
static RuleRef stage_rule(U current, U base_id, U event) {
    RuleRef ref = rule_for(current,event);
    if (!ref.rule->mode && current != base_id)
        ref = rule_for(base_id,event);
    return ref;
}
// Keep the source of an override so the waist shortcut edits the right rule.
typedef struct {
    U look, base_id;
    bool hidden;
    RuleRef outfit_rule, waist_rule, stage;
} Form;
static Form displayed;
static U configured_look;
static U look_effect(U id) {
    return profiles[id].effect ? profiles[id].effect : default_effect;
}
// An inherited condition can have a personal animation without cloning
// the action or freezing the referenced target.
static U rule_effect(RuleRef ref) {
    const Rule *local=&profiles[ref.subject].rules[ref.event];
    if (local->effect) return local->effect;
    if (ref.rule->effect) return ref.rule->effect;
    return look_effect(ref.owner);
}
static U form_effect(const Form *before, const Form *after) {
    bool waist=before->look==after->look;
    RuleRef ref=waist ? after->waist_rule : after->outfit_rule;
    RuleRef old=waist ? before->waist_rule : before->outfit_rule;
    // A manual change of the base should not replay the old base's rule.
    if (before->base_id != after->base_id) old=(RuleRef){0};
    // A new quest stage can undo a temporary outfit by changing only
    // the waist. The new event owns that transition.
    if (after->stage.rule && before->stage.rule!=after->stage.rule &&
        after->stage.event>=FAINT_1 && (!ref.rule || ref.event>=QUEST_START))
        return rule_effect(after->stage);
    // Leaving a temporary form replays that trigger, even when the
    // destination still belongs to a persistent quest stage.
    bool leaving=old.rule && old.event<=VALOR && ref.rule && ref.event>=QUEST_START &&
                 ref.rule==before->stage.rule;
    if (!ref.rule && waist && after->outfit_rule.rule!=before->outfit_rule.rule)
        ref=after->outfit_rule;
    if ((!ref.rule || leaving) && old.rule) ref=old;
    return ref.rule ? rule_effect(ref) : look_effect(after->look);
}
static U player_look(void) { return ft_editor & FT_ARMOR ? 0 : displayed.look; }
static U hunter_look(U m) { return m ? menu_look(MENU_HUNTER+m,choices[m]) : player_look(); }
static bool current_waist_hidden(void) {
    return displayed.hidden && looks[player_look()].part[WAIST];
}
static U threshold(U id) {
    return profiles[id].threshold ? profiles[id].threshold : DEFAULT_THRESHOLD;
}
// Changing a borrowed rule through a shortcut creates a local override.
static Rule *personal_rule(RuleRef ref) {
    Rule *local = &profiles[ref.subject].rules[ref.event];
    if (ref.owner != ref.subject) {
        U effect=local->effect;
        *local = *ref.rule;
        if (effect) local->effect=effect;
        if (ref.event == LOW_HP)
            profiles[ref.subject].threshold = threshold(ref.owner);
    }
    return local;
}
static bool can_preview(void) {
    return !in_quest && local_frame && frame - local_frame <= 2;
}
static bool can_preview_key(void) {
    U id = choices[0];
    const Rule *start = rule_for(id,QUEST_START).rule;
    if (start->mode == SWITCH_OUTFIT) id = start->target;
    return can_preview() && (preview_mode || enabled_rule(stage_rule(id,choices[0],VALOR).rule));
}
static void apply_rule(Form *form, RuleRef ref) {
    const Rule *rule = ref.rule;
    if (ref.event>=QUEST_START && enabled_rule(rule)) form->stage=ref;
    if (rule->mode == SWITCH_OUTFIT) {
        bool same = form->look == rule->target;
        form->look = rule->target;
        form->hidden = waist_hidden[form->look];
        form->outfit_rule = ref;
        form->waist_rule = same ? ref : (RuleRef){0};
    } else if (rule->mode == SWITCH_WAIST) {
        form->hidden = !form->hidden;
        form->waist_rule = ref;
    } else {
        return;
    }
    if (rule->waist != FOLLOW_LOOK) {
        form->hidden = rule->waist == HIDE_WAIST;
        form->waist_rule = ref;
    }
}

// Replay the (at most two) once-per-faint events, keeping temporary
// transformations out of the next life unless explicitly selected as a target.
static void apply_faints(Form *form, U start, U number, bool preview) {
    for (U i = 0; i < number; ++i) {
        U event = FAINT_1 + i;
        U source = preview ? form->look : faint_sources[i];
        RuleRef ref = stage_rule(source,form->look,event);
        if (!ref.rule->mode)
            ref = rule_for(start,event);
        apply_rule(form,ref);
    }
}

// Resolve from the persistent stage, not last frame's result. This also
// unwinds multi-step changes after healing or leaving Valor. A cycle stops
// at the last distinct outfit. Waist adjustments never trigger recursion.
static void apply_conditions(Form *form, U start, U life, U maximum, bool brave) {
    if (!brave && (!life || !maximum)) return;
    memset(visited, 0, ((size_t)count/32+1)*sizeof *visited);
    for (;;) {
        U source = form->look;
        visited[source / 32] |= 1u << (source % 32);
        RuleRef ref = stage_rule(source,start,LOW_HP);
        if (!enabled_rule(ref.rule) || !life || !maximum || life * 100 > maximum * threshold(ref.owner)) {
            if (!brave) return;
            ref = stage_rule(source,start,VALOR);
            if (!enabled_rule(ref.rule)) return;
            brave = false;
        }
        const Rule *rule = ref.rule;
        U next = rule->target;
        if (rule->mode == SWITCH_OUTFIT && next != source &&
            (visited[next / 32] & (1u << (next % 32))))
            return;
        apply_rule(form, ref);
        if (rule->mode != SWITCH_OUTFIT || source == next)
            return;
        start = next;
    }
}
static void resolve_form(void) {
    uint64_t hover = __atomic_load_n(&menu_hover,__ATOMIC_ACQUIRE);
    bool hovering_player = (hover >> 32) == MENU_HUNTER;
    U start = preview_mode ? edit_look : choices[0];
    Form form = {.look = start, .base_id = start, .hidden = waist_hidden[start]};
    if (in_quest || preview_mode > PREVIEW_NORMAL)
        apply_rule(&form, rule_for(start,QUEST_START));
    if (preview_mode >= PREVIEW_FIRST) {
        apply_faints(&form, start, preview_mode - PREVIEW_FIRST + 1, true);
    } else if (preview_mode) {
        bool low = preview_mode == PREVIEW_HP || preview_mode == PREVIEW_BOTH;
        bool brave = preview_mode == PREVIEW_VALOR || preview_mode == PREVIEW_BOTH;
        apply_conditions(&form, start, low ? preview_hp : 0, 100, brave);
    } else if (in_quest) {
        apply_faints(&form, start, faints, false);
        if (!fainting && hp)
            apply_conditions(&form, start, hp, max_hp, valor_active);
    }
    configured_look = form.look;
    if (hovering_player) {
        U look = (U)hover;
        form = (Form){.look = look, .base_id = look, .hidden = waist_hidden[look]};
    }
    bool changed = form.look != displayed.look || form.hidden != displayed.hidden;
    if (changed) next_effect = hovering_player ? FX_OFF : form_effect(&displayed,&form);
    displayed = form;
    if (changed) {
        revision++;
        LOG("form base=%u look=%u hidden=%u hp=%u/%u valor=%u faints=%u preview=%u",
            start,form.look,current_waist_hidden(),hp,max_hp,valor_active,faints,preview_mode);
    }
}
static void set_menu_hover(U slot,U look){
    uint64_t value=((uint64_t)slot<<32)|look;
    if(value==__atomic_load_n(&menu_hover,__ATOMIC_ACQUIRE))return;
    uint64_t previous=__atomic_exchange_n(&menu_hover,value,__ATOMIC_ACQ_REL);
    if(slot==MENU_HUNTER || (previous>>32)==MENU_HUNTER){
        resolve_form();
        next_effect=FX_OFF;
    }
    if(slot)LOG("menu preview slot=%u look=%u",slot,look);
    else LOG("menu preview cleared");
}
static void stop_preview(void) {
    if (preview_mode) {
        preview_mode = PREVIEW_OFF;
        resolve_form();
    }
}
static void change_waist(bool hidden) {
    U id = player_look();
    if (displayed.waist_rule.rule)
        personal_rule(displayed.waist_rule)->waist = hidden ? HIDE_WAIST : SHOW_WAIST;
    else
        waist_hidden[id] = hidden;
    resolve_form();
    LOG("waist look=%u hidden=%u", id, current_waist_hidden());
}
static void select_profile(U id) {
    edit_look = id;
    preview_hp = threshold(rule_for(id,LOW_HP).owner);
}
static void equip_player(U id) {
    if (displayed.outfit_rule.rule && displayed.outfit_rule.event == VALOR) {
        personal_rule(displayed.outfit_rule)->target = id;
    } else {
        preview_mode = PREVIEW_OFF;
        choices[0] = id;
        select_profile(id);
        // Keep the quest count when choosing a different starting profile.
        for (U i = 0; i < faints; ++i)
            faint_sources[i] = id;
    }
    resolve_form();
}
static void track_hunter(U actor, bool card) {
    // GU 1.4.0. Match the quest actor's Valor getter before reading quest
    // fields. The health HUD at 0x64588c reads the current and max values.
    bool playing = !card && AT(actor) && AT(AT(actor) + 0x1b0) == GU(0x269338);
    bool changed = playing != in_quest || card != was_card;
    if ((playing || card) && ft_editor) {
        ft_editor = 0;
        ++revision;
    }
    if (changed) {
        in_quest = playing;
        was_card = card;
        preview_mode = PREVIEW_OFF;
        hp = max_hp = faints = 0;
        alive_seen = fainting = valor_active = false;
    }
    if (!playing) {
        if (changed) resolve_form();
        return;
    }
    int life = (int16_t)LD16(actor + 0x13d6);
    int maximum = (int16_t)LD16(actor + 0x13d8);
    U action = (uint16_t)LD16(actor + ACT_GROUP) & 0x7fff;
    bool brave = (AT(actor + 0x2844) & 0x40000) != 0;
    if (maximum <= 0 || life > maximum) {
        if (changed) resolve_form();
        return;
    }
    if (life <= 0) {
        // GU enters group 0x100 on a real hunter faint and 0x200 on return.
        // Keep the previous live form until the death action is confirmed.
        if (!alive_seen || fainting || action != 0x100) {
            if (changed) resolve_form();
            return;
        }
        bool advance = faints < MAX_FAINTS;
        if (advance)
            faint_sources[faints++] = displayed.look;
        fainting = true;
        hp = 0;
        max_hp = maximum;
        valor_active = false;
        resolve_form();
        if (advance)
            LOG("faint count=%u look=%u hidden=%u",faints,player_look(),current_waist_hidden());
        return;
    }
    if (action == 0x100) {
        if (changed) resolve_form();
        return;
    }
    alive_seen = true;
    if (hp == (U)life && max_hp == (U)maximum && valor_active == brave && !fainting)
        return;
    fainting = false;
    hp = life;
    max_hp = maximum;
    valor_active = brave;
    resolve_form();
}
