# Auto Mapping 现行代码实现笔记（auto_mapping）

> **本目录不是锁定规格。** 这里只是阅读和调试 `pyfile/auto_mapping.py` 等模块的数学与实现备忘。常量、阈值和算法都可以按工程与研究需要直接修改或推翻。尤其是 `flow_field_warp.md` 的 H/V 硬分族、`ground_line.md`、`closed_contour.md`、`proxy_rect.md`，都是阶段性实验方案。设计原因和待重构方向见[引导线与流场](../rationale/guide_lines_and_flow.md)。

操作见 `../tools/auto_mapping.md`，术语见 `../glossary.md`。各篇按写作时的代码记录，旧函数名和实测值需结合文中的版本核对。

| 要查什么 | 实现笔记 |
|---|---|
| 双轴参考架、五阶段管线、算式、常量、To 3D | `auto_mapping_2_spec.md` |
| 单点映射、逐侧标定与牛顿反解 | `point_mapping_newton.md` |
| 笔画采样、切断、拟合与区域裁剪 | `stroke_mapping_pipeline.md` |
| 折缝扫描与缝合、笔画和填充裁断、桥接 | `fold_crease_pipeline.md`、`topology_severing.md` |
| 折返点判定和提示气泡 | `fold_notes.md` |
| 附加线流场与加权泊松积分 | `flow_field_warp.md` |
| 地线站点约束、轴线让路与延长 | `ground_line.md` |
| 闭合轮廓配对、主画板轴线生成 | `closed_contour.md` |
| 代理矩形角点对应与损失函数（未接入界面） | `proxy_rect.md` |
| 单元焦点、成员层、实时重跑与显示设置 | `layer_units.md` |

归档（不再据此施工）：`../../old_history/auto_mapping_algorithms.md`（AM1 与 AM2 的比较，AM1 已移除）、`../../old_history/fukusato/`（Fukusato MLS 工作流，已退役）。

回归套件（`tests/`）：`t_sever.py`、`t_bridge.py`（裁断与桥）、`t_flowfield.py`、`t_additional.py`、`t_compose.py`、`t_twofix.py`、`t_third_invalidate.py`、`t_removal.py`（附加线）、`t_units.py`、`t_unit_bake.py`、`t_layer_policy.py`（单元）、`t_fill_children.py`（填充）、`t_onion_guides.py`（洋葱皮引导）、`t_warp3d.py`、`t_horizon3d.py`（To 3D）、`t_bezier_knots.py`（bezier 模式折点劈分）、`t_proxy_rect.py`（代理矩形）、`t_groundline.py`（地线）。改 `pyfile/auto_mapping.py` 必跑：`py -m unittest discover -s tests`。
