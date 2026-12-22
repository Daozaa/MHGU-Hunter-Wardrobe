static Opt main_menu, party, guns, settings, mounts;
enum { SHORTCUT, OUTFIT_PLUGIN, WEAPON_PLUGIN, WEAPON_MOUNT, HIDE_SHEATHED, SETTING_COUNT };
static char const *labels[16][CAP + 1];
static U ids[16][CAP + 1], rows[16];
static const char *weapon_names[] = {"大剑", "片手剑", "大锤", "长枪", "重弩",   "轻弩",   "太刀",
                                     "斩斧", "铳枪",   "弓",   "双剑", "狩猎笛", "操虫棍", "盾斧"};
static U kind_at(U i) { return i + (i >= 5); }
// Keep HWC2 at 84 bytes. Use spare flag bits for the first seven classes,
// and the unused w05 choice for the rest. Dual blades need 17 choices.
static void mount_config(U *data, bool write) {
    static const Byte shifts[14] = {4, 8, 12, 16, 20, 24, 28, 8, 12, 16, 0, 20, 24, 28};
    for (U i = 0; i < 14; i++) {
        U k = kind_at(i), word = i < 7 ? 1 : 2 + 4 + 5, mask = k == 11 ? 255 : 15;
        if (write)
            data[word] |= (mount_mode[k] & mask) << shifts[i];
        else {
            U mode = (data[word] >> shifts[i]) & mask;
            mount_mode[k] = mode < 2 + mount_count[k] ? mode : 0;
        }
    }
}
static const char *mount_labels[] = {"跟随外观", "跟随装备", "挂点 0", "挂点 1", "挂点 2", "挂点 3",
        "挂点 4", "挂点 5", "挂点 6", "挂点 7", "挂点 8", "挂点 9", "挂点 10", "挂点 11", "挂点 12", "挂点 13", "挂点 14"};
static bool shown(void) {
    return api &&
           (api->options_shown(&main_menu) || api->options_shown(&party) || api->options_shown(&guns) ||
            api->options_shown(&settings) || api->options_shown(&mounts));
}
typedef struct { ConfigHeader header; U data[21]; U expression; } OutfitRecord;
static const char *const choice_files[]={"savedata:/hunter_wardrobe_a.bin","savedata:/hunter_wardrobe_b.bin"};
static OutfitRecord selected_record;
static bool choices_loaded;
static void config(bool write) {
    // Bits 1 and 2 are opt-outs so older choices keep both plugin groups on by default.
    U data[21] = {0x32435748, keys | (!run_plugins << 1) | (!run_outfit_plugins << 2) |
                               (__atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED) << 3)};
    OutfitRecord tmp;
    bool valid = false;
    if (write) {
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
        config_error=!record_commit(choice_files,&selected_record.header,&tmp.header,
                                    sizeof(tmp),0x33574348);
        forge_fs_unmountSaveData();
        LOG("choices saved=%u revision=%u", !config_error,selected_record.header.serial);
        return;
    }
    if (choices_loaded) return;
    if (storage_mount()) {
        valid=record_load(choice_files,&selected_record.header,&tmp.header,sizeof(tmp),0x33574348);
        forge_fs_unmountSaveData();
        choices_loaded=true;
        // Keep a change made while the user directory was still mounting.
        // Only recover the generation number in that case.
        if (config_error) return;
        if (valid) {
            cp(data,selected_record.data,sizeof(data));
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
            U key = data[2 + i], kind = i < 4 ? 0 : i - 3, match = 0;
            if (!key || i == 9) // w05 is reserved for mount settings.
                continue;
            for (U j = 1; j <= count; j++) {
                if (looks[j].weapon != kind)
                    continue;
                if (key == looks[j].id) {
                    match = j;
                    break;
                }
                if (key == other_id[j])
                    match = match ? CAP + 1 : j;
            }
            if (!match || match > CAP)
                continue;
            if (key != looks[match].id)
                LOG("restored alternate path encoding slot=%u look=%u", i, match);
            if (i < 4)
                choices[i] = match;
            else
                weapons[i - 4] = match;
        }
    }
}
static void load(void) {
    for (U i = 0; i < 16; i++)
        labels[i][0] = "原版外观";
    for (U j = 1; j <= count; j++) {
        U k = looks[j].weapon, r = ++rows[k];
        labels[k][r] = looks[j].name;
        ids[k][r] = j;
    }
    config(false);
    LOG("selected %u/%u/%u/%u", choices[0], choices[1], choices[2], choices[3]);
    LOG("settings shortcut=%u outfit_plugins=%u weapon_plugins=%u", keys, run_outfit_plugins, run_plugins);
}
static const char *title(void *c, U lang) {
    if (c == &settings)
        return "设置";
    if (c == &mounts)
        return "武器挂点";
    return c == &party ? "联机队友外观" : c == &guns ? "武器外观" : "猎人衣橱";
}
static bool row(void *c, U lang, U i, Row *r) {
    if (!active) {
        *r = (Row){"衣橱未启动", failure, 0, 0, PURPLELIB_ROW_ACTION, .flags = PURPLELIB_ROW_DISABLED};
        return i == 0;
    }
    static const char *slots[] = {"1  玩家", "2  队友", "3  队友", "4  队友"};
    static const char *enabled[] = {"关闭", "开启"};
    static const char *none[] = {"未安装"};
    if (i >= (c == &guns || c == &mounts ? 14 : c == &settings ? SETTING_COUNT : 4))
        return false;
    if (c == &mounts) {
        U k = kind_at(i);
        *r = (Row){weapon_names[i], "只影响武器外观。按 A 选择，编号为同类武器的原生挂点。",
                   mount_labels, 2 + mount_count[k], .flags = PURPLELIB_ROW_LIST};
        return true;
    }
    if (c == &settings) {
        if (i == SHORTCUT)
            *r = (Row){"切换快捷键", "按住 L (LB)，轻按十字键左或右。", enabled, 2};
        else if (i == OUTFIT_PLUGIN)
            *r = (Row){"人物插件", "运行玩家外观附带的 NRO。内置表情单独控制。仅使用可信来源。", enabled, 2};
        else if (i == WEAPON_PLUGIN)
            *r = (Row){"武器插件", "运行所选武器附带的 NRO。请只使用可信来源。", enabled, 2};
        else if (i == HIDE_SHEATHED)
            *r = (Row){"收起隐藏武器", draw_part ? "收起时隐藏自己的武器，拔出时显示。保留猎虫。"
                                                   : "当前游戏版本无法控制武器显示。",
                       enabled, 2, .flags = draw_part ? 0 : PURPLELIB_ROW_DISABLED};
        else
            *r = (Row){"武器挂点", "默认跟随外观，可按武器种类调整背负位置。", 0, 0, PURPLELIB_ROW_PAGE};
        return true;
    }
    if (c == &main_menu && i) {
        if (i == 3)
            *r = (Row){"设置", "调整切换快捷键、外观插件、武器挂点和收起时的显示。", 0, 0, PURPLELIB_ROW_PAGE};
        else
            *r = (Row){i == 1 ? "联机队友外观" : "武器外观",
                       i == 1 ? "1 与玩家外观同步，2 至 4 按其余房间席位排序。仅本机显示。"
                              : "按当前武器种类设置外观。",
                       0, 0, 4};
        return true;
    }
    U k = c == &guns ? kind_at(i) + 1 : 0, n = rows[k];
    *r = (Row){k             ? weapon_names[i]
               : c == &party ? slots[i]
                             : "玩家外观",
               n ? (k ? "按 A 选择，首项恢复原版。" : "男女猎人均可穿戴。按 A 选择，首项恢复原版。")
                 : "放入衣橱的 romfs/nativeNX/skin/mods 后重启游戏。",
               n ? labels[k] : none,
               n ? n + 1 : 1,
               n ? 0 : 3,
               0,
               0,
               0,
               0,
               n ? 2 : 4};
    return true;
}
static U get(void *c, U i) {
    if (!active) return 0;
    if (c == &mounts)
        return mount_mode[kind_at(i)];
    if (c == &settings && i == HIDE_SHEATHED)
        return draw_part && __atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED);
    if (c == &settings)
        return i == SHORTCUT ? keys : i == OUTFIT_PLUGIN ? run_outfit_plugins :
               i == WEAPON_PLUGIN ? run_plugins : 0;
    if (c == &main_menu && i)
        return 0;
    U k = c == &guns ? kind_at(i) + 1 : 0, v = k ? weapons[k - 1] : choices[i];
    for (U p = 1; p <= rows[k]; p++)
        if (ids[k][p] == v)
            return p;
    return 0;
}
static void choose(void *c, U i, U v) {
    if (!active) return;
    U k = c == &guns ? kind_at(i) + 1 : 0;
    if (c == &main_menu && i)
        return;
    if (c == &settings) {
        if (i >= SETTING_COUNT || i == WEAPON_MOUNT || v > 1)
            return;
        if (i == HIDE_SHEATHED) {
            if (!draw_part)
                return;
            __atomic_store_n(&hide_sheathed, v, __ATOMIC_RELAXED);
            LOG("hide sheathed=%u", v);
        } else if (i == SHORTCUT)
            keys = v;
        else if (i == OUTFIT_PLUGIN)
            run_outfit_plugins = v;
        else
            run_plugins = v;
        LOG("settings shortcut=%u outfit_plugins=%u weapon_plugins=%u", keys, run_outfit_plugins, run_plugins);
    } else if (c == &mounts) {
        U kind = kind_at(i);
        if (v >= 2 + mount_count[kind])
            return;
        mount_mode[kind] = v;
        revision++;
        LOG("choose mount kind=%u mode=%u", kind, mount_mode[kind]);
    } else if (v <= rows[k]) {
        if (k)
            weapons[k - 1] = ids[k][v];
        else if (i < 4)
            choices[i] = ids[0][v];
        revision++;
        LOG("choose type=%u row=%u value=%u", k, i, v);
    }
    config(true);
}
static void noop(void *c, U i) {}
static Opt menu(void *c, U n, const Opt *parent, U i) {
    return (Opt){sizeof(Opt), c, title, n, row, get, choose, 0, 0, noop, 0, parent, i};
}
static void setup(void) {
    if (!active) {
        main_menu = menu(&main_menu, 1, 0, 0);
        LOG("diagnostic menu=%u", api->add_options(&main_menu));
        return;
    }
    main_menu = menu(&main_menu, 4, 0, 0);
    party = menu(&party, 4, &main_menu, 1);
    guns = menu(&guns, 14, &main_menu, 2);
    settings = menu(&settings, SETTING_COUNT, &main_menu, 3);
    mounts = menu(&mounts, 14, &settings, WEAPON_MOUNT);
    bool ok = api->add_options(&main_menu) && api->add_options(&party) && api->add_options(&guns) &&
              api->add_options(&settings) && api->add_options(&mounts);
    menu_registered = ok;
    menu_status = ok ? "已提交游戏菜单，也可在这里更改同一份设置。"
                     : "Purple-lib 未接受全部页面，可直接在此设置。";
    LOG("menu ready=%u hunters=%u", ok, rows[0]);
}
static void controls(void) {
    if (!keys || !rows[0] || shown() || !forge_input_isDown(6))
        return;
    bool l = forge_input_isPressed(12), r = forge_input_isPressed(14);
    if (l == r)
        return;
    U v = get(&main_menu, 0);
    choose(&main_menu, 0, l ? (v ? v - 1 : rows[0]) : (v == rows[0] ? 0 : v + 1));
    if (api)
        api->hold_input();
}
