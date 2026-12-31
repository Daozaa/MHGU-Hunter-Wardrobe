# 猎人衣橱 v3.2-Relink · 本地联调版 / Local integration build

BY_Daze/岛子乐

基于上游 v3.1.0 的本地联调版，未由上游发布。搭配自由幻化 v2.1-Relink 时，在管家处试穿可临时查看被覆盖的外观，返回部位列表即恢复衣橱。试穿期间暂停衣橱手柄快捷键。原有选择、变身规则和两边的配置保持独立。接口说明见 [SDK](sdk/README.md)。

This local integration build is based on upstream v3.1.0. Extract its ZIP to the Relink data root and enable hunter-wardrobe. With Free Transmog v2.1-Relink, the housekeeper fitting temporarily releases the corresponding look and pauses Wardrobe shortcuts. Returning to the slot list restores Wardrobe. Settings remain separate. Windows x64 was tested locally. Android ARM64 was cross-compiled only.

适用于 GU 1.4.0 的 Relink 原生 Runtime Mod。Windows x64 版已通过村庄、任务和人物管家换装回归。双平台包另含 Android ARM64 预览库，已完成交叉编译，尚无 Android 实机验证。衣橱的菜单、换装、表情和保存均由原生模块处理。外观包附带的旧 NRO 需启动器支持按需加载。

### 3.0.0 主要功能

- 「隐藏武器」提供关闭、收起时隐藏、始终隐藏三档，作用于本机猎人和选档预览。
- 支持嵌入 Windows 的 Relink F1 模组子菜单。旧版、缺少对应宿主符号的版本及 Android 使用独立设置面板。
- 游戏内「Mod 选项」可以接入 Purple-lib r43，或与支持 ModOptionsHub.v1 的 Runtime Mods 共用入口。Purple-lib r40 沿用原来的独立「猎人衣橱」入口。

## 安装与启动

1. 关闭游戏，备份配置和外观。把本地联调 ZIP 解压到 Relink 数据根目录，确认路径为 `runtime_mods/hunter-wardrobe/mod.ini`。合并同名目录，保留已有的 `data` 和 `mods`。先停用旧版衣橱。
2. 把解压好的外观文件夹放入 **`runtime_mods/hunter-wardrobe/mods`**，然后启动游戏。Relink `0.26.0-preview` 或更新的兼容版本会自动加载。曾经手动停用时，在「模组 → 运行时模组」重新启用并重启。旧版 Relink 如需使用启用列表，在 `runtime_mods/enabled.txt` 加一行 `hunter-wardrobe`。
3. 在村庄或任务中，按 **＋ → 选项 → Mod 选项 → 猎人衣橱**。Windows 也可用 **F1 → 模组 → 猎人换装**。两个入口共用设置和外观库。

## Android 预览包

使用支持按平台选库的 ARM64 Relink 和 GU 1.4.0。把本地通用 ZIP 解压到 Relink 数据根目录，外观放到衣橱目录下的 `mods`。重启后可从「设置 → 模组」查找衣橱入口。Android 上的 `name.txt` 请保存为 UTF-8，名称显示使用启动器字体。与自由幻化配合需原生 ABI 17 和模块接口查询。

## 游戏内操作

- 在「玩家外观」或其他外观项上按确认键（默认 A）打开列表。上下移动光标会实时预览当前场景中的角色外观，左右可翻页。按 A 保存选中的外观，按 B 返回时取消未确认的预览。列表首项是原版外观。
- 共用「Mod 选项」的列表在底部提示栏显示外观分类。F1 面板和 Purple-lib r40 的独立菜单可用 `[+]` 进入分类。文字搜索请用 F1 面板。
- 普通数值和开关仍可按确认键开始编辑，左右调整，再确认生效。
- 原版游戏设置仍从「选项 → 选项」进入。「初始化所有选项」需再次确认，默认选中「否」。打开游戏内衣橱时暂停 LB 换装、腰部开关、勇气预览及 End 表情快捷键。
- 已有 Purple-lib r43 或 ModOptionsHub.v1 模组时，从共有的「Mod 选项」选择「猎人衣橱」。使用 Purple-lib r40 时，直接在「选项」下选择同级的「猎人衣橱」。遇到无法识别的菜单修改时，可从 F1 打开衣橱。在「设置 → 关于」可查看游戏内菜单状态。
- F1 面板可用鼠标滚轮浏览。再次按 F1 可在衣橱和启动器设置之间往返，按 Esc 或点 × 关闭衣橱，回到设置后再按 F1 继续游戏。

## 移动换装与管家外观

- beta.6 修复了猎人行走或冲刺时换装可能突然前移的问题。换装时会保留当前动作的位移进度。
- 在自宅打开 **猎人衣橱 → 管家外观**，选择当前的「人物管家」或「艾露猫管家」。确认后，资源加载完成就会切换。选「原版外观」可立即还原。在屋外也能提前设置。更换管家本人仍使用游戏里的管家对话。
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
- 在 F1 面板的玩家、队友、武器、猫、管家及变身规则中，点 [+] 进入分类，点「上一级」返回。搜索框可跨分类查询外观名和分类。长名字在按钮上省略，主页面下方显示当前人物完整名称及分类。
- 外观包内的 arc、anime_toon、plugins 等资源应保持作者提供的相对结构。不要单独挪动某个资源文件。更改外观文件或分类后重启生效。
- 首次使用旧库时建议先保持原目录，启动一次后再分类。衣橱会在 data 下记录库索引。优先按同盘文件夹标识匹配移动，其次按相对路径、唯一包名和资源位置匹配。跨盘复制或同名副本无法唯一匹配时，请重新选择。换机器时保留整个 data。
- 外观包、外观条目和 ARC 索引按实际数量分配。游戏内长列表可翻页，旧版换装与变身配置可直接读取。跳过目录联接和符号链接。可载入数量受内存、资源格式和存储环境影响。编号超过 999 的外观若带法线或材质遮罩，请搭配 Anime Toon 10.0.1 或更新版本。

## 人物和武器的旧 Forge 插件

**仅安装信任的外观包。** NRO 含可执行代码。分支版内置的 Forge 兼容功能没有提供安全沙箱。请保留包内原有结构，如下所示。

```text
mods/武器/太刀/我的外观/romfs/nativeNX/
  arc/weapon/w07/142.arc
  plugins/nsh_142.nro
  ...其他配套资源
```

- 衣橱「设置」中的「人物外观插件 (NRO)」和「武器外观插件 (NRO)」默认开启，分别记忆。关闭后仍可换模型。原生表情单独控制。插件文件增删或修改后需要重启游戏。
- **[NRO]** 表示发现插件。查看设置页底部或武器选择页的运行状态。启动时先读取并检查插件，匹配本机猎人实际显示的外观后才运行。切走或关闭开关后停止回调。选档、村庄和任务的动作触发条件不同，只有攻击才出现的特效不会变成选档常驻效果。
- 不同外观目录可以各带同名 NRO。若全局 Forge 已载入同名文件，衣橱跳过这一份，避免重复运行。请勿把同一插件再放进启动器全局 mods。衣橱不会自动运行外观包内的 DLL 或脚本。
- 仅支持分支可识别的 Forge 入口、挂钩和文件读取方式。插件文件最大 8 MiB，所需内存还包括数据区。关闭开关会停止运行，代码占用的插件区在退出游戏后释放。需要其他插件、初始化构造器、TLS、NVN 绘制入口或直接写游戏状态的插件不能保证兼容。衣橱无法撤销第三方代码自行写入的状态。
- 缺少分支接口时仍可使用基础资源和内置表情。出现「仅资源」时在 log.txt 搜索 `NRO skipped`、`NRO failed` 或 `[forge:scope]`。状态 -2 表示全局同名，-3 表示大小、数量或空间超限，-4 表示格式或导入不支持，-5 表示 Forge 版本不符，-6 表示挂钩不兼容。插件不能运行时模型仍可选择。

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
