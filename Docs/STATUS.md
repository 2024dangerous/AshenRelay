# AshenRelay 当前进度与交接

更新于 2026-12-18。当前阶段 **D01 行为验收已满足；D03 GAS 属性、技能、消耗/冷却、伤害、死亡与重生清理已在双人 PIE 与独立 Dedicated Server 进程验收通过**。D02、D04–D08 与敌人/Boss ASC 尚未验收；`AshenRelayServer` 目标文件已加，但本机 Launcher 安装版 UE 5.8 不支持构建 Server target（待源码版引擎/打包环境验证）。

## 下一步

**D03 已收尾；下一阶段在 D02（移动、闪避、锁定和摄像机）与 D04（普攻连段、命中和受击）之间请用户定优先级。** D03 已把 ASC 属性、技能消耗/冷却/伤害、死亡与自动重生、重生清理规则落地；敌人/Boss 的 Character 自持 ASC 仍留待 D05。双人 PIE 仍是日常联调入口（Play As Client、2 个客户端），独立 DS 可用 `UnrealEditor.exe -server -port=N -AshenD03Probe` + 两个 `-game -d3d11` 客户端复测（脚本示例见 `Saved/AshenMCP/ds_probe_d03.py`，本地文件不入库）。

D01-03 / D03 的说明与遗留：

- **验收方式**：Launcher 安装版 UE 5.8 不提供 Server target 构建支持（`Server targets are not currently supported from this engine distribution.`，且未安装 `UnrealServer` 库），所以 `AshenRelayServer.Target.cs` 虽已加入、`AshenRelayServer Win64 Development` 本机无法产出可执行文件。实际验收用 Epic 文档的未烘焙 DS 模式：独立 `UnrealEditor.exe <project> <map> -server -port=N` 进程 + 两个独立 `UnrealEditor.exe <project> 127.0.0.1:N -game` 客户端，是真实跨进程网络（DS NetMode=1，客户端 NetMode=3）。**独立 Server 可执行文件/打包仍未在源码版引擎或打包环境验证**；有该环境时应补 `BuildCookRun` 或 Server target 构建复测。
- **D03 补全重生规则（已完成，2026-12-18）**：`PrepareForRespawn` 已按 [评审](ROADMAP.md#d01-02-asc-归属评审) 实现长期技能/剩余冷却保留、死亡/倒地/控制/连招与临时增益清理、生命/体力恢复；冷却、生命、临时状态与死亡用例均通过 PIE 与独立 DS 验收，详见最新交接记录。
- **敌人/Boss 的 Character 自持 ASC**（Minimal 复制）随第一个敌人（D03/D05）落地；当前只实施了玩家侧，统一接口仍是 `IAbilitySystemInterface`。
- 复制观察：Mixed 下玩家 ASC 的 Owner 链已核对（服务端与 owning client 的 PlayerState Owner=PlayerController 且有连接；simulated proxy 的 PlayerState 无 Owner，符合预期）。属性变更已能在两个客户端触发 RepNotify；**队友视角更新延迟与网络更新频率尚未量化**，留待 D07/复制调优。
- 已知引擎提示：`LogAbilitySystem` 警告未配置 `GameplayCueNotifyPaths` 而回退扫描 `/Game`；等 D03/D04 出现 GameplayCue 资产时再配置。

## 进行中

| 任务 | 负责人 / 会话 | 分支或工作区 | 占用文件、资源与编辑器 | 验收目标 |
| --- | --- | --- | --- | --- |

空表表示当前文件中没有登记的任务。并行分支由集成会话统一协调。

## 交接记录（最新在前）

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
