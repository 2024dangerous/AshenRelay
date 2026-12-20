# D09-00 正式对局规则与接口（已确认）

> 状态：**2026-12-20 用户逐项确认；D09-01/02/03/04 已按本页实现并集成验收，随 v0.2.0 发布**。本页为 D09 正式对局的规则依据；参数与边界以本页为准，若需调整再改本页并记录。基线 `108efa4`（`v0.1.0`），关联 [ROADMAP D09–D15 建议路线](ROADMAP.md#d09-d15)、[v0.1.0 审查](REVIEW-v0.1.0.md) 与 [STATUS](STATUS.md)。

## 1. 用户确认结论（2026-12-20）

| 编号 | 决策项 | 确认结果 | 关键参数/说明 |
| --- | --- | --- | --- |
| Q1 | 参战人数上限与第三人 | **C：第三人旁观，不参战；规则可扩展到多人模式** | 默认 `MaxCombatants=2`（可配置）；超出者进旁观，无参战槽位/Pawn，可读取对局阶段与结果；不写死“只能 2 人”，以后提高上限即可支持多人模式（HUD、破防阈值随之配置化） |
| Q2 | 团灭与局内死亡重生 | **A：保留单人自动重生，全员同时死亡即团灭判负；重生延迟改为 5 秒** | `RespawnDelay = 5.f`；两名参战玩家同时处于死亡状态 → 团灭，立即 `Defeat` 并取消所有待重生计时器 |
| Q3 | 同帧击杀与团灭优先级 | **A：胜利优先，并新增特殊胜利结局** | 同一服务端裁定帧内 Boss 生命 ≤0 且全员死亡 → 仍判 `Victory`，但标记为特殊胜利结局「余烬同归」（见 §3） |
| Q4 | 对局中掉线处理 | **B：保留槽位与状态 15 秒，允许重连继续；超时按 A 处理** | 宽限 `ReconnectGraceSeconds = 15.f`（2026-12-20 用户要求由 10 秒调整为 15 秒，见 D10-01）；`InCombat` 超时 → 剩余参战玩家 `Defeat`；对局外超时 → 释放槽位/取消准备 |
| Q5 | 退出/补位/重连槽位规则 | **配合 Q4-B 的 B 方案：只在等待/准备阶段允许补位，局中槽位锁定** | 宽限内用同一账号重新登录取回原槽位；`WaitingForPlayers`/`Preparing` 新登录取最低空槽；进入开战流程后新登录不能占参战槽位（成为旁观者） |
| Q6 | 再战方式与清理范围 | **A：结算后双方都确认再战才开新局** | 局号 +1；清理旧 Boss/敌人/计时器/临时状态/连段/准备/统计；保留槽位与玩家身份 |
| Q7 | 个人统计 | **B：服务端累计并复制每槽位统计，结算界面只读展示** | 字段见 §7；只由服务端累加，不参与规则；每局清零 |
| Q8 | 调试生成入口 | **A：调试入口与正式流程严格分离** | `-AshenBoss`/`-AshenEncounter`/`AshenBoss` 仍供编辑器/探针回归，不参与正式开战、胜负与统计；正式 Boss 仅在 `InCombat` 由流程生成 |
| D02-01 | 锁定策略 | **A：敌人优先；无敌人时回退队友** | 范围内有 `Lockable` 非玩家候选时只在其中按距离循环；无此类候选时再选存活队友；镜头仍仅本地 |

## 2. 现状基线（确认时核对，2026-12-20）

- 引擎默认 `AGameSession::MaxPlayers=16`，项目 `Config/` 未覆盖；实测第三人能加入并获槽位 2，且能参与破防（`Saved/AshenMCP/Reports/d09-01-*.json`）。`AAshenRelayGameMode` 无 `PreLogin`、无人数上限逻辑。
- `NotifyPlayerDied` 启动 `RespawnDelay`（原 3 s，`EditDefaultsOnly`）计时器后 `RespawnPlayer`；`Logout` 清待重生计时器并打日志；无宽限、重连识别或阶段判断。`-AshenAllowManualRespawn` 仅调试用。
- `AAshenRelayGameState` 只有玩家列表与 D07 本地帧耗时窗口，无局号/阶段/截止时间/结果/统计。`AAshenRelayHUD` 固定显示本地 + 单个 `Teammate*` 面板，`PlayerRows` 计入全部有效槽位；第三人状态不会出现在他人队友面板。
- `AAshenRelayBoss::BreakContributors` 按攻击者去重，任意 2 名不同玩家命中预警中的 Boss 即 `Broken`（`RequiredBreakContributors=2` 目前为 `constexpr`）。
- 调试入口：`RestartPlayer` 首次按 `-AshenBoss`/`-AshenEncounter` 生成；PIE 控制台 `AshenBoss`（`WITH_EDITOR`）经可靠 RPC 生成。
- 锁定：`AAshenRelayCharacter::IsLockCandidate` 接受 20 m 内存活队友与带 `Lockable` 标签的敌人/探针靶；`CycleLock` 按平方距离升序循环，队友更近时先锁队友；只改本地 `CameraBoom`。

## 3. 特殊胜利结局：「余烬同归」（Q3 描述，建议文案）

- **触发条件**：服务端帧尾统一裁定时，Boss 生命 ≤0 **且**该裁定点所有参战玩家均处于死亡状态（同帧互杀/同归于尽）。按 Q3-A 仍判胜利。
- **与普通胜利的区别**：只区分“结局表现/记录”，不改胜负归属、奖励规则或流程（仍走 `Victory`、仍由双方确认再战、统计照常结算，死亡照记）。结算后同样锁存，不允许后续延迟伤害或请求改判。
- **复制字段建议**：`Result ∈ {None, Victory, Defeat}` + `bSpecialVictory`（或枚举 `VictoryKind ∈ {Standard, LastEmber}`）。`Result=Victory` 且 `LastEmber` 即为特殊结局；客户端/HUD/测试只读，不在客户端判定。
- **文案建议**：
  - 中文标题：**「余烬同归」**；副标题/说明：“Boss 倒下的同一刻，最后一点余烬也燃尽了——灰烬中的链接仍将胜利留给了你们。”
  - 普通胜利保持「胜利」，失败为「失败」；特殊结局用不同于普通胜利的标题/色带（结算界面在 D09-03 实现，颜色与图标可再调）。
  - 代码标识建议：`ERelayVictoryKind::LastEmber`（`Standard` 为普通）；文案集中为常量，后续改名不影响规则。
- **验收**：构造同帧 Boss 死亡 + 两名玩家同时死亡，三端 `Result=Victory`、`LastEmber` 且 HUD 显示「余烬同归」；普通胜利 `Standard`；结算后再施加延迟伤害/再战请求不改判、不重复结算。

## 4. 状态机与流程（已确认，实施拆分到 D09-01/02/03/04）

阶段由 `AAshenRelayGameMode`（仅服务端）驱动，`AAshenRelayGameState` 复制 `MatchId`、`Phase`、`PhaseEndTime`（服务器世界时间）、`Result`、`bSpecialVictory`（命名以 D09-01 实现为准）。状态名为建议标识：

| 阶段 | 进入条件 | 服务端职责 | 复制字段 | 退出 |
| --- | --- | --- | --- | --- |
| `WaitingForPlayers` | 地图开始 / 结算后再战清场后 | 等待参战人数达到 `MaxCombatants`（默认 2）；超出者旁观（Q1-C） | `MatchId`、`Phase`、`Result=None` | 参战人数到齐 → `Preparing` |
| `Preparing` | 参战到齐 | 接收参战玩家准备/取消；校验身份、槽位与 `MatchId`；允许等待/准备阶段补位（Q5-B）；调试入口仍可用于回归，不算正式开战 | `Phase`、`PhaseEndTime=0`、每槽位 `bReady` | 全部参战玩家准备 → `Countdown`；有人取消 → 保持 `Preparing` |
| `Countdown` | 全员准备 | 设 `PhaseEndTime = Now + CountdownSeconds`（默认建议 3 s，可调）；槽位锁定；倒计时中取消/掉线回退规则见 §5/§6 | `Phase`、`PhaseEndTime` | 到期 → `InCombat`；取消/掉线超时 → `Preparing` |
| `InCombat` | 倒计时到期 | 仅此处生成本局 Boss；槽位锁定；裁定伤害、5 s 重生、团灭；帧尾统一裁定胜负；累计统计 | `Phase`、`MatchId`、`Result`、`bSpecialVictory` | Boss 死亡（可含 `LastEmber`）→ `Victory`；否则全员死亡 → `Defeat` |
| `Victory` / `Defeat` | 服务端单次结算 | 锁存 `Result`/`bSpecialVictory`；取消待重生计时器；停止/清理战斗；拒绝重复结算与开战请求 | `Phase`、`Result`、`bSpecialVictory`、统计 | 双方参战玩家确认再战（Q6-A）→ 清场、`MatchId+1`、`Preparing` |
| 再战确认 | `Victory`/`Defeat` 后 | 记录各参战槽位确认；校验 `MatchId`/身份；重复/上一局请求拒绝；重复请求幂等 | `bRematchReady`（或复用 `bReady`，D09-02 定） | 全部参战确认 → 清理并开新局；有人离开 → 取消其确认并等待/补位 |

通用约束：

- 客户端只发请求（准备/取消/再战与显式重连标识），服务端按发送者 `PlayerState`/槽位、`MatchId`、阶段校验；重复、过期或旁观者请求一律拒绝且不产生副作用。
- 每局只结算一次：结算锁存后，延迟伤害、定时器回调与旧请求不能改判或开启新局。
- `RespawnDelay = 5.f`（Q2）；单人死亡后 5 s 自动重生，重生仍走 `PrepareForRespawn` 与 `RespawnPlayer`；全员同时死亡由帧尾裁定团灭，取消所有待重生计时器。
- 调试入口（Q8-A）：`-AshenBoss`/`-AshenEncounter`/`AshenBoss` 仅在 `WaitingForPlayers`/`Preparing` 且非正式流程阶段生效（或明确标记为调试并发，不推进阶段、不写统计），`Countdown` 开始后不再响应，避免与正式 Boss 重复；正式 Boss 只在 `InCombat` 生成。

## 5. 同帧结算（Q3-A 已确认）

服务端在同一帧帧尾按固定顺序裁定：

1. 若 `Boss` 生命 ≤0：`Victory`；若同时所有参战玩家死亡 → `bSpecialVictory=true`（「余烬同归」）。
2. 否则若所有参战玩家死亡：`Defeat`。
3. 否则继续 `InCombat`。

结果锁存（`Result` 从 `None` 变为 `Victory`/`Defeat` 后不再变化），并取消待重生计时器。团灭判定以参战槽位集合为准（不是固定 `{0,1}`），便于未来扩展多人模式。

## 6. 掉线、宽限重连与补位（Q4-B / Q5-B，已确认）

- **对局中掉线（`InCombat`）**：该参战槽位与状态保留 `ReconnectGraceSeconds = 15.f` 秒；记录槽位、玩家账号（`AccountName`/`AccountId`）、掉线时间。宽限内原玩家重连（同一账号登录匹配）→ 取回原槽位与原 PlayerState/ASC/统计数据，重建 Pawn 恢复参战；超时未重连 → 剩余参战玩家 `Defeat`（若已无参战玩家则同样 `Defeat` 结算），释放该槽位，允许之后再战/准备阶段补位。
- **对局外（`WaitingForPlayers`/`Preparing`/`Countdown`）掉线**：同样保留槽位 15 s 供原玩家用同一账号重连；`Countdown` 中掉线时倒计时暂停/回退到 `Preparing` 并取消准备，宽限超时则释放槽位并取消准备；`WaitingForPlayers`/`Preparing` 允许新账号登录补位（占最低空闲参战槽位），补位成功即视为原宽限记录作废。
- **对局中（`Countdown` 起至结算完成前）槽位锁定**：新账号登录（非宽限重连）不能占参战槽位，按 Q1-C 成为旁观者；`Victory`/`Defeat` 后的再战准备阶段视同 `Preparing`，允许补位。
- **登录门禁与账号库（D10-01，2026-12-20 用户要求）**：默认（非 Shipping、未带 `-AshenNoLogin` 等测试旁路）连接进入后保持未入座旁观，不占席位、不计入 `Combatants`、不能准备/再战，HUD 显示登录面板（账号 3–20 位字母数字，密码 4–32 位）。服务端权威账号库 `Saved/AshenRelay/Accounts.json` 只保存随机盐与迭代 SHA1 哈希，不存明文；注册即登录，同账号已有活跃连接时拒绝第二个连接（`AlreadyLoggedIn`）。重连恢复席位按账号匹配，不再依赖网络层 UniqueNetId；无自动重连界面，需重新登录。
- **第三人及更多（Q1-C，可扩展）**：`MaxCombatants`（`EditDefaultsOnly`，默认 2）决定参战槽位上限；登录时参战席已满且非宽限重连 → 旁观者：`PlayerSlot=INDEX_NONE`、不生成战斗 Pawn、不可准备/再战/不参与统计、不出现在其他玩家的玩家面板，只读取复制的 `MatchId`/`Phase`/`PhaseEndTime`/`Result` 并以旁观 HUD/镜头观察。未来多人模式：提高 `MaxCombatants`、HUD 改为按参战槽位列表显示队友、Boss 破防阈值配置化（当前 2 人保持 2 名不同玩家）。

## 7. 个人统计（Q7-B 已确认）与再战清理（Q6-A）

- 统计按参战槽位由服务端累计并复制（建议 `AAshenRelayPlayerState` 或 `AAshenRelayGameState` 数组，D09-01/02 定接口）：
  - `DamageDealt`：对 Boss/敌人实际结算的伤害总量；
  - `BreakContributions`：在预警期间被计为破防贡献者的次数（按不同玩家去重后的有效贡献）；
  - `BreakTriggers`：由该玩家补足触发破防的次数；
  - `Deaths`：局内死亡次数。
  - 旁观者无统计；统计不参与规则；新局（`MatchId+1`）清零；结算/HUD 只读展示（D09-03）。
- 再战清理（双方确认后）：旧 Boss/敌人/在途伤害/预警实例/攻击窗口与所有相关计时器；`PendingRespawnTimers`；参战玩家 `PrepareForRespawn`（保留长期冷却剩余、清理死亡/控制/连段/临时增益、恢复生命体力）；`bReady`/再战确认与统计清零；`MatchId+1`、`Phase=Preparing`（或按实现回到准备流程）；HUD 不残留上一局提示；槽位与身份保留；正式流程 `InCombat` 重新生成唯一 Boss。

## 8. 接口归属（建议，D09-01/02/03 实现）

| 类 | 负责 | 不负责 |
| --- | --- | --- |
| `AAshenRelayGameMode`（仅服务端） | 准入/旁观/宽限与补位、状态机推进、`Countdown`、Boss 生成与清场、5 s 重生调度、帧尾裁定与特殊结局、统计累计、再战清理 | 客户端本地显示 |
| `AAshenRelayGameState`（复制） | `MatchId`、`Phase`、`PhaseEndTime`、`Result`、`bSpecialVictory` 等只读状态 | 规则判定/计时权威 |
| `AAshenRelayPlayerState`（复制） | 槽位、旁观身份、`bReady`/再战确认、个人统计；身份跨重生保留 | 客户端请求合法性判定之外的开战规则 |
| `AAshenRelayPlayerController` | 客户端发的准备/取消/再战/重连标识可靠 RPC；服务端校验身份/槽位/`MatchId`/阶段 | 本地裁定胜负/生成 Boss |
| `AAshenRelayHUD` | 读取已复制的阶段、倒计时、结果（含「余烬同归」标题）、准备/再战状态、统计并绘制；旁观提示 | 任何写入或计时权威 |

## 9. 验收矩阵（D09-01/02/03/04 使用）

| 场景 | 验证方式 | 预期 |
| --- | --- | --- |
| 正常双人整局 | 真实输入或等效正式流程（非调试生成/传送/补血）完成一局 | 等待 → 准备 → 倒计时 → 战斗 → 结算一致；三端 `MatchId`/阶段/结果一致 |
| 准备/取消/倒计时中断 | 轮流准备、取消；倒计时中取消或掉线 | 阶段/提示一致；未全员准备不进倒计时；无重复 Boss；超时/取消正确回退 |
| 第三人旁观（Q1-C） | 3 客户端 PIE（及后续 >2 配置回归） | 第 3 人无参战槽位/Pawn、不参与准备/统计/HUD 玩家面板，可读取阶段/结果；参战流程不被破坏 |
| 5 秒重生与团灭（Q2） | 单人死亡计时；双方同时死亡（含错开死亡） | 单人 5 s 后重生；全员同时死亡立即 `Defeat` 且取消待重生；三端一致 |
| 同帧结算与特殊胜利（Q3） | 同帧 Boss 死亡 + 全员死亡；普通胜利 | 同帧双死 → `Victory+LastEmber`（「余烬同归」）；普通胜利 `Standard`；只结算一次，锁存不改判 |
| 掉线宽限/重连（Q4-B） | 掉线后 15 s 内用同一账号重连；超时；对局外掉线；用模拟探针或独立 DS 进程断开 | 宽限内重连取回原槽位/PlayerState/ASC 继续；超时战斗判负/对局外释放槽位；三端阶段/结果一致 |
| 登录门禁与账号库（D10-01） | 默认未登录连接；注册/登录、错误密码、重名注册、同账号活跃重复登录；检查账号库文件 | 未登录只旁观不入座；注册登录后按空槽入座；账号库仅盐+哈希无明文；重复活跃登录被拒且不影响原会话 |
| 补位与槽位锁定（Q5-B） | 等待/准备阶段新登录补位；战斗中新登录 | 前者补最低空槽；后者成为旁观者；重连槽位正确 |
| 再战（Q6-A） | 双方确认再战；单方/重复/上一局请求 | 双方确认才开新局、`MatchId+1`、旧 Boss/计时器/临时状态/统计/HUD 清理；旧请求无效 |
| 统计（Q7-B） | 完成一局后三端读取统计并对照服务端累计 | 伤害/破防贡献与触发/死亡次数一致；旁观者无数据；新局清零 |
| 调试入口隔离（Q8-A） | 带 `-AshenBoss`/`-AshenEncounter`/`AshenBoss` 与正常流程 | 调试入口不推进正式局、不计统计；正式 `InCombat` 只生成一个 Boss |
| 回归 | 保留 D01–D08 的 `pie_test_*`、锁定测试与资产检查 | 既有行为不回退；`dirty_packages` 为空、地图恢复 |
| 弱网与独立 DS | 留待 D10 | 不在本阶段内 |

## 10. 实施拆分与当前状态

- **D09-00 已完成**（本页；用户 2026-12-20 确认 Q1–Q8 与 D02-01 策略）。
- **D02-01 已确认**：敌人优先、无敌人回退队友（实现与验证见 [STATUS.md](STATUS.md) 最新交接）。
- **D09-01** 由 GameMode 限制入场并推进对局，GameState 的 `FRelayLobbyState` 一并复制 `MatchId`、`Phase`、`PhaseEndTime`、`Result`、`bSpecialVictory`、人数、容量与每槽位的 `FRelaySeat`。初始局号 1。默认 2 席，3 秒倒计时，5 秒重生，15 秒重连宽限（D10-01 调整；原为 10 秒）。倒计时结束时，在 0 号角色前方 160 cm 生成本局 Boss。生成失败回退准备。默认登录门禁与账号库（D10-01）在入座前校验账号，未登录连接保持旁观。
- **D09-02** PlayerController 在 R、C、Y 输入后通过可靠 RPC 发送局号和操作，服务端由调用方 PlayerState 获取槽位。准备与再战分别使用 `bReady`、`bRematch`。统计和确认状态选择 GameState 的按槽位数组，避免掉线期间换控制器导致结算行消失。Boss 的实际扣血、去重贡献与触发由服务端记录。现有单 Boss 局无正式小怪，后续若增加小怪需接入同一统计入口。
- **D09-03** HUD 读取复制的阶段和服务器时间，显示等待、准备人数、倒计时、重连提示、胜负、每人统计、再战进度以及旁观状态。特殊胜利以紫色「余烬同归 / Last Ember」显示。详见[实测截图](Demo/07_last_ember.png)。
- **D09-04** 双客户端单进程 PIE 下使用 `pie_test_rounds` 验证连续三局。客户端通过与按键相同的请求路径和角色移动、普攻入口发送操作。第二局两人留在攻击范围内承受 Boss 伤害。正式三局没有调试生成、探针传送、注入伤害或测试补血。边界注入在单独的 `pie_test_round_edges` 会话执行。

## 11. 实现细节与复测边界

- 服务端通过 `OnWorldPostActorTick` 过滤当前 World 后统一裁定。胜利优先，结算锁存后取消待重生、销毁正式 Boss。全员确认再战时局号加一，替换参战 Pawn 并走原有 PrepareForRespawn，保留身份与剩余长期冷却，清空临时状态及统计。新局仍需主动准备。
- 正式战斗以当前 `RoundBoss` 身份限定统计。调试 Boss 只能在等待/准备阶段生成，存活的调试敌人会阻止准备。测试正式流程请使用干净地图。旁观者不能确认准备或再战，也不会自动补位。
- 宽限期在服务端保留原 PlayerState、ASC 和剩余重生时刻。登录时按账号（`AccountName`/`AccountId`）匹配取回原槽位，重新生成 Pawn，不保存原位置；不再使用 UE UniqueNetId 作为恢复凭据。断线导致准备取消，倒计时回退，人数不足显示等待。战斗中其他账号只能旁观，战斗外允许新账号补位并作废原保留。超时释放，战斗中超时判负。未登录连接不能入座或准备；同账号已有活跃连接时拒绝登录。账号库仅保存随机盐与迭代 SHA1 哈希。
- `pie_round_fixture` 仅在编辑器 PIE 服务端可用，模拟席位离开、返回、换人和同一帧致死。模拟共享正式准入与保留逻辑，保持原网络连接。真实断网、跨进程身份连续性、真人键鼠操作、非默认人数、多分辨率、弱网与独立 DS 尚待验证。当前无自动重连界面。
