# Kiro 多智能体协作分析

> 本文总结 Kiro CLI 与 Kiro IDE 两种环境下多 Agent 协作的差异、优势、应用场景和编排方式。

---

## 1. Kiro CLI vs Kiro IDE 多 Agent 架构对比

| 维度 | Kiro CLI | Kiro IDE |
|------|----------|----------|
| Agent 定义 | `.kiro/agents/*.json` 定义多个独立 agent，各有 prompt 和快捷键 | IDE 内置一个主 agent，通过 sub-agent 委派任务 |
| 切换方式 | 终端里 `Ctrl+1/2/3/4` 切换不同 agent session | 主 agent 自动调用 sub-agent，用户无需切换 |
| 协同方式 | 手动切换（人工编排）或通过文件传递 | 主 agent 内置编排，sub-agent 共享上下文 |
| Hook 机制 | 写在 agent JSON 的 `hooks` 字段 | `.kiro/hooks/<id>.json` v2 格式 |
| Session 关系 | 各 agent session 完全隔离，不共享对话上下文 | 同一 session 内 sub-agent 共享上下文 |
| 跨 session 通信 | 无直接通信，通过文件系统传递 | 不适用（同 session 内完成） |

### IDE 的等价关系

| CLI Agent | IDE 对等机制 |
|-----------|-------------|
| planner | sub-agent `planner` 或 Spec 工作流 |
| coder | sub-agent `coder` |
| reviewer | sub-agent `reviewer` |
| runner | steering `auto-build.md` 自动触发编译 |

---

## 2. 多 Agent 协作的优势

### 2.1 职责隔离，减少 context 污染

单个 agent 处理大型任务时，context window 会被历史对话填满，后期质量下降。多 agent 拆分后每个 agent 只承载它需要的上下文：

- planner 的 context 全是需求分析和设计推理
- coder 的 context 是代码片段和实现细节
- runner 只关心命令输出和错误日志

### 2.2 Prompt 专精

每个 agent 有独立 system prompt，实现"性格"分化：

- planner："不确定时追问，不要动手"
- coder："最小改动，不要过度设计"
- reviewer："找 bug，对正确性苛刻"

一个通用 agent 很难同时做到这些，存在角色冲突。

### 2.3 可审计性和可中断性

每个阶段产出明确的 artifact（设计文档、代码 diff、编译结果），人可以在任意阶段介入：

- planner 出方案后可以说"方向不对"，不用担心代码已改
- coder 写完可以不跑 runner，手动检查

### 2.4 失败隔离

runner 编译失败不会污染 coder 的推理过程。可以让 coder 在干净 context 中重新思考。

---

## 3. 应用场景

| 场景 | 适用多 Agent | 说明 |
|------|:---:|------|
| 简单 bug 修复 | ❌ | 一个 agent 直接搞定 |
| 新功能开发（跨多文件） | ✅ | planner 拆步骤 → coder 逐步实现 → runner 验证 |
| 大规模重构 | ✅ | planner 评估风险 → coder 改 → reviewer 查遗漏 |
| 探索性研究 | ⚠️ | 单 planner 即可，不需要协同 |
| CI/CD 流水线式任务 | ✅ | 固定流程可以脚本化编排 |
| 演示/展示 | ✅ | 视觉上展示不同 agent 状态切换（本项目场景） |

---

## 4. 编排方式

### 4.1 人工编排（当前 CLI 方式）

Kiro CLI 的多 agent 没有自动编排机制，编排者是人：

```
你 → Ctrl+1 (planner): "分析需求"
你 ← planner 输出方案
你 → Ctrl+2 (coder): "按方案实现"
你 ← coder 修改代码
你 → Ctrl+4 (runner): "编译"
你 ← runner 执行 pio run
```

### 4.2 文件协议传递上下文

各 agent 产出写入约定位置，下一个 agent 读取：

```
planner → 写入 docs/current-plan.md
coder   → 读取 docs/current-plan.md，逐步实现
runner  → 直接执行 pio run
reviewer → 读 git diff + docs/current-plan.md 审查
```

需要在各 agent 的 prompt 中约定文件路径和格式。

### 4.3 自动化程度对比

| 自动化程度 | 做法 | 人工介入频率 |
|-----------|------|-------------|
| 低（当前） | 4 agent 手动切换 | 每步都切 |
| 中 | 2 agent + 文件协议 + 自动编译 | 确认方案 + 看结果 |
| 高（理想） | orchestrator 脚本 + pipe API | 只在决策分叉点 |
| 最高（当前就能做） | 单 agent + 完整工作流 prompt | 只在不确定时 |

### 4.4 Kiro CLI 自动化的限制

当前 Kiro CLI 不支持：
- Agent 之间自动调用（A 完成后自动启动 B）
- 非交互式批处理模式（管道输入）
- Agent 间条件路由（"编译失败则回到 coder"）

完全自动化需要等官方提供 pipe/API 模式。

---

## 5. 本项目的定位

本键盘项目的 4 个 agent 配置（planner/coder/reviewer/runner）**主要用于演示键盘硬件功能**：

- 快速 Ctrl+1/2/3/4 切换时，键盘 LCD 实时跟随显示不同 agent 状态
- 圆形 LCD 显示 agent 图标，矩形 LCD 显示运行详情
- 通过 hook 将 agent 事件（spawn/running/stop/error）同步到板子

这是键盘产品的核心 demo 场景，而非为开发效率优化设计的多 agent 工作流。

---

## 6. 与键盘硬件的结合展望

| 显示/交互 | 用途 |
|-----------|------|
| 圆形 LCD 显示 agent 图标 | 当前在哪个阶段 |
| 矩形 LCD 显示状态文字 | "planning" / "coding" / "compiling" / "waiting" |
| ScreenKey 背光变色 | 绿=成功 / 红=失败需介入 / 蓝=等待确认 |
| ScreenKey 按键 | Key1=确认方案 / Key2=查看详情 / Key3=中止 |

键盘天然是多 agent 工作流的"物理仪表盘"，为人工编排者提供状态感知。
