# v0.1.0 审查与后续任务

2026-12-20 · Codex / 01a28f11。审查针对发布前工作区，发布后核对本地标签 `v0.1.0` 和提交 `108efa4` 的相关源码。本文保存审查时的证据和验收要求。最新进度、负责人及资源占用统一查 [STATUS.md](STATUS.md)，后续计划见 [ROADMAP.md](ROADMAP.md#d09-d15)。

## 审查发现

### D08-01 · P1 · 已复现旧素材误删

- [diagnostics.py](../Tools/AshenMCP/diagnostics.py) 的 `test_demo` 在检查 PIE、地图与脏资源前删除 `WindowsEditor/demo_*.png`。[ashen_editor.py](../Content/Python/ashen_editor.py) 的 `record_pie` 在确认目标客户端前清除同名序列。这两处由同一会话处理。
- 复现证据：临时目录放置 `demo_personal.png`，模拟 `status.playing=true`，调用 `test_demo`。收到前置条件错误时旧文件已经消失。同名序列删除通过代码检查发现。未对真实素材执行该实验。
- 建议先校验环境和目标，再为每次采集分配独立输出目录。截图、序列、报告统一引用本次路径，避免把旧帧计入新结果。保留已有素材，更新运行说明和工具文档。
- 验收：隔离目录中预置同名截图和序列。分别测试 PIE 已运行、错误地图、脏资源、目标不存在以及连续两次成功采集。旧文件内容不变，失败不清空目录，两次成果可独立打开，报告帧数与各自目录相符。真实复测前先确认保存位置。

### D08-02 · P3 · 录制回调清理风险，待复现

- [AshenBridgeLibrary.cpp](../Plugins/AshenMCPBridge/Source/AshenMCPBridge/Private/AshenBridgeLibrary.cpp) 的 `CaptureViewport` 和 `CaptureViewportSequence` 注册全局渲染回调。若目标视口提前销毁，后续回调可能一直因视口不匹配而返回。目前没有持续泄漏的实测结论。
- 验收：正常结束、请求截图后立即退出、未录满帧退出、重新进入 PIE。记录注册与释放数量，检查无跨局写入、无重复回调、无崩溃。若需修复，覆盖世界清理与安全解绑。

### D09-01 · P2 · 双人名额边界，待三客户端验证

- [GameMode](../Source/AshenRelay/AshenRelayGameMode.cpp) 的 `FindFreePlayerSlot` 持续寻找空位，[HUD](../Source/AshenRelay/AshenRelayHUD.cpp) 只展示一名队友。尚未证明第三个客户端能实际加入。
- 核对引擎会话限制与服务端准入。验证第三人加入、原玩家退出、补位及重连，按 D09-00 确认的策略检查槽位、角色、HUD 和破防贡献。

### D02-01 · P2 · 队友可被锁定，待玩法确认

- [Character](../Source/AshenRelay/AshenRelayCharacter.cpp) 的 `IsLockCandidate` 接受存活队友，`CycleLock` 按距离排序。队友更近时可能先锁定队友。现有镜头隔离测试使用队友。
- 建议比较敌人优先与保留队友锁定两种体验。策略明确后测试近处队友、多个敌人、目标死亡或离场、无敌人和切换目标，确保仅本地镜头改变，同时保留原镜头隔离覆盖。

### D09 · 正式对局流程缺口

[GameMode](../Source/AshenRelay/AshenRelayGameMode.cpp) 的 `RestartPlayer` 可按启动参数生成遭遇。[战斗测试](../Tools/AshenMCP/diagnostics.py) 使用探针生成 Boss、调整站位，第二轮前恢复生命和体力。两场脚本战斗通过能证明战斗可重复，玩家自主准备、失败判定、结算与再战仍需按 [D09 子任务](ROADMAP.md#d09-d15) 实现和验收。

## 本轮实测证据

- UE 5.8，独立临时副本仅复制 Source、Plugins、Config 和工程文件。UBT 构建 `AshenRelayEditor Win64 Development -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=6 -NoUBA`，72 项任务，85.86 秒，游戏及桥接 DLL 链接成功。此前 UBA 9666、cl.exe 退出码 5 本次未复现，根因未确认。
- 原工程加载已有游戏与桥接 DLL，未使用上述独立副本的产物。首次单人 Standalone 未满足三世界前置条件。改按 [DEMO.md](DEMO.md) 启动 L_ProvingGround，Play As Client × 2、单进程、限 60 FPS。结束时 PIE 已停、无脏资源，恢复原单人设置并关闭编辑器。
- 通过的 8 项 AshenMCP 用例为 `pie_test_pair`、`pie_test_actions`、`pie_test_respawn`、`pie_test_combo`、`pie_test_enemy`、`pie_test_boss`、`pie_test_break`、`pie_test_battle`。覆盖服务端和两个客户端的接入、技能消耗与冷却、重生重绑、连段打断、敌人、Boss 阶段与仇恨、破防成功/失败/中断、两轮战斗及 HUD。
- `test_blueprints` 检查 /Game/AshenRelay/Blueprints 下 5 个蓝图，`test_dependencies` 检查 /Game/AshenRelay 下 7 项资产，均通过。原机报告位于 `Saved/AshenMCP/Reports/review-20261220-*`，跨机可按上述条件复测。

| 战斗 | 平均 FPS | 平均帧耗时 | P95 | 最大值 | 超过 33 ms | 平均 Ping |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 第一场 | 59.98 | 16.67 ms | 16.67 ms | 22.47 ms | 0 帧 | 15.39 ms |
| 第二场 | 57.06 | 17.52 ms | 23.75 ms | 36.45 ms | 1 帧 | 14.51 ms |

采样来自同进程游戏帧时间。独立 DS 全流程、Server 打包、弱网和丢包、复杂地形、真人双人操作、多分辨率 HUD 与有声实机录像待验证。为保护已有素材，本轮未重录 D08。

## 多 AI 接手方式

1. 集成会话在主工作区 [进行中表](STATUS.md#进行中) 登记任务号、工具与会话标识、分支或工作区、具体文件与验收目标。本文不维护第二套状态。
2. D08-01 占用采集 Python 文件及工具文档。D08-02 可先独立只读排查 C++。两项都涉及工具文档，写入由集成会话协调。D09-00 可同时梳理规则，接口确定后再分配 01 和 02。
3. 并行写入使用独立工作区和不重叠路径。UE、MCP、构建、PIE 由一个会话串行执行，先确认目标工程和未保存资源。C++ 改动构建后须确认加载新模块。
4. 交回任务号、基线与提交号、改动路径、实测条件和结果、未测项与阻塞。集成会话合并后复测，再更新 STATUS。按仓库 AGENTS.md 执行，未经授权不推送。
