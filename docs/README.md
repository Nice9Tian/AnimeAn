# AnimeAn 文档

AnimeAn 是面向手绘二维线稿动画的后段图案贴合、折叠分层与矢量绘图实验平台：画师用引导线把图案贴到画稿上，开发者可热改 Python 脚本试验算法，重启即生效，无需重编译。

第一次使用？先看[工作区](workspace.md)，再按[中轴线](tools/center_line.md)和 [Auto Mapping](tools/auto_mapping.md) 把纹理板上的花纹放到主画板。

| 入口 | 内容 |
|---|---|
| [architecture.md](architecture.md) | 软件架构，Tauri、C++ 与 Python 的职责硬边界 |
| [developer_guide.md](developer_guide.md) | 工程约定、验证基线、提交与发布 |
| [workspace.md](workspace.md) | 工作区面板、图层和时间轴、文件格式、脚本调试入口 |
| [tools/](tools/README.md) | 每个工具怎么用、能达到怎样的效果 |
| [rationale/](rationale/README.md) | 设计原因、前提假设、已知问题和待统一方向，供重构时核对，可推翻 |
| [references/](references/README.md) | 用户体验与视觉感知启发（表面测地线知觉的逆命题）、二维动画图案工序参考 |
| [mechanism/](mechanism/README.md) | 后端协议、绑定 API、笔画拟合、构建部署等底层机制 |
| [auto_mapping/](auto_mapping/README.md) | `pyfile/auto_mapping.py` 等模块的算式与实现笔记，供查考和调试，非定型规格 |
| [glossary.md](glossary.md) | 中英文术语、界面文案与代码标识对照 |
| [plan/](plan/README.md)、[archive/](archive/README.md) | 历史施工计划、任务记录与早期归档 |
