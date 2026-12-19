# MHGU 猎人衣橱 1.3.0

在游戏里切换猎人和武器外观，无需穿上原 MOD 指定的防具。衣橱只在本机替换外观，保留实际装备。第三方插件的行为由插件作者决定。

[下载单文件夹安装包](https://github.com/Daozaa/MHGU-Hunter-Wardrobe/releases) · [源码](https://github.com/Daozaa/MHGU-Hunter-Wardrobe)

## 安装

1. 退出游戏。下载发布页中的 `MHGU_Hunter_Wardrobe_v1.3.0.zip`，把里面的 `MHGU_Wardrobe_Forge` 放进启动器的 `mods`。随包附有 Purple-lib r40，无需另装。已单独安装 Purple-lib 或旧版衣橱的玩家，请先停用旧副本。从 1.1.0 或 1.2.0 升级时先备份，替换 `manifest.json`、`README.md` 和 `romfs/nativeNX/plugins/wardrobe.nro` 即可，保留原有外观和选择。
2. 打开 `MHGU_Wardrobe_Forge/romfs/nativeNX/skin/mods/`，把每个外观解压成单独的子文件夹，保留里面的 `romfs`。请停用启动器顶层的同一份外观。安装包不含外观。
3. 启动游戏，进入村庄。在「选项 → Mod 选项 → 猎人衣橱」选择外观。首次默认原版。新增、删除或重命名文件夹后重启游戏刷新列表。已识别的外观可在村庄和任务中实时切换。

```text
mods/MHGU_Wardrobe_Forge/romfs/nativeNX/
├── plugins/
│   ├── wardrobe.nro
│   └── purple_lib.nro
├── wardrobe/
└── skin/mods/
    ├── 外观甲/romfs/nativeNX/arc/player/com/f/001/helm.arc
    ├── 外观乙/romfs/nativeNX/arc/player/com/f/001/helm.arc
    └── 太刀甲/romfs/nativeNX/
        ├── arc/weapon/w07/026.arc
        ├── arc/forge/…
        ├── plugins/…nro
        └── sound/…
```

图中只展示部分文件。请保留整套 ARC、表情、法线和遮罩文件。可以在外观文件夹内、与 `romfs` 同级放入 UTF-8 的 `name.txt` 指定简称，建议使用简短名称。

## 操作

- **玩家外观**　按 A 打开列表，选择「原版外观」可恢复。按住 L（Xbox 手柄 LB）轻按十字键 ← / → 循环切换，可在菜单关闭快捷键。
- **联机队友外观**　1 号与玩家外观共用设置。2 至 4 号按房间席位排除自己后排序，保留空位。换房间后相同位置可能是另一位玩家。不会把文件或选择发送给队友。
- **武器外观**　按 14 个武器种类分别设置，仅应用于自己，使用同类武器时生效。建议使用包含刀鞘或盾牌等配套部件的完整 ARC。
- **表情**　兼容部分工作流生成的 `hunter_expression.nro`，只读取符合格式的顶点变化数据。支持自动眨眼，单人任务攻击发声时可联动口型。可在 Forge 的「人物表情」切换开关，Windows 可用 End 手动切换强度。
- **材质**　可选装 [Anime Toon](https://github.com/Daozaa/MHGU-Anime-Toon/releases/latest) 和 [人物渲染修复 1.12](https://github.com/Daozaa/MHGU-Character-Render-Fix/releases/tag/v1.12)。两套外观即使都替换 001，也会从各自目录读取 ATN 法线与 ATM 遮罩。

## 人物插件和武器特效

存档选择画面会使用衣橱中保存的玩家人物外观。外观按本机配置共用，空存档不生成预览。选角时只显示人物资源。操虫棍外观只替换棍身，猎虫保留游戏实际装备。

本机人物会自动加载同一套外观中 `romfs/nativeNX/plugins/` 下兼容的 Forge NRO。请先确认来源可信。人物插件随人物切换，武器插件随武器切换，可以同时生效。仅给队友指定的外观不会触发该套插件。自带表情模块继续由衣橱读取形变数据，避免执行两次。人物包和武器包共享同一 nativeNX 文件夹时，共用一组插件，建议按作者的原始目录分别放置。

额外贴图、声音、动作和配置等按 nativeNX 中的相对路径查找。两个包都有同名文件时，游戏读取优先选用武器包，插件通过支持的文件接口直接读取时优先查找自己的包。标准防具、武器模型和 Anime Toon 材质文件走各自的专用加载流程。新增文件或更换插件版本后要重启，已识别的外观可以在游戏中切换。

快捷轮盘等常驻功能模组仍装到启动器顶层。PC 版轮盘 0.50 与衣橱共用 L 时，长按会弹出轮盘，十字键左右仍会切换外观。如不希望同时触发，可改轮盘按键或关闭衣橱的切换快捷键。


把作者提供的整套武器文件夹放进衣橱，保留同一 `romfs/nativeNX` 下的 `arc`、`plugins`、`sound` 等目录。若压缩包最外层直接是 `romfs`，先给它建一个独立文件夹。人物和武器分开打包时分别放入、分别选择。无需把同一武器的 NRO 再装到启动器顶层。独立前置仍按作者说明安装。

- 名称后的 `[NRO]` 表示发现附带插件。主菜单「武器插件」只控制武器插件，默认开启。**只使用可信来源**。NRO 是可执行代码，可以修改游戏行为。切走后会暂停旧外观的回调，完全清除其状态请重启游戏。
- 每个武器种类独立记住选择。当前本机人物和武器对应的文件夹接收更新、界面和受支持的钩子。切换时通知旧插件收刀、撤下武器，再停用其回调。一个文件夹中的多个 NRO 视为同一组。不同方案请分开放。
- 武器 ARC 与原版同路径的条目合并，优先使用外观自带资源。配套文件按当前外观路径读取。已缓存的音效、粒子和第三方直接写入的全局状态可能持续至换区、重新进任务或重启。衣橱无法保证任意插件都能隔离，也不会替插件同步联机效果。
- 支持一部分 ARM32 Forge NRO 的初始化、逐帧更新、界面、文件、输入与普通函数钩子。每次启动共用 2 MiB 模块空间、64 个模块和 32 个钩子，最多索引 4096 个配套文件，最多为 256 个配套 ARC 建立合并表。停用后保留模块供下次切回。需要启动期注册、特殊重定位、其他插件导出、未支持的接口或特定装备数据的插件可能无法生效。未实现启动器的整套依赖与加载顺序管理。源码包、主机 DLL 和构建脚本不会执行。
- 日志中的 `activated pack` 表示插件已加载，`skipped unsupported module` 表示跳过插件。模型能显示不代表所有动态效果都已触发。

## 兼容范围

目标为 MHGU 1.4.0 游戏数据、内置 Forge 的 Windows Recomp 0.22.3。村庄和任务 101 测试了人物切换以及太刀、双剑、大锤、斩斧、操虫棍和大剑样本。独立版的真实多人房间、其他武器种类和 Android 尚未实机验证。安卓需要启动器提供兼容的 Forge、游戏文件接口和可写的 MOD 配置目录。

识别标准玩家 f/m 三位套号、武器 w00 至 w14（跳过 w05）的原生 ARC。支持每个 ARC 至多两个模型、512 个条目，以及小于 64 KiB 的压缩和解压后 MRL。缺少的部位沿用游戏装备。非标准目录、过长路径、特殊材质或需要执行其他插件的外观可能无法完整显示。最多识别 200 条外观和 999 个 ARC，受内存与路径长度限制。优先使用简短文件夹名。

设置保存在 `romfs/nativeNX/wardrobe/choices.bin`，按路径匹配。列表为空时先检查是否多解压了一层或缺少 `romfs/nativeNX`。出现问题可查看 Recomp 日志中的 `[Wardrobe]`。退出游戏后重新放入发行包中的 choices.bin 可重置选择。

## 实现与构建

衣橱自行扫描文件夹、解析 ARC 和 MRL、建立资源名与外观目录的对应表。加载时按需读取原始数据，在内存中区分同名资源，调用游戏自身的装备刷新流程。游戏接口研究参考 [MHGU SDK](https://github.com/super-wzk/mhgu-mods)。菜单通过 Purple-lib 的公开 API 注册。

使用 Python 3.10+ 和 Zig 0.15.2。只编译衣橱核心时运行第一条命令。制作完整 ZIP 时下载 [purple-lib-r40.zip](https://github.com/PurplefinNeptuna/mhgu-purple-lib/releases/tag/r40) 并运行第二条命令。打包脚本核对上游 ZIP 的 SHA-256，仅读取官方的原版菜单库。

```sh
python build.py --zig zig wardrobe.c build/wardrobe.nro
python package.py --zig zig --purple purple-lib-r40.zip --out build
```

## 许可

猎人衣橱代码采用 GPL-3.0-only，见 [LICENSE](LICENSE)。随包的 [Purple-lib r40 对应源码](https://github.com/PurplefinNeptuna/mhgu-purple-lib/tree/ec1d96f66f87f31491438c8c8e2712c9c623e3e5) 由 PurplefinNeptuna 发布，采用 GPL-3.0-or-later，详见 [PURPLE-NOTICES.txt](PURPLE-NOTICES.txt)。其菜单 API 声明采用 [MIT](API-LICENSE.txt)。
