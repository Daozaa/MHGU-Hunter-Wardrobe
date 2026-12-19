# MHGU 猎人衣橱 1.1.0

在游戏里切换猎人和武器外观，无需穿上原 MOD 指定的防具。外观只在本机显示，装备数据和存档保持原样。

[下载单文件夹安装包](https://github.com/Daozaa/MHGU-Hunter-Wardrobe/releases/tag/v1.1.0) · [源码](https://github.com/Daozaa/MHGU-Hunter-Wardrobe/tree/v1.1.0)

## 安装

1. 退出游戏。下载发布页中的 `MHGU_Hunter_Wardrobe_v1.1.0.zip`，把里面的 `MHGU_Wardrobe_Forge` 放进启动器的 `mods`。随包附有 Purple-lib r40，无需另装。请停用单独的 Purple-lib、Skin Loader 和旧版衣橱，避免重复加载。升级测试版时请先备份旧目录，移走整个旧目录，再恢复自己的外观文件夹。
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
    └── 太刀甲/romfs/nativeNX/arc/weapon/w07/026.arc
```

图中只展示部分文件。请保留整套 ARC、表情、法线和遮罩文件。可以在外观文件夹内、与 `romfs` 同级放入 UTF-8 的 `name.txt` 指定简称，建议使用简短名称。

## 操作

- **玩家外观**　按 A 打开列表，选择「原版外观」可恢复。按住 L（Xbox 手柄 LB）轻按十字键 ← / → 循环切换，可在菜单关闭快捷键。
- **联机队友外观**　1 号与玩家外观共用设置。2 至 4 号按房间席位排除自己后排序，保留空位。换房间后相同位置可能是另一位玩家。不会把文件或选择发送给队友。
- **武器外观**　按 14 个武器种类分别设置，仅应用于自己，使用同类武器时生效。建议使用包含刀鞘或盾牌等配套部件的完整 ARC。
- **表情**　兼容部分工作流生成的 `hunter_expression.nro`，只读取符合格式的顶点变化数据。支持自动眨眼，单人任务攻击发声时可联动口型。可在 Forge 的「人物表情」切换开关，Windows 可用 End 手动切换强度。
- **材质**　可选装 [Anime Toon 8.11](https://github.com/Daozaa/MHGU-Anime-Toon/releases/tag/v8.11) 和 [人物渲染修复 1.12](https://github.com/Daozaa/MHGU-Character-Render-Fix/releases/tag/v1.12)。两套外观即使都替换 001，也会从各自目录读取 ATN 法线与 ATM 遮罩。

## 兼容范围

目标为 MHGU 1.4.0 游戏数据、内置 Forge 的 Windows Recomp 0.22.3。村庄和任务 101 验证了人物切换、大剑和太刀样本。独立版的真实多人房间、其他武器种类和 Android 尚未实机验证。安卓需要启动器提供兼容的 Forge、游戏文件接口和可写的 MOD 配置目录。

识别标准玩家 f/m 三位套号、武器 w00 至 w14（跳过 w05）的原生 ARC。支持每个 ARC 至多两个模型、512 个条目，以及小于 64 KiB 的压缩和解压后 MRL。缺少的部位沿用游戏装备。非标准目录、过长路径、特殊材质或需要执行其他插件的外观可能无法完整显示。最多识别 200 条外观和 999 个 ARC，受内存与路径长度限制。优先使用简短文件夹名。

设置保存在 `romfs/nativeNX/wardrobe/choices.bin`，按路径匹配。列表为空时先检查是否多解压了一层或缺少 `romfs/nativeNX`。出现问题可查看 Recomp 日志中的 `[Wardrobe]`。退出游戏后重新放入发行包中的 choices.bin 可重置选择。

## 实现与构建

衣橱自行扫描文件夹、解析 ARC 和 MRL、建立资源名与外观目录的对应表。加载时按需读取原始数据，在内存中区分同名资源，调用游戏自身的装备刷新流程。没有修改或打包 Skin Loader。游戏接口研究参考 [MHGU SDK](https://github.com/super-wzk/mhgu-mods)。菜单通过 Purple-lib 的公开 API 注册。

使用 Python 3.10+ 和 Zig 0.15.2。只编译衣橱核心时运行第一条命令。制作完整 ZIP 时下载 [purple-lib-r40.zip](https://github.com/PurplefinNeptuna/mhgu-purple-lib/releases/tag/r40) 并运行第二条命令。打包脚本核对上游 ZIP 的 SHA-256，仅读取官方的原版菜单库。

```sh
python build.py --zig zig wardrobe.c build/wardrobe.nro
python package.py --zig zig --purple purple-lib-r40.zip --out build
```

## 许可

猎人衣橱代码采用 GPL-3.0-only，见 [LICENSE](LICENSE)。随包的 [Purple-lib r40 对应源码](https://github.com/PurplefinNeptuna/mhgu-purple-lib/tree/ec1d96f66f87f31491438c8c8e2712c9c623e3e5) 由 PurplefinNeptuna 发布，采用 GPL-3.0-or-later，详见 [PURPLE-NOTICES.txt](PURPLE-NOTICES.txt)。其菜单 API 声明采用 [MIT](API-LICENSE.txt)。
