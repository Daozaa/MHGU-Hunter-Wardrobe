// GU 1.4.0. Bind one model request to one ticket, keeping GU's native part lifecycle.
static U (*ticket)(U, U, U, U, U);
static U (*path_builder)(U, U, U, U, U);
static U (*prepare)(U, U, U);
static U (*lookup)(U, U);
static U (*step)(U);
static U revision = 1;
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
static U pick(U actor, U slot) {
    U m = member(actor);
    if (m > 3)
        return 0;
    if (slot < 5)
        return looks[choices[m]].part[slot];
    if (m == 0 && (slot == 7 || slot == 8)) {
        U k = weapon_kind(actor);
        if (k < 15)
            return looks[weapons[k]].part[0];
    }
    return 0;
}
// GU can finish an earlier asynchronous ticket after the player chooses another outfit.
// Keep the ticket's ARC until the corresponding part has consumed its resources.
typedef struct {
    U actor, file[9];
} Binding;
static Binding bindings[4];
static Binding *binding(U actor) {
    U m = member(actor);
    if (m >= 4)
        return 0;
    Binding *b = bindings + m;
    if (b->actor != actor) {
        b->actor = actor;
        for (U i = 0; i < 9; i++)
            b->file[i] = 0;
    }
    return b;
}
static U route_ticket(U actor, U ticket_no, U kind, U slot, U number) {
    U q = 0;
    if ((kind == 42 || kind == 44) && slot < 5)
        q = pick(actor, slot);
    if (kind == 34) {
        q = pick(actor, 7);
        if (member(actor) == 0) {
            U k = weapon_kind(actor);
            select_files(q && k < 15 ? weapons[k] : 0);
        }
    }
    if (kind == 34 || ((kind == 42 || kind == 44) && slot < 5)) {
        Binding *b = binding(actor);
        if (b) {
            if (kind == 34)
                b->file[7] = b->file[8] = q;
            else
                b->file[slot] = q;
        }
    }
    if (q) {
        LOG("request actor=%x ticket=%u slot=%u kind=%u model=%u file=%u", actor, ticket_no, slot, kind,
            number, q);
        number = 0x48570000u + q;
    }
    return ticket(actor, ticket_no, kind, slot, number);
}
static U route_path(U mgr, U out, U kind, U slot, U number) {
    U q = number - 0x48570000u;
    if (!q || q > nfiles || (kind != 42 && kind != 44 && kind != 34))
        return path_builder(mgr, out, kind, slot, number);
    char name[] = "arc\\hw\\000";
    digits(name + 7, q);
    ((U (*)(U, const char *, ...))GU(0x7c8ce0))(out, "%s", name);
    return 1;
}
static U active_file, active_slot, sequence, prepared_model;
static U part_resources(U actor, U slot, U part) {
    U prev = active_file, old = active_slot, order = sequence;
    Binding *b = binding(actor);
    active_file = b && slot < 9 ? b->file[slot] : 0;
    active_slot = slot;
    sequence = 0;
    U outer_model = prepared_model;
    prepared_model = 0;
    U r = prepare(actor, slot, part);
    // Renderer callbacks may check the original model path. Wait until
    // material resolution is complete. Leave cache keys and MRLs private.
    if (prepared_model && slot >= 7 && slot <= 8) {
        U k = weapon_kind(actor);
        if (k < 15 && with_plugin[weapons[k]]) {
            char *name = (char *)(prepared_model + 8);
            U n = 0;
            while (n < 64 && name[n])
                n++;
            if (n < 64 && n >= 6 && prefix(name + n - 6, "_HW"))
                name[n - 6] = 0;
        }
    }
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
    U res = ((U (*)(U, U, U, U))fn)(cache, fn, hash, type);
    LOG("supply file=%u part=%u key=%x type=%x hash=%x result=%x", active_file, active_slot, key, type,
        hash, res);
    if (type == MOD && active_slot >= 7)
        prepared_model = res;
    return res;
}
static U update_actor(U a) {
    static U last[4], seen[4], w[4], armor[4];
    U m = member(a);
    if (m < 4) {
        U kind = weapon_kind(a), weap = m == 0 && kind < 15 ? weapons[kind] : 0;
        if (last[m] != a) {
            last[m] = a;
            w[m] = weap;
            armor[m] = choices[m];
            seen[m] = revision;
        }
        if (seen[m] != revision) {
            U dirty = (armor[m] != choices[m] ? 62 : 0) | (w[m] != weap ? 1 : 0);
            bool idle = true;
            for (U slot = 0; slot < 9; slot++) {
                if (slot == 5 || slot == 6 || !(dirty & (slot < 5 ? 62 : 1)))
                    continue;
                U p = AT(a + 0x2384 + 4 * slot);
                if (p && AT(p + 0x1378) > 1)
                    idle = false;
            }
            if (idle) {
                AT(a + 0x2480) |= dirty;
                LOG("refresh %x member=%u bits=%x", a, m, dirty);
                w[m] = weap;
                armor[m] = choices[m];
                seen[m] = revision;
            }
        }
    }
    return step(a);
}
#define LINK(off, handler, original)                                                                    \
    forge_hook_create((void *)GU(off), (void *)handler, (void *)&original)
static bool install_routes(void) {
    LINK(0x15339c, route_path, path_builder);
    LINK(0x152960, read_resource, lookup);
    LINK(0x288d10, part_resources, prepare);
    LINK(0x27b34c, route_ticket, ticket);
    LINK(0x2861f0, update_actor, step);
    return path_builder && lookup && prepare && ticket && step;
}
