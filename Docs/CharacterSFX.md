# 角色音效组件

`AWcCharacter` 默认创建 `SFXComponent`。在角色蓝图中拖出「角色音效」组件，选择「播放附着音效」或「在指定位置播放音效」。两种方式都接受 `USoundBase` 资源，返回 `UAudioComponent` 实例。播放失败时返回空值。C++ 示例在角色成员函数中使用，需包含 `GameAnimationSample/SFX/CharacterSFXComponent.h`。

## 跟随角色的循环音效

将循环方式设在声音资源上。蓄力开始时指定音效标识，蓄力取消或结束时按标识停止。

```cpp
SFXComponent->PlayAttachedSound(ChargeSound, FTransform::Identity, TEXT("Skill.Charge"), TEXT("hand_r"));
// 蓄力结束或被打断时
SFXComponent->StopSound(TEXT("Skill.Charge"));
```

插槽留空时跟随网格原点。指定插槽或骨骼时，和角色特效一样优先检查显示网格，再检查主网格。两个网格都找不到时返回空值。同一角色的两种播放方式共用标识，相同的非空标识会替换之前的音效。通过 `FindSound` 查询正在播放的具名实例。

## 固定位置的一次性音效

传入世界坐标和朝向，角色移动后声源留在原位。省略标识允许多次播放叠加。实际空间化、衰减和并发限制由声音资源及音频设备决定。

```cpp
const FTransform ImpactTransform(Hit.ImpactNormal.Rotation(), Hit.ImpactPoint);
UAudioComponent* Instance = SFXComponent->PlaySoundAtLocation(ImpactSound, ImpactTransform);
```

需要提前停止某次播放时，保存返回值并调用 `StopSoundInstance(Instance)`。已经通过命中效果表播放的音效无需重复调用。

## 在 DT_HitEffect 中配置命中音效

打开 `Content/Data/DT_HitEffect`，选中一行，在「命中音效」列表中按「+」，为「音效资源」选择声音。可以分两项配置拳头撞击声和装备碰撞声，两项会同时播放。空项自动跳过，清空列表即可关闭该行的音效。只配音效、不配特效也能触发。

每项的「相对命中点变换」以命中点为原点，局部 X 轴沿命中法线，支持位置和旋转。音量和音高倍率默认均为 1。一次性声音可将持续时间留为 0，循环或无固定结束时间的声音必须指定正数秒数，否则跳过该项。

通过命中判定后，受击角色在同一个命中点播放音效和特效。完全吸收伤害和致命命中也会触发。无敌、自击、无效目标或被拒绝的命中不会触发。各项使用空标识，允许连续命中叠加播放，仍受声音资源自身的并发设置约束。

## 时长与清理

音量和音高倍率默认均为 1。变换只使用位置和旋转。持续时间大于零时，音频设备为该实例安排延迟停止，声音也可以提前自然结束。持续时间为零时不设时限，循环音效需要主动停止。替换后的新实例不受旧实例的停止时间影响。

「停止全部角色音效」只作用于此组件管理的实例，包括固定位置的声音。角色结束游戏时自动清理。组件不需要逐帧更新。
