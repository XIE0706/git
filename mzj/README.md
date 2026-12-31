# 古文物数字展厅 · 606 组

在 Visual Studio 打开 `Museum.sln`，选择 **Release、x64**，生成解决方案，按 Ctrl+F5。需要“使用 C++ 的桌面开发”和 Windows SDK。工程使用 C++17，VS 2022 用 v143，VS 2026 用 v145。只有 [Main.cpp](app/Main.cpp) 定义 main()。Windows GDI 输出像素，WIC 解码 PNG。三维管线、滤波和光追在 CPU 上执行。

[图片资源](#图片资源) · [实验一](#实验一) · [实验二](#实验二) · [实验三](#实验三) · [模块对接](#模块对接) · [开发提示词](#开发提示词)

## 操作与输出

点击图形窗口再按键。控制台会输出图片与模型加载情况、相机裁剪结果或阴影数据。

| 按键 | 功能 |
|---|---|
| 空格、0、1、2、3 | 播放或暂停 Bézier 漫游，回入口或指定观察点 |
| W / S | 沿视线前进或后退 1 个单位 |
| M | 隐藏或显示地图与第二机位的 P 标记 |
| F | Phong → Flat → Gouraud → Phong |
| 方向键 | 沿 X、Y 移灯，每次 0.5 |
| 2、B、D | 回第二机位并复位灯和挡光台，移动或复位挡光台，查看或关闭光源深度图 |
| 3、J | 到古镜机位，切换陶罐 A 沿 X 的偏移 0 / 1.8 |
| R / T | 同机位直接光 / 直接光加一次反射 |
| Esc | 退出。已启动的光追需要计算完成后进程才能结束 |

三个实验均由本人先填写预测和依据，再运行，保存前后图和数值。若有差异，记录第一个异常量、解释及复验结果。下文为开发实测。个人初答和独立验收按课程要求关闭 AI。

**避免覆盖已有画面。** 命令行会在当前目录写 PPM，同名文件会覆盖。每次复跑先从仓库根目录打开 PowerShell，新建一个空的运行目录。后续示例在同一窗口继续执行。不要提交 build、.vs、个人配置或调试数据库。

```powershell
$exe = (Resolve-Path .\mzj\build\Release\Museum.exe).Path
$run = New-Item -ItemType Directory -Path (Join-Path .\mzj\build ("run-" + (Get-Date -Format yyyyMMdd-HHmmss-fff)))
Set-Location -LiteralPath $run.FullName
& $exe --check-assets
```

## 图片资源

毛子荐负责。两张图均为本项目使用 OpenAI 图像生成工具制作的原创资源，以独立 PNG 文件随工程提供，运行无需联网。

| 材质 | 仓库相对路径 | 尺寸 | 坐标约定 |
|---|---|---|---|
| 0 壁画 | [mzj/assets/textures/cranes.png](assets/textures/cranes.png) | 2172 × 724 | 青绿山水双鹤。左上角为原点，U 向右、V 向下，坐标限制在 [0,1] |
| 3 砖面 | [mzj/assets/textures/limestone.png](assets/textures/limestone.png) | 1254 × 1254 | 石灰岩砖。用 (8u,6v) 周期平铺，地面和后墙保留场景各自的 UV |

[texture()](ClipTexture.cpp) 为其他表面返回线性 RGB。材质 1 为带铜绿的青铜，2 为青玉，4 为暖红陶，5 为带金边的暗色镜面，6 为青花瓷，7 为木展台，8 为挡光台。光栅化和光追都使用这组底色。镜面反射强度由光追模块决定。`--check-assets` 会对比陶罐、玉器和镜面中心的底色。

[Resources.cpp](Resources.cpp) 从 exe 的生成目录定位到工程中的 assets/textures。三种启动目录已分别运行 `--check-assets`，两张图均显示实际宽高和 OK，三个 OBJ 均成功加载。建场景期间临时从 mzj 调用 `buildScene()`，模型路径统一为 `../yxj/models/`，结束后恢复原工作目录。

| 启动目录 | 控制台显示的图片路径前缀 |
|---|---|
| 仓库根 | `mzj/assets/textures/` |
| mzj | `assets/textures/` |
| mzj/build/Release | `../../assets/textures/` |

`loadTextures()` 初始化只读缓存，每张只解码一次。[ClipTexture.cpp](ClipTexture.cpp) 的 `texture(material, uv)` 同时供光栅化和光追使用。用与现有两个 pack() 互逆的近似 gamma 2 解码，归一化后平方，在线性空间双线性采样，输出时仅做一次平方根编码。砖面接缝处混合首尾像素。缺图会显示 FAILED 及路径，窗口用醒目品红色提示，命令行检查返回 7。

## 实验一

按 1 记录壁画 A、B，只按一次 W，再看 Q。模型、灯光、贴图固定。按 S 退回。

```powershell
& $exe --check | Tee-Object -FilePath .\clip.log
```

输出 `before.ppm` 和 `after.ppm`。场景前两个三角形为壁画。下表记录首个三角形上边 AB 的观察空间坐标。

| 状态 | A，UV (0,0) | B，UV (1,0) | 近平面 z=1 |
|---|---|---|---|
| 1 | (−1.1, 0.5, 1.5) | (1.1, 0.5, 3.5) | 整条边在可见侧 |
| 1 后按 W | (−1.1, 0.5, 0.5) | (1.1, 0.5, 2.5) | Q=(−0.55, 0.5, 1)，UV=(0.25,0) |

1. `clipTriangle()` 依次裁剪六个平面。穿越近平面时，`t=(nearZ−zA)/(zB−zA)=(1−0.5)/(2.5−0.5)=0.25`。在 `interpolate()` 中用同一 t 插值位置、UV、法线、顶点光照。Q 对应壁画顶边从左往右四分之一处。
2. 投影后由 [RasterTools.h](shared/RasterTools.h) 的 `weightsAt()` 求屏幕重心权重 λ，计算 `qᵢ=λᵢ/zᵢ`。归一化得到透视校正权重，`UV=Σ(qᵢ·UVᵢ)/Σqᵢ`，`z=1/Σqᵢ`。这样远处顶点对屏幕纹理插值的贡献按深度得到修正。

## 实验二

按 2 复位，观察黄色短线围住的地面点 P=(4,−1,6)。只按 B 一次，挡光台中心从默认 X≈3.423 移到 5.5。相机、灯、接影面固定。D 切换深度图，近亮远暗，空深度为黑色。F 的模式比较单独进行。

[moveBlocker()](Shadow.cpp) 在有编号的场景中仅移动 `objectId == 104` 且 `material == 8` 的三角形。仅当全场编号都是 -1 时，才按旧约定用材质 8 识别挡光台。移动成功后标记 `shadowDirty`。`--check-shadow` 还会验证同材质的其他物体、材质错误的 104 和部分未编号的三角形不会被误移。

```powershell
& $exe --check-shadow | Tee-Object -FilePath .\shadow.log
```

[ShadowCheck.cpp](app/ShadowCheck.cpp) 输出六张 `exp2-模式-before/after.ppm` 和两张 `shadow-before/after.ppm`。本次默认场景下 P 两次都对相机可见，cameraDepth=6，贴图采样均为 (0.575101, 0.510639, 0.416244)。光源深度为 6.69701，阴影图深度从 4.77589 变为 6.67489，版本从 1 变为 2。

相机深度只决定相机能看见什么。决定直射光贡献的是 `lightDepth > shadowDepth + 0.05`，移动前成立，移动后不成立。移动相机或切换着色时复用原图。移动灯或几何后更新一次。详见 [Shadow.cpp](Shadow.cpp)。

## 实验三

**第一组只切换反射。** 按 3，确认陶罐在原位。按 R，等标题提示计算完成后记录直接光画面。再按 T，记录一次反射画面。两次使用同一帧的相机、投影、几何与灯，调用 `trace(frame, oneBounce, result)`。计算期间主窗口仍可重绘，漫游与改变场景的按键暂停。

**第二组只移动陶罐。** 保留上一组的 T 画面。按 J 后显示光栅化预览，再按 T 获取移动后的反射图。再次 J、T 可复验。不要用原位 R 对比移动后 T，那会同时改变两个变量。

```powershell
# 默认环境，以下每条命令都是一个新进程
& $exe --check-jar | Tee-Object -FilePath .\jar.log
& $exe --trace-r | Tee-Object -FilePath .\R-base.log
& $exe --trace-t | Tee-Object -FilePath .\T-base.log
& $exe --trace-t --toggle-jar | Tee-Object -FilePath .\T-shift.log
```

三张图依次为 `trace-R-base.ppm`、`trace-T-base.ppm`、`trace-T-shift.ppm`，均使用 cameraAt(3)，800×450。`--toggle-jar` 与 J 使用同一开关。CPU 全帧光追较慢，等控制台输出计时和 PASS。`--check-jar` 仅快速复验移动、复位及缓存，不执行光追。

[Jar.cpp](app/Jar.cpp) 优先按 objectId=101 识别陶罐 A，核对材质 4。遇到尚未赋号的旧场景时，首次切换用另一个 X 偏移临时建参考场景，核对三角形顺序、材质和逐顶点位移。仅采纳确实沿 X 平移 1.8 的未赋号陶罐三角形。参考场景的 `[Scene]` 输出用于核对，当前帧以 `[J]` 为准。两套 X 坐标直接赋值，保持其他几何、灯和相机不变，置 `shadowDirty=true`。初始偏移 1.8 时首次 J 回到 0。其他自定义偏移保留，J 停用。核对失败则拒绝移动。

**环境变量复跑。** 也可在两个新进程之间只改偏移，避免同时按 J。请使用空输出目录。结束后恢复原值。

```powershell
$old = $env:YXJ_JAR_A_OFFSET
try {
    $env:YXJ_JAR_A_OFFSET = '0'
    & $exe --trace-t
    $env:YXJ_JAR_A_OFFSET = '1.8'
    & $exe --trace-t
} finally {
    $env:YXJ_JAR_A_OFFSET = $old
}
```

**第三机位复查。** 默认相机 (8,0,0)，灯 (1.5,2.4,0.8)。以图像左上角为原点，取古镜内像素 (584,182)。以下是本次复跑的 8 位屏幕 RGB。各行使用相同的新版材质，组员模块版本不同。

| 测试环境 | 原位 R | 原位 T | 移开陶罐后 T |
|---|---|---|---|
| 本地基于 `082ea43`，使用原光追和未编号场景 | (31,35,39) | (80,45,42) | (35,76,69) |
| 隔离联调，光照与光追取自 `1f3ddc9`，场景取自 PR #7 的 `0e359ed` | (31,35,37) | (198,81,53) | (53,177,144) |

隔离联调的两次 T 在该像素的反射方向均为 (0.818485,−0.180532,−0.545427)。原位最近命中陶罐 101（材质 4，t=2.541376），移开后命中玉器 102（材质 2，t=4.387728）。镜面接收点的最终线性 RGB 由 (0.602682,0.101181,0.043246) 变为 (0.043802,0.481688,0.318798)。

**保存反射日志。** `082ea43` 的光追只在内存保存反射明细。`1f3ddc9` 的光追在 T 模式下默认写入当前目录的 `chaos-reflection-log.csv`，同名文件会被覆盖。使用该版本和已赋号场景时，可在空输出目录按下面的方式分别保存，替代前面的两条 T 命令。按 `pixelX=584`、`pixelY=182` 筛选两份 CSV。`targetR/G/B` 为反射目标的颜色，`receiverR/G/B` 为镜面接收点的最终线性颜色。

```powershell
$oldCsv = $env:CHAOS_TRACE_CSV
try {
    $env:CHAOS_TRACE_CSV = 'T-base.csv'
    & $exe --trace-t | Tee-Object -FilePath .\T-base.log
    $env:CHAOS_TRACE_CSV = 'T-shift.csv'
    & $exe --trace-t --toggle-jar | Tee-Object -FilePath .\T-shift.log
} finally {
    $env:CHAOS_TRACE_CSV = $oldCsv
}
```

## 模块对接

- 毛子荐维护 [公共头文件](shared/Museum.h)、[相机](Camera.cpp)、裁剪、纹理、[光栅化](Raster.cpp)、阴影图、按键及工程。坐标系 X 右、Y 上、Z 前。
- 杨鑫杰的 [Scene.cpp](../yxj/Scene.cpp) 实现 `buildScene()`，返回三角形与光源。PR #7 的场景约定物体编号为 101 陶罐、102 玉器、103 古镜、104 挡光台。编号与三角形序号、材质号分开。
- 谢润鑫的 [Lighting.cpp](../xrx/Lighting.cpp) 实现 `shade(frame,pixel)`，返回线性环境光和漫反射。Flat 在面中心算一次，Gouraud 在顶点计算并做透视插值，两者先用白色 albedo 再乘纹理。Phong 在片元处传入实际纹理。公共 Raster.cpp 负责高光、灯色、强度和阴影。阴影图 512×512、垂直视角 90°、近远平面 0.1 和 30，朝向 P，图外按无遮挡处理。
- 周仕晨的 [RayTrace.cpp](../chaos/RayTrace.cpp) 实现 `trace(frame,oneBounce,result)`。光追模块负责求交、反射强度和反射日志。联调版的古镜材质 5 反射率为 0.85。
- [Museum.vcxproj](Museum.vcxproj) 按相对路径选择三个正式文件，仅当对应文件缺失时才使用 demo。首次同步后重新加载工程，检查编译清单包含 yxj、xrx、chaos 下的源文件。

## 开发提示词

打开整个仓库，先读本 README 和当前源码。开发时复制自己的一段，保留已有改动，只改自己的目录，列出实测结果和依赖项，不自动切分支、提交或推送。

### 杨鑫杰

```text
我是杨鑫杰。请只改 yxj/，核对 buildScene()、三个 OBJ 的面及角点、曲面细分和 UV。
给每个物体分配稳定 objectId，优先确认陶罐 101、玉器 102、古镜 103、挡光台 104。
保留实验一壁画的 AB 边及实验二接影点。确认 YXJ_JAR_A_OFFSET=1.8 时只平移陶罐。
用两组细分参数检查编号稳定性，给出同一反射方向在两种位置的命中结果。
```

### 谢润鑫

```text
我是谢润鑫。请只改 xrx/，核对材质系数、三种着色和公共 Raster.cpp 的分工。
shade 返回环境光加漫反射。不要重复贴图、编码、计算高光或创建阴影图。
用第二机位固定灯与 P，比较移动挡光台前后的相机深度、贴图、光源深度、深度图和版本。
把共用灯色、强度、材质和阴影的规则写给周仕晨，说明实测和未验证项。
```

### 周仕晨

```text
我是周仕晨。请只改 chaos/，沿用当前帧与 trace 的签名，按材质 5 识别古镜。
读取命中三角形的 objectId，按实验三约定导出两组反射日志，区分反射目标色和最终接收点色。
用同机位 R/T、同为 T 的陶罐移动前后分别验证。复用 texture 并与谢润鑫对齐光照参数。
优化光追时间，缓存加速结构时要考虑几何移动。说明前后耗时、复验步骤和待确认接口。
```
