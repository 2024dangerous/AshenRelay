# AshenRelay（灰烬链接）

**v0.1.0 · 双人联机战斗原型**

基于 Unreal Engine 5.8 的双人联机动作 RPG 战斗原型，采用 UE Dedicated Server 架构，核心战斗与网络同步由 C++/GAS 在服务端权威裁决。

协作入口：[开发规则](AGENTS.md) · [Demo 方向与验收](Docs/ROADMAP.md) · [当前进度与交接](Docs/STATUS.md) · [作品展示与技术复盘](Docs/DEMO.md)

## 当前入口

- 默认地图与编辑器启动地图：`/Game/AshenRelay/Maps/L_ProvingGround`（试炼场，用于持续测试后续玩法；地图 WorldSettings 已覆盖 GameMode）。
- GameMode：`/Game/AshenRelay/Blueprints/BP_AshenRelayGameMode`，C++ 父类 `AAshenRelayGameMode`；它组合了自有蓝图 `BP_AshenRelayCharacter`、`BP_AshenRelayPlayerController`、`BP_AshenRelayPlayerState`、`BP_AshenRelayGameState`。C++ 构造函数的原生类默认值保证没有内容资产也能运行。
- 类职责：GameMode 只在服务端裁决规则与流程；GameState 复制到客户端保存对局共享状态；PlayerState 保存跨重生保留的玩家身份（PlayerId、PlayerSlot）；Character/Pawn 是可重建的化身；PlayerController 负责本地输入与客户端→服务端请求。
- 能力系统（D01-02）：玩家的 `UAbilitySystemComponent` 与 `UAshenRelayAttributeSet` 挂在 `AAshenRelayPlayerState`，PlayerState 与玩家 Character 都实现 `IAbilitySystemInterface`（Character 转发到 PlayerState 的同一 ASC）；服务端在 `PossessedBy`、客户端在 `OnRep_PlayerState` 初始化 `AbilityActorInfo`，重生时 ASC 与长期技能保留、Avatar 切到新 Pawn。玩家 ASC 使用 Mixed 复制，属性各自 RepNotify。近战敌人 AAshenRelayEnemy 自持 ASC 和属性集，使用 Minimal 复制。
- 双人联调：编辑器 Play 模式设为 **Play As Client、2 个客户端**。死亡后服务端默认等待 3 秒自动重生。手动命令 `AshenRespawn` 默认关闭，仅在隔离的非 Shipping 测试服务端显式带 `-AshenAllowManualRespawn` 时允许存活玩家使用。此开关允许所有连接玩家主动回满资源，仅供开发探针使用。单进程 PIE 由编辑器进程提供该参数，独立 DS 由服务端提供。下面的客户端探针和 `pie_test_respawn` 手动阶段也需要该开关。
- 独立 Dedicated Server（D01-03）：本机 Launcher 安装版 UE 5.8 不能构建 `TargetType.Server`（`Source/AshenRelayServer.Target.cs` 已为源码版引擎/打包准备）；日常用 Epic 的未烘焙 DS 模式验证：先起 `UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=7777`，再起两个 `UnrealEditor.exe <project> 127.0.0.1:7777 -game -windowed` 客户端。加 `-AshenNetProbe` 可让本地客户端自动走一次 `AshenRespawn` 并输出 `[StateDump]` 验收日志（仅非 Shipping 开发用）。

## D05 双人试炼

启动编辑器（单进程 PIE）或独立服务器时加 `-AshenEncounter`。第一个玩家生成后，服务端在其前方约 5.1 米生成一个近战敌人。遭遇每局只生成一次，重新开始 PIE 可重置。左键连击，中键锁定，Tab 切换，左 Shift 闪避。锁定只控制镜头，近战检测使用角色朝向。敌人半血后从轻击切换到重击。

Boss 战使用 `-AshenBoss`，与普通遭遇开关同时指定时优先生成 Boss；手动 PIE 验证也可不带启动参数，点 Play 后在客户端控制台按 `~` 输入 `AshenBoss` 直接生成 Boss（仅编辑器 PIE，已有存活敌人时拒绝，打包版本不生效）。震地看地面圆环，向圈外闪避；扇形斩可绕到背后。预警期间伤害不会改变本次出招方向，近期伤害较高的玩家更容易成为下次攻击目标。240 点生命降至一半时进入第二阶段，预警从 1.9 秒缩短至 1.35 秒，攻击范围增大。以上数值为试调值。

常规 MCP 验收请省略两个遭遇开关。在干净的试炼场调用 `pie_test_enemy` 验证普通敌人，或调用 `pie_test_boss` 分两局验证双人战斗与闪避遮挡。两项均会自行生成敌人，测试结束后恢复地图。

## D06 协同破防

Boss 进入攻击预警（震地或扇形斩）时，两名不同玩家在同一预警内各以普通攻击命中 Boss 一次（按攻击者去重，单个玩家重复命中不计数），服务端即判定协同破防成功：当前技能被打断且不结算伤害，Boss 进入 Broken 状态 3 秒，期间停止移动与出招，受到的普通攻击伤害变为 1.5 倍（轻击 20→30、第三段 30→45）；窗口结束进入 Recover 后恢复行动。Broken 结束后的 4 秒内不再累计破防进度。

失败与中断：仅一名玩家命中或预警自然到期时，技能照常结算并清空进度（失败）；已有进度的预警若因 Boss 半血 `Shift` 阶段切换，或已贡献的玩家在预警结束前死亡/失去 Pawn，进度被清空并计为一次中断，不触发 Broken。以上为试调数值，全部由服务端裁决；`BreakProgress`、`BreakCount`、`BreakInterruptedCount`、`BrokenUntil` 与 `Action=Broken` 复制到客户端，客户端据此清除预警网格并播放受击动画。

使用 `-AshenBoss` 或 `pie_test_break`（自行按局生成 Boss，只需干净试炼场，不要同时开启自动遭遇开关）体验/验收。`pie_test_break` 分成功、失败、中断三局在三端核对上述状态和 `Broken` 窗口内伤害。

## D07 客户端 HUD 与性能观测

本地网络客户端会自动创建 `AAshenRelayHUD`（`AHUD` Canvas 绘制，服务端世界不创建），只读取已复制数据：左列本地/队友生命与体力条（死亡标记）；宽视口（宽度 ≥ 840）时右列顶部为 Boss 血条/阶段/当前动作/预警剩余秒数/协同破防进度（`Break n/2`）/破防次数与中断次数/`Broken` 倒计时，下方为性能面板（FPS、平均/P95/最大毫秒、Samples、Ping），窄视口（如浮动 PIE 窗口）依次堆叠在玩家面板下方。`AAshenRelayGameState` 同时维护本地 4096 帧滚动窗口的帧间隔采样（不复制），每 600 帧输出一条 `[PIE Net][AAshenRelayGameState][FrameStats]` 日志。

使用 `pie_hud` 读取每个 PIE 世界最近一帧的 HUD 快照，使用 `pie_frame_stats` 读取或重置（`reset=true`）各世界帧耗时。`pie_test_battle` 在干净试炼场同一 PIE 局内连续两轮完整 Boss 战斗（含阶段切换、协同破防与最终击杀），逐阶段核对两客户端 HUD 与三端复制状态，记录 Ping、帧耗时与跨端位置差，结束后恢复原地图。数值均为试调值。

## D08 作品展示

可复现运行说明、实际采集的演示截图/动图与按阶段对应的技术复盘见 [Docs/DEMO.md](Docs/DEMO.md)，媒体位于 `Docs/Demo/`（6 张客户端视口截图 + 76 帧 `battle_demo.gif` + 由 75 帧复跑序列合成的 H.264 无声 `battle_demo.mp4`，覆盖开局 HUD、Boss 震地预警、协同破防、半血 Shift 与击杀）。

在双人 PIE 中加入 `pie_screenshot`（单张，可选 `slot`/`name`）或 `pie_record`（固定长度 PNG 序列，`slot`/`name` 必填，可选 `interval`/`frames`），`pie_test_demo` 会一次跑完脚本化 Boss 战斗并自动采集截图与序列；三者直接读取 PIE 客户端视口的渲染目标（含 Canvas HUD，不含编辑器 UI），输出在 `Saved/Screenshots/WindowsEditor/` 与 `Saved/Screenshots/Sequence/<name>/`，需要编辑器开发插件 `AshenMCPBridge`（`CaptureViewport`/`CaptureViewportSequence`）。GIF（Pillow）与 MP4（FFmpeg，libx264、60 fps 补帧、无音轨）合成步骤见 [Docs/DEMO.md](Docs/DEMO.md)。演示采集中的帧耗时数字包含回读/编码开销，性能结论仍取 `pie_test_battle`。

## 本地测试

AshenMCP 通过 stdio 为代理提供编辑器命令（见 [Tools/AshenMCP](Tools/AshenMCP/ROADMAP.md)）。在编辑器打开且队列就绪时，`pie_test_pair` 验证双人三端身份/角色，`pie_test_respawn` 验证 client 与 server 两轮重生、ASC 归属/Avatar 重绑/统一接口/授予与委托不重复及属性复制，`pie_test_break` 验证 D06 协同破防的成功、失败、中断与 `Broken` 窗口，`pie_test_battle` 验证 D07 同局两轮完整 Boss 战斗、客户端 HUD 快照、帧耗时与弱网同步记录，`pie_test_demo` 采集 D08 演示截图与帧序列。

独立 DS 的本地验收见 [STATUS.md](Docs/STATUS.md) 的 D01-03 交接：`Saved/AshenMCP/ds_probe.py`（本地辅助）启停三进程并解析 `Saved/Logs/DSProbe/` 日志，报告写到 `Saved/AshenMCP/Reports/d01-03-ds.json`。
