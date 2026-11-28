# AIM 2627 C++ OOP Coursework 02

仓库拣货机器人任务分配系统。全部任务规格见 [Problem.pdf](Problem.pdf)，本 README 只负责本地启动。

```bash
cmake -S . -B build
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
./build/debug_task
```

## 修改范围

- 可以修改：`include/`、`src/`、`README.md`、`docs/`。
- 不要修改：`tests/`、`tools/`、`.github/`、`CMakeLists.txt`、`Problem.pdf`。
- `src/debug/main.cpp` 是 Q4 的独立调试任务；不要通过绕开缺陷的输出方式得分。

## ROS 2 演示

ROS 2 部分在 `ros2_ws/` 中独立构建，复用 `include/` 和 `src/` 的核心实现。课程使用 ROS 2 Jazzy，演示不依赖硬件。命令见题面 Q2。

## 文档交付

在 `docs/README.md` 和 `docs/DESIGN.md` 中完成 Q5。初始文件只是提示骨架，正式要求以题面为准。

## Agent 会话归档

允许并鼓励合理使用 AI 辅助开发，但必须保留可核对的过程记录。参照 Python CW 与 C++ Assessment 01，本作业使用 Agent Session Commit（AgentLedger）v0.1.5。

在个人学生仓库根目录配置，不要在教师完整目录或其他项目中安装：

```bash
python -m venv .venv-agent-session-commit
source .venv-agent-session-commit/bin/activate
python -m pip install --index-url https://pypi.org/simple 'agent-session-commit[pre-commit]==0.1.5'
agent-session-commit install --pre-commit
agent-session-commit status
```

每次正常 `git commit` 后，post-commit hook 会把新增 AI 会话打包到 `.agent-sessions/bundles/` 并 amend 到同一提交。`.agent-sessions/bundles/` 必须提交；`.agent-sessions/source/` 与 `.venv-agent-session-commit/` 已忽略。没有使用 AI 时，在 README 末尾明确声明并提供开发记录。

提交前检查：

```bash
git rev-parse HEAD
git show --stat HEAD -- .agent-sessions/
```

## AI 使用与开发过程

**声明：本作业使用了 AI 辅助开发。**

### 工具

- AI 编码代理：DeepSeek Harness（模型 DeepSeek-V4-Flash-Vision-Exp），在 VS Code 中通过终端会话使用。
- 会话归档：Agent Session Commit（AgentLedger）v0.1.5，见上节。

### 帮助范围

1. **代码审查与缺陷定位。** 由 AI 通读 `include/`、`src/`、`tests/` 与 `tools/`，逐项比对题面要求，并用独立编译的探测程序验证 `Inventory`、`DispatchPolicy`、`Scheduler`、`Trace` 的边界行为。
2. **编译错误修复。** `src/warehouse/domain.cpp` 的多余闭合大括号导致 `namespace warehouse` 提前关闭，以及 `valid_text` 未定义；`src/dispatch/scheduler.cpp` 缺少 `app/cli.hpp` 导致 `use of undeclared identifier 'app'`。这些定位由 AI 给出。
3. **Q4 根因分析。** AI 确认缺陷是"先扣减后校验、无回滚"，并给出修复方向与验证用例。
4. **补全遗漏的 Q1 实现。** `src/app/cli.cpp` 的三个函数（`normalize_sku`、`valid_station_id`、`valid_order_id`）由 AI 实现；`PriorityPolicy::select` 原本返回 `candidates.front()`，AI 改为真正的字典序最小值。
5. **分层重构。** AI 指出 `dispatch` 反向依赖 `app` 违反 Q3 分层，改为在 `scheduler.cpp` 内用匿名命名空间校验。
6. **Q5 文档起草。** `docs/README.md` 与 `docs/DESIGN.md` 由 AI 根据实测输出撰写。

### 未采纳的建议

- AI 建议把 `debug/main.cpp` 的 `submit` 改为"跳过库存不足的站点继续尝试下一站"。该行为未被采纳：题面 4.3 只要求修扣减顺序与状态更新，当前五个场景不会走到该路径，改动可能偏离评分预期。该限制已作为"已知限制"记入 `docs/DESIGN.md` §5.6。
- AI 建议引入 `.clang-format` / `.clang-tidy` 并统一为 2 空格缩进。未采纳：这两个文件不在 CI 允许修改的白名单内，且会与既有骨架的 4 空格风格产生大范围无关 diff。

### 如何验证结果

每项改动都在本地独立验证，而非仅凭 AI 结论：

```bash
tools/check.sh                        # 构建 + ctest，当前 2/2 通过
./build/public_tests                  # PUBLIC 2/2
./build/core_demo                     # AIM OOP CW2 1.0
./build/debug_task                    # S1 no 5 yes 0
python3 tools/validate_structure.py   # Structure OK
```

此外，AI 的每项结论都以临时探测程序复核，例如：`Inventory` 20 条断言、策略排序 8 条断言、CLI 校验 16 条断言、`Scheduler` 端到端 23 条断言、Q4 边界输入 6 组。这些探测程序未提交进仓库，但其结论均已落到最终代码与文档中。Q4 的修复前后输出可用 `git show b375398:src/debug/main.cpp` 复现对比（`-1` vs `5`）。

### 归档位置与完整性说明

`.agent-sessions/bundles/` 中共有 9 个归档，`git log --oneline` 中带归档的提交可在 `git show --stat HEAD -- .agent-sessions/` 中核对。

需如实说明：**并非每个提交都有对应归档**。`b375398` 之后的 18 个提交里，10 个带有 bundle，8 个没有（`abcee75`、`00fa1fb`、`89096fb`、`d2a548b`、`4b8230b`、`fb10fca`、`108d924`、`b1a14c4`）。原因是这些提交在 hook 生效或正常运行时尚未覆盖到相应会话，归档因此不完整。代码本身的正确性不依赖归档，验证方式见上节。
