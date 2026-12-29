# 底层机制说明

架构边界见 `../architecture.md`。以下按工程链路查阅，Auto Mapping 的实现笔记另见 `../auto_mapping/README.md`。

| 文件 | 链路 |
|---|---|
| `modules.md` | 角色边界、启动链、装载顺序、C++ 与 Python 模块清单、代码组织约定 |
| `hook_events.md` | C++ → Python 事件、Python → C++ 绑定、声明式界面、回传约定、覆盖层显示列表 |
| `history_scriptdata.md` | 快照式历史、全局序号、scriptData 命名空间 |
| `windows_theme.md` | 窗口层级、`ui.windows`、纹理板单一所有权、主题、洋葱皮范围、工具锁定开关 |
| `project_files.md` | `.anproj` / `.textureview`、`Settings`（`settings.json`）、导入格式、样例文件 |
| `i18n.md` | 界面语言：英文原文作词条的键、模板、实时切换、To 3D、漏翻检查 |
| `backend_protocol.md` | Tauri 外壳、后端进程、网页界面之间的连接：消息、绘制指令、增量绘制、状态键 |
| `field_display.md` | 让图层隔着位移场显示：场的发送和背压、作用域、细分、退路、求解放在哪 |
| `build_deploy.md` | 构建脚本、脚本同步、测试基线、分支与部署、依赖 wheel；在 Linux 上开发要什么、用什么命令 |
| `platform.md` | 系统相关的代码收在哪几处（文件、套接字、字形、进程、Python 环境），Windows 和 Linux 上哪些行为不一样 |
| `python_binding.md`、`python_binding_zh.md` | Python 绑定 API（英文参考 / 中文说明，中文的「双画板与工具」一节已按现行界面改写） |
| `stroke_fitting.md` | 画笔采样、稳定器、拟合预算、实时增量拟合、轴向吸附、按住画直线、擦除与切断 |
| `painting_tools.md` | Arrow 编辑模式、Transfer、Connect、Curve、Round Corner、画板动画、每工具颜色与调色板 |
| `fill_layers.md` | 填充策略、跟随线稿的填充层、图层决定工具（锁定、区域刷）、可见性与图层锁定 |
| `mcp_backend_debug.md` | Chrome 联调启动器、跨 Agent 后端实时调试 MCP（被动多端旁路、Python 探针 IPC、14 个工具与扩展方式） |
