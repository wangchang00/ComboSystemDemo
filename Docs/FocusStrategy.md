# 近战选敌与攻击辅助备忘

当前调研重点见 [锁定相机控制与构图](FocusCamera.md) 和 [相机对照页](FocusCameraLab.html)。以下仅保留选敌方向的备选设计。

> 评审基线为 `246330c`、UE 5.9 和本机编辑器中已加载的输入配置。仅调研和离线试算，尚未更改运行时行为。

**先试轻击第一段。** 保留中键 / R3 的持续锁定。自由攻击在起手时选一次近身目标，只在原有转向窗口内修正偏航。这样能单独判断出刀是否更符合玩家意图，同时保留闪避、镜头和命中判定的原有表现。

[打开平面试算](FocusLab.html) · 依次点“近敌与远敌”和“第三人称视角”，再试“向左出刀”。黄圈是现有首锁，青圈是提议的自由攻击目标。两者对应不同操作，互不写入状态。

## 参考行为与证据边界

| 参考 | 可核对的操作表现 | 对本项目的意义 |
| --- | --- | --- |
| 《鬼武者 2》原版 | [GAME Watch 实机评测](https://game.watch.impress.co.jp/docs/20020320/oni2.htm)记录了不摆架势时按攻击会向附近敌人出刀。摆架势后可以面向对手左右避让。 | 自由出刀和持续对敌分别处理。群战不必先切换相机目标才能出刀。 |
| 《鬼武者 2》复刻版 | [GAME Watch 复刻版评测](https://game.watch.impress.co.jp/docs/preview/2009164.html)描述了架势锁住近敌，配合方向输入派生攻击。 | 近身攻击重视距离与方向。保留方向派生的输入判定。 |
| 《鬼武者 Way of the Sword》 | [实机操作评测](https://cogconnected.com/review/onimusha-way-of-the-sword-review/)与[试玩记录](https://www.gamespark.jp/article/2025/09/27/157731.html)说明按右摇杆锁定，锁定后拨杆换敌。[游戏提示汇编](https://www.onimusha.tools/tips)说明锁定目标居中及左右切换。 | 项目已具备对应手柄操作。保留相机跟随与显式切换，优先验证实际构图。 |

这些资料能说明玩家看到的行为。尚未核实原作对等距目标、背后敌人、死亡补锁、遮挡计时和连段换敌的具体处理，也未取得其内部打分公式。下文参数分别来自项目或本次试验设计。若要进一步对标，分别录制同距离异角度、同角度异距离、起手后交叉走位、墙角和死亡五组样本，逐帧标记输入、首次转向、目标改变与接触时刻。

## 当前实现

| 环节 | 实际行为 | 对应入口 |
| --- | --- | --- |
| 输入 | 编辑器中 `GM_Sandbox` 使用 `/Game/Characters/PlayerCharacter/CBP_SandboxCharacterPlayer`。默认映射的中键与 R3 触发 `IA_Focus`（Pressed），只处理 Triggered。 | [WcPlayerCharacter.cpp](../Source/GameAnimationSample/Character/WcPlayerCharacter.cpp) |
| 首锁 | 以玩家为中心搜索 Pawn，半径 1500 cm。按生命、怪物表、允许规则、视锥和角色挂点间的 Visibility 射线过滤。默认半角 60°。直接指定可跳过视锥，仍受可见性和 2000 cm 上限约束。 | [FocusComponent.cpp](../Source/GameAnimationSample/Camera/FocusComponent.cpp) 的 `FindTarget`、`GetInvalidReason`、`HasSight` |
| 保持 | 每 0.1 s 校验，连续遮挡从首次检测起容忍 1.5 s。保持不复查视锥。仅死亡或销毁默认尝试按首锁规则补锁。手动解锁、越界、持续遮挡等不补锁。 | [FocusTypes.h](../Source/GameAnimationSample/Camera/FocusTypes.h) |
| 切换 | 视空间取 `p=(Y/X,Z/X)`，只考虑当前点指定一侧，最小化 `距离(p,当前点)+0.1×角色距离/搜索半径`。成功冷却 0.25 s。鼠标 0.15 s 内横向累计 30，右杆处理后阈值 35，回中阈值 12.25。 | [FocusComponent.h](../Source/GameAnimationSample/Camera/FocusComponent.h)、`HandleSwitchInput` |
| 相机与步态 | 锁定时拦截水平、俯仰输入，按双方角色原点偏移跟随，速度 10 / 6，基础俯角 10°，水平间距 ≤50 cm 保持视角。标记另用骨骼或回退点。移动仍按控制器水平朝向，`GetWantsToStrafe` 读取有效目标。 | [FocusCameraModify.cpp](../Source/GameAnimationSample/Camera/FocusCameraModify.cpp)、[WcCameraManager.cpp](../Source/GameAnimationSample/Camera/WcCameraManager.cpp) |
| 攻击 | `UMotionWrapModify_ToMoveInput` 按上次移动输入修正根运动偏航，无输入沿用动画。方向派生将输入转入角色局部空间。伤害使用独立形状扫掠。 | [转向修正](../Source/GameAnimationSample/ComboSystem/Notify/MotionWrapModify.cpp)、[方向条件](../Source/GameAnimationSample/ComboSystem/Condition/ComboCondition_InputDirection.cpp)、[命中检测](../Source/GameAnimationSample/HitSystem/DamageShapeComponent.cpp) |

**现有首锁并不总偏向远处。** 默认分数为 `0.7 × cos(镜头到目标挂点的夹角) + 0.3 × (1 − 角色间距离 / 1500)`。例中玩家和相机均朝前，忽略高差与骨骼偏移，三名敌人都可见。

| 敌人 | 相对玩家的位置 | 镜头在玩家原点 | 镜头后移 300 cm |
| --- | --- | ---: | ---: |
| A | 正前 600 cm | **0.880** | 0.880 |
| B | 右偏 55°，200 cm | 0.662 | **0.911** |
| C | 左偏 45°，350 cm | 0.725 | 0.868 |

镜头后移使 B 的镜头偏角降到约 21.6°。先记录实际机位再调角度权重。还有一个边界条件值得单测，角色背后的敌人可能位于玩家与镜头之间，仍然通过镜头视锥。现有射线起点在角色身上，也无法代表镜头是否看得到敌人。

## 动画接入点

从 `/Game/Combo/Abilities` 的 5 个轻击、4 个重击和 1 个闪避技能默认对象追到对应蒙太奇，通过编辑器读取通知时间与修正器。各技能 PlayRate 均为 1，未指定起始 Section。下表按蒙太奇时间四舍五入到毫秒。转向均从约 0 ms 开始，死区 0.15，限速 720°/s。

| 动作 | 转向结束 ms | ShapeTrace 开始 ms | 说明 |
| --- | ---: | ---: | --- |
| 轻击 1 | 190 | 195 | 间隙约 5 ms，小于 60 fps 一帧 |
| 轻击 2 | 122 | 133 | 后续验证快速连段 |
| 轻击 3 | 190 | 250 | |
| 轻击 4 | 190 | 245 | |
| 轻击 5 | 161 | 213 | |
| 重击 1 | 86 | 241 | 通用 MotionWarping 通知，内部仍是相同修正器 |
| 重击 2 | 137 | 282 | |
| 重击 3 | 150 | 346 | |
| 重击 4 | 100 | 285 | |
| 闪避 | 82 | 无 | 保持移动输入驱动 |

**按动作显式启用。** 仅根据外层通知类型接入会漏掉重击 1，全局改修正器会误伤闪避。建议把模式配在修正器实例，默认沿用旧逻辑，仅给轻击 1 开启试验。每次动作的目标保存在运行时实例中，禁止写回共享通知资产。轻击 1 约有 137° 的理论转角，重击 1 只有约 62°。实际转角还受播放速度、切帧与打断影响。

## 第一轮试验设计

以下为项目建议，试算页只模拟首锁与自由攻击起手，不模拟 UE 内的移动、相机插值或命中。

1. **先确定动作类型。** 闪避及未启用的技能完全沿用旧路径。已启用攻击在转向窗口首次处理时解析一次目标。方向派生先按原输入完成，不把修正后的朝向反写到输入。若从技能层传数据，注意 [TryActivateNode](../Source/GameAnimationSample/ComboSystem/ComboSystemComponent.cpp) 在 `TryActivateAbility` 之后才更新节点，且旧技能可能同步结束。用本次播放实例区分新旧窗口。
2. **硬锁优先。** 持有硬锁时只考虑这名敌人，重新确认存活、允许、可见和距离。远处或已隔墙时保留相机原有容忍，不为本刀另找敌人。有效时对目标水平朝向限速转身，不做位移吸附。转角不足也不瞬间对齐。
3. **自由攻击独立查询。** 复用角色合法性、挂点视线与去重逻辑。单独遍历近身候选，不套用硬锁的镜头锥，不调用 `SetFocusTarget`。用世界空间有效移动方向，无输入取角色前方。当前 `Move` 已归一化，若要区分轻推与满杆，应在归一化之前取样，并在结束、取消及禁用时清理。
4. **试验参数。** 起步用 300 cm 三维距离、意图左右各 60°。水平转角必须在窗口剩余时间 × 最大转速内。取 `0.6 × cos(与意图的水平夹角) + 0.4 × (1 − 距离 / 300)` 最高者。同分可依次比较夹角、距离、稳定标识。无候选走原逻辑。300 cm 仅是检索范围，需按实测武器轨迹、踏步和高差再收紧。
5. **同一刀只认一个目标。** 开窗时保存弱引用，可跟随同一目标更新方向。销毁、死亡、穿身过近或被挡后停止额外追踪，沿用剩余动画，不临时跳到另一人。手动换锁或死亡补锁可先更新镜头，下一刀再选新目标。窗口结束或中断时清空。自由攻击全程不触发锁定事件、标记、横移或镜头接管。命中仍由 ShapeTrace 决定，保留横扫多目标。

### 第二轮再调整持续锁定

- 在现有 ImGui「目标锁定」页记录首锁、补锁、左右切换、攻击辅助各自的候选及淘汰原因。输出镜头偏角、意图偏角、角色距离、视线、最终分数、窗口剩余时间与实际转角。记录一刀一次，避免每帧重做全量查询。
- 验证鼠标和右杆误切。当前先将手势标记为已消费，再尝试切换，所以冷却期或无邻居时也会吃掉本次手势。对比“维持现状”和“冷却结束后仅消费一次短暂缓存”，同时覆盖长按、松手和反向。
- 在墙角、穿身及高低差场景记录目标实际屏幕位置。先分开记录镜头到目标、角色到目标两条视线。确认问题类型后再决定是否增加镜头避障或穿身恢复限速，避免误改伤害距离或补锁规则。

## 验收与回退

| 场景 | 通过条件 |
| --- | --- |
| 自由轻击，近敌偏右、远敌居中 | 按试算首例选择 B，镜头可自由转动，标记不出现，横移状态不变化 |
| 左推输入、墙后敌人、无候选 | 分别选意图内可见敌人、排除墙后目标、回落原转向。无主动输入时不吸向背后 |
| 硬锁 A 横移，B 更近 | 出刀仍朝 A，B 不抢目标。若 A 被墙挡住，禁止转向辅助穿墙追踪 |
| 交叉走位、手切、死亡补锁、打断重启 | 在同一次攻击窗口内不更换攻击目标，下一段可重选，旧窗口无法清除新窗口数据 |
| 锁定中向侧后闪避 | 有无攻击辅助时闪避方向、根运动和距离一致 |
| 30 / 60 / 120 fps，轻击 1、重击 1 | 检查最后一次转向与首次扫掠的帧序，记录角度误差与命中对象。不得在命中后追加转向、瞬移或强制伤害 |

第一轮仅比较开关前后的轻击 1，统计首击意图命中率、无输入误转次数、同刀换敌次数、相机额外偏转和每刀查询次数。以关闭模式作对照，关闭时无需改 IMC、命中组件或相机配置。

### 本次验证记录

- 使用本机已编译的 UE 5.9 模块，在 `/Engine/Maps/Entry` 启动独立进程，按 `Automation RunTests GameAnimationSample.Camera.` 过滤。编辑器 NullRHI 跑 [Focus](../Source/GameAnimationSample/Camera/FocusComponentTest.cpp)，客户端离屏渲染跑 [Marker](../Source/GameAnimationSample/Camera/FocusMarkerTest.cpp) 和 [Modify](../Source/GameAnimationSample/Camera/FocusCameraModifyTest.cpp)，三项均报告 Success。日志在 `Saved/Logs/FocusReviewEditor.log` 与 `Saved/Logs/FocusReviewClient.log`。
- 运行时还出现已有的 MyClass 重定向冲突、FInputMappingData::InputAction 初始化报错，以及客户端加载编辑器模块引用等警告。独立编辑器进程的 MCP 端口也被占用。以上未导致三个用例失败，本次未修改相关设置。
- 离线页的五组预设、手动遮挡、窗口切换与小屏宽度已在 Edge 检查。实际战斗场景、手柄实操、原作逐帧比对和拟议辅助仍待验证。工作区已有的 `Content/Input/IMC_GDCMotionMatching.uasset` 修改保持原样。
