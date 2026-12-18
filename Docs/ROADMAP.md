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

## 决策记录

- 2026-12-18 整理既定方向。采用 UE Dedicated Server，服务端裁定战斗结果，客户端处理输入和本地表现。先做合作战斗，以双人 PIE 为日常联调入口。
- 2026-12-18 工具与玩法分别验收。AshenMCP 的版本和十批历史在 [工具更新日志](../Tools/AshenMCP/CHANGELOG.md)。测试资源集中在 /Game/AshenMCP_Test，正式玩法应使用项目自己的资源与属性集。
- D01 的 ASC 归属详见下方 D01-02 评审。
- 2026-12-18 D01-01 角色初始化落地。GameMode 仅在服务端运行，负责选择类、分配玩家槽位、登录/登出与重生流程；GameState 复制到客户端，保存玩家列表与后续对局共享状态；PlayerState 保存跨重生保留的玩家身份（PlayerId、PlayerSlot），Pawn 是可销毁重建的化身；PlayerController 负责本地输入映射与客户端→服务端请求；Character 只承担移动、镜头与输入绑定。项目自有蓝图集中在 /Game/AshenRelay/Blueprints，由 BP_AshenRelayGameMode 组装；试炼地图 /Game/AshenRelay/Maps/L_ProvingGround 在 WorldSettings 覆盖 GameMode，并在 GameMode 蓝图中指定 Pawn/Controller/PlayerState/GameState 的自有蓝图子类。C++ 构造函数仍设置原生类默认值，保证不依赖内容也能运行。
- 2026-12-18 原提议（D01-01，DeepSeek）：玩家 ASC 放在 AAshenRelayPlayerState，敌人按化身独立持有 ASC。
- 2026-12-18 D01-02 实施落地（DeepSeek，按 Codex 评审）：玩家 ASC 与 `UAshenRelayAttributeSet` 挂在 `AAshenRelayPlayerState`；`AAshenRelayCharacter` 实现 `IAbilitySystemInterface` 并转发到同一 ASC（PlayerState 未到返回空）。服务端在 `PossessedBy`、客户端在 `OnRep_PlayerState`（`OnRep_Controller` 兜底）的 Super 之后调用 `InitAbilityActorInfo(PlayerState, this)`，重复进入安全、换 Pawn 重绑；旧 Pawn 解绑前比对 ASC 当前 Avatar 是否仍是自己。长期初始技能只由服务端授予一次。玩家 ASC 使用 Mixed 复制，AttributeSet 每个属性单独 RepNotify；`RespawnPlayer` 在解绑旧 Pawn 前调用 `PrepareForRespawn`（D01-02 只取消进行中技能，D03 按评审补全规则）。验收结果见 [STATUS.md](STATUS.md)。
- 2026-12-18 D01-03 独立 Dedicated Server 验收（DeepSeek）：新增 `Source/AshenRelayServer.Target.cs`（TargetType.Server，供源码版引擎/打包使用）。本机 Launcher 安装版 UE 5.8 不提供 Server target 构建支持（UBT: “Server targets are not currently supported from this engine distribution.”，且无 UnrealServer 库），因此 D01 的“同一台 DS”验收采用 Epic 文档的未烘焙 DS 模式：独立 `UnrealEditor.exe <project> <map> -server -port=N` 进程 + 两个独立 `UnrealEditor.exe <project> 127.0.0.1:N -game` 客户端（真实跨进程网络，DS NetMode=1 / 客户端 NetMode=3）。验收通过：两玩家加入、身份/槽位、Authority 与自主/模拟代理、client 触发重生经 Server RPC 到 DS、ASC 持久/接口一致/授权与委托不重复、最终 Pawn 三进程一致。独立 Server 可执行文件/打包留待源码版引擎或打包环境验证；D01 行为验收已满足。
- 2026-12-18 D03 战斗与重生规则落地（DeepSeek，用户确认 D01 行为验收后授权直接开始 D03）：核心战斗规则与重生清理策略继续由 C++ 原生类与原生 GE 实现，不依赖内容资产，服务端权威。技能 `UAshenRelayStrikeAbility`（ServerOnly、InstancedPerActor）走 GAS Cost/Cooldown/CommitAbility，消耗 -20 Stamina、冷却 5s、伤害 40，死亡/倒地/眩晕标签阻断激活；伤害通过 `DamageEffect` 的 `Data.Damage` SetByCaller 与 `IncomingDamage` meta 属性结算，目标死亡后拒绝后续伤害；死亡 GE 授予 `State.Dead` 并阻止后续技能/伤害。重生清理由 GE 的 AssetTag 声明式决定：带 `Effect.Respawn.Persist` 的效果保留剩余时间（冷却），其余默认清除（死亡/倒地/控制/连招/临时增益）；`PrepareForRespawn` 取消进行中技能、按策略清理、恢复 Health/Stamina，GameMode 在死亡 3s 后自动销毁旧 Pawn 并重生新 Pawn。风险/影响：原生 GE 组件改用 `CreateDefaultSubobject` 注册（避免 CDO 构造期 `NewObject` Fatal）；敌人/Boss 的 Character 自持 ASC 仍留待 D05，后续 D04 连段命中与 D06 救援需沿用 `State.*` 标签和 `Effect.Respawn.*` 约定。详见 [STATUS.md](STATUS.md) 的 D03 交接记录。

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
