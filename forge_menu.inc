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
    if (!row(page, 0, i, &r) || r.kind != PURPLELIB_ROW_LABELS ||
        (r.flags & PURPLELIB_ROW_DISABLED))
        return;
    char label[96] = "";
    append(label, sizeof(label), page == &settings && i == SHOW_WST ? "显示腰部防具" :
                                  page == &valor_page && i == NORMAL_WAIST ? "常态显示腰部" : r.name);
    append(label, sizeof(label), suffix);
    U old = get(page, i);
    if (page == &settings || (page == &valor_page && (i == NORMAL_WAIST || i == PREVIEW))) {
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
static void wardrobe_gui(void) {
    if (!igCollapsingHeader_TreeNodeFlags("Hunter Wardrobe 1.9.0  猎人衣橱##HunterWardrobe", 0))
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
    if (rows[0] && igCollapsingHeader_TreeNodeFlags("勇气换装##hwValor",0)) {
        for (U i=0; i<VALOR_COUNT; ++i)
            forge_choice(&valor_page,i,"##hwValor");
        if (preview_keys && !in_quest && valor_mode)
            igTextUnformatted("选档或村庄按 LB + ↑ 预览，再按一次退出。",0);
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
    if (igCollapsingHeader_TreeNodeFlags("武器挂点##hwMounts", 0))
        for (U i = 0; i < 14; i++)
            forge_choice(&mounts, i, "##hwMount");
}
