# 古文物数字展厅 · 组内联调起步工程

**四个人共用 [Museum.sln](Museum.sln)，程序只有一个 `main()`，在 [mzj/app/Main.cpp](app/Main.cpp)。** 毛子荐维护入口、按键和绘制流程。其他成员在各自的目录里实现函数，不用新建工程或再写 `main()`。

**让 AI 帮你开发**　先用编程工具打开整个仓库（能看到 `mzj`、`xrx`、`chaos` 的那一级），再复制自己名字下面的整段提示词。AI 需要能读到仓库里的源码。若只能聊天，请把本 README、公共头文件和提示词里提到的源文件一并提供给它。

**直接跳转**　[杨鑫杰](#杨鑫杰) · [谢润鑫](#谢润鑫) · [周仕晨](#周仕晨) · [毛子荐负责的绘制流程](#从实验一开始) · [实验二和光照接口](#实验二和光照接口)

## 目录和程序入口

下面展示约定的目录结构。三个同学的目标文件可以分别创建。所有路径从仓库根目录算起，`yxj`、`xrx`、`chaos` 均与 `mzj` 同级。

```text
git（小组仓库）
│
├── mzj（毛子荐与共用工程）
│   ├── Museum.sln          ⭐ 整个小组的工程入口
│   ├── Museum.vcxproj      工程编译配置
│   │
│   ├── app/
│   │   ├── Main.cpp        主程序、窗口、键盘操作
│   │   └── ShadowCheck.cpp 实验二无窗口自检
│   │
│   ├── shared/
│   │   ├── Museum.h        四个人共用的接口
│   │   └── RasterTools.h   相机和光源共用的投影、透视插值
│   │
│   ├── demo/
│   │   ├── Scene.cpp       临时场景
│   │   ├── Lighting.cpp    临时光照
│   │   └── RayTrace.cpp    临时光追接口
│   │
│   ├── Camera.cpp          毛子荐的相机漫游
│   ├── ClipTexture.cpp     毛子荐的裁剪和纹理
│   ├── Raster.cpp          相机深度测试和三种着色的调用位置
│   ├── Shadow.cpp          阴影图更新、采样、挡光台和灯的移动
│   └── README.md           工程使用说明
│
├── xrx（谢润鑫）
│   └── Lighting.cpp           谢润鑫维护的局部光照
│
├── chaos（周仕晨）
│   └── RayTrace.cpp           周仕晨接入时创建
│
└── yxj（杨鑫杰）
    └── Scene.cpp              杨鑫杰接入时创建，缺少 yxj 时先建目录
```

## 四个人的代码怎样一起运行

1. 程序启动时，[Main.cpp](app/Main.cpp) 调用杨鑫杰的 `buildScene()`，拿到三角形和灯光。
2. 每次刷新时，[Camera.cpp](Camera.cpp) 计算相机，[Shadow.cpp](Shadow.cpp) 检查阴影图是否需要更新。[Raster.cpp](Raster.cpp) 按所选模式在面、顶点或片元调用谢润鑫的 `shade()`。三种模式都在通过相机深度测试后逐像素查询同一张阴影图。
3. 按 `R` 或 `T` 时，程序暂停漫游，把同一帧的相机和场景交给周仕晨的 `trace()`。`R` 传入 `false`，`T` 传入 `true`。返回成功且图像大小正确时才切换画面。

[公共头文件 Museum.h](shared/Museum.h) 约定函数需要哪些数据、返回什么。实际实现写在各自的 `.cpp` 中。[工程配置](Museum.vcxproj) 按路径选择要编译的文件，三个模块互不依赖对方是否已接入。例如，只要 `xrx/Lighting.cpp` 存在，它就替代 `mzj/demo/Lighting.cpp`。即使是空文件也会被选中，第一次请复制完整示例，已有文件请保留。

## 给三位同学的 AI 提示词

可以直接告诉 AI “请先读 mzj/README.md，我是谢润鑫，只执行谢润鑫这一段提示词。”把姓名换成自己的即可。也可以只复制自己的一段。第一次先做一个看得见、可验证的小功能。已有进度时，先对照当前源码确认下一步，避免重新生成整个模块。

### 杨鑫杰

**场景、OBJ 和自由曲面**　[示例 Scene.cpp](demo/Scene.cpp) → `yxj/Scene.cpp`

```text
我是杨鑫杰，负责 606 组古文物数字展厅的场景和模型。请先读 mzj/README.md、
mzj/shared/Museum.h、mzj/Museum.vcxproj、mzj/app/Main.cpp、mzj/demo/Scene.cpp，
再检查 yxj/ 下的已有实现、模型资源和未提交改动。只做我的模块。

只在 yxj/ 内开发。若 yxj/Scene.cpp 不存在，从 mzj/demo/Scene.cpp 复制后再改。
若已存在，保留现有成果。使用 C++17、#include "Museum.h" 和 namespace museum。
接口是 Scene buildScene()。返回 Scene，填充 triangles 和 light，不要另写 main()。

第一步让一个模型可见。保留示例壁画和测试边，先查找青铜鼎 OBJ。
按面保存各角点的位置、UV、法线索引，再生成带材质编号的 Triangle。
使用相对路径，说明资源放在哪里。没有青铜鼎时先用最小 OBJ 测试输入验证加载，
报告缺少的资源，不要把测试模型当作正式展品。不要把本机绝对路径写进代码。

之后接入陶罐 A、玉器 B。用自编 CPU Bézier 曲面采样生成瓷瓶和展台曲面，
调节两个参数方向的细分数，比较轮廓及三角形数量。与毛子荐确认相机、壁画边与材质编号，
与周仕晨确认古镜、陶罐和玉器的位置及物体编号。物体编号和材质编号用途不同。
若动态调节或共享数据需改公共接口，先列出需要协调的字段和调用点，不直接改组员文件。

用 mzj/Museum.sln 的 Release x64 验证，报告实际加载路径、面数、三角形数和观察方法。
不能运行时注明未验证。列出改动，用中文解释数据如何从 OBJ 变成屏幕上的三角形。
标注负责人，不改 demo 或公共工程，不自动提交或推送。
```

### 谢润鑫

**光照、深度和阴影**　[示例 Lighting.cpp](demo/Lighting.cpp) → `xrx/Lighting.cpp`

```text
我是谢润鑫，负责 606 组古文物数字展厅的光照、深度和阴影。请先读 mzj/README.md、
mzj/shared/Museum.h、mzj/Museum.vcxproj、mzj/Raster.cpp、mzj/app/Main.cpp、
mzj/Shadow.cpp、mzj/demo/Lighting.cpp，再检查 xrx/ 的已有实现和未提交改动。只做我的模块。

只在 xrx/ 内开发。若 xrx/Lighting.cpp 不存在，从 mzj/demo/Lighting.cpp 复制后再改。
若已存在，保留现有成果。使用 C++17、#include "Museum.h" 和 namespace museum。
接口是 Vec3 shade(const Frame& frame, const Fragment& pixel)。
读取 frame.scene.pointLight().position、frame.scene.materialFor(pixel.material)、
pixel.world、pixel.normal 和 pixel.albedo。先把写死的 0.35、0.65 改成材质 ka、kd。
返回线性 RGB 的环境光与漫反射之和。示例见 mzj/demo/Lighting.cpp。
公共代码在 Raster.cpp 里处理高光、灯色、强度、贴图和阴影，这里不要再乘一次。

先读“实验二和光照接口”。检查三种模式调用 shade 的位置、法线来源和插值方法。
用 F 切换模式，用 2 复位后按 B，只改变挡光台位置。按 D 检查光源深度图。
核对 shadowMap.version 和 sampleShadow 的遮挡判定。若需调整阴影算法，
先与毛子荐协调 Shadow.cpp 的维护分工，避免在 shade 里重复创建深度图。

用 mzj/Museum.sln 的 Release x64 验证。实验二固定相机、灯和接影面，只移挡光物。
记录同一可见点 P 的相机深度、纹理采样值、光源空间深度、阴影图深度、偏移量与判定。
列出实测结果和未验证项，用中文说明哪次比较决定遮挡。标注负责人，不另写 main()，
不改 demo、公共工程或组员文件，不自动提交或推送。
```

### 周仕晨

**同机位 CPU 光追与镜面反射**　[示例 RayTrace.cpp](demo/RayTrace.cpp) → `chaos/RayTrace.cpp`

```text
我是周仕晨，负责 606 组古文物数字展厅的 CPU 光线追踪和镜面反射。请先读
mzj/README.md、mzj/shared/Museum.h、mzj/Museum.vcxproj、mzj/app/Main.cpp、
mzj/Camera.cpp、mzj/Raster.cpp、mzj/demo/RayTrace.cpp，再检查 chaos/ 的已有实现和未提交改动。

只在 chaos/ 内开发。若 chaos/RayTrace.cpp 不存在，从 mzj/demo/RayTrace.cpp 复制后再改。
若已存在，保留现有成果。使用 C++17、#include "Museum.h" 和 namespace museum。
接口是 bool trace(const Frame& frame, bool oneBounce, Pixels& result)。
使用传入的 frame.camera 和 frame.scene，不另建相机或场景，不另写 main()。

第一步按像素中心发出主射线，复用相机朝向、视角、宽高比和近远裁剪范围，
求最近有效三角形交点。先用黑白图验证轮廓，对齐同机位的交互画面。
result 需要 W * H 个像素，按行存储，左上角为原点，格式 0x00RRGGBB。
成功写完后返回 true。不要修改输入帧，也不要用写死的图像假装完成光追。

接着计算直接光与阴影。R 对应 oneBounce=false，T 对应 true，只额外反射一次。
先固定场景比较 R/T。再保持反射开启，仅移开较近的陶罐 A，检查同一条反射射线
是否命中视野外的玉器 B。记录镜面点、法线、反射方向、最近物体编号、参数 t 和线性 RGB。
Triangle.objectId 缺省为 -1。与杨鑫杰、毛子荐约定实际编号、镜面材质和移开陶罐的方式。

用 mzj/Museum.sln 的 Release x64 验证，报告实际测试、未实现项和复跑步骤。
用中文解释如何选择最近交点和终止反射。标注负责人，不改 demo、公共工程或组员文件，
不自动提交或推送。
```

## 联调前先确认

- **打开工程**　先保存个人改动，从更新后的 `main` 新建个人分支。只克隆一次小组仓库，四人都打开 `mzj/Museum.sln`。首次加文件后重开解决方案，选择“生成 → 重新生成解决方案”，检查实际编译的是自己的文件。
- **保持一致**　坐标约定为 X 向右、Y 向上、Z 向前，UV 原点在左上。`Frame` 保存相机、场景、着色模式和阴影图。`Triangle.material` 是材质编号，`objectId` 默认 -1，表示尚未分配物体编号。新增接口、额外的 `.cpp`、按键或资源路径先与毛子荐协调。
- **验收与提交**　代码中标明负责人。先按实验模板写预测，再保存真实截图与日志。个人初答、小考和现场抽问时关闭 AI。每人只暂存自己的源码和必要资源，检查差异后用个人账号提交、推送并向 `main` 发起合并请求。

## 编译与运行

在 Visual Studio 中打开 `mzj/Museum.sln`，选 Release 和 x64，按 Ctrl+F5。需安装“使用 C++ 的桌面开发”和 Windows SDK。工程按 VS 2026 的 v145 工具集配置，也为 VS 2022 预留 v143。窗口只用 Windows GDI 输出像素。

## 从实验一开始

点击图形窗口。按 1 恢复第一个观察点，按 W 沿视线前进一个单位。切回控制台看 A、B、Q 的位置和 UV。按 S 退回。0 回入口，空格播放或暂停，1、2、3 跳到观察点，M 隐藏或显示小地图，Esc 退出。按 R 或 T 调用光追接口，演示版会提示尚未接入。

毛子荐负责的练习模块按以下顺序阅读。

1. Camera.cpp 的 cameraAt 把路线参数变成相机。toView 把世界坐标变到观察空间。drawMap 绘制路线与位置。
2. ClipTexture.cpp 的 clipTriangle 先按近平面，再按其余五个平面裁剪。interpolate 对位置、UV、法线使用同一个 t。可以在这里设断点。
3. Raster.cpp 在裁剪前准备面或顶点光照。裁剪后重新分成三角形，投影、剔除背面、测试深度并校正 UV。Phong 在这里逐像素调用 shade。
4. app/Main.cpp 只保留一个 main。它处理按键，并将同一帧的相机和场景交给交互绘制或光追。

练习预测可用公式 t = (nearZ - zA) / (zB - zA)。分别计算未移动、前进一步后的位置。先自己判断是否跨越，再运行核对。命令行运行 Museum.exe --check 可以检查内置演示输入，在当前工作目录生成或覆盖 before.ppm 和 after.ppm。该检查只适用于演示数据。

## 实验二和光照接口

**先试一次**　点击图形窗口，按 `2`。看地面上黄色短线围住的 P 和控制台的 `occluded`。只按一次 `B`，观察 P 是否变亮、日志是否变成 `lit`。按 `M` 可隐藏标记和小地图。标记不覆盖 P 的中心像素。

| 操作 | 应该看到的变化 | 阴影图版本 |
|---|---|---|
| `2` | 相机回到 (4, 0, 0)，灯和挡光台回到启动位置，关闭深度图 | 灯或挡光台复位时更新 |
| `B` | 仅将材质 8 的挡光台沿 X 右移约 2.077，默认中心从 3.423 到 5.5，再按复位 | 每次移动加 1 |
| `F` | 默认 Phong，依次切换到 Flat、Gouraud、Phong | 不变 |
| `D` | 查看或关闭光源深度图，近亮远暗，空白深度为黑色 | 不变 |
| 方向键 | 左右沿 X、上下沿 Y 移灯，每次 0.5 | 每次移动加 1 |
| `W` / `S`、空格 | 移动相机或漫游 | 不变 |

**复现实验**　使用默认场景参数。先在 VS 生成 Release x64，再从仓库根目录的 PowerShell 运行以下命令。

```powershell
Set-Location .\mzj
.\build\Release\Museum.exe --check-shadow
```

[自检代码](app/ShadowCheck.cpp) 会在当前目录生成或覆盖 6 张 `exp2-模式-before/after.ppm` 和 2 张 `shadow-before/after.ppm`。自检不画小地图和黄色标记。它核对 P 在两次都对相机可见、相机深度和纹理采样不变、遮挡由有变无，再独立检查移灯、切换模式和重新加载场景。若用环境变量改变了初始位置，先恢复默认参数再运行。

**怎样读日志**　P = (4, -1, 6)。相机深度 `cameraDepth` 用于判断谁在相机前面。程序还在 P 精确投影处采样，核对最近表面的深度是否与 P 一致。灯光比较只用 `lightDepth > shadowDepth + bias`。默认灯在 (1.5, 2.4, 0.8)，偏移为 0.05。P 的光源深度约为 6.697，挡光台移开前阴影图深度约为 4.776，移开后约为 6.675。后者加上偏移后已超过 P 的光源深度，直射光恢复。

### 谢润鑫如何接入

- [Museum.h](shared/Museum.h) 中，`frame.scene.pointLight()` 返回灯的位置、颜色、强度。为兼容原有场景，写入仍用 `scene.light`、`lightColor`、`lightIntensity`。材质表为 `scene.materials[0..8]`，通过 `materialFor(id)` 读取 `ka, kd, ks, shininess`。
- [Raster.cpp](Raster.cpp) 的 `prepareLighting()` 在原始三角形中心用面法线算一次 Flat，或在三个顶点用各自法线算 Gouraud。两者给 `shade()` 传白色 albedo，逐像素贴图。裁剪交点按同一 t 插值顶点光照，投影后用 1/z 校正权重。Phong 在 `fragmentColor()` 中归一化插值法线，传入真实纹理颜色。
- 三种模式共用 `shade(frame, pixel)`。它返回 `pixel.albedo * (ka + kd * max(0, N·L))`。高光用 ks 和 shininess 计算，单独插值，避免被纹理染色。公共代码保留环境光，只对漫反射和高光应用灯色、强度与遮挡。旧版 `xrx/Lighting.cpp` 中的 0.35 和 0.65 只匹配默认材质，使用不同材质前需改读 ka 和 kd。
- [Shadow.cpp](Shadow.cpp) 中的 `updateShadowMap(frame)` 每帧调用一次。用 `frame.setScene(buildScene())` 更换场景，用 `moveLight` 和 `moveBlocker` 移动灯和挡光台。若自行原地修改顶点，也要设 `frame.shadowDirty = true`。仅改相机、灯色、强度或模式均复用原图。重建才递增 `version` 并记录单调时钟毫秒值 `updateTimeMs`。
- `frame.shadowMap.lightCamera` 为朝向 P 的单张透视投影，512 × 512，宽高比 1，垂直视角 90°，近远平面为 0.1 和 30。使用光源观察空间的正向 z，空深度为正无穷。`sampleShadow(frame.shadowMap, world)` 返回图内标志、像素坐标、两种光源深度和遮挡判定。图外按无遮挡处理，当前只覆盖这一个方向。

## 合并各自模块

共同声明放在 shared/Museum.h。工程已按下表路径配置。三个 demo 文件都是接口示例，不能当作组员已完成的代码。首次接入时复制对应示例，已有文件就在原文件上继续，保留函数签名、namespace museum 和 #include "Museum.h"。路径从仓库根目录算起。

| 计划模块 | 建议文件 | 替换的演示文件 | 需要实现的接口 |
|---|---|---|---|
| 杨鑫杰 · 展厅、OBJ、曲面 | yxj/Scene.cpp | mzj/demo/Scene.cpp | buildScene() 返回同一场景的三角形和灯光 |
| 毛子荐 · 漫游、裁剪、纹理 | mzj/Camera.cpp、ClipTexture.cpp、Raster.cpp | 已接入练习版本 | cameraAt、clipTriangle、texture、rasterize |
| 谢润鑫 · 光照、深度、阴影 | xrx/Lighting.cpp | mzj/demo/Lighting.cpp | shade(frame, pixel) 返回环境光与漫反射的线性 RGB |
| 周仕晨 · CPU 光追 | chaos/RayTrace.cpp | mzj/demo/RayTrace.cpp | trace(frame, oneBounce, result) 填入 W×H 个像素并返回 true |

拉取其他人的文件后，关闭并重开解决方案，选“生成 → 重新生成解决方案”。工程通过文件是否存在来选择实现，同名的演示版就不再编译。只适用于表中的三个约定文件，新增其他 .cpp 需要统一加入工程。不要复制整套项目，不要另写 main。组内若改目录名，一起调整 Museum.vcxproj 的条件。

## 从演示工程到最终验收

- 演示版是三块展板、地面与程序图案。需要加入三个 OBJ、可调采样的自由曲面、至少两张图片纹理及移动物体。OBJ 需保留面与角点属性，再生成渲染用三角形。
- 路线、朝向和小地图要按最终展厅调整。测试边目前取第一个三角形的 AB，联调时要按模型和边编号选择真实壁画。
- 相机深度缓冲由 Raster.cpp 维护，光源深度保存在 Frame.shadowMap。使用最终模型和材质重新验证三种模式和 P 的遮挡对比。
- 演示版光追是空接口。需补主射线、最近交点、直接光照与阴影、一次镜面反射开关，并核对同一帧的投影。
- 最终要有三个实验的运行前预测、前后图像、数值日志与复验记录，并更新运行说明。每个人在实际负责的代码中写明负责人，现场需能独立解释和重写。
