# AshenMCP 2.0 十批计划

按 2026 年 12 月 17 日的功能批次跟踪。版本号记录发布顺序，批次按功能验收。发布历史见 [CHANGELOG.md](CHANGELOG.md)。

每次发布前核对上一版、当前批次和待办，调用 initialize 与 tools/list 核验版本及工具数。把已验证功能、限制与测试资源追加到更新日志，同步修改对应批次。合并或提前交付时保留原批次编号。

| 批次 | 内容 | 状态 |
| --- | --- | --- |
| 1 | C++ 原生桥接 | 已交付 |
| 2 | 高级蓝图编辑 | 已交付 |
| 3 | 行为树与黑板 | 已交付 |
| 4 | 动画蓝图 | 已交付 |
| 5 | UMG 高级编辑和事件绑定 | 已交付 |
| 6 | 高级材质与 Niagara 特效 | beta.8 补做，范围见更新日志 |
| 7 | Enhanced Input、DataTable 建表与空表导入、DataAsset 标量配置、CurveTable 关键帧与求值 | 已分两次交付（beta.6、beta.7） |
| 8 | GAS 与 GameplayTag | beta.11 合并交付，已验证技能、消耗、冷却和标签配置 |
| 9 | EQS、AI 感知、StateTree | beta.11 合并交付，已验证网格查询配置、视听感知与状态转移 |
| 10 | 自动化测试与性能分析 | beta.11 已验证批检、报告和 PIE 回归，示例性能预算超标 |

## 遗漏与验收记录

- 2026-12-20 beta.26（D09-01 至 04，不占十批编号）。新增 pie_round、pie_round_fixture、pie_test_rounds 和 pie_test_round_edges，扩展 pie_lobby、pie_action，合计 238 个工具。正式三局与边界注入分开执行。跨进程断线、真实平台身份和弱网留待独立 DS 验证。见 [CHANGELOG.md](CHANGELOG.md)。

- 2026-12-20 beta.25（D09-01a，不占十批编号）。新增只读 `pie_lobby`，共 234 个工具。通过 GameState 和 PlayerState 核对没有战斗 Pawn 的旁观者，按玩家 ID 对齐各端。重生检查适配 5 秒延迟。待接入准备请求、倒计时、重连和结算后扩充场景，详见 [CHANGELOG.md](CHANGELOG.md)。

- 第六批支持材质表达式、纹理采样、参数、数学运算、Fresnel、自发光、连线、布局和编译检查。Niagara 以项目模板为起点，支持发射器和内嵌渲染器开关、参数、组件、预览与编译。空白系统搭建、模块栈增删和无状态发射器内部编辑留待扩展。
- 12 月 16 日初版单列了运行时调试和工程化通用化。调整版未单列，保留为待核对事项。已有 PIE 快照、复制测试与热重载能力。
- 第七批的测试资源位于 /Game/AshenMCP_Test。DT_RelayTags 用于检验行数据，标签注册属于第八批。各类数据资源修改后用 data_save 单独保存。
- 2026-12-18 beta.12 工程搭建辅助（D01-01，不占十批编号）：新增 world_settings、set_world_game_mode、bp_class_set、asset_move、asset_delete、pie_respawn、pie_test_respawn，共 214 个工具；bp_create 支持 /Script/Module.Class 原生父类；editor_call 请求有效期由 6 s 提到 30 s、等待统一 45 s。已用这些命令完成试炼地图重命名、HLOD 层迁移、自有蓝图组装与地图 GameMode 覆盖，并在 L_ProvingGround 上通过 pie_test_pair 与 pie_test_respawn。详见 [CHANGELOG.md](CHANGELOG.md)。
- 2026-12-18 beta.13 GAS 验收扩展（D01-02，不占十批编号）：新增 pie_asc_activate、pie_asc_health，共 216 个工具；pie_snapshot 增加 ASC 归属/Avatar/能力/委托/属性字段；pie_test_respawn 扩展为 D01-01+D01-02 验收（client/server 重生、ASC 持久、接口一致、授予/委托不重复、属性复制与 RepNotify）。实测通过，详见 [CHANGELOG.md](CHANGELOG.md) 与 Docs/STATUS.md。
- 2026-12-18 beta.14 D03 战斗与重生验收扩展（不占十批编号）：新增 pie_asc_stamina、pie_asc_damage、pie_asc_temp_state，共 219 个工具；pie_snapshot 增加 dead/dead_tag/temp_tags/cooldown_remaining/active_effects；pie_asc_activate 改走正式 Strike 技能；pie_test_respawn 扩展为 D01-01+D01-02+D03 验收（体力消耗与拒绝、冷却与到期、伤害/死亡/自动重生、临时状态与控制阻断、跨重生冷却延续与清理）。双人 PIE 与独立未烘焙 DS（`-AshenD03Probe`，66 项断言）均通过，详见 [CHANGELOG.md](CHANGELOG.md) 与 Docs/STATUS.md。
- 2026-12-19 beta.15（不占十批编号）新增 pie_action 和 pie_test_actions，合计 221 个工具。双人 PIE 验证 D02 位移及锁定镜头、D04 临时靶子连续两窗扣血。物理输入、动画与独立进程弱网尚未覆盖。
- 2026-12-19 beta.16（不占十批编号）新增 pie_test_combo，共 222 个工具。pie_action 扩展连段和取消，采集服务器段数、客户端攻击与受击动画启动和靶子反馈。双人 PIE 已复测，物理输入和渲染帧仍需另验。
- 2026-12-19 beta.17（不占十批编号）共 223 工具。新增 pie_test_enemy，扩展 pie_action 的敌人生成、快照和指定玩家击倒。试炼场三端复测轻重击、受击、半血、死亡与转火。未覆盖绕障、丢包或 Boss 战。
- 2026-12-19 beta.18（不占十批编号）新增 pie_test_boss，合计 224 工具。pie_action 支持双人站位、临时遮挡和后撤。两局三端检查预警、仇恨、招式、阶段、死亡与闪避遮挡，未验证渲染效果和复杂地形。
- 2026-12-19 beta.19（不占十批编号）新增 pie_test_break，合计 225 工具。pie_action 的 Boss 快照增加破防进度、成功/中断次数、Broken 状态与剩余秒数。三局三端验证协同破防成功、失败、中断、伤害窗口与恢复，常规与 -PktLag=60 均通过；渲染效果和独立 DS 未覆盖。
- 2026-12-19 beta.20（不占十批编号）新增 pie_hud、pie_frame_stats、pie_test_battle，合计 228 工具。pie_hud 读取客户端 AAshenRelayHUD 最近渲染快照（玩家/队友生命体力、Boss 血条与预警/破防、帧耗时、Ping）；pie_frame_stats 读取或重置各世界 GameState 帧耗时窗口；pie_test_battle 在同一 PIE 局内连续两轮完整 Boss 战斗并逐阶段核对 HUD 与三端复制状态，记录 Ping、帧耗时与位置同步差。常规与 -PktLag=60 均通过；独立 DS、丢包与渲染像素未覆盖。
- 2026-12-19 beta.21（不占十批编号）新增 pie_screenshot、pie_record、pie_test_demo，合计 231 工具。pie_screenshot/pie_record 在 PIE 目标客户端视口的 OnViewportRendered 回调中读取渲染目标保存 PNG（含 Canvas HUD、不含编辑器 UI），输出到 Saved/Screenshots/WindowsEditor 与 Saved/Screenshots/Sequence/<name>/；pie_test_demo 在干净试炼场一次脚本化 Boss 战内采集截图与 76 帧序列，不改变游戏规则。需重建 AshenMCPBridge（新增 CaptureViewport/CaptureViewportSequence）并重启编辑器。最终构建实测 pie_test_demo 0 issues，pie_test_battle 连跑两次与既有专项/资产检查全部通过；素材与说明见 Docs/DEMO.md 与 Docs/Demo/。丢包、复杂地形、独立 DS、人工实机录像与多分辨率 HUD 未覆盖。后续同日补充：FFmpeg 9.1 可用后复跑 pie_test_demo（0 issues，6 张截图 + 75 帧），合成 `Docs/Demo/battle_demo.mp4`（libx264、640×482、60 fps CFR、9.38 s、无音轨），测试工具与规则不变。
- 2026-12-20 beta.24（不占十批编号，D02-01）敌人优先锁定与 `pie_test_lock`，共 233 个工具。`AAshenRelayCharacter::CycleLock` 优先在 `Lockable` 非玩家候选（敌人/探针靶）中按距离循环，无此类候选时回退存活队友；`pie_action` 新增 `target_side` 探针动作（`target` 已存在时加一个横向第二靶）与玩家行 `pawn` 字段；`pie_test_lock` 验证无敌人锁队友、双靶跳过更近队友循环、镜头仅本地变化与回绕/解锁。需重建 `AshenRelay` 游戏模块（桥接插件不变）。实测 `pie_test_lock` 7.5 s 通过，回归 `pie_test_actions`、`pie_test_enemy` 通过（本地报告 `d02-01-*.json`）。未覆盖真实敌人与更近队友的专项（由双靶距离证明）、目标离场、弱网/独立 DS。
- 2026-12-20 beta.23（不占十批编号，D08-02）重建采集回调生命周期并新增 `pie_test_capture`，共 232 个工具（`pie_action` 槽位 schema 扩到 0–2 供三客户端观察，不改玩法）。`AshenMCPBridge` 采集请求改为活动/待解绑两份显式队列，模块启动绑定 `FWorldDelegates::OnWorldCleanup`，世界清理时同步释放活动采集并取消待解绑 ticker，模块关闭时取消并解绑；每次 register/release/unbind 输出 `[AshenCapture]` 计数日志。`pie_test_capture` 在运行中的 PIE 注册截图或 240 帧序列后立即请求结束 PIE，写入 `Saved/AshenMCP/CaptureLifecycle/`。需重建桥接插件并重启编辑器。实测 `d08-02-lifecycle.json` 77 项通过、`pie_test_demo` 回归 0 issues（本地报告不入库）；模块卸载未在真实编辑器触发；本机 UBT 构建仍遇 UBA `cl/link.exe` 退出码 5，按 `.rsp` 手动编译/链接成功。
- 2026-12-20 beta.22（不占十批编号，D08-01）修复采集误删旧素材，工具仍为 231 个。pie_screenshot/pie_record 先校验目标 PIE 本地客户端，再写入独立 run 目录：`WindowsEditor/<run>/`（`run` 可选，未指定时每次分配唯一目录）、`Sequence/<name>/<run>/`（未指定 `run` 自动分配唯一目录，显式 `run` 已存在或同名截图已存在时报错），不再 unlink/覆盖旧文件；pie_test_demo 先校验环境，再为本次分配唯一 run 并让截图与序列共用，报告路径与帧数按本次实际落盘引用，事件与报告新增 run 等字段。只有 Python 工具改动，无需重建桥接 DLL。验证：隔离目录单测 23 项（`d08-01-isolated.json`）；真实编辑器 PIE 未运行目标缺失、PIE 运行中 run 冲突与前置拒绝、未指定 run 的自动采集、连续两次 pie_test_demo（各 6 张 + 76 帧、0 issues、旧文件哈希不变）通过，报告 `Saved/AshenMCP/Reports/d08-01-real-*.json`（本地不入库）。真实环境中的错误地图/脏资源仅隔离单测覆盖；D08-02 回调清理未改。
