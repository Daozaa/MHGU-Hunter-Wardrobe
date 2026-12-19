static Opt main_menu, party, guns;
static char const *labels[16][CAP + 1];
static U ids[16][CAP + 1], rows[16];
static const char *weapon_names[] = {"大剑", "片手剑", "大锤", "长枪", "重弩",   "轻弩",   "太刀",
                                     "斩斧", "铳枪",   "弓",   "双剑", "狩猎笛", "操虫棍", "盾斧"};
static U kind_at(U i) { return i + (i >= 5); }
static bool shown(void) {
    return api &&
           (api->options_shown(&main_menu) || api->options_shown(&party) || api->options_shown(&guns));
}
static void config(bool write) {
    U data[21] = {0x32435748, keys | (!run_plugins << 1)};
    U f = igImFileOpen("app:/nativeNX/wardrobe/choices.bin", write ? "rb+" : "rb");
    if (!f) {
        LOG("choices.bin inaccessible");
        return;
    }
    if (write) {
        for (U i = 0; i < 19; i++)
            data[2 + i] = looks[i < 4 ? choices[i] : weapons[i - 4]].id;
        if (igImFileWrite(data, sizeof(data), 1, f) != 1)
            LOG("choices.bin not writable");
    } else if (igImFileRead(data, sizeof(data), 1, f) == 1 && data[0] == 0x32435748) {
        keys = data[1] & 1;
        run_plugins = !(data[1] & 2);
        for (U i = 0; i < 19; i++)
            for (U j = 1; j <= count; j++)
                if (data[2 + i] == looks[j].id && looks[j].weapon == (i < 4 ? 0 : i - 3)) {
                    if (i < 4)
                        choices[i] = j;
                    else
                        weapons[i - 4] = j;
                }
    }
    igImFileClose(f);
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
}
static const char *title(void *c, U lang) {
    return c == &party ? "联机队友外观" : c == &guns ? "武器外观" : "猎人衣橱";
}
static bool row(void *c, U lang, U i, Row *r) {
    static const char *slots[] = {"1  玩家", "2  队友", "3  队友", "4  队友"};
    static const char *enabled[] = {"关闭", "开启"};
    static const char *none[] = {"未安装"};
    if (i >= (c == &guns ? 14 : c == &main_menu ? 5 : 4))
        return false;
    if (c == &main_menu && i) {
        if (i == 4)
            *r = (Row){"武器插件", "仅运行所选武器附带的 NRO。请只使用可信来源。", enabled, 2};
        else if (i == 3)
            *r = (Row){"切换快捷键", "按住 L (LB)，轻按十字键左或右。", enabled, 2};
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
               n ? "按 A 选择，首项恢复原版。" : "放入衣橱的 romfs/nativeNX/skin/mods 后重启游戏。",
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
    if (c == &main_menu && i)
        return i == 3 ? keys : i == 4 ? run_plugins : 0;
    U k = c == &guns ? kind_at(i) + 1 : 0, v = k ? weapons[k - 1] : choices[i];
    for (U p = 1; p <= rows[k]; p++)
        if (ids[k][p] == v)
            return p;
    return 0;
}
static void choose(void *c, U i, U v) {
    U k = c == &guns ? kind_at(i) + 1 : 0;
    if (c == &main_menu && (i == 1 || i == 2))
        return;
    if (c == &main_menu && i == 4)
        run_plugins = v & 1;
    else if (c == &main_menu && i == 3)
        keys = v & 1;
    else if (v <= rows[k]) {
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
    main_menu = menu(&main_menu, 5, 0, 0);
    party = menu(&party, 4, &main_menu, 1);
    guns = menu(&guns, 14, &main_menu, 2);
    bool ok = api->add_options(&main_menu) && api->add_options(&party) && api->add_options(&guns);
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
