# 灰烬链接 · Demo 开发方向

目标是用 UE 5.8 和 Dedicated Server 做双人合作动作 RPG，展示 Gameplay 架构与网络同步。优先用 C++ 实现核心规则，蓝图和数据资源负责表现与可调参数。先完成两人能一起打完的一场战斗，再评估扩展内容。

## 建议阶段与验收

下表用于安排工作，实际进度见 [STATUS.md](STATUS.md)。阶段号固定，插入任务使用子编号。涉及联机的验收要同时观察服务器、拥有者和另一客户端。

| 编号 | 范围 | 最低验收目标 |
| --- | --- | --- |
| D01 | Gameplay 框架与角色初始化 | 两人加入同一 DS，身份、控制权与角色对应正确，重生后重新建立关联 |
| D02 | 移动、闪避、锁定和摄像机 | 双方能看见对方移动和闪避，锁定切换仅影响本地镜头 |
| D03 | GAS 属性、技能、伤害和死亡 | 服务端校验消耗与冷却，双方看到一致的生命值和死亡结果 |
| D04 | 普攻连段、命中和受击 | 同一攻击窗口对同一目标按设计结算，延迟下可复查命中与表现 |
| D05 | 敌人决策与 Boss | 两人能观察到一致的目标切换、招式和阶段变化 |
| D06 | 双人协作 | 至少一种配合机制能改变战局，验证成功和中断路径。候选为救援或协同破防 |
| D07 | UI、反馈与优化 | 双人完整战斗可重复，记录弱网条件、游戏帧耗时和同步问题 |
| D08 | 作品展示 | 可复现的运行说明、演示录像和技术复盘能对应到实现与测试 |

<a id="d09-d15"></a>
## D09–D15 路线（D09 已完成并随 v0.2.0 发布，D10–D15 待确认）

基线为 `v0.1.0`；`v0.2.0` 已交付 D09 双人完整对局。D01–D08 保留原编号，采集问题作为 D08 子任务处理，见[审查与任务清单](REVIEW-v0.1.0.md)。以下顺序供排期，实际接手和占用以 [STATUS.md](STATUS.md) 为准。

| 阶段 | 玩家体验或工程目标 | 建议验收 |
| --- | --- | --- |
| D09 | 双人准备、倒计时、战斗、胜负结算、再战 | 两名玩家用正常输入连续完成三局，覆盖胜负与再战。无控制台生成、探针传送或测试补血。三端局号、阶段和结果一致 |
| D10 | 独立 DS、弱网和可复现构建 | 独立服务端加两个独立客户端复跑 D09。分别记录正常、延迟、丢包配置和结果。独立核验 Server 构建、烘焙、打包及启动，环境不足时单列阻塞 |
| D11 | 攻击手感、动作、特效与音效 | 双方核对命中、受击、打断和预警的视听时机，延迟下无重复伤害或残留表现 |
| D12 | 技能体系与角色差异 | 两名玩家使用不同技能配合，核对服务器消耗、冷却、死亡重生与双方可见反馈 |
| D13 | 正式战斗区域与关卡流程 | 双人从出生点到战斗区完成一局，验证坡地、障碍、视线、追击和重生点 |
| D14 | Boss 招式与协作策略 | 新招式有可读预警与应对办法，验证配合成功、失败和中断，回归原破防机制 |
| D15 | 正式 UI、优化、打包和展示 | 多分辨率与 DPI 实看 HUD，记录帧耗时和同步偏差，交付可复跑版本、带声音的实机录像及复盘 |

### D09 任务拆分与依赖（已完成，v0.2.0）

已确认 2026-12-20 的流程为等待两人（第三人旁观，可扩展多人）→ 双方准备 → 倒计时 → 战斗 → 胜利或失败 → 双方再战；单人重生 5 秒，全员同时死亡立即团灭判负；同帧 Boss 死亡与全员死亡按胜利优先并进入特殊胜利结局「余烬同归」；对局中掉线保留槽位 10 秒供重连，超时判负；只在等待/准备阶段允许补位；个人统计服务端累计、结算只读展示；调试生成入口与正式流程分离。详见 [D09-00-RULES.md](D09-00-RULES.md)。每个子任务合并后在 STATUS 记录结果。

| 编号 | 建议责任范围 | 依赖与验收 |
| --- | --- | --- |
| D09-00 | 集成会话整理规则、状态转换表和接口 | 已完成（2026-12-20）：用户确认 Q1–Q8 与特殊胜利结局描述，见 [D09-00-RULES.md](D09-00-RULES.md) |
| D09-01 | 服务端 GameMode、GameState，含人数边界 | **已完成（2026-12-20，v0.2.0，含 D09-01a 与 01b）**：服务端判定入场、倒计时、生成 Boss、结算（含「余烬同归」与统计累计）和重置，GameState 复制局号、阶段、截止时间和结果。验证第三人旁观、5 秒重生、宽限重连/掉线判负、补位、重复开战与每局只结算一次 |
| D09-02 | PlayerController、PlayerState | **已完成（2026-12-20，v0.2.0）**：客户端请求准备、取消、再战/重连，服务端验证身份、局号和阶段，复制准备/旁观状态与个人统计。重复请求或上一局请求不得触发新局 |
| D09-03 | 客户端 HUD 与交互 | **已完成（2026-12-20，v0.2.0）**：读取复制状态与服务器时间，显示等待、倒计时、胜负（含特殊胜利「余烬同归」）、再战、统计与旁观提示。中途取消或断线后两端提示一致 |
| D09-04 | 集成验收与 AshenMCP 回归 | **已完成（2026-12-20，v0.2.0）**：合并 01–03 后执行。验证三局、倒计时中断、5 秒重生与团灭、同帧特殊胜利、掉线宽限/重连与补位、再战清理，检查旧 Boss、计时器、临时效果和 HUD 残留。保留正常输入实测与自动化两类证据 |

现有 `-AshenBoss` 启动参数、PIE 控制台入口和自动化生成逻辑与正式开战流程分开验证，避免重复生成（已确认 Q8-A）。敌人优先锁定已确认（2026-12-20：无敌人时回退队友）并实现，见审查表 D02-01。

D09-00 的已确认规则、同帧结算优先级、特殊胜利结局「余烬同归」、状态机、接口边界与验收矩阵见 [D09-00-RULES.md](D09-00-RULES.md)。

## 决策记录

- 2026-12-20 D09-01 至 04 落地。服务端 GameMode 统一推进准备、3 秒倒计时、战斗、帧尾结算、10 秒宽限和再战。为在重连与旁观时保持完整结果，确认状态和统计放入 GameState 的每槽位数组，随局号和阶段复制。PlayerState 保存身份和 ASC，PlayerController 校验请求来源并交给 GameMode 判定，HUD 只读。掉线后按有效 UniqueNetId 恢复原 PlayerState、重建 Pawn。双客户端三局和模拟断线覆盖范围见 [D09 规则](D09-00-RULES.md)，真实断线留给独立进程复测。

- 2026-12-20 D09-01a 落实已确认的准入规则。GameMode 在 PostLogin 分配有限槽位，超额玩家使用 UE 只旁观模式，重生入口再次校验。GameState 复制人数、容量和等待/准备阶段，客户端读取，避免将没有战斗 Pawn 的旁观者计入开局人数。默认重生改为 5 秒。完整对局裁定和重连保留仍待后续子任务。

- 2026-12-20 **已确认并实现**（D02-01 锁定策略）。用户确认选 A：敌人优先，无敌人时回退队友。范围 20 m 内时，`Lockable` 非玩家候选（敌人/探针靶）存在则只在其中按距离升序循环，否则回退到存活队友；镜头仍只改本地拥有者 `CameraBoom`，不复制、不影响命中。实现于 `Source/AshenRelay/AshenRelayCharacter.cpp`（`CycleLock` 分组候选、`QueuePieAction` 新增探针动作 `target_side`），工具 beta.24 新增 `pie_test_lock`（233 工具）并更新 `pie_test_actions`。实测 `pie_test_lock`、`pie_test_actions`、`pie_test_enemy` 全部通过（详见 [STATUS.md](STATUS.md) 最新交接）。
- 2026-12-20 **已确认**（D09-00 规则，用户逐项确认 Q1–Q8）。Q1-C 第三人旁观且规则可扩展到多人（`MaxCombatants` 默认 2，可配置）；Q2-A 保留单人重生、改为 5 秒，全员同时死亡团灭判负；Q3-A 同帧胜利优先并新增特殊胜利结局「余烬同归」（`Result=Victory` + `LastEmber`，只影响结局表现与记录）；Q4-B 掉线保留槽位与状态 10 秒供重连，超时按 A 处理；Q5-B 只在等待/准备阶段允许补位，对局中槽位锁定；Q6-A 双方确认再战并清场；Q7-B 服务端累计并复制伤害/破防贡献/破防触发/死亡次数，结算只读展示；Q8-A 调试入口与正式流程严格分离。详见 [D09-00-RULES.md](D09-00-RULES.md)；D09-01/02/03/04 已按此实施并随 v0.2.0 发布，实测范围见 [STATUS.md](STATUS.md) 最新交接。
- 2026-12-20 **已确认**。为让双人无需调试指令完成整局，D09 由 GameMode 裁定对局，GameState 复制共享状态（局号、阶段、截止时间、结果、特殊胜利标记），PlayerState 保存槽位/准备/统计，客户端只发请求并显示结果。影响开战、重生（5 秒）、掉线宽限与补位、再战清理和 HUD。D10–D15 为后续候选顺序，原项目目标不变。

- 2026-12-18 整理既定方向。采用 UE Dedicated Server，服务端裁定战斗结果，客户端处理输入和本地表现。先做合作战斗，以双人 PIE 为日常联调入口。
- 2026-12-18 工具与玩法分别验收。AshenMCP 的版本和十批历史在 [工具更新日志](../Tools/AshenMCP/CHANGELOG.md)。测试资源集中在 /Game/AshenMCP_Test，正式玩法应使用项目自己的资源与属性集。
- D01 的 ASC 归属详见下方 D01-02 评审。
- 2026-12-18 D01-01 角色初始化落地。GameMode 仅在服务端运行，负责选择类、分配玩家槽位、登录/登出与重生流程；GameState 复制到客户端，保存玩家列表与后续对局共享状态；PlayerState 保存跨重生保留的玩家身份（PlayerId、PlayerSlot），Pawn 是可销毁重建的化身；PlayerController 负责本地输入映射与客户端→服务端请求；Character 只承担移动、镜头与输入绑定。项目自有蓝图集中在 /Game/AshenRelay/Blueprints，由 BP_AshenRelayGameMode 组装；试炼地图 /Game/AshenRelay/Maps/L_ProvingGround 在 WorldSettings 覆盖 GameMode，并在 GameMode 蓝图中指定 Pawn/Controller/PlayerState/GameState 的自有蓝图子类。C++ 构造函数仍设置原生类默认值，保证不依赖内容也能运行。
- 2026-12-18 原提议（D01-01，DeepSeek）：玩家 ASC 放在 AAshenRelayPlayerState，敌人按化身独立持有 ASC。
- 2026-12-18 D01-02 实施落地（DeepSeek，按 Codex 评审）：玩家 ASC 与 `UAshenRelayAttributeSet` 挂在 `AAshenRelayPlayerState`；`AAshenRelayCharacter` 实现 `IAbilitySystemInterface` 并转发到同一 ASC（PlayerState 未到返回空）。服务端在 `PossessedBy`、客户端在 `OnRep_PlayerState`（`OnRep_Controller` 兜底）的 Super 之后调用 `InitAbilityActorInfo(PlayerState, this)`，重复进入安全、换 Pawn 重绑；旧 Pawn 解绑前比对 ASC 当前 Avatar 是否仍是自己。长期初始技能只由服务端授予一次。玩家 ASC 使用 Mixed 复制，AttributeSet 每个属性单独 RepNotify；`RespawnPlayer` 在解绑旧 Pawn 前调用 `PrepareForRespawn`（D01-02 只取消进行中技能，D03 按评审补全规则）。验收结果见 [STATUS.md](STATUS.md)。
- 2026-12-18 D01-03 独立 Dedicated Server 验收（DeepSeek）：新增 `Source/AshenRelayServer.Target.cs`（TargetType.Server，供源码版引擎/打包使用）。本机 Launcher 安装版 UE 5.8 不提供 Server target 构建支持（UBT: “Server targets are not currently supported from this engine distribution.”，且无 UnrealServer 库），因此 D01 的“同一台 DS”验收采用 Epic 文档的未烘焙 DS 模式：独立 `UnrealEditor.exe <project> <map> -server -port=N` 进程 + 两个独立 `UnrealEditor.exe <project> 127.0.0.1:N -game` 客户端（真实跨进程网络，DS NetMode=1 / 客户端 NetMode=3）。验收通过：两玩家加入、身份/槽位、Authority 与自主/模拟代理、client 触发重生经 Server RPC 到 DS、ASC 持久/接口一致/授权与委托不重复、最终 Pawn 三进程一致。独立 Server 可执行文件/打包留待源码版引擎或打包环境验证；D01 行为验收已满足。
- 2026-12-18 D03 战斗与重生规则落地（DeepSeek，用户确认 D01 行为验收后授权直接开始 D03）：核心战斗规则与重生清理策略继续由 C++ 原生类与原生 GE 实现，不依赖内容资产，服务端权威。技能 `UAshenRelayStrikeAbility`（ServerOnly、InstancedPerActor）走 GAS Cost/Cooldown/CommitAbility，消耗 -20 Stamina、冷却 5s、伤害 40，死亡/倒地/眩晕标签阻断激活；伤害通过 `DamageEffect` 的 `Data.Damage` SetByCaller 与 `IncomingDamage` meta 属性结算，目标死亡后拒绝后续伤害；死亡 GE 授予 `State.Dead` 并阻止后续技能/伤害。重生清理由 GE 的 AssetTag 声明式决定：带 `Effect.Respawn.Persist` 的效果保留剩余时间（冷却），其余默认清除（死亡/倒地/控制/连招/临时增益）；`PrepareForRespawn` 取消进行中技能、按策略清理、恢复 Health/Stamina，GameMode 在死亡 3s 后自动销毁旧 Pawn 并重生新 Pawn。风险/影响：原生 GE 组件改用 `CreateDefaultSubobject` 注册（避免 CDO 构造期 `NewObject` Fatal）；敌人/Boss 的 Character 自持 ASC 仍留待 D05，后续 D04 连段命中与 D06 救援需沿用 `State.*` 标签和 `Effect.Respawn.*` 约定。详见 [STATUS.md](STATUS.md) 的 D03 交接记录。

- 2026-12-19 D04 实现记录（不改变阶段目标）。为使普通攻击与 D03 的 5 秒冷却 Strike 分离，Character 在服务器按 Pawn 生命周期管理三段计时、缓存和同窗去重，复用 GAS 伤害和 State.Combo。玩家 ASC 跨重生存在，PlayerState 一次绑定生命变化并按当前 Avatar 分发受击。服务器取消连段，客户端根据同步到的生命下降播放受击。攻击起停使用非可靠组播，仅负责表现。多次伤害合并复制可能只出现一次受击，丢包下动画可能缺失，服务端结算不依赖动画。具体数值为试调值。

- 2026-12-19 D05 首个近战敌人按 ASC 归属评审落地。AAshenRelayEnemy 自持 Minimal ASC 和属性集，服务器选择可见玩家、追击、锁定本次攻击对象，在命中时复查距离、朝向及遮挡。客户端通过复制的目标、招式、阶段、命中次数和生命值表现战斗。GameMode 通过 -AshenEncounter 按局生成一次，默认不开启，便于保留既有试炼场回归基线。当前仅覆盖开阔场地直线追击，Boss 专属机制仍待开发。

- 2026-12-19 D05 Boss 从近战敌人派生，共用服务器移动、视线、死亡与 GAS。AttributeSet 只在伤害实际扣血后广播伤害来源和净值，Boss 按玩家化身记录衰减仇恨，结合距离选人。服务器在起手后固定朝向，命中时按范围、角度和遮挡逐人复查。预警边界与判定共用几何参数，客户端按 GameState 同步时钟显示倒计时。试炼场默认不自动生成，使用 -AshenBoss 进入单次遭遇。

- 2026-12-19 D06 协同破防落地（不改变阶段目标）。AAshenRelayEnemy 新增 `Broken` 动作与 `GetIncomingDamageMultiplier` 虚接口（基础值 1，Boss 在 Broken 时返回 1.5），角色普攻经该接口取倍率。AAshenRelayBoss 在 Quake/Cleave 预警期间按攻击者去重记录贡献者，两名不同玩家各命中一次即由服务端打断当前技能并进入 3 秒 Broken（停止行动、受伤 ×1.5），到期进入 Recover；Broken 结束后 4 秒不再累计破防。仅一人命中或技能自然结算清空进度（失败）；半血 Shift 或贡献者死亡/失去 Pawn 清空进度并计为中断。`BreakProgress`、`BreakCount`、`BreakInterruptedCount`、`BrokenUntil` 与 `Action` 复制到三端，客户端经 `OnRep_Action` 清除预警实例并播放受击动画；破防判定与伤害倍率只在服务端生效。AshenMCP beta.19 新增 `pie_test_break` 与 Boss 快照字段。数值为试调值；渲染画面、命中帧对齐、复杂地形、丢包与独立 DS 属后续验收。

- 2026-12-19 D07 UI、反馈与性能观测落地（不改变阶段目标）。新增 `AAshenRelayHUD`（`AHUD` 子类）只在本地网络客户端（`IsLocalPlayerController()` 且 `NetMode==NM_Client`）由 `AAshenRelayPlayerController::BeginPlay` 替换默认 HUD 后创建；它只读取已复制数据绘制本地/队友生命与体力、Boss 血条/阶段/动作/预警倒计时/协同破防进度与 Broken 倒计时、本地帧耗时与 Ping，不承载任何规则，服务端世界不创建。`AAshenRelayGameState` 每帧采样本地帧间隔（4096 样本滚动窗口，本地非复制）并提供 avg/P95/max/FPS/慢帧数与 `ResetFrameStats`，每 600 帧记录 `[FrameStats]` 日志。`AAshenRelayEnemy` 增加只读 `GetEnemyMaxHealth` 供 HUD 与诊断读取 Boss 上限。AshenMCP beta.20 新增 `pie_hud`、`pie_frame_stats`、`pie_test_battle`，在干净试炼场同一 PIE 局内连续两轮完整 Boss 战斗并逐阶段比对两客户端 HUD 与三端复制状态，记录常规与 `-PktLag=60` 的 Ping、帧耗时和跨端位置差。HUD 为 Canvas 绘制，未验证像素级视觉效果、独立 DS、丢包或复杂地形。

- 2026-12-19 D08 作品展示交付（不改变阶段目标与权威模型）。新增 `Docs/DEMO.md`（可复现运行说明、演示媒体索引、按 D01–D08 阶段对照实现与实测数据的技术复盘、未验证项）与 `Docs/Demo/`（6 张客户端视口截图 + 76 帧 `battle_demo.gif`）。采集能力放在已有编辑器开发插件 `AshenMCPBridge`：`UAshenBridgeLibrary::CaptureViewport/CaptureViewportSequence` 在目标 PIE 客户端 `UGameViewportClient::OnViewportRendered` 中读取该世界 `FViewport` 渲染目标并保存 PNG（不经 Slate 全窗口截图，不含编辑器 UI），委托移除延后一帧以避免闭包提前释放。`AAshenRelayHUD::DrawHUD` 仅调整为自适应两列/堆叠布局（宽 ≥840 左玩家列、右 Boss/性能；窄视口依次堆叠），`GetHudSnapshot()` 与规则逻辑不变。`QueuePieAction` 的 `TeleportTo` 零位移返回值误判改为校验瞬移后实际位置，仅影响 `WITH_EDITOR` PIE 探针。AshenMCP beta.21 新增 `pie_screenshot`、`pie_record`、`pie_test_demo`（共 231 工具），需重建桥接插件并重启编辑器。最终构建实测：`pie_test_demo` 0 issues；`pie_test_battle` 连跑两次、`pie_test_break`、`pie_test_respawn`、`pie_test_pair`、`pie_test_actions`、`pie_test_combo`、`pie_test_enemy`、`pie_test_boss` 与依赖/蓝图检查全部通过，详见 `Docs/STATUS.md` D08 交接。GIF 中 HUD 帧耗时含采集开销，不作为性能数据。
- 2026-12-19 D08 演示 MP4 补录（不改变阶段目标、实现与权威模型）。用户安装 FFmpeg（9.1）后复跑 `pie_test_demo`：passed=true、0 issues，6 张截图 + 75 帧序列（实测平均间隔约 0.128 s、总长 9.47 s）；用 libx264 将序列编码为 `Docs/Demo/battle_demo.mp4`（640×482、60 fps CFR、yuv420p、9.38 s、无音轨，源帧约 8 fps 重复补帧）。仍为 PIE 探针驱动、无音频或人工实机录像；丢包、复杂地形、独立 DS 复跑与其他分辨率 HUD 仍未验证。详见 `Docs/STATUS.md` 最新交接与 `Docs/DEMO.md`。

## D01-02 ASC 归属评审

2026-12-18 · Codex 评审通过，交由 DeepSeek 实施。RespawnPlayer 销毁旧 Pawn 并保留 PlayerState。玩家由 AAshenRelayPlayerState 持有 ASC 和 AttributeSet，OwnerActor 为 PlayerState，AvatarActor 为当前 Character。普通敌人和 Boss 后续由各自 Character 持有 ASC，两者均指向自身。

1. **重生策略**。服务端保留长期技能和剩余冷却，取消旧角色的动作技能，清理死亡、倒地、控制效果及连招，按规则恢复生命和体力。临时增益按效果配置决定去留。D01 预留清理入口，D03 验证具体规则。
2. **绑定时机**。服务端在 Character::PossessedBy、客户端在 OnRep_PlayerState 调用 Super 后尝试初始化。引用就绪时调用 InitAbilityActorInfo(PlayerState, this)。重复进入应安全，换 Pawn 必须重绑。长期技能仅由服务端授予一次。旧 Pawn 解绑前检查当前 AvatarActor 仍是自己，避免误清新绑定。
3. **统一访问**。PlayerState 和玩家 Character 都实现 IAbilitySystemInterface。Character 转发到 PlayerState 的同一个 ASC，PlayerState 尚未到达时允许返回空。伤害系统通过目标 Actor 的接口统一获取 ASC。
4. **复制策略**。玩家优先评估 Mixed，核对 PlayerState 的 Owner 链与客户端连接。敌人和 Boss 后续评估 Minimal。单独配置属性复制和 RepNotify，测量队友视角的更新延迟后再调整网络更新频率。

**D01-02 验收**。双人 PIE 分别从客户端和服务端触发重生。按世界和 PlayerId 核对同一世界内 ASC 实例持续存在、AvatarActor 切换到新 Pawn、两个接口返回同一实例，且技能授予和委托无重复。D03 再验证冷却延续、生命恢复和临时状态清除。

**实施状态（DeepSeek，2026-12-18）**：已按上述四项建议实现并通过 `pie_test_respawn`；`pie_test_pair`、蓝图编译与依赖检查也通过。冷却延续、生命恢复、临时状态清除与敌人/Boss 的 ASC 仍按评审留待 D03/D05；队友视角更新延迟待量化。详见 [STATUS.md](STATUS.md) 的 D01-02 交接记录。

## D01-03 独立 Dedicated Server 验收记录

2026-12-18 · DeepSeek。目标：用独立进程的专用服务器 + 两个独立客户端复测加入、身份/控制权映射与重生重绑（含 D01-02 的 ASC 检查），不再是 PIE 同进程世界。

- **Server 目标**：`Source/AshenRelayServer.Target.cs` 按 `TargetType.Server` 配置并能被 UBT 识别。本机为 Epic Launcher 安装版 UE 5.8（`InstalledBuild.txt`=UE_5.8），UBT 直接拒绝构建 Server target，且引擎目录没有 `UnrealServer` 库；这属于引擎发行版限制，不是项目代码错误。源码版引擎或打包环境需要另行验证 `AshenRelayServer` 可执行文件与 `BuildCookRun`。
- **本机验收方式（未烘焙 DS 模式）**：`UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=<port>` 作为独立 Dedicated Server 进程；两个 `UnrealEditor.exe <project> 127.0.0.1:<port> -game -windowed -AshenNetProbe` 作为独立客户端。服务端监听端口（`IpNetDriver listening on port`），客户端 `Welcomed by server`；DS 端 `NetMode=1`，客户端 `NetMode=3`。
- **观测/自动化**：`AAshenRelayPlayerState::LogAbilitySystemState` 在关键节点输出完整路径与计数的 `[StateDump]`；`AAshenRelayPlayerController` 的 `-AshenNetProbe` 开发开关（非 Shipping）让每个本地客户端等待就绪后走真实 `AshenRespawn` Server RPC，并在重生前后打 StateDump。正常游玩不使用该开关。
- **结果**：`Saved/AshenMCP/ds_probe.py` 启动/停止三进程并解析日志，78 项断言全部通过（报告 `Saved/AshenMCP/Reports/d01-03-ds.json`，日志在 `Saved/Logs/DSProbe/` 与 `Saved/Backups/D01-03-20261218-1700/Logs/`）。核对：PostLogin 两玩家→slot 0/1；服务端 4 次 Authority PossessedBy（初始+重生）；每客户端各 1 次 AshenRespawn（AutonomousProxy）→ DS 2 次 ServerAshenRespawn（Authority）→ 2 次 PrepareForRespawn/RespawnPlayer；Pawn 256 `_2`、257 `_3` 最终三进程一致；同一世界 ASC 路径不变、AvatarActor=当前 Pawn、SameASC=1、GrantCount=1（每服务端 PlayerState 一次）、BindCount=1；owning client AbilityCount=1，simulated proxy AbilityCount=0 且无 Owner/连接（预期）。
- **回归**：改动后 `pie_test_respawn`、`pie_test_pair` 仍通过；蓝图编译 5/5、依赖检查 7/7。改动未引入新的 MCP 工具（仍为 beta.13，216 个）。

## D03 GAS 战斗与重生策略记录

2026-12-18 · DeepSeek（用户确认 D01 验收后授权直接开始 D03）。D03 验收目标：服务端校验消耗与冷却，双方看到一致的生命值和死亡结果；重生保留长期技能/剩余冷却、清理临时战斗状态并恢复资源。

- **网络权威与执行**：消耗、冷却、伤害、死亡、自动重生全部在服务端决定。`UAshenRelayStrikeAbility` 为 ServerOnly/InstancedPerActor，客户端不本地扣血/扣体力；状态经 AttributeSet RepNotify 与 `bIsDead` RepNotify 复制到 owning client 与 simulated proxy。客户端死亡时由 `OnRep_IsDead` 触发本地移动锁定，服务端同样锁移动。
- **数值/标签约定**：Strike 消耗 20 Stamina（GE 修正为 -20，满足 `CheckCost` 的 `Current+Cost>=0`）、冷却 5s（HasDuration，授予 `Cooldown.Strike`）、伤害 40（Instant + `Data.Damage` SetByCaller → `IncomingDamage` meta → Health）；死亡为 Infinite GE 授予 `State.Dead`；`State.Downed`/`State.Control.Stunned`/`State.Combo` 由 60s 临时 GE 授予；临时体力增益 60s MaxStamina +20。所有原生 GE 继承 `UAshenRelayGameplayEffectBase`，组件以默认子对象创建并加入 `GEComponents`。
- **死亡流程**：Health 归零时 `OnHealthDepleted` → PlayerState 应用 DeathStateEffect、取消进行中技能并通知 GameMode；GameMode 的 `RespawnDelay=3s` 定时器到期后 `RespawnPlayer`。带 `State.Dead` 的目标拒绝后续 `ApplyDamage` 与技能激活（目标或自身均校验）。
- **重生清理策略**：`PrepareForRespawn` 先 `CancelAllAbilities`，再遍历活动 GE：AssetTags 含 `Effect.Respawn.Persist` 的保留（冷却效果连同剩余时间继续计时），其余全部移除（死亡、倒地、控制、连招、临时增益）；随后清 Dead 状态、`IncomingDamage=0`、Health/MaxHealth 与 Stamina/MaxStamina 恢复满值。旧 Pawn 销毁、新 Pawn 走原 RestartPlayer 绑定同一 ASC。测试探针 `-AshenD03Probe` 仅在非 Shipping 且显式参数下启用。
- **验收结果**：双人 PIE `pie_test_respawn`/`pie_test_pair` 通过；独立未烘焙 DS（`UnrealEditor.exe -server` + 两个 `-game -d3d11` 客户端）66/66 断言通过；依赖 7/7、蓝图 5/5。报告与细节见 [STATUS.md](STATUS.md) 的 D03 交接记录与 `Saved/AshenMCP/Reports/d03-ds.json`。
- **未决/后续**：独立 Server 可执行文件与打包待源码版引擎验证；敌人/Boss 的 Character 自持 ASC（Minimal 复制）留待 D05；D04/D06 新增效果应继续用 AssetTag `Effect.Respawn.Persist`/`Clear` 声明重生去留。
