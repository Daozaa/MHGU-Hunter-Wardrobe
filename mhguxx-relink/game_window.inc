// SPDX-License-Identifier: GPL-3.0-only
// Native Relink implementation of the GU Options window. Layout, navigation
// and disabled-row handling adapted from Purple-lib r40 (GPL-3.0-or-later),
// Copyright (c) 2026 PurplefinNeptuna. See README.md.
enum { UI_ROWS=8, UI_LABELS=16, UI_BROWSE=1, UI_EDIT=2, UI_CLOSE=8 };
enum { WIN_CURSOR=0x4c, WIN_ROW=0x59, WIN_PAGE=0x5c, WIN_STATE=0x74,
       WIN_DIRTY=0x78, WIN_RUNNING=0x80, PAD_CELL_MENU=0x188c670 };
typedef struct {
    // Keep all pointers handed to the game stable until it closes.
    U table[2+0xa4/4];
    char mod_name[48], title[128], help[512];
    struct { char name[128], label[UI_LABELS][64]; } lines[UI_ROWS];
    U color;
} GameStrings;
static GameStrings *ui;
static U window_table;
static struct {
    Opt *current;
    struct {Opt *parent; U index;} stack[6];
    U depth, total, window, disabled;
    bool editing, refresh;
    U edit_index, before, value;
    U holder[16], color[16];
    U wrap, saved_wrap, wrap_fn;
    bool list;
    U origin, kind, prefix_len, folder_id, hover_cursor, item_count, page;
} gm;
static struct { U value, folder_end; } *game_items;
static size_t game_item_capacity;
enum { PICKER_PAGE_SIZE = 100 };
static U picker_count(U total) {
    return total > PICKER_PAGE_SIZE ? PICKER_PAGE_SIZE+2 : total;
}
static U picker_index(U page, U row, U total) {
    if (total <= PICKER_PAGE_SIZE) return row < total ? row : UINT32_MAX;
    if (row < 2 || row >= PICKER_PAGE_SIZE+2) return UINT32_MAX;
    uint64_t index = (uint64_t)page*PICKER_PAGE_SIZE+row-2;
    return index < total ? (U)index : UINT32_MAX;
}
static bool picker_turn(U *page, U row, U total) {
    if (total <= PICKER_PAGE_SIZE) return false;
    if (row == 0 && *page > 0) { --*page; return true; }
    if (row == 1 && *page < (total-1)/PICKER_PAGE_SIZE) { ++*page; return true; }
    return false;
}
static const char *picker_nav(U page, U row, U total, bool *valid) {
    *valid = picker_turn(&page, row, total);
    if (row == 0) return "上一页";
    if (row == 1) return "下一页";
    return " ";
}

static U game_text(char *out,U bytes,const char *s,U width){
    const char *p=s?s:""; U n=0,used=0;
    while(*p){
        U cells=(Byte)*p<128?1:2;
        const char *next=p+1;
        while(((Byte)*next&192)==128)next++;
        U len=(U)(next-p);
        if(used+cells>width || n+len+4>bytes){memcpy(out+n,"...",3);n+=3;break;}
        memcpy(out+n,p,len);n+=len;p=next;used+=cells;
    }
    out[n]=0;return H2G(out);
}
#define UI_TEXT(dest,s,width) game_text(dest,sizeof(dest),s,width)
static void game_help(const char *text){
    CALL(GU(0x65e5bc),4,0,1,14,0,1,UI_TEXT(ui->help,text,130));
}
static U ui_text_part(U obj,U instance,U part){
    U gui=AT(obj+0x24),table=gui?AT(gui+0xf8):0;
    if(!table || instance>=AT(gui+0x298))return 0;
    U item=AT(table+instance*4);
    if(!item)return 0;
    U vt=AT(item);
    if(vt==GU(0x178f7ac) || vt==GU(0x178f848))return item;
    U parts=AT(item+0xd8);
    if(!parts)return 0;
    U h=AT(parts+4*part);
    return h && (AT(h)==GU(0x178fdc8) || AT(h)==GU(0x178fe58))?h:0;
}
static void game_wrap(bool enable){
    if(!enable){
        if(gm.wrap)CALL(GU(gm.wrap_fn+12),gm.wrap,gm.saved_wrap);
        gm.wrap=0;return;
    }
    U cell=AT(GU(0x1899458));
    U manager=cell?CALL(GU(0x55d2b4),cell,0):0;
    U bar=manager?CALL(GU(0x65cb3c),manager,4):0;
    if(!bar)return;
    if(AT(bar)==GU(0x1777b48))gm.wrap=ui_text_part(bar,1,13);
    if(AT(bar)==GU(0x1777bc0))gm.wrap=ui_text_part(bar,9,1);
    if(!gm.wrap)return;
    U vt=AT(gm.wrap);
    gm.wrap_fn=(vt==GU(0x178f7ac) || vt==GU(0x178f848))?0xa3d434:0xa53318;
    gm.saved_wrap=CALL(GU(gm.wrap_fn),gm.wrap);
    CALL(GU(gm.wrap_fn+12),gm.wrap,2);
}
static void game_colors(U mask){
    U gray=AT(GU(0x18993e4)+11*4);
    for(U i=0;i<16;i++){
        U slot=i/2;
        bool dim=gray && (mask & (1u<<slot));
        if(!dim && !gm.holder[i])continue;
        U h=ui_text_part(gm.window,AT(GU(0x16256bc)+slot*4),1+i%2);
        if(h && (AT(h)==GU(0x178fdc8) || AT(h)==GU(0x178fe58))){
            if(dim){
                if(gm.holder[i]!=h){
                    CALL(GU(0xa530b0),H2G(&ui->color),h);
                    gm.color[i]=ui->color;gm.holder[i]=h;
                }
                ui->color=gray;
            }else if(gm.holder[i]==h)ui->color=gm.color[i];
            else {gm.holder[i]=0;continue;}
            CALL(GU(0xa530bc),h,H2G(&ui->color));
        }
        if(!dim)gm.holder[i]=0;
    }
}
static U game_index(U p,U r){return (p&65535)*UI_ROWS+(r&255);}
static U game_cursor(void){
    return game_index(LD16(gm.window+WIN_PAGE),BYTE(gm.window+WIN_ROW));
}
static U game_rows(void){
    if(!gm.current)return 1;
    Row r;U n=0;
    while(n<32 && row(gm.current,0,n,&r))n++;
    return n;
}
static void game_show(U n,U index){
    U w=gm.window;
    gm.total=n;gm.editing=false;gm.disabled=0;
    CALL(GU(0x54ee34),w+WIN_CURSOR,n,3);
    if(index>=n)index=0;
    ST16(w+WIN_PAGE,index/UI_ROWS);BYTE(w+WIN_ROW)=index%UI_ROWS;
    AT(w+WIN_DIRTY)|=1;
    if(pending_save)config(true);
}
static void game_enter(Opt *next,U i){
    if(!next || gm.depth>=sizeof gm.stack/sizeof gm.stack[0])return;
    gm.stack[gm.depth++]=(typeof(*gm.stack)){gm.current,i};
    gm.current=next;reset_result=RESET_IDLE;
    game_show(game_rows(),0);
}
static void game_back(void){
    if(!gm.depth)return;
    gm.current=gm.stack[--gm.depth].parent;
    game_show(game_rows(),gm.stack[gm.depth].index);
}
static const char *game_category(U v){
    return gm.kind<CATEGORIES && v && v<=rows[gm.kind]?looks[ids[gm.kind][v]].category:"";
}
// Build just the direct children of a category. The folder path is a slice
// of a catalog string, so navigation does not need a fixed depth limit.
static void game_list(U folder,U len,U focus){
    Row r;
    if(!row(gm.current,0,gm.origin,&r) || !r.labels)return;
    void *grown = catalog_grow(game_items, &game_item_capacity, r.label_count, sizeof *game_items);
    if (!grown) return;
    game_items = grown;
    set_menu_hover(0,0);
    gm.list=true;gm.folder_id=folder;gm.prefix_len=len;
    const char *parent=game_category(folder);
    U n=0,pos=0;
    if(!len)game_items[n++]=(typeof(*game_items)){0,0};
    for(U i=1;i<r.label_count;i++){
        if(r.labels==parent_labels && !valid_parent(edit_look,ids[0][i]))continue;
        const char *s=game_category(i);
        U end=0;
        if(len && (strncmp(s,parent,len) || (s[len] && s[len]!='/')))continue;
        if(s[len]){
            U start=len+!!len;
            end=start+(U)strcspn(s+start,"/");
            U j=0;
            while(j<n && (game_items[j].folder_end!=end ||
                          strncmp(game_category(game_items[j].value),s,end)))j++;
            if(j<n){if(i==focus)pos=j;continue;}
        }
        if(i==focus)pos=n;
        game_items[n++]=(typeof(*game_items)){i,end};
    }
    gm.item_count = n;
    gm.page = pos/PICKER_PAGE_SIZE;
    gm.hover_cursor=pos%PICKER_PAGE_SIZE+(n>PICKER_PAGE_SIZE?2:0);
    if(n)game_show(picker_count(n),gm.hover_cursor);
    else {gm.list=false;game_show(game_rows(),gm.origin);}
}
static void game_open_list(U i,const Row *r){
    gm.origin=i;gm.kind=CATEGORIES;
    for(U j=0;j<CATEGORIES;j++)if(r->labels==labels[j])gm.kind=j;
    if(r->labels==parent_labels)gm.kind=0;
    game_list(0,0,get(gm.current,i));
}
static void game_leave_list(void){
    if(gm.prefix_len){
        U len=gm.prefix_len;
        const char *s=game_category(gm.folder_id);
        while(len && s[len-1]!='/')len--;
        game_list(gm.folder_id,len?len-1:0,gm.folder_id);
    }else {set_menu_hover(0,0);gm.list=false;game_show(game_rows(),gm.origin);}
}
static const char *game_list_name(U i,const Row *r,char *buf,U size){
    U v=game_items[i].value,end=game_items[i].folder_end;
    if(v>=r->label_count)return "";
    if(end){
        U start=gm.prefix_len+!!gm.prefix_len;
        snprintf(buf,size,"[+] %.*s",(int)(end-start),game_category(v)+start);
        return buf;
    }
    return r->labels[v];
}
static U window_count(U w){return gm.total;}
static U window_title(U w){
    Row r;
    const char *s=!gm.current?"Mod 选项":gm.list && row(gm.current,0,gm.origin,&r)?
                  r.name:title(gm.current,0);
    return UI_TEXT(ui->title,s,42);
}
static U edit_value(U i){
    return gm.editing && gm.edit_index==i?gm.value:get(gm.current,i);
}
static bool inline_value(const Row *r){
    return !(r->flags&(ROW_DISABLED|ROW_LIST)) && (r->kind==ROW_LABELS || r->kind==ROW_NUMBERS);
}
static void window_describe(U w,U rec,U p,U slot){
    U i=game_index(p,slot);slot&=255;
    if(i>=gm.total || slot>=UI_ROWS || !rec)return;
    Row r={0};char tmp[1024];
    const char *status = NULL;
    if(!gm.current)r=(Row){"猎人衣橱",NULL,NULL,0,ROW_PAGE};
    else if(!row(gm.current,0,gm.list?gm.origin:i,&r))return;
    if(gm.list) {
        U index = picker_index(gm.page, i, gm.item_count);
        bool valid = index != UINT32_MAX;
        const char *name = valid ? game_list_name(index,&r,tmp,sizeof tmp) :
                                   picker_nav(gm.page,i,gm.item_count,&valid);
        if (index != UINT32_MAX && !game_items[index].folder_end)
            status = picker_value(gm.current,gm.origin,game_items[index].value);
        r = (Row){name,NULL,NULL,0,ROW_ACTION,.flags=valid?0:ROW_DISABLED};
    }
    if(r.flags&ROW_DISABLED)gm.disabled|=1u<<slot;
    typeof(*ui->lines) *line=&ui->lines[slot];
    AT(rec)=UI_TEXT(line->name,r.name,gm.list?32:28);
    AT(rec+4)=8;BYTE(rec+8)=0;ST16(rec+10,0);ST16(rec+12,0);BYTE(rec+14)=1;
    if(!inline_value(&r)){
        U v=r.kind==ROW_LABELS?get(gm.current,i):0;
        const char *s=status ? status : r.labels && v<r.label_count ? r.labels[v] : "";
        if(r.kind==ROW_NUMBERS){
            if(gm.current==&settings && i==EXPR_STRENGTH)s="--";
            else {
                snprintf(tmp,sizeof tmp,"%d%s",r.first+(int)get(gm.current,i)*r.step,r.suffix?r.suffix:"");
                s=tmp;
            }
        }
        AT(rec+16)=UI_TEXT(line->label[0],s,11);
    }else if(r.kind==ROW_NUMBERS){
        U v=edit_value(i);
        ST16(rec+10,v?0:1);ST16(rec+12,v+1<r.value_count?2:1);BYTE(rec+14)=3;
        for(U j=0;j<3;j++){
            int q=(int)v+(int)j-1;
            if(q<0 || q>=(int)r.value_count)q=(int)v;
            snprintf(line->label[j],sizeof line->label[j],"%d%s",r.first+q*r.step,r.suffix?r.suffix:"");
            AT(rec+16+j*4)=H2G(line->label[j]);
        }
    }else if(r.label_count && r.label_count<=UI_LABELS){
        BYTE(rec+8)=!(r.flags&ROW_NO_WRAP);
        ST16(rec+12,r.label_count-1);BYTE(rec+14)=r.label_count;
        for(U j=0;j<r.label_count;j++)AT(rec+16+j*4)=UI_TEXT(line->label[j],r.labels[j],24);
    }
}
static U window_get(U w,U p,U slot){
    U i=game_index(p,slot);Row r;
    if(!gm.current || gm.list || i>=gm.total || !row(gm.current,0,i,&r) || !inline_value(&r))return 0;
    if(r.kind==ROW_NUMBERS)return 1;
    U v=edit_value(i);
    return v<r.label_count?v:0;
}
// The engine sends the original value on B. Buffer edits locally until
// confirmation, so held directions never write a series of partial rules.
static void window_set(U w,U p,U slot,U rec,U value){
    U i=game_index(p,slot);Row r;
    if(!gm.editing || i!=gm.edit_index || !row(gm.current,0,i,&r) || !inline_value(&r))return;
    if(r.kind==ROW_NUMBERS){
        if(value==1)gm.value=gm.before;
        if(value==0 && gm.value)gm.value--;
        if(value==2 && gm.value+1<r.value_count)gm.value++;
    }else if(value<r.label_count)gm.value=value;
}
static void window_browse(U w){
    CALL(GU(0x54ecc0),w+WIN_CURSOR,0);
    AT(w+WIN_STATE)=UI_BROWSE;AT(w+WIN_DIRTY)|=1;
}
static void window_state(U w,U p,U slot,U rec){
    if(AT(w+WIN_STATE)!=UI_EDIT)return;
    U i=game_index(p,slot);Row r;
    if(i>=gm.total){window_browse(w);return;}
    if(!gm.current){window_browse(w);game_enter(&main_menu,0);return;}
    if(!row(gm.current,0,gm.list?gm.origin:i,&r) || (r.flags&ROW_DISABLED)){
        window_browse(w);return;
    }
    if(gm.list){
        window_browse(w);
        if (picker_turn(&gm.page, i, gm.item_count)) {
            set_menu_hover(0,0);
            gm.hover_cursor = i;
            AT(w+WIN_DIRTY) |= 1;
            return;
        }
        U index = picker_index(gm.page, i, gm.item_count);
        if (index == UINT32_MAX) return;
        U v=game_items[index].value,end=game_items[index].folder_end;
        if(end){game_list(v,end,0);return;}
        set_menu_hover(0,0);
        if(v<r.label_count && v!=get(gm.current,gm.origin))choose(gm.current,gm.origin,v);
        gm.list=false;game_show(game_rows(),gm.origin);
    }else if(inline_value(&r)){
        gm.editing=true;gm.edit_index=i;gm.before=gm.value=get(gm.current,i);
    }else{
        window_browse(w);
        if(r.flags&ROW_LIST)game_open_list(i,&r);
        else if(r.kind==ROW_PAGE)game_enter(child_page(gm.current,i),i);
        else if(r.kind==ROW_ACTION){
            page_action(gm.current,i);
            if(gm.current==&reset_page)game_back();
        }
    }
}
static void window_redraw(U w){
    gm.disabled=0;
    CALL(GU(0x5e635c),w);
    game_colors(gm.disabled);
    U i=game_cursor();Row r;
    const char *s="更换人物、武器、随从及管家外观，编辑变身配置。";
    char help[1200];
    if(gm.current && i<gm.total && row(gm.current,0,gm.list?gm.origin:i,&r)){
        s=r.help;
        U index = gm.list ? picker_index(gm.page, i, gm.item_count) : UINT32_MAX;
        if(gm.list && index != UINT32_MAX){
            U v=game_items[index].value;
            const char *path=game_category(v);
            if(game_items[index].folder_end){
                snprintf(help,sizeof help,"打开分类  %.*s",(int)game_items[index].folder_end,path);s=help;
            }else if(v<r.label_count){
                U id=gm.kind<CATEGORIES?ids[gm.kind][v]:0;
                snprintf(help,sizeof help,"%s%s%s%s",with_plugin[id]?"[NRO] ":"",*path?path:"",*path?" / ":"",r.labels[v]);
                s=help;
            }
        }else if((r.flags&ROW_LIST) && r.labels && get(gm.current,i)<r.label_count){
            snprintf(help,sizeof help,"%s\n%s",r.labels[get(gm.current,i)],s?s:"");s=help;
        }else if(r.flags&ROW_DISABLED){
            snprintf(help,sizeof help,"不可用  %s",s?s:"");s=help;
        }
    }
    game_help(config_error?"衣橱设置保存失败，请检查 data 目录。":s);
}
static void window_frame(U w){
    U state=AT(w+WIN_STATE);
    if(state==UI_CLOSE && AT(w+WIN_RUNNING)==2 && (gm.depth || gm.list)){
        AT(w+WIN_STATE)=UI_BROWSE;AT(w+WIN_RUNNING)=1;
        if(gm.list)game_leave_list();else game_back();
        return;
    }
    if(gm.list && state==UI_BROWSE){
        U i=game_cursor();
        if(i<gm.total && i!=gm.hover_cursor){
            gm.hover_cursor=i;
            U index = picker_index(gm.page, i, gm.item_count);
            if (index == UINT32_MAX || game_items[index].folder_end) set_menu_hover(0,0);
            else preview_menu_choice(gm.current,gm.origin,game_items[index].value);
            AT(w+WIN_DIRTY)|=1;
        }
    }
    if(!gm.editing)return;
    U i=gm.edit_index;Row r;
    if(state!=UI_EDIT){
        gm.editing=false;
        if(state==UI_BROWSE && gm.before!=gm.value && get(gm.current,i)==gm.before &&
           row(gm.current,0,i,&r) && inline_value(&r))choose(gm.current,i,gm.value);
        AT(w+WIN_DIRTY)|=1;
        return;
    }
    U pad=AT(GU(PAD_CELL_MENU));
    if(!pad || !row(gm.current,0,i,&r) || r.kind!=ROW_NUMBERS)return;
    U move=AT(pad+0x6c34)&~AT(pad+0x6bfc)&0xa0;
    if(move==0x80 && gm.value)gm.value--;
    else if(move==0x20 && gm.value+1<r.value_count)gm.value++;
    else return;
    AT(w+WIN_DIRTY)|=1;CALL(GU(0x54f260),0,4);
}
static void window_update(U w){
    // A room ticket can complete while the user stays on the same row.
    if(gm.current==&room_page && !gm.list){
        static U state,groups,capsules;
        if(state!=room_status || groups!=room_groups || capsules!=room_capsules){
            state=room_status;groups=room_groups;capsules=room_capsules;
            AT(w+WIN_DIRTY)|=1;
        }
    }
    // F1 can be opened over the start menu. Refresh the suspended page
    // on return, and discard any unconfirmed inline edit from before F1.
    if(gm.refresh){
        gm.refresh=false;
        if(gm.editing){window_browse(w);gm.editing=false;}
        if(gm.list){
            U i=game_cursor();
            U index = picker_index(gm.page,i,gm.item_count);
            game_list(gm.folder_id,gm.prefix_len,index!=UINT32_MAX?game_items[index].value:0);
        }
        AT(w+WIN_DIRTY)|=1;
    }
    U pad=AT(GU(PAD_CELL_MENU)),pressed=pad?AT(pad+0x6bfc):0;
    bool block=(pressed&0x2000) && AT(w+WIN_STATE)==UI_BROWSE &&
               (gm.disabled&(1u<<(game_cursor()%UI_ROWS)));
    if(block){AT(pad+0x6bfc)&=~0x2000u;CALL(GU(0x54f260),0,3);}
    CALL(GU(0x5e7000),w);
    if(block)AT(pad+0x6bfc)|=0x2000;
}
