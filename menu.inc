static Opt main_menu, party, guns, settings, mounts, cat_page, profile_page, room_page, about;
static Opt rule_pages[TRIGGER_COUNT], reset_page;
enum { RESET_ROW = 7, MAIN_COUNT };
enum { SHOW_WST, WAIST_KEY, SHORTCUT, PREVIEW_KEY, OUTFIT_PLUGIN, WEAPON_PLUGIN,
       WEAPON_MOUNT, HIDE_SHEATHED, ABOUT, SETTING_COUNT };
static char const *labels[CATEGORIES][CAP + 1];
static U ids[CATEGORIES][CAP + 1], rows[CATEGORIES];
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
    if (!api) return false;
    for (U i = 0; i < TRIGGER_COUNT; ++i)
        if (api->options_shown(rule_pages + i)) return true;
    return (api->options_shown(&main_menu) || api->options_shown(&party) || api->options_shown(&guns) ||
            api->options_shown(&cat_page) || api->options_shown(&profile_page) || api->options_shown(&about) || api->options_shown(&room_page) ||
            api->options_shown(&reset_page) || api->options_shown(&settings) || api->options_shown(&mounts));
}
#include "config.inc"
static enum ResetResult reset_result;
static bool return_from_reset;
static void (*options_update)(U);

// Purple-lib runs actions after the native redraw. Return through the
// Options window's own back path on its next update, scoped to this page.
static void reset_window_update(U window) {
    if (!return_from_reset || !api->options_shown(&reset_page) ||
        AT(window + 0x74) != 1 || AT(window + 0x80) != 1) {
        options_update(window);
        return;
    }
    U pad = AT(GU(0x188c670));
    if (!pad) {
        options_update(window);
        return;
    }
    return_from_reset = false;
    U pressed = AT(pad + 0x6bfc);
    AT(pad + 0x6bfc) = 0x4000;
    options_update(window);
    AT(pad + 0x6bfc) = pressed;
}

static void update_reset_page(void) {
    if (reset_result == RESET_IDLE) return;
    if (api->options_shown(&reset_page) && (return_from_reset || !options_update)) return;
    return_from_reset = false;
    if (!api->options_shown(&main_menu))
        reset_result = RESET_IDLE;
}
static const char reset_name[] = "初始化所有选项";
static const char reset_question[] = "是否初始化所有选项？";
static const char reset_help[] = "恢复原版外观和默认设置，清空变身配置。保留外观文件和游戏存档。";
static const char *reset_message(enum ResetResult result) {
    switch (result) {
        case RESET_DONE: return "已初始化所有选项";
        case RESET_CANCELLED: return "已取消";
        case RESET_FAILED: return "保存失败，请重试";
        case RESET_BACKUP_PENDING: return config_error ? "已重置，备份待写入" : "已初始化所有选项";
        default: return reset_question;
    }
}
static void load(void) {
    for (U i = 0; i < CATEGORIES; i++)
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
#include "profile_menu.inc"
static const char *title(void *c, U lang) {
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) return event_names[event];
    if (c == &reset_page) return options_update ? reset_question : reset_message(reset_result);
    if (c == &about) return "关于";
    if (c == &room_page) return "管家外观";
    if (c == &cat_page) return "随从猫外观";
    if (c == &profile_page) return "变身配置";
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
    static const char *visible[] = {"隐藏", "显示"};
    if (c == &reset_page) {
        if (i > 1) return false;
        if (options_update || reset_result == RESET_IDLE) {
            *r = (Row){i ? "是" : "否", i ? reset_help : "保留当前选项。按 B 也可返回。", 0, 0, PURPLELIB_ROW_ACTION};
        } else {
            *r = (Row){i ? "按 B 返回" : reset_message(reset_result), "按 B 返回猎人衣橱。",
                       0, 0, PURPLELIB_ROW_ACTION, .flags = PURPLELIB_ROW_DISABLED};
        }
        return true;
    }
    if (c == &room_page) {
        if (i > 2) return false;
        if (i == 2) {
            *r = (Row){"管家腰部","仅适用于主件和腰部共用骨架与贴图的拆分外观。重新加载村庄后生效。",visible,2,
                       .flags=looks[attendants[0]].part[WAIST] ? 0 : PURPLELIB_ROW_DISABLED};
            return true;
        }
        U kind = i ? PALICO : 0;
        *r = (Row){i ? "艾露猫管家" : "人物管家",
                   rows[kind] ? "从已安装外观中选择。切换村庄或重新读档后生效。首项恢复原版。" :
                   i ? "请先安装随从猫外观。" : "请先安装人物外观。",
                   rows[kind] ? labels[kind] : none, rows[kind]+1,
                   rows[kind] ? PURPLELIB_ROW_LABELS : PURPLELIB_ROW_ACTION,
                   .flags = rows[kind] ? PURPLELIB_ROW_LIST : PURPLELIB_ROW_DISABLED};
        return true;
    }
    if (c == &profile_page) return profile_row(i, r);
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) return rule_row(event, i, r);
    if (c == &about) {
        if (i > 1) return false;
        *r = (Row){i ? author : "猎人衣橱 v2.2.1",author,0,0,PURPLELIB_ROW_ACTION};
        return true;
    }
    if (i >= (c == &guns || c == &mounts ? 14 : c == &settings ? SETTING_COUNT :
              c == &cat_page ? CAT_SLOTS : c == &main_menu ? MAIN_COUNT : 4))
        return false;
    if (c == &mounts) {
        U k = kind_at(i);
        *r = (Row){weapon_names[i], "只影响武器外观。按 A 选择，编号为同类武器的原生挂点。",
                   mount_labels, 2 + mount_count[k], .flags = PURPLELIB_ROW_LIST};
        return true;
    }
    if (c == &settings) {
        if (i == ABOUT)
            *r = (Row){"关于",author,0,0,PURPLELIB_ROW_PAGE};
        else if (i == SHOW_WST)
            *r = (Row){"腰部防具", "仅控制当前人物外观的 wst.arc，不影响原版防具。", visible, 2,
                       .flags = draw_part && looks[player_look()].part[WAIST] ? 0 : PURPLELIB_ROW_DISABLED};
        else if (i == WAIST_KEY)
            *r = (Row){"腰部快捷键", "LB + 十字键下，显示或隐藏腰部防具。", enabled, 2};
        else if (i == PREVIEW_KEY)
            *r = (Row){"勇气预览快捷键", "选档或村庄按 LB + 十字键上，预览或退出勇气换装。", enabled, 2};
        else if (i == SHORTCUT)
            *r = (Row){"换装快捷键", "按住 L (LB)，轻按十字键左或右。", enabled, 2};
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
    if (c == &main_menu && i == RESET_ROW) {
        static const char *status;
        status = reset_result == RESET_IDLE ? "" : reset_result == RESET_DONE ? "已初始化" : reset_message(reset_result);
        *r = (Row){reset_name, reset_help, &status, 1, PURPLELIB_ROW_PAGE};
        return true;
    }
    if (c == &main_menu && i) {
        static const char *pages[] = {"", "联机队友外观", "武器外观", "随从猫外观", "变身配置", "管家外观", "设置"};
        static const char *hints[] = {"", "1 与玩家外观同步，2 至 4 按其余房间席位排序。仅本机显示。",
            "按当前武器种类设置外观。", "按出战顺序分别设置两只随从猫的外观。",
            "每套外观分别设置低血量、勇气和任务开始及两次战败后的变身。", "为自己家中的人物或艾露猫管家选择外观。", "调整腰部、快捷键、外观插件和武器显示。"};
        *r = (Row){pages[i], hints[i], 0, 0, PURPLELIB_ROW_PAGE};
        return true;
    }
    U k = c == &cat_page ? PALICO : c == &guns ? kind_at(i) + 1 : 0, n = rows[k];
    *r = (Row){c == &cat_page ? (i ? "随从猫 2" : "随从猫 1")
               : k ? weapon_names[i]
               : c == &party ? slots[i]
                             : preview_mode ? "玩家外观（预览）" : displayed.outfit_rule.rule ? "玩家外观（变身）" : "玩家外观",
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
    if (c == &room_page) return i < 2 ? look_position(i ? PALICO : 0,attendants[i]) : !home_hidden;
    if (c == &profile_page) return profile_value(i);
    if (c == &about || c == &reset_page) return 0;
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) return rule_value(event, i);
    if (c == &settings && i == SHOW_WST) return !current_waist_hidden();
    if (c == &settings && i == WAIST_KEY) return waist_keys;
    if (c == &settings && i == PREVIEW_KEY) return preview_keys;
    if (c == &settings && i == HIDE_SHEATHED)
        return draw_part && __atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED);
    if (c == &settings)
        return i == SHORTCUT ? keys : i == OUTFIT_PLUGIN ? run_outfit_plugins :
               i == WEAPON_PLUGIN ? run_plugins : 0;
    if (c == &main_menu && i)
        return 0;
    U k = c == &cat_page ? PALICO : c == &guns ? kind_at(i) + 1 : 0;
    U v = k == PALICO ? cats[i] : k ? weapons[k - 1] : hunter_look(i);
    return look_position(k, v);
}
static void choose(void *c, U i, U v) {
    if (!active || c == &about || c == &reset_page) return;
    if (c == &room_page) {
        U kind = i ? PALICO : 0;
        if (i == 2 && v<=1) {
            __atomic_store_n(&home_hidden,!v,__ATOMIC_RELEASE);
            config(true);
            return;
        }
        if (i > 1 || v > rows[kind]) return;
        __atomic_store_n(&attendants[i],ids[kind][v],__ATOMIC_RELEASE);
        LOG("home category=%u look=%u",i,attendants[i]);
        config(true);
        return;
    }
    if (c == &profile_page) {
        edit_profile(i,v);
        return;
    }
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) {
        edit_rule(event,i,v);
        return;
    }
    U k = c == &cat_page ? PALICO : c == &guns ? kind_at(i) + 1 : 0;
    if (c == &main_menu && i)
        return;
    if (c == &settings) {
        if (i >= SETTING_COUNT || i == WEAPON_MOUNT || i == ABOUT || v > 1)
            return;
        if (i == SHOW_WST) {
            if (!draw_part || !looks[player_look()].part[WAIST]) return;
            change_waist(!v);
        } else if (i == WAIST_KEY)
            waist_keys = v;
        else if (i == PREVIEW_KEY)
            preview_keys = v;
        else if (i == HIDE_SHEATHED) {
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
        if (k == PALICO && i < CAT_SLOTS)
            cats[i] = ids[k][v];
        else if (k && k < PALICO)
            weapons[k - 1] = ids[k][v];
        else if (!k && !i)
            equip_player(ids[0][v]);
        else if (!k && i < 4)
            choices[i] = ids[0][v];
        revision++;
        LOG("choose type=%u row=%u value=%u", k, i, v);
    }
    config(true);
}
static void page_action(void *c, U i) {
    if (!active) return;
    if (c == &reset_page) {
        if (!return_from_reset && reset_result == RESET_IDLE && api->options_shown(&reset_page)) {
            reset_result = i == 1 ? reset_all_options() : RESET_CANCELLED;
            return_from_reset = options_update != 0;
        }
        return;
    }
    if (c==&profile_page && i==FX_PLAY) play_sample();
    U event=rule_index(c);
    if (event<TRIGGER_COUNT && i==RULE_PLAY) play_event(event);
}
static void close_page(void *c) {
    if (pending_save) config(true);
}
static Opt menu(void *c, U n, const Opt *parent, U i) {
    return (Opt){sizeof(Opt), c, title, n, row, get, choose, close_page, 0, page_action, 0, parent, i};
}
static void setup(void) {
    if (!active) {
        main_menu = menu(&main_menu, 1, 0, 0);
        LOG("diagnostic menu=%u", api->add_options(&main_menu));
        return;
    }
    main_menu = menu(&main_menu, MAIN_COUNT, 0, 0);
    reset_page = menu(&reset_page, 2, &main_menu, RESET_ROW);
    party = menu(&party, 4, &main_menu, 1);
    guns = menu(&guns, 14, &main_menu, 2);
    cat_page = menu(&cat_page, CAT_SLOTS, &main_menu, 3);
    profile_page = menu(&profile_page, PROFILE_COUNT, &main_menu, 4);
    for (U i = 0; i < TRIGGER_COUNT; ++i)
        rule_pages[i] = menu(rule_pages + i, RULE_HP + (i == LOW_HP), &profile_page, FIRST_RULE + i);
    room_page = menu(&room_page, 3, &main_menu, 5);
    settings = menu(&settings, SETTING_COUNT, &main_menu, 6);
    mounts = menu(&mounts, 14, &settings, WEAPON_MOUNT);
    about = menu(&about, 2, &settings, ABOUT);
    bool ok = api->add_options(&main_menu) && api->add_options(&party) && api->add_options(&guns) &&
              api->add_options(&cat_page) && api->add_options(&profile_page) &&
              api->add_options(&room_page) && api->add_options(&settings) && api->add_options(&mounts) &&
              api->add_options(&about) && api->add_options(&reset_page);
    for (U i = 0; i < TRIGGER_COUNT && ok; ++i)
        ok = api->add_options(rule_pages + i);
    menu_registered = ok;
    menu_status = ok ? "已提交游戏菜单，也可在这里更改同一份设置。"
                     : "Purple-lib 未接受全部页面，可直接在此设置。";
    LOG("menu ready=%u hunters=%u", ok, rows[0]);
}
// sFestaPad has the current frame's LB and direction bits. Forge input is
// one frame later here. Allow regular navigation for any disabled shortcut.
static U card_directions(void) {
    if (!rows[0] || !preview_actor || frame - preview_frame > 2 || shown()) return 0;
    return (waist_keys && draw_part && looks[player_look()].part[WAIST] ? 0x40 : 0) |
           (preview_keys && can_preview_key() ? 0x10 : 0) | (keys ? 0xa0 : 0);
}
static void controls(void) {
    if (!rows[0] || !forge_input_isDown(6) || shown())
        return;
    if (card_open && frame - card_frame <= 2 && (!preview_actor || frame - preview_frame > 2))
        return;
    if (waist_keys && draw_part && looks[player_look()].part[WAIST] && forge_input_isPressed(15)) {
        choose(&settings, SHOW_WST, current_waist_hidden());
    } else if (preview_keys && can_preview_key() && forge_input_isPressed(13)) {
        if (!preview_mode) select_profile(choices[0]);
        set_preview(preview_mode ? PREVIEW_OFF : PREVIEW_VALOR);
    } else {
        if (!keys) return;
        bool l = forge_input_isPressed(12), r = forge_input_isPressed(14);
        if (l == r) return;
        U v = get(&main_menu, 0);
        choose(&main_menu, 0, l ? (v ? v - 1 : rows[0]) : (v == rows[0] ? 0 : v + 1));
    }
    if (api) api->hold_input();
}
