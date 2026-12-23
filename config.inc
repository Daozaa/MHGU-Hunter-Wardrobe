// First 100 bytes retain HWC3 offsets. Store path IDs, never scan indices or live battle state.
typedef struct {
    U source, target[TRIGGER_COUNT], parent;
    Byte mode_waist[TRIGGER_COUNT], percent, reserved[2];
} SavedProfile;
typedef struct {
    ConfigHeader header;
    U data[21], expression;
    U hotkeys, cat_id[CAT_SLOTS], mode, brave_id, waist, hidden[CAP];
    SavedProfile saved[CAP + 1];
} OutfitRecord;
enum { HWC3_SIZE = 100, HWC4_SIZE = 924, HWC3 = 0x33574348, HWC4 = 0x34574348, HWC5 = 0x35574348 };
_Static_assert(sizeof(OutfitRecord) == HWC4_SIZE + (CAP + 1) * 36, "settings layout");
static U match_look(U key, U kind) {
    if (!key) return 0;
    U match = 0;
    for (U j = 1; j <= count; j++) {
        if (looks[j].weapon != kind) continue;
        if (key == looks[j].id) return j;
        if (key == other_id[j]) match = match ? CAP + 1 : j;
    }
    if (!match || match > CAP) return 0;
    LOG("restored alternate path encoding look=%u",match);
    return match;
}
static const char *const choice_files[]={"savedata:/hunter_wardrobe_a.bin","savedata:/hunter_wardrobe_b.bin"};
static OutfitRecord selected_record, scratch_record;

// Retire the old screen fade (3). Keep the on-disk OFF value 4 in HWC5.
static U read_style(U v) { return v >= 3 ? FX_OFF : v; }
static U write_style(U v) { return v == FX_OFF ? 4 : v; }
static void save_profiles(void) {
    U n = 0;
    for (U id = 0; id <= count; ++id) {
        if (looks[id].weapon) continue;
        SavedProfile *record = &selected_record.saved[n++];
        record->source = looks[id].id;
        record->percent = threshold(id);
        record->parent = looks[profiles[id].parent].id;
        // Six base-five digits fit in HWC5's two reserved bytes.
        U effects = write_style(profiles[id].effect);
        for (U event = 0; event < TRIGGER_COUNT; ++event) {
            const Rule *rule = &profiles[id].rules[event];
            record->target[event] = looks[rule->target].id;
            record->mode_waist[event] = rule->mode | (rule->waist << 2);
            effects = effects * 5 + write_style(rule->effect);
        }
        record->reserved[0] = effects;
        record->reserved[1] = effects >> 8;
    }
    while (n <= CAP)
        selected_record.saved[n++].percent = 0;
}
static void load_profiles(void) {
    for (U j = 0; j <= CAP; ++j) {
        const SavedProfile *record = &selected_record.saved[j];
        if (!record->percent) break;
        U id = match_look(record->source, 0);
        if (record->source && !id) continue;
        Profile *profile = &profiles[id];
        U parent = match_look(record->parent,0);
        if (valid_parent(id,parent)) profile->parent = parent;
        profile->threshold = record->percent <= 100 ? record->percent : DEFAULT_THRESHOLD;
        U effects = record->reserved[0] | ((U)record->reserved[1] << 8);
        if (effects >= 15625) effects = 0;
        for (U event = 0; event < TRIGGER_COUNT; ++event) {
            U bits = record->mode_waist[event], key = record->target[event];
            U target = match_look(key, 0);
            if ((bits >> 2) > HIDE_WAIST)
                continue;
            if ((bits & 3) == SWITCH_OUTFIT && key && !target)
                continue;
            profile->rules[event] = (Rule){bits & 3, target, bits >> 2};
        }
        for (U event = TRIGGER_COUNT; event; --event) {
            profile->rules[event-1].effect = read_style(effects % 5);
            effects /= 5;
        }
        profile->effect = read_style(effects);
    }
}
static void import_valor(void) {
    U target = match_look(selected_record.brave_id, 0);
    if (selected_record.mode > SWITCH_WAIST || selected_record.waist > HIDE_WAIST ||
        (selected_record.mode == SWITCH_OUTFIT && selected_record.brave_id && !target))
        return;
    profiles[choices[0]].rules[VALOR] = (Rule){selected_record.mode, target, selected_record.waist};
    LOG("imported HWC4 valor source=%u mode=%u target=%u",choices[0],selected_record.mode,target);
}
static bool choices_loaded;
static U pending_save;
static void config(bool write) {
    // Bits 1 and 2 are opt-outs so older choices keep both plugin groups on by default.
    U data[21] = {0x32435748, keys | (!run_plugins << 1) | (!run_outfit_plugins << 2) |
                               (__atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED) << 3)};
    U version = 0;
    bool valid = false;
    if (write) {
        pending_save = 0;
        if (!choices_loaded || !storage_mount()) {
            config_error=true;
            LOG("settings not mounted");
            return;
        }
        for (U i=0; i<19; i++)
            data[i+2]=looks[i<4?choices[i]:weapons[i-4]].id;
        mount_config(data,true);
        cp(selected_record.data,data,sizeof(data));
        // Save manual strength only. The animated blink value changes each frame.
        U manual = auto_blink ? 0 : __atomic_load_n(&strength,__ATOMIC_RELAXED);
        selected_record.expression = (!auto_blink) | (!voice_enabled << 1) | (manual << 2);
        selected_record.hotkeys = waist_keys | (preview_keys << 1) | ((write_style(default_effect)-1) << 2) | 16u;
        for (U j=0; j<CAT_SLOTS; ++j) selected_record.cat_id[j] = looks[cats[j]].id;
        // The HWC4 Valor fields have been unused since HWC5. Never
        // interpret an imported HWC4 Valor target as a room costume.
        selected_record.mode = looks[attendants[0]].id;
        selected_record.brave_id = looks[attendants[1]].id;
        selected_record.waist = home_hidden;
        save_profiles();
        U n = 0;
        for (U j=1; j<=count; ++j)
            if (waist_hidden[j]) selected_record.hidden[n++] = looks[j].id;
        while (n < CAP) selected_record.hidden[n++] = 0;
        config_error=!record_commit(choice_files,&selected_record.header,&scratch_record.header,
                                    sizeof(selected_record),HWC5);
        forge_fs_unmountSaveData();
        LOG("choices saved=%u revision=%u", !config_error,selected_record.header.serial);
        return;
    }
    if (choices_loaded) return;
    if (storage_mount()) {
        valid=record_load(choice_files,&selected_record.header,&scratch_record.header,sizeof(selected_record),HWC5);
        if (valid) {
            version = 5;
        } else if (record_load(choice_files,&selected_record.header,&scratch_record.header,HWC4_SIZE,HWC4)) {
            version = 4;
            valid = true;
        } else {
            valid = record_load(choice_files,&selected_record.header,&scratch_record.header,HWC3_SIZE,HWC3);
        }
        forge_fs_unmountSaveData();
        choices_loaded=true;
        // Keep a change made while the user directory was still mounting.
        // Only recover the generation number in that case.
        if (config_error) return;
        if (valid) {
            cp(data,selected_record.data,sizeof(data));
            if (version >= 4) {
                waist_keys = selected_record.hotkeys & 1;
                preview_keys = (selected_record.hotkeys >> 1) & 1;
                for (U j=0; j<CAT_SLOTS; ++j) cats[j] = match_look(selected_record.cat_id[j],PALICO);
                for (U j=0; j<CAP && selected_record.hidden[j]; ++j) {
                    U id = match_look(selected_record.hidden[j],0);
                    if (id && looks[id].part[WAIST]) waist_hidden[id] = true;
                }
                LOG("HWC%u waist_key=%u preview_key=%u cats=%u/%u",
                    version,waist_keys,preview_keys,cats[0],cats[1]);
            }
            U expr = selected_record.expression;
            auto_blink = !(expr & 1);
            voice_enabled = !(expr & 2);
            set_strength(!auto_blink && (expr >> 2) <= STEPS ? expr >> 2 : 0);
            LOG("expression blink=%u voice=%u manual=%u",auto_blink,voice_enabled,expr>>2);
            LOG("choices restored revision=%u",selected_record.header.serial);
        }
    }
    if (config_error) return;
    if (!valid) {
        U f=igImFileOpen("app:/nativeNX/wardrobe/choices.bin","rb");
        valid=f && igImFileRead(data,sizeof(data),1,f)==1;
        if (f)igImFileClose(f);
    }
    if (valid && data[0] == 0x32435748) {
        for (U i=0;i<4;i++)choices[i]=0;
        for (U i=0;i<15;i++)weapons[i]=0;
        keys = data[1] & 1;
        run_plugins = !(data[1] & 2);
        run_outfit_plugins = !(data[1] & 4);
        __atomic_store_n(&hide_sheathed, (data[1] >> 3) & 1, __ATOMIC_RELAXED);
        mount_config(data, false);
        for (U i = 0; i < 19; i++) {
            if (i == 9) continue; // w05 is reserved for mount settings.
            U match = match_look(data[2 + i], i < 4 ? 0 : i - 3);
            if (i < 4)
                choices[i] = match;
            else
                weapons[i - 4] = match;
        }
        if (version == 5) {
            load_profiles();
            __atomic_store_n(&home_hidden, selected_record.waist==1,__ATOMIC_RELEASE);
            // Bit 4 marks a native-scene selection. Never auto-enable it
            // from an old overlay default. Keep outfit and rule overrides.
            U saved_style = 1 + ((selected_record.hotkeys >> 2) & 3);
            default_effect = (selected_record.hotkeys & 16u) ? read_style(saved_style) : FX_OFF;
            __atomic_store_n(&attendants[0],match_look(selected_record.mode,0),__ATOMIC_RELEASE);
            __atomic_store_n(&attendants[1],match_look(selected_record.brave_id,PALICO),__ATOMIC_RELEASE);
            LOG("restored effect=%u home=%u/%u",default_effect,attendants[0],attendants[1]);
        }
        if (version == 4) import_valor();
    }
    select_profile(choices[0]);
    resolve_form();
}
