#include "panel_api.h"
#include "text.inc"
static int panel_id;
static U batch;
static Opt *page=&main_menu;
static int picking=-1;
static char search[128];
static U folder_index,folder_len;
static void navigate(Opt *next){
    page=next;picking=-1;search[0]=0;folder_index=folder_len=batch=0;
    if(pending_save)config(true);
}
static Opt *child_page(U i){
    static Opt *main_children[]={NULL,&party,&guns,&cat_page,&profile_page,&room_page,&settings,&reset_page};
    if(page==&main_menu)return main_children[i];
    if(page==&settings)return i==ABOUT?&about:&mounts;
    if(page==&profile_page && i>=FIRST_RULE && i<FIRST_RULE+TRIGGER_COUNT)return rule_pages+i-FIRST_RULE;
    return &main_menu;
}
static Opt *parent_page(void){
    if(rule_index(page)<TRIGGER_COUNT)return &profile_page;
    if(page==&mounts || page==&about)return &settings;
    return &main_menu;
}
static void label_text(const char *fmt,...){
    char line[1024];va_list args;
    va_start(args,fmt);vsnprintf(line,sizeof line,fmt,args);va_end(args);
    char *s=line;
    while(*s){
        char *end=s;
        U width=0;
        while(*end && *end!='\n'){
            U next=width+((Byte)*end<128?1:2);
            if(next>(panel_focus?42:34))break;
            width=next;
            end++;while(((Byte)*end&192)==128)end++;
        }
        char tail=*end;*end=0;
        if(queue_text(s,font_px+pad_px,0x00c7ddfb))rm.ui_space(font_px+pad_px);
        else rm.ui_text(api,s);
        offset_y+=font_px+2*pad_px;
        *end=tail;s=end+(tail=='\n');
    }
}
static bool button(const char *name,U i,const char *value){
    char label[480],brief[224];
    short_name(brief,value?value:"",160);
    snprintf(label,sizeof label,"%s%s%s",name,*brief?"  ":"",brief);
    if(queue_text(label,font_px+2*pad_px,0xffffff))
        snprintf(label,sizeof label,"%*s##hw%u",panel_focus?46:38,"",i);
    else snprintf(label,sizeof label,"%s%s%s##hw%u",name,*brief?"  ":"",brief,i);
    bool pressed=rm.ui_button(api,label)!=0;
    advance_control();
    return pressed;
}
static bool contains_text(const char *s,const char *key){
    size_t n=strlen(key);
    for(;*s;++s)if(!_strnicmp(s,key,n))return true;
    return false;
}
static void picker(void){
    Row r={0};U i=picking;
    if(!row(page,0,i,&r) || !r.labels || (r.flags&ROW_DISABLED)){navigate(page);return;}
    U current=get(page,i);
    label_text("%s",r.name);
    if(r.help)label_text("%s",r.help);
    U k=CATEGORIES;
    for(U j=0;j<CATEGORIES;j++)if(r.labels==labels[j])k=j;
    if(r.labels==parent_labels)k=0;
    U nitems=0,per=*search?5:9;
    if(k<CATEGORIES){
        bool flagged=false;
        for(U j=1;j<=rows[k];j++)flagged|=with_plugin[ids[k][j]];
        if(flagged)label_text(forge?"[NRO] 随当前玩家外观启停":"[NRO] 仅资源，需分支版启动器");
        if(current<=rows[k] && with_plugin[ids[k][current]]){
            const char *legacy=legacy_file[owner[ids[k][current]]];
            if(legacy)label_text("%s  %s",module_status(ids[k][current]),legacy);
        }
        if(rm.ui_input(api,"搜索##hw",search,sizeof search))batch=0;
        advance_control();
        const char *folder=folder_len?looks[folder_index].category:"";
        if(folder_len && !*search){
            U start=folder_len;
            while(start && folder[start-1]!='/')start--;
            label_text("分类 / %.*s",(int)(folder_len-start),folder+start);
            if(button("上一级",3001,NULL)){
                batch=0;
                while(folder_len && folder[folder_len-1]!='/')folder_len--;
                if(folder_len)folder_len--;
                return;
            }
        }
        if(button(current?"":"* ",3002,r.labels[0])){choose(page,i,0);navigate(page);return;}
        if(batch && button("上一页",3003,NULL)){batch--;return;}
        if(!*search){
            const char *seen_folders[CAP];U sizes[CAP],used=0;
            for(U j=1;j<r.label_count;j++){
                U id=ids[k][j];
                const char *path=looks[id].category;
                if(folder_len && (strncmp(path,folder,folder_len)||path[folder_len]!='/'))continue;
                const char *part=path+folder_len+!!folder_len;
                if(!*part)continue;
                U n=strcspn(part,"/");
                bool duplicate=false;
                for(U f=0;f<used;f++)if(sizes[f]==n && !strncmp(seen_folders[f],part,n)){duplicate=true;break;}
                if(duplicate)continue;
                seen_folders[used]=part;sizes[used++]=n;
                if(nitems++/per!=batch)continue;
                char name[256];short_name(name,part,n>224?224:n);
                if(button("[+] ",4000+j,name)){
                    batch=0;folder_index=id;folder_len=(U)(part-path)+n;return;
                }
            }
        }
    }
    for(U j=k<CATEGORIES?1:0;j<r.label_count;j++){
        if(k<CATEGORIES){
            U id=ids[k][j];
            const char *path=looks[id].category;
            if(r.labels==parent_labels && !valid_parent(edit_look,id))continue;
            if(*search){
                if(!contains_text(path,search) && !contains_text(r.labels[j],search))continue;
            }else if(strlen(path)!=folder_len || (folder_len && strncmp(path,looks[folder_index].category,folder_len)))continue;
            if(nitems++/per!=batch)continue;
            if(*search && *path){
                const char *last=strrchr(path,'/');
                label_text("分类  %s",last?last+1:path);
            }
        }
        U id=k<CATEGORIES?ids[k][j]:0;
        struct Model *m=expression_for[owner[id]];
        const char *tag=m?(m->voice?"[表情+口型]":"[表情]"):
                         expression_present[owner[id]]?"[表情未识别]":"";
        char prefix_text[80];
        snprintf(prefix_text,sizeof prefix_text,"%s%s%s",j==current?"* ":"",with_plugin[id]?"[NRO]":"",tag);
        if(button(prefix_text,1000+j,r.labels[j])){
            choose(page,i,j);navigate(page);return;
        }
    }
    if(nitems>per*(batch+1) && button("下一页",3004,NULL))batch++;
    if(!nitems && *search)label_text("没有找到匹配的外观。");
}
static void panel_contents(const RmHostApi *a,void *user){
    (void)user;panel_tick=4;
    if(!active){label_text("%s",failure);return;}
    if(picking>=0){if(button("返回",3000,NULL)){navigate(page);return;}picker();return;}
    if(page!=&main_menu){
        if(button("返回",3000,title(page,0))){navigate(parent_page());return;}
    }else{
        label_text("猎人衣橱  人物%u  武器%u  猫%u",rows[0],count-rows[0]-rows[PALICO],rows[PALICO]);
        if(!count)label_text("放入衣橱 mods 文件夹后重启游戏。");
        if(truncated || count==CAP || nfiles==LIMIT)label_text("已达到外观或部件数量上限。");
    }
    if(config_error)label_text("未保存，请检查 data 目录权限。");
    if(page==&about){
        label_text("猎人衣橱 3.0.0 beta 4\n%s",author);
        U legacy=0;
        for(U j=1;j<=count;j++)legacy+=!!with_plugin[j];
        label_text("Relink API v%u   GU 1.4.0\n外观 %u / %u   ARC %u / %u\n表情 %u   附带旧插件 %u",a->version,count,CAP,nfiles,LIMIT,nmodels,legacy);
        label_text("表情缓存 %.1f MiB\n峰值 %.1f MiB   上限 16 MiB",pose_bytes/1048576.,pose_peak/1048576.);
        HwSelectionV1 s;
        if(hw_query_v1(&s,sizeof s)>0){
            label_text("%s%s",s.flags&HW_SAVE_CARD?"选档":s.flags&HW_QUEST?"任务":"村庄",s.flags&HW_SWITCHING?"  正在切换":"");
            if(s.weapon_key)label_text("武器 w%02u / %03u%s",s.weapon_kind,s.weapon_model,s.flags&HW_LEGACY_NRO?"  [NRO]":"");
            if(*s.weapon_tag)label_text("武器 ID  %s",s.weapon_tag);
            if(*s.outfit_tag)label_text("人物 ID  %s",s.outfit_tag);
        }
        return;
    }
    if(page==&reset_page){
        label_text("%s",reset_help);
        if(button("否，保留当前选项",1,NULL)){reset_result=RESET_CANCELLED;navigate(&main_menu);}
        else if(button("是，初始化所有选项",2,NULL)){reset_result=reset_all_options();parent_subject=CAP+1;navigate(&main_menu);}
        return;
    }
    if(page==&room_page)label_text("切换村庄或读档后生效。");
    if(page==&settings)label_text("按住 LB，左右换装，下切腰部，上预览。");
    for(U i=0;i<32;i++){
        Row r={0};
        if(!row(page,0,i,&r))break;
        U value=get(page,i);
        const char *s=r.labels && value<r.label_count?r.labels[value]:"";
        char warning[900];
        if(page==&guns && with_plugin[weapons[kind_at(i)]]){
            snprintf(warning,sizeof warning,"[NRO] %s",s);
            s=warning;
        }
        if(r.flags&ROW_DISABLED || (r.kind==ROW_ACTION && i==RULE_FROM && rule_index(page)<TRIGGER_COUNT)){
            label_text("%s  %s",r.name,*s?s:"不可用");continue;
        }
        if(r.kind==ROW_NUMBERS){
            U v=(U)(rm.ui_slider(a,r.name,value+1,1,100,1)+.5);
            advance_control();
            if(v>=1 && v<=100 && v-1!=value)choose(page,i,v-1);
        }else if(r.kind==ROW_LABELS && r.label_count==2 && !(r.flags&ROW_LIST) &&
                (equal(r.labels[0],"关闭") || equal(r.labels[0],"隐藏"))){
            U v=!!rm.ui_checkbox(a,r.name,value);
            advance_control();
            if(v!=value)choose(page,i,v);
        }else if(button(r.name,i,s)){
            if(r.kind==ROW_PAGE){reset_result=RESET_IDLE;navigate(child_page(i));}
            else if(r.kind==ROW_ACTION){
                if(page==&profile_page && i==FX_PLAY)play_sample();
                if(rule_index(page)<TRIGGER_COUNT && i==RULE_PLAY)play_event(rule_index(page));
            }else picking=i;
            return;
        }
    }
    if(page==&settings){
        struct Model *m=current_expression();
        if(!m)label_text(expression_present[owner[player_look()]]?"当前外观的表情文件未识别":"当前外观未附带表情数据");
        else {
            if(!m->bound)label_text("已读取表情，等待匹配人物模型");
            else label_text(m->blink?"支持眨眼，按 End 切换手动表情":"手动表情，按 End 切换强度");
            if(m->voice)label_text(game_play_source?"单人任务中攻击发声时触发口型":"当前版本无法读取攻击语音");
        }
        if(nmodels){
            label_text("表情设置（所有支持的外观共用）");
            bool v=rm.ui_checkbox(a,"自动眨眼",auto_blink);advance_control();
            if(v!=auto_blink){set_auto_blink(v);config(true);}
            if(!auto_blink){
                int q=(int)(rm.ui_slider(a,"表情强度",strength,0,STEPS,1)+.5);
                advance_control();
                if(q!=strength){set_strength(q);pending_save=12;}
            }
            v=rm.ui_checkbox(a,"攻击发声时动嘴",voice_enabled);advance_control();
            if(v!=voice_enabled){voice_enabled=v;config(true);}
        }
        label_text(forge?"[NRO] 只使用可信外观包。原生表情独立生效。":"[NRO] 本启动器仅支持资源和内置表情。");
        U outfit=player_look(),kind=selection.weapon_kind;
        if(with_plugin[outfit])label_text("人物插件  %s",module_status(outfit));
        if(selection_live && kind<15 && with_plugin[weapons[kind]])label_text("武器插件  %s",module_status(weapons[kind]));
    }
    if(page==&main_menu && player_look()){
        label_text("当前显示  %s",looks[player_look()].name);
        if(*looks[player_look()].category)label_text("当前分类  %s",looks[player_look()].category);
    }
}
static void panel_cb(const RmHostApi *a,void *user){
    text_begin();
    panel_contents(a,user);
    text_end();
    if(!panel_focus)panel_padding(588.f*legacy_scale()-offset_y);
}
RM_NATIVE_EXPORT int hw_close_panel_v1(void){
    if(!api || !panel_id || rm.ui_panel_remove(api,panel_id))return 0;
    panel_id=0;
    navigate(&main_menu);
    if(pending_save)config(true);
    return 1;
}
static void show_panel(const RmHostApi *a,void *user){
    (void)user;
    if(panel_id && panel_focus && panel_focus(a,panel_id,1))return;
    if(hw_close_panel_v1())return;
    close_peer("anime-toon","anime_toon.dll","anime_toon_close_panel_v1");
    navigate(&main_menu);
    if(rm.ui_panel_add_ex(a,panel_focus?"Hunter Wardrobe   F1 切换   Esc 返回###HWEditor":"Hunter Wardrobe###DazeModPanel",panel_cb,NULL,1,1,8,24,1,panel_focus?344:286,650,&panel_id))
        LOG("panel failed: %s",rm.last_error(a));
    else if(panel_focus)panel_focus(a,panel_id,1);
}
