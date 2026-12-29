# 开发指南

## 先读什么

| 改动范围 | 入口 |
|---|---|
| 新功能或跨层改动 | `architecture.md`：哪些是通用基础函数，哪些是脚本策略 |
| 工具、工作区、文件或时间轴 | `tools/README.md` 与 `workspace.md`：操作、效果和联动 |
| 重构算法或调整交互 | `rationale/README.md`：历史假设与问题；`references/README.md`：感知与作画工序 |
| 协议、绑定、拟合、构建 | `mechanism/README.md`：按链路查实现 |
| Auto Mapping | `auto_mapping/README.md`：当前计算步骤与回归入口，算法和阈值可调整 |
| 命名、菜单、翻译 | `glossary.md` 与 `mechanism/i18n.md` |

## 工程约定

### 分工

- 遵守 `architecture.md` 的分工。新工具在 `pyfile/` 写策略、声明面板并处理事件；缺通用能力时扩展 C++ 绑定。改 Python 算法无需重编译。
- 程序流程（对话框、模态、菜单和窗口联动）归 Python；网页按声明画，C++ 提供窗口寻址、广播和出错兜底，Rust 只做外壳。
- Python 依赖随包放入 `pywheels/`，经 `pydeps.ensure()` 加载，保留降级路径。
- **界面在哪里改。** 停靠布局和 Tools 的控件在 `webui/design/` 里改；其余面板、菜单栏和对话框在 `webui/src/ui/` 里改。`webui/vf/` 是 VibeFrontend 运行层的副本，改动要记进 `webui/vf/README.md`。

### 共享与空间

- **共享轮子唯一。** 贝塞尔劈分（`algorithm/beziersplit.h` ↔ `pyfile/bezier.py`）、屏幕 ↔ 画布换算（`algorithm/viewscale.h` ↔ `pyfile/viewscale.py`）只有一个家，两边镜像、调用处注释指回。劈分永不改变画出的形状，切片不重拟合。
- **决定空间再写常数。** 手和眼的量（抖动、点选容差、按住不动半径、最小可见宽度）是屏幕像素，经 `viewscale` 换算；作品的量（几何、弧长、步长）是画布像素，不换算。

### 事件与状态

- 前置事件（`fillrequest`、`visibility`）的处理器要在**第一次改模型之前**置 `message["handled"] = True`；C++ 把异常吞成调试文本，处理器中途崩了和没人处理分不开。
- 处理器已经改了模型却不想让 C++ 提交历史（例如捕获失败、笔画已移除）时置 `message["cancel_history"] = True`；脚本自己改模型后调 `ui.history_commit(label, view)`。
- 新事件先在 `python_hooks.set_hook` 加开关并推订阅掩码；C++ 派发前查掩码，无人订阅的事件不组包。
- 工具状态存 scriptData：经 `script_store.write(scene, 自己的键, …)`，只动自己的键。覆盖层一律经 `overlay_stack.set_items(view, owner, items)`，不直接调 `ui.set_overlay`。
- `animean_python.get_scene()` 返回的是信息字典，不是模型对象；取场景先用 `__main__` 里的 `main_model` / `child_model`。

### 几何、回归与文档

- 折叠处裁断拓扑，不用插值或残差把多解糊合。区分局部朝向与遮挡层序，见 `rationale/fold_and_severing.md`。
- `tests/t_*.py` 覆盖各条链路。新行为补回归，性能预算单独测。调整实现时同步更新相关工具页、机制或算法笔记；新术语进 `glossary.md`。
- 不额外落盘用户个人数据。文档状态进 `scriptData`，机器偏好不进工程文件。

## 验证基线

按改动范围跑下表。Windows 上用 `py` 或随包的 Python；不重建时先同步脚本。Linux 开发命令见表后，完整环境与对比方法见 `mechanism/build_deploy.md`。

| 项 | 命令 | 什么时候必跑 |
|---|---|---|
| Python 回归（无 GUI） | `py -m unittest discover -s tests`（`test_legacy_suites.py` 把 `t_*.py` 逐个当子测试跑）；单跑 `py tests\t_<名>.py` | 改到 `pyfile/` |
| 预览帧预算 | `py tests\bench_drag_cost.py --preview --all`（约 3 秒；毫秒预算只在这里测，`t_*.py` 不测毫秒，见 `mechanism/build_deploy.md`）；改到求解或批量取值时再跑 `--all --warm` | 改到 `pyfile/mapping_preview.py`、`pyfile/auto_mapping.py`、`pyfile/gridsolve.py` |
| C++ 单测 | 配置时 `BUILD_TESTING` 开着，`ctest` 跑 `projectio_roundtrip`、`animemodel_asset_gc`、`strokefit_zoom_invariance`、`fileio`、`board_headless_test`、`textpath_tests`、`platform_tests`；配置时传入 Qt6 路径才会加上和真实 Qt 比较的 `core_*`，见 `mechanism/build_deploy.md` | 改到 `algorithm/`、`projectio.*`、`backend/board/`、`backend/platform/` |
| 编译检查 | `cmake --build build\wt-check --target AnimeAnBackend --parallel 10`（新 worktree 先 `git submodule update --init --depth 1`） | 改到 C++，合并前 |
| 后端会话冒烟 | `node backend/tests/session_smoke.mjs <AnimeAnBackend.exe>` | 改到 `backend/`、`openglwidget.*` |
| 新旧对比 | `node backend/tests/golden/record.mjs --backend <AnimeAnBackend.exe> --out <输出.jsonl>`，再用 `compare.mjs` 比基线，见 `mechanism/build_deploy.md` | 改到后端行为 |
| 网页 | 在 `webui/` 下跑 `npm test`（含词条检查）、`npx tsc --noEmit` | 改到 `webui/` |
| 外壳 | `cargo test --manifest-path src-tauri/Cargo.toml` | 改到 `src-tauri/` |
| 部署构建 | `PowerShell -ExecutionPolicy Bypass -File .\build_scripts\agent_build.ps1`，结束行 `===== AGENT BUILD DONE EXIT_CODE=0 =====`；必须在沙箱外 | 改到 C++ 合并后；发布前 |
| 脚本同步 | `powershell -ExecutionPolicy Bypass -File sync_pyfiles.ps1` | 每次改 `.py` 而不重建 |
| 真机验证 | 在 `dist\AnimeAn\AnimeAn.exe` 里按 `tools/` 的步骤手测 | 改到用户看得见的行为 |
| 界面语言覆盖 | `node backend/tests/i18n_coverage.mjs <AnimeAnBackend.exe>` | 改到 C++ 或 Python 发给界面的文字（菜单、选项、设置窗、状态栏） |
| 后端调试 MCP | `node --test tools/mcp-backend-debug/tests/unit.test.mjs` 与 `node --test tools/mcp-backend-debug/tests/integration.test.mjs` | 改到 `tools/mcp-backend-debug/` |
| 文档链接 | `py build_scripts\check_doc_links.py`（反引号里的 `.md` 路径都要存在） | 改到 `docs/` 或根目录的 README / AGENTS / CLAUDE |
| Windows 交叉编译检查（在 Linux 上开发时） | `build_scripts/windows_cross_check.sh`，结束行 `===== WINDOWS CROSS CHECK DONE`；只查编译和链接 | 在 Linux 上改到 C++ 或 CMake，提交前 |

Linux 对应命令（网页、外壳、MCP 与上表相同；部署与真机验证仅限 Windows）：

| 项 | 命令 |
|---|---|
| Python 回归 | `python3 -m unittest discover -s tests` |
| 预览帧预算 | `python3 tests/bench_drag_cost.py --preview --all`；求解或批量取值另测 `--all --warm` |
| 后端编译和 C++ 单测 | `build_scripts/linux_build.sh --test` |
| 会话冒烟 | `node backend/tests/session_smoke.mjs build/linux/backend/AnimeAnBackend`；多页面、语言覆盖分别换用 `multi_page.mjs`、`i18n_coverage.mjs` |
| 文档链接与空白检查 | `python3 build_scripts/check_doc_links.py`、`git --no-pager diff --check` |

## 提交与发布

- 在特性分支开发，提交信息概括变化，向 `main` 提 PR。正文分别列出 Linux 已验结果和 Windows 待验项。
- 发布前在 Windows 完成验证和部署构建，将 `dist\AnimeAn\` 压缩分发，解开即用；`dist` 不入库。
- 新依赖：`pip download -d pywheels --only-binary :all: <包>`，更新 `requirements.txt`，装进 `tools\python312` 与 `dist\AnimeAn\python312`，wheel 入库。
