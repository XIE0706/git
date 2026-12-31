# 杨鑫杰 · 场景 / OBJ / CPU Bézier 曲面模块说明（yxj/）

> 负责人：杨鑫杰（606 组《古文物数字展厅》）
> 唯一对外入口：`museum::Scene buildScene()`（实现于 `yxj/Scene.cpp`，不含 `main()`）。
> 未修改 `mzj/` 下任何公共文件；改动只在本目录。

## 1. 文件清单与资源位置

| 文件 | 说明 |
|---|---|
| `yxj/models/bronze_ding.obj` | 正式展品 OBJ 1：青铜鼎（三足双耳，5914 个三角面） |
| `yxj/models/pottery_jar_a.obj` | 正式展品 OBJ 2：陶罐 A（5256 个三角面，实验三较近反射目标） |
| `yxj/models/jade_bi.obj` | 正式展品 OBJ 3：玉器 B（立式玉璧 + 底座，1440 个三角面，实验三视野外较远反射目标） |
| `yxj/tools/generate_models.py` | 上述 3 个自建 OBJ 的离线生成脚本（仅制作资源用，运行时不依赖 Python） |
| `yxj/tools/testdata/minimal_formats.obj` | 极小 OBJ 测试输入（**仅用于解析自测，不是正式展品，不进入场景**） |
| `yxj/tools/obj_parser_selftest.cpp` | OBJ 解析 / 模型变换离线自测（不属于 `Museum.sln`） |
| `yxj/tools/scene_selftest.cpp` | 物体编号、细分参数、陶罐 A 平移、实验三反射几何的离线自测（不属于 `Museum.sln`，只做几何求交） |
| `yxj/.gitignore` | 忽略 `yxj/tools/build/` 等自测编译产物 |
| `yxj/README_yxj.md` | 本说明 |

> 仓库（`main` 分支）最初**没有任何 OBJ 模型资源**，也没有 `yxj/` 目录。  
> 因此这里用 `generate_models.py` 自建了 3 个可被外部 OBJ 直接替换的正式展品（带 `v/vt/vn`），
> 并另外保留了一个最小测试 OBJ 专门验证解析流程，**没有拿测试三角形冒充展品**。
> 若小组后续拿到扫描/下载的青铜鼎 OBJ，只需替换 `yxj/models/bronze_ding.obj`（保持同名或改 `Scene.cpp` 中文件名）。

资源路径全部为**相对路径**，`buildScene()` 只在以下 3 个前缀中依次查找（不使用本机绝对路径）：

1. `yxj/models/<文件名>` —— 当前目录 = 仓库根；
2. `../yxj/models/<文件名>` —— 当前目录 = `mzj/`（Visual Studio 调试默认工作目录）；
3. `../../yxj/models/<文件名>` —— 当前目录 = `mzj/build/Release/`。

## 2. 物体编号与材质编号对照（`objectId` ≠ `material` ≠ 三角形序号）

- **物体编号 objectId**：这是哪一件东西（光追报告“最近命中物体”、J 键移动陶罐、阴影排查都用它）。
- **材质编号 material**：表面怎么取色（`texture(material, uv)`、`shade()`；5 表示镜面）。
- **三角形序号**：`scene.triangles` 的数组下标，随细分数、OBJ 面数变化，**不能当作物体编号**。

| 名称 | 物体编号 | 材质编号 | 生成方式 | 默认三角形数 | 瓷瓶/展台 6×4 时 |
|---|---:|---:|---|---:|---:|
| 陶罐 A | **101** | 4 | OBJ `pottery_jar_a.obj` | 5256 | 5256 |
| 玉器 B | **102** | 2 | OBJ `jade_bi.obj` | 1440 | 1440 |
| 古镜镜面 | **103** | 5 | 圆盘 48 扇 | 48 | 48 |
| B 区挡光台 | **104** | 8 | 盒子 6 面 | 12 | 12 |
| 青铜鼎 | 105 | 1 | OBJ `bronze_ding.obj` | 5914 | 5914 |
| 瓷瓶（曲面 + 瓶口封盖） | 106 | 6 | Bézier 12 片 + 圆盘 28 扇 | 3868 | 604 |
| 青铜鼎展台（侧面 + 顶盖） | 201 | 7 | Bézier 8 片 + 圆盘 32 扇 | 1152 | 416 |
| 瓷瓶展台（侧面 + 顶盖） | 202 | 7 | 同上 | 1152 | 416 |
| 古镜展台（侧面 + 顶盖） | 203 | 7 | 同上 | 1152 | 416 |
| A 区壁画（第 1、2 个三角形） | 301 | 0 | 四边形 | 2 | 2 |
| 石砖地面 / 实验二接影面 | 302 | 3 | 四边形 | 2 | 2 |
| 后墙 | 303 | 3 | 四边形 | 2 | 2 |
| **合计** | 12 个 | | | **20000** | **14528** |

101–104 为全组约定；其余是本模块分配的稳定编号（1xx 展品、2xx 展台、3xx 建筑）。
共享材质 3（地面/后墙）和材质 7（三个展台）的物体靠物体编号区分。

**赋值方式**（`yxj/Scene.cpp` 的 `tagObject`）：生成每个物体之前记下 `first = scene.triangles.size()`，
生成该物体全部三角形（含封口、顶盖）后，把 `[first, 末尾)` 统一写成该物体的编号，并登记名称/材质/数量。
编号常量 `OID_*` 写死在生成代码处，与三角形位置、数量、细分数、OBJ 加载顺序无关；OBJ 加载失败时该物体登记 0 个三角形，
其他物体编号不变。OBJ 面的角点位置、UV、法线索引仍按原流程展开，赋号只改 `objectId`，不动几何。

**与公共头文件的兼容**：当前分支 `mzj/shared/Museum.h` 的 `Triangle` 只有 `a, b, c, material`，**没有 `objectId` 字段**。
`Scene.cpp` 用 C++17 `if constexpr` + 成员检测（`HasObjectId<Triangle>`）：
头文件有 `objectId` 时直接写入字段；没有时只写入 yxj 内部表 `lastObjectIds()`（仅供 yxj 自测读取，组员无法使用）。
合并含 `Triangle.objectId`（默认 -1）的新版 `main` 后无需改代码，重新生成即可写入字段。

| 材质编号 | 现有 `texture(material, uv)` 效果 |
|---:|---|
| 0 壁画 | 程序生成壁画纹样 |
| 1 青铜鼎 | 红金纹样（占位） |
| 2 玉器 | 金玉圆形纹样 |
| 3 地面与后墙 | 石砖纹样，`fract(24u)`、`fract(15v)` 重复采样 |
| 4 陶罐 / 5 古镜 / 6 瓷瓶 / 7 展台 / 8 挡光台 | 通用纹样（占位）；光追可用 5 识别镜面 |

## 3. 场景布局（世界坐标：X 右、Y 上、Z 前；地面 y = -1）

| 区域 | 对象 | 位置 / 参数 | 说明 |
|---|---|---|---|
| A 区 | 倾斜壁画（2 个三角形，**第 1、2 个**） | A(-1.1,0.5,1.5) B(1.1,0.5,3.5) C(1.1,-0.5,3.5) D(-1.1,-0.5,1.5)，UV A(0,0) B(1,0) C(1,1) D(0,1)，材质 0 | 与 `mzj/demo/Scene.cpp` 完全一致；AB 边保留给实验一（`--check` 已验证 t=0.25、Q UV=(0.25,0)） |
| 展厅 | 石砖地面（接影面）+ 后墙 | 地面 y=-1，x∈[-14,26]，z∈[-8,14]；后墙 z=13.5，y∈[-1,7]，材质 3 | 地面 UV u∈[0,1.4]、v∈[0,1]，砖纹连续 |
| 展品 | 青铜鼎 OBJ | 平移到 (-5.60, 0.225, 6.20)，材质 1 | 停靠点 1 时位于壁画左侧可见 |
| 展品 | 瓷瓶 Bézier 曲面 | 基准 (2.55, 0.155, 5.00)，缩放 1.25，材质 6 | 默认 nu=16（环向）× nv=10（母线） |
| 展品 | 展台 Bézier 曲面 ×3 | 鼎展台 (-5.60, 顶面 0.22, 6.20，高1.22)；瓶展台 (2.55, 0.15, 5.00，高1.15)；镜展台 (10.60, -0.32, 5.50，高0.68)，材质 7 | 默认 nu=14 × nv=5 |
| B 区 | 接影点 P | (4.00, -1.00, 6.00)，地面材质 3 | 对停靠点 2 (4,0,0) 可见 |
| B 区 | 挡光展台（可移动） | 中心 (3.42308, -0.40, 4.80)，半长 (0.35,0.60,0.30)，材质 8 | 默认正好挡在 灯(1.5,2.4,0.8)→P 连线上；横向移动由 `YXJ_BLOCKER_X` 控制 |
| C 区 | 古镜圆盘 | 中心 (10.60, 0.60, 5.50)，半径 0.90，法线 ≈ (0.257815, -0.182944, -0.948717)，材质 5，物体 103 | 法线取 (镜心→停靠点3) 与 (镜心→玉璧瞄准点) 的角平分线 |
| C 区 | 陶罐 A OBJ | 默认底座 (12.8908, -1, 3.97151)，材质 4，物体 101 | 位于镜心沿反射方向 s=2.8 处；`YXJ_JAR_A_OFFSET=1.8` 时底座 (14.6908, -1, 3.97151) |
| C 区 | 玉器 B OBJ | 底座 (14.00, -1.00, 2.80)，玉璧中心 (14.00, -0.20, 2.80)，反射瞄准点 (14.224, -0.20, 3.082)，材质 2 | 绕 Y 旋转使正面朝向古镜；停靠点 3 朝 +Z 时在直接视野外（水平角超视锥） |
| 光源 | `scene.light` | 默认 (1.50, 2.40, 0.80) | 暖色由 `shade()` 模块实现；位置可用 `YXJ_LIGHT_X/Y/Z` 调 |

注：玉璧有中孔（内半径 0.19），因此镜面反射必须瞄准**环面实体**（局部半径 0.36 的 `JADE_AIM`），瞄准圆心会从孔中穿过去打到地面。

## 4. 运行时参数（环境变量，全部可选，不改公共文件即可对比“改前/改后”）

| 环境变量 | 默认 | 含义 |
|---|---:|---|
| `YXJ_VASE_NU` | 16 | 瓷瓶环向（u）细分数，钳制到 [4,96] |
| `YXJ_VASE_NV` | 10 | 瓷瓶母线（v）细分数，钳制到 [2,64] |
| `YXJ_STAND_NU` | 14 | 展台环向细分数，钳制到 [4,64] |
| `YXJ_STAND_NV` | 5 | 展台母线细分数，钳制到 [2,32] |
| `YXJ_BLOCKER_X` | 3.42308 | 挡光展台中心的 X 坐标（绝对值） |
| `YXJ_JAR_A_OFFSET` | 0 | 陶罐 A 沿 +X 的移开量（0 = 复位在反射光路上） |
| `YXJ_LIGHT_X` / `YXJ_LIGHT_Y` / `YXJ_LIGHT_Z` | 1.5 / 2.4 / 0.8 | 点光源位置 |

PowerShell 示例（在仓库根目录；也可在 VS 的“项目属性 → 调试 → 环境”里逐行写 `YXJ_...=值`）：

```powershell
# 默认场景
.\mzj\build\Release\Museum.exe
# 实验二：只把挡光展台横移到 X=5.5（P 由遮挡变为灯光可达）
$env:YXJ_BLOCKER_X='5.5'; .\mzj\build\Release\Museum.exe; Remove-Item Env:YXJ_BLOCKER_X
# 实验三：只把陶罐 A 移开 1.8（反射射线由命中陶罐变为命中玉器 B）
$env:YXJ_JAR_A_OFFSET='1.8'; .\mzj\build\Release\Museum.exe; Remove-Item Env:YXJ_JAR_A_OFFSET
# 瓷瓶低细分（看轮廓棱角）与高细分（看平滑轮廓）
$env:YXJ_VASE_NU='6';  $env:YXJ_VASE_NV='4';  .\mzj\build\Release\Museum.exe
$env:YXJ_VASE_NU='32'; $env:YXJ_VASE_NV='24'; .\mzj\build\Release\Museum.exe
```

`buildScene()` 每次都会在控制台打印：每个 OBJ 的加载路径/面数/展开三角形数、Bézier 三角形数与细分数对比表、
B/C 区坐标、每个参数的“默认 → 实际（变化量）”、三角形总数与第 1 个三角形说明，便于直接截图写入实验报告。

## 5. 编译与验证记录

### 5.1 本轮记录（2026-12-31，分支 `yxj-scene` @ 74eabc3 + 未提交改动，VS 2026 / v145）

复跑步骤（仓库根目录 PowerShell）：

```powershell
# 1) 正式工程 Release x64
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' `
  mzj\Museum.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m /v:normal /nologo
# 2) 自检（在 mzj 目录；会覆盖 mzj/before.ppm、after.ppm，先另存旧文件）
cd mzj; .\build\Release\Museum.exe --check; cd ..
# 3) 两组细分 / 两种陶罐位置（每次独立启动，绝对值，不叠加）
cd mzj
$env:YXJ_VASE_NU='6'; $env:YXJ_VASE_NV='4'; $env:YXJ_STAND_NU='6'; $env:YXJ_STAND_NV='4'
.\build\Release\Museum.exe --check; Remove-Item Env:YXJ_VASE_NU,Env:YXJ_VASE_NV,Env:YXJ_STAND_NU,Env:YXJ_STAND_NV
$env:YXJ_JAR_A_OFFSET='0';   .\build\Release\Museum.exe --check
$env:YXJ_JAR_A_OFFSET='1.8'; .\build\Release\Museum.exe --check; Remove-Item Env:YXJ_JAR_A_OFFSET
cd ..
# 4) yxj 离线自测（VS x64 开发者命令行或先运行 vcvars64.bat）
mkdir yxj\tools\build -Force
cl /nologo /utf-8 /std:c++17 /EHsc /O2 /W4 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I mzj\shared /Fo:yxj\tools\build\ `
   /Fe:yxj\tools\build\scene_selftest.exe yxj\tools\scene_selftest.cpp mzj\Camera.cpp mzj\ClipTexture.cpp
.\yxj\tools\build\scene_selftest.exe
```

实测结果：

- MSBuild 实际编译 `app\Main.cpp Camera.cpp ClipTexture.cpp Raster.cpp ..\yxj\Scene.cpp ..\xrx\Lighting.cpp demo\RayTrace.cpp`，0 警告 0 错误。
  即场景用正式 `yxj/Scene.cpp`，光照用 `xrx/Lighting.cpp`，**光追仍是 `mzj/demo/RayTrace.cpp` 演示版**（分支里没有 `chaos/RayTrace.cpp`）。
- `--check`（工作目录 `mzj/`）：退出码 0，`PASS`；实际资源路径 `../yxj/models/bronze_ding.obj`、`../yxj/models/pottery_jar_a.obj`、`../yxj/models/jade_bi.obj`；
  实验一 `t=0.25  Q view=(-0.55, 0.5, 1)  UV=(0.25, 0)` 不变；物体表 12 个物体、总 20000、未赋号 0、重复 0、材质不一致 0。
- 6×4：总 14528，瓷瓶 106 由 3868 变 604，展台 201/202/203 各由 1152 变 416，其余物体数量和全部编号不变，未赋号 0，`--check` 仍 PASS。
- `YXJ_JAR_A_OFFSET=0 / 1.8`：陶罐 A 底座 (12.8908,-1,3.97151) → (14.6908,-1,3.97151)，两次 `--check` 均 PASS。
- `scene_selftest.exe`：ALL PASS（工作目录 = 仓库根，命中 `yxj/models/...`），详见第 8 节。
- `obj_parser_selftest.cpp`：重新编译运行，ALL PASS。

#### 基于远端最新 `main`（`19bb15d` 与 PR #6 `d97fc3e`）的独立联调实测

> 为保持本地 `yxj-scene` 分支干净（不改动 `yxj/` 外文件、不自动切分支或合并），在临时目录拉取 `XIE0706/git` 最新 `main` 并替换入本轮 `yxj/` 后完成完整联调编译与测试：

- **Release x64 编译**：实际编译 `Main.cpp ShadowCheck.cpp Jar.cpp Resources.cpp Camera.cpp ClipTexture.cpp Raster.cpp Shadow.cpp ..\yxj\Scene.cpp ..\xrx\Lighting.cpp ..\chaos\RayTrace.cpp`（全部正式模块），**0 错误、0 警告**。
- **真实 `Triangle.objectId` 写入**：运行日志输出 `Museum.h 的 Triangle.objectId 字段：存在，已写入字段`，默认 20000 个三角形（以及 6×4 的 14528 个三角形）均满足 **未赋号=0、重复编号=0、材质不一致=0**；用新版 `Museum.h` 编译运行 `scene_selftest.exe` 同样 **ALL PASS**。
- **`Museum.exe --check`**（`mzj/` 目录）：退出码 0，命中 `../yxj/models/*.obj` 与两张 PNG，输出 `PASS: mural clipping, UV and CPU pixel output.`。
- **`Museum.exe --check-assets`**（`mzj/` 目录）：退出码 0，`cranes.png`（2172×724）与 `limestone.png`（1254×1254）加载正常，输出 `PASS: two PNG textures, UV orientation, repeat and three exhibit materials.`。
- **`Museum.exe --check-jar`**（`mzj/` 目录）：退出码 0，直接按 `[J] objectId=101  triangles=5256` 识别陶罐 A 并在 `offsetX=1.8 / 0` 间切换，输出 `PASS: camera 3, jar only, exact restoration, light and shadow cache.`。
- **`Museum.exe --check-shadow`**（`mzj/` 目录）：退出码 0，`PASS: Flat/Gouraud/Phong, perspective, visibility, blocker, light and cache.`
  - PR #6（含 `limestone.png`）下：`before Phong` `texSample=(0.575101,0.510639,0.416244) lightDepth=6.69701 shadowDepth=4.77589 occluded linearRGB=(0.201285,0.178724,0.145686)`；`after Phong` `shadowDepth=6.67489 lit linearRGB=(0.391067,0.327012,0.241837)`。
- **正式光追 `chaos/RayTrace.cpp::trace()` 第三机位实测**（`19bb15d`，`cameraAt(3)`，默认 20000 三角形，复查像素 `(584, 182)`）：
  - 古镜、陶罐 A、玉器 B 在 `chaos/RayTrace.cpp` 单面求交（`det > 1e-8`）下均正常正面命中：
    `mirrorPoint=(10.60442, 0.59994, 5.50122)`，`normal=(0.25781, -0.18294, -0.94872)`，`reflectDir=(0.81848, -0.18053, -0.54543)`。
  - `YXJ_JAR_A_OFFSET=0`：`R`（`oneBounce=false`）耗时 101.2s，`pixel(584,182)=0x6c8680`；`T`（`oneBounce=true`）耗时 177.7s，`pixel(584,182)=0x76938d`，反射命中 `nearestTriangle=8037`、`nearestMaterial=4`、**`tri.objectId=101`（陶罐 A）**、`t=2.54138`、`reflectedRGB=(0.29954, 0.46083, 0.42243)`。
  - `YXJ_JAR_A_OFFSET=1.8`：`T`（`oneBounce=true`）耗时 180.2s，`pixel(584,182)=0x77938d`，反射命中 `nearestTriangle=11176`、`nearestMaterial=2`、**`tri.objectId=102`（玉器 B）**、`t=4.38773`、`reflectedRGB=(0.30036, 0.46209, 0.42358)`。
  - 联调发现的跨模块待完善项已整理进第 9 节（材质 4 与 2 同色导致反射颜色几乎无差异、镜面材质 5 的反射率仍为占位 0.12、`ReflectionLog` 尚未记录 `objectId`、暴力求交耗时约 2–3 分钟/帧）。

### 5.2 上一轮记录（2026-12-24，仅供参考，部分坐标已过期，以 5.1 和第 8 节为准）

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' `
  repo\mzj\Museum.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
```

- 重新生成结果：`Scene.cpp`（`..\yxj\Scene.cpp`）参与编译，0 错误、0 警告，生成 `mzj/build/Release/Museum.exe`。
  注意本工程按文件是否存在选中 `..\yxj\Scene.cpp`；在 VS 里首次新增文件后需重开 `Museum.sln` 并执行“生成 → 重新生成解决方案”。
- `cd mzj; .\build\Release\Museum.exe --check`（工作目录 = `mzj/`，实际命中 `../yxj/models/...`）：
  - 退出码 0，输出 `PASS: demo clipping, UV and CPU pixel output.`；
  - 第 1 个三角形仍是壁画 ABC；停靠点 1 前进一步后 `t=0.25`，`Q view=(-0.55, 0.5, 1)  UV=(0.25, 0)`；
  - 三模型加载日志：青铜鼎 v=17742 vt=17742 vn=17742 面=5914 → 5914 三角形；陶罐 A v=15768 面=5256 → 5256；玉器 B v=4320 面=1440 → 1440；缺省 UV/缺失法线兜底角点均为 0。
- 离线 `obj_parser_selftest.cpp`（用 `yxj/tools/testdata/minimal_formats.obj`）：15 项断言 **ALL PASS**，覆盖 `v/vt/vn`、`v/vt`、`v//vn`、`v`、四边形三角化、负索引、越界索引拒绝、缺 UV 记 0、缺法线按面积加权平滑法线兜底、法线归一化、非均匀缩放法线逆转置。
- 使用公共 `cameraAt / clipTriangle / rasterize / drawMap`（`mzj/Raster.cpp` 等）与 `xrx/Lighting.cpp` 做的离屏预览（临时工具，不在仓库内）确认：停靠点 1 可见青铜鼎、壁画、瓷瓶、挡光展台；停靠点 2 可见瓷瓶、挡光展台与接影点 P 附近地面；停靠点 3 可见古镜，陶罐 A 与玉器 B 不在直接视野内；`YXJ_VASE_NU=6, NV=4` 时瓷瓶肩部出现可见折线轮廓，`32×24` 时轮廓平滑。
- 用临时几何求交程序（Möller–Trumbore，对 `buildScene()` 的三角形求交，不是正式光追）验证实验二/三几何关系：
  - 默认：镜心最近命中 `material=5` t=6.1131；反射射线最近命中 `material=4`（陶罐 A）t=2.54491，点 (12.6821, 0.14037, 4.11075)；
  - `YXJ_BLOCKER_X=5.5`：P→灯 方向在 |P-L|=6.69701 内**无遮挡**；相机停靠点 2→P 最近命中地面 t=6.08276（P 仍可见）；反射结果不变；
  - `YXJ_JAR_A_OFFSET=1.8`：反射射线最近命中 `material=2`（玉器 B）t=4.39115，点 (14.1927, -0.193074, 3.1029)；P 的遮挡关系不变。

**未验证项（如实标注）**：没有自动化方式实际打开 GDI 窗口并用键盘漫游，因此“窗口实际显示/按键交互”只通过 `--check` 与同源光栅化离屏预览验证，未做真人上机录屏；`xrx/Lighting.cpp` 仍是演示光照（无 Flat/Gouraud/Phong、无阴影），`chaos/RayTrace.cpp` 仍是 `return false`，所以按 `R/T` 光追、阴影图、真正的镜面渲染画面均**未接入、未验证**；材质 4–8 暂无真实贴图，仍是 `texture()` 的占位程序纹样。

## 6. 瓷瓶 Bézier 细分数对比（来自 `buildScene()` 实际日志）

| nu × nv（环向×母线） | 曲面片数 | 三角形数 | 采样顶点最大半径 rMax | y 范围 |
|---|---:|---:|---:|---|
| 6 × 4 | 12 | 576 | 0.470119 | [0, 1.44] |
| 8 × 6 | 12 | 1152 | 0.470122 | [0, 1.44] |
| 12 × 8 | 12 | 2304 | 0.472798 | [0, 1.44] |
| 16 × 10（默认） | 12 | 3840 | 0.474677 | [0, 1.44] |
| 24 × 16 | 12 | 9216 | 0.475327 | [0, 1.44] |
| 32 × 24 | 12 | 18432 | 0.475297 | [0, 1.44] |

说明：细分越密，三角形数按 `12 × nu × nv × 2` 线性增长；采样点越贴近真实曲线轮廓，rMax 单调收敛（0.4701 → 0.4753 后趋于稳定）。低细分时轮廓能看出折线感，尤其瓶肩与束颈处；高细分轮廓平滑但三角形数量大幅上升。展台每个默认 `nu=14, nv=5` → `8 × 14 × 5 × 2 = 1120` 个三角形，3 个共 3360。

全场景默认三角形总数 = **20000**：OBJ 12610 + 瓷瓶 3840 + 展台 3360 + 封盖/顶盖圆盘 124 + 壁画 2 + 地面/后墙 4 + 挡光盒 12 + 古镜圆盘 48。

## 7. 需要与组员协调的事项（不直接替他们改文件）

> 本节第 1–5 条写于上一轮；本轮新增和更新的协调项见第 9 节。

### 与毛子荐（公共工程 / 相机 / 纹理 / 入口）
1. **相机与停靠点**：场景按现有 `cameraAt` 的 4 个停靠点 (-2,0,-3)、(0,0,0)、(4,0,0)、(8,0,0) 且均朝 +Z 摆放。若最终路线/朝向变化，请告知新的停靠点与朝向，我再移展品；尤其停靠点 3 的“面向古镜”目前是通过把古镜放在右侧可见处实现，并未让相机转向古镜。
2. **测试边 AB**：`triangles[0]` 仍是壁画 ABC、`triangles[1]` 是 ACD，AB 与 UV 与 demo 完全一致，`--check` 通过；如以后改为别的壁画边，请同步改 `logEdge` 与 `--check` 的期望（当前 `--check` 只适用于演示数据，但恰好仍通过）。
3. **材质编号**：请确认第 2 节 0–8 的分配。当前 `texture()` 只对 0–3 有专门纹样，4–8 落入通用纹样；需要为 1(青铜)、2(玉)、4(陶)、5(古镜)、6(瓷)、7(木台)、8(挡光台) 增加图片纹理或专门纹样。仓库里也没有真实纹理图片（PBL 要求至少两张），建议在 `yxj/textures/` 放图并由 `ClipTexture.cpp` 解码，或告知你们已有的图片路径。
4. **动态按键**：`Main.cpp` 现在没有调节细分数/移动挡光展台/移开陶罐的键。我暂用环境变量实现可调（不改公共文件）；若要做成现场按键，请在 `Main.cpp::pressKey` 增加键位（例如 `[ ]` 调 `YXJ` 细分数、`B` 切换挡光台、`J` 移开/复位陶罐）并在每次变化后重新 `frame.scene = buildScene()`。也可以把 `SceneConfig` 提升到 `Museum.h` 或增加 `Scene buildScene(const SceneConfig&)` 重载，但需小组统一。
5. **公共头文件缺字段**：`Scene::light` 只有位置，没有颜色/强度/阴影开关 → 暖色点和可调光源颜色需在 `Museum.h` 增加 `lightColor/lightIntensity`；`Triangle` 没有物体编号与镜面标记 → 见下。
6. **工作目录**：`Museum.vcxproj` 未设置调试工作目录，VS 默认多为 `$(ProjectDir)`（即 `mzj/`），我已做相对路径回退；若发布时从其他目录运行，请确认 3 个回退前缀之一命中。

### 与谢润鑫（光照 / 深度 / 阴影）
1. **实验二固定量**：接影点 `P=(4,-1,6)`（地面砖材质 3），灯默认 `(1.5,2.4,0.8)`，挡光展台中心 `(3.42308,-0.40,4.80)`、半长 `(0.35,0.60,0.30)`。默认 P 在阴影中；`YXJ_BLOCKER_X=5.5` 时 P 在光下且仍对相机可见。
2. **接口需求**：挡光物/灯移动后需要重算光源深度图并重新调用 `shade()`；目前 `Scene` 不向 `shade` 暴露阴影图/光源矩阵，需在 `Museum.h` 的 `Frame` 或 `Scene` 增加 `shadowMap`、`lightViewProj` 或回调，由毛子荐在 `Raster.cpp` 每帧刷新时调用。
3. **物体编号**：阴影遮挡判定时仅凭 `material` 无法区分同一材质的多个展台（3 个展台都是 7），建议增加 `Triangle.objectId`（或 `Scene` 维护 `objectId/material` 映射）。我可以配合给出每个物体的编号方案，但需要先改公共头。
4. **暖色**：`shade()` 里请把默认光源视为暖色（如色温 ~3000K，RGB 约 (1.0, 0.78, 0.55)），并考虑 `material==5` 古镜的镜面高光（可选）。

### 与周仕晨（CPU 光追 / 一次镜面反射）
1. **物体编号与镜面材质**：`Triangle.material==5` 是古镜镜面，可据此判断镜面；但 `material` 不是物体编号——陶罐/玉器/鼎/瓶/展台/地面需要稳定 `objectId` 才能输出“最近命中物体编号”。建议在 `Museum.h` 增加 `int objectId;`，并在 `Scene.cpp` 中按表赋号（我可提供映射，不改公共头前无法写入 `Triangle`）。
2. **C 区关键数据**（默认）：相机停靠点 3 `E=(8,0,0)` 朝 +Z；古镜中心 `(10.6,0.6,5.5)`，法线 `(0.218925,-0.177360,-0.959487)`，半径 0.9；陶罐 A 底座 `(12.7564,-1,3.78756)`；玉器 B 玉璧中心 `(14.0,-0.2,2.8)`，反射瞄准点 `(14.224,-0.2,3.082)`。
3. **验证结果**（供对照）：主射线 E→镜心命中材质 5，t=6.1131；反射方向 `(0.770143,-0.181206,-0.611591)`；默认命中陶罐 A（材质 4）t=2.54491；`YXJ_JAR_A_OFFSET=1.8` 后命中玉器 B（材质 2）t=4.39115。玉器有中孔，瞄准点必须在环面上（见上）。
4. **反射数值稳健性**：镜面为单面圆盘（法线由 `mirrorNormal()` 给出），光追求交时古镜可按双侧三角形处理；反射射线起点请加 epsilon（或在求最近交点时跳过刚命中的镜面三角形），否则可能自交。
5. **动态移开**：周仕晨若需要按键移开/复位陶罐，请与毛子荐协调 `Main.cpp` 键位；我这边已支持启动时通过 `YXJ_JAR_A_OFFSET` 改变场景几何（重新 `buildScene()` 即可切换）。

## 8. 实验三几何复查数据（2026-12-31 `scene_selftest.exe` 实测）

条件：相机 `cameraAt(3)`，eye (8,0,0)，forward (0,0,1)，W=800、H=450、垂直视角 60°。镜面和玉器固定，**只把 `YXJ_JAR_A_OFFSET` 从 0 改为 1.8**。

- 两次场景三角形总数相同。陶罐 A（101）全部 5256 个三角形的每个顶点都平移了 (+1.8, 0, 0)，法线和 UV 不变。其余 11 个物体和灯逐顶点**完全相同**。
- 玉器 B（102）的全部三角形经 `clipTriangle(cameraAt(3), tri)` 裁剪后均为空，说明它在直接视野外。陶罐 A 在两种位置下也都不在直接视野内。
- **推荐复查像素 (x=584, y=182)**：取像素中心 (584.5, 182.5)，原点在左上角，镜心投影约为 (584.23, 182.49)。
  - 主射线方向 (0.425833, 0.0980916, 0.899469)，命中古镜（103），镜面点 (10.6044, 0.599935, 5.50122)，t=6.11607。
  - 镜面法线（迎光侧）为 (0.257814, -0.182948, -0.948716)，反射方向为 (0.818484, -0.180538, -0.545426)。
  - offset=0 时，反射射线最近命中 **objectId=101（陶罐 A，材质 4）**，t=2.54208，交点 (12.6851, 0.140974, 4.11461)。
  - offset=1.8 时，同一条反射射线最近命中 **objectId=102（玉器 B，材质 2）**，t=4.38846，交点 (14.1963, -0.192369, 3.10754)。
  - 该镜面三角形的屏幕有向面积为 +411.9，`Raster.cpp` 会把它当作正面绘制，不会剔除。
- 扫描古镜附近 141×141 像素，其中 10824 个像素的主射线命中古镜。反射命中组合（offset0 → offset1.8，格式为“物体编号 → 物体编号: 像素数”）如下：101→102: 1109，101→302: 1754，302→101: 1262，102→102: 752，101→101: 63，203→203: 534，302→302: 3085，-1→-1: 2265。
  说明“陶罐 A → 玉器 B”只在镜面的一部分区域成立。复查时请使用上面的推荐像素，或使用镜心附近的像素。
- 求交方法：双面 Möller–Trumbore，反射起点沿法线偏移 1e-4，并跳过刚命中的镜面三角形。**这只是几何验证，没有经过 `chaos/RayTrace.cpp` 的正式光追，也没有着色。**

## 9. 本轮需要组员配合的事项

### 分支现状（2026-12-31 检查）
- 本地分支 `yxj-scene` 位于 `74eabc3`（基于旧 `main` `07f50b1`），因本地 git 代理配置无法直接 `git fetch`；已通过 GitHub CLI 在临时目录拉取最新 `main`（`19bb15d`，包含 `6fbe6ec` 及其后更新）完成了全部正式模块（新版 `Museum.h`、`Shadow.cpp`、`xrx/Lighting.cpp`、`chaos/RayTrace.cpp`）的联合编译与实测，详见第 5.1 节。
- 后续只需在本地先合并最新 `main` 再提交/推送 `yxj/` 改动即可（`yxj/Scene.cpp` 会自动写入真实 `Triangle.objectId` 字段）。

### 毛子荐（Main.cpp / Jar.cpp / Resources.cpp / ClipTexture.cpp）
1. **已对齐并实测通过（PR #6 `d97fc3e`）**：`Jar.cpp` 已按 `objectId == 101` + `material == 4` + `YXJ_JAR_A_OFFSET`（0 / 1.8）接入 `J` 键且 `--check-jar` PASS；`Resources.cpp` 对材质 0（`cranes.png`）用 clamp、对材质 3（`limestone.png`）用 repeat（`uv.x*8, uv.y*6`）且 `--check-assets` PASS；`Raster.cpp` 和 `Shadow.cpp` 已保留 `tri.objectId`。
2. **`mzj/Shadow.cpp::moveBlocker`**：目前按 `tri.material != 8` 筛选挡光台，后续可按需改用 `tri.objectId != 104`。
3. **材质 4（陶罐 A）与材质 2（玉器 B）颜色区分（`mzj/ClipTexture.cpp::texture`）**：当前 `material==4` 和 `material==2` 都会落入末尾同一分支（青绿/金圆纹），实测光追反射从陶罐 A 切到玉器 B 时 `reflectedRGB` 几乎不变（`(0.300, 0.461, 0.422)` vs `(0.300, 0.462, 0.424)`），建议给材质 4（陶罐）配暖陶色、给材质 5（古镜）配金属底色。

### 谢润鑫（xrx/Lighting.cpp / 实验二）
- 实验二初值完全保持不变：`P=(4,-1,6)`（物体 302，材质 3），灯 `(1.5,2.4,0.8)`，挡光台（物体 104）中心 `(3.42308,-0.4,4.8)`。在最新 `main`（`19bb15d`）上与 `xrx/Lighting.cpp`、`mzj/Shadow.cpp` 联调运行 `--check-shadow` 已全部 **PASS**。
- 排查阴影时，可用 `tri.objectId` 区分同材质 3 的地面（302）/后墙（303）以及同材质 7 的三个展台（201/202/203）。

### 周仕晨（chaos/RayTrace.cpp / 实验三）
1. **读取并记录 `objectId`**：最新 `main` 的 `Hit` 和 `ReflectionLog` 目前只记录 `triangleIndex` 与 `material`，尚未读取 `tri.objectId`；接入后可直接输出 `101`（陶罐 A）/ `102`（玉器 B）/ `103`（古镜）。
2. **镜面反射率规则（`reflectivity`）**：当前仍是 demo 临时规则（材质 2 为 0.60、材质 1 为 0.35、其余含材质 5 仅为 0.12），导致古镜（材质 5）反光太弱，且非镜面也全部发射二次射线（单帧日志高达 341600 条）。建议将 `material == 5` 设为高反射率镜面，非镜面设为 0。
3. **直接光公式与性能**：`directLight` 目前仍使用硬编码 `0.35 + 0.65 * ndl`，可按 `xrx/README_谢润鑫.md` 对齐 `materialFor()` 与 `pointLight()`；另外当前 20000 三角形逐个暴力求交在 Release 下约需 101s（`R`）/ 178–180s（`T`），加按物体包围盒（AABB）或 BVH 剪枝可大幅加速现场演示。
4. **复查像素**：像素 `(584, 182)`（镜面点 `(10.60442, 0.59994, 5.50122)`）已在当前 `chaos/RayTrace.cpp` 上实测验证——`offset=0` 命中 `objectId=101`（`t=2.54138`），`offset=1.8` 命中 `objectId=102`（`t=4.38773`），单面正面求交完全通过。

### 仍未验证
- 图形窗口交互按键未做真人上机录屏。
- 本地 `yxj-scene` 分支尚未合并远端 `main`；合并后可在本地仓库目录内复跑 `--check`、`--check-assets`、`--check-shadow` 和 `--check-jar`。
