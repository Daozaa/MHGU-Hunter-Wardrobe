// Standalone Forge UI. Purple-lib only accepts registrations during its first
// update, so missing that callback cannot be repaired by retrying add_options.
// Reuse the native rows and commit through choose() to preserve HWC2 and refresh.
extern bool igCombo_Str(const char *, int *, const char *, int);
static void forge_choice(Opt *page, U i, const char *suffix) {
    Row r;
    if (!row(page, 0, i, &r) || r.kind != PURPLELIB_ROW_LABELS ||
        (r.flags & PURPLELIB_ROW_DISABLED))
        return;
    char label[96] = "";
    append(label, sizeof(label), r.name);
    append(label, sizeof(label), suffix);
    U old = get(page, i);
    if (page == &settings) {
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
    if (!igCollapsingHeader_TreeNodeFlags("Hunter Wardrobe 1.7  猎人衣橱##HunterWardrobe", 0))
        return;
    if (!active) {
        igTextUnformatted(failure, 0);
        return;
    }
    igTextUnformatted(menu_status, 0);
    if (config_error)
        igTextUnformatted("配置文件读写失败，请检查 wardrobe/choices.bin 的写入权限。", 0);
    if (!count)
        igTextUnformatted("未找到外观，请检查 romfs/nativeNX/skin/mods/ 后重启。", 0);
    if (rows[0]) {
        forge_choice(&main_menu, 0, "##hwPlayer");
        if (igCollapsingHeader_TreeNodeFlags("联机队友外观##hwParty", 0))
            for (U i = 1; i < 4; i++)
                forge_choice(&party, i, "##hwParty");
    }
    if (count > rows[0]) {
        igTextUnformatted("武器外观", 0);
        for (U i = 0; i < 14; i++)
            forge_choice(&guns, i, "##hwWeapon");
    }
    igTextUnformatted("设置", 0);
    for (U i = 0; i < SETTING_COUNT; i++)
        forge_choice(&settings, i, "##hwSettings");
    if (igCollapsingHeader_TreeNodeFlags("武器挂点##hwMounts", 0))
        for (U i = 0; i < 14; i++)
            forge_choice(&mounts, i, "##hwMount");
}
