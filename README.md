# AshenRelay（灰烬链接）

基于 Unreal Engine 5.8 的联机动作 RPG Demo，采用 UE Dedicated Server 架构。

协作入口：[开发规则](AGENTS.md) · [Demo 方向与验收](Docs/ROADMAP.md) · [当前进度与交接](Docs/STATUS.md)

## 当前入口

- 默认地图与编辑器启动地图：`/Game/AshenRelay/Maps/L_ProvingGround`（试炼场，用于持续测试后续玩法；地图 WorldSettings 已覆盖 GameMode）。
- GameMode：`/Game/AshenRelay/Blueprints/BP_AshenRelayGameMode`，C++ 父类 `AAshenRelayGameMode`；它组合了自有蓝图 `BP_AshenRelayCharacter`、`BP_AshenRelayPlayerController`、`BP_AshenRelayPlayerState`、`BP_AshenRelayGameState`。C++ 构造函数的原生类默认值保证没有内容资产也能运行。
- 类职责：GameMode 只在服务端裁决规则与流程；GameState 复制到客户端保存对局共享状态；PlayerState 保存跨重生保留的玩家身份（PlayerId、PlayerSlot）；Character/Pawn 是可重建的化身；PlayerController 负责本地输入与客户端→服务端请求。
- 能力系统（D01-02）：玩家的 `UAbilitySystemComponent` 与 `UAshenRelayAttributeSet` 挂在 `AAshenRelayPlayerState`，PlayerState 与玩家 Character 都实现 `IAbilitySystemInterface`（Character 转发到 PlayerState 的同一 ASC）；服务端在 `PossessedBy`、客户端在 `OnRep_PlayerState` 初始化 `AbilityActorInfo`，重生时 ASC 与长期技能保留、Avatar 切到新 Pawn。玩家 ASC 使用 Mixed 复制，属性各自 RepNotify。敌人/Boss 的 ASC 将由各自 Character 持有（随首个敌人落地）。
- 双人联调：编辑器 Play 模式设为 **Play As Client、2 个客户端**。PIE 客户端控制台输入 `AshenRespawn` 可让该玩家走一次服务端重生（保留 PlayerState，替换 Pawn）；正式死亡流程后续接入。
- 独立 Dedicated Server（D01-03）：本机 Launcher 安装版 UE 5.8 不能构建 `TargetType.Server`（`Source/AshenRelayServer.Target.cs` 已为源码版引擎/打包准备）；日常用 Epic 的未烘焙 DS 模式验证：先起 `UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=7777`，再起两个 `UnrealEditor.exe <project> 127.0.0.1:7777 -game -windowed` 客户端。加 `-AshenNetProbe` 可让本地客户端自动走一次 `AshenRespawn` 并输出 `[StateDump]` 验收日志（仅非 Shipping 开发用）。

## 本地测试

AshenMCP 通过 stdio 为代理提供编辑器命令（见 [Tools/AshenMCP](Tools/AshenMCP/ROADMAP.md)）。在编辑器打开且队列就绪时，`pie_test_pair` 验证双人三端身份/角色，`pie_test_respawn` 验证 client 与 server 两轮重生、ASC 归属/Avatar 重绑/统一接口/授予与委托不重复及属性复制。

独立 DS 的本地验收见 [STATUS.md](Docs/STATUS.md) 的 D01-03 交接：`Saved/AshenMCP/ds_probe.py`（本地辅助）启停三进程并解析 `Saved/Logs/DSProbe/` 日志，报告写到 `Saved/AshenMCP/Reports/d01-03-ds.json`。
