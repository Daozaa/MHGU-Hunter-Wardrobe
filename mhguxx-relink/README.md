# 猎人衣橱 3.4 · MHGUXX-Relink

BY_Daze/岛子乐

3.3.2 在支持设置分类的 Relink 中将 F1 换装操作收进「人物快捷换装」，「查看当前外观」直接显示。旧宿主继续平铺这些操作。完整外观库仍从游戏内进入。

3.3.1 恢复游戏内衣橱和实时换装预览。F1 提供查看当前外观、切换上一套或下一套、还原原版等原生操作。

3.2.0 增加自由幻化联动。管家试穿时临时让出相应部位，返回部位列表后恢复，并在编辑期间暂停衣橱快捷键。接口见 [SDK](sdk/README.md)。

3.2.1 修复从 Mod 选项返回后原版设置打开成 Mod 菜单的问题，并在游戏内外观列表分别显示「当前」和「预览」。保留装备切换期间暂停旧版 NRO 特效的防闪退修复。

适用于 GU 1.4.0 的 Relink 原生 Runtime Mod。Windows x64 版已通过村庄、任务和人物管家换装回归。双平台包另含 Android ARM64 预览库，已完成交叉编译，尚无 Android 实机验证。衣橱的菜单、换装、表情和保存均由原生模块处理。本分支不执行外观包附带的 NRO。

### 3.0.0 主要功能

- 「隐藏武器」提供关闭、收起时隐藏、始终隐藏三档，作用于本机猎人和选档预览。
- 游戏内「Mod 选项」可以接入 Purple-lib r43，或与支持 ModOptionsHub.v1 的 Runtime Mods 共用入口。Purple-lib r40 沿用原来的独立「猎人衣橱」入口。

## 安装与启动

1. 关闭游戏，把安装 ZIP 的内容直接解压到 Relink 的 `runtime_mods`，确认路径为 `runtime_mods/hunter-wardrobe/mod.ini`。合并同名目录并覆盖包内文件，保留已有的 `data` 和 `mods`。若装有旧 Forge 版衣橱，请先停用。
2. 把解压好的外观文件夹放入 **`runtime_mods/hunter-wardrobe/mods`**，然后启动游戏。衣橱在启动时扫描外观，游玩中添加外观后需要重启。支持包内的 `nativeNX/arc` 和 `romfs/nativeNX/arc` 两种布局。Relink `0.26.0-preview` 或更新的兼容版本会自动加载。曾经手动停用时，在「模组 → 运行时模组」重新启用并重启。旧版 Relink 如需使用启用列表，在 `runtime_mods/enabled.txt` 加一行 `hunter-wardrobe`。
3. 在村庄或任务中，按 **＋ → 选项 → Mod 选项 → 猎人衣橱**。Windows 可在 **F1 → 模组 → 运行时模组 → Hunter Wardrobe → 设置** 查看当前外观或快捷换装。

## Android 预览包

使用支持按平台选库的 ARM64 Relink 和 GU 1.4.0。把安装 ZIP 的内容解压到 Relink 的 `runtime_mods`，外观放到衣橱目录下的 `mods`。重启后在 Relink 的「设置 → 模组」确认衣橱已启用，再从游戏内「＋ → 选项 → Mod 选项 → 猎人衣橱」打开外观库。Android 上的 `name.txt` 请保存为 UTF-8，名称显示使用启动器字体。与自由幻化配合需原生 ABI 17 和模块接口查询。

## 游戏内操作

- 在「玩家外观」或其他外观项上按确认键（默认 A）打开列表。上下移动光标会实时预览当前场景中的角色外观，左右可翻页。按 A 保存选中的外观，按 B 返回时取消未确认的预览。列表首项是原版外观。
- 共用「Mod 选项」的列表在底部提示栏显示外观分类。Purple-lib r40 的独立游戏内菜单可用 `[+]` 进入分类。
- 普通数值和开关仍可按确认键开始编辑，左右调整，再确认生效。
- 原版游戏设置仍从「选项 → 选项」进入。「初始化所有选项」需再次确认，默认选中「否」。打开游戏内衣橱时暂停 LB 换装、腰部开关、勇气预览及 End 表情快捷键。
- 已有 Purple-lib r43 或 ModOptionsHub.v1 模组时，从共有的「Mod 选项」选择「猎人衣橱」。使用 Purple-lib r40 时，直接在「选项」下选择同级的「猎人衣橱」。遇到无法识别的菜单修改时，F1 的人物快捷换装仍可使用。在 F1 的「查看当前外观」可查看游戏内菜单是否已注册。

## 移动换装与管家外观

- beta.6 修复了猎人行走或冲刺时换装可能突然前移的问题。换装时会保留当前动作的位移进度。
- 在自宅打开 **猎人衣橱 → 管家外观**，选择当前的「人物管家」或「艾露猫管家」。确认后，资源加载完成就会切换。选「原版外观」可立即还原。在屋外也能提前设置。更换管家本人仍使用游戏里的管家对话。
- 默认的「管家」是艾露猫，请在「艾露猫管家」中选随从猫外观。默认管家只支持实时换装，兼容模式下保留原版。若要使用猎人外观，先与管家对话，选择「更改管家」并换成商团看板娘等人物管家。
- 两类管家分别使用猎人和随从猫外观。菜单显示当前管家实际绑定的 CTC 物理链组数和 CCL 碰撞体数量。只有 CTC 时仍可摆动，没有 CCL 时不增加碰撞体。两项都是 0 时只使用原生角色动作。
- 管家只有一个模型槽，优先使用最大的独立模型。兼容的拆分外观可通过「管家腰部」切换腰件，与猎人的腰部开关独立。合并要求骨架、材质和贴图等兼容。只追加与主件骨骼不重叠的腰部物理链，碰撞体沿用主件。多件套、依赖原版资源的补丁或骨架不匹配的模型可能显示不全。
- 若显示「兼容模式」，当前环境未通过管家实时接口检查，沿用旧版资源替换。此时需要切换村庄或读档，管家不启用额外物理。

## 外观分类和名称

以下路径都从衣橱自带的 mods 开始。分类目录可自建多层，人物、武器和猫可以混放。支持在外观包下直接放 nativeNX、保留 romfs/nativeNX 或直接放 arc。未解压的 ZIP、RAR、7z 不能直接读取。

```text
mods/
  人物/常用/知更鸟_圣洁泳装/
    name.txt
    romfs/nativeNX/arc/player/com/f/663/...
  武器/大剑/我的大剑/nativeNX/arc/weapon/w00/005.arc
  随从/小柴郡猫/romfs/nativeNX/arc/otomo/mod/001/...
```

- 取紧邻 romfs 或 nativeNX 的外观文件夹名。名称里的下划线、空格和版本号会保留。一个包里有男女两个来源时可分别选择，后缀表示来源，猎人性别不限。
- 可在外观包根目录创建 name.txt，第一行填写想显示的名字。支持 UTF-8 和常见简体中文编码。分类名不会替代外观名。
- 游戏内列表的帮助栏会显示外观全名及所属分类。长名称在列表行上可能省略。
- 外观包内的 arc、anime_toon、plugins 等资源应保持作者提供的相对结构。不要单独挪动某个资源文件。更改外观文件或分类后重启生效。
- 首次使用旧库时建议先保持原目录，启动一次后再分类。衣橱会在 data 下记录库索引。优先按同盘文件夹标识匹配移动，其次按相对路径、唯一包名和资源位置匹配。跨盘复制或同名副本无法唯一匹配时，请重新选择。换机器时保留整个 data。
- 外观包、外观条目和 ARC 索引按实际数量分配。游戏内长列表可翻页，旧版换装与变身配置可直接读取。跳过目录联接和符号链接。可载入数量受内存、资源格式和存储环境影响。编号超过 999 的外观若带法线或材质遮罩，请搭配 Anime Toon 10.0.1 或更新版本。

## 外观资源 / Appearance resources

本分支只加载资源。外观切换不再启动外观包内附带的 NRO，依赖这些插件的特效不会生效。保留旧配置位，回退时可继续使用旧设置。内置表情仍可只读导入表格。公开选择接口的结构和标志位编号保持不变，旧插件活动位始终为零。

This branch loads appearance resources without executing companion NROs. Effects that require those plugins are unavailable. The native expression importer still reads static tables. Existing preferences remain available on rollback. The selection ABI is unchanged and the legacy activity bits stay clear.

Windows x64 在 Linux Wine 中以 60 fps 与自由幻化及其余 13 个模块双向混装，覆盖资源索引、菜单注册、联动、任务加载和退出。Android ARM64 仅交叉编译。未覆盖全部换装分支。

Windows x64 was tested under Wine at 60 fps with Free Transmog and 13 other modules in both load orders. Coverage includes indexing, menu registration, integration, quest loading and exit. Android ARM64 was cross-compiled only. Some outfit transitions remain untested.

## 人物表情

- 旧版人物包保留同一套 `nativeNX/arc` 和 `nativeNX/plugins/hunter_expression.nro`，无需重做库拉蒂或莱万汀。衣橱读取旧制作工具输出的形态键数据，在 Relink 内控制表情，避免重复运行 hunter_expression.nro。
- 人物列表的 **[表情+口型]** 表示识别到主表情和张嘴数据，**[表情]** 表示仅有主表情。**[表情未识别]** 表示文件存在但未能读取。没有数据的包沿用模型原表情。包名写着“支持表情”并不能代替数据文件。
- 在衣橱「设置」查看当前外观的状态。带自动眨眼的外观约每 5～8 秒眨一次。选档、村庄和任务中可按 **End** 进入手动模式，循环半强度、全强度、普通。重新勾选「自动眨眼」恢复自动模式。只有手动表情的包不会自动播放。无表情外观按 End 不改变设置。
- 「攻击发声时动嘴」只在单人任务内的武器动作触发猎人语音时生效。没有发声的攻击、选档、村庄和联机均不触发。开关和手动强度由支持表情的外观共用，随衣橱设置保存。
- 表情须与生成时的模型顶点顺序一致。若一直显示等待匹配，检查头部模型是否显示、表情文件和 helm.arc 是否来自同一版人物包。其他表情格式需作者确认是否兼容。

beta.2 修复部分自动眨眼帧缺失及无口型旧包漏读，按实际绘制的分件分配表情缓存，保留 16 MiB 上限和八帧保护。

## 操作与保存

- 按住 LB，十字键左右切换人物，下切换本套 wst 腰部，上预览勇气变身。三个快捷键可分别关闭。选档界面支持切换，不播放变身特效。
- 武器按种类分别保存。设置中可切换收起隐藏武器，也可选择跟随外观、跟随装备或原生挂点。
- 支持本机显示的三名队友、两只随从和自宅管家。
- 变身配置可编辑每套外观、引用另一套规则，按体力阈值、勇气、任务开始、第一次和第二次战败设置外观或腰部。默认阈值 40%。气流爆气、布料碎裂可按规则选择，初始关闭。
- 设置写入衣橱 `data` 下的 `hunter_wardrobe_a.bin` 和 `hunter_wardrobe_b.bin`。首次从旧 Forge 版迁移时，可将原 `save_0` 中这两份文件复制到衣橱的 `data`。已有 Relink 版设置直接随目录保留。
- 「初始化所有选项」需要二次确认，清空衣橱设置和变身规则，保留外观包与游戏存档。

## 开发

源码包附 `sdk/README.md`、`sdk/observer.c`、`wardrobe_api.h`。外观作者可以在 nativeNX 下加入 wardrobe_id.txt 标记稳定 ID。独立模组通过 hw_query_v1 得到当前猎人、武器、拔刀、切换、腰部和表情状态。新版贴图接口 hw_asset_visit_v2 只在回调期间提供映射。支持可选的分支导出 rm_native_query_interface。

用 Python 3.12 和 Zig 0.15.2 运行 `python build.py --zig zig --out out` 构建 Windows 版。加上 `--ndk <Android NDK r28 或更新版本的目录>` 可同时构建 Android ARM64。运行 `python package.py --build out --dist dist` 打包。请用独立输出目录，构建脚本会写入测试用的单模组 enabled.txt。

本工程使用 Relink Native API，另需启动器导出的游戏调度、函数注册和可选输入接口，依赖 GU 1.4.0 的资源结构。未知 ABI 或游戏版本拒绝加载。只读接口 hw_asset_read_v1 提供当前目录索引对应的法线与材质遮罩，按调用方提供的缓冲区传输。可在 log.txt 查看 catalog looks、smooth swap ready、scene effects ready 和各外观来源。

项目代码遵循 GPL-3.0。host 目录包含 MHRelink/MHGUXX-Relink 的接口头和处理器结构节选，附木兰宽松许可证第 2 版。菜单行定义源自 Purple-lib，保留 MIT 声明。game_menu_legacy.inc 与 game_window.inc 参考和改写了 [Purple-lib r40](https://github.com/PurplefinNeptuna/mhgu-purple-lib) 的窗口布局、导航和禁用行逻辑，原作者 Copyright (c) 2026 PurplefinNeptuna，原许可 GPL-3.0-or-later。三档武器隐藏、F1 子菜单与 ModOptionsHub.v1 由 [tsubami8 在 PR #1](https://github.com/Daozaa/MHGU-Hunter-Wardrobe/pull/1) 贡献。
