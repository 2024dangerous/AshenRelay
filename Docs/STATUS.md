# AshenRelay 当前进度与交接

更新于 2026-12-20。**已发布 v0.2.0 双人完整对局版本**：D09 正式对局（准备/倒计时/战斗/胜负/再战、特殊胜利「余烬同归」、5 秒重生与团灭、掉线宽限与重连、补位、统计）、D02-01 敌人优先锁定、D08-01/02 采集修复，AshenMCP beta.26（238 个工具）。上一发布基线为 v0.1.0（108efa4）。玩法见 [README](../README.md)，规则与限制见 [D09 说明](D09-00-RULES.md)，历史版本见 [展示](DEMO.md) 和 [审查](REVIEW-v0.1.0.md)。

## 下一步

**v0.2.0 双人完整对局版本已发布并推送。** 可用双客户端在试炼场按 R 准备、C 取消、Y 确认再战，或运行 `pie_test_rounds` 和 `pie_test_round_edges`。下一步建议真人双人试玩，再按 [D10 候选路线](ROADMAP.md#d09-d15) 验证独立 DS 下真实断开/重连、平台身份、弱网和打包。D10–D15 仍待确认，不擅自推进。

### 既有测试入口与环境限制

D07 的 `pie_hud`、`pie_frame_stats`、`pie_test_battle` 与 D08 的 `pie_screenshot`、`pie_record`、`pie_test_demo` 已可用（后三者初版需重建 `AshenMCPBridge` 插件并重启编辑器；beta.22 起仅 Python 逻辑改动，采集写入独立 run 子目录且不删除旧素材），双人 PIE 仍是日常联调入口（Play As Client、2 个客户端）。独立 DS 仍用未烘焙模式：`UnrealEditor.exe -server -port=N -AshenD03Probe` + 两个 `-game -d3d11` 客户端（历史脚本示例见 Saved 下本地辅助文件，不入库）。D06 协同破防、D05 敌人/Boss、D03 重生规则与 D04 连段说明见最新交接及此前记录。

D01-03 / D03 的说明与遗留：

- **验收方式**：Launcher 安装版 UE 5.8 不提供 Server target 构建支持（`Server targets are not currently supported from this engine distribution.`，且未安装 `UnrealServer` 库），所以 `AshenRelayServer.Target.cs` 虽已加入、`AshenRelayServer Win64 Development` 本机无法产出可执行文件。实际验收用 Epic 文档的未烘焙 DS 模式：独立 `UnrealEditor.exe <project> <map> -server -port=N` 进程 + 两个独立 `UnrealEditor.exe <project> 127.0.0.1:N -game` 客户端，是真实跨进程网络（DS NetMode=1，客户端 NetMode=3）。**独立 Server 可执行文件/打包仍未在源码版引擎或打包环境验证**；有该环境时应补 `BuildCookRun` 或 Server target 构建复测。
- **D03 补全重生规则（已完成，2026-12-18）**：`PrepareForRespawn` 已按 [评审](ROADMAP.md#d01-02-asc-归属评审) 实现长期技能/剩余冷却保留、死亡/倒地/控制/连招与临时增益清理、生命/体力恢复；冷却、生命、临时状态与死亡用例均通过 PIE 与独立 DS 验收，详见最新交接记录。
- **敌人/Boss 的 Character 自持 ASC**（Minimal 复制）已用于 D05 首个近战敌人，统一接口仍是 `IAbilitySystemInterface`。
- 复制观察：Mixed 下玩家 ASC 的 Owner 链已核对（服务端与 owning client 的 PlayerState Owner=PlayerController 且有连接；simulated proxy 的 PlayerState 无 Owner，符合预期）。属性变更已能在两个客户端触发 RepNotify；**队友视角更新延迟与网络更新频率尚未量化**，留待 D07/复制调优。
- 已知引擎提示：`LogAbilitySystem` 警告未配置 `GameplayCueNotifyPaths` 而回退扫描 `/Game`；等 D03/D04 出现 GameplayCue 资产时再配置。

## 进行中

| 任务 | 负责人 / 会话 | 分支或工作区 | 占用文件、资源与编辑器 | 验收目标 |
| --- | --- | --- | --- | --- |

空表表示没有登记中的任务。只在此表登记占用。交接时更新页首下一步，写明任务号、实际验证与未覆盖项，释放路径和编辑器。

## 交接记录（最新在前）

### 2026-12-20 · v0.2.0 双人完整对局版本发布 · CodeBuddy / release-v0.2.0-20261220

- 按用户授权整理并提交当前全部工作区改动（基线 `v0.1.0` / `108efa4` 之上的 D08-01、D08-02、D02-01、D09-01a、D09-01b–04 与文档）：C++ 正式对局（GameMode/GameState/PlayerController/HUD/Character/Boss）、`Plugins/AshenMCPBridge` 采集生命周期、`Content/Python` 工具、`Tools/AshenMCP`（beta.26，238 个工具）、`README.md`、`Docs/DEMO.md`、`Docs/ROADMAP.md`、`Docs/D09-00-RULES.md`、`Docs/REVIEW-v0.1.0.md`、`Docs/Demo/07_last_ember.png`、`Docs/STATUS.md`。版本定位为 **v0.2.0 双人完整对局版本**（README/DEMO/ROADMAP/D09 规则/STATUS）；提交后打 `v0.2.0` 标签并推送 `main` 与标签到 `origin`。
- 本轮发布整理只改文档，无新增功能改动，沿用 Codex 的最终构建与实测证据：`AshenRelayEditor Win64 Development` 构建与编辑器加载；`initialize`/`tools/list` 核实 beta.26、238 工具；单进程双客户端 PIE 12 项通过（含 `pie_test_rounds`、`pie_test_round_edges` 与 pair/respawn/lock/actions/combo/enemy/boss/break 回归）；蓝图 5、依赖 7 通过；正式三局（客户端等效输入，无调试生成/传送/注入/补血）、三客户端旁观、取消/团灭/同帧「余烬同归」/掉线宽限/补位/再战清理边界通过（详见上一条 D09-01b–04 记录）。发布前核对 `git diff --check`、改动 Python 文件 `py_compile`、`UnrealEditor` 进程为 0；未重跑编辑器/PIE。
- 仍遗留（不阻塞本版本）：真实跨进程断线/重连与独立 DS 复跑、弱网、打包/`AshenRelayServer`、真人键鼠与音频、更多分辨率/DPI HUD；D10–D15 未确认。
- 资源：无编辑器/PIE/构建占用；进行中登记已清空。本地报告、脚本与构建产物保存在 `Saved/` 不入库。

### 2026-12-20 · D09-01b 至 D09-04 正式对局与集成 · Codex / 01a28f11-match

- main 108efa4 上保留全部原有改动。Source/AshenRelay 下 GameMode、GameState 负责局号与阶段复制、准入、3 秒倒计时、唯一 Boss、帧尾胜负、10 秒保留及再战清场。PlayerController 绑定 R/C/Y，通过可靠 RPC 提交局号与操作。服务端取发送者槽位校验。统计、准备与再战标志存于复制的 GameState.Seats，原 PlayerState/ASC 跨重连保留。Boss 上报实扣伤害和破防，Character 补死亡重绑、调试隔离与 PIE 接近输入。HUD 显示阶段、倒计时、重连、结算与统计。规则细节、选择和局限见 [D09-00-RULES.md](D09-00-RULES.md)。
- Content/Python 下 ashen_commands、ashen_editor、init_unreal 和 Tools/AshenMCP 下 server、diagnostics 新增正式请求与边界测试，工具 ROADMAP、CHANGELOG 已同步。README、Docs/ROADMAP、DEMO 和本页已更新。[余烬同归截图](Demo/07_last_ember.png) 来自最终构建的同帧伤害注入，已目视核对。
- UE 5.8 AshenRelayEditor Win64 Development -NoUBA 构建成功，确认编辑器加载本工程游戏与桥接 DLL。AshenMCP initialize/tools/list 核实 beta.26、238 工具。L_ProvingGround，单进程 Play As Client × 2，限 60 FPS。最终 12 项通过，8 项原有玩法测试 pair、respawn、lock、actions、combo、enemy、boss、break，另有 battle、demo、rounds、round_edges（均为 pie_test_ 前缀）。蓝图 5、依赖 7 通过。单截图与序列注册后立即退出 PIE 两次，日志确认残留处理器均为 0。
- 正式连续三局通过，客户端等效输入，无调试生成、传送、注入伤害或补血。第一、三局均胜利，各场伤害 135+105，双方各贡献一次，1 号触发破防。第二局两人不躲避，各死亡一次后团灭。核对首次取消、重复准备、单方重复再战、旧局请求、再战清理和三端统计。三客户端另测，第三人无战斗角色、准备及再战无效，四世界均收到特殊胜利并进入下一局。
- 边界用例单独模拟离开、同身份返回、死亡时重连保留原重生时刻、准备阶段补位、战斗中锁席、超时判负（约 10.28 秒含轮询）、同帧互杀和结算锁存。没有断开真实网络连接。未测真人实体键鼠、非默认人数、跨进程重连、弱网、打包、更多 DPI。关键证据已写在本页，原机报告 Saved/AshenMCP/Reports/d09final-*、d09a-match-final3-* 与 d09a-final-test_*。已停止 PIE、地图恢复、脏资源为空、关闭本轮编辑器并释放占用。未提交或推送。

### 2026-12-20 · D09-01a 服务端准入与准备阶段 · Codex / 01a28f11-lobby

- main 108efa4 工作区保留前序改动。Source/AshenRelay 下 GameMode 在 Super::PostLogin 前限额分配，超额调用 StartSpectatingOnly，RestartPlayer 和 RespawnPlayer 均拒绝旁观者。GameState 复制 Lobby 容量、人数与阶段。HUD 对无槽位客户端绘制 Spectating。5 秒自动重生沿用服务端计时器。同步 README、DEMO、ROADMAP 与 D09 规则实施状态。
- Content/Python 的 ashen_commands、ashen_editor、init_unreal 与 Tools/AshenMCP 的 server、diagnostics、ROADMAP、CHANGELOG 更新。新增 pie_lobby，按 PlayerState 核对身份和战斗角色。initialize、tools/list 核对 beta.25 和 234 个工具。
- UBT AshenRelayEditor Win64 Development -NoUBA 构建成功，检查 UE 进程加载本工程游戏与桥接 DLL。单进程 Play As Client，1 人两个世界等待，2 人三个世界准备，3 人四个世界均为准备，ID 对应槽位 0/1/-1，第三人无战斗 Pawn。三端 HUD 玩家行数 2，局部槽位 0/1/-1。手动重生后第三人仍无 Pawn，槽位 2 攻击探针找不到拥有者。击倒 0 号，约 4 秒四世界生命为 0，约 5.7 秒均恢复 100，服务端日志间隔 4.992 秒。
- 双人 pie_test_pair、pie_test_lock、pie_test_battle（连续两场）通过。pie_test_respawn 首跑因 5 秒技能冷却已自然结束而不符合原 3 秒重生断言，改测死亡中冷却和重生时到期，保留手动重生剩余冷却检查，重跑 0 issues。证据 Saved/AshenMCP/Reports/d09a-*，复测步骤见工具 CHANGELOG。
- 未验证非默认容量、真实掉线、旁观镜头目视、独立 DS 与弱网。当前登出尚无保留机制，准备请求、正式开战及结算未实现。已停止 PIE，地图恢复 L_ProvingGround，脏资源为空，编辑器关闭，释放全部占用。未提交、未推送。

### 2026-12-20 · D02-01 敌人优先锁定实现 / D09-00 用户确认 · CodeBuddy / d02-01-20261220

- 基线 `108efa4`（tag `v0.1.0`，main 工作区），保留 Codex 未提交整理与其他未提交改动；未提交或推送。本条取代下方同为 `d02-01-20261220` / `d09-00-20261220` 两条开工前记录（其中“待确认/未实现”只代表当时状态）。
- 用户确认（2026-12-20）：Q1-C 第三人旁观且规则可扩展（`MaxCombatants=2` 可配置）；Q2-A 单人保留重生、改为 5 秒，全员同时死亡立即团灭判负；Q3-A 同帧胜利优先并新增特殊胜利结局「余烬同归」（`Result=Victory` + `LastEmber`，`bSpecialVictory`）；Q4-B 掉线保留槽位与状态 10 秒供重连，超时按 A 判负；Q5-B 只在等待/准备阶段允许补位、对局中锁定槽位；Q6-A 双方确认再战并清场；Q7-B 服务端累计并复制每槽位统计（DamageDealt/BreakContributions/BreakTriggers/Deaths），结算只读展示；Q8-A 调试入口与正式流程严格分离；D02-01 选 A 且无敌人时回退队友。规则定稿于 `Docs/D09-00-RULES.md`；`Docs/ROADMAP.md` 同步：D09 段标为已确认、决策记录 D02-01“已确认并实现”、D09-00“已确认”。仅文档，未改 D09 玩法代码。
- D02-01 实现：`Source/AshenRelay/AshenRelayCharacter.cpp` 的 `CycleLock` 把范围内候选分为 `EnemyCandidates`（非玩家 `Lockable` Pawn：敌人/探针靶）与 `TeammateCandidates`（存活且有 `AAshenRelayPlayerState` 的队友）；存在敌人候选时只在其中按距离升序循环，否则回退队友。仍只改本地 `CameraBoom`，不复制、不影响命中。`QueuePieAction` 新增夹具动作：`target`（前方 135 cm，要求当前无目标）与 `target_side`（前方 135 cm + 右 450 cm，要求当前恰有 1 个目标），用于构造双靶顺序。
- 工具/测试：`Content/Python/ashen_editor.py` 的 `pie_action` 玩家行增加 `pawn` 字段，权威动作白名单补入 `target_side`（此前遗漏导致 `target_side` 被 `BP_AshenRelayCharacter_C_0` 拒绝）；`Content/Python/ashen_commands.py` 动作枚举与描述加入 `target_side`；`Tools/AshenMCP/diagnostics.py` 重写 `test_actions` 锁定断言（无 Lockable 时锁存活队友；单目标循环停留原目标；补位靶生成）并新增 `pie_test_lock`；`Tools/AshenMCP/server.py` 注册 `pie_test_lock`，版本 **2.0.0-beta.24**、**233 工具**（`initialize`/`tools/list` 已核对，enum 含 `target_side`）；`Tools/AshenMCP/CHANGELOG.md`、`ROADMAP.md` 同步。
- 构建：本机 UBT/UBA 仍以 `Exited with error code 5` 无诊断失败（环境问题）；沿用单文件/模块编译 + `link.exe`：重编 `Module.AshenRelay.cpp.obj` 后重新链接 `Binaries/Win64/UnrealEditor-AshenRelay.dll`（01:31:44）；D08-02 桥接 DLL 已于 00:51:29 重建并加载。
- 实测（真实编辑器，`/Game/AshenRelay/Maps/L_ProvingGround`，`PlayNetMode=PIE_Client`、`PlayNumberOfClients=2`、单进程、`-d3d11 -NoLiveCoding -AshenAllowManualRespawn`）：
  - `pie_test_lock` passed=true、0 issues（7.5 s，`Saved/AshenMCP/Reports/d02-01-pie_test_lock.json`）：近约 447 cm 的队友与两个约 470 cm 的 `Lockable` 靶并存时，无敌人可回退锁定队友 `BP_AshenRelayCharacter_C_1`（镜头 yaw 0→162.2，控制旋转保持 0）；双靶存在时跳过更近队友，依次锁定 `AshenRelayProbeTarget_0` → 循环 `AshenRelayProbeTarget_1` → 环绕回 `Target_0`（3.2°），解除后无锁定；另一客户端镜头未变。
  - 回归：`pie_test_actions` passed=true、0 issues（21.4 s，`Saved/AshenMCP/Reports/d02-01-reg-pie_test_actions.json`）；`pie_test_enemy` passed=true、0 issues（19.2 s，`Saved/AshenMCP/Reports/d02-01-reg-pie_test_enemy.json`）。
  - 收尾：`stop` 后 `playing=false`、地图恢复、`dirty_packages` 为空；日志无 Fatal/Ensure/Error；验证编辑器（PID 39588）已关闭，无残留 `UnrealEditor`；改动 Python 文件 `py_compile` 通过，`git diff --check` 通过。
- 未覆盖/遗留：真实敌人与更近队友同场的优先级只由“双探针靶 + 更近队友”证明（真实敌人锁定与死亡清空由 `pie_test_enemy` 覆盖）；目标离场/无敌人时自动释放未单独断言；弱网/独立 DS 未测。D09-01–04 未实施，按已确认的 `Docs/D09-00-RULES.md` 待用户另行授权开工，届时需补断线/重连探针或独立 DS 验证。
- 资源：无进行中登记；PIE、构建、MCP 队列与编辑器占用均已释放。本地脚本、报告与构建产物不入库。下一步：等用户审查 D02-01 实现与「余烬同归」特殊胜利结局的文案/标识，授权后实施 D09-01。

### 2026-12-20 · D02-01 锁定候选与镜头隔离现状 · CodeBuddy / d02-01-20261220

- 基线 `108efa4`（tag `v0.1.0`，main 工作区），保留 Codex 未提交的路线/进度整理与其他未提交改动。只读核对，未改玩法、C++、测试或工具；改动路径：`Docs/STATUS.md` 本页（`Docs/ROADMAP.md` 决策记录追加一条待确认提案）。未构建、未跑 PIE（无代码改动；D09-01 已把编辑器的 PIE 配置用于三客户端观察，之后已关闭）。
- 现状（`Source/AshenRelay/AshenRelayCharacter.cpp`）：`IsLockCandidate`（390–399 行）接受任意有效、非自身、未销毁、2000 cm 内的 Pawn；带 `AAshenRelayPlayerState` 的候选（玩家）只要求 `!IsDead()`，因此**存活队友是锁定候选**；其他 Pawn（`AAshenRelayEnemy`、`AAshenRelayProbeTarget`）要求 `ActorHasTag("Lockable")`，敌人死亡时移除该标签（`AshenRelayEnemy.cpp:143`）。`ToggleLock`（583–593 行）已锁定则释放，否则调用 `CycleLock`；`CycleLock`（595–634 行）收集全部候选，按与本地玩家的平方距离升序排序（并列按 `GetUniqueID()`），从当前锁定目标的下一个循环选择（无当前目标或未锁定时从最近者开始），所以**队友比所有敌人/靶子更近时会先锁定队友**，`Tab` 循环也会经过队友。锁定只改本地 `CameraBoom` 朝向（`CameraTick` 738–761 行朝目标插值，不改变移动输入基与网络控制旋转）；释放恢复保存的 Boom 旋转与 `bUsePawnControlRotation`；目标死亡/失效、本地死亡或非本地控制时自动 `ReleaseCameraLock`；死亡/重生流程（102、165 行）也会释放。锁定与镜头只在拥有者客户端本地生效，不复制、不影响服务端命中判定。
- 现有测试（`Tools/AshenMCP/diagnostics.py`）：`_enemy_checks`（88–102 行）锁定敌人，并在敌人死亡后核对 `lock` 清空且无死后命中；`test_actions` 普攻路径（589–606 行）依次 `lock`、`cycle`、`unlock`，生成一个 `target` 探针靶（约 135 cm 前方，`Lockable`），校验 `lock` 后拥有者已锁、`cycle` 后目标变化且本地镜头 yaw 变化 ≥2°、`unlock` 后清空、非拥有者无 `lock` 且拥有者控制旋转与其他客户端镜头不变。现有用例依赖“探针靶 + 队友”循环（队友通常远于靶子，`cycle` 切到队友并转动镜头），未覆盖“近处队友 + 多个敌人/靶子”的优先级、目标离场/死亡后的重选顺序与无候选时的行为。v0.1.0 审查记录该用例在 8 项回归中通过；本轮只读核对未重跑。
- 策略对比（待用户确认，未改默认玩法）：
  - **A 敌人优先（建议，待确认）**：范围内有合法敌人/`Lockable` 非玩家候选时只在其中按现有距离顺序循环；队友仅在无敌人时作为回退候选（或需修饰键才纳入）。优点：战斗中首次锁定与切换不会先绑到队友，镜头不会因队友更近而转向非威胁；缺点：战斗中不能再用锁定把镜头对准队友。需明确“锁定中敌人全部死亡/离场时自动释放还是回退队友”，建议释放镜头并清空，避免战斗中突然锁定队友。对现有测试的影响：`test_actions` 的 `lock/cycle/unlock` 需改为放置两个 `Lockable` 靶/敌人验证顺序，并断言近处队友被跳过、无敌人时可回退；`_enemy_checks` 的敌人锁定/死亡清空与“只改本地镜头、非拥有者不变”的隔离断言保留。
  - **B 保留队友锁定（现状不变）**：不改 `IsLockCandidate`/`CycleLock`，现有测试不动。优点：零改动，可把镜头对准队友；缺点：近处队友抢锁、切换穿过队友，战斗中可能先锁队友转向队友，需要玩法/手感接受。
- 建议：选 A（敌人优先；目标死亡/离场/无敌人时释放），实施时补“近处队友 + 多个敌人、目标死亡/离场、无敌人、切换目标、仅本地镜头改变”的验收；若用户希望保留队友锁定，可考虑独立按键/修饰键。本轮未实现、未新增测试。
- 资源：只读分析，无编辑器/PIE/MCP/构建占用（三客户端验证用编辑器已由 D09-01 关闭，无残留 `UnrealEditor`）。未提交或推送。**（后续：用户已确认选 A 并实现，最新结果见上方“D02-01 敌人优先锁定实现 / D09-00 用户确认”。）**

### 2026-12-20 · D09-00 正式对局规则提案 · CodeBuddy / d09-00-20261220

- 基线 `108efa4`，保留 Codex 未提交整理与其他未提交改动。改动路径：新增 `Docs/D09-00-RULES.md`（提案，不实现），`Docs/ROADMAP.md`（D09 段补充提案链接；决策记录追加两条“待确认”提案），`Docs/STATUS.md` 本页。未改源码、工具、资产或地图，无构建/PIE 占用。
- 内容：现状基线（引擎 `BaseGame.ini` `MaxPlayers=16` 且项目未覆盖、第三人可加入并获槽位 2；单人 3 s 自动重生、无团灭/局状态；GameState 仅有玩家列表与帧耗时窗口；HUD 单队友面板漏第三人；破防为任意两名不同玩家；`-AshenBoss`/`-AshenEncounter`/`AshenBoss` 为调试入口）；8 项待确认决策 Q1–Q8（参战人数上限与第三人、团灭定义与局内死亡重生、同帧击杀/团灭优先级、对局中掉线处理、退出补位/重连槽位、再战方式与清理范围、个人统计、调试入口隔离），每项含选项、建议与影响；建议状态机（`WaitingForPlayers` → `Preparing` → `Countdown` → `InCombat` → `Victory`/`Defeat` → 再战）及转换/复制字段/清理；同帧帧尾裁定顺序（建议 Victory 优先：先看 Boss 死亡再看全员死亡，每局只结算一次并锁存结果）；接口归属（GameMode/GameState/PlayerState/PlayerController/HUD）；再战清理清单与验收矩阵；文末 7 个需用户回答的问题。
- 待确认：全部为提案；未开始 D09-01 正式流程实现，未改默认重生/人数/HUD/锁定规则；需用户先确认 Q1–Q8。**（后续：Q1–Q8 已由用户确认并定稿于 `Docs/D09-00-RULES.md`，见上方最新记录；实现尚未开始。）**

### 2026-12-20 · D09-01 三客户端加入、槽位、HUD 与破防观察 · CodeBuddy / d09-01-20261220

- 基线 `108efa4`，保留其余未提交改动。改动路径：`Content/Python/ashen_commands.py`（`pie_action` 的 `slot` schema 上限由 1 扩到 2，仅编辑器 PIE 探针参数，用于操作第三槽位；描述与工具文档同步到 beta.23）、`Docs/STATUS.md` 本页；无 C++、玩法、准入、HUD 或破防改动，无需重新构建（本轮编辑器加载的新桥接 DLL 是 D08-02 产物）。
- 条件：真实编辑器 UE 5.8，`/Game/AshenRelay/Maps/L_ProvingGround`，`PlayNetMode=PIE_Client`、`PlayNumberOfClients=3`、`RunUnderOneProcess=True`、`t.MaxFPS 60`、`-NoLiveCoding -AshenAllowManualRespawn`；验证后用 `stop` 结束，`playing=false`、地图恢复、`dirty_packages` 为空。本地脚本/报告 `Saved/AshenMCP/d09_01_hud_break.py`、`d09_01_hud_teammate_map.py` 与 `Saved/AshenMCP/Reports/d09-01-*.json`（不入库）。
- 引擎与服务端准入/槽位：`play` 后 3 个客户端全部 `LogNet: Join succeeded`（无拒绝/满员日志），世界为服务端 `UEDPIE_0` + 客户端 `UEDPIE_1/2/3`；`PostLogin` 依次分配 `PlayerSlot=0/1/2`（服务端 `PlayerArray.Num()` 3）；每个世界复制 3 个玩家槽位 `[0,1,2]` 与 3 个 Pawn，各客户端本地槽位分别为 0/1/2（自主代理），其余为模拟代理；槽位 1、2 的服务端与各端位置一致。项目 `Config/` 未覆盖 `MaxPlayers`（引擎默认 16），当前服务端**没有 2 人上限**。
- HUD（`pie_hud`）：3 个客户端世界各有 1 个 `AshenRelayHUD`，`player_rows=3`、`local_slot` 与各客户端一致、`draw_count` 持续增长；但单个 `Teammate*` 面板只显示迭代序第一个其他 PlayerState。逐个击倒实测（`d09-01-hud-teammate-map.json`）：击倒槽位 0 时本地 1/2 均 `teammate_dead=true, teammate_health=0`；击倒槽位 1 时仅本地 0 显示队友死亡（本地 2 仍 `teammate_dead=false/100`）；击倒槽位 2 时本地 0/1 均仍 `teammate_dead=false/100`（本地 2 自身 `local_dead=true`）。即 3 人局中槽位 2 的状态不会出现在任何其他玩家的队友面板上，其他玩家的面板信息不完整。
- 重生与破防（`d09-01-hud-break.json` 17 项检查通过）：`pie_respawn {"source":"server"}` 后三端 3 名玩家均恢复 `hp=100`、`dead=false`，HUD `local_dead/teammate_dead=false`、`player_rows=3`。`pie_action boss` 由槽位 1 的服务端权威发起后，Boss 生成在槽位 1 前方 150 cm，槽位 2 被站位探针放到 Boss 后方 180 cm，槽位 0 在约 595 cm 外；Quake 预警（半径 300、240 HP、focus=槽位 1、四世界一致）期间槽位 1 命中 → `hp=220, break_progress=1, break_count=0` 未触发；槽位 2（第三人）再命中 → `action=Broken, hp=200, break_progress=0, break_count=1, break_interrupted=0, landed=0, broken_seconds>0`，所有玩家 100/100，3 个客户端 HUD 同步 `boss_broken=true, boss_break_count=1`。证明第三人可计入破防贡献，规则仍为任意两名不同玩家触发（不会累计到 3）。
- 未覆盖/局限：单进程 PIE 没有断开单个客户端或重连的探针（MCP 232 个工具中无控制台/踢出/断开入口，本轮未增加 C++ 探针），**原玩家退出、槽位释放/补位、重连未实测**；按源码 `Logout` 清理待重生计时器、引擎从 `PlayerArray` 移除 PlayerState 后 `FindFreePlayerSlot` 复用最低空槽，仅为静态推演，留待 D09 实现配套探针或独立 DS 进程断开验证。三客户端仅验证加入/槽位/单人重生/破防成功；未测第三人被拒（当前不拒绝）、团灭、同帧结算、准备/倒计时/再战、弱网与复杂地形。不改玩法边界，策略全部列为 D09-00 待确认。
- 资源：3 客户端验证编辑器（PID 29232）在 `playing=false`、无脏包后已关闭，无残留 `UnrealEditor`；PIE 与 MCP 队列占用已释放；本地脚本/报告保留在 Saved 下未删除。未提交或推送。

### 2026-12-20 · D08-02 采集回调生命周期 · CodeBuddy / d08-02-20261220

- 基线 `108efa4`（tag `v0.1.0`，main 工作区），保留 Codex 未提交整理。改动路径：`Plugins/AshenMCPBridge/Source/AshenMCPBridge/Private/AshenBridgeLibrary.cpp`（重写采集生命周期，新增 `FAshenMCPBridgeModule`）、`Content/Python/ashen_editor.py`（新增 `capture_exit_test(action)` 与 `pie_test_capture` 分派）、`Content/Python/ashen_commands.py`（新增 `pie_test_capture` 命令；`pie_action` 槽位扩到 0–2 见 D09-01）、`Content/Python/init_unreal.py`（PIE 放行 `pie_test_capture`）、`Tools/AshenMCP/server.py`（beta.23，232 工具）、`Tools/AshenMCP/ROADMAP.md`、`Tools/AshenMCP/CHANGELOG.md`、`Docs/STATUS.md`。无玩法/资产/地图改动。
- 实现（`AshenMCPBridge`）：采集请求状态显式追踪为活动队列与待解绑队列；模块 `StartupModule` 用 `FWorldDelegates::OnWorldCleanup.AddLambda` 绑定世界清理（`ShutdownModule` 移除并释放全部采集）。`HandleWorldCleanup` 同步释放该世界的活动采集（`release Reason=world_cleanup`，直接移除视口回调）并取消该世界的待解绑 ticker；正常完成/已渲染的采集先标记非活动，再经 `FTSTicker` 延后一帧解绑，ticker 句柄记录在请求状态中，世界清理/模块关闭时取消 ticker 并安全解绑（`unbind Reason=world_cleanup|deferred|module_shutdown`）。视口回调先校验世界未销毁且 `GameViewportClient->GetGameViewport()` 仍等于目标视口，不符则 `release Reason=world_or_viewport_invalid`。每次 register/release/unbind 输出 `[AshenCapture] Event=... Kind=screenshot|sequence Reason=... ActiveRequests= ActiveSequences= PendingUnbinds= BoundHandlers=` 日志。`CaptureViewport`/`CaptureViewportSequence` 返回约定不变。`pie_test_capture`（仅 PIE 开发验收）：对第一个本地客户端注册截图或 240 帧/0.04 s 序列（写入 `Saved/AshenMCP/CaptureLifecycle/<stamp>-<8hex>/`），随后立即 `editor_request_end_play()` 并返回 `exit_requested=true`。
- 构建：`Build.bat AshenRelayEditor Win64 Development -Project=... -WaitMutex -NoHotReloadFromIDE -MaxParallelActions=6 -NoUBA` 首次因 `FWorldDelegates::OnWorldCleanup()` 误当函数调用报 C2064（已按引擎头文件 `static FWorldCleanupEvent OnWorldCleanup` 改为直接访问）；修正后 UBT 在 UBA 执行器下对 `cl.exe`（首次）与 `link.exe`（第二次）报 `Exited with error code 5` 且无诊断。按 UBT 生成的 `.obj.rsp` 在 `F:/Epic/UE_5.8/Engine/Source` 下手动 `cl.exe` 编译（exit 0）与 `link.exe @...dll.rsp` 链接（exit 0）成功，`UnrealEditor-AshenMCPBridge.dll` 更新为 00:51:29（359424 字节）；编辑器载入该 DLL 并输出 `[AshenCapture] Event=module_start`。日志存 `Saved/AshenMCP/Reports/d08-02-ubt*.log`（本地不入库）。
- 实测（真实编辑器，双客户端单进程 PIE，`L_ProvingGround`，`Play As Client×2`、`RunUnderOneProcess`、`t.MaxFPS 60`、`-NoLiveCoding -AshenAllowManualRespawn`；本地脚本 `Saved/AshenMCP/d08_02_lifecycle_test.py`，报告 `Saved/AshenMCP/Reports/d08-02-lifecycle.json`，77 项检查全部通过）：
  - A 正常完成：截图 slot0 → `WindowsEditor/20261220-005406-78be1ede/d0802_08ad60_shot_slot0.png`（PNG 可读），序列 slot1 → `Sequence/d0802_08ad60_rec/20261220-005406-0e87f441/` 8 帧（0.06 s）可读；事件 `register screenshot → release rendered（PendingUnbinds=1）→ unbind deferred`，`register sequence → release completed → unbind deferred`，PIE 仍继续运行。
  - B `pie_test_capture screenshot`：请求后 0.23 s 结束 PIE；截图在退出前完成渲染（`release rendered`），随后待解绑被 `OnWorldCleanup` 取消并以 `unbind world_cleanup` 收尾；目录 `CaptureLifecycle/20261220-005408-8767824b/exit_slot0.png`，退出稳定后无新增/变化文件，末行计数归零。
  - C `pie_test_capture sequence`（240 帧）：0.22 s 结束 PIE，仅 1 帧落盘（未录满），`release sequence world_cleanup` 同步解绑并计数归零；目录 `CaptureLifecycle/20261220-005413-c39e85e7/`，退出后 1 s 内文件数与大小不变。
  - D 重新进入 PIE（模块未重启、无重复 `module_start`、进入前无残留回调）→ `pie_record` slot0 200 帧（0.05 s）后立即 `stop`：0.3 s 结束，5 帧，`release sequence world_cleanup`，退出后无新写入；目录 `Sequence/d0802_4070b1_stop/20261220-005419-52a7759b/`。
  - 全程 `module_start` 仅 1 次、`module_shutdown` 0 次，每次采集末行 `ActiveRequests=0 ActiveSequences=0 PendingUnbinds=0 BoundHandlers=0`；旧 `Saved/Screenshots` 与 `CaptureLifecycle` 文件哈希均未变化，仅新增本轮 14 个截图/序列文件和 2 个 CaptureLifecycle 目录文件；日志 Fatal/Ensure/`LogAshenMCPBridge: Error`/`LogAshenRelay: Error` 0 条。
  - 回归：`pie_test_demo` passed=true、0 issues（run `demo_20261220-005427-d3e905`，6 张截图 + 76 帧、requested=180，序列在演示 `stop` 时由 `release world_cleanup` 结束于 FrameIndex=76；20 条采集事件最终计数归零）；报告 `Saved/AshenMCP/Reports/d08-02-reg-pie_test_demo.json`（本地）。结束后 `playing=false`、地图恢复、`dirty_packages` 为空。MCP `initialize`/`tools/list` 实测 `ashenrelay 2.0.0-beta.23`、232 工具（含 `pie_test_capture`），修改的 Python 文件 `py_compile` 通过。
- 未覆盖/备注：模块卸载（`ShutdownModule` 热卸载/安全解绑关闭路径）未在真实编辑器触发；错误地图/脏资源等前置未在本轮重复（D08-01 已覆盖）；无玩法/C++ 游戏逻辑改动，未重跑 `pie_test_battle` 等玩法专项；未重录 `Docs/Demo/` 素材；未验证独立 DS/打包；本机 UBT 仍受 UBA `cl/link.exe` 退出码 5 影响，需手动按 `.rsp` 编译链接（根因未确认）。
- 资源：D08-02 验证编辑器（PID 13296）在 `playing=false`、无脏包后关闭；D09-01 用 3 客户端编辑器（PID 29232）关闭后无残留 `UnrealEditor`；PIE、编译与 MCP 队列占用已释放。本地脚本、报告、`Saved/Screenshots` 下新 run 目录与 `Saved/AshenMCP/CaptureLifecycle/` 保留未删除、不入库。未提交或推送。

### 2026-12-20 · D08-01 采集不再误删旧素材 · CodeBuddy / d08-01-20261220

- 基线 `108efa4`（tag `v0.1.0`，main 工作区），保留 Codex 未提交的 `Docs/ROADMAP.md`、`Docs/REVIEW-v0.1.0.md` 与本页整理。改动路径：`Content/Python/ashen_editor.py`（`pie_screenshot`/`record_pie` 新增可选 `run`；新增 `_capture_base`/`_new_capture_run`/`_local_pie_clients`；先校验目标客户端再分配输出目录；不再 `unlink` 或覆盖已有文件）、`Content/Python/ashen_commands.py`（`pie_screenshot`/`pie_record` 描述与 `run` schema）、`Tools/AshenMCP/diagnostics.py`（`test_demo` 可注入 `root` 便于隔离测试；先校验环境再分配唯一 run；截图/序列路径与帧数引用本次实际目录；报告增加 `run`、`screenshots_directory`、`sequence.run`、`sequence.requested`，保留 `count` 为本次实际落盘帧数）、`Tools/AshenMCP/server.py`（beta.22，仍 231 个工具，更新 `pie_test_demo` 描述）、`Tools/AshenMCP/ROADMAP.md`、`Tools/AshenMCP/CHANGELOG.md`、`Docs/DEMO.md`、`README.md`、`Docs/STATUS.md`。无 C++/插件/资产/地图改动，无需构建；仅 Python 工具改动，编辑器刷新脚本后生效。
- 行为：`pie_screenshot` 写 `Saved/Screenshots/WindowsEditor/<run>/<name>_slot<N>.png`（未给 `name` 时为 `AshenRelay_<index>_slot<N>.png`）；未指定 `run` 每次调用分配唯一目录，显式 `run` 可将多次截图归组到同一目录，但同名文件已存在时报错。`pie_record` 写 `Saved/Screenshots/Sequence/<name>/<run>/<name>_%04d.png`；未指定 `run` 自动分配唯一目录，显式 `run` 已存在时报错，桥接返回 0 时移除本次新建空目录；确认目标前不再触碰任何旧文件。`pie_test_demo` 先校验 `playing=false`、地图为 `L_ProvingGround`、`dirty_packages` 为空，再分配 `run` 并传给本次截图/序列；旧平铺 `WindowsEditor/demo_*.png` 与 `Sequence/battle/battle_*.png` 保持原样且不计入新报告。
- 实际验证（均真实运行，不是静态检查）：
  - 隔离目录单测：`Saved/AshenMCP/d08_01_isolated_test.py`（本地辅助不入库）→ `Saved/AshenMCP/Reports/d08-01-isolated.json`，23 项通过。隔离目录预置旧 `demo_baseline_slot0/1.png`、`battle_0000/0001.png` 等同名素材；覆盖 `ashen_editor` 在 PIE 无目标/缺 slot、桥接返回 0、非法 run、显式截图/序列冲突时的报错且旧目录树不变；`test_demo` 在 `playing=true`、错误地图、脏包下的前置拒绝且旧文件哈希不变；截图/录制目标不存在时 `passed=false` 且旧文件不变；连续两次成功采集各得独立目录，报告路径与各自目录帧数（桩写入 7/8 帧、请求 180）一致。
  - 真实编辑器（UE 5.8 既有 `UnrealEditor-AshenRelay.dll`，双客户端单进程 PIE，`L_ProvingGround`，Play As Client×2，`RunUnderOneProcess`，`t.MaxFPS 60`，`-NoLiveCoding -AshenAllowManualRespawn`）：采集前对 `Saved/Screenshots` 的 97 个文件取哈希（`d08-01-real-before.json`）。
    - PIE 未运行：`pie_record` slot0（有无显式 run 各一次）与 `pie_screenshot` slot0（有无显式 run 各一次）均报 `No local PIE client found ...`，97 个文件与目录树不变（`d08-01-real-inactive.json`）。
    - `pie_test_demo` 连续两次：均 `passed=true`、0 issues、12.8/12.7 s；run `demo_20261220-003605-13bf61` 与 `demo_20261220-003625-b4b3f2`，各 6 张截图 + 76 帧（`requested=180`、`count=76`、`first=battle_0000.png`、`last=battle_0075.png`），PIL 校验截图与序列 PNG 可独立打开；首轮后旧 97 个文件哈希全不变，第二轮后此前 179 个文件（含首轮 82 个）哈希全不变，每轮仅新增本 run 的 82 个文件；每轮结束 `playing=false`、地图恢复 `L_ProvingGround`、`dirty_packages` 为空（`d08-01-real-run1.json`、`d08-01-real-run2.json`）。
    - PIE 运行中（手动 `play` 等三世界就绪）：对已有 run 调用 `pie_record`/`pie_screenshot` 显式 `run` 分别报 `Capture run directory already exists`/`Screenshot file already exists`，目录树不变；`pie_test_demo` 报 `Requires clean L_ProvingGround and inactive PIE`，目录树不变；不带 `run` 的 `pie_screenshot` slot0 → `WindowsEditor/20261220-003654-5ffd0037/AshenRelay_0000_slot0.png`、slot1 `name=demo_manual` → `WindowsEditor/20261220-003655-4a727bfe/demo_manual_slot1.png`、`pie_record` slot1 `frames=3` → `Sequence/battle/20261220-003655-7b153035/battle_0000..0002.png` 均成功落盘，旧文件 0 变化、仅新增 5 个文件，结束后 `stop` 恢复地图且无脏包（`d08-01-real-active.json`）。
  - MCP `initialize`/`tools/list` 实测 `ashenrelay 2.0.0-beta.22`、231 工具，`pie_screenshot`/`pie_record` schema 含 `run`；4 个改动 Python 文件 `py_compile` 通过；`git diff --check` 通过。编辑器日志 Fatal/Ensure/Error 0 条（保留启动期已知 13 条 `LogAutomationTest: Condition failed`，无 `LogAshenRelay: Error`）；验证用编辑器已关闭且无残留 `UnrealEditor`。
- 未覆盖/备注：错误地图与脏资源前置条件仅在隔离桩单测触发，未在真实编辑器切换地图或制造脏包；真实单客户端 PIE 下的缺 slot 目标未单独跑（由 PIE 未运行目标缺失与隔离单测覆盖）；D08-02 录制回调清理未改；本轮未重跑 `pie_test_battle` 等玩法专项（无 C++/玩法改动）；未重录或替换 `Docs/Demo/` 媒体。新采集目录 `Saved/Screenshots/WindowsEditor/<run>/`、`Saved/Screenshots/Sequence/battle/<run>/` 与本地报告/辅助脚本留在 Saved 下不入库、未删除。未提交或推送。
- 资源：PIE、MCP 队列与验证用编辑器（PID 45808）已释放，无残留 `UnrealEditor`；下一步候选为 D08-02，或等待用户确认 D09–D15。

### 2026-12-20 · 发布基线核对与协作计划 · Codex / 01a28f11

- 核对 `108efa4` 与本地标签，整理 [v0.1.0 审查](REVIEW-v0.1.0.md)、[后续路线](ROADMAP.md#d09-d15) 和本页。此前审查结果与本次文档工作分开记录。
- 本次仅更新文档，核对源码入口、历史报告、链接与差异。未改玩法或工具，未重跑 UE、PIE 或构建，无资源占用。D08-01 尚未修复。

### 2026-12-19 · v0.1.0 双人联机战斗原型发布 · CodeBuddy / release-v0.1.0-20261219

- 按用户授权整理并提交当前全部 D04–D08 改动：C++ 战斗/敌人/Boss/协同破防/HUD、编辑器视口采集插件、AshenMCP beta.21（231 工具）、`Docs/DEMO.md`、`Docs/Demo/` 截图/GIF/MP4、文档与 `AGENTS.md` 验收规则更新；版本定位为 **v0.1.0 双人联机战斗原型**（README/DEMO/STATUS），提交后打 `v0.1.0` 标签并推送 `main` 与标签到 `origin`。无新增功能改动，沿用此前的最终构建实测与 `pie_test_demo`×2、`pie_test_battle`×2 及全部回归结果。
- 仍遗留（不阻塞本原型版本）：丢包、复杂地形、独立 DS 与 `AshenRelayServer` 打包复跑、人工实机音频录像、更多分辨率/DPI HUD。

### 2026-12-19 · D08 演示复跑与 MP4 成片 · CodeBuddy / d08-mp4-20261219

- main 20d0cff 上保留未提交 D04–D08 改动。改动路径：新增 `Docs/Demo/battle_demo.mp4`；更新 `Docs/DEMO.md`（MP4 说明、素材表、2.5 合成命令、复跑记录、未验证项）、`README.md`、`Docs/ROADMAP.md`、`Tools/AshenMCP/CHANGELOG.md`、`Tools/AshenMCP/ROADMAP.md`、`Docs/STATUS.md`。无源码/工具/玩法改动，MCP 仍 beta.21 231 工具。
- 复跑（双客户端单进程 PIE，Play As Client、2 客户端、RunUnderOneProcess、`t.MaxFPS 60`、`/Game/AshenRelay/Maps/L_ProvingGround`）：首次启动因命令行 ini 段名写错只开了 1 个客户端，`pie_test_demo` 报 `Three-world network baseline unavailable`（未改动资源）；修正为 `[/Script/UnrealEd.LevelEditorPlaySettings]` 重启后 `pie_test_demo` passed=true、0 issues（约 12.9 s），6 张截图（`demo_baseline_slot0/1`、`demo_boss_warning_slot1`、`demo_coop_break_slot1`、`demo_phase2_slot1`、`demo_victory_slot1`）与 75 帧序列（`Saved/Screenshots/Sequence/battle/battle_0000..0074.png`，配置间隔 0.12 s，文件实测平均 ≈0.128 s、总长 ≈9.47 s）；采样 opening/broken/recovered/victory 在三端世界取到；报告 `Saved/AshenMCP/Reports/d10-demo-mp4.json`。结束后 `dirty_packages` 为空、`playing=false`、地图恢复，日志无 Fatal/Ensure/Error。
- MP4：使用用户安装的 FFmpeg 9.1（`C:\Users\11606\AppData\Local\Programs\ffmpeg\bin\ffmpeg.exe`）：`-framerate 8 -start_number 0 -i Saved/Screenshots/Sequence/battle/battle_%04d.png -vf "fps=60,format=yuv420p" -c:v libx264 -preset slow -crf 18 -movflags +faststart -an Docs/Demo/battle_demo.mp4`；ffprobe 实测 h264、640×482、yuv420p、60/1 fps、563 帧、9.383 s、434,785 字节，无音轨；ffmpeg 解码校验无错误。
- 未验证/备注：MP4 由约 8 fps 源帧重复补帧到 60 fps，运动采样率仍约 8 fps；无音频/人工实机录像；丢包、复杂地形、独立 DS/打包、更多分辨率/DPI HUD 未验证；`Docs/Demo/battle_demo.gif`（76 帧，D08 首次运行）保留未重新生成；演示采集中的 HUD FPS/Max 含回读/编码开销，不作为性能数据。
- 资源：验证用编辑器（非 PIE、无脏包）已关闭，无残留 `UnrealEditor.exe`；PIE、MCP 队列占用释放。本地报告 `d10-demo-mp4.json` 留在 Saved 不入库。未提交或推送。

### 2026-12-19 · PIE 控制台 `AshenBoss` 快速生成 Boss · CodeBuddy / d08-cmd-20261219

- main 20d0cff 上保留未提交 D04–D08 改动。改动路径：`Source/AshenRelay/AshenRelayPlayerController.h/.cpp`（新增 `UFUNCTION(Exec) AshenBoss()`、`ServerAshenBoss` 可靠 RPC 与下一帧派发 `SendBossRequest`）、`Docs/DEMO.md`、`README.md`、`Docs/STATUS.md`。
- 行为：仅编辑器 PIE 可用（`WITH_EDITOR`，且服务端要求 `HasAuthority()` 与 `WorldType == EWorldType::PIE`）。客户端控制台输入 `AshenBoss` 后经 `ServerAshenBoss` 到达服务端，服务端用该控制器权威 Pawn 调用 `AAshenRelayBoss::SpawnEncounter(Pawn)` 在玩家前方生成 Boss；世界内已有存活敌人（`GetEnemyHealth() > 0`）时拒绝并 `ClientMessage`/日志提示。打包/Shipping 构建不执行生成逻辑；不改变玩法规则、复制字段或 Boss 数值，不新增 MCP 工具（仍 beta.21，231 个）。
- 构建：关闭干净编辑器（用户此前打开的 `L_ProvingGround` 非 PIE、无脏包）后，UBT 重新生成 UHT 绑定（含 `ServerAshenBoss`/`execAshenBoss`）随后按本机已知问题（UBA 9666、no-UBA `cl.exe` 退出码 5）失败；按 UBT 生成的 `.obj.rsp` 手动 `cl.exe` 编译 `AshenRelayPlayerController.cpp` 与 `Module.AshenRelay.cpp`，`link.exe` 链接 `UnrealEditor-AshenRelay.dll` 成功（DLL 含 `ServerAshenBoss` 符号）。
- 实测（本地临时验签脚本 `Saved/AshenMCP/verify_console.py` 走 `PlayerController.ConsoleCommand` 路径；报告 `Saved/AshenMCP/Reports/d09-console-AshenBoss.json`）：PIE 客户端世界 `UEDPIE_1` 首次输入 `AshenBoss` 后，三端世界均生成 `AshenRelayBoss_0`（HP 240/240、Phase 1；日志 `[AshenBoss] NetMode=3 LocalRole=ROLE_AutonomousProxy` → `[ServerAshenBoss] Spawned=1`）；1.25 s 后第二次输入被拒绝（`Refused: enemy alive`），三端仍各只有 1 个 Boss；passed=true、0 issues。
- 回归：`pie_test_pair`（3.2 s）、`pie_test_respawn`（28.5 s）均 passed=true、0 issues（`d09-reg-pie_test_pair.json`、`d09-reg-pie_test_respawn.json`）；结束后 `dirty_packages` 为空、`playing=false`、地图恢复 `L_ProvingGround`。
- 文档：`Docs/DEMO.md` 2.1 与 `README.md` 已补充手动验证方式：正常打开编辑器 → 点 Play → 客户端窗口按 `~` 打开控制台 → 输入 `AshenBoss` 回车；启动参数 `-AshenBoss` 仍保留用于开局自动生成。
- 资源：验证用编辑器已确认无脏包、非 PIE 后关闭，无残留 `UnrealEditor.exe`；PIE、MCP 队列与编译占用已释放。`Saved/AshenMCP/verify_console.py` 与 `d09-*.json` 为本地文件不入库、未删除。未提交或推送。

### 2026-12-19 · D08 作品展示与演示采集 · CodeBuddy / d08-20261219

- main 20d0cff 上保留全部已有未提交改动（含 D04–D07）。改动路径：`Plugins/AshenMCPBridge/Source/AshenMCPBridge/Private/AshenBridgeLibrary.h/.cpp`（新增编辑器侧视口采集接口）、`Source/AshenRelay/AshenRelayHUD.cpp`（`DrawHUD` 自适应布局，快照逻辑不变）、`Source/AshenRelay/AshenRelayCharacter.cpp`（`WITH_EDITOR` PIE 探针瞬移校验）；`Content/Python/ashen_editor.py`、`ashen_commands.py`、`init_unreal.py`；`Tools/AshenMCP/diagnostics.py`、`server.py`、`ROADMAP.md`、`CHANGELOG.md`；新增 `Docs/DEMO.md`、`Docs/Demo/`（6 张 PNG + `battle_demo.gif`）；更新 `README.md`、`Docs/ROADMAP.md`、`Docs/STATUS.md`。无玩法规则/资产/地图改动，未提交或推送。
- 实现（只影响编辑器采集与视图层）：`UAshenBridgeLibrary::CaptureViewport` 在目标 PIE 客户端的 `UGameViewportClient::OnViewportRendered()` 回调中按 `FViewport` 过滤调用 `ReadPixels` 并保存 PNG；`CaptureViewportSequence` 按固定间隔重复采集为 `Prefix_%04d.png` 序列。请求状态存放于堆上 `TSharedPtr`，通过 `FTSTicker` 延后一帧移除委托（修复渲染广播内直接 `Remove` 导致闭包提前释放、路径悬垂的缺陷）。`pie_screenshot(slot?, name?)` / `pie_record(slot, name, interval=0.15, frames=60)` 输出到 `Saved/Screenshots/WindowsEditor/` 与 `Saved/Screenshots/Sequence/<name>/`，不含编辑器 UI；`pie_test_demo` 在干净试炼场一次脚本化 Boss 战（开局 → Boss 预警 → 协同破防 → 半血 Shift → 双方连段击杀）中采集截图并后台录 76 帧序列，结束停 PIE 并核对地图恢复。
- HUD 布局（真实截图暴露的 D07 遗留）：改为宽视口（`SizeX >= 840`）左列玩家面板、右列 Boss 与性能面板；窄视口（如 640×482 浮动窗口）依次堆叠；Boss 面板高度 116→92、透明度 0.55→0.62。只改 `DrawHUD` 坐标与尺寸，`GetHudSnapshot()` 字段不变。
- 探针修复：`pie_action boss` 第二轮偶发 `refused by BP_AshenRelayCharacter_C_0`，根因为 `QueuePieAction` 中 `TeleportTo` 零位移（玩家已站在第二轮站位）返回 false；改为校验瞬移后实际位置与目标站位距离 ≤5 cm，不改变玩法规则。
- 编译：本机已知 UBT/UBA 9666 与 no-UBA 下 `cl.exe` 退出码 5 仍在；按 UBT 生成的 `.obj.rsp` 手动执行 `cl.exe` 编译并 `link.exe` 链接 `UnrealEditor-AshenMCPBridge.dll` 与 `UnrealEditor-AshenRelay.dll` 成功；修改的 Python 文件 `py_compile` 通过。
- MCP（beta.21，`initialize`/`tools/list` 实测 231 工具、`ashenrelay 2.0.0-beta.21`）：`pie_screenshot`、`pie_record`、`pie_test_demo` 入 `init_unreal.py` PIE 放行名单。需重建 `AshenMCPBridge` 并重启编辑器；运行自动专项不要带 `-AshenBoss`/`-AshenEncounter`。
- 实际验收（双客户端单进程 PIE，`/Game/AshenRelay/Maps/L_ProvingGround`，`PlayNetMode=PIE_Client`、2 客户端、`RunUnderOneProcess=True`、`t.MaxFPS 60`；报告在 `Saved/AshenMCP/Reports/`，本地不入库）：
  - `pie_test_demo`：passed=true、0 issues，6 张截图（`demo_baseline_slot0/1`、`demo_boss_warning_slot1`、`demo_coop_break_slot1`、`demo_phase2_slot1`、`demo_victory_slot1`）与 76 帧序列（`Saved/Screenshots/Sequence/battle/battle_0000..0075.png`，配置间隔 0.12 s，文件实测平均 ≈0.129 s，总长 ≈9.8 s）；样本 opening hp 240/Quake/landed 0，broken hp 200/Broken/break_progress 0/break_count 1/broken_seconds≈2.97，victory hp 0/Dead/landed 0（已复制到 `Docs/Demo/` 并重命名，GIF 由 Pillow 12.2.0 合成 128 色、120 ms/帧、loop 0；本机无 ffmpeg，未生成 MP4/音频）。
  - `pie_test_battle` 连续两次：45.6 s / 45.7 s，passed=true、0 issues（`d08-reg-pie_test_battle.json`、`d08-reg-pie_test_battle-rerun.json`）。两次帧统计 avg 16.99/16.96 与 17.06/17.10 ms、P95 19.56/19.31 与 20.97/21.24 ms、Max 44.63/42.83 与 43.52/48.70 ms、FPS 58.88/58.96 与 58.60/58.48、慢帧 1/1（样本 1035/1052 与 1031/1028）；跨端最大位置差 88.01 / 88.34 cm（瞬移/复制窗口）。首轮 ping 约 12–104 ms（avg 19.88/19.07），第二轮 12–14.9 ms（avg 13.32/13.31）。每轮 10 个关键标签 HUD 快照与三端复制状态一致（容差 0.01），Boss 最终 `Dead`、`hp=0`、landed 6。
  - 回归全部 passed=true、0 issues（`d08-reg-*.json`）：`pie_test_break` 23.9 s、`pie_test_respawn` 29.6 s、`pie_test_pair` 3.9 s、`pie_test_actions` 20.1 s、`pie_test_combo` 12.8 s、`pie_test_enemy` 20.3 s、`pie_test_boss` 27.4 s；`test_dependencies /Game/AshenRelay` 7/7 通过、`test_blueprints /Game/AshenRelay/Blueprints` 5/5 通过。
  - 每次测试后 `dirty_packages` 为空、`status.playing=false`、`map` 恢复 `L_ProvingGround`；最终检查 `dirty_packages` 为 `{maps: [], content: []}`。编辑器日志仅保留启动期已知的 13 条 `LogAutomationTest: Condition failed` 与 `GameplayCueNotifyPaths` 警告/LogHttp/EOS 网络提示，无 Fatal/Ensure/`LogAshenRelay: Error`。`git diff --check` 通过。
- 未验证：本轮未重跑独立 DS 与 `AshenRelayServer` 打包（本机 Launcher 版 UE 5.8 无法构建 Server target）；未测丢包与复杂地形；GIF 仅约 7.8 fps、无音轨/MP4、非人工实时操作（由 PIE 探针驱动，非物理输入），GIF 中 HUD 的 FPS/Max 含回读与编码开销，不能作为性能数据；HUD 视觉仅在 918×280 与 640×482 两种视口尺寸目视核对，其他分辨率/DPI 与手感/动画命中帧对齐仍需人工验收；演示截图文字尚未逐像素复核（以报告样本与目视核对为准）。
- 资源：编辑器（PID 38060）已确认 `playing=false`、无脏包后关闭，无残留 `UnrealEditor.exe`；PIE、编译与 MCP 队列占用已释放。本地辅助脚本 `Saved/AshenMCP/mcp_call.py`、报告、`Saved/Screenshots/` 下的演示源图/序列及早期探针残留文件（`ScreenShot00000.png`、`cpp_probe.png`、`probe8_slot*.png`、`probe_seq/` 等）留在 Saved 下不入库、未删除。未提交或推送。
- 下一步：按用户优先级补遗留验证（独立 DS/打包、丢包、复杂地形、人工实机录制/MP4、多分辨率 HUD），或按 `Docs/ROADMAP.md` 评估后续内容扩展。

### 2026-12-19 · D07 客户端 HUD、帧耗时与完整战斗验收 · CodeBuddy / d07-20261219

- main 20d0cff 上保留全部已有未提交改动（含 D04–D06）。改动路径：新增 `Source/AshenRelay/AshenRelayHUD.h/.cpp`；修改 `Source/AshenRelay/AshenRelayGameState.h/.cpp`（帧耗时采样）、`Source/AshenRelay/AshenRelayEnemy.h/.cpp`（`GetEnemyMaxHealth`）、`Source/AshenRelay/AshenRelayPlayerController.cpp`（本地客户端创建 HUD）；`Content/Python/ashen_editor.py`、`Content/Python/ashen_commands.py`、`Content/Python/init_unreal.py`；`Tools/AshenMCP/diagnostics.py`、`server.py`、`ROADMAP.md`、`CHANGELOG.md`；`README.md`、`Docs/ROADMAP.md`、`Docs/STATUS.md`。无资产/地图改动，未提交或推送。
- 实现（表现层，不改变服务端权威）：`AAshenRelayHUD : AHUD` 仅在本地网络客户端（`IsLocalPlayerController()` 且 `GetNetMode()==NM_Client`）由 PlayerController `BeginPlay` 替换引擎默认 HUD 后创建；服务端世界不创建 HUD，HUD 不写任何游戏状态。`DrawHUD` 只读已复制的 PlayerState 生命/体力/死亡、Boss 血条/阶段/动作/预警秒数/协同破防进度/次数/中断/Broken 倒计时、`AAshenRelayGameState` 帧耗时与本机 ping，并维护最近渲染快照 `GetHudSnapshot()` 供 `pie_hud` 核对。Boss 上限通过新增 `AAshenRelayEnemy::GetEnemyMaxHealth` 读取。
- 帧耗时采样：`AAshenRelayGameState` 开启 Tick，每帧记录本地 `DeltaSeconds*1000` 到 4096 样本滚动窗口（本地、非复制，不参与规则），提供 `GetFrameAvgMs/GetFrameP95Ms/GetFrameMaxMs/GetFrameFps/GetFrameSampleCount/GetFrameSlowCount` 与 `ResetFrameStats()`（0.25s 缓存），每累计 600 帧输出 `[PIE Net][AAshenRelayGameState][FrameStats] Stage=Periodic World=... Samples=... AvgMs=... P95Ms=... MaxMs=... Fps=... Over33=...`。
- MCP（beta.20，228 工具，`initialize`/`tools/list` 实测含 `pie_hud`、`pie_frame_stats`、`pie_test_battle`）：`pie_action` 玩家行新增 `max_hp/stamina/max_stamina/dead`、Boss 行新增 `max_hp`；`ashen_editor.py` 新增 `hud_snapshot()`、`frame_stats(reset)`；`init_unreal.py` 的 PIE 放行名单加入 `pie_hud`、`pie_frame_stats`；`diagnostics.py` 新增 `_hud_issues`/`_wait_hud`、`_boss_checks` 支持逐阶段 HUD 核对、`test_battle`（同局两轮：首轮结束后等 Boss 尸体清除，用 `pie_asc_health/stamina` 回到 100/100，再生成第二轮；每轮重置帧窗口，记录每标签 HUD 快照、帧耗时、ping 与跨端位置差）。
- 编译：首次 `Build.bat AshenRelayEditor Win64 Development -Project=... -WaitMutex` 成功（15.15s，含新 HUD 与 GameState）。重命名 `GetFrameSlowCount` 后 UBT 再次出现已知本机问题（UBA 退出 9666、no-UBA 下 `cl.exe` 退出码 5 无诊断）；按历史做法在 `F:/Epic/UE_5.8/Engine/Source` 下对 `AshenRelayGameState/AshenRelayGameMode/Module.AshenRelay/AshenRelayHUD` 逐个执行 `cl.exe @<obj>.rsp` 并 `link.exe @UnrealEditor-AshenRelay.dll.rsp`，均退出 0，DLL 已更新。之后 `Build.bat` 仍报失败是因 UBT 自身上次动作记录失败，不影响已生成 DLL。
- 实际验收（双客户端单进程 PIE，`/Game/AshenRelay/Maps/L_ProvingGround`，`PlayNetMode=PIE_Client`、2 客户端、`RunUnderOneProcess=True`、`t.MaxFPS 60`）：
  - 常规 `pie_test_battle`：连续两次通过（45.0s / 44.9s，passed=true、0 issues），报告 `Saved/AshenMCP/Reports/d07-pie_test_battle.json`、`d07-pie_test_battle-rerun.json`。基线及两轮各 10 个关键标签（opening/double_hit/threat/behind_safe/shift/rage/rage_hit/rage_cleave/rage_cleave_hit/dead）均核对：服务端世界无客户端 HUD，两个客户端世界各 1 个 `AshenRelayHUD` 且 `draw_count≥1`、`player_rows=2`、`frame_fps>0`；HUD 的本地/队友 HP/最大 HP/体力/最大体力/死亡、Boss 血量/上限/动作/阶段/破防进度/破防次数/中断次数/Broken 与倒计时/预警倒计时与同世界复制值一致（容差 0.01）。两轮均经历震地/扇形预警、半血 Shift、阶段 2 范围扩大、第三阶段攻击、协同破防触发及 Boss 死亡，最终三端 Boss `Dead`、`landed=6`、`hp=0`、两玩家 34/40 后回满准备第二轮；第二轮重复同一流程并再次击杀。帧统计：第一轮 avg 16.75ms、p95 16.71ms、max 23.37ms、59.7 FPS、慢帧 0（1047 样本）；第二轮 avg 16.81ms、p95 16.85ms、max 43.83ms、59.47 FPS、慢帧 1（1032 样本）；另一遍两轮 max 16.7ms、慢帧 0。日志出现 `[FrameStats] Stage=Periodic ... AvgMs=16.75 P95Ms=16.69 MaxMs=31.80 Fps=59.7 Over33=0`。Ping：客户端采样约 12–36 ms（一遍首轮最高 84 ms），HUD 显示约 15–16 ms。跨端位置差最大约 88.4 cm（仅出现在 `pie_action boss` 将另一玩家瞬移到 Boss 站位/复制窗口的样本，战斗脚本期间玩家不移动）。首轮首次执行在第二轮生成前出现一次 `pie_action boss` 拒绝失败（当时代码错误信息未区分 owner 与队列拒绝，原因未复现）；补充错误信息后常规连续两次与延迟一次全部通过，记录备查。
  - 弱网 `-PktLag=60`（同参数）：`pie_test_battle` passed=true、0 issues、45.2s，报告 `Saved/AshenMCP/Reports/d07-pie_test_battle-lag60.json`。客户端 ping 约 148–228 ms（HUD 显示 148.6–228 ms），两轮 HUD 与三端状态逐标签一致；帧耗时 avg 16.7 ms、p95 16.7 ms、max 16.7–25.3 ms、FPS≈60、慢帧 0；跨端位置差最大 90.0 cm（瞬移/复制窗口）。
  - 最终构建回归（常规延迟，报告 `Saved/AshenMCP/Reports/reg-d07-*.json`）：`pie_test_pair` 2.9s、`pie_test_break` 20.7s、`pie_test_boss` 25.2s、`pie_test_enemy` 20.4s、`pie_test_combo` 12.8s、`pie_test_actions` 20.3s、`pie_test_respawn` 29.9s 全部 passed=true、0 issues；`test_dependencies /Game/AshenRelay` 7/7 通过、`test_blueprints /Game/AshenRelay/Blueprints` 5/5 通过；`dirty_packages` 空；编辑日志无 Fatal/Ensure/`LogAshenRelay: Error`；`git diff --check` 通过。
- 未验证：HUD 的像素级画面/字体可读性/分辨率适配与真实渲染截图（本轮只验证 Canvas 绘制路径、快照字段与逻辑一致性，编辑器为 `-RenderOffscreen` 无人工目视）；命中帧对齐/手感；丢包（仅做 `-PktLag=60`，未做 packet loss）；复杂地形；独立 DS 与 `AshenRelayServer` 打包；HUD 未做 UMG 资产（纯原生 Canvas）；帧采样为每世界本地独立窗口，非跨端统一帧统计；`pie_test_battle` 两轮间用探针回满 100/100，不是自然恢复流程。
- 资源：编辑器已关闭（确认 `dirty_packages` 为空后结束进程，无残留 `UnrealEditor.exe`），PIE、编译与 MCP 队列占用已释放；本地报告与 `Saved/AshenMCP/mcp_call.py` 留在 Saved 下不入库。未提交或推送。
- 下一步：D08 作品展示材料，或按用户优先级补 D07 未验证项。

### 2026-12-19 · D06 协同破防 · CodeBuddy / d06-20261219

- main 20d0cff 上保留全部已有未提交改动（含 D04/D05）。改动路径：`Source/AshenRelay/AshenRelayEnemy.h`、`Source/AshenRelay/AshenRelayBoss.h`、`Source/AshenRelay/AshenRelayBoss.cpp`、`Source/AshenRelay/AshenRelayCharacter.cpp`；`Content/Python/ashen_editor.py`、`Content/Python/ashen_commands.py`；`Tools/AshenMCP/diagnostics.py`、`server.py`、`ROADMAP.md`、`CHANGELOG.md`；`README.md`、`Docs/ROADMAP.md`、`Docs/STATUS.md`。无资产/地图改动，未提交或推送。
- 实现（服务端权威）：`ERelayEnemyAction` 末尾加 `Broken`（既有枚举值不变）；新增 `GetIncomingDamageMultiplier`（基础 1，Boss 在 Broken 期间返回 1.5）。Boss 以 `BreakContributors` 按攻击者去重记录 Quake/Cleave 预警期间的实际伤害来源（`OnDamageResolved`→`RecordThreat`），两名不同玩家各命中一次即 `TriggerBreak`：清空预警（`ImpactTime=0`）并 `Enter(Broken,3)`，`BreakCount++`、`BrokenUntil=Now+3`、`NextBreakAllowed=BrokenUntil+4`；Broken 期间不移动/不扫描/不出招，窗口到期在 `AAshenRelayBoss::Tick` 先于 `Super::Tick` 转入 `Recover`（1.45/2.2 秒）。仅在预警期间且不在 4 秒破防冷却内累计。
- 失败/中断：仅一名玩家命中或预警自然到期（`ResolveSpecial`）清空进度、不触发 Broken，技能照常结算；半血 `OnHealthChanged` 的 `Shift` 经 `InterruptBreakProgress` 清空进度；贡献者在预警中死亡/失去 Pawn 由每帧 `PruneBreakContributors` 移除并累计 `BreakInterruptedCount`，随后在存活者身上正常结算。新预警 `StartSpecial` 与死亡 `OnRep_Action(Dead)` 清空进度；无进度时不增加中断计数。
- 复制与表现：`BreakProgress`、`BreakCount`、`BreakInterruptedCount`、`BrokenUntil` 与 `Action` 复制到客户端；客户端在 `OnRep_Action` 中按 `GetWarningRadius()==0` 清空预警实例，并复用 `Stagger` 动画作为 Broken 表现。破防判定与受伤倍率只在服务端生效；客户端普攻仍经 `ServerBasicAttack`→GAS。Boss 新增快照 getter：`GetBossBreakProgress/GetBossBreakCount/GetBossBreakInterruptedCount/IsBossBroken/GetBrokenSeconds`。
- MCP（beta.19，225 工具，`initialize`/`tools/list` 实测含 `pie_test_break`）：`pie_action` 的 Boss 行新增 `break_progress/break_count/break_interrupted/broken/broken_seconds`；`diagnostics.py` 新增 `_break_checks`/`test_break`，`test_actions` 增 `break_round`；`server.py` 注册 `pie_test_break` 并升版。需新版项目模块并重启编辑器；运行自动专项不要带 `-AshenBoss`/`-AshenEncounter`。
- 编译：UE 5.8 `Build.bat AshenRelayEditor Win64 Development -Project=... -WaitMutex` 两次成功，最终 Result Succeeded（12.47s）。
- 实际验收（双客户端单进程 PIE，`/Game/AshenRelay/Maps/L_ProvingGround`，`PlayNetMode=PIE_Client`、2 客户端、`RunUnderOneProcess=True`）：
  - 常规 `pie_test_break`：passed=true、0 issues、20.6s，报告 `Saved/AshenMCP/Reports/d06-pie_test_break.json`（本地不入库）。成功局：Quake 300 预警 focus 0、hp 240 → 玩家 0 命中 hp 220/progress 1（三端）→ 玩家 1 命中 hp 200、Action Broken、break_progress 0、break_count 1、broken_seconds≈2.9、landed 0、两玩家 100/100（预警被打断未结算）→ Broken 内玩家 0 轻击 hp 170（20×1.5=30）→ Recover、broken false、break_count 1、hp 170。失败局：单人命中 hp 220/progress 1 后预警自然结算 → Recover、landed 2、两玩家 84/84、progress 0、break_count 0。中断局：单人命中 progress 1 后击杀该玩家 → `break_interrupted=1`、progress 0、break_count 0、Broken 未触发；随后存活玩家受 Quake 伤害 84、landed 1、Recover。各样本均三端一致。
  - 模拟延迟：同参数加 `-PktLag=60`，`pie_test_break` passed=true、0 issues、22.3s；报告 `Saved/AshenMCP/Reports/d06-pie_test_break-lag60.json`，基线客户端 ping 约 175–316 ms。首轮延迟测试仅中断局失败：测试在预警剩余约 0.9s 内轮询未能在三端同时采到中间快照（服务端日志已见击杀与中断清理），非玩法判定错误；补充复制诊断计数 `BreakInterruptedCount` 并将中断断言改为读取该持久计数后三局通过。
  - 最终构建回归（常规延迟）：`pie_test_boss` 24.8s、`pie_test_enemy` 19.4s、`pie_test_combo` 11.8s、`pie_test_actions` 18.9s、`pie_test_pair` 2.9s、`pie_test_respawn` 28.0s 全部 passed=true、0 issues，报告 `Saved/AshenMCP/Reports/reg-d06-*.json`；`test_dependencies /Game/AshenRelay` 与 `test_blueprints /Game/AshenRelay/Blueprints` 通过；`dirty_packages` 空；日志无 Fatal/Ensure/LogAshenRelay Error；`git diff --check` 无错误。
- 未验证：Broken 渲染颜色/动画与命中帧对齐/手感；复杂地形；丢包（仅做了 `-PktLag=60`，未做 packet loss）；独立 DS；4 秒破防冷却不重复累计未被专项直接断言；半血 `Shift` 的 `InterruptBreakProgress` 中断路径未由 `pie_test_break` 直接触发（当前中断用贡献者死亡路径）；客户端 Broken 动画启动计数未断言。`Broken` 复用 Stagger 受击动画；`BrokenDamageMultiplier=1.5`、`BreakDuration=3`、`BreakCooldown=4` 为试调值。
- 资源：编辑器已关闭（正常退出流程卡在外部 HTTP 检测，确认无脏包后结束进程），PIE/编译/MCP 队列占用已释放；本地报告与 `Saved/AshenMCP/mcp_call.py` 辅助脚本留在 Saved 下不入库。未提交或推送。
- 下一步：D07 UI、反馈与优化（补 UI/反馈、记录帧耗时与弱网同步问题，并覆盖上述未验证项）；D08 展示材料随后准备。

### 2026-12-19 · D05 双阶段 Boss · Codex / 01a28e26-g

- main 20d0cff 上保留已有未提交改动。Source/AshenRelay 下新增 AshenRelayBoss.h/.cpp，基于 Enemy 的目标评分与特殊招式扩展，AttributeSet 广播伤害净值和来源，按玩家 Pawn 记录仇恨（6 秒衰减一半），GameMode 加 -AshenBoss 单次生成，Character 加 PIE 双人站位、阻挡与退闪探针。Docs/ROADMAP.md 和 README.md 记录职责及操作。无资产改动。
- 240 HP，半血切换 1.2 秒。震地半径 300/380 cm，伤害 16/22；120 度扇形半径 380/460 cm，伤害 22/28。预警 1.9/1.35 秒。服务端按命中时位置、朝向及视线逐人结算。客户端按服务器时间绘制实例化边界与扩张倒计时。数值均为试调。
- UE 5.8 Win64 Development Editor 编译成功。Content/Python 的 ashen_commands、ashen_editor 及 Tools/AshenMCP 的 server、diagnostics、ROADMAP、CHANGELOG 更新至 beta.18，initialize/tools/list 224 工具。pie_test_boss 双人专项首局玩家 HP 100/100→84/84→84/62→62/40→34/40，焦点 0→1→0，Boss 240→170→100→0。第二局一人退闪出圈、另一人圈内隔墙，两人均 100 HP。普通敌人、连段、pair、actions、respawn 全部通过。
- -AshenBoss -PktLag=60 自动生成复测，双客户端 ping 约 149 ms。首次脚本错误要求扇形预警与 30 HP 同时出现；快照显示扣至 30 时已收招。分开核对预警与命中后，目标玩家 HP 100→84→62→40→12，Boss 死亡三端一致。Saved/AshenMCP/Reports/1797684435432213800-pie_test_boss.json、D05-boss-auto-lag60.json。git diff --check 无错误。
- 未验渲染颜色、动画与命中帧对齐、坡地、丢包或独立 DS。Boss 复用放大的人形和现有动画。启动时仍有 13 条 LogAutomationTest: Condition failed，未定位；未见 Fatal 或 Ensure。试炼场恢复、无脏包、编辑器退出，释放编译和 MCP 队列。未提交或推送。

### 2026-12-19 · D05 首个近战敌人 · Codex / 01a28e26-f

- main 20d0cff，保留现有工作区。Source/AshenRelay/AshenRelayEnemy.h/.cpp 自持 Minimal ASC 与属性集，服务端每 0.2 秒按视线和距离选人，切换保留 1 米容差。直接追击，起手锁定对象，命中时复核距离、角度、遮挡和存活。生命降至半血进入重击阶段。死亡移除锁定和近战标签、停移动、清目标，5 秒后销毁。GameMode.h/.cpp 的 -AshenEncounter 和 Character.cpp 中的 PIE 探针共用生成逻辑。见 README.md、Docs/ROADMAP.md。
- Content/Python/ashen_commands.py、ashen_editor.py 及 Tools/AshenMCP 的 server.py、diagnostics.py 和两份文档更新至 beta.17，223 工具。首轮发现单节点不支持叠加受击，改为 ABP_Unarmed + DefaultSlot。UE 5.8 构建成功，复测无该警告。pie_test_enemy 三端确认独立 ASC、追击、轻击 10、玩家连段令敌人 100→30、重击 18、两个客户端均启动轻击/受击/重击动画、死亡标签、自动解锁、尸体清除。另起敌人，击杀原目标后焦点 0→1。pair、combo、actions、respawn 回归通过。
- 开启 -AshenEncounter -PktLag=60 由 GameMode 实际生成，重击时两人 ping 约 155–156 ms。首次在命中计数复制时立即断言玩家血量失败，服务器 90、客户端仍 100。复测分别等敌人与 PlayerState 更新，三端玩家 100→90→72、敌方半血切换及最终死亡一致。UI 应按各自复制事件更新。报告 Saved/AshenMCP/Reports/1797683963681171500-pie_test_enemy.json、D05-encounter-lag60.json。
- 未做专属 Boss、导航绕障、独立 DS、丢包、渲染画面与最终手感验收。启动时仍有 13 条 LogAutomationTest: Condition failed，未定位，未见 Fatal 或 Ensure。git diff --check 无错误。地图恢复、无脏包、编辑器退出，释放占用，未提交推送。

### 2026-12-19 · D04 三段普攻、打断与受击 · Codex / 01a28e26-e

- main 20d0cff 上保留已有未提交改动。Source/AshenRelay 下 Character.h/.cpp 用服务器计时、State.Combo 和每段独立 ASC 去重集，左键每段间隔 0.55 s，0.16 s 起缓存一次，命中窗 [0.12,0.32) s，试调伤害 20/20/30。闪避、受击、死亡、离地、失控等清理连段。攻击动画非可靠组播，复用已有三段 MM_Attack。ProbeTarget.h/.cpp 增加圆柱和受击倾斜。决策详见 ROADMAP。
- 首轮 MCP 生命 95 但两客户端受击动画计数为 0。改为 PlayerState.cpp 一次绑定 GAS 生命变化并查当前 Avatar，服务端清缓存，客户端本地启动受击蒙太奇。非致死直接降血同样触发，复制合并可能只播放一次。重新构建 UE 5.8 Editor 成功。
- Content/Python/ashen_commands.py、ashen_editor.py 和 Tools/AshenMCP/server.py、diagnostics.py、ROADMAP.md、CHANGELOG.md 升级 beta.16，222 工具。常规三端 PIE 的 pie_test_combo、pair、actions、respawn 全部通过。另以 -PktLag=60 启动，客户端自身 ping 约 153–155 ms，连段与动作专项均通过。曾遇一次回包 PermissionError，增加限次读与清理重试，不重发命令。靶子三端 100→80→60→30，第四段记录为新连段首击至 10，闪避取消后无追击；受击阶段两玩家各 95 HP，两端各观察到每人一次受击动画启动。
- Saved/AshenMCP/Reports 常规报告前缀 1797683394121035800、1797683397960809600、1797683417689416800、1797683446412783400，延迟报告 1797683495299709200、1797683553147226100。git diff --check 无错误。PIE 前仍有引擎 LogAutomationTest: Condition failed，未定位。未验独立进程、丢包、实体按键或渲染画面；启动计数不证明动画混合质量。地图恢复、无脏包，测试编辑器已退出，释放编译与队列。未提交推送。

### 2026-12-19 · D02–04 MCP 实测 · Codex / 01a28e26-d

- main 20d0cff 上保留未提交改动。用户解除构建和运行限制，AGENTS.md 记录每轮 MCP 验收要求。UE 5.8 AshenRelayEditor Win64 Development 两次构建成功，含 AshenMCPBridge，第二次包含动作探针和 StrikeAbility 的 SetAssetTags 更新。
- Source/AshenRelay/AshenRelayCharacter.h/.cpp 增加仅编辑器 PIE 动作入口，客户端下一帧走实际处理函数；AshenRelayProbeTarget.h/.cpp 为临时非玩家 Pawn，服务器生成，自持 Minimal ASC 和属性集，不保存地图。Content/Python 的 ashen_commands、ashen_editor、init_unreal 和 Tools/AshenMCP 的 server、diagnostics、路线图与日志更新到 beta.15（221 工具）。PIE 中 status 不再查询编辑器地图，停机后核对。
- 试炼场单进程双客户端+服务器，开启开发手动重生与默认配置各跑一次 pie_test_pair、pie_test_actions，均 passed=true。首轮两人移动约 248/251 cm、闪避约 307/305 cm，三端位置收敛；玩家 0 切换目标镜头约 0→177→0 度，控制方向与另一端镜头保持，靶子两次攻击三端 100→80→60，玩家满血。D02 最低目标通过，D04 仅首个窗口逻辑。
- 开发开关下 pie_test_respawn 通过；补测直接写零再立即请求重生，约 1 秒后三端两人均原 Pawn、HP=0、Dead/DeadTag=true，随后新 Pawn 满血并清死。默认关闭开关后两人 HP=73 请求手动重生，三端 Pawn 和生命均不变。日志首轮 PIE 查询报错已修复并复测消失。两次启动均在 PIE 前出现 13 条 LogAutomationTest: Condition failed，来源未确认；未见 Fatal、Ensure 或断言崩溃。
- 本地报告 Saved/AshenMCP/Reports 前缀 1797682763781554500（pair）、1797682782911278300（actions）、1797682657931181500（respawn）。git diff --check 无错误。PIE 停止、原地图恢复、无脏包，测试编辑器退出，释放编译和队列。未覆盖实体按键和视觉手感、外部 DS 弱网、旧 Pawn 提前销毁、生成重试、同 ASC/免疫、独立控制标签及遮挡中断。未提交或推送。

### 2026-12-19 · D03 五项边界与 D04 首个普攻窗口 · Codex / 01a28e26-c

- main 基线 20d0cff，保留前两轮未提交改动。下列源码均在 Source/AshenRelay。只做静态实现，历史 PIE、DS 结果不覆盖本轮。
- AshenRelayAttributeSet.h/.cpp 将死亡通知统一到服务端 PostAttributeChange 的生命正值到零转换，覆盖直接写入和上限下调。AshenRelayStrikeAbility.cpp 在 CommitAbility 前拒绝共享 ASC 的自身目标和无效属性。AshenRelayCombatStatics.h/.cpp 对瞬时伤害仅在生命净下降时返回真，保留显式自伤探针。若提交后效果被免疫，不自动退还消耗和冷却。
- AshenRelayGameMode.h/.cpp 在首次付费施法前单独加减眩晕和倒地标签，检测激活、体力、冷却与目标生命；原冷却用例保留。仅修改原生 D03 探针，外部历史日志解析顺序及数值需复核。重生生成失败每 0.5 秒最多追加 3 次 RestartPlayer，不重复清理 ASC；沿用退出时取消的定时器，检查弱引用、身份、死亡状态与已有 Pawn。耗尽后记录警告，仍可能无 Pawn。
- AshenRelayCharacter.h/.cpp、AshenRelay.Build.cs 增加 PhysicsCore 私有依赖及左键普攻。客户端仅请求，服务端按角色朝向在起手后 [0.12, 0.32) 秒逐帧球形检测，检查 Visibility 遮挡，按 ASC 每窗最多尝试一次，闪避、失控、死亡等中断。临时参数为间隔 0.55 秒、伤害 20，独立于 D03 Strike。只对带 MeleeTarget Actor 标签、Pawn 碰撞与已绑定 ASC 和属性集的非玩家目标开放。尚无配套敌人、连段、受击表现或延迟补偿，长帧可能跨过整个窗口。
- git diff --check 及调用点静查；按用户限制未运行 UHT、构建、程序或测试。获批后验证三种归零路径只触发一次死亡、同 ASC 无扣费、免疫与致死返回值、两个控制标签独立拒绝、生成失败恢复和断线取消。双端用多碰撞体靶子核对同窗一次、跨窗再命中、队友排除、墙后、闪避取消和弱网下 Swing 日志。已释放路径，无编辑器或 MCP 占用。

### 2026-12-19 · D03 重生修复与 D02 本地镜头隔离 · Codex / 01a28e26-b

- main 基线 20d0cff，保留工作区 D02 及前次交接。核对 AGENTS、README、Docs 路线图与进度、AshenMCP 路线图及更新日志。未更改项目目标、权威划分、MCP 或资产。
- Source/AshenRelay/AshenRelayPlayerController.h/.cpp、README.md：ServerAshenRespawn 默认拒绝。仅非 Shipping 服务端显式开启 -AshenAllowManualRespawn 才允许有 Pawn 的存活玩家手动重生。该开关对所有连接生效，只用于隔离测试；旧 AshenNetProbe 及 pie_test_respawn 手动阶段需开启。死亡等待不能被此请求取消。
- AshenRelayGameMode.h/.cpp：确认旧实现只在有 Pawn 时清理。现在服务端校验 Controller 和 PlayerState 后一律执行一次 PrepareForRespawn，旧 Pawn 可为空，仅仍有效且受控时解绑销毁。保留冷却策略和自动重生计时。若 RestartPlayer 生成失败仍无专门重试机制。
- AshenRelayCharacter.h/.cpp：优先满足 D02 仅本地镜头验收。原 SetControlRotation 同时影响 DoMove，改为本地弹簧臂绝对旋转，退出、失效、死亡或失去控制时恢复原设置，移动沿用锁定前控制方向。客户端绑定时补应用已复制的死亡状态。
- 静查调用点、状态门控和镜头释放路径，git diff --check 通过。用户限制下未运行构建、程序或测试。获批后对照默认与显式开发开关，验证存活请求、死亡期间重复请求及等待中销毁 Pawn，核对两端新 Avatar、生命体力、死亡标签、剩余冷却和迟加入移动锁。双端对比锁定前后相同输入方向、目标销毁、解锁镜头、闪避纠偏。路径已释放，未占用编辑器和 MCP。

### 2026-12-19 · D02 本地实现与 D03 静审 · Codex / 01a28e26

- main 基线 20d0cff。Source/AshenRelay/AshenRelayCharacter.h/.cpp 沿用相机相对移动，左 Shift 地面闪避（服务端校验状态、方向、0.8 秒间隔，0.2 秒水平根运动，拥有端收到确认再启动，模拟端依赖 CharacterMovement）。中键锁定/解除，Tab 按距离循环 20 米内其他玩家或带 Lockable 标签的非玩家 Pawn。本地弱引用驱动控制器视角，无锁定目标复制。未加无敌、消耗或动画。
- D03 只读审查。PlayerController.cpp:241 的手动 RPC 直达 GameMode.cpp:108–137，能跳过死亡等待、存活回满并清控制。旧 Pawn 丢失时同一函数跳过 PrepareForRespawn，死亡状态可延续到新 Pawn。PlayerState.cpp:97–102 在 Pawn 未到时漏应用死亡状态，绑定时未补做，需验证迟加入。AttributeSet.cpp:74,91–115 直接降血至零不通知死亡。StrikeAbility.cpp 的自伤拦截只比 Actor，传入自身 PlayerState 可共享同一 ASC。CombatStatics.cpp:54–63 未确认扣血即返回成功。GameMode.cpp:362–375 控制拒绝与冷却重叠，需分开验证。
- 仅静态阅读与 git diff --check。按用户限制未构建或运行任何测试。获批后双客户端互看移动与闪避，检查高延迟纠偏、墙边、空中、连按、死亡中断、锁定切换及目标销毁、重生与另一端镜头独立性，再复测上述 D03 缺口。已释放路径，未使用编辑器或 MCP。

### 2026-12-18 · D03 GAS 属性、技能、消耗/冷却、伤害、死亡与重生清理 · DeepSeek Harness / d03-20261218

- 用户确认 D01 行为验收并授权直接开始 D03。开工前备份到 `Saved/Backups/D03-20261218-pre/`；D03 改动已提交 `4731e96`（`feat: complete D03 GAS combat, death and respawn rules`）并推送 `origin/main`（2026-12-18）。
- 新增源码（`Source/AshenRelay`）：
  - `AshenRelayGameplayTags.h/.cpp`：原生 GameplayTag `State.Dead`、`State.Downed`、`State.Control.Stunned`、`State.Combo`、`Ability.Strike`、`Cooldown.Strike`、`Effect.Respawn.Clear`、`Effect.Respawn.Persist`、`Data.Damage`（不依赖标签表资产，DS/客户端均可用）。
  - `AshenRelayGameplayEffects.h/.cpp`：`UAshenRelayGameplayEffectBase : UGameplayEffect`（Abstract）+ 6 个原生 GE。`StrikeCostEffect`：Instant，Stamina -20（GAS `CheckCost` 要求 `Current + Cost >= 0`）；`StrikeCooldownEffect`：5s HasDuration，授予 `Cooldown.Strike`，AssetTag 带 `Effect.Respawn.Persist`；`DamageEffect`：Instant，SetByCaller `Data.Damage` 修改非复制 meta 属性 `IncomingDamage`；`DeathStateEffect`：Infinite，授予 `State.Dead`，AssetTag `Effect.Respawn.Clear`；`TemporaryCombatStateEffect`：60s，授予 `State.Downed`/`State.Control.Stunned`/`State.Combo`，Clear；`TemporaryBuffEffect`：60s，MaxStamina +20，Clear。基类用 `CreateDefaultSubobject<UAssetTagsGameplayEffectComponent>("AssetTags")` / `UTargetTagsGameplayEffectComponent("TargetTags")` 并把组件加入 `GEComponents`，避免 CDO 构造期 `UGameplayEffect::AddComponent`/`FindOrAddComponent` 的 `NewObject` 导致模块加载 Fatal。
  - `AshenRelayCombatStatics.h/.cpp`：`GetAttributeSet`（返回 `const UAshenRelayAttributeSet*`）、`ApplyDamage(SourceASC, TargetASC, Amount)`：仅 Authority 生效，目标带 `State.Dead` 直接拒绝并打 `[ApplyDamage][RejectedDead]`，否则通过 `DamageEffect` + `Data.Damage` SetByCaller 走 GAS 管线，日志 `[DamageApplied]`/`[ApplyDamage]`。
  - `AshenRelayStrikeAbility.h/.cpp`：`UAshenRelayStrikeAbility`（InstancedPerActor、ServerOnly）替换并删除 `AshenRelayStarterAbility.h/.cpp`；绑定 Cost/Cooldown GE；`Ability.Strike`；`ActivationBlockedTags = State.Dead/State.Downed/State.Control.Stunned`；`CanActivateAbility` 校验 Authority/Avatar/非 Dead；`ActivateAbility` 拒绝无效目标、目标 Dead、来源 Downed/Stunned；`CommitAbility` 通过后才结算 40 伤害，失败时体力/冷却/伤害均不变。
- 修改源码：
  - `AshenRelayAttributeSet.h/.cpp`：新增 `IncomingDamage` meta 属性（不复制）；`PostGameplayEffectExecute` 仅在 `IncomingDamage` 变化时结算，把伤害落到 Health（clamp 到 0..MaxHealth）并在 Health ≤ 0 时广播 `OnHealthDepleted`；MaxHealth/MaxStamina 降低时夹紧当前值；Health/Stamina/MaxHealth/MaxStamina 继续独立 RepNotify 并打日志。
  - `AshenRelayPlayerState.h/.cpp`：默认初始技能改为 Strike；`HandleHealthDepleted` 在服务端应用 `DeathStateEffect`、`CancelAllAbilities`、通知 GameMode 并只处理一次；`PrepareForRespawn` 按已批准策略执行：`CancelAllAbilities` → 遍历活动 GE，AssetTags 含 `Effect.Respawn.Persist` 的保留（含剩余冷却时间），其余移除并打 `[PrepareForRespawn][Effect] Action=Keep/Remove` → `SetDeadState(false)` → `IncomingDamage=0`、Health=MaxHealth、Stamina=MaxStamina；`PrepareForRespawn`/`StateDump` 增加 Dead/DeadTag/TempTags/CooldownRemaining/ActiveEffects 等；测试入口 `ActivateStrikeForTest(Target)`（`InternalTryActivateAbility` + Target Payload）、`ApplyDamageToSelfForTest`、`ApplyTemporaryStateForTest`、`SetHealthForTest`、`SetStaminaForTest` 及只读 getter `IsDead`/`HasDeadTag`/`GetTemporaryStateTagCount`/`GetStrikeCooldownRemaining`/`GetActiveEffectCount` 等。
  - `AshenRelayCharacter.h/.cpp`：复制 `bIsDead`（RepNotify），`ApplyDeadState` 在死亡时停止并锁移动（`MOVE_None`），复活时恢复 `MOVE_Walking`；服务端和客户端都记录日志。
  - `AshenRelayGameMode.h/.cpp`：`NotifyPlayerDied` 用弱引用 lambda + `SetTimer` 按 `RespawnDelay=3s` 自动调用 `RespawnPlayer`；`RespawnPlayer`/`Logout` 清理待重生定时器；非 Shipping 新增 `-AshenD03Probe` 开发探针（`BeginPlay` 启动 `TickD03Probe`，仅在显式命令行参数下启用），自动驱动两名玩家覆盖低体力拒绝、施放/扣体力/冷却、冷却中拒绝、临时状态与控制标签阻断、死亡/死亡后伤害与施法拒绝、3s 自动重生、冷却跨重生保留至到期、重生后再次施法、第二次死亡与带冷却的第二次重生。
- MCP（`Tools/AshenMCP`、`Content/Python`，beta.14，219 工具，+3）：`pie_snapshot` 增加 `dead`/`dead_tag`/`temp_tags`/`cooldown_remaining`/`active_effects`；`pie_asc_activate` 改走 `ActivateStrikeForTest(other pawn)`；新增 `pie_asc_stamina`、`pie_asc_damage`、`pie_asc_temp_state`；`pie_test_respawn` 扩为 D03 验收（基线、低体力拒绝、施放消耗/伤害/冷却、冷却拒绝与到期、临时状态与标签、控制阻断、死亡与死亡后拒绝、自动重生、冷却跨第二次死亡/重生延续、重生后施法、client/server 触发重生清理临时状态并保留冷却）；`init_unreal.py` PIE 放行名单同步更新。详见 [Tools/AshenMCP/CHANGELOG.md](../Tools/AshenMCP/CHANGELOG.md)。
- 编译（本机 Launcher UE 5.8）：`Build.bat AshenRelayEditor Win64 Development -NoUBA` 能完成 UHT 生成，但 UBT 内所有 `cl.exe` 以退出码 5 失败且无诊断（未改动源文件同样失败）；改用 UBT 生成的 `.obj.rsp` 逐个调用 MSVC `cl.exe` 编译、`link.exe @"UnrealEditor-AshenRelay.dll.rsp"` 链接成功（exit 0）。首次运行时在模块加载因 GE 构造期 `NewObject` Fatal，改用默认子对象方案后重启编辑器正常加载。**这是本机 UBT/环境问题，不是项目代码错误；其他机器优先直接用 UBT 构建。**
- 实际验证：
  - **双人 PIE**（最新 DLL，`/Game/AshenRelay/Maps/L_ProvingGround`）：`pie_test_respawn` passed（issues: []，报告 `Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`，文件名前缀沿用旧脚本）；`pie_test_pair` passed（`d01-02-pie_test_pair.json`）；`test_dependencies /Game/AshenRelay` 7/7、`test_blueprints /Game/AshenRelay/Blueprints` 5/5；结束后 `dirty_packages` 为空、`pie_snapshot` 为空（PIE 已停）。
  - **独立 DS**（未烘焙模式）：本地脚本 `Saved/AshenMCP/ds_probe_d03.py`（不入库）启动 `UnrealEditor.exe -server -port=N -AshenD03Probe` + 两个 `-game -d3d11` 独立客户端，**66/66 断言通过**，报告 `Saved/AshenMCP/Reports/d03-ds.json`，日志 `Saved/Logs/DSProbeD03/{server,client1,client2}.log`。核对要点：体力 10 时施放被拒且体力不变(10)；体力 25 施放成功→体力 5、目标 Health 100→60、冷却 5.0s、服务端 `ActiveEffects=1`；冷却中再次施放被拒且体力保持 50；临时状态后 TempTags=3、MaxStamina 120、ActiveEffects=3；控制标签阻断施放；200 伤害击杀→Health 0、Dead/DeadTag=1，死亡后伤害 2 次被 `RejectedDead` 拒绝、死亡后施法被拒；3s 自动重生生成新 Pawn、Health/Stamina/Max 100、TempTags 0、Dead 0；首次重生 PrepareForRespawn 每玩家 Keep 冷却(剩余约 1.49s)/Remove 死亡+临时战斗+临时增益共 3 个、`[PrepareForRespawn][End]` ActiveEffects=1；冷却到期后重生后施法成功（冷却重新 5s、目标 100→60、体力 100→80）；第二次死亡后 3s 重生仍保留冷却（剩余约 2s、ActiveEffects=1、RemovedEffects=1、KeptEffects=1）；两客户端均收到 `OnRep_Health` 100→60→0→100、`OnRep_MaxStamina` 120→100、`OnRep_IsDead` Dead=1/0 与 `ApplyDeadState` 移动锁定/恢复；三进程无 Fatal/Ensure/Assertion。
- 未验证/遗留：
  - 独立 `AshenRelayServer` 可执行文件与打包仍未在源码版引擎/打包环境验证（Launcher 限制）；DS 验收为独立 `UnrealEditor.exe -server` 进程。
  - 探针中客户端使用 `-d3d11`：D3D12 冷启动时 `PathTracingMainRG` RTPSO 编译约 50s+，曾使第二个客户端 LoadMap 113s 超过服务器 60s 待连接超时；`-d3d11` 可避开该环境/shader 编译问题（非玩法缺陷）。探针等待冷却时以 GE 实际移除为准（冷却剩余 0.02s 时 GAS 仍会拒绝激活）。
  - 敌人/Boss 的 Character 自持 ASC 尚未实现（D05）；`GameplayCueNotifyPaths` 未配置的引擎警告仍在；`run_test.py` 报告仍写 `d01-02-` 前缀（仅命名）；`Saved/AshenMCP` 下本地脚本与日志不入库。
- 资源：DS 与两个客户端进程已结束；编辑器保持运行并停在 `L_ProvingGround`（无 PIE、无未保存包）。D03 已提交 `4731e96` 并推送 `origin/main`。
- 下一步：请用户定下一阶段优先级（建议 D02 或 D04）；敌人 ASC 随 D05。

### 2026-12-18 · D01-03 独立 Dedicated Server 验收 · DeepSeek Harness / lead-20261218

- `Source/AshenRelayServer.Target.cs`（新增）：`Type = TargetType.Server`、`BuildSettingsVersion.V7`、`Unreal5_8`、`ExtraModuleNames.Add("AshenRelay")`，供源码版引擎/打包使用。本机构建 `AshenRelayServer Win64 Development` 被 UBT 拒绝：`Server targets are not currently supported from this engine distribution.`；`Engine/Build/InstalledBuild.txt` 为 `UE_5.8`，`BaseEngine.ini` 的 `InstalledPlatformConfigurations` 不含 Server，`Engine/Intermediate/Build/Win64` 无 `UnrealServer` 库。**因此独立 Server 二进制未能在本机产出，受引擎发行版限制，不是项目代码错误。**
- 替代验收路径（未烘焙 DS 模式）：独立进程 `UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=<port> -abslog=...` 作为专用服务器；两个独立 `UnrealEditor.exe <project> 127.0.0.1:<port> -game -windowed -abslog=... -AshenNetProbe` 作为客户端。三进程日志分别落在 `Saved/Logs/DSProbe/{server,client1,client2}.log`；是真实跨进程网络（服务端 NetMode=1，客户端 NetMode=3），不是 PIE 同进程世界。
- 新增观测/开发自动化（Source/AshenRelay）：
  - `AAshenRelayPlayerState::LogAbilitySystemState(Stage)`：输出完整路径+计数的 `[StateDump]`（PlayerState/Pawn/ASC/OwnerActor/AvatarActor/PawnASC/SameASC/AbilityCount/GrantCount/BindCount/ActivationCount/Health/Owner/Connection/ReplicationMode），在 Bind、PrepareForRespawn、ServerRespawnEnd、PostLoginEnd、ClientAcknowledge、ClientProbeBefore/AfterRespawn 调用。
  - `AAshenRelayPlayerController::PlayerTick` 的 `-AshenNetProbe` 开关（`#if !UE_BUILD_SHIPPING`，仅本地客户端）：等待两玩家就绪且本客户端拿到复制技能 → 2s 后打 StateDump → 调 `AshenRespawn()`（真实 Server RPC）→ 新 Pawn 与 ASC Avatar 就绪 1.5s 后打 StateDump 与 `[NetProbe][Complete]`。正常游玩/Shipping 不走此路径。
- 验收脚本：`Saved/AshenMCP/ds_probe.py`（本地辅助，不入库）负责启动、等待、终止三进程并解析日志；**78 项断言全部通过**，报告 `Saved/AshenMCP/Reports/d01-03-ds.json`，日志副本 `Saved/Backups/D01-03-20261218-1700/Logs/`。
- 结果（本次端口 4084）：DS `-server` 监听 4084、`Game class is 'BP_AshenRelayGameMode_C'`；两客户端 `Welcomed by server`；`PostLogin` [(256,0),(257,1)]；服务端 4 次 `PossessedBy` 全 Authority；客户端各 1 次 `AshenRespawn`（NetMode=3 AutonomousProxy HasConnection=1）→ DS 2 次 `ServerAshenRespawn`（NetMode=1 Authority）→ 2 次 `RespawnPlayer`/`PrepareForRespawn` → 2 次 `UnbindAbilitySystem`/新绑定；Pawn 256 `_0`→`_2`、257 `_1`→`_3`，最终 Pawn 在三进程一致；每玩家 ASC 路径在各进程全部 StateDump 中不变、AvatarActor=当前 Pawn、SameASC=1、ASC==PawnASC；服务端 GrantCount=1/AbilityCount=1/BindCount=1，客户端无 GrantStartupAbilities、各 PS BindCount=1；owning client AbilityCount=1，remote simulated proxy AbilityCount=0、Owner=None/Connection=0（预期）；客户端均含 AutonomousProxy 与 SimulatedProxy 日志；无 Fatal/Ensure/Assertion。
- 回归：改动后重跑 `pie_test_respawn`、`pie_test_pair` 均通过；`/Game/AshenRelay` 依赖 7/7、蓝图 5/5 编译通过。
- 未验证/遗留：独立 `AshenRelayServer` 可执行文件与打包在源码版引擎/打包环境未验证（Launcher 引擎限制）；D01-02 留的 D03 规则（冷却/生命/临时状态/死亡）仍待做；`GameplayCueNotifyPaths` 未配置；模板资源清理未做。
- 资源：DS 与两个客户端进程已结束；编辑器已重新打开并停在 L_ProvingGround（无 PIE、无未保存包）。D01 交付已提交 `be08ff3`（`feat: complete D01 co-op framework, GAS ownership and DS acceptance`）并推送 `origin/main`（2026-12-18 17:15）。
- 下一步：D01 行为验收到此满足；在 D02 与 D03 之间由用户选优先级。建议 D03。

### 2026-12-18 · D01-02 GAS 前置：PlayerState ASC、Character 转发、Mixed 复制、重生重绑与清理入口 · DeepSeek Harness / lead-20261218

- 开始前备份到 Saved/Backups/D01-02-20261218-1640（Source/AshenRelay、Content/Python、Tools/AshenMCP、Docs）。
- 构建依赖：`AshenRelay.Build.cs` 新增 GameplayAbilities、GameplayTags、GameplayTasks。
- 新增：
  - `AshenRelayAttributeSet.h/.cpp`：`UAshenRelayAttributeSet` 含 Health/MaxHealth/Stamina/MaxStamina，构造时占位初值 100；每个属性单独 `DOREPLIFETIME_CONDITION_NOTIFY(..., COND_None, REPNOTIFY_Always)`，各自 `OnRep_*` 调 `GAMEPLAYATTRIBUTE_REPNOTIFY` 并打日志。数值与恢复规则仍属 D03。
  - `AshenRelayStarterAbility.h/.cpp`：`UAshenRelayStarterAbility`（UGameplayAbility，InstancedPerActor + ServerOnly）是 D01-02 的长期技能探针：激活时记录 Owner/Avatar、CommitAbility、同帧 EndAbility；用于验证授予/委托/重绑，D03 由正式技能替换。
- 修改：
  - `AshenRelayPlayerState.h/.cpp`：继承 `IAbilitySystemInterface`；构造创建 ASC（`SetIsReplicated(true)`、`SetReplicationMode(Mixed)`）与 AttributeSet（`AddAttributeSetSubobject`），`StartupAbilityClass` 原生默认 StarterAbility。`BindAbilitySystemToAvatar` 校验 `Avatar->GetPlayerState()==this`，仅在 Owner/Avatar 变化时 `InitAbilityActorInfo(this, Avatar)`，日志记录 OwnerActor/AvatarActor/PSOwner/Connection/ReplicationMode；客户端不授予技能。`EnsureStartupAbilitiesGranted` 服务端只执行一次（`bStartupAbilitiesGranted`、StartupGrantCount）；`EnsureAbilityCallbacksBound`/`HandleAbilityActivated` 只绑一次 `AbilityActivatedCallbacks` 并计数。`UnbindAbilitySystemAvatar` 仅在 ASC 当前 Avatar 仍是该 Pawn 时 `InitAbilityActorInfo(this, nullptr)`，否则打 Skipped。`PrepareForRespawn` 预留清理入口：记录 Abilities/ActiveEffects/计数，目前只 `CancelAllAbilities()`。测试用 BlueprintCallable：`ActivateStarterAbilityForTest`、`SetHealthForTest`（走 `AttributeSet->SetHealth` → `SetNumericAttributeBase` 标脏复制），加只读诊断 getter（Owner/Avatar/连接/能力数/授予数/绑定数/激活回调数/四项属性值）。
  - `AshenRelayCharacter.h/.cpp`：继承 `IAbilitySystemInterface`，`GetAbilitySystemComponent()` 转发到 `GetPlayerState<AAshenRelayPlayerState>()->GetAbilitySystemComponent()`（PlayerState 未到返回 null）；`TryBindAbilitySystem` 在服务端 `PossessedBy`（Super 后）、客户端 `OnRep_PlayerState`（Super 后）调用，另在 `OnRep_Controller` 兜底，重复调用安全；`UnPossessed`/`EndPlay` 先保留旧 PlayerState 再调 `UnbindAbilitySystemAvatar`。
  - `AshenRelayGameMode.cpp`：`RespawnPlayer` 在 `UnPossess`/`Destroy` 前对 `PlayerState->PrepareForRespawn(OldPawn)`，其余不变。
- MCP（beta.13，216 工具，详见 Tools/AshenMCP/CHANGELOG.md）：`pie_snapshot` 增加 ASC 字段（asc_pawn/asc_state、asc_owner、asc_avatar、ps_owner、has_connection、ability_count、startup_grant_count、callback_bind_count、activation_callback_count、health/max_health/stamina/max_stamina、player_state_path、pawn_path）；新增 `pie_asc_activate`、`pie_asc_health`；`pie_test_respawn` 扩展为 D01-02 验收（健康探测、3 次技能激活、两轮重生前后 ASC 检查）。
- 实际验证（AshenRelayEditor Win64 Development 编译成功）：
  - `pie_test_pair`：passed（身份/角色/槽位/位置差保持通过）。
  - `pie_test_respawn`：passed。基线 pid 264/265、slot 0/1、Pawn `_0/_1` → client 触发 → `_2/_3` → server 触发 → `_4/_5`。每轮三端：同一世界内 ASC 路径不变、ASC Owner=PlayerState、Avatar=当前 Pawn、PlayerState 与 Character 两个接口（经 `AbilitySystemLibrary` 走 `IAbilitySystemInterface`）返回同一 ASC；服务端 StartupGrantCount=1、每 PlayerState 激活回调 0→1→2→3（每次恰好 +1 且 BindCount 恒为 1）；ability_count：服务端与 owning client=1，simulated proxy=0（ServerOnly 技能不复制给模拟代理，预期）；三端 callback_bind_count 均为 1；Health 100→77 全三端一致（`SetHealthForTest` 后两客户端各触发 `OnRep_Health`，日志 Old=100 New=77），两次重生后仍为 77（D03 才定义恢复规则）；owner 连接：服务端与 owning client 的 PlayerState Owner=PlayerController 且 Connection=1，simulated proxy 的 PS 无 Owner/连接（预期）；退出恢复 L_ProvingGround。报告 `Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`。
  - `test_blueprints`：/Game/AshenRelay/Blueprints 5/5 通过；`test_dependencies`：/Game/AshenRelay 7/7 通过。
  - 编译期修正：`ATTRIBUTE_ACCESSORS` 引擎只在注释里给示例、并未定义，需在属性集头文件自定义宏；`AddAttributeSetSubobject` 传 TObjectPtr 需 `.Get()`。
- 未验证/遗留（按评审“D03 再验证”）：`PrepareForRespawn` 目前只做 `CancelAllAbilities`；冷却延续、生命/体力恢复、死亡/倒地/控制/连招/临时 GE 清理尚未实现；敌人/Boss Character 自持 ASC 未建；未量化队友视角属性更新延迟与复制频率；`GameplayCueNotifyPaths` 未配置（引擎警告，回退扫描 `/Game`）；未做独立 DS 验收。
- 资源：编辑器停在 L_ProvingGround，无 PIE、无未保存包；本轮不再写入。
- 下一步：D01-03 独立 Server Target/DS 验收；D03 按评审补全重生规则并接入正式技能/冷却/生命/死亡；敌人 ASC 随 D03/D05 落地。

### 2026-12-18 · D01-02 设计评审 · Codex / asc-review

已在 Docs/ROADMAP.md 记录评审结论、四项建议及验收条件，并更新 Docs/STATUS.md 的接手入口。本轮仅更新文档，GAS 实现、编译及 PIE 验证留给 DeepSeek。

### 2026-12-18 · 用户确认 ASC 归属与四项设计（补记）

- 用户批准原提议并补充四点：玩家使用 PlayerState 持有 ASC；敌人使用 Character 持有 ASC；双方通过统一接口访问能力系统；重生时保留玩家长期状态，主动清理临时战斗状态。已写入 ROADMAP 决策记录（取代原“待决策”与原“待确认提议”）。
- 截至本条，D01-01 完成并通过双人 PIE 验证；D01-02 能力系统骨架未开始；独立 Server Target 与独立 DS 进程验收未做。具体长期/临时状态清单、接口签名和 ASC 复制模式在 D01-02 开工前先定稿。

### 2026-12-18 · D01-01 角色初始化、PlayerSlot、重生通路与试炼地图 · DeepSeek Harness / lead-20261218

- 开始前已备份原 Demo 地图、外部 Actor、源码与文档到 Saved/Backups/D01-01-20261218-1515（Saved 不入库）。
- C++（Source/AshenRelay）：
  - `AshenRelayGameMode.h/.cpp`：去掉 abstract；构造函数设置 DefaultPawnClass=AAshenRelayCharacter、PlayerControllerClass=AAshenRelayPlayerController、PlayerStateClass=AAshenRelayPlayerState、GameStateClass=AAshenRelayGameState。`PostLogin` 在 Super 前用 `FindFreePlayerSlot` 分配最低空闲 PlayerSlot（PlayerState 在 PC 生成阶段的 InitPlayerState 已通过 GameMode 的 PlayerStateClass 创建），Super 再触发 RestartPlayer→Possess；新增 Logout、RestartPlayer 前后日志、`RespawnPlayer`（UnPossess→Destroy 旧 Pawn→RestartPlayer，保留 Controller/PlayerState）。
  - `AshenRelayPlayerState.h/.cpp`（新增）：继承 APlayerState；复制属性 `PlayerSlot`（ReplicatedUsing=OnRep_PlayerSlot，-1 表示未分配）；服务端 `SetPlayerSlot` 带 HasAuthority 保护、`GetPlayerSlot`（BlueprintPure）、OnRep 与 BeginPlay 日志。
  - `AshenRelayGameState.h/.cpp`（新增）：继承 AGameStateBase；D01 只建立类型边界与日志，重写 AddPlayerState/RemovePlayerState/BeginPlay，观察服务端与两个客户端的玩家列表。
  - `AshenRelayPlayerController.h/.cpp`：保留输入映射与触屏逻辑；增加 BeginPlay、OnPossess、OnUnPossess、AcknowledgePossession、EndPlay 日志；新增开发用 Exec `AshenRespawn` → `ServerAshenRespawn`（Server, Reliable）→ GameMode::RespawnPlayer。编辑器 Python 调用处于 FEditorScriptExecutionGuard 中，会让 Server RPC 被判定为本地调用，因此 Exec 用 SetTimerForNextTick 延后一帧再发 RPC；PIE 控制台与编辑器自动化均可走通。
  - `AshenRelayCharacter.h/.cpp`：去掉 abstract；保留模板移动/镜头/输入；增加 UnPossessed、OnRep_Controller、OnRep_PlayerState、EndPlay 日志（PossessedBy/BeginPlay 扩展 PlayerSlot/Controller）。所有 `[PIE Net]` 日志的 World 字段改为完整世界路径，便于区分 UEDPIE_0/1/2。
- 内容与配置：
  - 新增 `/Game/AshenRelay/Blueprints/BP_AshenRelay{GameMode,GameState,PlayerState,PlayerController,Character}`。GameMode、Character、PlayerController 由 BP_ThirdPerson* 复制（保留网格/动画/输入资源），GameState、PlayerState 以原生类为父类创建；BP_AshenRelayGameMode 的 DefaultPawnClass/PlayerControllerClass/PlayerStateClass/GameStateClass 指向上述自有蓝图。原模板蓝图与 /Game/Variant_* 未删除。
  - 地图 `/Game/AR_Decode/Maps/Demo` 经 WorldPartitionRenameDuplicateBuilder 命令重命名为 `/Game/AshenRelay/Maps/L_ProvingGround`（保留 128 个 Actor 及外部 Actor/Objects）；HLOD 层 `Demo_HLOD0_Instancing` 移到 `/Game/AshenRelay/Maps/HLODLayer_ProvingGround` 并修复地图引用；旧 Demo 重定向器与旧空目录已删除。地图 WorldSettings 的 GameMode Override = BP_AshenRelayGameMode_C。
  - `Config/DefaultEngine.ini`：GameDefaultMap/EditorStartupMap 改为 L_ProvingGround；GlobalDefaultGameMode 改为 BP_AshenRelayGameMode_C。
- AshenMCP（beta.12，共 214 个工具，详见 Tools/AshenMCP/CHANGELOG.md）：新增 world_settings、set_world_game_mode、bp_class_set、pie_respawn、pie_test_respawn、asset_move、asset_delete；bp_create 支持 /Script/Module.Class 原生父类；pie_snapshot 增加 player_slot/player_state/pawn_class；network_report 增加槽位一致性检查与 State 类输出；editor_call 请求有效期 6s→30s、等待 45s，修复首次 PIE 启停卡顿导致请求过期超时。
- 实际验证（2026-12-18，AshenRelayEditor Win64 Development 编译成功）：
  - `pie_test_pair`：passed。3 个 PIE 世界（1 server + 2 clients）、2 个 PlayerId、每客户端 1 自主 + 1 模拟代理、PlayerSlot 0/1 三端一致、PlayerState 全为 BP_AshenRelayPlayerState_C、位置差 0 cm；退出后回到 L_ProvingGround。报告 Saved/AshenMCP/Reports/d01-01-pair.json。
  - `pie_test_respawn`：passed。基线 Pawn `_0/_1`；client 端 `AshenRespawn`（NetMode=3，AutonomousProxy，HasConnection=1）经 Server RPC 到服务器（ServerAshenRespawn NetMode=1，Authority）→ 新 Pawn `_2/_3`；server 端触发 → `_4/_5`。两轮中 PlayerId（258/259）与 PlayerSlot（0/1）不变，三端角色仍为 authority/autonomous/simulated；报告 Saved/AshenMCP/Reports/d01-01-respawn.json。
  - 日志（Saved/Logs/AshenRelay.log，副本在 Saved/Backups/.../Logs）：`Game class is 'BP_AshenRelayGameMode_C'`；服务端每个 PlayerState 只 SetPlayerSlot 一次，两个客户端各 OnRep 一次；Pawn `_2`~`_5` 在每个 PIE 世界各 BeginPlay 一次；旧 Pawn 均出现 UnPossessed + EndPlay(Destroyed)。EndPlay 时 PlayerId=-1 属预期：UnPossessed 先清空 Pawn 的 PlayerState。
  - `test_blueprints`：/Game/AshenRelay/Blueprints 的 5 个蓝图编译通过；`test_dependencies`：/Game/AshenRelay 的 7 个资产依赖通过（修复后不再把 World Partition 外部 Actor 包误报为缺失）。`test_suite` 与性能采样未在本轮重跑。
  - 编译过程中修过 C4458 变量遮蔽（GameState/PlayerState/OldPawn）与 ENetMode 不能直接 UEnum::GetValueAsString 的问题，最终无错误。
- 未验证/遗留：死亡触发与延迟重生未接（当前用开发命令/BlueprintCallable 入口）；没有独立 Server Target，未做真 DS 进程验收；GAS 尚未接入；ASC 归属待用户确认；模板 BP_ThirdPerson* 与 Variant_* 保留未清；重命名后 HLOD 只做了引用扫描与编辑器加载，未进游戏验证远景 HLOD 表现。编辑器当前停在 L_ProvingGround（无未保存包、无 PIE），本轮结束不再写入；可自行关闭。
- 下一步：用户确认 ASC 归属 → D01-02 接入 GAS；D03 死亡流程接 RespawnPlayer；补 Server Target 后做独立 DS 验收。

### 2026-12-18 · 建立协作基线 · Codex

- 本地 main 的基线提交为 ecdd5b1。建立记录时已有未提交的 .gitignore、AshenRelay.uproject、标签配置、测试资源、Python、Plugins 和 Tools。其他工作区接手前用 git status -sb 核对，不能仅凭该提交复现本地状态。
- 已核对源码中 GameMode 的 PostLogin 和 Character 的 BeginPlay、PossessedBy 日志。以下测试沿用本次会话此前的实测结果。
- AshenMCP beta.11 共 207 个工具。pie_test_pair 通过，pie_test_replication 使用 BP_K2RelayProbe，服务器、拥有者、观察者的测试值经 10 次扣减从 100 一致降到 0。实际角色伤害、重生和 GAS 联网激活尚未验证。
- 测试目录 42 个资产依赖检查和 19 个蓝图编译通过。120 次编辑器 Slate 回调间隔 P95 为 125 ms，超过示例预算 33.33 ms。游戏帧耗时待独立采样。

后续按日期、任务号、负责人追加记录，写明改动文件与原因、验证条件和结果、遗留问题及下一步。同步更新页首当前阶段和下一步。
