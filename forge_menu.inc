// Standalone Forge UI. Purple-lib only accepts registrations during its first
// update, so missing that callback cannot be repaired by retrying add_options.
// Reuse the native rows and commit through choose() to preserve settings and refresh.
static void plugin_status(U id, const char *title) {
    if (!id)
        return;
    PackStatus *p = report + id;
    char label[256] = "";
    append(label, sizeof(label), title);
    append(label, sizeof(label), looks[id].name);
    append(label, sizeof(label), p->file ? (p->loaded ? "  部分插件已跳过" : "  插件未加载") :
           p->loaded ? "  插件已加载" : "  等待加载");
    igTextUnformatted(label, 0);
    if (p->file) {
        char why[384] = "";
        append(why, sizeof(why), p->reason);
        if (p->symbol[0]) {
            append(why, sizeof(why), " ");
            append(why, sizeof(why), p->symbol);
        }
        append(why, sizeof(why), "  ");
        append(why, sizeof(why), p->file);
        igTextUnformatted(why, 0);
    }
    if (p->hook_failed)
        igTextUnformatted("部分插件挂钩未成功，详见游戏日志。", 0);
}
static void forge_choice(Opt *page, U i, const char *suffix) {
    Row r;
    if (!row(page, 0, i, &r) || (r.kind != PURPLELIB_ROW_LABELS && r.kind != PURPLELIB_ROW_NUMBERS) ||
        (r.flags & PURPLELIB_ROW_DISABLED))
        return;
    char label[96] = "";
    append(label, sizeof(label), page == &settings && i == SHOW_WST ? "显示腰部防具" :
                                  page == &profile_page && i == BASE_WAIST ? "常态显示腰部" : r.name);
    append(label, sizeof(label), suffix);
    U old = get(page, i);
    if (r.kind == PURPLELIB_ROW_NUMBERS) {
        int percent = old + 1;
        if (igSliderInt(label, &percent, 1, 100, "%d%%", 0))
            choose(page,i,percent - 1);
        return;
    }
    if (page == &settings || (page == &profile_page && i == BASE_WAIST) ||
        (rule_index(page) < TRIGGER_COUNT && i == RULE_PREVIEW)) {
        bool on = old != 0;
        if (igCheckbox(label, &on))
            choose(page, i, on);
        return;
    }
    // igCombo_Str expects a double-NUL terminated list, including on Android.
    static char items[(CAP + 1) * 80 + 1];
    U used = 0;
    for (U j = 0; j < r.label_count; ++j) {
        U n = length(r.labels[j]) + 1;
        if (n <= 1 || n >= sizeof(items) - used)
            return;
        cp(items + used, r.labels[j], n);
        used += n;
    }
    items[used] = 0;
    int value = old;
    if (igCombo_Str(label, &value, items, 7) && (U)value < r.label_count && (U)value != old)
        choose(page, i, value);
}
static void forge_reset_options(void) {
    static bool confirming;
    static U last_frame;
    static enum ResetResult result;
    if (frame - last_frame > 2) {
        confirming = false;
        result = RESET_IDLE;
    }
    last_frame = frame;
    igSeparator();
    if (!confirming) {
        if (igButton(reset_name, (ButtonSize){0,0})) {
            confirming = true;
            result = RESET_IDLE;
        }
        if (result != RESET_IDLE) igTextUnformatted(reset_message(result), 0);
        return;
    }
    igTextUnformatted(reset_question, 0);
    igTextUnformatted("恢复所有外观和设置，清空变身配置。", 0);
    igTextUnformatted("保留外观文件和游戏存档。", 0);
    if (igButton("否##hwResetNo", (ButtonSize){72,0})) {
        confirming = false;
        result = RESET_CANCELLED;
    }
    igSameLine(0, 12);
    if (igButton("是##hwResetYes", (ButtonSize){72,0})) {
        confirming = false;
        result = reset_all_options();
    }
}
static void wardrobe_gui(void) {
    if (!igCollapsingHeader_TreeNodeFlags("Hunter Wardrobe 2.2.1  猎人衣橱##HunterWardrobe", 0))
        return;
    if (!active) {
        igTextUnformatted(failure, 0);
        return;
    }
    igTextUnformatted(menu_status, 0);
    plugin_status(current_suit, "人物  ");
    if (current_pack != current_suit)
        plugin_status(current_pack, "武器  ");
    if (config_error)
        igTextUnformatted("配置未保存，请检查当前用户的存档目录。", 0);
    if (!count)
        igTextUnformatted("未找到外观，请检查 romfs/nativeNX/skin/mods/ 后重启。", 0);
    if (rows[0]) {
        forge_choice(&main_menu, 0, "##hwPlayer");
        if (igCollapsingHeader_TreeNodeFlags("联机队友外观##hwParty", 0))
            for (U i = 1; i < 4; i++)
                forge_choice(&party, i, "##hwParty");
    }
    if (igCollapsingHeader_TreeNodeFlags("随从猫外观##hwCats",0)) {
        if (!rows[PALICO])
            igTextUnformatted("未安装随从外观。请保留 arc/otomo/mod/编号 下的 b.arc 和 h.arc。",0);
        for (U i=0; i<CAT_SLOTS; ++i)
            forge_choice(&cat_page,i,"##hwCats");
    }
    if (igCollapsingHeader_TreeNodeFlags("管家外观##hwHome",0)) {
        igTextUnformatted("切换村庄或重新读档后生效。人物和艾露猫管家分开设置。",0);
        forge_choice(&room_page,0,"##hwHost");
        forge_choice(&room_page,1,"##hwHost");
        forge_choice(&room_page,2,"##hwHost");
    }
    if (rows[0] && igCollapsingHeader_TreeNodeFlags("变身配置##hwTransform",0)) {
        static const char *suffix[] = {"##hwHP", "##hwBrave", "##hwStart", "##hwFaint1", "##hwFaint2"};
        forge_choice(&profile_page,PROFILE_SOURCE,"##hwProfile");
        forge_choice(&profile_page,PROFILE_PARENT,"##hwProfile");
        igTextUnformatted(parent_help(),0);
        forge_choice(&profile_page,BASE_WAIST,"##hwProfile");
        forge_choice(&profile_page,FX_DEFAULT,"##hwProfile");
        forge_choice(&profile_page,FX_LOOK,"##hwProfile");
        if (can_sample_fx() && look_effect(edit_look)!=FX_OFF && igButton("试播特效##hwPlay",(ButtonSize){0,0})) play_sample();
        for (U event = 0; event < TRIGGER_COUNT; ++event) {
            char label[96] = "";
            append(label,sizeof(label),event_names[event]);
            append(label,sizeof(label),suffix[event]);
            if (!igCollapsingHeader_TreeNodeFlags(label,0)) continue;
            igTextUnformatted(event_help[event],0);
            Opt *page = rule_pages + event;
            forge_choice(page,RULE_MODE,suffix[event]);
            RuleRef ref = rule_for(edit_look,event);
            if (ref.owner != edit_look) {
                igTextUnformatted("规则来源",0);
                igTextUnformatted(look_label(ref.owner),0);
                Row summary;
                profile_row(FIRST_RULE + event,&summary);
                igTextUnformatted(summary.labels[0],0);
                if (event == LOW_HP) {
                    char value[] = "000%";
                    digits(value,threshold(ref.owner));
                    igTextUnformatted(value + (value[0] == '0') + (threshold(ref.owner) < 10),0);
                }
            }
            if (event == LOW_HP) forge_choice(page,RULE_HP,suffix[event]);
            forge_choice(page,RULE_TARGET,suffix[event]);
            forge_choice(page,RULE_WAIST,suffix[event]);
            forge_choice(page,RULE_EFFECT,suffix[event]);
            if (can_sample_fx() && enabled_rule(ref.rule) && rule_effect(ref)!=FX_OFF) {
                char button[80]="试播此特效";
                append(button,sizeof(button),suffix[event]);
                if (igButton(button,(ButtonSize){0,0})) play_event(event);
            }
            forge_choice(page,RULE_PREVIEW,suffix[event]);
        }
        forge_choice(&profile_page,PREVIEW,"##hwProfile");
        forge_choice(&profile_page,TEST_HP,"##hwProfile");
        igTextUnformatted(current_waist_hidden() ? "当前显示（腰部隐藏）" : "当前显示",0);
        igTextUnformatted(look_label(player_look()),0);
    }
    if (count > rows[0] + rows[PALICO]) {
        igTextUnformatted("武器外观", 0);
        for (U i = 0; i < 14; i++)
            forge_choice(&guns, i, "##hwWeapon");
    }
    igTextUnformatted("设置", 0);
    if (!looks[player_look()].part[WAIST])
        igTextUnformatted("腰部防具需选择带 wst.arc 的人物外观。", 0);
    for (U i = 0; i < SETTING_COUNT; i++)
        forge_choice(&settings, i, "##hwSettings");
    if (igCollapsingHeader_TreeNodeFlags("关于##hwAbout",0)) {
        igTextUnformatted("猎人衣橱 v2.2.1",0);
        igTextUnformatted(author,0);
    }
    if (igCollapsingHeader_TreeNodeFlags("武器挂点##hwMounts", 0))
        for (U i = 0; i < 14; i++)
            forge_choice(&mounts, i, "##hwMount");
    forge_reset_options();
}
