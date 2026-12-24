// GU 1.4.0. The weapon's appearance record has three independent selectors:
// motion (+4), special behaviour (+8), and the attachment transform (+12).
// Only the last one is copied into the pending part, after GU resolves the
// model and before 0x289670 commits +0x13ac to the live part at +0x13f8.
static U mount_mode[15]; // 0 = skin, 1 = equipped weapon, 2+n = native preset n
// Purple-lib freezes row lengths at registration, before GU loads its tables.
// Contiguous preset counts observed on GU 1.4.0, including preset zero.
static const U mount_count[15] = {7, 4, 1, 4, 3, 0, 1, 2, 2, 2, 9, 15, 6, 2, 1};
static U mount_table(U manager, U kind) {
    U t = AT(manager + 0x184 + 4 * kind);
    return t && AT(t + 0x64) && AT(t + 0x64) <= 1024 && AT(t + 0x6c) ? t : 0;
}
static U mount_value(U t, U model) {
    return AT(AT(t + 0x6c) + 20 * model + 12);
}
static bool has_mount(U t, U preset) {
    for (U i = 1; i < AT(t + 0x64); i++)
        if (mount_value(t, i) == preset)
            return true;
    return false;
}
static void apply_mount(U actor, U slot, U part, U file, U model_resource) {
    if (!file || !model_resource || !part || AT(part + 0x137c) == ~0u ||
        (member(actor) != 0 && !save_preview(actor)) || AT(GU(0x289328)) != 0xebfad8a9)
        return;
    U k = weapon_kind(actor);
    if (k >= 15 || k == 5 || (slot == 8 && k == 13))
        return;
    U ref = AT(GU(0x1838bcc)), manager = ref ? AT(ref) : 0;
    if (!manager)
        return;
    // Resolve from the bound ARC, even if the menu changed while loading.
    Look *look = looks + arcs[file].look;
    U t = mount_table(manager, k), mode = mount_mode[k], src = AT(part + 0x13ac);
    if (!t || look->weapon != k + 1)
        return;
    U v = src;
    if (mode >= 2 && mode - 2 < mount_count[k] && has_mount(t, mode - 2))
        v = mode - 2;
    else if (mode != 1 && look->model && look->model < AT(t + 0x64))
        v = mount_value(t, look->model);
    LOG("mount kind=%u part=%u source=%u skin=%u mode=%u preset=%u->%u",
        k, slot, AT(part + 0x137c), look->model, mode, src, v);
    if (src != v)
        AT(part + 0x13ac) = v;
}
