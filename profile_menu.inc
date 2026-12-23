// The same editor backs Purple-lib and the standalone Forge panel.
enum { PROFILE_SOURCE, PROFILE_PARENT, BASE_WAIST, FIRST_RULE, PREVIEW = FIRST_RULE + TRIGGER_COUNT,
       TEST_HP, RESULT, FX_DEFAULT, FX_LOOK, FX_PLAY, PROFILE_COUNT };
enum { RULE_SOURCE, RULE_MODE, RULE_TARGET, RULE_WAIST, RULE_EFFECT, RULE_PLAY, RULE_PREVIEW, RULE_FROM, RULE_HP };
static const char *effects[] = {"跟随默认", "气流爆气", "布料碎裂", "关闭"};
static const char *rule_effects[] = {"跟随本套", "气流爆气", "布料碎裂", "关闭"};
static const char *borrow_effects[]={"跟随引用", "气流爆气", "布料碎裂", "关闭"};
static bool can_sample_fx(void) {
    return commit_scene && fx_actor && !was_card && frame-fx_seen<=2 && !fx.waiting;
}
static void play_event(U event) {
    RuleRef ref=rule_for(edit_look,event);
    if (!can_sample_fx() || !enabled_rule(ref.rule)) return;
    start_fx(fx_actor,rule_effect(ref),ref.rule->mode==SWITCH_WAIST,true);
}
static void play_sample(void) {
    if (!can_sample_fx()) return;
    start_fx(fx_actor,look_effect(edit_look),false,true);
}
static const char *event_names[] = {"低血量", "勇气状态", "任务开始", "首次战败后", "二次战败后"};
static const char *event_help[] = {
    "体力降到阈值或更低时触发。回复后自动还原。可为下一套继续设置更低的阈值。",
    "进入勇气状态时触发，结束后还原。低血量优先，同一次勇气最多切换一次。",
    "第一阶段。进入任务时生效。默认沿用玩家外观和常态腰部。",
    "第二阶段。本机猎人第一次力尽后切换，复活时保留。",
    "第三阶段。本机猎人第二次力尽后切换，并保持到任务结束。"
};
static const char *preview_names[] = {
    "关闭", "常态", "模拟体力", "勇气", "体力和勇气", "任务开始", "首次战败后", "二次战败后"
};
static const char *const author = "BY_Daze/岛子乐";
static const char *look_label(U id) {
    return id ? looks[id].name : labels[0][0];
}
static U rule_index(void *page) {
    for (U j = 0; j < TRIGGER_COUNT; ++j)
        if (page == &rule_pages[j]) return j;
    return TRIGGER_COUNT;
}
static U look_position(U kind, U id) {
    for (U j = 1; j <= rows[kind]; ++j)
        if (ids[kind][j] == id) return j;
    return 0;
}
static Row outfit_selector(const char *name, const char *help) {
    if (!rows[0])
        return (Row){name,"安装人物外观后重启游戏。",0,0,PURPLELIB_ROW_ACTION,
                     .flags = PURPLELIB_ROW_DISABLED};
    return (Row){name,help,labels[0],rows[0]+1,.flags = PURPLELIB_ROW_LIST};
}
static Row percent_selector(const char *name, const char *help) {
    return (Row){name, help, 0, 0, PURPLELIB_ROW_NUMBERS, 100, 1, 1, "%", PURPLELIB_ROW_NO_WRAP};
}
static Row source_selector(void) {
    return outfit_selector("配置外观", "选择要编辑的外观。每套外观有独立规则。在主菜单选择实际穿戴的外观。");
}
static const char *parent_labels[CAP + 1];
static U parent_count, parent_subject = CAP + 1;
static const char *parent_help(void) {
    return "本套未设置的条件逐层引用。本套和循环项不可选，选中时保留原设置。";
}
// Purple-lib fixes picker length, kind and LIST at registration. Change
// only the labels and DISABLED bit as the edited profile changes.
static void parent_options(void) {
    if (parent_subject == edit_look) return;
    parent_subject = edit_look;
    parent_count = 0;
    parent_labels[0] = "不引用";
    for (U j = 1; j <= rows[0]; ++j) {
        U id = ids[0][j];
        if (valid_parent(edit_look,id)) {
            ++parent_count;
            parent_labels[j] = labels[0][j];
        } else
            parent_labels[j] = id == edit_look ? "本套（不可引用）" : "循环（不可引用）";
    }
}
static bool profile_row(U i, Row *r) {
    static const char *visible[] = {"隐藏", "显示"};
    static const char *summary[TRIGGER_COUNT], *result;
    if (i >= PROFILE_COUNT) return false;
    if (i == PROFILE_SOURCE)
        *r = source_selector();
    else if (i == PROFILE_PARENT) {
        parent_options();
        *r = outfit_selector("引用配置",parent_help());
        if (rows[0]) {
            r->labels = parent_labels;
            if (!parent_count) r->flags |= PURPLELIB_ROW_DISABLED;
        }
    } else if (i == BASE_WAIST)
        *r = (Row){"常态腰部", "设置这套外观平时的腰部显隐。需要 wst.arc。", visible, 2,
                   .flags = draw_part && looks[edit_look].part[WAIST] ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i < PREVIEW) {
        U event = i - FIRST_RULE;
        const Rule *rule = rule_for(edit_look,event).rule;
        const char *text = "关闭";
        if (event >= QUEST_START) text = "沿用";
        if (rule->mode == SWITCH_BLOCK) text = "已停用";
        if (rule->mode == SWITCH_OUTFIT)
            text = look_label(rule->target);
        else if (rule->mode == SWITCH_WAIST)
            text = rule->waist == FOLLOW_LOOK ? "反转腰部" : rule->waist == SHOW_WAIST ? "显示腰部" : "隐藏腰部";
        summary[event] = text;
        *r = (Row){event_names[event],event_help[event],&summary[event],1,PURPLELIB_ROW_PAGE};
    } else if (i == PREVIEW)
        *r = (Row){"连锁预览","在选档或村庄模拟当前配置。选关闭退出，进入任务自动取消。",
                   preview_names, PREVIEW_COUNT, .flags = can_preview() ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i == TEST_HP) {
        *r = percent_selector("模拟体力","选模拟体力或体力和勇气，再调整数值检查多段变身。");
        if (!can_preview()) r->flags |= PURPLELIB_ROW_DISABLED;
    } else if (i == FX_DEFAULT)
        *r = (Row){"默认特效","初始关闭。每条变身规则仍可单独选择气流爆气或布料碎裂。",
                   effects+1,FX_OFF,.flags=commit_scene ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i == FX_LOOK)
        *r = (Row){"本套特效","手动切入这套外观或由本套触发变身时播放。规则中可单独指定。",
                   effects,FX_OFF+1,.flags=commit_scene ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i == FX_PLAY) {
        static const char *sample;
        sample = effects[look_effect(edit_look)];
        *r = (Row){"试播特效","按 A 在当前猎人身上播放本套特效。不改变穿戴或任务规则。",
                   &sample,1,PURPLELIB_ROW_ACTION,.flags=can_sample_fx() && look_effect(edit_look)!=FX_OFF ? 0 : PURPLELIB_ROW_DISABLED};
    } else {
        result = look_label(player_look());
        *r = (Row){"当前显示",current_waist_hidden() ? "当前腰部隐藏。" : "当前腰部跟随绘制。",
                   &result,1,PURPLELIB_ROW_ACTION,.flags = PURPLELIB_ROW_DISABLED};
    }
    return true;
}
static U event_preview(U event) {
    if (event == LOW_HP) return PREVIEW_HP;
    if (event == VALOR) return PREVIEW_VALOR;
    return PREVIEW_START + event - QUEST_START;
}
static bool rule_row(U event, U i, Row *r) {
    static const char *modes[] = {"未设置", "切换整套", "只切腰部", "停用此条"};
    static const char *borrow[] = {"跟随引用", "切换整套", "只切腰部", "停用此条"};
    static const char *stages[] = {"沿用", "切换整套", "只切腰部", "停用此条"};
    static const char *follow[] = {"跟随外观", "强制显示", "强制隐藏"};
    static const char *toggle[] = {"反转显隐", "强制显示", "强制隐藏"};
    static const char *enabled[] = {"关闭", "开启"};
    static const char *provider[TRIGGER_COUNT];
    RuleRef ref = rule_for(edit_look,event);
    const Rule *rule = ref.rule;
    bool inherited = ref.owner != edit_look;
    if (i == RULE_SOURCE)
        *r = source_selector();
    else if (i == RULE_MODE)
        *r = (Row){"执行动作",event_help[event],profiles[edit_look].parent ? borrow : event >= QUEST_START ? stages : modes,4};
    else if (i == RULE_TARGET) {
        *r = outfit_selector("目标外观","变身后继续使用目标外观的规则。编辑引用的规则时先选择本套执行动作。");
        if (inherited || rule->mode != SWITCH_OUTFIT) r->flags |= PURPLELIB_ROW_DISABLED;
    } else if (i == RULE_WAIST) {
        U id = rule->mode == SWITCH_OUTFIT ? rule->target : edit_look;
        *r = (Row){"触发后腰部","只切腰部时可反转原有显隐。外观需要包含 wst.arc。",
                   rule->mode == SWITCH_WAIST ? toggle : follow,3,
                   .flags = !inherited && enabled_rule(rule) && draw_part && looks[id].part[WAIST] ? 0 : PURPLELIB_ROW_DISABLED};
    } else if (i == RULE_PREVIEW)
        *r = (Row){"预览变身","在村庄或选档预览，包含后续规则。关闭后恢复。",
                   enabled,2,.flags = can_preview() && enabled_rule(rule) ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i == RULE_FROM) {
        provider[event] = inherited ? look_label(ref.owner) : "本套";
        *r = (Row){"规则来源","切换执行动作可覆盖引用。停用此条可单独阻止继承。",
                   &provider[event],1,PURPLELIB_ROW_ACTION};
    } else if (i == RULE_EFFECT)
        *r = (Row){"触发特效","单独设置这条规则的特效。可以覆盖引用的特效，不改变引用的外观或腰部。",
                   inherited ? borrow_effects : rule_effects, FX_OFF+1,
                   .flags=commit_scene && enabled_rule(rule) ? 0 : PURPLELIB_ROW_DISABLED};
    else if (i == RULE_PLAY) {
        static const char *actual[TRIGGER_COUNT];
        U style=enabled_rule(rule)?rule_effect(ref):FX_OFF;
        actual[event]=effects[style];
        *r=(Row){"试播此特效","在村庄或任务中按 A 试播当前规则的特效，不改变穿戴。",
                 &actual[event],1,PURPLELIB_ROW_ACTION,
                 .flags=can_sample_fx() && style!=FX_OFF ?
                        0 : PURPLELIB_ROW_DISABLED};
    }
    else if (i == RULE_HP && event == LOW_HP) {
        *r = percent_selector("血量阈值","按最大体力计算，默认 40%。跟随引用时使用来源配置的阈值。");
        if (inherited) r->flags |= PURPLELIB_ROW_DISABLED;
    } else return false;
    return true;
}
static void set_preview(U mode) {
    if (mode >= PREVIEW_COUNT || (mode && !can_preview())) return;
    preview_mode = mode;
    resolve_form();
    LOG("preview=%u source=%u hp=%u look=%u hidden=%u", mode,edit_look,preview_hp,player_look(),current_waist_hidden());
}
static U profile_value(U i) {
    if (i == PROFILE_SOURCE) return look_position(0,edit_look);
    if (i == PROFILE_PARENT) return look_position(0,profiles[edit_look].parent);
    if (i == BASE_WAIST) return !waist_hidden[edit_look];
    if (i == FX_DEFAULT) return default_effect-1;
    if (i == FX_LOOK) return profiles[edit_look].effect;
    if (i == PREVIEW) return preview_mode;
    if (i == TEST_HP) return preview_hp - 1;
    return 0;
}
static U rule_value(U event, U i) {
    RuleRef ref = rule_for(edit_look,event);
    const Rule *rule = ref.rule;
    if (i == RULE_SOURCE) return look_position(0,edit_look);
    if (i == RULE_MODE) return profiles[edit_look].rules[event].mode;
    if (i == RULE_TARGET) return look_position(0,rule->target);
    if (i == RULE_EFFECT) return profiles[edit_look].rules[event].effect;
    if (i == RULE_WAIST) return rule->waist;
    if (i == RULE_PREVIEW) return preview_mode == event_preview(event);
    if (i == RULE_HP) return threshold(ref.owner) - 1;
    return 0;
}
static void edit_profile(U i, U v) {
    if (i == PROFILE_SOURCE && v <= rows[0]) {
        select_profile(ids[0][v]);
        resolve_form();
    } else if (i == PROFILE_PARENT) {
        if (v > rows[0]) return;
        U parent = ids[0][v];
        if (!valid_parent(edit_look,parent) || parent == profiles[edit_look].parent) return;
        profiles[edit_look].parent = parent;
        preview_hp = threshold(rule_for(edit_look,LOW_HP).owner);
        resolve_form();
        LOG("link source=%u parent=%u",edit_look,parent);
        config(true);
    } else if (i == BASE_WAIST && v <= 1 && looks[edit_look].part[WAIST]) {
        waist_hidden[edit_look] = !v;
        resolve_form();
        config(true);
    } else if (i == FX_DEFAULT && v < FX_OFF) {
        default_effect = v+1;
        config(true);
    } else if (i == FX_LOOK && v <= FX_OFF) {
        profiles[edit_look].effect = v;
        config(true);
    } else if (i == PREVIEW) {
        set_preview(v);
    } else if (i == TEST_HP && v < 100) {
        preview_hp = v + 1;
        resolve_form();
    }
}
static void edit_rule(U event, U i, U v) {
    Rule *rule = &profiles[edit_look].rules[event];
    if (i == RULE_SOURCE) {
        edit_profile(PROFILE_SOURCE,v);
        return;
    }
    if (i == RULE_PREVIEW) {
        if (event == LOW_HP) preview_hp = threshold(rule_for(edit_look,LOW_HP).owner);
        set_preview(v ? event_preview(event) : PREVIEW_OFF);
        return;
    }
    if (i == RULE_MODE && v <= SWITCH_BLOCK) {
        if (!rule->mode && (v == SWITCH_OUTFIT || v == SWITCH_WAIST)) {
            RuleRef inherited = rule_for(edit_look,event);
            if (enabled_rule(inherited.rule)) personal_rule(inherited);
        }
        rule->mode = v;
        if (event == LOW_HP) preview_hp = threshold(rule_for(edit_look,event).owner);
        if (!enabled_rule(rule_for(edit_look,event).rule) && preview_mode == event_preview(event))
            preview_mode = PREVIEW_OFF;
    } else if (i == RULE_TARGET && v <= rows[0])
        rule->target = ids[0][v];
    else if (i == RULE_WAIST && v <= HIDE_WAIST)
        rule->waist = v;
    else if (i == RULE_EFFECT && v <= FX_OFF && enabled_rule(rule_for(edit_look,event).rule))
        rule->effect = v;
    else if (i == RULE_HP && event == LOW_HP && v < 100) {
        profiles[edit_look].threshold = v + 1;
        preview_hp = v + 1;
    } else return;
    resolve_form();
    LOG("rule source=%u event=%u mode=%u target=%u waist=%u threshold=%u effect=%u",
        edit_look,event,rule->mode,rule->target,rule->waist,threshold(edit_look),rule->effect);
    if (i == RULE_HP)
        pending_save = 12;
    else
        config(true);
}
