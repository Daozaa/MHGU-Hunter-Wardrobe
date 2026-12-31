# 猎人衣橱原生联动接口 v1

## 与自由幻化联调 / Free Transmog integration

Relink 版 3.2.0+ 保留原有 `wardrobe.selection` v1 和稳定 ID。两个新接口均为可选，只在游戏线程当帧通过 `rm_native_query_interface` 查询和使用，不能跨帧保存表或回调地址。布局以 [wardrobe_api.h](../wardrobe_api.h) 为准。

* `hunter-wardrobe` 提供 `wardrobe.coverage` ABI 1。用 `HwCoverageService.query` 读取 36 字节的 `HwCoverageV1`。返回 1 时位 0 至 4 对应身、手、腰、脚、头，位 7 对应武器与鞘，猎虫独立。两个随从席位只用位 0 和 4。显隐 0 关闭、1 收刀隐藏、2 一直隐藏。返回 0 时只参考全局显隐，-1 是参数错误。请求位只反映本帧选择，平滑切换时前一模型可能仍在显示。
* `free-transmog` 提供 `transmog.editor` ABI 1。调用 `FtEditorService.state()`。位 0 表示管家编辑中，位 1、2、3、4 分别请求试穿防具、武器、随从一和随从二。衣橱在村内暂时让出对应组，以 `suspended` 回报。退出或无接口时还原，不写配置，不改变任务变身规则。

Both services are optional. Resolve each table on the game thread and consume it immediately. The 36-byte coverage snapshot describes requested slots, including weapon visibility and two Palico seats. It does not imply that model loading is complete. The editor service supplies the local fitting mask. Wardrobe releases matching groups temporarily and reports them in `suspended`. Closing the editor restores the saved selection without a configuration write.

适用猎人衣橱 3.0.0-beta.3 起，Windows x64 / MHGUXX-Relink。示例是只记录状态的独立 Runtime Mod。武器制作者可以用同一接口决定特效何时启动、何时停止。无需修改衣橱或扫描目录。

## 给外观指定稳定 ID

在外观包的 nativeNX 下新建 `wardrobe_id.txt`，与 arc 目录同级。使用 ASCII 小写字母、数字、点、短横线或下划线，长度 1 至 63。文件只写一行，例如 `daze.souen120.red`，不要加 BOM、空格或引号。建议包含作者前缀和变体名。文件缺失或不合法时对应 tag 为空，外观仍可选择。

重名目录、移动分类、用户改名不会影响作者写入的 ID。作者自行避免重复。ID 只是匹配标签，不具备认证功能，不可把它当成要执行的文件名。

## 编译示例

在源码包根目录执行 `zig cc -target x86_64-windows-gnu -O2 -shared -s sdk/observer.c -o observer.dll`。把生成的 DLL 和 sdk/mod.ini 放入 runtime_mods/wardrobe-observer，在 enabled.txt 单独加入 wardrobe-observer。示例支持 v13 和 v17，保留 host、runtime.inc 和 wardrobe_api.h 的相对路径。正式发布时请给自己的模组和 DLL 取独立名字。

## 调用和生命周期

1. 在游戏线程的 host.frame 中查询。提供 `rm_native_query_interface` 的宿主按模组 ID `hunter-wardrobe`、接口名 `wardrobe.selection`、ABI 1、最小长度 sizeof(HwSelectionService) 查询。旧宿主通过已加载的 hunter_wardrobe.dll 取 `hw_query_v1`。不要主动加载衣橱 DLL。
2. 向 `query(&snapshot, sizeof snapshot)` 传入调用者拥有的 HwSelectionV1。返回 1 表示有本机猎人，0 表示暂无猎人，负值表示参数无效。仅在返回 1 且 abi 与 size 符合时读取。接口指针只在当前回调内使用。
3. 先匹配 weapon_tag 和 weapon_kind。weapon_key 和 outfit_key 是本机选择键，0 为原版，不能作为跨玩家的包标识。weapon_model 为所选外观的模型号，未选择时为 UINT32_MAX。weapon_kind 为 GU 的 w00 至 w14 编号，跳过 5。mount_mode 的 0 和 1 分别为跟随外观、跟随装备，从 2 开始对应原生挂点 0。
4. 快照报告当前选择。游戏载入新模型期间可能先收到新选择。遇到 HW_SWITCHING、切回原版、接口缺失、无猎人或卸载时，停止并释放旧效果。不要跨场景保留游戏对象指针。选档可依据 HW_SAVE_CARD 只做静态预览。任务中用 HW_QUEST、HW_DRAWN 判断状态，收起隐藏设置由 HW_HIDE_SHEATHED 表示。
5. HW_WAIST_HIDDEN 表示腰部隐藏设置。HW_EXPRESSION 和 HW_VOICE 表示该套装识别出了表情或口型数据。HW_LEGACY_NRO 表示武器包含旧插件文件，不能据此推断它正在运行。
6. 3.0.0-beta.4 新增 HW_WEAPON_NRO_ACTIVE（512）和 HW_OUTFIT_NRO_ACTIVE（1024）。对应当前武器或人物包至少有一个旧插件在上次更新时已运行。多插件包可能部分运行。内置表情单独使用 HW_EXPRESSION。没有新版分支接口时两个运行标记均为零。快照结构、长度和 ABI 保持不变。

## 只读贴图

`hw_asset_visit_v2` 接受衣橱在当前进程内分配的外观索引、相对路径、同步回调和用户上下文。只接受 anime_toon/normals 下的 .atn 或 anime_toon/masks 下的 .atm，最多 32 MiB。仅在回调内读取映射。回调返回 1 表示接受，访问失败返回负值。不可保留映射指针、写入数据或自行释放。索引来自衣橱给材质名加的 _HWnnn（十进制）或 _HX…（大写三十六进制），不能传入 weapon_key 或 outfit_key。旧版 `hw_asset_read_v1` 仍可用。

[宿主分支接口说明](https://github.com/Daozaa/MHGUXX-Relink/blob/feature/runtime-mod-resources/docs/RUNTIME-MODS-NATIVE-RESOURCES.md)
