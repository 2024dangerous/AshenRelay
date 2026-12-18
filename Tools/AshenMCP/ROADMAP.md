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

- 第六批支持材质表达式、纹理采样、参数、数学运算、Fresnel、自发光、连线、布局和编译检查。Niagara 以项目模板为起点，支持发射器和内嵌渲染器开关、参数、组件、预览与编译。空白系统搭建、模块栈增删和无状态发射器内部编辑留待扩展。
- 12 月 16 日初版单列了运行时调试和工程化通用化。调整版未单列，保留为待核对事项。已有 PIE 快照、复制测试与热重载能力。
- 第七批的测试资源位于 /Game/AshenMCP_Test。DT_RelayTags 用于检验行数据，标签注册属于第八批。各类数据资源修改后用 data_save 单独保存。
- 2026-12-18 beta.12 工程搭建辅助（D01-01，不占十批编号）：新增 world_settings、set_world_game_mode、bp_class_set、asset_move、asset_delete、pie_respawn、pie_test_respawn，共 214 个工具；bp_create 支持 /Script/Module.Class 原生父类；editor_call 请求有效期由 6 s 提到 30 s、等待统一 45 s。已用这些命令完成试炼地图重命名、HLOD 层迁移、自有蓝图组装与地图 GameMode 覆盖，并在 L_ProvingGround 上通过 pie_test_pair 与 pie_test_respawn。详见 [CHANGELOG.md](CHANGELOG.md)。
- 2026-12-18 beta.13 GAS 验收扩展（D01-02，不占十批编号）：新增 pie_asc_activate、pie_asc_health，共 216 个工具；pie_snapshot 增加 ASC 归属/Avatar/能力/委托/属性字段；pie_test_respawn 扩展为 D01-01+D01-02 验收（client/server 重生、ASC 持久、接口一致、授予/委托不重复、属性复制与 RepNotify）。实测通过，详见 [CHANGELOG.md](CHANGELOG.md) 与 Docs/STATUS.md。
- 2026-12-18 beta.14 D03 战斗与重生验收扩展（不占十批编号）：新增 pie_asc_stamina、pie_asc_damage、pie_asc_temp_state，共 219 个工具；pie_snapshot 增加 dead/dead_tag/temp_tags/cooldown_remaining/active_effects；pie_asc_activate 改走正式 Strike 技能；pie_test_respawn 扩展为 D01-01+D01-02+D03 验收（体力消耗与拒绝、冷却与到期、伤害/死亡/自动重生、临时状态与控制阻断、跨重生冷却延续与清理）。双人 PIE 与独立未烘焙 DS（`-AshenD03Probe`，66 项断言）均通过，详见 [CHANGELOG.md](CHANGELOG.md) 与 Docs/STATUS.md。
