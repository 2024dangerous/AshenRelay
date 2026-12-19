# AshenRelay（灰烬链接）作品展示与技术复盘

> 版本：v0.1.0 · 双人联机战斗原型（UE 5.8 / C++ / GAS / Dedicated Server 架构）。
> 本文件对应 D08「作品展示」：可复现的运行说明、实际采集的演示画面，以及与实现和测试数据一一对应的技术复盘。
> 素材均来自本机双客户端单进程 PIE（`/Game/AshenRelay/Maps/L_ProvingGround`，Play As Client × 2，`RunUnderOneProcess=True`，`t.MaxFPS 60`）的真实渲染结果，未使用合成或手工绘制画面。

## 1. 演示素材

![双人 Boss 战斗演示动图](Demo/battle_demo.gif)

*`Demo/battle_demo.gif`：客户端 1 视口序列，76 帧 / 640×482 / 实测平均间隔约 0.129 s（约 7.8 fps，总长约 9.8 s）。GIF 帧延迟约 0.12–0.13 s。画面内全部文字与数值来自实际游戏 HUD 与真实战斗状态。*

[Demo/battle_demo.mp4](Demo/battle_demo.mp4)（2026-12-19 复跑 `pie_test_demo` 后由 FFmpeg 9.1 合成）：H.264 / yuv420p、640×482、60 fps 恒定帧率（源帧按 8 fps 解释并重复补帧）、约 9.38 s、无音轨。源序列为同一次复跑采集的 75 帧 PNG（实测平均间隔约 0.128 s），运动流畅度仍受源帧率限制。

| 素材 | 尺寸 | 内容 |
| --- | --- | --- |
| [Demo/01_baseline_client0.png](Demo/01_baseline_client0.png) | 918×280 | 客户端 0（编辑器内嵌宽视口）开局：左上本地/队友 HP/ST 面板，右侧性能面板（FPS、Frame、P95、Max、Samples、Ping），无编辑器外壳 |
| [Demo/02_baseline_client1.png](Demo/02_baseline_client1.png) | 640×482 | 客户端 1（浮动 PIE 窗口）开局：窄视口自适应布局，Boss/性能面板在玩家面板下方依次排列 |
| [Demo/03_boss_warning.png](Demo/03_boss_warning.png) | 640×482 | Boss 震地预警：`Boss HP 240/240 Phase 1 Quake`、血条、预警剩余秒数、`Break 0/2`、空中/地面预警圈与倒计时 |
| [Demo/04_coop_break.png](Demo/04_coop_break.png) | 640×482 | 协同破防成功：两名玩家各命中一次，Boss 进入 `Broken`，血条转为紫色，`BROKEN 2.6s  Break x1  Interrupted 0`；预警已打断且 `landed 0` |
| [Demo/05_phase2_shift.png](Demo/05_phase2_shift.png) | 640×482 | Boss 半血进入第二阶段：`HP 90/240 Phase 2 Shift`，预警时长与范围进入二阶段配置 |
| [Demo/06_victory.png](Demo/06_victory.png) | 640×482 | Boss 击杀后：Boss 面板消失，双方存活，HUD 继续显示帧耗时与 Ping |
| [Demo/battle_demo.mp4](Demo/battle_demo.mp4) | 640×482 · 9.38 s | 2026-12-19 复跑 `pie_test_demo`（75 帧序列）合成的 H.264 MP4：60 fps CFR、yuv420p、无音轨，源帧约 8 fps 重复补帧 |

素材采集命令（MCP 工具 `pie_test_demo`，见第 2 节）一次完成：开局截图 → 生成本局 Boss → 抓震地预警 → 双人各普攻一次触发协同破防并截图 → 抓半血 Shift → 双方连段击杀 Boss 并截图；同时后台在客户端 1 抓取 PNG 序列。最终报告（本机 `Saved/AshenMCP/Reports/d08-pie_test_demo.json`，本地文件不入库）：passed=true、0 issues，序列 76 帧，关键采样 opening/broken/recovered/victory 均在三端世界取到：
- `opening`：Boss HP 240/240、Phase 1、Quake、landed 0；
- `broken`：Boss HP 200/240、Phase 1、Broken、landed 0、break_progress 0、break_count 1、broken_seconds≈2.97；
- `victory`：Boss HP 0、Dead、landed 0、break_count 1。

> 注意：录屏序列每隔约 0.12 s 在游戏线程做一次 GPU 回读与 PNG 编码，GIF 中 HUD 显示的 FPS（约 34–40）与 Max 帧时间（约 400 ms）包含采集开销，**不能作为性能数据**；性能结论以下文 `pie_test_battle` 的帧统计为准。

## 2. 可复现运行说明

### 2.1 在编辑器中手动运行（日常入口）

1. UE 5.8 打开 `AshenRelay.uproject`，打开 `/Game/AshenRelay/Maps/L_ProvingGround`（试炼场，WorldSettings 已覆盖 GameMode）。
2. 编辑器 Play 设置选择 **Play As Client**、**Number of Clients = 2**、勾选 **Run Under One Process**；点击 Play。
3. 操作：左键普攻（三段连段，0.16 s 内可缓存下一段）、中键锁定、Tab 切换锁定目标、左 Shift 闪避。锁定只影响本地镜头，近战判定使用角色朝向。
4. Boss 战（两种方式任选）：
   - **PIE 控制台（最快，推荐手动测试）**：点 Play 后，在客户端窗口按 `~` 打开控制台，输入 `AshenBoss` 回车。服务端会在该玩家前方生成 Boss；已有存活敌人时会拒绝并提示，击杀后或重新开始 PIE 可再次生成。该命令仅编辑器 PIE 有效，打包版本不生效。
   - **启动参数**：编辑器启动参数加 `-AshenBoss`（进入对局首个玩家生成时自动生成一次；普通遭遇为 `-AshenEncounter`，两者同时指定时优先生成 Boss；自动专项测试时不要加这两个开关，测试会自行生成）。
5. 死亡后默认 3 秒自动重生。手动重生探针 `AshenRespawn` 默认关闭，仅在隔离的开发服务端/编辑器启动参数显式带 `-AshenAllowManualRespawn` 时可用。

### 2.2 命令行启动编辑器（本轮验证所用）

在 PowerShell 或 Git Bash 中运行（路径按本机 UE 5.8 安装位置调整）：

```bash
UnrealEditor.exe "F:/Unreal Project/AshenRelay/AshenRelay.uproject" \
  /Game/AshenRelay/Maps/L_ProvingGround \
  -unattended -nosplash -nosound -d3d11 -RenderOffscreen -NoLiveCoding -AshenAllowManualRespawn \
  "-ini:EditorPerProjectUserSettings:[/Script/UnrealEd.LevelEditorPlaySettings]:PlayNetMode=PIE_Client,[/Script/UnrealEd.LevelEditorPlaySettings]:PlayNumberOfClients=2,[/Script/UnrealEd.LevelEditorPlaySettings]:RunUnderOneProcess=True" \
  "-ExecCmds=t.MaxFPS 60"
```

- 弱网复测在参数中追加 `-PktLag=60`（D07 已用此参数完成 `pie_test_battle` 与 `pie_test_break` 等弱网验收；本轮 D08 未重跑弱网）。
- 启动后需等待编辑器与 `[AshenMCP] Editor queue ready` 就绪；`Saved/AshenMCP/mcp_call.py` 是本机历史辅助脚本（本地文件，不入库），文中的 MCP 工具名均指 `Tools/AshenMCP/server.py` 通过 stdio JSON-RPC 暴露的工具。

### 2.3 自动化验收与演示采集（AshenMCP）

MCP 队列就绪后（编辑器打开、非 PIE 状态、当前地图为干净 `L_ProvingGround`、`dirty_packages` 为空），可直接调用：

| 工具 | 作用 |
| --- | --- |
| `pie_test_pair` | 双人三端身份、角色与位置一致性 |
| `pie_test_actions` | 移动、闪避、锁定镜头隔离与普攻基础检查 |
| `pie_test_combo` | 三段连段、缓存、闪避取消与受击表现计数 |
| `pie_test_enemy` | 普通近战敌人追击、半血重击、死亡与转火 |
| `pie_test_boss` | Boss 两局：仇恨/转火、半血阶段、死亡与遮挡 |
| `pie_test_break` | 协同破防成功/失败/中断三局与 Broken 伤害窗口 |
| `pie_test_respawn` | GAS 属性/技能消耗冷却/死亡/重生清理与 ASC 重绑 |
| `pie_test_battle` | 同一 PIE 局连续两轮完整 Boss 战斗，逐阶段核对两客户端 HUD 与三端同步（D07 主验收） |
| `pie_test_demo` | D08：一次脚本化 Boss 战斗内采集 `demo_*.png` 截图与 `Saved/Screenshots/Sequence/battle/battle_XXXX.png` 帧序列（本文件素材来源） |
| `pie_hud` / `pie_frame_stats` / `pie_snapshot` / `pie_action` | 读取 HUD 快照、帧耗时窗口、三端状态与驱动指定客户端动作 |
| `pie_screenshot` / `pie_record` | 采集单张/固定长度 PNG 序列：直接读取 PIE 本地客户端视口的渲染目标（含 Canvas HUD，不含编辑器 UI）；`pie_screenshot` 可选 `slot`、`name`，`pie_record` 需 `slot`、`name`，可选 `interval`、`frames` |

各测试工具会自动 `play`，结束后 `stop` 并等待地图恢复为 `L_ProvingGround`；测试运行期间不要并行操作同一编辑器/PIE。`pie_test_battle`、`pie_test_break`、`pie_test_demo` 等会自行生成 Boss，不要带 `-AshenBoss`/`-AshenEncounter`。

### 2.4 独立 Dedicated Server（历史验收方式与当前限制）

- 本机为 Launcher 安装版 UE 5.8（`InstalledBuild.txt`），UBT 不支持构建 `TargetType.Server` 且缺失 `UnrealServer` 库；`Source/AshenRelayServer.Target.cs` 已准备好，但独立 `AshenRelayServer.exe` 与 `BuildCookRun` 打包需源码版引擎/打包环境。
- 历史 D01-03/D03 验收采用未烘焙 DS：一个 `UnrealEditor.exe <project> /Game/AshenRelay/Maps/L_ProvingGround -server -port=7777` 进程 + 两个 `UnrealEditor.exe <project> 127.0.0.1:7777 -game -windowed -d3d11` 客户端，属真实跨进程网络（DS NetMode=1，客户端 NetMode=3），D03 走 `-AshenD03Probe` 完成 66 项断言。**本轮 D08 仅在单进程双客户端 PIE 中做了实测，未重新运行独立 DS**；历史上为本地辅助脚本的 `Saved/AshenMCP/ds_probe.py`/`ds_probe_d03.py` 当前不在工作区 Saved 中，需按 `Docs/STATUS.md` 的 D01-03/D03 记录重新搭建或补脚本。

### 2.5 重新生成演示素材、GIF 与 MP4

1. 启动 2.2 节编辑器命令（保持 `dirty_packages` 为空、非 PIE）。
2. 通过 MCP 调用 `pie_test_demo`：
   - 截图写到 `Saved/Screenshots/WindowsEditor/demo_<tag>_slot<N>.png`（本文件表格中的 6 张，挑选后复制到 `Docs/Demo/` 并重命名）；
   - 帧序列写到 `Saved/Screenshots/Sequence/battle/battle_0000.png`…（工具会先删该目录下旧 `battle_*.png`）。
3. GIF 为本机用 Pillow 合成（Pillow 12.2.0 已验证）：

```python
from pathlib import Path
from PIL import Image
src = sorted(Path("Saved/Screenshots/Sequence/battle").glob("battle_*.png"))
mt = [p.stat().st_mtime for p in src]
delay = int(round((mt[-1] - mt[0]) / max(1, len(mt) - 1) * 1000))
ims = [Image.open(p).convert("RGB").quantize(colors=128, method=Image.Quantize.MEDIANCUT) for p in src]
ims[0].save("Docs/Demo/battle_demo.gif", save_all=True, append_images=ims[1:],
            duration=delay, loop=0, optimize=True, disposal=2)
```

4. MP4 用 FFmpeg 合成（2026-12-19 已用 FFmpeg 9.1 实测生成 `Docs/Demo/battle_demo.mp4`；本机可执行文件位于 `C:\Users\11606\AppData\Local\Programs\ffmpeg\bin\ffmpeg.exe`，在 PATH 中时可直接用 `ffmpeg`）：

```bash
ffmpeg -y -framerate 8 -start_number 0 -i Saved/Screenshots/Sequence/battle/battle_%04d.png \
  -vf "fps=60,format=yuv420p" -c:v libx264 -preset slow -crf 18 -movflags +faststart \
  -an Docs/Demo/battle_demo.mp4
```

- 说明：`-framerate 8` 按约 0.125 s/帧解释源序列（本次实测平均间隔约 0.128 s），`fps=60` 用重复帧补齐为 60 fps 常量帧率以兼容常见播放器，`-an` 不包含音轨。

5. 如要复测文档中的自动化命令：在干净编辑器上依次调用 `pie_test_demo`、`pie_test_battle`（可连续两次）、`pie_test_break`、`pie_test_respawn`、`pie_test_pair`、`pie_test_actions`、`pie_test_combo`、`pie_test_enemy`、`pie_test_boss`，最后确认 `dirty_packages` 为空、`status.playing=false` 且 `map` 恢复为 `L_ProvingGround`。

## 3. 实现与验收对照

| 阶段 | 核心实现（文件） | 验收工具与实际结果 |
| --- | --- | --- |
| D01 框架与双人接入 | `AshenRelayGameMode`（服务端规则/槽位/登录/重生）、`AshenRelayGameState`（共享状态复制）、`AshenRelayPlayerState`（PlayerId/PlayerSlot 跨重生）、`AshenRelayPlayerController`（本地输入与 RPC）、`AshenRelayCharacter`（化身与移动） | `pie_test_pair`、`pie_test_respawn` 通过；独立未烘焙 DS 历史 66 项断言（D03） |
| D02 移动/闪避/锁定/镜头 | `AshenRelayCharacter` 本地控制与镜头锁定、输入处理；移动与闪避走服务端校验 | `pie_test_actions` 通过（三端位移一致、锁定只影响本地镜头） |
| D03 GAS 属性/技能/死亡/重生 | `AshenRelayAttributeSet`、`AshenRelayStrikeAbility`（Cost/Cooldown/CommitAbility，Strike 消耗 20 体力/5s 冷却/40 伤害）、原生 `UAshenRelayGameplayEffectBase`（死亡 GE、`Effect.Respawn.Persist` 策略）、`AshenRelayPlayerState::PrepareForRespawn` | `pie_test_respawn` 每轮通过；历史独立 DS 通过 |
| D04 连段/受击 | `AshenRelayCharacter` 服务端 0.16s 缓存、三段计时与攻击窗口、每段去重；受击/取消/动画蒙太奇启动；`AshenRelayProbeTarget` | `pie_test_combo`、`pie_test_actions`（最终构建）均 0 issues |
| D05 敌人与双阶段 Boss | `AshenRelayEnemy`（自持 Minimal ASC、目标选择、视线/距离检查、半血重击）、`AshenRelayBoss`（仇恨衰减、预警固定朝向、径向几何结算、1.2s Shift、二阶段范围/时长） | `pie_test_enemy`、`pie_test_boss`（最终构建）均 0 issues |
| D06 协同破防 | `AshenRelayBoss` 预警期间按攻击者去重累计（两名不同玩家各命中一次触发 Broken 3s、受伤 ×1.5、4s 冷却、失败/中断清理），`ERelayEnemyAction::Broken` 与预警半径清零复制；客户端清除预警网格 | `pie_test_break`（成功/失败/中断三局，最终构建 0 issues）；历史 `-PktLag=60` 通过 |
| D07 HUD 与性能观测 | `AshenRelayHUD`（Canvas 绘制，仅本地客户端创建；读取复制状态但不写规则）、`AshenRelayGameState` 本地帧间隔 4096 样本滚动窗口与 `[FrameStats]` 日志、`AshenRelayEnemy::GetEnemyMaxHealth` | `pie_test_battle` 两轮逐标签核对 HUD/三端状态、ping、帧耗时、跨端位置差；最终构建连跑两次 0 issues（见下） |
| D08 作品展示 | `Docs/DEMO.md`、`Docs/Demo/` 媒体；`AshenBridgeLibrary::CaptureViewport` / `CaptureViewportSequence`（编辑器开发插件，读取 PIE 视口渲染目标）、`pie_screenshot`/`pie_record`/`pie_test_demo`、HUD 自适应布局；`pie_action boss` 探针瞬移返回值修复 | `pie_test_demo` 0 issues 生成 6 张截图 + 76 帧序列；`pie_test_battle`×2 及其余专项全部 0 issues；工具 231 个（beta.21） |

### 本轮最终构建实测记录（2026-12-19，单进程双客户端 PIE）

- `pie_test_demo`：passed=true、0 issues、14.0 s；76 帧（`Saved/Screenshots/Sequence/battle`），6 张关键截图（`demo_baseline_slot0/1`、`demo_boss_warning_slot1`、`demo_coop_break_slot1`、`demo_phase2_slot1`、`demo_victory_slot1`），报告 `Saved/AshenMCP/Reports/d08-pie_test_demo.json`。
- `pie_test_battle` 两次连续运行：45.6 s / 45.7 s，passed=true、0 issues（`d08-reg-pie_test_battle.json`、`d08-reg-pie_test_battle-rerun.json`）。
  - 第一遍：首轮 ping 12–104 ms（avg 19.88，HUD ~15.3–15.6 ms），第二轮 ping 12–14.8 ms（avg 13.32，HUD ~14.8 ms）；帧统计 avg 16.99/16.96 ms、P95 19.56/19.31 ms、Max 44.63/42.83 ms、FPS 58.88/58.96、慢帧 1/1；跨端最大位置差 88.01 cm（瞬移/复制窗口）。
  - 第二遍：首轮 ping 12–96 ms（avg 19.07），第二轮 12–14.9 ms（avg 13.31）；avg 17.06/17.10 ms、P95 20.97/21.24 ms、Max 43.52/48.70 ms、FPS 58.60/58.48、慢帧 1/1；最大位置差 88.34 cm。
  - 两轮各 10 个关键标签的 HUD 字段与复制状态一致（容差 0.01），Boss 最终 `Dead`、`hp=0`、`landed=6`。
- 回归全部 passed=true、0 issues：`pie_test_break` 23.9 s、`pie_test_respawn` 29.6 s、`pie_test_pair` 3.9 s、`pie_test_actions` 20.1 s、`pie_test_combo` 12.8 s、`pie_test_enemy` 20.3 s、`pie_test_boss` 27.4 s；`test_dependencies /Game/AshenRelay` 7 项通过（`d08-reg-test_dependencies.json`）、`test_blueprints /Game/AshenRelay/Blueprints` 5 项通过（`d08-reg-test_blueprints.json`）。
- 收尾：每次测试后 `dirty_packages` 为空、`status.playing=false`、地图恢复 `L_ProvingGround`；`initialize`/`tools/list` 实测 `ashenrelay 2.0.0-beta.21`、231 个工具；编辑日志无 Fatal/Ensure/`LogAshenRelay: Error`（仅保留启动期已知的 13 条 `LogAutomationTest: Condition failed` 与 `GameplayCueNotifyPaths` 回退警告）。
- 2026-12-19 复跑（FFmpeg 可用后的 MP4 采集）：`pie_test_demo` passed=true、0 issues、约 12.9 s；75 帧（`Saved/Screenshots/Sequence/battle/battle_0000..0074.png`，配置间隔 0.12 s，文件实测平均 ≈0.128 s、总长 ≈9.47 s），6 张关键截图；报告 `Saved/AshenMCP/Reports/d10-demo-mp4.json`。`Docs/Demo/battle_demo.mp4` 即由该 75 帧序列用 FFmpeg 9.1 合成（libx264、640×482、60 fps CFR、9.38 s、无音轨、434,785 字节）。
- D07 历史弱网（`-PktLag=60`）数据供参考：`pie_test_battle` 45.2 s 通过、客户端 ping 约 148–228 ms、avg 16.7 ms / P95 16.7 ms / 慢帧 0；本轮未重跑弱网。

## 4. 技术复盘

### 4.1 权威与网络模型

- 所有战斗结果由服务端裁决：GameMode 管流程与生成，PlayerState 持久保存玩家身份与 GAS ASC，Character 负责移动/输入/判断请求合法性后转发 Server RPC；客户端不本地扣血、不判定命中、不决定破防。
- 玩家 ASC 挂在 `AAshenRelayPlayerState` 上（Mixed 复制，属性逐项 RepNotify），Character 通过 `IAbilitySystemInterface` 转发到同一实例；普通敌人与 Boss 自持 Minimal 复制的 ASC 与属性集。重生销毁/重建 Pawn 时 ASC 与长期技能保留，`PrepareForRespawn` 用 GE 的 `Effect.Respawn.Persist`/默认清理策略保留冷却、清理死亡/倒地/控制/连招/临时增益并回满资源。
- 客户端表现只消费复制状态：预警实例、HUD、动画启动、受击反馈均由复制字段或 RepNotify 驱动，弱网下可能出现表现延迟/合并，但不会改变服务端结算结果。HUD 与帧耗时采样不参与任何规则。

### 4.2 D08 采集过程中发现并修复的问题

1. **`Shot showui` 截图含编辑器外壳**：最初 `pie_screenshot` 通过本地 PlayerController 执行 `Shot showui`，因 PIE 运行在编辑器视口内，Slate 全窗口截图把编辑器工具栏/内容浏览器都截入，且多客户端共享全局截图请求。改为在编辑器开发插件中新增 `CaptureViewport`：在目标 PIE 客户端的 `UGameViewportClient::OnViewportRendered()` 回调中读取该世界 `FViewport` 的渲染目标（Canvas HUD 已随场景绘制），保存 PNG；每张图独立按世界过滤视口，不含编辑器 UI。`CaptureViewportSequence` 以固定间隔重复同一路径，用于演示帧序列。
2. **渲染回调内移除委托导致闭包提前释放**：第一版在 `OnViewportRendered` 广播中直接 `Remove` 自己，委托实例析构释放了正在执行的闭包，捕获的 `FString` 路径变成悬垂内存（表现为 `saved=1` 但文件写到乱码路径/不存在）。修复为请求状态放在堆上 `TSharedPtr`，处理完成后通过 `FTSTicker` 延后一帧移除句柄；复测单张与序列 PNG 均正确落盘。
3. **HUD 布局重叠/裁切（D07 未做像素级验收的遗留）**：首次真实截图暴露两个问题——640×482 窄视口下 Boss 面板（460 宽、居中）与左侧玩家/队友面板重叠；918×280 短视口下左侧性能面板按 `max(270, SizeY-92)` 定位被底部裁切。将 `AshenRelayHUD::DrawHUD` 改为自适应布局：宽视口（`SizeX >= 840`）玩家列在左，Boss 面板与性能面板在右列上下排列；窄视口则依次堆叠在玩家面板下方；Boss 面板高度 116→92、面板透明度 0.55→0.62。只改绘制布局，`GetHudSnapshot()` 字段与逻辑不变；修改后重跑演示采集、`pie_test_battle`×2 与全部回归通过。
4. **`pie_action boss` 第二轮偶发拒绝（D07 已记录但当时未复现）**：本轮 `pie_test_battle` 再次出现 `PIE action boss refused by BP_AshenRelayCharacter_C_0`。定位为探针 `QueuePieAction` 中 `Other->TeleportTo(StageLocation, ...)` 在目标玩家已站在同一站位（第二轮沿用了第一轮瞬移后的位置）时零位移，`AActor::TeleportTo` 返回 `MoveComponent` 结果 false，被误判为失败。修复为不依赖返回值，改为校验瞬移后的实际位置在目标 5 cm 内；属于 `WITH_EDITOR` 下 PIE 探针代码，不改变任何玩法规则。修复后 `pie_test_battle` 连续两次（共四轮）及所有 Boss 相关回归通过。

### 4.3 性能与弱网观测方法

- `AAshenRelayGameState` 每帧记录本地 `DeltaSeconds * 1000` 到 4096 样本滚动窗口（不复制），提供 avg/P95/max/FPS/慢帧计数（阈值 33 ms），每 600 帧输出 `[FrameStats]` 日志。
- `pie_test_battle` 在每轮开始前 `reset` 窗口，然后完整打完两轮 Boss 战；HUD 显示的本地帧耗时/Ping 与 `pie_frame_stats` 结果对照。常规环境下平均帧间隔约 16.7–17.1 ms、FPS≈58–60、P95≈19–21 ms、慢帧 0–1；偶发 max 约 43–49 ms 与本机编辑器渲染/采集开销相关。
- 弱网历史数据（D07，`-PktLag=60`）：Ping 约 148–228 ms 时，HUD 与三端复制的生命/预警/破防状态逐标签一致（容差 0.01），帧耗时未见明显恶化。
- 演示 GIF 采集本身会周期性阻塞游戏线程做回读/编码，因此 GIF 中 HUD 的帧耗时数字不代表正常性能；性能结论仅取 `pie_test_battle` 报告。

### 4.4 未验证项与局限

- 演示媒体为 6 张静态 PNG + 1 个约 7.8 fps 的 GIF 帧序列 + 1 个 60 fps H.264 MP4（`battle_demo.mp4`，由 75 帧约 8 fps 源帧重复补帧合成、9.38 s、无音轨）；MP4 已生成，但仍不是 60 fps 原始采样视频，也没有音频或人工实时操作录像。
- 采集脚本使用 PIE 探针动作（服务端瞬移站位、按槽位排队攻击、连段计时）驱动战斗，非物理输入；命中与闪避的实际手感、动画命中帧对齐、镜头观感仍需人工游玩验收。
- HUD 视觉仅在 918×280（编辑器内嵌宽视口）与 640×482（浮动 PIE 窗口）两种实际渲染尺寸上目视核对；其他分辨率/超宽屏/DPI 缩放未验证；HUD 为原生 Canvas 绘制，未使用 UMG。
- 丢包（packet loss）未测；复杂地形/高低差/导航绕障未测；独立 DS 与打包 `AshenRelayServer` 本轮未重跑（本机 Launcher 版 UE 5.8 无法构建 Server target）；帧采样为各世界本地独立窗口，不是跨端统一帧统计。
- 启动日志仍有 13 条已知 `LogAutomationTest: Condition failed`（D05 起存在，未定位）和 `GameplayCueNotifyPaths` 未配置的回退提示，本轮新逻辑未引入新的 Fatal/Ensure/Error。

## 5. 下一步

- 在源码版引擎/打包环境中验证 Server target、`BuildCookRun` 打包与独立 Dedicated Server 进程复测。
- 补充真实人工游玩录制（含物理输入与音频），按需重录更高帧率的演示视频，并补丢包测试；按需将 HUD 布局扩展为更多分辨率/DPI 或迁移 UMG。
- 继续按 [ROADMAP.md](ROADMAP.md) 评估后续内容扩展；当前 [STATUS.md](STATUS.md) 记录最新交接。
