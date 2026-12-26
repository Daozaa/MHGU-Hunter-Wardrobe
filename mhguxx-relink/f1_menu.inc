// SPDX-License-Identifier: GPL-3.0-only
// Embed Hunter Wardrobe directly inside Relink's F1 native submenu (View::RmMods)
// by chaining RmUiOps via runtime PE/COFF symbol resolution. Keeps Single Source
// of Truth with menu.inc (title/row/get/choose/child_page/page_action) and
// degrades cleanly back to the floating panel if COFF symbols are stripped.
#include "host/runtime_mod_ui.h"

typedef struct {
    const char *ptr;
    size_t len;
    char buf[16];
} HwStdString;

typedef void (*HwRmUiBindFn)(const RmUiOps *);
typedef void (*HwPushViewFn)(int view, const HwStdString *first);

enum {
    HW_F1_VIEW_RMMODS = 8, // View::RmMods in runtime/settings_panel.cpp
    HW_F1_PAGE_MODS   = 6, // "mods" page index
};

static const RmUiOps **hw_host_ops_slot;
static HwPushViewFn hw_host_push;
static HwRmUiBindFn hw_rm_ui_bind;
static const RmUiOps *hw_orig_ui_ops;
static RmUiOps hw_ui_ops;
static bool hw_f1_hooked;
static bool hw_f1_browsing_armed;
static Opt *f1_page = &main_menu;
static int f1_picking = -1;
static char f1_search[128];
static U f1_folder_index, f1_folder_len;
static char hw_f1_err[128];

static bool hw_f1_resolve_coff(void) {
    HMODULE exe = GetModuleHandleW(NULL);
    if (!exe) return false;
    hw_rm_ui_bind = (HwRmUiBindFn)(void *)GetProcAddress(exe, "rm_ui_bind");
    if (!hw_rm_ui_bind) return false;

    WCHAR path[MAX_PATH];
    DWORD plen = GetModuleFileNameW(exe, path, MAX_PATH);
    if (!plen || plen >= MAX_PATH) return false;

    HANDLE hf = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER fsz;
    if (!GetFileSizeEx(hf, &fsz) || fsz.QuadPart < (LONGLONG)sizeof(IMAGE_DOS_HEADER) ||
        fsz.QuadPart > (512LL * 1024 * 1024)) {
        CloseHandle(hf);
        return false;
    }
    HANDLE hm = CreateFileMappingW(hf, NULL, PAGE_READONLY, 0, 0, NULL);
    if (!hm) {
        CloseHandle(hf);
        return false;
    }
    const BYTE *file = (const BYTE *)MapViewOfFile(hm, FILE_MAP_READ, 0, 0, 0);
    if (!file) {
        CloseHandle(hm);
        CloseHandle(hf);
        return false;
    }

    size_t length = (size_t)fsz.QuadPart;
    const IMAGE_DOS_HEADER *dos = (const IMAGE_DOS_HEADER *)file;
    bool ok = false;
    if (dos->e_magic == IMAGE_DOS_SIGNATURE && dos->e_lfanew > 0 &&
        (size_t)dos->e_lfanew + sizeof(IMAGE_NT_HEADERS64) <= length) {
        const IMAGE_NT_HEADERS64 *nt = (const IMAGE_NT_HEADERS64 *)(file + dos->e_lfanew);
        if (nt->Signature == IMAGE_NT_SIGNATURE &&
            nt->OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC) {
            size_t start = nt->FileHeader.PointerToSymbolTable;
            size_t sym_count = nt->FileHeader.NumberOfSymbols;
            WORD nsec = nt->FileHeader.NumberOfSections;
            if (start && sym_count && start < length && sym_count <= (length - start) / sizeof(IMAGE_SYMBOL)) {
                size_t strings = start + sym_count * sizeof(IMAGE_SYMBOL);
                DWORD sbytes = 0;
                if (length - strings >= sizeof(DWORD)) {
                    memcpy(&sbytes, file + strings, sizeof(sbytes));
                }
                if (sbytes >= 4 && sbytes <= length - strings) {
                    const IMAGE_SECTION_HEADER *sections = IMAGE_FIRST_SECTION(nt);
                    const char *sym_ops = "g_ops";
                    const char *sym_push =
                        "_ZN12_GLOBAL__N_14pushENS_4ViewERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE";
                    size_t off_ops = 0, off_push = 0;
                    for (size_t i = 0; i < sym_count;) {
                        IMAGE_SYMBOL sym;
                        memcpy(&sym, file + start + i * sizeof(sym), sizeof(sym));
                        i += 1u + sym.NumberOfAuxSymbols;
                        if (sym.SectionNumber <= 0 || sym.SectionNumber > nsec) continue;
                        char sname[9];
                        const char *name = sname;
                        if (sym.N.Name.Short) {
                            memcpy(sname, sym.N.ShortName, 8);
                            sname[8] = 0;
                        } else {
                            DWORD soff = sym.N.Name.Long;
                            if (soff < 4 || soff >= sbytes) continue;
                            name = (const char *)(file + strings + soff);
                            if (!memchr(name, 0, sbytes - soff)) break;
                        }
                        const IMAGE_SECTION_HEADER *sec = &sections[sym.SectionNumber - 1];
                        size_t rva = (size_t)sec->VirtualAddress + sym.Value;
                        if (!off_ops && strcmp(name, sym_ops) == 0 &&
                            (sec->Characteristics & IMAGE_SCN_MEM_WRITE) &&
                            (size_t)sym.Value + sizeof(void *) <= sec->Misc.VirtualSize &&
                            rva + sizeof(void *) <= nt->OptionalHeader.SizeOfImage) {
                            off_ops = rva;
                        } else if (!off_push && strcmp(name, sym_push) == 0 &&
                                   (sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) &&
                                   (size_t)sym.Value + 1 <= sec->Misc.VirtualSize &&
                                   rva + 1 <= nt->OptionalHeader.SizeOfImage) {
                            off_push = rva;
                        }
                        if (off_ops && off_push) break;
                    }
                    if (off_ops && off_push) {
                        uintptr_t exe_base = (uintptr_t)exe;
                        hw_host_ops_slot = (const RmUiOps **)(exe_base + off_ops);
                        hw_host_push = (HwPushViewFn)(exe_base + off_push);
                        ok = true;
                    }
                }
            }
        }
    }

    UnmapViewOfFile(file);
    CloseHandle(hm);
    CloseHandle(hf);
    return ok;
}

static void hw_f1_push_subview(const char *first_row_id) {
    HwStdString s = {0};
    s.ptr = s.buf;
    size_t len = strlen(first_row_id);
    if (len > 15) len = 15;
    s.len = len;
    memcpy(s.buf, first_row_id, len);
    s.buf[len] = 0;
    hw_host_push(HW_F1_VIEW_RMMODS, &s);
}

static void hw_f1_flush_sync(void) {
    if (pending_save) config(true);
    if (game_menu_open) gm.refresh = true;
}

static void hw_f1_navigate(Opt *next) {
    f1_page = next ? next : &main_menu;
    f1_picking = -1;
    f1_search[0] = 0;
    f1_folder_index = 0;
    f1_folder_len = 0;
    hw_f1_err[0] = 0;
    hw_f1_flush_sync();
}

static Opt *hw_f1_parent_page(void) {
    if (rule_index(f1_page) < TRIGGER_COUNT) return &profile_page;
    if (f1_page == &mounts || f1_page == &about) return &settings;
    return &main_menu;
}

static void hw_f1_emit(RmUiEmit emit, void *ctx, const char *id, const char *ttl,
                       const char *value, const char *help, int kind, int en) {
    RmUiRow r;
    memset(&r, 0, sizeof r);
    snprintf(r.id, sizeof r.id, "%s", id ? id : "");
    snprintf(r.title, sizeof r.title, "%s", ttl ? ttl : "");
    snprintf(r.value, sizeof r.value, "%s", value ? value : "");
    snprintf(r.help, sizeof r.help, "%s", help ? help : "");
    r.kind = kind;
    r.enabled = en ? 1 : 0;
    r.header = (kind == RM_UI_HEADER) ? 1 : 0;
    r.action = (kind == RM_UI_ACTION) ? 1 : 0;
    emit(ctx, &r);
}

static U hw_f1_picker_category(const Row *r) {
    for (U j = 0; j < CATEGORIES; ++j)
        if (r->labels == labels[j]) return j;
    if (r->labels == parent_labels) return 0;
    return CATEGORIES;
}

static const char *hw_f1_title(Opt *p) {
    if (p == &main_menu) return "猎人换装";
    return title(p, 0);
}

static void hw_f1_emit_picker(RmUiEmit emit, void *ctx) {
    Row r = {0};
    U i = (U)f1_picking;
    if (!row(f1_page, 0, i, &r) || !r.labels || (r.flags & ROW_DISABLED)) {
        hw_f1_navigate(f1_page);
        hw_f1_emit(emit, ctx, "hw.hdr", hw_f1_title(f1_page), "", "", RM_UI_HEADER, 0);
        return;
    }
    U current = get(f1_page, i);
    U k = hw_f1_picker_category(&r);
    char hdr[200];
    snprintf(hdr, sizeof hdr, "%s · 请选择", r.name ? r.name : "");
    hw_f1_emit(emit, ctx, "hw.hdr", hdr, "", r.help ? r.help : "", RM_UI_HEADER, 0);
    hw_f1_emit(emit, ctx, "hw.back", "← 返回", hw_f1_title(f1_page), "返回上一级菜单。", RM_UI_ACTION, 1);

    if (k < CATEGORIES) {
        hw_f1_emit(emit, ctx, "hw.search", "搜索", f1_search,
                   "输入关键词过滤分类或外观名称。", RM_UI_TEXT, 1);
        const char *folder = f1_folder_len ? looks[f1_folder_index].category : "";
        if (f1_folder_len && !*f1_search) {
            U start = f1_folder_len;
            while (start && folder[start - 1] != '/') start--;
            char up_val[160];
            snprintf(up_val, sizeof up_val, "分类 / %.*s", (int)(f1_folder_len - start), folder + start);
            hw_f1_emit(emit, ctx, "hw.folder_up", "← 上一级分类", up_val, "返回上一级外观分类目录。", RM_UI_ACTION, 1);
        }
        hw_f1_emit(emit, ctx, "hw.pick.0", r.labels[0], current == 0 ? "● 当前" : "",
                   "恢复为原版外观。", RM_UI_ACTION, 1);
        if (!*f1_search) {
            const char *seen_folders[CAP];
            U sizes[CAP], used = 0;
            for (U j = 1; j < r.label_count; ++j) {
                U id = ids[k][j];
                const char *path = looks[id].category;
                if (f1_folder_len && (strncmp(path, folder, f1_folder_len) || path[f1_folder_len] != '/'))
                    continue;
                const char *part = path + f1_folder_len + !!f1_folder_len;
                if (!*part) continue;
                U n = (U)strcspn(part, "/");
                bool dup = false;
                for (U f = 0; f < used; ++f) {
                    if (sizes[f] == n && !strncmp(seen_folders[f], part, n)) { dup = true; break; }
                }
                if (dup) continue;
                if (used < CAP) { seen_folders[used] = part; sizes[used++] = n; }
                char rid[48], fname[160];
                snprintf(rid, sizeof rid, "hw.folder.%u", j);
                snprintf(fname, sizeof fname, "[目录] %.*s", (int)(n > 140 ? 140 : n), part);
                hw_f1_emit(emit, ctx, rid, fname, "打开分类", "进入此外观分类文件夹。", RM_UI_ACTION, 1);
            }
        }
    }

    bool any_match = false;
    for (U j = (k < CATEGORIES ? 1u : 0u); j < r.label_count; ++j) {
        U id = (k < CATEGORIES) ? ids[k][j] : 0;
        const char *path = (k < CATEGORIES) ? looks[id].category : "";
        if (k < CATEGORIES) {
            if (r.labels == parent_labels && !valid_parent(edit_look, id)) continue;
            if (*f1_search) {
                if (!contains_text(path, f1_search) && !contains_text(r.labels[j], f1_search)) continue;
            } else if (strlen(path) != f1_folder_len ||
                       (f1_folder_len && strncmp(path, looks[f1_folder_index].category, f1_folder_len))) {
                continue;
            }
        }
        any_match = true;
        char rid[48], val[160], hlp[512];
        snprintf(rid, sizeof rid, "hw.pick.%u", j);
        struct Model *m = (k < CATEGORIES) ? expression_for[owner[id]] : NULL;
        const char *tag = m ? (m->voice ? "[表情+口型]" : "[表情]")
                            : (k < CATEGORIES && expression_present[owner[id]] ? "[表情未识别]" : "");
        snprintf(val, sizeof val, "%s%s%s",
                 (k < CATEGORIES && with_plugin[id]) ? "[NRO] " : "",
                 tag,
                 j == current ? (tag[0] ? " ● 当前" : "● 当前") : "");
        if (k < CATEGORIES && *f1_search && *path) {
            const char *last = strrchr(path, '/');
            snprintf(hlp, sizeof hlp, "分类: %s%s%s", last ? last + 1 : path,
                     (with_plugin[id] && legacy_file[owner[id]]) ? " | " : "",
                     (with_plugin[id] && legacy_file[owner[id]]) ? legacy_file[owner[id]] : "");
        } else if (k < CATEGORIES && with_plugin[id] && legacy_file[owner[id]]) {
            snprintf(hlp, sizeof hlp, "%s · %s", module_status(id), legacy_file[owner[id]]);
        } else {
            snprintf(hlp, sizeof hlp, "%s", r.help ? r.help : "按确认选择此项。");
        }
        hw_f1_emit(emit, ctx, rid, r.labels[j], val, hlp, RM_UI_ACTION, 1);
    }
    if (!any_match && *f1_search) {
        hw_f1_emit(emit, ctx, "hw.empty", "没有找到匹配的外观", "", "请修改或清空搜索关键词。", RM_UI_ACTION, 0);
    }
}

static void hw_f1_emit_rows(RmUiEmit emit, void *ctx) {
    if (!active) {
        hw_f1_emit(emit, ctx, "hw.hdr", "猎人换装未启动", failure, failure, RM_UI_HEADER, 0);
        return;
    }
    if (f1_picking >= 0) {
        hw_f1_emit_picker(emit, ctx);
        return;
    }

    char hdr[200], val[160], hlp[512];
    if (f1_page == &main_menu) {
        snprintf(hdr, sizeof hdr, "猎人换装  ·  人物 %u  武器 %u  随从猫 %u%s",
                 rows[0], count - rows[0] - rows[PALICO], rows[PALICO],
                 config_error ? "  [未保存]" : "");
    } else {
        snprintf(hdr, sizeof hdr, "%s%s", hw_f1_title(f1_page),
                 config_error ? "  [未保存]" : "");
    }
    hw_f1_emit(emit, ctx, "hw.hdr", hdr, "", "", RM_UI_HEADER, 0);
    if (f1_page != &main_menu) {
        hw_f1_emit(emit, ctx, "hw.back", "← 返回", hw_f1_title(hw_f1_parent_page()),
                   "返回上一级菜单。", RM_UI_ACTION, 1);
    }

    if (f1_page == &about) {
        hw_f1_emit(emit, ctx, "hw.ab.ver", "版本", "猎人换装 3.0.0 beta 6", author, RM_UI_ACTION, 0);
        hw_f1_emit(emit, ctx, "hw.ab.menu", "菜单状态",
                   game_menu_ready ? "原生菜单 + F1 子菜单" : "F1 原生子菜单",
                   game_menu_ready ? "游戏原生菜单与 F1 子菜单均已就绪。" : "游戏原生菜单不可用，请使用 F1 原生子菜单。",
                   RM_UI_ACTION, 0);
        hw_f1_emit(emit, ctx, "hw.ab.weap", "隐藏武器引擎",
                   update_parts_orig ? "双层 (updateParts + 0x800)" : (draw_part ? "回退 (visible_part)" : "不可用"),
                   "优先使用 cPlayer::updateParts 临时掩码与帧末 bit 11 兜底，保留猎虫。",
                   RM_UI_ACTION, 0);
        U legacy = 0;
        for (U j = 1; j <= count; ++j) legacy += !!with_plugin[j];
        snprintf(val, sizeof val, "外观 %u/%u · ARC %u/%u", count, CAP, nfiles, LIMIT);
        snprintf(hlp, sizeof hlp, "Relink API v%u · GU 1.4.0 · 表情 %u · 旧插件 %u · 缓存 %.1f MiB (峰值 %.1f MiB)",
                 api ? api->version : 0, nmodels, legacy, pose_bytes / 1048576., pose_peak / 1048576.);
        hw_f1_emit(emit, ctx, "hw.ab.stat", "资源统计", val, hlp, RM_UI_ACTION, 0);
        HwSelectionV1 s;
        if (hw_query_v1(&s, sizeof s) > 0) {
            snprintf(val, sizeof val, "%s%s",
                     (s.flags & HW_SAVE_CARD) ? "选档" : (s.flags & HW_QUEST) ? "任务" : "村庄",
                     (s.flags & HW_SWITCHING) ? " · 切换中" : "");
            snprintf(hlp, sizeof hlp, "武器 w%02u/%03u · 人物ID %s · 武器ID %s",
                     s.weapon_kind, s.weapon_model,
                     *s.outfit_tag ? s.outfit_tag : "-",
                     *s.weapon_tag ? s.weapon_tag : "-");
            hw_f1_emit(emit, ctx, "hw.ab.live", "当前状态", val, hlp, RM_UI_ACTION, 0);
        }
        return;
    }

    if (f1_page == &reset_page) {
        hw_f1_emit(emit, ctx, "hw.reset.no", "否，保留当前选项", "", "取消初始化并返回主菜单。", RM_UI_ACTION, 1);
        hw_f1_emit(emit, ctx, "hw.reset.yes", "是，初始化所有选项", "", reset_help, RM_UI_ACTION, 1);
        return;
    }

    if (f1_page == &room_page) {
        U category = house.actor ? room_npcs[house.npc].category : 0;
        hw_f1_emit(emit, ctx, "hw.room.info", house.actor ? (category ? "当前管家：艾露猫" : "当前管家：人物") : "管家状态",
                   "", room_help(category), RM_UI_HEADER, 0);
    } else if (f1_page == &settings) {
        hw_f1_emit(emit, ctx, "hw.set.hint", "快捷键：按住 LB + 左右换装 / 下切腰部 / 上预览勇气变身",
                   "", "", RM_UI_HEADER, 0);
    }

    for (U i = 0; i < 32; ++i) {
        Row r = {0};
        if (!row(f1_page, 0, i, &r)) break;
        if (f1_page == &settings && i >= EXPR_BLINK && i <= EXPR_VOICE &&
            (!nmodels || (i == EXPR_STRENGTH && auto_blink))) continue;
        U value = get(f1_page, i);
        const char *s = (r.labels && value < r.label_count) ? r.labels[value] : "";
        char rid[48];
        snprintf(rid, sizeof rid, "hw.row.%u", i);
        int en = (r.flags & ROW_DISABLED) ? 0 : 1;
        if (r.kind == ROW_ACTION && i == RULE_FROM && rule_index(f1_page) < TRIGGER_COUNT) en = 0;

        if (r.kind == ROW_NUMBERS) {
            int cur_num = r.first + (int)(value * (U)r.step);
            snprintf(val, sizeof val, "%d%s", cur_num, r.suffix ? r.suffix : "");
            hw_f1_emit(emit, ctx, rid, r.name, val, r.help ? r.help : "", RM_UI_INT, en);
        } else if (r.kind == ROW_LABELS && !(r.flags & ROW_LIST) && r.label_count == 2) {
            hw_f1_emit(emit, ctx, rid, r.name, s, r.help ? r.help : "", RM_UI_BOOL, en);
        } else if (r.kind == ROW_LABELS && !(r.flags & ROW_LIST) && r.label_count >= 3 && r.label_count <= 8) {
            RmUiRow out;
            memset(&out, 0, sizeof out);
            snprintf(out.id, sizeof out.id, "%s", rid);
            snprintf(out.title, sizeof out.title, "%s", r.name ? r.name : "");
            snprintf(out.value, sizeof out.value, "%s", s);
            snprintf(out.help, sizeof out.help, "%s", r.help ? r.help : "");
            out.kind = RM_UI_CHOICE;
            out.enabled = en;
            out.menu = 1;
            out.nchoices = (int)r.label_count;
            out.selected = value < r.label_count ? (int)value : 0;
            for (U c = 0; c < r.label_count; ++c)
                snprintf(out.choices[c], sizeof out.choices[c], "%s", r.labels[c] ? r.labels[c] : "");
            emit(ctx, &out);
        } else if (r.kind == ROW_LABELS) {
            if (f1_page == &guns && with_plugin[weapons[kind_at(i)]])
                snprintf(val, sizeof val, "[NRO] %s", s);
            else
                snprintf(val, sizeof val, "%s", s);
            snprintf(hlp, sizeof hlp, "%s%s", r.help ? r.help : "",
                     en ? "（左右快速切换，按确认打开列表）" : "");
            hw_f1_emit(emit, ctx, rid, r.name, val, hlp, RM_UI_BOOL, en);
        } else {
            hw_f1_emit(emit, ctx, rid, r.name, s, r.help ? r.help : "", RM_UI_ACTION, en);
        }
    }
}

typedef struct {
    RmUiEmit emit;
    void *ctx;
} HwModsSink;

static void hw_mods_page_filter(void *ctx, const RmUiRow *row_in) {
    HwModsSink *sink = (HwModsSink *)ctx;
    if (!row_in || strncmp(row_in->id, "rm.hunter-wardrobe.", 19) != 0) {
        sink->emit(sink->ctx, row_in);
        return;
    }
    RmUiRow out = *row_in;
    snprintf(out.title, sizeof out.title, "猎人换装");
    if (!active) {
        snprintf(out.value, sizeof out.value, "%s", failure);
        snprintf(out.help, sizeof out.help, "%s", failure);
        out.enabled = 0;
    } else {
        U pl = player_look();
        const char *look_name = pl ? looks[pl].name : "原版外观";
        char brief[96];
        short_name(brief, look_name, sizeof brief - 1);
        snprintf(out.value, sizeof out.value, "%s · %u套", brief, count);
        snprintf(out.help, sizeof out.help,
                 "按确认进入猎人换装 F1 原生子菜单（人物、武器、随从、变身与隐藏武器设置）。");
        out.enabled = 1;
    }
    sink->emit(sink->ctx, &out);
}

static void hw_ui_rows(int page, int language, RmUiEmit emit, void *ctx) {
    if (f1_menu_browsing && page == RM_UI_PAGE_MANAGE) {
        hw_f1_browsing_armed = false;
        hw_f1_emit_rows(emit, ctx);
        return;
    }
    if (f1_menu_browsing && !hw_f1_browsing_armed && page != RM_UI_PAGE_MANAGE) {
        f1_menu_browsing = false;
        f1_page = &main_menu;
        f1_picking = -1;
        f1_search[0] = 0;
        f1_folder_len = 0;
        hw_f1_flush_sync();
    }
    if (page == HW_F1_PAGE_MODS) {
        HwModsSink sink = {emit, ctx};
        hw_orig_ui_ops->rows(page, language, hw_mods_page_filter, &sink);
        return;
    }
    hw_orig_ui_ops->rows(page, language, emit, ctx);
}

static void hw_ui_activate(const char *id) {
    if (id && strcmp(id, "rm.hunter-wardrobe.hunter-wardrobe.open") == 0) {
        f1_menu_browsing = true;
        hw_f1_browsing_armed = true;
        f1_page = &main_menu;
        f1_picking = -1;
        f1_search[0] = 0;
        f1_folder_len = 0;
        hw_f1_err[0] = 0;
        hw_f1_push_subview("hw.row.0");
        return;
    }
    if (f1_menu_browsing && id && strncmp(id, "hw.", 3) == 0) {
        if (!active) return;
        if (strcmp(id, "hw.back") == 0) {
            if (f1_picking >= 0) hw_f1_navigate(f1_page);
            else hw_f1_navigate(hw_f1_parent_page());
            return;
        }
        if (strcmp(id, "hw.folder_up") == 0) {
            while (f1_folder_len && looks[f1_folder_index].category[f1_folder_len - 1] != '/')
                f1_folder_len--;
            if (f1_folder_len) f1_folder_len--;
            return;
        }
        if (strcmp(id, "hw.reset.no") == 0 && f1_page == &reset_page) {
            page_action(f1_page, 0);
            hw_f1_navigate(&main_menu);
            return;
        }
        if (strcmp(id, "hw.reset.yes") == 0 && f1_page == &reset_page) {
            page_action(f1_page, 1);
            hw_f1_navigate(&main_menu);
            return;
        }
        unsigned idx = 0;
        if (sscanf(id, "hw.folder.%u", &idx) == 1 && f1_picking >= 0) {
            Row r = {0};
            if (row(f1_page, 0, (U)f1_picking, &r)) {
                U k = hw_f1_picker_category(&r);
                if (k < CATEGORIES && idx < r.label_count) {
                    U look_id = ids[k][idx];
                    const char *path = looks[look_id].category;
                    const char *part = path + f1_folder_len + !!f1_folder_len;
                    f1_folder_index = look_id;
                    f1_folder_len = (U)(part - path) + (U)strcspn(part, "/");
                }
            }
            return;
        }
        if (sscanf(id, "hw.pick.%u", &idx) == 1 && f1_picking >= 0) {
            Row r = {0};
            if (row(f1_page, 0, (U)f1_picking, &r) && idx < r.label_count) {
                choose(f1_page, (U)f1_picking, idx);
                hw_f1_navigate(f1_page);
            }
            return;
        }
        if (sscanf(id, "hw.row.%u", &idx) == 1 && f1_picking < 0) {
            Row r = {0};
            if (!row(f1_page, 0, idx, &r) || (r.flags & ROW_DISABLED)) return;
            if (r.kind == ROW_PAGE) {
                reset_result = RESET_IDLE;
                hw_f1_navigate(child_page(f1_page, idx));
            } else if (r.kind == ROW_ACTION) {
                page_action(f1_page, idx);
                hw_f1_flush_sync();
            } else if (r.kind == ROW_LABELS && !(r.flags & ROW_LIST) && r.label_count == 2) {
                choose(f1_page, idx, get(f1_page, idx) ? 0u : 1u);
                hw_f1_flush_sync();
            } else if (r.kind == ROW_LABELS) {
                f1_picking = (int)idx;
                f1_search[0] = 0;
                f1_folder_index = 0;
                f1_folder_len = 0;
            }
            return;
        }
        return;
    }
    if (hw_orig_ui_ops->activate) hw_orig_ui_ops->activate(id);
}

static void hw_ui_adjust(const char *id, int delta) {
    if (f1_menu_browsing && id && strncmp(id, "hw.row.", 7) == 0 && f1_picking < 0) {
        if (!active) return;
        unsigned idx = 0;
        if (sscanf(id, "hw.row.%u", &idx) != 1) return;
        Row r = {0};
        if (!row(f1_page, 0, idx, &r) || (r.flags & ROW_DISABLED)) return;
        int step = delta >= 0 ? 1 : -1;
        if (r.kind == ROW_NUMBERS && r.value_count > 1) {
            int cur = (int)get(f1_page, idx);
            int next = cur + step;
            if (r.flags & ROW_NO_WRAP) {
                if (next < 0) next = 0;
                if (next >= (int)r.value_count) next = (int)r.value_count - 1;
            } else {
                next = (next + (int)r.value_count) % (int)r.value_count;
            }
            choose(f1_page, idx, (U)next);
            hw_f1_flush_sync();
        } else if (r.kind == ROW_LABELS && r.label_count > 1) {
            int cur = (int)get(f1_page, idx);
            int next = (r.label_count == 2 && !(r.flags & ROW_LIST))
                           ? (delta > 0 ? 1 : 0)
                           : (cur + step + (int)r.label_count) % (int)r.label_count;
            choose(f1_page, idx, (U)next);
            hw_f1_flush_sync();
        }
        return;
    }
    if (hw_orig_ui_ops->adjust) hw_orig_ui_ops->adjust(id, delta);
}

static void hw_ui_set_choice(const char *id, int index) {
    if (f1_menu_browsing && id && strncmp(id, "hw.row.", 7) == 0 && f1_picking < 0) {
        if (!active) return;
        unsigned idx = 0;
        if (sscanf(id, "hw.row.%u", &idx) != 1) return;
        Row r = {0};
        if (!row(f1_page, 0, idx, &r) || (r.flags & ROW_DISABLED)) return;
        if (r.kind == ROW_LABELS && index >= 0 && (U)index < r.label_count) {
            choose(f1_page, idx, (U)index);
            hw_f1_flush_sync();
        }
        return;
    }
    if (hw_orig_ui_ops->set_choice) hw_orig_ui_ops->set_choice(id, index);
}

static const char *hw_ui_get_text(const char *id) {
    if (f1_menu_browsing && id && strcmp(id, "hw.search") == 0) return f1_search;
    return hw_orig_ui_ops->get_text ? hw_orig_ui_ops->get_text(id) : "";
}

static int hw_ui_set_text(const char *id, const char *text) {
    if (f1_menu_browsing && id && strcmp(id, "hw.search") == 0) {
        snprintf(f1_search, sizeof f1_search, "%s", text ? text : "");
        hw_f1_err[0] = 0;
        return 0;
    }
    return hw_orig_ui_ops->set_text ? hw_orig_ui_ops->set_text(id, text) : -1;
}

static const char *hw_ui_last_error(void) {
    if (f1_menu_browsing && hw_f1_err[0]) return hw_f1_err;
    return hw_orig_ui_ops->last_error ? hw_orig_ui_ops->last_error() : "";
}

static void hw_f1_late_init(void) {
    if (hw_f1_hooked) return;
    if (!hw_f1_resolve_coff()) {
        LOG("F1 COFF symbols unavailable, using floating panel");
        return;
    }
    const RmUiOps *cur = *hw_host_ops_slot;
    if (!cur || !cur->rows || !cur->activate) {
        LOG("F1 host ops invalid, using floating panel");
        return;
    }
    hw_orig_ui_ops = cur;
    hw_ui_ops = *cur;
    hw_ui_ops.rows = hw_ui_rows;
    hw_ui_ops.activate = hw_ui_activate;
    hw_ui_ops.adjust = hw_ui_adjust;
    hw_ui_ops.set_choice = hw_ui_set_choice;
    hw_ui_ops.get_text = hw_ui_get_text;
    hw_ui_ops.set_text = hw_ui_set_text;
    hw_ui_ops.last_error = hw_ui_last_error;
    hw_rm_ui_bind(&hw_ui_ops);
    hw_f1_hooked = true;
    LOG("F1 native submenu ready (chained=%p)", (const void *)cur);
}

static void hw_f1_shutdown(void) {
    f1_menu_browsing = false;
    hw_f1_browsing_armed = false;
    if (hw_f1_hooked && hw_host_ops_slot && *hw_host_ops_slot == &hw_ui_ops && hw_rm_ui_bind) {
        hw_rm_ui_bind(hw_orig_ui_ops);
    }
    hw_f1_hooked = false;
}
