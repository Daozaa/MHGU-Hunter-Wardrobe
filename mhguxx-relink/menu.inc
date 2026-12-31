static Opt main_menu, party, guns, settings, mounts, cat_page, profile_page, room_page, about;
static Opt rule_pages[TRIGGER_COUNT], reset_page;
enum { RESET_ROW = 7, MAIN_COUNT };
enum { SHOW_WST, WAIST_KEY, SHORTCUT, PREVIEW_KEY,
       WEAPON_MOUNT, HIDE_SHEATHED, OUTFIT_PLUGIN, WEAPON_PLUGIN, EXPR_BLINK, EXPR_STRENGTH,
       EXPR_VOICE, ABOUT, SETTING_COUNT };
static const char **labels[CATEGORIES];
static U *ids[CATEGORIES], rows[CATEGORIES];
static const char *weapon_names[] = {"大剑", "片手剑", "大锤", "长枪", "重弩",   "轻弩",   "太刀",
                                     "斩斧", "铳枪",   "弓",   "双剑", "狩猎笛", "操虫棍", "盾斧"};
static U kind_at(U i) { return i + (i >= 5); }
static U menu_preview_slot(const Opt *page,U row){
    if(page==&main_menu && !row)return MENU_HUNTER;
    if(page==&party && row<4)return MENU_HUNTER+row;
    if(page==&guns && row<14)return MENU_WEAPON+kind_at(row);
    if(page==&cat_page && row<CAT_SLOTS)return MENU_CAT+row;
    if(page==&room_page && row<2 && room_live)return MENU_ATTENDANT+row;
    return 0;
}
static U preview_category(const Opt *page, U row) {
    return page==&guns ? kind_at(row)+1 : page==&cat_page || (page==&room_page && row==1) ? PALICO : 0;
}
static void preview_menu_choice(const Opt *page,U row,U value){
    U slot=menu_preview_slot(page,row);
    U category=preview_category(page,row);
    if(slot && value<=rows[category])set_menu_hover(slot,ids[category][value]);
    else set_menu_hover(0,0);
}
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
static bool shown(void){ return game_menu_open; }
#include "config.inc"
static enum ResetResult reset_result;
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
static bool load(void) {
    for (U j = 1; j <= count; j++) rows[looks[j].weapon]++;
    for (U i = 0; i < CATEGORIES; i++) {
        labels[i] = calloc((size_t)rows[i]+1, sizeof *labels[i]);
        ids[i] = calloc((size_t)rows[i]+1, sizeof *ids[i]);
        if (!labels[i] || !ids[i]) return false;
        labels[i][0] = "原版外观";
        rows[i] = 0;
    }
    for (U j = 1; j <= count; j++) {
        U k = looks[j].weapon, r = ++rows[k];
        labels[k][r] = looks[j].name;
        ids[k][r] = j;
    }
    config(false);
    LOG("selected %u/%u/%u/%u", choices[0], choices[1], choices[2], choices[3]);
    LOG("shortcuts=%u",keys);
    return true;
}
#include "profile_menu.inc"
static const char *title(void *c, U lang) {
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) return event_names[event];
    if (c == &reset_page) return reset_question;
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
static const char *room_help(U category) {
    if (!room_live) return "兼容模式。切换村庄或重新读档后生效，不启用管家物理。";
    if (!house.actor) return "进入自宅后生效。在家中确认即可切换，首项恢复原版。";
    if (room_npcs[house.npc].category != category) return "已为另一类管家预留设置。与管家对话可更换管家。";
    if (room_status == HOME_WAIT) return "正在加载新外观，完成后自动切换。";
    if (room_status == HOME_FAILED) return "外观加载失败。请改选其他外观或恢复原版。";
    if (room_status == HOME_READY) {
        static char info[128];
        snprintf(info,sizeof info,"已应用  CTC %u  CCL %u   首项恢复原版。",room_groups,room_capsules);
        return info;
    }
    return "当前为原版。在家中确认即可切换。";
}
static bool row(void *c, U lang, U i, Row *r) {
    if (!active) {
        *r = (Row){"衣橱未启动", failure, 0, 0, ROW_ACTION, .flags = ROW_DISABLED};
        return i == 0;
    }
    static const char *slots[] = {"1  玩家", "2  队友", "3  队友", "4  队友"};
    static const char *enabled[] = {"关闭", "开启"};
    static const char *none[] = {"未安装"};
    static const char *visible[] = {"隐藏", "显示"};
    static const char *hide_weapon_labels[] = {"关闭", "收起时隐藏", "始终隐藏"};
    if (c == &reset_page) {
        if (i > 1) return false;
        *r = (Row){i ? "是" : "否", i ? reset_help : "保留当前选项。按 B 也可返回。", 0, 0, ROW_ACTION};
        return true;
    }
    if (c == &room_page) {
        if (i > 2) return false;
        if (i == 2) {
            *r = (Row){"管家腰部",room_live ? "仅适用于人物管家。主件与腰件需共用骨架、材质和贴图。" :
                        "兼容模式。切换村庄或重新读档后生效。",visible,2,
                       .flags=looks[attendants[0]].part[WAIST] ? 0 : ROW_DISABLED};
            return true;
        }
        U kind = i ? PALICO : 0;
        *r = (Row){i ? "艾露猫管家" : "人物管家",
                   rows[kind] ? room_help(i) :
                   i ? "请先安装随从猫外观。" : "请先安装人物外观。",
                   rows[kind] ? labels[kind] : none, rows[kind]+1,
                   rows[kind] ? ROW_LABELS : ROW_ACTION,
                   .flags = rows[kind] ? ROW_LIST : ROW_DISABLED};
        return true;
    }
    if (c == &profile_page) return profile_row(i, r);
    U event = rule_index(c);
    if (event < TRIGGER_COUNT) return rule_row(event, i, r);
    if (c == &about) {
        if (i > 1) return false;
        *r = (Row){i ? author : "猎人衣橱 3.3.1",author,0,0,ROW_ACTION};
        return true;
    }
    if (i >= (c == &guns || c == &mounts ? 14 : c == &settings ? SETTING_COUNT :
              c == &cat_page ? CAT_SLOTS : c == &main_menu ? MAIN_COUNT : 4))
        return false;
    if (c == &mounts) {
        U k = kind_at(i);
        *r = (Row){weapon_names[i], "只影响武器外观。点击选择，编号为同类武器的原生挂点。",
                   mount_labels, 2 + mount_count[k], .flags = ROW_LIST};
        return true;
    }
    if (c == &settings) {
        if (i == ABOUT)
            *r = (Row){"关于",author,0,0,ROW_PAGE};
        else if (i == EXPR_BLINK || i == EXPR_VOICE)
            *r = (Row){i == EXPR_BLINK ? "自动眨眼" : "攻击发声时动嘴",
                       !nmodels ? "未安装支持表情的外观。" : i == EXPR_BLINK ?
                       "关闭后可手动调整表情强度。" : "需要支持口型的外观，仅在单人任务生效。",
                       enabled,2,.flags=nmodels ? 0 : ROW_DISABLED};
        else if (i == EXPR_STRENGTH)
            *r = (Row){"表情强度","关闭自动眨眼后可调。所有支持表情的外观共用。",
                       NULL,0,ROW_NUMBERS,STEPS+1,0,1,NULL,ROW_NO_WRAP | ((!nmodels || auto_blink) ? ROW_DISABLED : 0)};
        else if (i == OUTFIT_PLUGIN || i == WEAPON_PLUGIN)
            *r = (Row){i==OUTFIT_PLUGIN?"人物外观插件 (NRO)":"武器外观插件 (NRO)",
                       "仅对当前外观运行兼容的插件。",enabled,2,.flags=forge?0:ROW_DISABLED};
        else if (i == SHOW_WST)
            *r = (Row){"腰部防具", "仅控制当前人物外观的 wst.arc，不影响原版防具。", visible, 2,
                       .flags = draw_part && looks[player_look()].part[WAIST] ? 0 : ROW_DISABLED};
        else if (i == WAIST_KEY)
            *r = (Row){"腰部快捷键", "LB + 十字键下，显示或隐藏腰部防具。", enabled, 2};
        else if (i == PREVIEW_KEY)
            *r = (Row){"勇气预览快捷键", "选档或村庄按 LB + 十字键上，预览或退出勇气换装。", enabled, 2};
        else if (i == SHORTCUT)
            *r = (Row){"换装快捷键", "按住 L (LB)，轻按十字键左或右。", enabled, 2};
        else if (i == HIDE_SHEATHED) {
            bool weap_ready = !!(update_parts_orig || draw_part);
            *r = (Row){"隐藏武器", weap_ready ? "收起时隐藏或始终隐藏武器，支持预览与防闪烁过渡。保留猎虫。"
                                              : "当前游戏版本无法控制武器显示。",
                       hide_weapon_labels, 3, .flags = weap_ready ? 0 : ROW_DISABLED};
        }
        else
            *r = (Row){"武器挂点", "默认跟随外观，可按武器种类调整背负位置。", 0, 0, ROW_PAGE};
        return true;
    }
    if (c == &main_menu && i == RESET_ROW) {
        static const char *status;
        status = reset_result == RESET_IDLE ? "" : reset_result == RESET_DONE ? "已初始化" : reset_message(reset_result);
        *r = (Row){reset_name, reset_help, &status, 1, ROW_PAGE};
        return true;
    }
    if (c == &main_menu && i) {
        static const char *pages[] = {"", "联机队友外观", "武器外观", "随从猫外观", "变身配置", "管家外观", "设置"};
        static const char *hints[] = {"", "1 与玩家外观同步，2 至 4 按其余房间席位排序。仅本机显示。",
            "按当前武器种类设置外观。", "按出战顺序分别设置两只随从猫的外观。",
            "每套外观分别设置低血量、勇气和任务开始及两次战败后的变身。", "为自己家中的人物或艾露猫管家选择外观。", "调整腰部、快捷键、外观插件和武器显示。"};
        *r = (Row){pages[i], hints[i], 0, 0, ROW_PAGE};
        return true;
    }
    U k = c == &cat_page ? PALICO : c == &guns ? kind_at(i) + 1 : 0, n = rows[k];
    *r = (Row){c == &cat_page ? (i ? "随从猫 2" : "随从猫 1")
               : k ? weapon_names[i]
               : c == &party ? slots[i]
                             : preview_mode ? "玩家外观（预览）" : displayed.outfit_rule.rule ? "玩家外观（变身）" : "玩家外观",
               n ? (k ? "点击选择，首项恢复原版。" : "男女通用。首项恢复原版。")
                 : "放入衣橱的 mods 后重启游戏。",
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
    if (c == &settings && i == OUTFIT_PLUGIN) return forge && run_outfit_plugins;
    if (c == &settings && i == WEAPON_PLUGIN) return forge && run_plugins;
    if (c == &settings && i == EXPR_BLINK) return auto_blink;
    if (c == &settings && i == EXPR_VOICE) return voice_enabled;
    if (c == &settings && i == EXPR_STRENGTH) return auto_blink ? 0 : __atomic_load_n(&strength,__ATOMIC_RELAXED);
    if (c == &settings && i == SHOW_WST) return !current_waist_hidden();
    if (c == &settings && i == WAIST_KEY) return waist_keys;
    if (c == &settings && i == PREVIEW_KEY) return preview_keys;
    if (c == &settings && i == HIDE_SHEATHED) {
        U v = __atomic_load_n(&hide_sheathed, __ATOMIC_RELAXED);
        return (update_parts_orig || draw_part) && v <= HIDE_WEAP_ALWAYS ? v : 0;
    }
    if (c == &settings)
        return i==SHORTCUT ? keys : 0;
    if (c == &main_menu && i)
        return 0;
    U k = c == &cat_page ? PALICO : c == &guns ? kind_at(i) + 1 : 0;
    U v = k == PALICO ? cats[i] : k ? weapons[k - 1] : i ? choices[i] : configured_look;
    return look_position(k, v);
}
static const char *picker_value(Opt *page, U row, U value) {
    if (value == get(page, row)) return "当前";
    U slot = menu_preview_slot(page, row);
    if (!slot) return "";
    U kind = preview_category(page, row);
    uint64_t hover = __atomic_load_n(&menu_hover, __ATOMIC_ACQUIRE);
    return value <= rows[kind] && (hover >> 32) == slot &&
           (U)hover == ids[kind][value] ? "预览" : "";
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
        if (i == EXPR_STRENGTH) {
            if (nmodels && !auto_blink && v <= STEPS) { set_strength(v); pending_save=12; }
            return;
        }
        if (i == HIDE_SHEATHED) {
            if (!(update_parts_orig || draw_part) || v > HIDE_WEAP_ALWAYS) return;
            __atomic_store_n(&hide_sheathed, v, __ATOMIC_RELAXED);
            LOG("hide weapon mode=%u", v);
            config(true);
            return;
        }
        if (i >= SETTING_COUNT || i == WEAPON_MOUNT || i == ABOUT || v > 1)
            return;
        if (i == SHOW_WST) {
            if (!draw_part || !looks[player_look()].part[WAIST]) return;
            change_waist(!v);
        } else if (i == WAIST_KEY)
            waist_keys = v;
        else if (i == PREVIEW_KEY)
            preview_keys = v;
        else if (i == EXPR_BLINK && nmodels)
            set_auto_blink(v);
        else if (i == EXPR_VOICE && nmodels)
            voice_enabled=v;
        else if (i == OUTFIT_PLUGIN && forge)
            run_outfit_plugins = v;
        else if (i == WEAPON_PLUGIN && forge)
            run_plugins = v;
        else if (i == SHORTCUT)
            keys = v;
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
static Opt *child_page(Opt *from,U i){
    static Opt *main_children[MAIN_COUNT]={NULL,&party,&guns,&cat_page,&profile_page,&room_page,&settings,&reset_page};
    if(from==&main_menu && i<MAIN_COUNT)return main_children[i];
    if(from==&settings)return i==ABOUT?&about:i==WEAPON_MOUNT?&mounts:NULL;
    if(from==&profile_page && i>=FIRST_RULE && i<FIRST_RULE+TRIGGER_COUNT)return &rule_pages[i-FIRST_RULE];
    return NULL;
}
static void page_action(Opt *from,U i){
    if(from==&reset_page && i<2){
        reset_result=i?reset_all_options():RESET_CANCELLED;
        if(i)parent_subject=UINT32_MAX;
    }else if(from==&profile_page && i==FX_PLAY)play_sample();
    else if(rule_index(from)<TRIGGER_COUNT && i==RULE_PLAY)play_event(rule_index(from));
}
static U card_directions(void) {
    if (!rows[0] || !preview_actor || frame - preview_frame > 2 || shown()) return 0;
    return (waist_keys && draw_part && looks[player_look()].part[WAIST] ? 0x40 : 0) |
           (preview_keys && can_preview_key() ? 0x10 : 0) | (keys ? 0xa0 : 0);
}
// Use the mapped game input, including keyboard bindings and virtual pads.
// Older launches without the optional export use the physical pad API.
static uint64_t (*pad_state)(int32_t *);
static void cycle_player_look(bool reverse) {
    if(!rows[0])return;
    U current=get(&main_menu,0);
    U next=reverse ? (current ? current-1 : rows[0]) :
                     (current==rows[0] ? 0 : current+1);
    choose(&main_menu,0,next);
}

static void controls(void) {
    static U previous;
    int32_t sticks[4];
    U held=pad_state?(U)pad_state(sticks):0;
    U press=held&~previous;
    previous=held;
    bool lb=pad_state?!!(held & (1u<<6)):rm.input_down(api,0x2009);
    if (!rows[0] || !lb || shown() || (ft_editor & FT_OPEN))
        return;
    if (card_open && frame - card_frame <= 2 && (!preview_actor || frame - preview_frame > 2))
        return;
    if (waist_keys && draw_part && looks[player_look()].part[WAIST] &&
        (pad_state?(press & (1u<<15)):rm.input_pressed(api,0x200c))) {
        choose(&settings, SHOW_WST, current_waist_hidden());
    } else if (preview_keys && can_preview_key() &&
               (pad_state?(press & (1u<<13)):rm.input_pressed(api,0x200b))) {
        if (!preview_mode) select_profile(choices[0]);
        set_preview(preview_mode ? PREVIEW_OFF : PREVIEW_VALOR);
    } else {
        if (!keys) return;
        bool l=pad_state?(press & (1u<<12)):rm.input_pressed(api,0x200d);
        bool r=pad_state?(press & (1u<<14)):rm.input_pressed(api,0x200e);
        if (l == r) return;
        cycle_player_look(l);
    }

}
