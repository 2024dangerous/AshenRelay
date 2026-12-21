# AshenRelay（灰烬链接）

**v0.3.2 · Ember Grip 新招式、表现音效与验收加固版本**

基于 Unreal Engine 5.8 的双人联机动作 RPG 战斗原型，采用 UE Dedicated Server 架构，核心战斗与网络同步由 C++/GAS 在服务端权威裁决。

协作入口：[开发规则](AGENTS.md) · [Demo 方向与验收](Docs/ROADMAP.md) · [当前进度与交接](Docs/STATUS.md) · [作品展示与技术复盘](Docs/DEMO.md)

## D10 独立进程验收

[复测说明、结果与打包限制](Docs/D10.md) · [三进程脚本](Tools/D10/run.ps1) · [Windows 打包脚本](Tools/D10/package.ps1)

## D09 正式对局（双人完整对局）

1. 进入试炼场后每个本地客户端先显示登录面板（默认登录门禁）：Tab 切换输入框、Enter 登录（焦点在 REGISTER 时注册）、鼠标可点击输入框和按钮。注册账号后按最低空槽入座（默认 2 席），未登录连接保持旁观、不占席位、不计入对局人数，也不能准备。登录验证失败（账号已存在、密码错误、同账号已在战斗中）会在面板底部显示状态且不分配席位。账号库保存在服务端 `Saved/AshenRelay/Accounts.json`（可加 `-AshenAccountFile=` 改路径），只保存随机盐和迭代 SHA1 哈希，不保存明文密码；测试账号 `pa*`/`pb*` 会留在本地文件内，不入库。
2. 在试炼场使用 Play As Client，两个客户端，单进程。正式局不要加 `-AshenBoss`、`-AshenEncounter` 或手动生成敌人。
3. 登录入座后两人分别按 **R** 准备，倒计时 3 秒内可按 **C** 取消。Boss 在 0 号玩家前方出现。战斗中 **R** 改为施放本席位终极技（见下方 D12 章节）。第三名玩家旁观。
4. WASD 移动，左键连段，左 Shift 闪避，中键锁定，Tab 切换。个人死亡 5 秒后重生，全员死亡直接判负，同帧击杀 Boss 与团灭触发「余烬同归」。
5. 结算查看伤害、破防贡献、触发和死亡数。双方分别按 **Y** 确认再战，下一局再按 **R** 准备。掉线宽限为 15 秒；宽限内用同一账号重新登录会按账号取回原槽位、原 PlayerState/ASC 与统计数据并重建 Pawn（HUD 状态显示 `Signed in, seat restored`），超时判负或释放槽位。没有自动重连界面，需要重新登录。

自动化联调可用非 Shipping 启动参数 `-AshenNoLogin`（以及旧探针 `-AshenD03Probe`、`-AshenNetProbe`）临时旁路登录门禁；`-AshenD10Probe` 不旁路，由探针自动注册 `d10p<pid>` 账号登录。正式试玩不要带这些参数。

运行 `pie_test_rounds` 可在干净的双客户端 PIE 配置下复测三局。规则与限制见 [D09 说明](Docs/D09-00-RULES.md)。

## 当前入口

- 默认地图与编辑器启动地图：`/Game/AshenRelay/Maps/L_ProvingGround`（试炼场，用于持续测试后续玩法；地图 WorldSettings 已覆盖 GameMode）。
- GameMode：`/Game/AshenRelay/Blueprints/BP_AshenRelayGameMode`，C++ 父类 `AAshenRelayGameMode`；它组合了自有蓝图 `BP_AshenRelayCharacter`、`BP_AshenRelayPlayerController`、`BP_AshenRelayPlayerState`、`BP_AshenRelayGameState`。C++ 构造函数的原生类默认值保证没有内容资产也能运行。
- 类职责：GameMode 只在服务端裁决规则与流程；GameState 复制到客户端保存对局共享状态；PlayerState 保存跨重生保留的玩家身份（PlayerId、PlayerSlot）；Character/Pawn 是可重建的化身；PlayerController 负责本地输入与客户端→服务端请求。
- 能力系统（D01-02）：玩家的 `UAbilitySystemComponent` 与 `UAshenRelayAttributeSet` 挂在 `AAshenRelayPlayerState`，PlayerState 与玩家 Character 都实现 `IAbilitySystemInterface`（Character 转发到 PlayerState 的同一 ASC）；服务端在 `PossessedBy`、客户端在 `OnRep_PlayerState` 初始化 `AbilityActorInfo`，重生时 ASC 与长期技能保留、Avatar 切到新 Pawn。玩家 ASC 使用 Mixed 复制，属性各自 RepNotify。近战敌人 AAshenRelayEnemy 自持 ASC 和属性集，使用 Minimal 复制。
- 双人联调：编辑器 Play 模式设为 **Play As Client、2 个客户端**。默认最多 2 名参战玩家，第三人旁观。死亡后服务端默认等待 5 秒自动重生（v0.1.0 为 3 秒）。手动命令 `AshenRespawn` 默认关闭，仅在隔离的非 Shipping 测试服务端显式带 `-AshenAllowManualRespawn` 时允许存活玩家使用。此开关允许所有连接玩家主动回满资源，仅供开发探针使用。单进程 PIE 由编辑器进程提供该参数，独立 DS 由服务端提供。下面的客户端探针和 `pie_test_respawn` 手动阶段也需要该开关。
- 独立 Dedicated Server（D01-03）：本机 Launcher 安装版 UE 5.8 不能构建 `TargetType.Server`（`Source/AshenRelayServer.Target.cs` 已为源码版引擎/打包准备）；日常用 Epic 的未烘焙 DS 模式验证：先起 `UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=7777`，再起两个 `UnrealEditor.exe <project> 127.0.0.1:7777 -game -windowed` 客户端。加 `-AshenNetProbe` 可让本地客户端自动走一次 `AshenRespawn` 并输出 `[StateDump]` 验收日志（仅非 Shipping 开发用）。

## D05 双人试炼

启动编辑器（单进程 PIE）或独立服务器时加 `-AshenEncounter`。第一个玩家生成后，服务端在其前方约 5.1 米生成一个近战敌人。遭遇每局只生成一次，重新开始 PIE 可重置。左键连击，中键锁定，Tab 切换，左 Shift 闪避。锁定只控制镜头，近战检测使用角色朝向。敌人半血后从轻击切换到重击。

Boss 战使用 `-AshenBoss`，与普通遭遇开关同时指定时优先生成 Boss；手动 PIE 验证也可不带启动参数，点 Play 后在客户端控制台按 `~` 输入 `AshenBoss` 直接生成 Boss（仅编辑器 PIE，已有存活敌人时拒绝，打包版本不生效）。震地看地面圆环，向圈外闪避；扇形斩可绕到背后。预警期间伤害不会改变本次出招方向，近期伤害较高的玩家更容易成为下次攻击目标。240 点生命降至一半时进入第二阶段，预警从 1.9 秒缩短至 1.35 秒，攻击范围增大。以上数值为试调值。

常规 MCP 验收请省略两个遭遇开关。在干净的试炼场调用 `pie_test_enemy` 验证普通敌人，或调用 `pie_test_boss` 分两局验证双人战斗与闪避遮挡。两项均会自行生成敌人，测试结束后恢复地图。

## D06 协同破防

Boss 进入攻击预警（震地或扇形斩）时，两名不同玩家在同一预警内各以普通攻击命中 Boss 一次（按攻击者去重，单个玩家重复命中不计数），服务端即判定协同破防成功：当前技能被打断且不结算伤害，Boss 进入 Broken 状态 3 秒，期间停止移动与出招，受到的普通攻击伤害变为 1.5 倍（轻击 20→30、第三段 30→45）；窗口结束进入 Recover 后恢复行动。Broken 结束后的 4 秒内不再累计破防进度。

失败与中断：仅一名玩家命中或预警自然到期时，技能照常结算并清空进度（失败）；已有进度的预警若因 Boss 半血 `Shift` 阶段切换，或已贡献的玩家在预警结束前死亡/失去 Pawn，进度被清空并计为一次中断，不触发 Broken。以上为试调数值，全部由服务端裁决；`BreakProgress`、`BreakCount`、`BreakInterruptedCount`、`BrokenUntil` 与 `Action=Broken` 复制到客户端，客户端据此清除预警网格并播放受击动画。

使用 `-AshenBoss` 或 `pie_test_break`（自行按局生成 Boss，只需干净试炼场，不要同时开启自动遭遇开关）体验/验收。`pie_test_break` 分成功、失败、中断三局在三端核对上述状态和 `Broken` 窗口内伤害。

## D12 玩家主动技能与连携（守焰震荡 / 逐烬穿刺 / 守焰回燃 / 逐烬爆燃 / 余烬回响 / 爆燃共鸣 / 余烬护幕 / 余烬能量与 R 键终极技）

两名入座玩家按席位各拥有两个 GAS 主动技能（旁观席无技能）：第一技能按 **E**、第二技能按 **Q** 施放，战斗中另有 **R** 键席位终极技（消耗 100 余烬能量）；PIE 自动化入口为 `pie_action` 的 `skill` / `skill2` / `ultimate` 动作，经拥有客户端 RPC；`key_e` / `key_q` / `key_r` 则经 `PC->InputKey` 模拟真实按键走输入绑定：

- **0 号席位 · E · Ember Nova（守焰震荡）**：近身范围（半径 340 cm，对范围内所有符合条件的敌人），基础伤害 30，消耗 30 体力，冷却 5 秒。
- **1 号席位 · E · Cinder Lance（逐烬穿刺）**：前方直线通道（长 620 cm、半宽 90 cm），基础伤害 40，消耗 25 体力，冷却 4 秒。
- **0 号席位 · Q · Ember Mend（守焰回燃）**：为自身与 520 cm 内存活的入座队友恢复 30 体力（受体力上限截断；已死亡/旁观者不治疗），并为其施加约 4 秒的 `State.EmberWard` 减伤护盾（受到伤害 -30%），消耗 20 体力，冷却 8 秒。
- **1 号席位 · Q · Cinder Flare（逐烬爆燃）**：前方 520 cm、±70° 扇形内符合条件的敌人，基础伤害 20（不施加烬印；命中带烬印目标时与 Cinder Lance 同样共鸣 ×1.5（20→30）、消耗印记并触发余烬回响；Boss `Broken` 期间另乘 1.5），消耗 15 体力，冷却 6 秒。

技能由服务器权威裁决：`UAshenRelayPlayerSkillAbility`（ServerOnly、InstancedPerActor）走 GAS `CommitAbility` 校验体力与冷却（原生 GE，冷却带 `Effect.Respawn.Persist`，死亡重生后保留剩余冷却）；生命/体力不足或处于死亡/倒地/眩晕时不能施放，冷却中或体力不足的请求被 `ServerSkill` / `ServerSkill2` 拒绝且不扣资源、不播表现。基类 `ApplySkillToTarget` 为效果钩子：伤害技能默认经 `UAshenRelayCombatStatics::ApplyDamage`（附带 Boss `Broken` 倍率、技能联动倍率），Ember Mend 覆盖为对目标玩家 ASC 施加 `UAshenRelayStaminaRestoreEffect`（SetByCaller `Data.Heal`）。伤害目标过滤与普攻一致（非玩家 `MeleeTarget`、存活且有 ASC、有视线），对 Boss 生效并计入现有 Boss 仇恨与协同破防进度（同一次预警内两名不同玩家各命中一次即可协同破防，技能与普攻共用该计数）。成功后通过 `MulticastSkill(Kind)` 向客户端广播表现（复用现有攻击动画 + 约 0.35 秒地面网格：0 号橙色环、1 号蓝色前方长条、2 号绿色治疗环、3 号橙色前方扇形轮廓），服务端与专用服务器不播放。以上数值为试调值。

**烬印共鸣（D12-02 / D12-05）**：Ember Nova 命中存活敌人时附加 6 秒 **Ember Mark（烬印）**；Cinder Lance 命中带烬印的敌人时伤害 ×1.5（基础 40→60，再乘 Boss `Broken` 1.5 倍），并在命中后消耗印记（无论是否致死），无印记时仍为 40；D12-05 起 **Cinder Flare** 命中带烬印敌人同样共鸣 ×1.5（20→30，再乘 Boss `Broken` 倍率）并消耗印记，无印记时仍为 20，且 Cinder Flare 不施加印记。印记自然到期或敌人死亡时清除，无额外冷却。印记与到期时刻由服务器复制，客户端按同步时钟计算剩余秒数，Boss 面板标题行末尾显示 `Ember Mark %.1fs`。以上为试调值。

**余烬回响（D12-04 / D12-05）**：Cinder Lance 或 Cinder Flare（D12-05）命中带烬印敌人并实际消耗印记时（目标因此次命中存活；致死命中或印记已过期/已清除不触发），服务器为双方存活入座玩家（含施法者）各恢复 10 体力（受体力上限截断），无额外冷却；该回馈与烬印共鸣共用同一消耗事件（基类 `ConsumeEmberMarkAndEcho`），经由 `UAshenRelayStaminaRestoreEffect`（SetByCaller `Data.Heal`）施加到目标玩家 ASC，体力变化随属性复制反映到双方 HUD。无印或未消耗印记的技能不触发回响。数值为试调值。

**余烬护幕（D12-06 / D12-07）**：Ember Mend 在恢复体力的同时为每个被治疗目标施加约 4 秒的 `State.EmberWard`（受到伤害 -30%，例如 20→14），到期自动清除、重生时作为临时状态清除（不跨重生保留）。减伤在唯一伤害管线 `UAshenRelayCombatStatics::ApplyDamage` 内按 `State.EmberWard` 标签乘 0.7 完成，只影响携带护幕的玩家受击（Boss/敌人/探针伤害均适用），不改变技能/普攻对敌人的输出，也不影响 Boss `Broken` 倍率。护幕状态由服务器 `AAshenRelayPlayerState` 复制 `bEmberWardActive`/`EmberWardUntil`（按服务器时钟计算剩余秒数，到期归零，重生清除），本地与队友面板标题行在护幕期间追加 `Ward %.1fs`（D12-07）。数值为试调值。

**第二技能（D12-03）**：Q 键经 `RequestSkill2` → `ServerSkill2` RPC → `TryActivateSecondSkillForServer()` 触发；`EnsureStartupAbilitiesGranted` 为入座玩家额外授予第二技能后，每名入座玩家 ASC 共 3 个能力（Strike + E 席位技能 + Q 第二技能，旁观席 0）。第二技能同样由服务器权威校验体力/冷却/死亡/倒地/眩晕；冷却中或体力不足的请求被拒绝且不扣资源、不广播，成功施放会取消进行中的近战攻击窗。Ember Mend 以施法者为源、目标为队伍玩家（入座且存活）的 ASC，跨端体力通过属性复制；Cinder Flare 复用统一的敌人目标过滤、伤害管线与协同破防计数，不施加烬印；D12-05 起对带烬印目标使用与 Cinder Lance 相同的共鸣倍率（×1.5）、命中后消耗印记并触发余烬回响。

**余烬能量与 R 键终极技（D12-09）**：每名入座玩家新增服务器权威的 **Ember Energy（余烬能量，0..100，复制到客户端）**：普攻命中 +10、技能命中非玩家目标 +15、余烬回响 +10，探针 `pie_asc_energy` 可设置（超过上限截断到 100），自动或手动重生清零。能量达到 100 且终极技不在冷却时，按 **R** 施放本席位终极技（`pie_action` 的 `key_r` 经 `PC->InputKey` 模拟真实按键，`ultimate` 直接请求；控制器与角色均绑定 R，处于战斗或存在存活 Boss 时由 `AAshenRelayPlayerController::ReadyInput` 转发到角色 `RequestUltimate`，非战斗阶段仍为大厅准备键）：
- **0 号席位 · R · Ember Requiem（余烬安魂）**：消耗 100 能量，冷却 12 秒；对 500 cm 内符合条件的敌人造成 40 伤害并施加 6 秒烬印，同时为 700 cm 内入座存活玩家恢复 40 体力并施加约 4 秒余烬护幕。
- **1 号席位 · R · Cinder Cataclysm（爆燃天灾）**：消耗 100 能量，冷却 10 秒；前方 700 cm、±80° 扇形内符合条件的敌人受到 60 伤害（带烬印目标 ×1.5=90），命中带烬印目标时消耗印记并触发余烬回响（双方存活入座玩家各 +10 体力、+10 能量）。

终极技同样由服务器权威校验：仅施法者支付 100 能量；能量不足、死亡/倒地、冷却中或闪避中被拒绝且不产生消耗与表现；冷却 GE 带 `Effect.Respawn.Persist`，重生后保留剩余冷却。数值均为试调值。

**终极技表现与命中反馈（D11-02）**：施放成功经既有 `MulticastSkill(Kind)` 广播客户端表现（约 0.35 秒后自动清除，权威/服务端不播放）：Kind 4 为 700 cm 绿环 + 500 cm 琥珀环（共 112 段），Kind 5 为前方 700 cm ±80° 绯红扇形（40 弧段 + 6 辐条，共 46 段）。命中反馈飘字新增 `PlayerUltimate`（`kind` 5，金黄色、按 ×1.35 放大）用于两种终极技的 40 / 90 伤害。`pie_hud` 增加 `local_ember_energy`、`local_max_ember_energy`、`teammate_ember_energy`、`teammate_max_ember_energy`、`local_ultimate_name`、`local_ultimate_cost`、`local_ultimate_cooldown`、`local_ultimate_ready`，`pie_action` 玩家行增加 `ember_energy`、`ember_energy_max`、`ultimates`（已播放终极技 cue 次数）；HUD 本地与队友面板新增能量条与 `EN x/100`，本地面板新增 `[R] <终极技名>` 的 `Ready` / `Cooldown x.xs` / `Need x energy` 状态行，并相应调整面板高度与窄屏 Boss 面板位置避免重叠。

## D14 Boss 新招式与协作策略（余烬缚锁 / Ember Grip）

Boss 进入第二阶段（半血 `Shift` 之后）且冷却就绪时，若一名入座存活玩家与 Boss 距离超过 320 cm（落单），而另一名队友在 Boss 220 cm 内且可见，Boss 会对落单者施放 **Ember Grip（余烬缚锁）**：预警 2.2 秒，落单者脚下出现 160 cm、24 段红色圆环（随受害者移动重绘），两端客户端 HUD 顶部显示 `GRIP WARNING  x.xxs   TEAMMATE HIT THE BOSS TO FREE` 横幅（`boss_action="Grip"`、`boss_warning_radius=160`、`local_in_boss_warning=true`）。

- **解救成功**：预警期间由**队友**（不是被缚者）对 Boss 造成任意伤害，立即打断预警并进入 `Recover`，被缚者不受伤，`grip_rescued` +1；该次命中不计入协同破防进度/次数。
- **失败**：预警自然结束仍无人解救，`grip_failed` +1，被缚者受到 30 点 `BossAttack` 伤害（若已死亡则不结算伤害）。
- **中断**：预警期间被缚者或队友死亡/失去 Pawn，`grip_interrupted` +1；随后预警仍会结束并结算存活受害者 30 点伤害，但不增加 `grip_failed`。
- **处理**：尽量保持两人在 Boss 附近；被缚时立即由队友攻击 Boss 解救。原 `Quake`/`Cleave` 协同破防机制不变（仅在这两种预警期间由两名不同玩家命中 Boss 触发 `Broken`，Grip 不计入）。以上数值为试调值。

`pie_action` 新增 PIE 专用夹具 `away`（服务端按与 Boss 的相对位置直接向远处闪避，避免依赖客户端朝向），Boss 行新增 `grip_rescued`/`grip_failed`/`grip_interrupted`；Grip 预警与恢复播放专属客户端音效 `GripStart=14` / `GripEnd=15`（权威世界不播放不计数）。`pie_test_grip` 分四次 PIE 会话（需 `-AshenAllowManualRespawn`，默认登录门禁自动注册账号或 `-AshenNoLogin`）验证上述成功、失败与中断，并确认破防计数不被干扰、客户端 Grip 音效种类（预警 14、恢复 15，权威 0/-1）、failure 场景预警与清除后的两端视口横幅红底像素占比（≥0.25 / ≤0.05，截图 `d14_grip_warning`/`d14_grip_cleared`），以及经 `pie_net_emulation` 施加 60 ms 延迟后仍为单次解救（结束 `NetEmulation.Off`）；旧破防机制由 `pie_test_boss`/`pie_test_break`/`pie_test_battle` 回归。

**终极技边界与护幕/印记到期（D12-11）**：Ember Requiem 的 4 秒余烬护幕（玩家行与 HUD 的 `ember_ward*` 字段）先于 6 秒烬印到期：护幕到期后三端 `ember_ward=false`、剩余 0 且两端 HUD 护幕字段清除，而 Boss 行与 HUD 的 `ember_mark`/`boss_ember_marked` 仍为 true 且剩余约 1.9 秒；印记自然到期后 Boss 行与两端 HUD 的印记字段归零且不残留。带烬印的 Cinder Cataclysm 命中 Boss `Broken` 目标时依次乘 `Broken` 1.5 与烬印 1.5：60×1.5×1.5=135，并清除 `Broken`（转入 `Shift`）、消耗印记、触发余烬回响（双方存活入座玩家 +10 体力/+10 能量）。

HUD 玩家面板显示 `[E] Ember Nova` / `[E] Cinder Lance` 及 `[Q] Ember Mend` / `[Q] Cinder Flare` 的 `Ready` / `Cooldown` / `Need stamina` 状态，Boss 面板标题行在被烬印标记时追加 `Ember Mark %.1fs`，本地与队友面板标题行在余烬护幕期间追加 `Ward %.1fs`；`pie_hud` 读取 `local_skill_name`、`local_skill_cost`、`local_skill_cooldown`、`local_skill_ready`、`local_skill2_name`、`local_skill2_cost`、`local_skill2_cooldown`、`local_skill2_ready`、`boss_ember_marked`、`boss_ember_mark_seconds`、`local_ember_ward`、`local_ember_ward_seconds`、`teammate_ember_ward`、`teammate_ember_ward_seconds`、`hit_feedback_count`、`hit_feedback_total`、`hit_feedback_last_amount`、`hit_feedback_last_kind`、`hit_feedback_last_age`，`pie_action` 玩家行 `skills` 为已播放技能 cue 次数、`skills2` 为第二技能 cue 次数、`ember_ward`/`ember_ward_seconds` 为护幕状态与剩余秒数，Boss 行 `ember_mark`/`ember_mark_seconds` 为烬印状态与剩余秒数；`pie_asc_stamina` 支持可选 `slot` 只设置该席位服务器 PlayerState 的体力。`pie_test_skill` 在干净 `L_ProvingGround` 下用 `-AshenNoLogin`（或其它登录旁路）编辑器验收：先 0 号召唤 Boss、Nova 命中推进破防 1/2 并施加 6 秒烬印，再 1 号带印 Lance 命中（伤害 60）完成协同破防、消耗印记并为双方回复 10 体力（0 号 70→80、1 号 100−25+10→85），随后验证冷却中与体力不足拒绝、冷却后补满体力无印 Lance（伤害 40、不触发回响）；最后验证 Q 技能：Ember Mend（40/30 → 50/60，消耗 20 并共恢复 60）、无印 Cinder Flare（Boss 110→90、消耗 15），两者 HUD 字段、cue 计数与冷却中/低体力拒绝；再验证 D12-05 爆燃共鸣：0 号召唤 Nova 重新施加烬印（Boss 90→60、0 号体力 70），1 号带印 Flare 命中（伤害 30、Boss 60→30、消耗印记）并为双方回复 10 体力（0 号 70→80、1 号 100−15+10→95），核对 HUD 冷却/体力与印记清除；再验证 D12-06/D12-07 余烬护幕：Ember Mend 施加护幕后，三端玩家行 `ember_ward` 为 true 且剩余秒数 >0，两端 HUD 本地/队友面板 `local_ember_ward`/`teammate_ember_ward` 为 true 且剩秒 >0；满血 100 的 20 伤害探测仅掉 14（`Ward=1`、100→86），等待约 4 秒到期后三端 `ember_ward` 归 false/0、两端 HUD 护幕字段归 false，再探测恢复满额 20（`Ward=0`、100→80）；最后停止 PIE 并验证恢复；默认登录门禁场景另由 `pie_test_login` 回归。

**验收与回归（D12-08）**：`pie_test_skill` 新增 `suite` 参数——`main`（默认，原有 Boss 技能链路）、`edges`（边界与协作套件）、`all`（串联两者并汇总 issues）。`edges` 覆盖：`pie_action` 的 `key_e` / `key_q`（`PC->InputKey` 模拟按下、下一帧派发、0.1 秒后抬起，经真实输入绑定触发技能）；普通近战敌人（`enemy` 动作生成）上的 Nova 施印、带印 Lance ×1.5 与余烬回响（含 95 体力 +10 截断到 100）、Flare 致死（无回响）与无印基线、致死带印 Lance 不触发回响、护幕下 Jab 10→7；临时状态（`pie_asc_temp_state` 含 +20 体力上限）与死亡时 E/Q 拒绝且不扣资源、无 cue；手动重生（`pie_respawn client`，需 `-AshenAllowManualRespawn`）清除临时状态与护幕并保留冷却 GE；自动重生（约 5 秒）清除护幕并保留冷却 GE；Boss `Broken` 下 Nova 与带印 Lance 叠加倍率（40×1.5×1.5=90）且护幕不削弱对 Boss 输出。默认登录门禁下 `_skill_pie_start` 会自动注册并登录两个测试账号，因此 `pie_test_skill` 不再必须 `-AshenNoLogin`（运行 `edges`/`all` 需 `-AshenAllowManualRespawn`）。`pie_action` 的 `approach` 在无 Boss 时对首个存活普通敌人保持 300 cm 停距。本轮同时修复属性集即时 GE 治疗写 Stamina BaseValue 未按上限截断的问题（新增 `PreAttributeBaseChange`，与 `PreAttributeChange` 共用截断），确保满体力治疗不会造成后续扣费异常。

**命中反馈飘字（D11-01）**：所有真实伤害统一经 `UAshenRelayCombatStatics::ApplyDamage` 产生，按来源标记 `EAshenRelayHitFeedbackKind`（`0` 普攻、`1` 技能、`2` 普通敌人近战、`3` Boss 攻击、`4` 调试伤害）；仅在目标生命实际下降后，服务器以受害者化身位置（玩家取 Pawn，敌人/探针靶取自身）头顶上方生成事件，由 `AAshenRelayGameState::QueueHitFeedback` 在服务端 `Tick` 内通过 `MulticastHitFeedback` 多播到所有客户端（拒绝、免疫或未掉血不产生，单次伤害只产生一条，不重复）。两端 `AAshenRelayHUD` 为活动事件绘制向上漂移并逐类型着色的伤害数字，约 1.1 秒后自动过期清除、无残留；`pie_hud` 读取 `hit_feedback_count`（活动飘字数）、`hit_feedback_total`（累计收到事件数）、`hit_feedback_last_amount`、`hit_feedback_last_kind`、`hit_feedback_last_age`。本地验收 `pie_test_feedback`（需干净 `L_ProvingGround` 且非 PIE；默认登录门禁自动注册账号，失败时可用 `-AshenNoLogin`；敌人夹具需 `-AshenAllowManualRespawn`）分两个 PIE 会话核对普攻（20）、Ember Nova（30）、调试伤害（8，两玩家各一条）、普通敌人 Jab（10）与 Boss Quake（16，同时命中两玩家）五类事件在两端 HUD 各出现一次、总数按事件去重累加、约 1.1 秒后清除且不再递增，并验证第二会话基线归零与地图恢复。本轮未加入音效、粒子、镜头震动与受击动画（项目当前无音频资源）。D11-02 起飘字类型新增 `PlayerUltimate`（`kind` 5，金黄色 ×1.35 放大），用于 Ember Requiem（40）与 Cinder Cataclysm（90）的终极技命中反馈。

**攻击/受击/技能音效、镜头震动与 Boss 预警（D11-03 / D11-04）**：新增无音频资源的客户端程序化音效 `FAshenRelaySfx`（`Source/AshenRelay/AshenRelaySfx.h/.cpp`，运行时合成 22050 Hz 单声道 16-bit PCM 并经 `USoundWaveProcedural` 播放；权威世界或 `NM_DedicatedServer` 直接拒绝，不播放也不计数）：`0` PlayerSwing、`1` PlayerHit、`2`–`7` 六个技能/终极技（Ember Nova/Cinder Lance/Ember Mend/Cinder Flare/Ember Requiem/Cinder Cataclysm）、`8` EnemySwing、`9` EnemyHeavy、`10` EnemyStagger、`11` EnemyDeath、`12` BossWarning、`13` BossImpact、`14` GripStart（Ember Grip 预警）、`15` GripEnd（Grip 后恢复）。角色本地受击与终极技施放（Kind ≥ 4）触发本地镜头震动（受击 0.55 / 0.35 s、终极技 0.9 / 0.5 s，按剩余时间平方衰减归零，仅调整本地 `FollowCamera` 相对位置与旋转，非本地与权威世界恒为 0）；敌人与 Boss 在客户端 `OnRep_Action` 切换动作时按动作播放对应音效（Jab→EnemySwing、Heavy→EnemyHeavy、Stagger/Broken→EnemyStagger、Dead→EnemyDeath、Quake/Cleave→BossWarning、预警结束转 Recover→BossImpact；Grip→GripStart、Grip 后 Recover→GripEnd）。HUD 在本地玩家处于 Boss 当前预警范围（`AAshenRelayBoss::IsLocationInWarning`：圆形半径或扇形 ±60°、高度差 ±130 cm）时于顶部绘制 `... WARNING x.xxs MOVE OUT OR DODGE` 横幅。`pie_action` 玩家行新增 `sfx`（已播放音效次数）、`sfx_kind`（最近音效种类）、`shakes`/`shake`/`shake_peak`（本地震动次数、当前强度、最近一次峰值）；敌人/Boss 行新增 `sfx`/`sfx_kind`/`cues`/`segments`/`seconds`/`radius` 等预警与表现字段；`pie_hud` 新增 `boss_warning_radius`、`boss_warning_cone`、`local_in_boss_warning`。`pie_test_feedback` 扩展为同时覆盖狂暴普通敌人 Heavy（18）飘字与 Stagger/Heavy 音效、玩家受击动画/音效/镜头震动峰值与衰减归零、各类客户端音效计数（权威世界为 0）、Boss 预警快照（半径 300、非扇形、本地处于危险、60 段预警环）并在命中后清除（详见本地测试）。

## D07 客户端 HUD 与性能观测

本地网络客户端会自动创建 `AAshenRelayHUD`（`AHUD` Canvas 绘制，服务端世界不创建），只读取已复制数据：左列本地/队友生命与体力条（死亡标记）；本地玩家面板下方依次显示当前席位第一技能 `[E] <技能名>` 与第二技能 `[Q] <技能名>` 的 `Ready` / `Cooldown x.xs` / `Need <消耗> stamina` 状态。宽视口（宽度 ≥ 840）时右列顶部为 Boss 血条/阶段/当前动作/预警剩余秒数/协同破防进度（`Break n/2`）/破防次数与中断次数/`Broken` 倒计时（带烬印时标题行末尾显示 `Ember Mark %.1fs`），下方为性能面板（FPS、平均/P95/最大毫秒、Samples、Ping），窄视口（如浮动 PIE 窗口）依次堆叠在玩家面板下方。`AAshenRelayGameState` 同时维护本地 4096 帧滚动窗口的帧间隔采样（不复制），每 600 帧输出一条 `[PIE Net][AAshenRelayGameState][FrameStats]` 日志。

使用 `pie_hud` 读取每个 PIE 世界最近一帧的 HUD 快照，使用 `pie_frame_stats` 读取或重置（`reset=true`）各世界帧耗时。`pie_test_battle` 在干净试炼场同一 PIE 局内连续两轮完整 Boss 战斗（含阶段切换、协同破防与最终击杀），逐阶段核对两客户端 HUD 与三端复制状态，记录 Ping、帧耗时与跨端位置差，结束后恢复原地图。数值均为试调值。

## D08 作品展示

可复现运行说明、实际采集的演示截图/动图与按阶段对应的技术复盘见 [Docs/DEMO.md](Docs/DEMO.md)，媒体位于 `Docs/Demo/`（6 张客户端视口截图 + 76 帧 `battle_demo.gif` + 由 75 帧复跑序列合成的 H.264 无声 `battle_demo.mp4`，覆盖开局 HUD、Boss 震地预警、协同破防、半血 Shift 与击杀）。

在双人 PIE 中加入 `pie_screenshot`（单张，可选 `slot`/`name`/`run`）或 `pie_record`（固定长度 PNG 序列，`slot`/`name` 必填，可选 `interval`/`frames`/`run`），`pie_test_demo` 会一次跑完脚本化 Boss 战斗并自动采集截图与序列；三者直接读取 PIE 客户端视口的渲染目标（含 Canvas HUD，不含编辑器 UI），先校验目标再写入本次独立 run 目录：截图在 `Saved/Screenshots/WindowsEditor/<run>/`，序列在 `Saved/Screenshots/Sequence/<name>/<run>/`。工具不删除、不覆盖已有文件（未指定 `run` 时自动分配唯一目录，显式 `run` 冲突时报错）；`pie_test_demo` 报告按本次实际落盘路径与帧数记录。需要编辑器开发插件 `AshenMCPBridge`（`CaptureViewport`/`CaptureViewportSequence`）。GIF（Pillow）与 MP4（FFmpeg，libx264、60 fps 补帧、无音轨）合成步骤见 [Docs/DEMO.md](Docs/DEMO.md)。演示采集中的帧耗时数字包含回读/编码开销，性能结论仍取 `pie_test_battle`。

## 本地测试

AshenMCP 通过 stdio 为代理提供编辑器命令（见 [Tools/AshenMCP](Tools/AshenMCP/ROADMAP.md)）。在编辑器打开且队列就绪时，`pie_test_pair` 验证双人三端身份/角色，`pie_test_respawn` 验证 client 与 server 两轮重生、ASC 归属/Avatar 重绑/统一接口/授予与委托不重复及属性复制，`pie_test_break` 验证 D06 协同破防的成功、失败、中断与 `Broken` 窗口，`pie_test_battle` 验证 D07 同局两轮完整 Boss 战斗、客户端 HUD 快照、帧耗时与弱网同步记录，`pie_test_demo` 采集 D08 演示截图与帧序列；`pie_test_lock` 验证敌人优先锁定与本地镜头隔离，`pie_lobby` 核对阶段、人数与角色归属，`pie_test_rounds` 与 `pie_test_round_edges` 验证 D09 正式三局及取消、团灭、同帧「余烬同归」、掉线宽限/重连、补位和再战清理，`pie_login` 驱动登录面板（`login`/`register`/`type_login`/`type_register`），`pie_test_login` 验证默认登录门禁、加盐账号库、入座、重复登录拒绝与同账号宽限恢复（D12-11 起离场前先由 1 号施放 Cinder Flare 并经探针设置体力 65/能量 60、0 号施放 Ember Mend，重连恢复后核对缺席席位 Q 冷却、体力 80、能量 60 与双方 4 s 护幕仍在且两端 HUD 一致），`pie_test_skill` 验证 D12-01～D12-08 两名玩家差异化 GAS 主动技能（守焰震荡/逐烬穿刺/守焰回燃/逐烬爆燃）及烬印共鸣、余烬回响、爆燃共鸣的消耗、冷却、协同破防推进、印记施加与消耗、带印 ×1.5（Cinder Lance 与 Cinder Flare）与无印基线、消耗印记后双方 +10 体力与无印不回气、第二技能恢复/扇形伤害/拒绝、余烬护幕的减伤/状态复制/本地与队友面板 `Ward x.xs` 可见及到期清除、HUD 与复制表现（`suite` 默认 `main`；`edges`/`all` 另含 `key_e`/`key_q` 模拟按键、普通近战敌人、临时状态/死亡拒绝、手动与自动重生、体力上限截断、Boss `Broken` 叠加，需 `-AshenAllowManualRespawn`；默认登录门禁下自动注册测试账号，旧回归仍可在 `-AshenNoLogin` 下运行）。`pie_test_feedback` 验证 D11-01/D11-03/D11-04 命中反馈、音效、镜头震动与 Boss 预警：普攻（PlayerBasic 20）、Ember Nova（PlayerSkill 30）、调试伤害 `pie_asc_damage`（Debug 8，两玩家各一条）、普通敌人 Jab（EnemyMelee 10）与 Boss Quake（BossAttack 16，两玩家各一条）在两端 HUD 各出现一次，约 1.1 秒后活动飘字清零、累计事件数不再递增且不重复；并核对客户端音效计数与种类（PlayerSwing/PlayerSkill/PlayerHit/EnemySwing/EnemyHeavy/BossWarning/BossImpact，权威世界为 0）、受击动画与本地镜头震动峰值（`shake_peak > 0.03`）及衰减归零（非本地不震动）、普通敌人狂暴后的 Heavy 18 飘字与 Stagger/Heavy 音效、Boss 预警快照（半径 300、非扇形、本地处于危险、客户端 60 段预警环）及命中后清除，并在预警与清除瞬间抓取两端客户端视口 PNG、以顶部红底像素占比（预警 ≥0.25、清除 ≤0.05）做像素级横幅校验；第二会话核对基线归零并恢复地图（默认门禁自动注册账号或 `-AshenNoLogin`，敌人/Boss 夹具需 `-AshenAllowManualRespawn`）。`pie_test_ultimate` 验证 D12-09/D11-02 终极技全链路：4 能力授予、Ember Energy 复制与 150→100 截断、HUD 能量/终极技名称与就绪、死亡/低能量/冷却拒绝、自动重生清零、Boss 普攻 +10 与 Ember Nova +15、`key_r` 注入 Ember Requiem（40 伤害、6 s 烬印、双方 +40 体力与 4 s 护幕、施法者扣 100 能量、Kind 4 FX 112 段与 Kind 5 40 飘字）、`ultimate` 触发 Cinder Cataclysm（带印 ×1.5=90、消耗印记、余烬回响 +10 体力/+10 能量、Kind 5 FX 46 段与 90 飘字）、冷却中满能量 R 键被拒、4 s 余烬护幕先于 6 s 烬印到期与印记自然到期后 Boss 行/两端 HUD 清除、新 PIE 会话中带烬印 Cinder Cataclysm 命中 Boss `Broken` 目标造成 60×1.5×1.5=135 并触发余烬回响与 `Shift`（需 `-AshenAllowManualRespawn`，默认门禁自动注册账号）；`pie_asc_energy` 为能量探针。`pie_test_lag` 验证 PIE 内引擎弱网（`pie_net_emulation` 对 PIE 世界执行 `NetEmulation.PktLag/PktLoss/Off`）：60 ms 延迟下 Ember Requiem 扣费/治疗/护幕只结算一次、客户端终极技 cue 恰 1 次且 0.35 s 特效清 0，120 ms 延迟 + 5% 丢包下探针靶普攻伤害 20（100→80）、+10 余烬能量与可靠飘字各恰 1 次、稳定后无重复或残留。`pie_test_grip` 另验证 Grip 专属客户端音效种类（`GripStart=14`/`GripEnd=15`，权威世界 0/-1）、failure 场景预警与清除后的两端视口横幅红底像素占比（预警 ≥0.25、清除 ≤0.05）与 60 ms 延迟（`pie_net_emulation`）下单次解救。当前 AshenMCP 2.0.0-beta.41 共 247 个工具（新增 `pie_net_emulation`、`pie_test_lag` 与 `pie_test_grip`；`pie_test_feedback` 增加 Boss 预警横幅像素校验，`pie_test_login` 护幕保留断言按经过时间容错，`pie_action` 增加 `away` 夹具与 Boss 行 `grip_rescued`/`grip_failed`/`grip_interrupted`）。

独立 DS 的本地验收见 [STATUS.md](Docs/STATUS.md) 的 D01-03 交接：`Saved/AshenMCP/ds_probe.py`（本地辅助）启停三进程并解析 `Saved/Logs/DSProbe/` 日志，报告写到 `Saved/AshenMCP/Reports/d01-03-ds.json`。
