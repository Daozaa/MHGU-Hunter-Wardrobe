// A saved choice is the normal outfit. A temporary override never overwrites it.
static bool valor_outfit(void) {
    return valor_mode == SWITCH_OUTFIT && (valor_active || valor_preview);
}
static U player_look(void) {
    return valor_outfit() ? valor_look : choices[0];
}
static U hunter_look(U m) {
    return m ? choices[m] : player_look();
}
static bool waist_override(void) {
    return (valor_active || valor_preview) && valor_mode &&
           (valor_mode == SWITCH_WAIST || valor_waist != FOLLOW_LOOK);
}
static bool current_waist_hidden(void) {
    U id = player_look();
    if (!looks[id].part[WAIST])
        return false;
    if (waist_override()) {
        if (valor_waist == FOLLOW_LOOK)
            return !waist_hidden[id];
        return valor_waist == HIDE_WAIST;
    }
    return waist_hidden[id];
}
static void change_waist(bool hidden) {
    U id = player_look();
    // If both slots use the same look, changing the brave slot should
    // still leave the normal slot intact.
    if (waist_override() || (valor_outfit() && id == choices[0]))
        valor_waist = hidden ? HIDE_WAIST : SHOW_WAIST;
    else
        waist_hidden[id] = hidden;
    LOG("waist look=%u hidden=%u valor=%u",id,hidden,valor_active || valor_preview);
}
static bool in_quest, was_card;
static U local_frame;
static bool can_preview(void) {
    return valor_mode && !in_quest && local_frame && frame - local_frame <= 2;
}
static void track_valor(U actor, bool card) {
    // The local quest actor implements the exact query used by the GU
    // Valor HUD (0x639bd0). Village actors use a different, empty getter.
    bool playing = !card && AT(actor) && AT(AT(actor) + 0x1b0) == GU(0x269338);
    bool on = playing && (AT(actor + 0x2844) & 0x40000);
    bool cancel = valor_preview && (playing || was_card != card);
    was_card = card;
    if (in_quest != playing || valor_active != on || cancel) {
        in_quest = playing;
        valor_active = on;
        if (cancel)
            valor_preview = false;
        revision++;
        LOG("valor active=%u quest=%u mode=%u look=%u hidden=%u",
            on,playing,valor_mode,player_look(),current_waist_hidden());
    }
}

// The two hired Palicoes use GU's cat-specific body and helmet tickets.
// Bind each request to its own actor and preserve the original equipment ID.
typedef struct {
    U actor, file[2], number[2];
    bool requested[2];
} CatBinding;
static CatBinding cat_bindings[CAT_SLOTS];
static U cat_index(U actor) {
    if (!actor || AT(actor + 0x13c8) > 1 || (BYTE(actor + 0x13cc) & 11) != 10)
        return CAT_SLOTS;
    U i = BYTE(actor + 0x1051);
    return i < CAT_SLOTS ? i : CAT_SLOTS;
}
static U cat_request(U actor, U slot, U number) {
    U i = cat_index(actor);
    if (i >= CAT_SLOTS)
        return 0;
    CatBinding *cat = cat_bindings + i;
    if (cat->actor != actor)
        *cat = (CatBinding){.actor = actor};
    U piece = slot == 11;
    cat->number[piece] = number;
    cat->requested[piece] = true;
    cat->file[piece] = looks[cats[i]].part[piece * 4];
    LOG("palico %u part=%u model=%u file=%u",i+1,piece*4,number,cat->file[piece]);
    return cat->file[piece];
}
static void update_cat(U actor) {
    U i = cat_index(actor);
    if (i == CAT_SLOTS || cat_bindings[i].actor != actor)
        return;
    CatBinding *cat = cat_bindings + i;
    for (U j = 0; j < 2; ++j) {
        U slot = j * 4;
        if (!cat->requested[j] || cat->file[j] == looks[cats[i]].part[slot])
            continue;
        U part = AT(actor + 0x2384 + 4 * slot);
        if (part && AT(part + 0x1378) <= 1)
            ((U (*)(U,U,U))GU(0x2899fc))(actor,slot,cat->number[j]);
    }
}
