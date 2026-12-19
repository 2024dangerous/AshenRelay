# AshenMCP 更新日志

按发布版本倒序记录。功能批次与版本号分别跟踪，见 [ROADMAP.md](ROADMAP.md)。早期条目依据项目会话记录回填，工具数只列有记录的版本。

## 2.0.0-beta.26 · 2026-12-20 · D09 正式对局

- initialize 和 tools/list 返回 beta.26、238 个工具。需要重新构建游戏模块、重启编辑器与工具服务。Content/Python 增加命令定义、分发、PIE 白名单与席位快照，Tools/AshenMCP 的 server 和 diagnostics 执行多阶段检查。
- `pie_lobby {}` 读取 MatchId、阶段、服务器截止时间、结果、特殊胜利、每席准备/再战/重连时刻与四项统计。`pie_round {"slot":0,"match_id":1,"action":"ready"}` 走拥有客户端，操作可改为 cancel 或 rematch。slot=-1 只适用于恰有一位旁观者。queued 表示已排队，请读回状态核对服务端是否接受。
- `pie_test_rounds {}` 要求干净 L_ProvingGround，关闭调试生成，单进程 Play As Client × 2。取消一次倒计时，再按胜、负、胜完成三局。pie_action 的 approach 通过客户端 AddMovementInput 接近 Boss，combo 通过角色普攻入口触发。没有直接生成 Boss、传送、注入伤害或补血。验证重复及旧局请求、身份、唯一 Boss、生命、统计清零与结算同步。最终构建两场胜利各累计 135+105=240 实际伤害，两人均贡献破防，第二局各死亡一次。结果见本机 d09final-*-pie_test_rounds.json。
- `pie_round_fixture {"slot":1,"scenario":"leave"}` 仅限隔离 PIE，另支持 return、replace、tie。服务端模拟保留原席、相同身份返回、不同身份加入或注入同帧致死。调用会改变对局。`pie_test_round_edges {}` 串行检查取消、恢复死亡、特殊胜利、补位、战斗锁席、10 秒超时判负。模拟保留真实连接，不能证明真实断线后身份不变。
- 最终构建 pie_test_round_edges 通过。倒计时离场取消、同身份返回、死亡期间保留 0 血再按时重生、Last Ember 及锁存、换人和战斗锁席均通过，超时观察约 10.28 秒（含轮询）。客户端接入、同帧互杀与旁观再战在三客户端 PIE 另测。三端与四端均指同进程世界，未做弱网、独立 DS、打包或真人按键验收。

## 2.0.0-beta.25 · 2026-12-20 · D09-01a 参战与旁观检查

- 新增只读 `pie_lobby {}`。更新 Content/Python 的命令、分发和 PIE 白名单，服务版本见 server.py。initialize 与 tools/list 实测 beta.25、234 个工具。需加载带 GetLobbyState 的游戏模块。
- 复测方法：L_ProvingGround 用 Play As Client、单进程，分别设 1、2、3 个客户端，play 后等复制稳定，调用 pie_lobby 和 pie_hud，stop 后查 status 与 dirty_packages。默认 2 席，单人 WAITING_FOR_PLAYERS，满员 PREPARING。三客户端时四个世界应有相同玩家 ID 与槽位，第三人 slot=-1、character=null，HUD 每端只统计两名参战者。角色对象名允许因世界而异。
- 实测单人等待与三客户端旁观符合预期。第三人无攻击入口，服务端手动重生后仍无战斗角色。diagnostics.py 的 pie_test_respawn 原先要求 3 秒自动重生后仍有冷却，切换到 5 秒后两名玩家均已自然归零。现在检查死亡中冷却递减、重生时到期、手动重生仍保留未到期冷却。双客户端重跑通过，观察到替换约 5.20 秒（含轮询）。未覆盖真实重连、非默认人数和独立 DS。

## 2.0.0-beta.24 · 2026-12-20 · D02-01 敌人优先锁定与 pie_test_lock

- initialize / tools/list 实测 233 个工具。新增 `pie_test_lock`（D02-01：干净双人 PIE 一轮验证：无敌人时锁定存活队友；存在两个 `Lockable` 靶（`target` 正前方 135 cm + `target_side` 前方 135 cm 再向右 450 cm，后者比约 447 cm 的队友更远）时锁定与循环只在靶子间并跳过队友、镜头 yaw 变化、控制旋转与其他客户端镜头不变、再次循环回绕、解锁释放；结束停 PIE 并核对地图恢复）。`pie_action` 增加 `target_side` 动作（仅 `WITH_EDITOR` 探针：`target` 已存在时再放一个横向靶），玩家行新增 `pawn` 名称字段。
- 玩法（用户 2026-12-20 确认 D02-01 选 A：敌人优先、无敌人回退队友）：`AAshenRelayCharacter::CycleLock` 改为优先收集 `Lockable` 非玩家候选（敌人、探针靶），仅当没有此类候选时才回退到存活队友；`ToggleLock`/`ReleaseCameraLock`、镜头仅本地、目标死亡释放等其余行为不变。需重建 `AshenRelay` 游戏模块（`Source/AshenRelay/AshenRelayCharacter.cpp`，桥接插件无需重建）。
- 实测（真实编辑器，双客户端单进程 PIE，`L_ProvingGround`）：`pie_test_lock` passed=true、0 issues、7.5 s：无敌人时锁定 `BP_AshenRelayCharacter_C_1`（镜头 yaw 0→162.2°，控制 0°）；双靶时锁 `AshenRelayProbeTarget_0`（135 cm），`cycle` 到 `AshenRelayProbeTarget_1`（约 470 cm，跳过更近的队友），镜头 0→70.1°，再 `cycle` 回 `ProbeTarget_0`（3.2°），解锁释放，全程控制旋转 0°、其他客户端镜头不变。回归 `pie_test_actions` passed=true、0 issues（用例改为“无敌人锁队友、单靶 cycle 不切队友”）、`pie_test_enemy` passed=true、0 issues（敌人锁定/死亡释放）。报告 `Saved/AshenMCP/Reports/d02-01-*.json`（本地不入库）。
- 构建：`AshenRelayCharacter.cpp` 单独编译通过但链接后 DLL 未含新代码（模块 unity 构建只链接 `Module.AshenRelay.cpp.obj`）；改为编译 `Module.AshenRelay.cpp`（exit 0）再 `link.exe @UnrealEditor-AshenRelay.dll.rsp`（exit 0），`UnrealEditor-AshenRelay.dll` 更新并含 `target_side`，编辑器加载后生效。
- 未覆盖：真实敌人与更近队友的优先级只由 `pie_test_lock` 的双靶距离证明（`pie_test_enemy` 覆盖真实敌人锁定与死亡释放）；目标离场/无敌人自动释放未单独断言；弱网/独立 DS 不在本轮。

## 2.0.0-beta.23 · 2026-12-20 · D08-02 采集回调生命周期清理与三客户端探针范围

- initialize / tools/list 实测 232 个工具。新增 `pie_test_capture`（仅编辑器 PIE 调试，`action=screenshot|sequence`：对第一个本地 PIE 客户端注册一次截图或 240 帧/0.04 s 序列，输出到 `Saved/AshenMCP/CaptureLifecycle/<stamp>-<8hex>/`，随后立即调用 `editor_request_end_play()` 并返回 `exit_requested=true`，用于核对回调清理）。`pie_action` 的 `slot` schema 上限由 1 扩到 2，仅用于三客户端观察，不改变玩法/准入/HUD/破防规则。`init_unreal.py` PIE 放行名单加入 `pie_test_capture`。
- D08-02：重写 `AshenMCPBridge` 采集生命周期（`Plugins/AshenMCPBridge/Source/AshenMCPBridge/Private/AshenBridgeLibrary.cpp`）。采集请求状态显式追踪（活动请求/待解绑队列）；模块 `FAshenMCPBridgeModule` 启动时绑定 `FWorldDelegates::OnWorldCleanup`，世界清理时同步释放该世界的活动采集、取消并解绑待解绑 ticker；正常完成/已渲染的采集通过 `FTSTicker` 延后一帧解绑并记录句柄；模块关闭时取消待解绑 ticker 并释放全部采集。每次 `register`/`release`/`unbind` 输出 `[AshenCapture] Event=... Kind=... Reason=requested|rendered|completed|world_cleanup|deferred|module_shutdown ... ActiveRequests=... ActiveSequences=... PendingUnbinds=... BoundHandlers=...`。需要重建 `AshenMCPBridge` 并重启编辑器。
- 实测（真实编辑器，双客户端单进程 PIE，`L_ProvingGround`，`-NoLiveCoding -AshenAllowManualRespawn`；本地脚本与报告在 `Saved/AshenMCP`，不入库）：`Saved/AshenMCP/d08_02_lifecycle_test.py` 77 项检查通过（`Saved/AshenMCP/Reports/d08-02-lifecycle.json`）。正常完成：截图 `register→release rendered(PendingUnbinds=1)→unbind deferred`，8 帧序列 `register→release completed→unbind deferred`，PIE 继续运行。`pie_test_capture screenshot`：请求后 0.23 s 结束 PIE，截图在退出前完成渲染，随后待解绑被世界清理取消并 `unbind world_cleanup`，退出后无新文件。`pie_test_capture sequence`：0.22 s 结束 PIE，仅 1 帧落盘，`release world_cleanup` 同步解绑，退出后 0 写入。重进 PIE 后 `pie_record`（200 帧）中途 `stop`：0.3 s 结束，5 帧，`release world_cleanup`，退出后 0 写入。全程 `module_start` 仅 1 次、无 `module_shutdown`，每次采集末行 `ActiveRequests=0 ActiveSequences=0 PendingUnbinds=0 BoundHandlers=0`，旧 `Saved/Screenshots` 与 `CaptureLifecycle` 文件哈希不变，日志无 Fatal/Ensure/Error。`pie_test_demo` 回归 passed=true、0 issues（6 张截图 + 76 帧、20 条采集事件最终计数归零，`Reports/d08-02-reg-pie_test_demo.json`）。
- 构建记录：本机 UBT（`-NoUBA -MaxParallelActions=6`）在 UBA 执行器下对 `cl.exe`/`link.exe` 报 `Exited with error code 5` 且无编译诊断；按 UBT 生成的 `.rsp` 手动执行 `cl.exe` 与 `link.exe` 成功（`Saved/AshenMCP/Reports/d08-02-ubt*.log`），编辑器载入新 `UnrealEditor-AshenMCPBridge.dll` 并输出 `[AshenCapture] Event=module_start`。
- 未覆盖：模块卸载（`ShutdownModule`/安全解绑关闭路径）未在真实编辑器触发热卸载；错误地图/脏资源等前置不在本条目；未重新验证独立 DS/打包；`[AshenCapture]` 日志与 `pie_test_capture` 仅为编辑器开发验收，不影响 Shipping 玩法。

## 2.0.0-beta.22 · 2026-12-20 · D08-01 采集输出隔离与旧素材保护

- initialize / tools/list 实测仍为 231 个工具。修复 D08-01：`pie_screenshot`（可选 `slot`、`name`、`run`）与 `pie_record`（`slot`、`name` 必填，可选 `interval`、`frames`、`run`）先确认 PIE 本地目标客户端，再写入新目录，不再删除或覆盖任何已有文件。`pie_screenshot` 输出到 `Saved/Screenshots/WindowsEditor/<run>/<name>_slot<N>.png`（未指定 `name` 时为 `AshenRelay_<index>_slot<N>.png`）；未指定 `run` 时每次调用分配唯一目录，显式 `run` 可让多次截图归入同一目录，但同名文件已存在时报错。`pie_record` 输出到 `Saved/Screenshots/Sequence/<name>/<run>/<name>_%04d.png`；未指定 `run` 自动分配唯一目录，显式 `run` 已存在时报错，桥接返回 0 时移除本次新建空目录。`pie_test_demo` 先校验 PIE 未运行、地图为干净 `L_ProvingGround`、无脏包，再分配唯一 run 目录并让本次截图与序列共用；报告新增 `run`、`screenshots_directory`、`sequence.run`、`sequence.requested`，截图、序列路径与帧数一律按本次实际落盘结果引用，不再预删或扫描旧的 `battle_*.png`。仅 Python 工具改动，无需重建桥接插件或游戏模块。
- 验证：本地隔离目录单测 23 项通过（`Saved/AshenMCP/Reports/d08-01-isolated.json`，本地不入库）；真实双客户端单进程 PIE 实测 `pie_test_demo` 连续两次 passed=true、0 issues（各 6 张截图 + 76 帧，run 目录 `demo_20261220-003605-13bf61` 与 `demo_20261220-003625-b4b3f2`），既有 97 个文件与首轮 82 个文件哈希均未变化；PIE 未运行时目标缺失的 4 个调用被拒且输出树不变；PIE 运行中显式 run 冲突与 `pie_test_demo` 前置条件均被拒，未指定 run 的截图与 3 帧序列各自新建目录成功（`Saved/AshenMCP/Reports/d08-01-real-*.json`，本地不入库）。
- 未覆盖：错误地图与脏资源前置条件仅由隔离单测覆盖（未在真实编辑器制造脏包或切换地图）；未改动 D08-02 录制回调清理；需要重建桥接插件的限制不变。

## 2.0.0-beta.21 · 2026-12-19 · D08 演示采集与作品展示

- initialize / tools/list 实测 231 个工具。新增 `pie_screenshot`（可选 `slot`、`name`）、`pie_record`（`slot`、`name` 必填，可选 `interval` 0.05–5 秒默认 0.15、`frames` 1–600 默认 60）与 `pie_test_demo`（干净试炼场一次脚本化 Boss 战采集截图与帧序列）。`pie_screenshot` 对每个 PIE 客户端世界（或 `slot` 指定本地玩家所在客户端）读取客户端视口渲染目标（含 Canvas HUD，不含编辑器 UI），保存到 `Saved/Screenshots/WindowsEditor/`（按 `<name>_slot<N>.png` 或 `AshenRelay_<index>_slot<N>.png`）；`pie_record` 将固定间隔 PNG 序列保存到 `Saved/Screenshots/Sequence/<name>/<name>_%04d.png`；`pie_test_demo` 输出 `demo_*.png` 截图并录 `battle` 序列（工具会先删该目录下旧 `battle_*.png`），结束停 PIE 并核对地图恢复。需要重建 `AshenMCPBridge` 插件（新增编辑器开发接口 `UAshenBridgeLibrary::CaptureViewport` / `CaptureViewportSequence`，在 `UGameViewportClient::OnViewportRendered` 中按 `FViewport` 读取渲染目标，请求状态以 `TSharedPtr` 持有并在回调后通过 `FTSTicker` 延后一帧移除委托）并重启编辑器（`init_unreal.py` 的 PIE 放行名单已加入三者）。运行自动专项不要加 `-AshenBoss`/`-AshenEncounter`。
- 实际结果（双客户端单进程 PIE，`L_ProvingGround`）：`pie_test_demo` passed=true、0 issues，6 张截图与 76 帧序列（配置间隔 0.12 s，实测平均间隔约 0.129 s）；`pie_test_battle` 连跑两次 0 issues（avg 16.99/16.96 与 17.06/17.10 ms，P95 19.56/19.31 与 20.97/21.24 ms，慢帧 1/1）；`pie_test_break`、`pie_test_respawn`、`pie_test_pair`、`pie_test_actions`、`pie_test_combo`、`pie_test_enemy`、`pie_test_boss`、`test_dependencies` 7/7、`test_blueprints` 5/5 全部通过。演示截图与 GIF 见 `Docs/Demo/`，运行说明与技术复盘见 `Docs/DEMO.md`。后续同日补充：FFmpeg 9.1 可用后复跑 `pie_test_demo`（0 issues，6 张截图 + 75 帧序列，实测平均间隔约 0.128 s），由序列合成 `Docs/Demo/battle_demo.mp4`（libx264、640×482、60 fps CFR、9.38 s、无音轨）。
- 未覆盖：真实人工操作录像/音频（MP4 已由采集帧合成，仍为约 8 fps 源帧补帧、无音轨）、丢包、复杂地形、独立 DS 复跑、其他分辨率/DPI 与手感验收；GIF/MP4 中 HUD 帧耗时含采集开销，不作为性能数据。

## 2.0.0-beta.20 · 2026-12-19 · D07 客户端 HUD 与完整战斗性能验收

- initialize / tools/list 实测 228 个工具。新增 `pie_hud`（读取每个 PIE 世界最近的客户端 `AAshenRelayHUD` 快照：双方生命/体力/死亡、Boss 血条/阶段/动作/预警/破防进度与 Broken 倒计时、帧耗时、Ping）、`pie_frame_stats`（读取 `AAshenRelayGameState` 本地滚动窗口帧耗时，可选 `reset`）与 `pie_test_battle`（同一 PIE 局内连续两轮完整 Boss 战斗，校验两客户端 HUD 与三端复制状态、帧耗时、Ping 和位置同步差）。`pie_action` 玩家行增加 `max_hp`、`stamina`、`max_stamina`、`dead`，Boss 行增加 `max_hp`。需要新版项目模块并重启编辑器；运行自动专项时不要加 `-AshenBoss` 或 `-AshenEncounter`。
- 实测：常规 `pie_test_battle` 两轮均 0 issues（约 45 s），`-PktLag=60` 下通过（Ping 约 148–228 ms，帧耗时 avg 16.7 ms / FPS≈60 / 0 慢帧）。详见 Docs/STATUS.md 与 Saved/AshenMCP/Reports。

## 2.0.0-beta.19 · 2026-12-19 · D06 协同破防验收

- initialize / tools/list 实测 225 个工具。新增 pie_test_break；pie_action 的 Boss 行增加 break_progress、break_count、break_interrupted、broken、broken_seconds。需要新版项目模块并重启编辑器；运行自动专项时不要加 -AshenBoss 或 -AshenEncounter。
- pie_test_break 分三局在干净试炼场启动双人三端 PIE。成功局：两名不同玩家在 Quake 预警中各命中一次，进度 1→2、技能被打断且无伤害、Broken 3 秒窗口、窗口内普攻 20→30、恢复 Recover；失败局：单人命中后技能自然结算（两名玩家 84/84）且进度清零；中断局：贡献者阵亡后进度清零、中断计数 +1，技能在存活玩家身上正常结算（landed=1、存活玩家 84）。三局三端 0 issues。另以 -PktLag=60（客户端 ping 约 175–316 ms）复测三局通过。
- 未覆盖渲染画面/动作与命中帧对齐、复杂地形、丢包与独立 DS。

## 2.0.0-beta.18 · 2026-12-19 · Boss 三端验收

- initialize / tools/list 实测 224 个工具。新增 pie_test_boss，pie_action 增加 boss、boss_cover 和 retreat，快照记录范围、预警实例数与服务器校时后的剩余秒数。需要新版项目模块，运行自动专项时不要加 -AshenBoss 或 -AshenEncounter。
- 在干净试炼场先后开启两轮双人 PIE。第一轮把两玩家放在 Boss 两侧，检查多人震地、伤害转火、扇形方向、半血、第二阶段两招及死亡清场。第二轮生成临时 Visibility 遮挡并触发反向闪避，检查圈内遮挡者和圈外玩家均不扣血。两轮已通过。实例数不验证画面颜色和地形贴合，测试墙只用于服务器判定。

## 2.0.0-beta.17 · 2026-12-19 · 首个近战敌人

- initialize 与 tools/list 确认 223 个工具。pie_action 增加 enemy、defeat_player，后者只在 PIE 服务端对指定玩家调用已有伤害探针。快照增加敌方 ASC 归属、目标槽位、阶段、动作、命中数、动画启动计数及死亡标签。
- pie_test_enemy 在干净试炼场启动双客户端 PIE，自行生成敌人，使用玩家连段触发半血和死亡，验证自动解锁及尸体消失，再生成敌人并击倒原目标核对转火。三端通过。运行它时不要加 -AshenEncounter。动画启动计数无法验证最终混合效果。

## 2.0.0-beta.16 · 2026-12-19 · 连段与受击

- initialize / tools/list 确认 222 个工具。新增 pie_test_combo，扩展 pie_action 的 combo 和 cancel 操作。需要重编项目并重启编辑器。沿用三端 PIE，使用试炼场临时靶子，结束后恢复原地图。
- 实测三段后靶子 30 HP，下一次攻击缓存后闪避只出第一段，靶子剩 10 HP。受击阶段用 pie_asc_damage 验证两玩家均剩 95 HP，检查临时标签和客户端动态蒙太奇启动计数。计数不代表最终画面或手感。

## 2.0.0-beta.15 · 2026-12-19 · D02 和 D04 动作验收

- initialize 和 tools/list 实测 221 个工具。新增 pie_action（按 slot 调用 PIE 动作或读取镜头和靶子）与 pie_test_actions（干净试炼场启动双人 PIE，检查两人移动、闪避、镜头隔离和两次普攻，退出后核对地图）。需要新版项目模块并重启编辑器。PIE 中 status 返回 map=null，避免访问受限编辑器世界。
- 实测双客户端与服务器位移一致，切换锁定仅改变拥有者镜头，临时靶子生命三端 100→80→60。探针调用输入处理函数，不验证物理按键、动画或独立进程弱网。pie_test_respawn 的手动阶段需在隔离开发服务端启用 -AshenAllowManualRespawn。

## 2.0.0-beta.14 · 2026-12-18 · D03 GAS 战斗与重生验收扩展

新增 3 个工具，共 219 个，原生接口数不变。不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表并重启编辑器（`init_unreal.py` 的 PIE 放行名单有更新）。

- `pie_snapshot` 增加 D03 观测字段：`dead`（`IsDead`）、`dead_tag`（`State.Dead`）、`temp_tags`（Downed/Stunned/Combo 计数）、`cooldown_remaining`（`Cooldown.Strike` 剩余秒数）、`active_effects`（服务端活动 GE 数）；原有 ASC/属性/槽位/位置字段保留。`read_bool()` 兼容 Python 暴露的 `is_dead` 布尔属性。
- `pie_asc_activate` 改走正式技能：服务端对每个 PlayerState 调 `ActivateStrikeForTest(对方 Pawn)`（Strike 替换了已删除的 StarterAbility）；新增 `pie_asc_stamina`（参数 `stamina`，调 `SetStaminaForTest`）、`pie_asc_damage`（参数 `amount`，调 `ApplyDamageToSelfForTest`，经 GE 伤害管线）、`pie_asc_temp_state`（调 `ApplyTemporaryStateForTest`，应用 Downed/Stunned/Combo 与 60s MaxStamina +20）。`pie_asc_health` 保留。
- `pie_test_respawn` 扩展为 D01-01/D01-02/D03 综合验收：基线 → 体力 10 施放拒绝（Stamina 不变）→ 体力 25 施放成功（体力 5、目标 Health 60、服务端冷却约 5s、`active_effects=1`）→ 冷却中施放拒绝（体力 50 不变）→ 冷却到期（`active_effects=0`）→ 临时状态（`temp_tags=3`、MaxStamina 120、`active_effects=2`）→ 控制标签阻断施放 → 200 伤害击杀（Health 0、Dead/DeadTag、死亡后拒绝施放与伤害）→ 3s 自动重生（新 Pawn、资源回满、临时状态清空、`active_effects=0`）→ 第二次死亡与自动重生验证冷却剩余时间延续 → 重生后再次施放 → client/server 触发重生清理临时状态并保留冷却；每阶段检查服务端、owning client 与 simulated proxy 的复制字段。
- 实测（最新 DLL，`/Game/AshenRelay/Maps/L_ProvingGround`）：`pie_test_respawn` passed、`pie_test_pair` passed；`test_dependencies /Game/AshenRelay` 7/7、`test_blueprints /Game/AshenRelay/Blueprints` 5/5。报告：`Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`、`d01-02-pie_test_pair.json`、`d01-02-test_dependencies.json`、`d01-02-test_blueprints.json`（前缀沿用旧 `run_test.py`）。另以非 Shipping 的 `-AshenD03Probe` + 独立 `UnrealEditor.exe -server` 进程与两个 `-game -d3d11` 客户端完成 66/66 断言（`Saved/AshenMCP/Reports/d03-ds.json`）。`server.py` 中 `pie_test_respawn` 工具描述已同步为 D01-01/D01-02/D03 范围。

## 2.0.0-beta.13 · 2026-12-18 · D01-02 GAS 验收扩展

新增 2 个工具，共 216 个，原生接口数不变。不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表并重启编辑器（`init_unreal.py` 的 PIE 放行名单有更新）。

- `pie_snapshot` 增加 ASC 观测字段：`asc_pawn` / `asc_state`（分别通过实现 `IAbilitySystemInterface` 的 Pawn 与 PlayerState 取到的 ASC 对象路径）、`asc_owner`、`asc_avatar`、`ps_owner`、`has_connection`、`ability_count`、`startup_grant_count`、`callback_bind_count`、`activation_callback_count`、`health` / `max_health` / `stamina` / `max_stamina`、`player_state_path`、`pawn_path`。取 ASC 统一走 `unreal.AbilitySystemLibrary.get_ability_system_component`（内部即 `IAbilitySystemInterface`）。
- 新增 `pie_asc_activate`：在 PIE 服务端对每个 AshenRelay PlayerState 调一次 `ActivateStarterAbilityForTest`，返回激活结果与调用前后回调计数；用于验证“服务端授予一次、委托只绑定一次、每次激活恰好 +1”。新增 `pie_asc_health`（参数 `health`）：在服务端对每个 PlayerState 调 `SetHealthForTest`，用于验证 AttributeSet 的复制与 RepNotify。
- `pie_test_respawn` 扩展为 D01-01 + D01-02 验收：启动双人 PIE 后依次验证基线、Health 100→77 复制、starter 技能激活、client 触发重生、再次激活、server 触发重生、第三次激活；逐世界逐 PlayerId 检查 ASC 实例持久、Owner/Avatar 正确、两个接口指向同一实例、授予/委托不重复、健康值三端一致（重生后仍保持 77，D03 才定义恢复规则）。测试识别并记录了预期差异：ServerOnly 技能的 ability_count 在 owning client 为 1、在 simulated proxy 为 0；simulated proxy 的 PlayerState 没有 Owner 链/连接。
- 实测（`/Game/AshenRelay/Maps/L_ProvingGround`，Play As Client 2 客户端）：`pie_test_pair`、`pie_test_respawn` 均通过；`/Game/AshenRelay/Blueprints` 5 个蓝图编译与 `/Game/AshenRelay` 7 项依赖通过。报告：`Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`、`d01-02-pie_test_pair.json`。日志核对：服务端 `GrantStartupAbilities` 每玩家一次；三端 `BindAbilityCallbacks` 各一次；两次重生各触发一次 `PrepareForRespawn`；客户端 `OnRep_Health` 将 100 更新为 77。

## 2.0.0-beta.12 · 2026-12-18 · 工程搭建辅助（D01 角色初始化）

新增 7 个工具，共 214 个，原生接口数不变。用于把项目自有 Gameplay 类与试炼地图接入编辑器；不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表。

- 世界与类默认值：`world_settings` 读取当前关卡的 GameMode 覆盖；`set_world_game_mode` 设置覆盖（另需 `level_save` 保存）。`bp_class_set` 设置蓝图类默认属性中的类引用（如 `default_pawn_class`、`player_state_class`），值可为 `/Game` 蓝图或 `/Script/Module.Class` 原生类，之后用 `bp_save` 编译保存。`bp_create` 的父类参数新增 `/Script/Module.Class`。
- 资产整理：`asset_move` 移动/重命名普通资产并修复引用（旧路径留重定向器）；`asset_delete` 删除重定向器或明确废弃的资产。World Partition 地图不使用 `asset_move`，仍走 WorldPartitionRenameDuplicateBuilder 命令。
- PIE 重生：`pie_respawn` 在 PIE 中触发 `AshenRespawn`（`source=client` 调 owning client 走 Server RPC，`source=server` 调服务端控制器）；`pie_test_respawn` 自动启停双人 PIE，依次验证 client 触发与 server 触发：Pawn 全部替换、PlayerId/PlayerSlot 不变、三端 authority/autonomous/simulated 与槽位一致、PlayerState 为 AshenRelay 类型。
- 观测与稳定性：`pie_snapshot` 增加 `player_slot`、`player_state`、`pawn_class`；`network_report` 增加三端槽位一致性检查与 State 类输出。`test_dependencies`（`asset_audit`）跳过 `/Game/__ExternalActors__/` 与 `/Game/__ExternalObjects__/` 包，不再把 World Partition 外部 Actor 误报为缺失项目依赖。`editor_call` 请求有效期由 6 s 提到 30 s、主机等待统一 45 s，修复首次 PIE 启动或退出卡住 tick 超过 6 s 时请求被丢弃并报 “Editor unavailable or busy” 的问题。
- 实测（`/Game/AshenRelay/Maps/L_ProvingGround`，Play As Client 2 客户端）：`pie_test_pair` 与 `pie_test_respawn` 均通过；`pie_respawn` 的 client 路径经 Server RPC 到达服务端（AshenRespawn NetMode=3 → ServerAshenRespawn NetMode=1）。`/Game/AshenRelay` 的 `test_dependencies` 7 项、目录内 5 个蓝图依赖与编译检查通过。样例：`Saved/AshenMCP/Reports/d01-01-pair.json`、`d01-01-respawn.json`。另用 `world_settings`、`set_world_game_mode`、`bp_class_set`、`asset_move`、`asset_delete` 完成了本任务的蓝图组装和地图整理。
- 注意：编辑器 Python 调用处在 `FEditorScriptExecutionGuard` 中，直接调用 Server RPC 会被当成本地调用；AshenRelay 的 `AshenRespawn` 已用下一帧定时器规避，`pie_respawn` 依赖这一点。后续工具若要直接从 Python 触发 RPC，需要同样的处理或改用非 RPC 入口。

## 2.0.0-beta.11 · 2026-12-18 · 第八、九、十批合并发布

从 beta.8 直接升级至 beta.11，新增 24 个工具，共 207 个。原生接口从 20 个增至 24 个。三批共用一次构建，beta.9 和 beta.10 没有单独发布。升级需启用 GameplayAbilities、重建 AshenMCPBridge 并重新加载编辑器和 MCP 客户端工具列表。

### 第八批 · GAS 与 GameplayTag（9 个）

- tag_register 写入 Config/DefaultGameplayTags.ini，tag_find 按层级查询。gas_create 创建 GA 或 GE 蓝图，gas_attributes 枚举原生属性集中的 FGameplayAttributeData，gas_component 查看本地 ASC 路径与复制开关。
- gas_cost 为即时效果配置单项消耗，gas_cooldown 设置限时效果和授予标签，gas_bind 绑定两份效果，gas_inspect 回读。用 bp_save 显式编译保存。
- 在 /Game/AshenMCP_Test 中验证 GA_RelayStrike、GE_RelayCost、GE_RelayCooldown 和 BP_RelayASC。引擎测试属性集 Mana 消耗 15，冷却 3 秒，标签 AshenRelay.MCPTest.Cooldown.Strike。验证范围为资产配置，角色授予技能和联网激活仍待接入。

### 第九批 · AI（11 个）

- eqs_grid 和 eqs_inspect 创建、检查 SimpleGrid 与可选距离测试。sense_sight、sense_hearing、sense_inspect 编辑本地 AIPerceptionComponent。用 bp_add_component 添加组件。
- state_copy 保留模板 Schema，state_inspect 返回状态 ID，state_child 新增子状态，state_transition 给无转移的状态添加完成跳转，state_compile 编译，ai_asset_save 保存 StateTree 或 EQS。
- 实测网格半径 700 cm、间距 150 cm，视觉半径 1500 cm、丢失半径 1800 cm、半角 75°，听觉 2000 cm。复制 ST_CombatEnemy 到 ST_RelayCombat，新增 RelayIdle → RelayAttack，编译并保存。运行时寻路、感知触发及任务执行待验证。

### 第十批 · 自动化与性能（4 个）

- test_dependencies 审查直接项目依赖，test_blueprints 编译目录内蓝图，单次目录最多 50 个资产。先 perf_start，等 perf_result.complete 为 true 后，用 perf_budget 检查 P95，或用 test_suite 传入 folder 和 budget_ms 汇总三项。报告写入 Saved/AshenMCP/Reports。沿用最近一次采样，比较前应重新采样。
- /Game/AshenMCP_Test 的 42 个资产依赖和 19 个蓝图编译通过。120 次编辑器 Slate 回调间隔 P95 为 125 ms，超过示例预算 33.33 ms，综合结果失败。此指标受后台节流影响，游戏帧耗时需独立测量。
- 另跑 pie_test_pair 和 pie_test_replication 均通过。BP_K2RelayProbe 的服务器、拥有者和观察者在 10 次扣减中从 100 一致降到 0，退出后恢复原地图。PIE 期间 status 跳过编辑器选择集访问。

## 2.0.0-beta.8 · 2026-12-18 · 补做第六批

新增 21 个工具，合计 183 个。原生桥接接口从 18 个增至 20 个。升级时需要重新构建并加载 AshenMCPBridge。

- 材质图读取和节点创建。使用 mat_graph 查看引脚、来源和输出，mat_expression 创建运算节点，mat_scalar_node、mat_vector_node 和 mat_sample 创建参数和纹理采样节点。
- 材质编辑。mat_link 和 mat_output 连接空闲输入，mat_layout 自动布局，mat_compile 请求编译，mat_status 检查当前平台的编译完成状态与错误。
- Niagara 系统。fx_create 复制项目模板，fx_inspect 返回发射器、内嵌渲染器、可写参数和脚本状态。fx_emitter 和 fx_renderer 控制启用状态。
- Niagara 参数。fx_set 编辑浮点和整数，fx_color 编辑线性颜色，fx_vector 编辑三维向量。参数 ID 以 fx_inspect 返回为准。生成速率、生命周期和速度可编辑范围取决于模板暴露的参数与快速迭代输入。
- 组件与预览。bp_add_component 支持 NiagaraComponent，fx_component 绑定系统，fx_preview 临时预览，fx_compile 请求编译，fx_save 保存就绪的系统。依赖查询沿用 asset_audit。
- 测试资产位于 /Game/AshenMCP_Test，包括 M_RelayRim、NS_RelayImpact、NS_RelayTrail 和 BP_RelayImpact。材质使用 Fresnel、Lerp、Add 和 Multiply 生成自发光。特效基于项目现有模板。
- UE 5.8 编辑器验证。重启后材质图保留 11 个节点，着色器编译完成且错误列表为空。已拦截环路与占用输入。特效测试覆盖发射器、Ribbon 渲染器开关，生命周期 0.45 秒、User.Color 和位置偏移 (0, 0, 8) 的写入读回，蓝图组件编译及临时预览。修复预览到期销毁组件缺少参数的问题。
- 范围限制。无状态发射器可用开关，内部脚本和渲染器编辑仅覆盖可访问的传统发射器。脚本状态按 UE 原值返回，Unknown 表示状态未知。当前验证为编辑器测试，未进行打包或联网战斗测试。

## 2.0.0-beta.7 · 2026-12-18 · 第七批数据配置

新增 12 个工具，合计 162 个。支持 DataTable 建表、空表 JSON 导入与逐行读取，PrimaryDataAsset 蓝图和标量配置，CurveTable 关键帧与插值求值。

## 2.0.0-beta.6 · 2026-12-18 · 第七批输入

新增 14 个工具，合计 150 个。支持 Enhanced Input 动作、上下文、键位映射、触发器、修饰器及配置检查。双客户端 PIE 验证轴转换和蓄力阈值。

## 2.0.0-beta.5 · 第五批

新增 15 个工具，合计 136 个。UMG 支持空白界面、布局样式、控件变量、委托事件、Getter 与诊断。补齐控件 GUID 注册和重复事件复用。

## 2.0.0-beta.4 · 第三、四批合并

新增 13 个动画工具和 6 个 AI 工具，合计 121 个。支持动画状态机、过渡、BlendSpace、Montage、行为树节点、黑板条件及自定义任务、装饰器和服务。未查到 beta.3 单独发布记录。

## 2.0.0-beta.2 · 第二批

高级蓝图图表编辑、函数调用、类型节点、RPC、变量复制与布局。原生桥接 6 个接口，合计 102 个工具。

## 2.0.0-beta.1 · 第一批

搭建 C++ 编辑器桥接插件，提供蓝图图表检查与原生能力探测。

## 1.x 历史版本

| 发布版本 | 主要变化 |
| --- | --- |
| 1.10.0 | 合并第六至八批。AI、行为树和黑板，网络同步、PIE 自动化，性能采样与资源检查。工具从 75 个增至 89 个 |
| 1.7 | 合并第四、五批。动画资源和基础 UMG |
| 1.5 | 合并第二、三批。蓝图组件和基础材质 |
| 1.3.1 | 编辑器脚本热重载 |
| 1.3 | 第一批蓝图节点与关卡操作 |
| 1.2 | 蓝图基础操作 |
| 1.1 | UE 编辑器控制 |
| 1.0 | 本地 MCP 服务与基础通信 |

1.4 和 1.6 随相邻批次合并发布。1.8、1.9 的功能合并记录在 1.10.0。
