# 古文物数字展厅 · 组内联调起步工程

在 Visual Studio 中打开 Museum.sln，选 Release 和 x64，按 Ctrl+F5。需安装“使用 C++ 的桌面开发”和 Windows SDK。工程按 VS 2026 的 v145 工具集配置，也为 VS 2022 预留 v143。窗口只用 Windows GDI 输出像素。

## 从实验一开始

点击图形窗口。按 1 恢复第一个观察点，按 W 沿视线前进一个单位。切回控制台看 A、B、Q 的位置和 UV。按 S 退回。0 回入口，空格播放或暂停，1、2、3 跳到观察点，M 隐藏或显示小地图，Esc 退出。按 R 或 T 调用光追接口，演示版会提示尚未接入。

毛子荐负责的练习模块按以下顺序阅读。

1. Camera.cpp 的 cameraAt 把路线参数变成相机。toView 把世界坐标变到观察空间。drawMap 绘制路线与位置。
2. ClipTexture.cpp 的 clipTriangle 先按近平面，再按其余五个平面裁剪。interpolate 对位置、UV、法线使用同一个 t。可以在这里设断点。
3. Raster.cpp 将裁剪后的多边形分成三角形，投影并做背面剔除，逐像素测试深度和透视校正 UV，再调用 shade。
4. app/Main.cpp 只保留一个 main。它处理按键，并将同一帧的相机和场景交给交互绘制或光追。

练习预测可用公式 t = (nearZ - zA) / (zB - zA)。分别计算未移动、前进一步后的位置。先自己判断是否跨越，再运行核对。命令行运行 Museum.exe --check 可以检查内置演示输入，在当前工作目录生成 before.ppm 和 after.ppm。该检查只适用于演示数据。

## 合并各自模块

共同声明放在 shared/Museum.h。以下目录约定供组内确认。三个 demo 文件都是接口示例，不能当作组员已完成的代码。新文件应复制对应示例后再实现，保留函数签名、namespace museum 和 #include "Museum.h"。路径从仓库根目录算起。

| 计划模块 | 建议文件 | 替换的演示文件 | 需要实现的接口 |
|---|---|---|---|
| 杨鑫杰 · 展厅、OBJ、曲面 | yxj/Scene.cpp | mzj/demo/Scene.cpp | buildScene() 返回同一场景的三角形和灯光 |
| 毛子荐 · 漫游、裁剪、纹理 | mzj/Camera.cpp、ClipTexture.cpp、Raster.cpp | 已接入练习版本 | cameraAt、clipTriangle、texture、rasterize |
| 谢润鑫 · 光照、深度、阴影 | xrx/Lighting.cpp | mzj/demo/Lighting.cpp | shade(frame, pixel) 返回线性 RGB |
| 周仕晨 · CPU 光追 | chaos/RayTrace.cpp | mzj/demo/RayTrace.cpp | trace(frame, oneBounce, result) 填入 W×H 个像素并返回 true |

拉取其他人的文件后，关闭并重开解决方案，选“生成 → 重新生成解决方案”。工程通过文件是否存在来选择实现，同名的演示版就不再编译。只适用于表中的三个约定文件，新增其他 .cpp 需要统一加入工程。不要复制整套项目，不要另写 main。组内若改目录名，一起调整 Museum.vcxproj 的条件。

## 离最终验收还差什么

- 当前是三块展板、地面与程序图案。需要加入三个 OBJ、可调采样的自由曲面、至少两张图片纹理及移动物体。OBJ 需保留面与角点属性，再生成渲染用三角形。
- 路线、朝向和小地图要按最终展厅调整。测试边目前取第一个三角形的 AB，联调时要按模型和边编号选择真实壁画。
- 当前临时深度测试在 Raster.cpp。还要和光照模块确认深度缓冲归属，扩充顶点及逐面着色、光源深度图、移动光源和阴影。仅替换 shade 不足以完成所有光照功能。
- 光追目前是空接口。需补主射线、最近交点、直接光照与阴影、一次镜面反射开关，并核对同一帧的投影。
- 最终要有三个实验的运行前预测、前后图像、数值日志与复验记录，并更新运行说明。每个人在实际负责的代码中写明负责人，现场需能独立解释和重写。
