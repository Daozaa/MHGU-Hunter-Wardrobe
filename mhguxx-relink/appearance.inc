#include "transform.inc"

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
    cat->file[piece] = looks[menu_look(MENU_CAT+i,cats[i])].part[piece * 4];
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
        if (!cat->requested[j] || cat->file[j] == looks[menu_look(MENU_CAT+i,cats[i])].part[slot])
            continue;
        U part = AT(actor + 0x2384 + 4 * slot);
        if (part && AT(part + 0x1378) <= 1)
            CALL(GU(0x2899fc),actor,slot,cat->number[j]);
    }
}
