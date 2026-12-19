# AshenMCP 更新日志

按发布版本倒序记录。功能批次与版本号分别跟踪，见 [ROADMAP.md](ROADMAP.md)。早期条目依据项目会话记录回填，工具数只列有记录的版本。

## 2.0.0-beta.21 · 2026-12-19 · D08 演示采集与作品展示

- initialize / tools/list 实测 231 个工具。新增 `pie_screenshot`（可选 `slot`、`name`）、`pie_record`（`slot`、`name` 必填，可选 `interval` 0.05–5 秒默认 0.15、`frames` 1–600 默认 60）与 `pie_test_demo`（干净试炼场一次脚本化 Boss 战采集截图与帧序列）。`pie_screenshot` 对每个 PIE 客户端世界（或 `slot` 指定本地玩家所在客户端）读取客户端视口渲染目标（含 Canvas HUD，不含编辑器 UI），保存到 `Saved/Screenshots/WindowsEditor/`（按 `<name>_slot<N>.png` 或 `AshenRelay_<index>_slot<N>.png`）；`pie_record` 将固定间隔 PNG 序列保存到 `Saved/Screenshots/Sequence/<name>/<name>_%04d.png`；`pie_test_demo` 输出 `demo_*.png` 截图并录 `battle` 序列（工具会先删该目录下旧 `battle_*.png`），结束停 PIE 并核对地图恢复。需要重建 `AshenMCPBridge` 插件（新增编辑器开发接口 `UAshenBridgeLibrary::CaptureViewport` / `CaptureViewportSequence`，在 `UGameViewportClient::OnViewportRendered` 中按 `FViewport` 读取渲染目标，请求状态以 `TSharedPtr` 持有并在回调后通过 `FTSTicker` 延后一帧移除委托）并重启编辑器（`init_unreal.py` 的 PIE 放行名单已加入三者）。运行自动专项不要加 `-AshenBoss`/`-AshenEncounter`。
- 实际结果（双客户端单进程 PIE，`L_ProvingGround`）：`pie_test_demo` passed=true、0 issues，6 张截图与 76 帧序列（配置间隔 0.12 s，实测平均间隔约 0.129 s）；`pie_test_battle` 连跑两次 0 issues（avg 16.99/16.96 与 17.06/17.10 ms，P95 19.56/19.31 与 20.97/21.24 ms，慢帧 1/1）；`pie_test_break`、`pie_test_respawn`、`pie_test_pair`、`pie_test_actions`、`pie_test_combo`、`pie_test_enemy`、`pie_test_boss`、`test_dependencies` 7/7、`test_blueprints` 5/5 全部通过。演示截图与 GIF 见 `Docs/Demo/`，运行说明与技术复盘见 `Docs/DEMO.md`。后续同日补充：FFmpeg 9.1 可用后复跑 `pie_test_demo`（0 issues，6 张截图 + 75 帧序列，实测平均间隔约 0.128 s），由序列合成 `Docs/Demo/battle_demo.mp4`（libx264、640×482、60 fps CFR、9.38 s、无音轨）。
- 未覆盖：真实人工操作录像/音频（MP4 已由采集帧合成，仍为约 8 fps 源帧补帧、无音轨）、丢包、复杂地形、独立 DS 复跑、其他分辨率/DPI 与手感验收；GIF/MP4 中 HUD 帧耗时含采集开销，不作为性能数据。

## 2.0.0-beta.20 · 2026-12-19 · D07 客户端 HUD 与完整战斗性能验收

- initialize / tools/list 实测 228 个工具。新增 `pie_hud`（读取每个 PIE 世界最近的客户端 `AAshenRelayHUD` 快照：双方生命/体力/死亡、Boss 血条/阶段/动作/预警/破防进度与 Broken 倒计时、帧耗时、Ping）、`pie_frame_stats`（读取 `AAshenRelayGameState` 本地滚动窗口帧耗时，可选 `reset`）与 `pie_test_battle`（同一 PIE 局内连续两轮完整 Boss 战斗，校验两客户端 HUD 与三端复制状态、帧耗时、Ping 和位置同步差）。`pie_action` 玩家行增加 `max_hp`、`stamina`、`max_stamina`、`dead`，Boss 行增加 `max_hp`。需要新版项目模块并重启编辑器；运行自动专项时不要加 `-AshenBoss` 或 `-AshenEncounter`。
- 实测：常规 `pie_test_battle` 两轮均 0 issues（约 45 s），`-PktLag=60` 下通过（Ping 约 148–228 ms，帧耗时 avg 16.7 ms / FPS≈60 / 0 慢帧）。详见 Docs/STATUS.md 与 Saved/AshenMCP/Reports。

## 2.0.0-beta.19 · 2026-12-19 · D06 协同破防验收

- initialize / tools/list 实测 225 个工具。新增 pie_test_break；pie_action 的 Boss 行增加 break_progress、break_count、break_interrupted、broken、broken_seconds。需要新版项目模块并重启编辑器；运行自动专项时不要加 -AshenBoss 或 -AshenEncounter。
- pie_test_break 分三局在干净试炼场启动双人三端 PIE。成功局：两名不同玩家在 Quake 预警中各命中一次，进度 1→2、技能被打断且无伤害、Broken 3 秒窗口、窗口内普攻 20→30、恢复 Recover；失败局：单人命中后技能自然结算（两名玩家 84/84）且进度清零；中断局：贡献者阵亡后进度清零、中断计数 +1，技能在存活玩家身上正常结算（landed=1、存活玩家 84）。三局三端 0 issues。另以 -PktLag=60（客户端 ping 约 175–316 ms）复测三局通过。
- 未覆盖渲染画面/动作与命中帧对齐、复杂地形、丢包与独立 DS。

## 2.0.0-beta.18 · 2026-12-19 · Boss 三端验收

- initialize / tools/list 实测 224 个工具。新增 pie_test_boss，pie_action 增加 boss、boss_cover 和 retreat，快照记录范围、预警实例数与服务器校时后的剩余秒数。需要新版项目模块，运行自动专项时不要加 -AshenBoss 或 -AshenEncounter。
- 在干净试炼场先后开启两轮双人 PIE。第一轮把两玩家放在 Boss 两侧，检查多人震地、伤害转火、扇形方向、半血、第二阶段两招及死亡清场。第二轮生成临时 Visibility 遮挡并触发反向闪避，检查圈内遮挡者和圈外玩家均不扣血。两轮已通过。实例数不验证画面颜色和地形贴合，测试墙只用于服务器判定。

## 2.0.0-beta.17 · 2026-12-19 · 首个近战敌人

- initialize 与 tools/list 确认 223 个工具。pie_action 增加 enemy、defeat_player，后者只在 PIE 服务端对指定玩家调用已有伤害探针。快照增加敌方 ASC 归属、目标槽位、阶段、动作、命中数、动画启动计数及死亡标签。
- pie_test_enemy 在干净试炼场启动双客户端 PIE，自行生成敌人，使用玩家连段触发半血和死亡，验证自动解锁及尸体消失，再生成敌人并击倒原目标核对转火。三端通过。运行它时不要加 -AshenEncounter。动画启动计数无法验证最终混合效果。

## 2.0.0-beta.16 · 2026-12-19 · 连段与受击

- initialize / tools/list 确认 222 个工具。新增 pie_test_combo，扩展 pie_action 的 combo 和 cancel 操作。需要重编项目并重启编辑器。沿用三端 PIE，使用试炼场临时靶子，结束后恢复原地图。
- 实测三段后靶子 30 HP，下一次攻击缓存后闪避只出第一段，靶子剩 10 HP。受击阶段用 pie_asc_damage 验证两玩家均剩 95 HP，检查临时标签和客户端动态蒙太奇启动计数。计数不代表最终画面或手感。

## 2.0.0-beta.15 · 2026-12-19 · D02 和 D04 动作验收

- initialize 和 tools/list 实测 221 个工具。新增 pie_action（按 slot 调用 PIE 动作或读取镜头和靶子）与 pie_test_actions（干净试炼场启动双人 PIE，检查两人移动、闪避、镜头隔离和两次普攻，退出后核对地图）。需要新版项目模块并重启编辑器。PIE 中 status 返回 map=null，避免访问受限编辑器世界。
- 实测双客户端与服务器位移一致，切换锁定仅改变拥有者镜头，临时靶子生命三端 100→80→60。探针调用输入处理函数，不验证物理按键、动画或独立进程弱网。pie_test_respawn 的手动阶段需在隔离开发服务端启用 -AshenAllowManualRespawn。

## 2.0.0-beta.14 · 2026-12-18 · D03 GAS 战斗与重生验收扩展

新增 3 个工具，共 219 个，原生接口数不变。不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表并重启编辑器（`init_unreal.py` 的 PIE 放行名单有更新）。

- `pie_snapshot` 增加 D03 观测字段：`dead`（`IsDead`）、`dead_tag`（`State.Dead`）、`temp_tags`（Downed/Stunned/Combo 计数）、`cooldown_remaining`（`Cooldown.Strike` 剩余秒数）、`active_effects`（服务端活动 GE 数）；原有 ASC/属性/槽位/位置字段保留。`read_bool()` 兼容 Python 暴露的 `is_dead` 布尔属性。
- `pie_asc_activate` 改走正式技能：服务端对每个 PlayerState 调 `ActivateStrikeForTest(对方 Pawn)`（Strike 替换了已删除的 StarterAbility）；新增 `pie_asc_stamina`（参数 `stamina`，调 `SetStaminaForTest`）、`pie_asc_damage`（参数 `amount`，调 `ApplyDamageToSelfForTest`，经 GE 伤害管线）、`pie_asc_temp_state`（调 `ApplyTemporaryStateForTest`，应用 Downed/Stunned/Combo 与 60s MaxStamina +20）。`pie_asc_health` 保留。
- `pie_test_respawn` 扩展为 D01-01/D01-02/D03 综合验收：基线 → 体力 10 施放拒绝（Stamina 不变）→ 体力 25 施放成功（体力 5、目标 Health 60、服务端冷却约 5s、`active_effects=1`）→ 冷却中施放拒绝（体力 50 不变）→ 冷却到期（`active_effects=0`）→ 临时状态（`temp_tags=3`、MaxStamina 120、`active_effects=2`）→ 控制标签阻断施放 → 200 伤害击杀（Health 0、Dead/DeadTag、死亡后拒绝施放与伤害）→ 3s 自动重生（新 Pawn、资源回满、临时状态清空、`active_effects=0`）→ 第二次死亡与自动重生验证冷却剩余时间延续 → 重生后再次施放 → client/server 触发重生清理临时状态并保留冷却；每阶段检查服务端、owning client 与 simulated proxy 的复制字段。
- 实测（最新 DLL，`/Game/AshenRelay/Maps/L_ProvingGround`）：`pie_test_respawn` passed、`pie_test_pair` passed；`test_dependencies /Game/AshenRelay` 7/7、`test_blueprints /Game/AshenRelay/Blueprints` 5/5。报告：`Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`、`d01-02-pie_test_pair.json`、`d01-02-test_dependencies.json`、`d01-02-test_blueprints.json`（前缀沿用旧 `run_test.py`）。另以非 Shipping 的 `-AshenD03Probe` + 独立 `UnrealEditor.exe -server` 进程与两个 `-game -d3d11` 客户端完成 66/66 断言（`Saved/AshenMCP/Reports/d03-ds.json`）。`server.py` 中 `pie_test_respawn` 工具描述已同步为 D01-01/D01-02/D03 范围。

## 2.0.0-beta.13 · 2026-12-18 · D01-02 GAS 验收扩展

新增 2 个工具，共 216 个，原生接口数不变。不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表并重启编辑器（`init_unreal.py` 的 PIE 放行名单有更新）。

- `pie_snapshot` 增加 ASC 观测字段：`asc_pawn` / `asc_state`（分别通过实现 `IAbilitySystemInterface` 的 Pawn 与 PlayerState 取到的 ASC 对象路径）、`asc_owner`、`asc_avatar`、`ps_owner`、`has_connection`、`ability_count`、`startup_grant_count`、`callback_bind_count`、`activation_callback_count`、`health` / `max_health` / `stamina` / `max_stamina`、`player_state_path`、`pawn_path`。取 ASC 统一走 `unreal.AbilitySystemLibrary.get_ability_system_component`（内部即 `IAbilitySystemInterface`）。
- 新增 `pie_asc_activate`：在 PIE 服务端对每个 AshenRelay PlayerState 调一次 `ActivateStarterAbilityForTest`，返回激活结果与调用前后回调计数；用于验证“服务端授予一次、委托只绑定一次、每次激活恰好 +1”。新增 `pie_asc_health`（参数 `health`）：在服务端对每个 PlayerState 调 `SetHealthForTest`，用于验证 AttributeSet 的复制与 RepNotify。
- `pie_test_respawn` 扩展为 D01-01 + D01-02 验收：启动双人 PIE 后依次验证基线、Health 100→77 复制、starter 技能激活、client 触发重生、再次激活、server 触发重生、第三次激活；逐世界逐 PlayerId 检查 ASC 实例持久、Owner/Avatar 正确、两个接口指向同一实例、授予/委托不重复、健康值三端一致（重生后仍保持 77，D03 才定义恢复规则）。测试识别并记录了预期差异：ServerOnly 技能的 ability_count 在 owning client 为 1、在 simulated proxy 为 0；simulated proxy 的 PlayerState 没有 Owner 链/连接。
- 实测（`/Game/AshenRelay/Maps/L_ProvingGround`，Play As Client 2 客户端）：`pie_test_pair`、`pie_test_respawn` 均通过；`/Game/AshenRelay/Blueprints` 5 个蓝图编译与 `/Game/AshenRelay` 7 项依赖通过。报告：`Saved/AshenMCP/Reports/d01-02-pie_test_respawn.json`、`d01-02-pie_test_pair.json`。日志核对：服务端 `GrantStartupAbilities` 每玩家一次；三端 `BindAbilityCallbacks` 各一次；两次重生各触发一次 `PrepareForRespawn`；客户端 `OnRep_Health` 将 100 更新为 77。

## 2.0.0-beta.12 · 2026-12-18 · 工程搭建辅助（D01 角色初始化）

新增 7 个工具，共 214 个，原生接口数不变。用于把项目自有 Gameplay 类与试炼地图接入编辑器；不需要重新构建 AshenMCPBridge，但需重新加载编辑器/MCP 客户端工具列表。

- 世界与类默认值：`world_settings` 读取当前关卡的 GameMode 覆盖；`set_world_game_mode` 设置覆盖（另需 `level_save` 保存）。`bp_class_set` 设置蓝图类默认属性中的类引用（如 `default_pawn_class`、`player_state_class`），值可为 `/Game` 蓝图或 `/Script/Module.Class` 原生类，之后用 `bp_save` 编译保存。`bp_create` 的父类参数新增 `/Script/Module.Class`。
- 资产整理：`asset_move` 移动/重命名普通资产并修复引用（旧路径留重定向器）；`asset_delete` 删除重定向器或明确废弃的资产。World Partition 地图不使用 `asset_move`，仍走 WorldPartitionRenameDuplicateBuilder 命令。
- PIE 重生：`pie_respawn` 在 PIE 中触发 `AshenRespawn`（`source=client` 调 owning client 走 Server RPC，`source=server` 调服务端控制器）；`pie_test_respawn` 自动启停双人 PIE，依次验证 client 触发与 server 触发：Pawn 全部替换、PlayerId/PlayerSlot 不变、三端 authority/autonomous/simulated 与槽位一致、PlayerState 为 AshenRelay 类型。
- 观测与稳定性：`pie_snapshot` 增加 `player_slot`、`player_state`、`pawn_class`；`network_report` 增加三端槽位一致性检查与 State 类输出。`test_dependencies`（`asset_audit`）跳过 `/Game/__ExternalActors__/` 与 `/Game/__ExternalObjects__/` 包，不再把 World Partition 外部 Actor 误报为缺失项目依赖。`editor_call` 请求有效期由 6 s 提到 30 s、主机等待统一 45 s，修复首次 PIE 启动或退出卡住 tick 超过 6 s 时请求被丢弃并报 “Editor unavailable or busy” 的问题。
- 实测（`/Game/AshenRelay/Maps/L_ProvingGround`，Play As Client 2 客户端）：`pie_test_pair` 与 `pie_test_respawn` 均通过；`pie_respawn` 的 client 路径经 Server RPC 到达服务端（AshenRespawn NetMode=3 → ServerAshenRespawn NetMode=1）。`/Game/AshenRelay` 的 `test_dependencies` 7 项、目录内 5 个蓝图依赖与编译检查通过。样例：`Saved/AshenMCP/Reports/d01-01-pair.json`、`d01-01-respawn.json`。另用 `world_settings`、`set_world_game_mode`、`bp_class_set`、`asset_move`、`asset_delete` 完成了本任务的蓝图组装和地图整理。
- 注意：编辑器 Python 调用处在 `FEditorScriptExecutionGuard` 中，直接调用 Server RPC 会被当成本地调用；AshenRelay 的 `AshenRespawn` 已用下一帧定时器规避，`pie_respawn` 依赖这一点。后续工具若要直接从 Python 触发 RPC，需要同样的处理或改用非 RPC 入口。

## 2.0.0-beta.11 · 2026-12-18 · 第八、九、十批合并发布

从 beta.8 直接升级至 beta.11，新增 24 个工具，共 207 个。原生接口从 20 个增至 24 个。三批共用一次构建，beta.9 和 beta.10 没有单独发布。升级需启用 GameplayAbilities、重建 AshenMCPBridge 并重新加载编辑器和 MCP 客户端工具列表。

### 第八批 · GAS 与 GameplayTag（9 个）

- tag_register 写入 Config/DefaultGameplayTags.ini，tag_find 按层级查询。gas_create 创建 GA 或 GE 蓝图，gas_attributes 枚举原生属性集中的 FGameplayAttributeData，gas_component 查看本地 ASC 路径与复制开关。
- gas_cost 为即时效果配置单项消耗，gas_cooldown 设置限时效果和授予标签，gas_bind 绑定两份效果，gas_inspect 回读。用 bp_save 显式编译保存。
- 在 /Game/AshenMCP_Test 中验证 GA_RelayStrike、GE_RelayCost、GE_RelayCooldown 和 BP_RelayASC。引擎测试属性集 Mana 消耗 15，冷却 3 秒，标签 AshenRelay.MCPTest.Cooldown.Strike。验证范围为资产配置，角色授予技能和联网激活仍待接入。

### 第九批 · AI（11 个）

- eqs_grid 和 eqs_inspect 创建、检查 SimpleGrid 与可选距离测试。sense_sight、sense_hearing、sense_inspect 编辑本地 AIPerceptionComponent。用 bp_add_component 添加组件。
- state_copy 保留模板 Schema，state_inspect 返回状态 ID，state_child 新增子状态，state_transition 给无转移的状态添加完成跳转，state_compile 编译，ai_asset_save 保存 StateTree 或 EQS。
- 实测网格半径 700 cm、间距 150 cm，视觉半径 1500 cm、丢失半径 1800 cm、半角 75°，听觉 2000 cm。复制 ST_CombatEnemy 到 ST_RelayCombat，新增 RelayIdle → RelayAttack，编译并保存。运行时寻路、感知触发及任务执行待验证。

### 第十批 · 自动化与性能（4 个）

- test_dependencies 审查直接项目依赖，test_blueprints 编译目录内蓝图，单次目录最多 50 个资产。先 perf_start，等 perf_result.complete 为 true 后，用 perf_budget 检查 P95，或用 test_suite 传入 folder 和 budget_ms 汇总三项。报告写入 Saved/AshenMCP/Reports。沿用最近一次采样，比较前应重新采样。
- /Game/AshenMCP_Test 的 42 个资产依赖和 19 个蓝图编译通过。120 次编辑器 Slate 回调间隔 P95 为 125 ms，超过示例预算 33.33 ms，综合结果失败。此指标受后台节流影响，游戏帧耗时需独立测量。
- 另跑 pie_test_pair 和 pie_test_replication 均通过。BP_K2RelayProbe 的服务器、拥有者和观察者在 10 次扣减中从 100 一致降到 0，退出后恢复原地图。PIE 期间 status 跳过编辑器选择集访问。

## 2.0.0-beta.8 · 2026-12-18 · 补做第六批

新增 21 个工具，合计 183 个。原生桥接接口从 18 个增至 20 个。升级时需要重新构建并加载 AshenMCPBridge。

- 材质图读取和节点创建。使用 mat_graph 查看引脚、来源和输出，mat_expression 创建运算节点，mat_scalar_node、mat_vector_node 和 mat_sample 创建参数和纹理采样节点。
- 材质编辑。mat_link 和 mat_output 连接空闲输入，mat_layout 自动布局，mat_compile 请求编译，mat_status 检查当前平台的编译完成状态与错误。
- Niagara 系统。fx_create 复制项目模板，fx_inspect 返回发射器、内嵌渲染器、可写参数和脚本状态。fx_emitter 和 fx_renderer 控制启用状态。
- Niagara 参数。fx_set 编辑浮点和整数，fx_color 编辑线性颜色，fx_vector 编辑三维向量。参数 ID 以 fx_inspect 返回为准。生成速率、生命周期和速度可编辑范围取决于模板暴露的参数与快速迭代输入。
- 组件与预览。bp_add_component 支持 NiagaraComponent，fx_component 绑定系统，fx_preview 临时预览，fx_compile 请求编译，fx_save 保存就绪的系统。依赖查询沿用 asset_audit。
- 测试资产位于 /Game/AshenMCP_Test，包括 M_RelayRim、NS_RelayImpact、NS_RelayTrail 和 BP_RelayImpact。材质使用 Fresnel、Lerp、Add 和 Multiply 生成自发光。特效基于项目现有模板。
- UE 5.8 编辑器验证。重启后材质图保留 11 个节点，着色器编译完成且错误列表为空。已拦截环路与占用输入。特效测试覆盖发射器、Ribbon 渲染器开关，生命周期 0.45 秒、User.Color 和位置偏移 (0, 0, 8) 的写入读回，蓝图组件编译及临时预览。修复预览到期销毁组件缺少参数的问题。
- 范围限制。无状态发射器可用开关，内部脚本和渲染器编辑仅覆盖可访问的传统发射器。脚本状态按 UE 原值返回，Unknown 表示状态未知。当前验证为编辑器测试，未进行打包或联网战斗测试。

## 2.0.0-beta.7 · 2026-12-18 · 第七批数据配置

新增 12 个工具，合计 162 个。支持 DataTable 建表、空表 JSON 导入与逐行读取，PrimaryDataAsset 蓝图和标量配置，CurveTable 关键帧与插值求值。

## 2.0.0-beta.6 · 2026-12-18 · 第七批输入

新增 14 个工具，合计 150 个。支持 Enhanced Input 动作、上下文、键位映射、触发器、修饰器及配置检查。双客户端 PIE 验证轴转换和蓄力阈值。

## 2.0.0-beta.5 · 第五批

新增 15 个工具，合计 136 个。UMG 支持空白界面、布局样式、控件变量、委托事件、Getter 与诊断。补齐控件 GUID 注册和重复事件复用。

## 2.0.0-beta.4 · 第三、四批合并

新增 13 个动画工具和 6 个 AI 工具，合计 121 个。支持动画状态机、过渡、BlendSpace、Montage、行为树节点、黑板条件及自定义任务、装饰器和服务。未查到 beta.3 单独发布记录。

## 2.0.0-beta.2 · 第二批

高级蓝图图表编辑、函数调用、类型节点、RPC、变量复制与布局。原生桥接 6 个接口，合计 102 个工具。

## 2.0.0-beta.1 · 第一批

搭建 C++ 编辑器桥接插件，提供蓝图图表检查与原生能力探测。

## 1.x 历史版本

| 发布版本 | 主要变化 |
| --- | --- |
| 1.10.0 | 合并第六至八批。AI、行为树和黑板，网络同步、PIE 自动化，性能采样与资源检查。工具从 75 个增至 89 个 |
| 1.7 | 合并第四、五批。动画资源和基础 UMG |
| 1.5 | 合并第二、三批。蓝图组件和基础材质 |
| 1.3.1 | 编辑器脚本热重载 |
| 1.3 | 第一批蓝图节点与关卡操作 |
| 1.2 | 蓝图基础操作 |
| 1.1 | UE 编辑器控制 |
| 1.0 | 本地 MCP 服务与基础通信 |

1.4 和 1.6 随相邻批次合并发布。1.8、1.9 的功能合并记录在 1.10.0。
