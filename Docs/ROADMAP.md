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
## D09–D15 路线（D09 已发布，D10 已启动，D11 表现/音效/预警与 D12 技能体系及验收补强已落地，其余待确认）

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

已确认 2026-12-20 的流程为等待两人（第三人旁观，可扩展多人）→ 双方准备 → 倒计时 → 战斗 → 胜利或失败 → 双方再战；单人重生 5 秒，全员同时死亡立即团灭判负；同帧 Boss 死亡与全员死亡按胜利优先并进入特殊胜利结局「余烬同归」；对局中掉线保留槽位 15 秒供重连（D10-01 由 10 秒调整），超时判负；默认登录门禁，按账号入座与恢复席位；只在等待/准备阶段允许补位；个人统计服务端累计、结算只读展示；调试生成入口与正式流程分离。详见 [D09-00-RULES.md](D09-00-RULES.md)。每个子任务合并后在 STATUS 记录结果。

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

- 2026-12-21 v0.3.1 发布（按用户“推送一版”）：将 v0.3.0（bebe665）之后完成的 D11-03/D11-04/D12-11（攻击/受击/技能音效、本地镜头震动、Boss 预警横幅及终极技边界与登录宽限保留验收，AshenMCP beta.38 / 244 个工具）连同文档合并提交并推送 `origin/main`，同时创建并推送注解标签 `v0.3.1`。方向与核心类职责未变；独立 DS/打包/弱网继续暂停。验证范围与未覆盖项见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-21 D11-03/D11-04/D12-11 攻击/受击音画与预警可读性、对应自动化与终极技/登录宽限边界验收落地（按用户“11和12不是还没做完吗。先做这个吧”执行，补完 D11 与 D12 的剩余验收缺口；不改变核心类职责与服务器权威归属，独立 DS/打包/弱网继续暂停）。① **D11-03 客户端表现**：新增 `Source/AshenRelay/AshenRelaySfx.h/.cpp`（`EAshenRelaySfxKind` 0–13：PlayerSwing/PlayerHit/六个技能与终极技/EnemySwing/EnemyHeavy/EnemyStagger/EnemyDeath/BossWarning/BossImpact；运行时合成 22050 Hz 单声道 16-bit PCM 经 `USoundWaveProcedural` 播放，无音频资源；`HasAuthority()` 与 `NM_DedicatedServer` 拒绝），`AAshenRelayGameState` 以非复制 `ClientSfxWaves`（2.5 s 或 24 条上限清理）保活；`AAshenRelayCharacter` 在 `ReactToDamage` 播放 PlayerHit 并触发本地镜头震动（0.55/0.35 s）、`MulticastSwing(Step>0)` 播放 PlayerSwing、`PlaySkillCue(Kind)` 播放 `EmberNova+Kind` 并为 Kind ≥ 4 触发 0.9/0.5 s 震动；`UpdateCameraShake` 在 Tick 中按剩余时间平方衰减并偏移本地 `FollowCamera` 相对位置/旋转，归零后复位；探针 `GetProbeSfxCount`/`GetProbeSfxKind`/`GetProbeShakeCount`/`GetProbeShakeIntensity`/`GetProbeShakePeak`（粘性峰值，便于低频轮询）。`AAshenRelayEnemy::OnRep_Action` 在客户端按动作（Jab/Heavy/Stagger/Broken/Dead/Quake/Cleave/预警后 Recover）播放并计数音效。`AAshenRelayBoss::IsLocationInWarning` 提供圆形半径或 Cleave ±60° 扇形且高度差 ±130 cm 的危险判定；HUD 快照新增 `BossWarningRadius`/`BossWarningCone`/`LocalInBossWarning`，`DrawWarningBanner` 在本地处于预警范围时于顶部绘制 `... WARNING x.xxs MOVE OUT OR DODGE` 横幅。② **工具与自动化（D11-04 / D12-11）**：`Content/Python/ashen_editor.py` 的 `pie_action` 玩家行新增 `sfx`/`sfx_kind`/`shakes`/`shake`/`shake_peak`，敌人/Boss 行 include `sfx`/`sfx_kind`/`segments`/`seconds`/`radius`/`cues`/`landed` 等；`HUD_SNAPSHOT_FIELDS` 新增 `boss_warning_radius`/`boss_warning_cone`/`local_in_boss_warning`；`ashen_commands.py` 同步描述。（`Content/Python/init_unreal.py` 轮询间隔保持 0.25 s 未改；后台离屏编辑器在双客户端 PIE 下约 22–40 FPS，明显低于前台约 59 FPS 基线，曾尝试缩短轮询到 0.05 s，虽缓解 `pie_test_battle` 却使 `pie_test_respawn` 依赖旧延迟的冷却窗口越界，已回退。）`Tools/AshenMCP/diagnostics.py`：`test_feedback` 增补狂暴普通敌人 Heavy（18、Stagger/Heavy 音效与 victim 受击反馈）、客户端音效计数/种类与权威世界为 0、受击动画与本地镜头震动峰值/衰减、Boss 预警快照（半径 300、非扇形、本地危险、60 段预警环）与命中后清除，并按后台帧率放宽轮询超时、先抓 1.1 s 飘字窗口再核对粘性计数；`test_ultimate` 增补 4 s 护幕先于 6 s 烬印到期（HUD/三端状态）、30 血 Boss 再次 Nova 后印记自然到期与 HUD 清除，以及全新 PIE 会话（探针 40/100 能量）下普攻破防触发 `Broken` 后 Nova（200→155、施印）接 Cinder Cataclysm：60×1.5×1.5=135（155→20）、`Broken` 清除转 `Shift`、印记消耗、余烬回响 +10 体力/+10 能量与两端 HUD 135 飘字/冷却/能量/体力一致；`test_login` 增补离场前两名玩家靠近 Boss、1 号经体力（65）与能量（60）探针后施放 Cinder Flare、0 号施放 Ember Mend，宽限重连恢复后核对缺席席位 Q 冷却、体力 80、能量 60 与双方 4 s 护幕仍在及两端 HUD 一致。`Tools/AshenMCP/server.py` 更新 `pie_test_ultimate`/`pie_test_feedback`/`pie_test_login` 描述并升至 `2.0.0-beta.38`（工具数仍 244）。理由：D11 需要可听/可见的攻击、受击、技能、敌人与 Boss 预警反馈且不依赖外部音频资源，D12 需要补齐终极技到期/叠加与登录宽限保留状态的自动化证据。影响：需重新构建游戏模块（`AshenRelayCharacter`/`Enemy`/`Boss`/`GameState`/`HUD` 与新增 `AshenRelaySfx`）并重启编辑器；`init_unreal.py` 为编辑器启动脚本；无需重建 `AshenMCPBridge`。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-21 v0.3.0 发布（按用户“好的，帮我推一版”）：将 a19b847（v0.2.0）之后累积的 D10/D10-01、D12-01～D12-10、D11-01/02 及文档/工具（AshenMCP beta.37 / 244 个工具）合并提交并推送 `origin/main`，同时创建并推送注解标签 `v0.3.0`。方向与核心类职责未变；独立 DS/打包/弱网仍按用户先前要求暂停。验证范围与未覆盖项见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-09/D11-02/D12-10 余烬能量与 R 键席位终极技落地（按用户“都挺好的，做吧，一次做多点，D11和D12协同者做”一次完成三块，后续范围待确认）：新增服务器权威 **Ember Energy（0..100）**资源并把 **R** 从纯大厅准备键扩展为战斗中的席位终极技。`UAshenRelayAttributeSet` 新增 `EmberEnergy`/`MaxEmberEnergy` 复制属性；普攻命中 +10（`UpdateAttackWindow`）、技能命中非玩家目标 +15（`GetHitEnergyGain`）、余烬回响 +10、探针 `pie_asc_energy` 可设置并截断到 100、重生清零；0 号终极技 **Ember Requiem**（100 能量、12 s 冷却；500 cm 内敌人 40 并施加 6 s 烬印，700 cm 内入座存活玩家 +40 体力并施加 4 s 余烬护幕）、1 号终极技 **Cinder Cataclysm**（100 能量、10 s 冷却；前方 700 cm ±80° 扇形 60 伤害，带烬印 ×1.5=90 并消耗印记触发余烬回响 +10 体力/+10 能量），冷却 GE 带 `Effect.Respawn.Persist`，能力数 3→4。R 键同时绑定在控制器（`ReadyInput`）与角色（`RequestUltimate`），控制器先用 `PC->InputKey` 路径消费该键；`ReadyInput` 改为当 `Lobby.Phase == InCombat` **或**世界存在存活 `AAshenRelayBoss`（PIE 调试遭遇保持 Preparing 但 Boss 已存活）且 Pawn 为 `AAshenRelayCharacter` 时转发到角色终极技，其余情况保持准备请求。表现层复用统一多播表现管线：`PlaySkillCue`/`BuildSkillFx` 新增 Kind 4（700 cm 绿环 64 + 500 cm 琥珀环 48 = 112 段）与 Kind 5（700 cm ±80° 绯红扇形 40 弧段 + 6 辐条 = 46 段），约 0.35 s 自动清除；`EAshenRelayHitFeedbackKind` 新增 `PlayerUltimate=5`（金色 ×1.35 飘字）；HUD 新增能量条、`EN x/100`、`[R] <终极技>` 冷却/就绪/缺能量行及本地/队友能量与终极技快照字段，面板高度与窄屏 `BossY` 调整。工具侧 AshenMCP beta.37：新增 `pie_test_ultimate`（能力授予、能量复制/截断/重生清零、死亡/低能量/冷却拒绝、`key_r` 真实按键、Requiem/Cataclysm 数值/烬印/回响/护幕/FX/飘字/HUD/cue 计数）与 `pie_asc_energy`，`_EXPECTED_PLAYER_ABILITY_COUNT=4`，工具数 242→244；`init_unreal.py` PIE 白名单补 `pie_asc_energy`。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接；独立 DS/打包仍按用户要求暂停。

- 2026-12-20 D11-01 命中反馈飘字落地（按“继续”推进的 D11 首批切片，D11 其余范围待用户确认）：把服务器权威伤害事件多播到两端客户端，由 HUD 在受害者上方绘制向上淡出约 1.1 秒的伤害数字。`UAshenRelayCombatStatics::ApplyDamage` 新增 `EAshenRelayHitFeedbackKind`（`PlayerBasic=0`/`PlayerSkill=1`/`EnemyMelee=2`/`BossAttack=3`/`Debug=4`）与可选 `FeedbackKind` 参数；仅在 `HealthAfter < HealthBefore`（真实扣血；拒绝、免疫或护幕未生效不产生）时以 `TargetASC->GetAvatarActor()`（玩家 ASC 挂在 PlayerState 上，故取化身 Pawn；为空回退 `TargetOwner`）位置 + `max(80, 半高)` + 20 调 `AAshenRelayGameState::QueueHitFeedback`；普攻/技能/StrikeAbility 记 `PlayerBasic`/`PlayerSkill`，敌人 Jab 与 Heavy 记 `EnemyMelee`，Boss Quake 与 Cleave 记 `BossAttack`，`ApplyDamageToSelfForTest` 与结算夹具记 `Debug`。`AAshenRelayGameState` 新增 `UFUNCTION(NetMulticast, Reliable) MulticastHitFeedback(FVector_NetQuantize Location, float Amount, Kind)`、`QueueHitFeedback`（仅服务端入队，上限 32）与 `Tick` 内批量多播（在 `UWorld::Tick` 内统一发送，保证编辑器 Python 触发的 `pie_asc_damage` 也能送达）；客户端 `_Implementation` 维护 `HitFeedbacks`（上限 16，满则移除最早）、`ReceivedAt = GetTimeSeconds()`、递增 `HitFeedbackTotal` 并更新 Last amount/kind，`Tick`/接收时按 1.1 s 清理过期；日志 `[PIE Net][AAshenRelayGameState][HitFeedback]`。HUD 快照新增 `HitFeedbackCount`/`HitFeedbackTotal`/`HitFeedbackLastAmount`/`HitFeedbackLastKind`/`HitFeedbackLastAge`，`DrawHitFeedbacks` 将事件世界位置经 `ProjectWorldLocationToScreen` 投影（仅屏幕内绘制）并随年龄上移 `28 + 42×(Age/Lifetime)` px、按类型着色（Basic 暖黄、Skill 橙、EnemyMelee 红橙、BossAttack 深红、Debug 灰）、最后 0.35 s 渐隐。理由：D11 要求“双方核对命中、受击、打断和预警的视听时机，延迟下无重复伤害或残留表现”；项目当前无音效资源/粒子，先以服务器权威伤害事件驱动的双端飘字作为可自动化验证的命中反馈基础。影响：AshenMCP beta.36（新增 `pie_test_feedback`，工具数 241→242；`pie_hud` 增加 5 个 `hit_feedback_*` 字段）；需重新构建游戏模块并重启编辑器；测试需 `-AshenAllowManualRespawn`（敌人夹具），默认门禁下自动注册账号。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接；独立 DS/打包仍按用户要求暂停。

- 2026-12-20 D12-08 D12 验收缺口补强落地（按用户“一口气把验收缺口做完，独立 DS 后面再弄”执行，未确认后续 D12 扩展范围）：补齐全链路验收并修复一处真实数值缺陷。① 修复 **体力 BaseValue 截断**：`UAshenRelayAttributeSet` 新增 `PreAttributeBaseChange`，与 `PreAttributeChange` 共用 `ClampAshenRelayBaseAttribute`（Health/Stamina 夹到 `[0, Max]`），因为即时 GE 经 `ApplyModToAttribute → SetAttributeBaseValue` 只触发前者，原实现满体力治疗会把 Stamina BaseValue 抬到 >MaxStamina，导致后续扣费“不扣费”。② `pie_test_skill` 新增 `suite` 参数（`main`/`edges`/`all`，默认 `main`），`_skill_pie_start` 在默认登录门禁下自动注册两账号，使默认门禁可直接验收技能。③ `pie_action` 新增 `key_e`/`key_q` 本地客户端动作：经 `PC->InputKey(CreateSimulated(..., IE_Pressed, ...))` 模拟按下，下一帧派发、0.1 s 后 `IE_Released`，走真实输入绑定 → `RequestSkill`/`RequestSkill2`；`approach` 在无 Boss 时对首个存活普通敌人保持 ≤300 cm 停距。④ 新增边界套件 `edges`：普通近战敌人上的 Nova 施印 / 带印 Lance ×1.5 与回响 / Flare 致死与无印基线 / 致死带印 Lance 不回响 / 护幕下 Jab 10→7；临时状态（+20 MaxStamina 的 Downed/Stunned 临时 GE）与死亡时 E/Q 拒绝且不扣资源、无 cue；手动重生清除临时状态与护幕并保留冷却 GE；自动重生清除护幕并保留冷却 GE；Boss `Broken` 下 Nova 与带印 Lance 叠加倍率正确且护幕不削弱对 Boss 输出。理由：D12-07 交接列出的缺口（默认门禁、普通敌人、重生边界、体力上限截断、Boss 倍率叠加、按键触发）需要自动化证据，且本轮实测暴露 BaseValue 截断缺陷，必须修复后才能保证体力结算一致。影响：AshenMCP beta.35（241 工具不变）；`pie_test_skill` 需重新构建游戏模块（`AshenRelayAttributeSet`/`AshenRelayCharacter`）并重启编辑器；需保持 `-AshenAllowManualRespawn` 以运行手动重生段。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接；独立 DS/打包仍按用户要求暂停。

- 2026-12-20 D12-07 余烬护幕的可见反馈（HUD + 复制）落地（按“继续”推进的 D12 子切片，后续范围待确认）：把 D12-06 的护幕状态复制到客户端并在 HUD 展示。`AAshenRelayPlayerState` 新增复制字段 `bEmberWardActive`/`EmberWardUntil`（服务器时钟截止时间）与 `ApplyEmberWard(Duration)`、`ClearEmberWard()`、`IsEmberWardActive()`、`GetEmberWardSeconds()`（到期由 getter 按服务器时间派生归零，与 Ember Mark 同模式；`PrepareForRespawn` 显式清除）；`UAshenRelayEmberMendAbility::ApplySkillToTarget` 在施加护幕 GE 后调用 `ApplyEmberWard(4)`（`UAshenRelayEmberWardEffect::WardDurationSeconds`）；HUD 快照新增 `LocalEmberWard`/`LocalEmberWardSeconds`/`TeammateEmberWard`/`TeammateEmberWardSeconds`，本地与队友面板标题行在护幕期间追加 `Ward %.1fs`（不改变面板高度与布局）。理由：让服务器权威减伤对玩家可读、可预期，并补齐双人协作状态在本地/队友面板上的复制表现。影响：AshenMCP beta.34（241 工具不变）；`pie_hud` 新增 `local_ember_ward`/`local_ember_ward_seconds`/`teammate_ember_ward`/`teammate_ember_ward_seconds`，`pie_action` 玩家行新增 `ember_ward`/`ember_ward_seconds`；`pie_test_skill` 在护幕施加后核对两端状态与 HUD 显示、到期后核对状态与 HUD 清除。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-06 余烬护幕落地（按“继续”推进的 D12 子切片，后续范围待确认）：0 号席位 **Ember Mend 在恢复体力的同时，为自身与 520 cm 内存活队友施加约 4 秒 `State.EmberWard`**（受到伤害 -30%，例如 20→14），到期自动清除，重生时作为临时状态清除（不跨重生保留）。理由：让支援技能在治疗之外提供短时减伤，丰富双人协作的防御选择，并验证「服务器权威减伤 + 标签 + 唯一伤害管线」这套可复用骨架。实现：`AshenRelayGameplayTags` 新增 `State.EmberWard`；`AshenRelayGameplayEffects` 新增 `UAshenRelayEmberWardEffect`（HasDuration 4 s、授予 `State.EmberWard`、`Effect.Respawn.Clear`）；`UAshenRelayEmberMendAbility::ApplySkillToTarget` 在体力恢复后对目标 ASC 追加护幕 GE；减伤在 `UAshenRelayCombatStatics::ApplyDamage` 内按 `State.EmberWard` 标签乘 0.7（只影响携带护幕的玩家受击，不影响技能/普攻对敌人输出与 Boss `Broken` 倍率）。影响：AshenMCP beta.33（241 工具不变），`pie_test_skill` 末尾追加护幕减伤与到期用例，并对既有 D12-05 段满血断言做健壮化（Boss 正常 Quake/Cleave 攻击落在探测窗口内的偶发误报）。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-05 爆燃共鸣落地（按“继续”推进的 D12 子切片，后续范围待确认）：1 号席位 **Cinder Flare（Q）命中带烬印目标时与 Cinder Lance 相同共鸣 ×1.5**（基础 20→30，再乘 Boss `Broken` 1.5），命中后在服务器消耗烬印并触发余烬回响（双方存活入座玩家各 +10 体力）；无印仍 20 且不回气；仍不施加烬印。理由：让 1 号席位 Q 技能与烬印体系形成配合选择（前方通道或扇形均可共鸣消耗印记），并复用同一消耗/回响语义。实现：将消耗烬印与余烬回响逻辑提取为基类 `ConsumeEmberMarkAndEcho(SourceASC, Target, EchoStamina)`（`[EmberEcho]` 日志前缀改为实际类名）；`UAshenRelayCinderLanceAbility` 调用该助手；`UAshenRelayCinderFlareAbility` 新增 `ResonanceMultiplier=1.5`、`EmberEchoStamina=10` 并覆盖 `GetTargetDamageMultiplier`/`OnSkillHit`（取代 D12-03 记录中“Cinder Flare 不覆盖烬印倍率/不消耗印记”的旧约束；“不施加烬印”保持不变）。影响：AshenMCP beta.32（241 工具不变），`pie_test_skill` 末尾追加用例（Nova 再次施加烬印后 Flare 共鸣 60→30、双方体力 80/95、印记清除、技能总 cue 3/3→3/4 且 Q cue 1/2、HUD 核对）；既有 12 项回归与 `pie_test_login` 保持通过。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-04 连携回馈「余烬回响」落地（按“继续”推进的 D12 子切片，后续范围待确认）：Cinder Lance 命中带烬印敌人并实际消耗印记时（致死/过期不触发），服务器为双方存活入座玩家（含施法者）各恢复 10 体力（受上限截断），无额外冷却，体力经既有 `UAshenRelayStaminaRestoreEffect`（SetByCaller `Data.Heal`）与属性复制反映到两端 HUD。理由：在“Nova 施加烬印 → Lance 共鸣 ×1.5 消耗”之上补齐消耗事件的双人资源回馈，使跨席位连携不仅增伤也回气，并验证服务器权威的跨玩家效果与 HUD/复制表现。实现：基类钩子改为 `OnSkillHit(SourceASC, Target)`；`UAshenRelayCinderLanceAbility` 新增 `EmberEchoStamina=10`，`ConsumeEmberMark()` 成功后遍历存活入座玩家 Pawn（slot 0/1、非死亡、有效 ASC），以施法者 ASC 为源对其施加恢复 GE 并输出 `[EmberEcho]` 日志。影响：AshenMCP beta.31（241 工具不变），仅 `pie_test_skill` 断言/描述更新（带印 Lance 后双方体力 80/85、HUD 80/85；冷却拒绝基线 80；无印 Lance 仍 100/75 且不回气）；无 HUD 布局/角色字段与桥接插件改动。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-03 岗位第二技能「守焰回燃 / 逐烬爆燃」落地（按“继续”推进的 D12 子切片，后续范围待确认）：每名入座玩家新增 Q 键第二技能——0 号席位 **Ember Mend** 为自身与 520 cm 内存活的入座队友恢复 30 体力（截断到上限），消耗 20 体力、冷却 8 秒；1 号席位 **Cinder Flare** 对前方 520 cm、±70° 扇形内符合条件敌人造成 20 基础伤害（不施加/消耗烬印，复用 Boss `Broken` 倍率与协同破防计数），消耗 15 体力、冷却 6 秒。理由：在既有第一技能与烬印联动之上补齐每席位第二个主动技能，提供支援/爆发差异并验证基类效果钩子、独立冷却、双席位治疗与范围伤害。实现：`AshenRelayGameplayTags` 新增 `Ability.EmberMend`/`Cooldown.EmberMend`/`Ability.CinderFlare`/`Cooldown.CinderFlare`/`Data.Heal`；`AshenRelayGameplayEffects` 新增成本/冷却 GE（均带 `Effect.Respawn.Persist`）与 SetByCaller `Data.Heal` 的 `UAshenRelayStaminaRestoreEffect`；`AshenRelaySkillAbilities` 基类新增可覆盖的 `ApplySkillToTarget`（默认经 `ApplyDamage`），新增 `UAshenRelayEmberMendAbility`（Kind 2，目标为存活入座玩家，覆盖效果为对目标 ASC 施加恢复 GE 并读前后差值）与 `UAshenRelayCinderFlareAbility`（Kind 3）；`AshenRelayPlayerState` 新增第二技能类/名称/成本/冷却/就绪/激活接口并在 `EnsureStartupAbilitiesGranted` 额外授予（入座玩家能力数 **2→3**，旁观席 0）；`AshenRelayCharacter` 绑定 Q 键 → `RequestSkill2`/`ServerSkill2` RPC，`PlaySkillCue`/`BuildSkillFx` 扩展 Kind 2（绿色治疗环）/Kind 3（橙色扇形轮廓）与 `GetProbeSkill2Casts()`；`AshenRelayHUD` 快照与玩家面板新增 `[Q]` 行（面板高度保持 118、现有窄/宽布局不变）。影响：AshenMCP beta.30（241 工具不变），`pie_action` 新增 `skill2` 与玩家行 `skills2`，`pie_hud` 新增 `local_skill2_*` 四字段，`pie_asc_stamina` 支持可选 `slot`，`_EXPECTED_PLAYER_ABILITY_COUNT` 由 2 改为 3，`pie_test_skill` 扩展第二技能用例。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-02 技能联动「烬印共鸣」落地（按“继续”推进的 D12 子切片，后续范围待确认）：`AAshenRelayEnemy` 新增复制的 `bEmberMarked`/`EmberMarkUntil` 与服务器本地 `EmberMarkEnd`（6 秒）；Ember Nova 存活命中施加烬印，Cinder Lance 命中带印目标伤害 ×1.5（40→60）并消耗印记，无印仍 40；印记在敌人死亡或到期时清除，无额外冷却。理由：先建立可复用的“技能施加标记 → 另一技能/席位消费并增幅”的联动骨架，验证服务器权威伤害倍率、标记复制与客户端表现。实现：基类 `UAshenRelayPlayerSkillAbility` 新增 `GetTargetDamageMultiplier`/`OnSkillHit` 钩子；`AAshenRelayEnemy` 提供 `ApplyEmberMark`/`ConsumeEmberMark`/`ClearEmberMark`/`IsEmberMarked`/`GetEmberMarkSeconds` 并在 `Tick`/`Die` 清理；客户端剩余秒按 `GameState->GetServerWorldTimeSeconds()` 计算；HUD 快照与 `pie_action`/`pie_hud` 新增印记字段，Boss 面板标题行追加 `Ember Mark %.1fs`（不增加面板高度）。影响：AshenMCP beta.29（241 工具不变）、`pie_test_skill` 断言更新（带印 Lance 后 Boss hp 150、无印基线 hp 110）。实测与未覆盖见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 D12-01 首批落地（按“继续做内容”推进的最小切片，后续范围待确认）：两名入座玩家按席位拥有差异化 GAS 主动技能——0 号 Ember Nova（近身半径 340 cm、伤害 30、体力 -30、冷却 5 s），1 号 Cinder Lance（前方 620 cm × 180 cm 通道、伤害 40、体力 -25、冷却 4 s）。理由：先建立可复用的玩家技能基类与服务器权威校验路径，验证消耗/冷却/拒绝、破防协作与 HUD/复制表现，再扩展更多技能或角色差异。实现：新增 `UAshenRelayPlayerSkillAbility` 基类及两个子类（ServerOnly、InstancedPerActor，激活阻断 Dead/Downed/Stunned；成本/冷却为原生 GE，冷却带 `Effect.Respawn.Persist` 跨重生保留）；目标过滤与普攻一致，伤害经 `UAshenRelayCombatStatics::ApplyDamage`（乘 Boss Broken 倍率，计入仇恨与协同破防）；表现经 `MulticastSkill` 仅客户端播放（`HasAuthority()` 跳过服务端/DS）；Character 绑定 E 键 → `ServerSkill` RPC → `TryActivateSkillForServer()`；PlayerState 为入座玩家在成就技能之外额外授予席位技能（能力数 1→2，旁观席 0），冷却剩余按 `Cooldown.Nova`/`Cooldown.Lance` 查询；HUD 玩家面板新增技能状态行并调整面板高度/窄布局位置。影响：PlayerState 能力数变化（回归断言改为 2），测试工具 `pie_test_skill` 需 `-AshenNoLogin` 旁路登录门禁。详见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 **用户要求（D10-01）**：掉线重连宽限由 10 秒改为 **15 秒**；新增默认**账号登录门禁**。服务端权威账号库 `Saved/AshenRelay/Accounts.json`（随机盐 + 迭代 SHA1，不存明文），客户端在 HUD 上绘制登录面板并用键鼠登录/注册；未登录连接只旁观、不占席、不计入对局人数、不能准备；登录后按最低空槽入座，同账号活跃连接拒绝重复登录；宽限内同一账号重新登录按账号取回原槽位、PlayerState/ASC 与统计数据并重建 Pawn（不再依赖 UniqueNetId）。非 Shipping 测试开关 `-AshenNoLogin`/`-AshenD03Probe`/`-AshenNetProbe` 旁路门禁供旧回归，`-AshenD10Probe` 自动注册账号。影响 GameMode/GameState/PlayerState/PlayerController/HUD、AshenMCP（beta.27，`pie_login`/`pie_test_login`）与 D10 验证时长。实测见 [STATUS.md](STATUS.md) 最新交接。

- 2026-12-20 用户启动 D10。按[独立进程验收说明](D10.md)分别记录未烘焙 DS、客户端包和 Server Target 的实测结果。服务端默认地图改为项目试炼场，避免无地图参数时载入引擎 Entry。联机规则和权威归属保持不变。D11–D15 仍待确认。

- 2026-12-20 D09-01 至 04 落地。服务端 GameMode 统一推进准备、3 秒倒计时、战斗、帧尾结算、10 秒宽限和再战。为在重连与旁观时保持完整结果，确认状态和统计放入 GameState 的每槽位数组，随局号和阶段复制。PlayerState 保存身份和 ASC，PlayerController 校验请求来源并交给 GameMode 判定，HUD 只读。掉线后按有效 UniqueNetId 恢复原 PlayerState、重建 Pawn。双客户端三局和模拟断线覆盖范围见 [D09 规则](D09-00-RULES.md)，真实断线留给独立进程复测。

- 2026-12-20 D09-01a 落实已确认的准入规则。GameMode 在 PostLogin 分配有限槽位，超额玩家使用 UE 只旁观模式，重生入口再次校验。GameState 复制人数、容量和等待/准备阶段，客户端读取，避免将没有战斗 Pawn 的旁观者计入开局人数。默认重生改为 5 秒。完整对局裁定和重连保留仍待后续子任务。

- 2026-12-20 **已确认并实现**（D02-01 锁定策略）。用户确认选 A：敌人优先，无敌人时回退队友。范围 20 m 内时，`Lockable` 非玩家候选（敌人/探针靶）存在则只在其中按距离升序循环，否则回退到存活队友；镜头仍只改本地拥有者 `CameraBoom`，不复制、不影响命中。实现于 `Source/AshenRelay/AshenRelayCharacter.cpp`（`CycleLock` 分组候选、`QueuePieAction` 新增探针动作 `target_side`），工具 beta.24 新增 `pie_test_lock`（233 工具）并更新 `pie_test_actions`。实测 `pie_test_lock`、`pie_test_actions`、`pie_test_enemy` 全部通过（详见 [STATUS.md](STATUS.md) 最新交接）。
- 2026-12-20 **已确认**（D09-00 规则，用户逐项确认 Q1–Q8）。Q1-C 第三人旁观且规则可扩展到多人（`MaxCombatants` 默认 2，可配置）；Q2-A 保留单人重生、改为 5 秒，全员同时死亡团灭判负；Q3-A 同帧胜利优先并新增特殊胜利结局「余烬同归」（`Result=Victory` + `LastEmber`，只影响结局表现与记录）；Q4-B 掉线保留槽位与状态 10 秒供重连，超时按 A 处理；Q5-B 只在等待/准备阶段允许补位，对局中槽位锁定；Q6-A 双方确认再战并清场；Q7-B 服务端累计并复制伤害/破防贡献/破防触发/死亡次数，结算只读展示；Q8-A 调试入口与正式流程严格分离。详见 [D09-00-RULES.md](D09-00-RULES.md)；D09-01/02/03/04 已按此实施并随 v0.2.0 发布，实测范围见 [STATUS.md](STATUS.md) 最新交接。（2026-12-20 D10-01 起掉线宽限改为 15 秒并启用默认登录门禁，重连按账号恢复席位，见上方最新决策记录。）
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
