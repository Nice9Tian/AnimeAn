# Auto Mapping（auto_mapping）

Tools ▸ Mapping ▸ **Auto Mapping** 将纹理板图案贴到主画板，Options 控制输出分层、折痕与参考网格。

## 怎么用

1. 在 Main Layers 右键选 **New Auto-Mapping Layer**。选中单元或其成员，在纹理板画图案并在两块板画[中轴线](center_line.md)。没有单元的旧文档可点 Auto Mapping 手动生成。
2. 用 **Auto Mapping ▸ Calculation Mode** 选择 Bezier、Spline 或 Polyline；后两种可用 **RDP** 简化线条。**Line Display Settings…** 调颜色和线型。
3. 用 **Front/Back Split** 拆分正背面，再用 **Crease Line** 开关折痕。拖红色“最近端”手柄换叠放次序。开启**补全拓扑**可接起折口处的断线，用 **Bridge k** 调张力。
4. 勾选 **Refer Rect** 对照两板的橙色网格，Divisions 调密度，Extend 扩大显示范围。纹理板 **View ▸ Occluded Areas** 标出折到背面的区域。
5. 右键单元 ▸ **Advanced Settings…** 调整引导、输出层可见性和 **Live Re-render**。用 **Duplicate Auto-Mapping Layer** 复制配置，或用 **To Editable Layer** 转成普通线稿层和填充层。

## 能达到怎样的效果

- 开启实时重跑后，当前单元随图案、引导线和选项更新。拖动轴线、附加线或轮廓时可预览，松手后显示最终结果。切到组外会隐藏单元的引导线。
- 分层后可分别查看 front（正面）、back（衬里色背面）和 crease（虚线折痕）。重跑保留手动移入组的层。单元在有单元格的帧显示，各帧共用一组主画板轴线。
- 折叠处有气泡提示。轴线不相交或纹理板没有图案时不能生成，原因可在 Python Debug 查看。
