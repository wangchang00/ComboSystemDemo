# 角色特效组件

`AWcCharacter` 默认创建 `VFXComponent`。在角色蓝图中，从该组件拖出播放、查询和停止节点。播放节点返回 Niagara 组件，可用来设置 Niagara 用户参数。播放失败时返回空值。

## 持续 Buff

在 Buff 生效时调用 `PlayAttachedEffect`，传入循环播放的 Niagara 系统。将 `EffectId` 设为 `Buff.Shield`，`SocketName` 留空可跟随网格原点。指定骨骼或插槽时优先查找显示网格，再查找角色主网格。两者都找不到时播放失败。

同一角色上再次使用相同的非空 ID 播放，会替换上一个实例并重新计时。需要多个来源独立叠加时，可为每个来源分配不同 ID，或留空并保存各自的返回值。

```cpp
// 在 AWcCharacter 子类中调用，ShieldSystem 为 UNiagaraSystem*。
VFXComponent->PlayAttachedEffect(ShieldSystem, FTransform::Identity, TEXT("Buff.Shield"));
// 在 Buff 移除时调用。
VFXComponent->StopEffect(TEXT("Buff.Shield"));
```

## 命中火花

在 `Content/Data/DT_HitEffect` 选择行，展开「命中特效」，按 `+` 添加一个或多个 Niagara 系统。将攻击窗口的 `HitEffectId` 设为该行名。一次命中会同时播放列表里所有有效项。空项自动跳过，清空列表即可关闭该行的特效。旧表里的单个特效会在加载时迁移到列表首项。

每项独立设置相对命中点的平移、旋转、缩放和持续时间。局部 X 轴沿命中法线，距离单位为厘米。持续时间为 0 时让系统自然结束，循环系统应指定正数秒数。例如重拳的第一项保留 `NS_PunchImpact_Heavy`，第二项可选择烟尘系统，将 X 偏移设为 5，持续时间设为 0.4 秒。两个实例独立结束，不会相互替换。

服务器在 `PrepareHit` 通过后将行名、命中点和法线一次性多播给相关客户端。多播为不可靠传输，客户端和服务器需使用相同的命中表。受击角色的组件以 `Hit.ImpactPoint` 为原点播放，法线为零时优先朝向攻击者。护甲完全吸收伤害和致命一击也会触发。无敌、自击或被拒绝的命中不会触发。已配置表格的命中无需蓝图重复播放。

其他场景可直接调用 `PlayEffectAtLocation`。默认的空 ID 允许多次命中同时显示。

```cpp
const FTransform ImpactTransform(Hit.ImpactNormal.Rotation(), Hit.ImpactPoint);
VFXComponent->PlayEffectAtLocation(HitSystem, ImpactTransform);
```

两个示例均需包含 `GameAnimationSample/VFX/CharacterVFXComponent.h`。两种播放方式共用 ID 空间。`Duration` 以秒为单位，大于零时到期立即销毁，系统也可以提前自然结束。默认值零表示不设时限。可用 `FindEffect` 查询具名实例，用 `StopEffectInstance` 停止指定实例，或用 `StopAllEffects` 清空全部特效。角色结束游戏时组件自动清理。

## 血液落地贴花

`/Game/VFX/HitVFX/NS_HitBlood_Light`、`Medium` 和 `Heavy` 都包含独立的 CPU 发射器 `GroundDrops`，每次分别发射 2、4、6 颗用于检测地面碰撞的血滴。命中表沿用原来的血液系统引用，持续时间设为 0，避免落地前中止系统。

每个系统都在 Niagara 内完成碰撞检测、贴花投射和淡出。在关卡中直接播放系统即可测试。接收表面需要阻挡 Visibility 查询并启用接收贴花。碰撞法线的世界 Z 分量小于 0.6 时，粒子消失，陡墙上不留血迹。

`GroundDrops` 的 Sprite Renderer 显示飞行血滴，首次落地时记录 `Particles.StainTime`，停止运动和后续碰撞查询，将 `Particles.VisibilityTag` 从 0 改为 1，交给 Decal Renderer 显示 `M_BloodGroundDecal`。贴花沿法线投射，尺寸和旋转随粒子变化。落地后保持 12 秒，再淡出 2 秒。

在发射器的 Spawn Burst 中调节单次命中的最大贴花数量。在 Particle Update 末尾的 Set Variables 中调整 `DecalSize`、`Lifetime` 和 `DecalFade`。贴花属于各自的 Niagara 实例，停止实例会同时清除贴花。不同命中之间独立计数，不跨实例合并落点或限制角色总数。

播放仅在本机生效，专用服务器跳过播放。多人游戏中，需在各客户端收到 Buff 状态或命中事件时调用。仅在服务器执行的伤害结算中调用不会让客户端看到特效。
