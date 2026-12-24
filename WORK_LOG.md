# 工作记录
## 2026-12-24:测试罗宁分支


### 已完成

## 2026-12-11：新增跳转节点

### 已完成

- 新增绿色“跳转”节点，作为真实 Slot 的别名，仅有输入引脚，不提供 Output、添加出口按钮或技能 Class 配置。
- 跳转节点改为紧凑的单行绿色标签，只显示名称与同一行的输入连接点；移除正文、输入标签和多余空白。
- 空白处右键可创建跳转节点，也可在“跳转节点”子菜单中直接选择目标 Slot；属性面板通过下拉列表切换真实目标，入口和其他别名不能作为目标。
- 使用节点 GUID 保存目标引用，Slot 重命名后别名随之更新；目标被删除后显示失效，并停止导出对应运行时过渡。
- 连接到别名的 Transition 直接解析为真实 Slot，不创建额外运行时节点或额外过渡；重复目标、自连接和统一 Root 的连接规则仍按真实目标校验。
- 复制粘贴为新节点重新生成 GUID，并重映射同时复制的跳转目标及 Transition 端点；单独复制别名时继续引用原 Slot。

### 验证

- UnrealHeaderTool 及全部相关 C++ 编译通过。常规模块链接被当前 Unreal Editor 占用的 DLL 阻挡；使用 UBT 模块后缀 `1211` 完整构建成功（退出码 0），并更新模块清单。重启编辑器后加载新版本。
- 编辑器源码 `git diff --check` 通过；图内交互尚待重启编辑器后验证。
- 紧凑样式通过 UBT 后缀 `1212` 完整构建验证；图内外观尚待重启编辑器后确认。


## 2026-12-10：ComboSkill 编辑器优化

### 已完成

- 为 ComboSkill 图实现蓝图风格的 Slot、Transition、默认起点卡片，并将编辑器常用文案中文化。
- 默认起点作为 Root 标识，不配置技能 Class；允许删除，删除最后一个起点后重新打开资产不会自动补回。
- 修复新建节点时 `InlineEditableText` 为空导致的崩溃；Slot 名称显示在标题栏并支持重命名。
- 明确连接规则：多个默认起点共享 Root；每个起点只连一个 Slot；Slot 的每个 Output 是单目标出口，可新增多个 Output 指向不同 Slot。
- Transition 标题显示输入 Tag 或“自动”；Transition 拖动后约束回连接线位置。
- 提高节点标题及正文可读性，并添加 Transition 设置复制/粘贴菜单。粘贴时保留目标 Slot，仅复制触发方式、输入 Tag、优先级和条件。

### 验证

- UE 5.4 `GameAnimationSampleEditor Win64 Development` 曾成功完整构建（节点卡片、中文界面及 Entry 删除改动阶段）。
- 最近的 UI、连线、Output 和 Transition 复制改动，其相关 C++ 源文件已用现有 MSVC 编译参数逐个编译通过。
- 修正 Transition 连线端点从 Slate 几何到图表坐标的缩放换算；出口连接点改为金色、入口连接点为蓝色，悬停时高亮。节点代码经 MSVC 14.38 单文件编译通过。
- 修正 Transition 缩放画布时位置漂移：Slate 几何转换已经消除画布变换，不应再次除以 Zoom；投影沿曲线弧长计算可用区间，节点在长连线上可移动更远，并与两端引脚保持间距。修改后节点源文件单编通过。
- 修复 `ComboSystemComponent.cpp` 中 `ActiveComboNode` 函数结尾误残留的 `=`，导致 C++ 语法编译错误；随后通过 UnrealBuildTool 完整构建 `GameAnimationSampleEditor Win64 Development`。
- 最近一次完整 UBT 构建在 UnrealHeaderTool 阶段被阻断：`Source/GameAnimationSample/PlayerInput/PlayerInputManagerComp.h` 无法提供 `UPlayerInputManagerComp` 反射类型。该输入模块文件在工作区也有未提交改动，本次 ComboSkill 工作未修改它。
- ComboSystem 编辑器源码的 `git diff --check` 通过。

### 后续事项

- 先核对并修复 `PlayerInputManagerComp.h` 的工作区状态，再运行完整 UBT 构建和编辑器内交互测试。
- 在 Unreal Editor 中实际确认标题对比度、Transition 拖动投影、多个 Output 创建/连线和 Transition 设置复制粘贴行为。

## 2026-12-09：ComboSkill 系统梳理

- 梳理运行时 ComboSystem、GAS Ability 切换、动画打断窗口 Notify、Combo 资产和图编辑器数据同步流程。
- 标记了运行时指针安全、打断窗口 Tag 重叠管理及 Ability SpecHandle 跟踪等后续可完善点。
