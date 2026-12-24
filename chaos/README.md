# chaos（周仕晨）· CPU 光追与镜面反射

负责人：周仕晨（chaos）。按 [mzj/README.md](../mzj/README.md) 的约定，只在本目录开发；实现文件为 [RayTrace.cpp](RayTrace.cpp)，替代 `mzj/demo/RayTrace.cpp`，接口为 `bool trace(const Frame& frame, bool oneBounce, Pixels& result)`，不另写 `main()`，不修改输入帧。

## 实现说明

- **主射线与最近交点**：按像素中心 `(x+0.5, y+0.5)` 发射线，方向 `unit(forward + right*u + up*v)`，与 `mzj/Raster.cpp` 的 `project()` 严格互逆；`nearZ/farZ` 为视空间 Z 裁剪面，射线距离上下限按 `nearZ/dot(dir,forward)`、`farZ/dot(dir,forward)` 换算。对全部三角形做 Moller-Trumbore 求交，`det>0` 视为正面命中（与光栅化背面剔除一致），取 `t` 最小者；交点法线与 UV 用重心坐标 `(1-u-v, u, v)` 插值，与透视校正后的 `wa/wb/wc` 同口径。
- **直接光与阴影（R，`oneBounce=false`）**：`albedo*(0.35 + 0.65*ndl*visibility)`，与 `mzj/demo/Lighting.cpp`、`xrx/Lighting.cpp` 的 `shade()` 同公式。从交点沿法线偏移 `1e-3` 向 `frame.scene.light` 发阴影射线，命中任意正面三角形即 `visibility=0`；裁剪面边界容差 `1e-5`。
- **一次镜面反射（T，`oneBounce=true`）**：反射方向 `unit(dir - hit.normal * 2*dot(dir, hit.normal))`，从镜面点沿法线偏移 `1e-3` 再追一条射线，命中后同样算直接光与阴影，按 `reflectivity(material)` 加权叠加到 `linearRGB`，然后终止（只反射一次）。`ReflectionLog` 记录每个镜面像素的 `pixelX/pixelY`、`mirrorPoint`、`normal`、`reflectDir`、`linearRGB`、`nearestTriangle`、`nearestMaterial`、`t`、`reflectedHit`；未命中时 `t=-1`、`nearestTriangle=size_t(-1)`、`nearestMaterial=-1`、`linearRGB=0`。可通过 `museum::reflectionLog()` 逐条复查。
- **输出**：`pack()` 用 `255*sqrt(clamp(x,0,1))+0.5` 编码 gamma，与 `mzj/Raster.cpp` 一致；`result` 为 `W*H` 个 `0x00RRGGBB`，黑底，行优先、左上角原点，完成后返回 `true`。

**未实现/待接口**：`Triangle` 目前只有 `material`，没有稳定物体编号或镜面材质字段，故镜面强度暂用材质编号的临时规则（mat2=0.60、mat1=0.35、其余 0.12）。已向杨鑫杰、毛子荐提出接口需求：稳定物体编号、镜面材质标记、移动陶罐 A 的控制。

## 验证与复跑

在 Visual Studio 打开 `mzj/Museum.sln`，Release x64，生成/重新生成解决方案后按 Ctrl+F5；点击图形窗口按 `R`（直接光与阴影）或 `T`（额外一次镜面反射），按 `1/2/3` 切换观察点、`W/S` 前进后退。命令行 `Museum.exe --check` 检查演示数据。

数值代理验收（MinGW 编译同源码、12 机位 `cameraAt(route, adv)`，`route=0..3`、`adv=-1/0/1`，800×450 对应 360000 像素）：

1. `Museum.exe --check`：PASS。
2. R 与光栅化同机位逐像素：2 个机位 0 残差，其余 10 个残差 6–48 像素、背景错 ≤1；3×3 邻域容忍后全部归零。用探针导出 `trace()` 内部命中 UV 归因，2025 个残差像素 100% 落在地面 24×15 瓷砖接缝的浮点边界（`24u=0.99999845` 亮砖 vs `24u=1.00000083` 暗缝），非阴影、裁剪或投影差异。
3. T 相对 R：12 机位差异 12341–145600 像素，`bounceDark=0`（T 从不比 R 暗）；示例机位 `route=0 adv=0` 的 160635 条反射日志全部有限，145600 条命中（全 12 机位统计），平均 `t=3.026`。
4. 视野外反射实验（`route=0 adv=0`）：基线下 3606 条反射射线命中视野外材质 1 展板；仅把材质 2 展板平移到 `(5.2..7.0, y, z=5)`（不进入直视锥），同一批射线中 44 条改命中视野外的材质 2，例 `px(577,194)` 由 `mat=1, tri=2, t=4.784, RGB=(0.083,0.032,0.019)` 变为 `mat=2, tri=4, t=5.278, RGB=(0.692,0.427,0.147)`，证明一次反射可命中视野外物体。受当前接口限制，用演示展板代替陶罐 A / 玉器 B。

**未验证项**：VS Release x64 实际窗口与人工目视画面；真实 OBJ 场景、稳定物体编号与镜面材质就绪后的反射效果；阴影在当前演示场景无遮挡（`shadowPx=0`），阴影射线已实现但未在演示场景产生可见投影。
