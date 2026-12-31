# 谢润鑫 · 局部光照与实验二说明

负责人：谢润鑫（606 组《古文物数字展厅》）。

## 1. 模块边界

只在 `xrx/Lighting.cpp` 实现公共接口：

```cpp
Vec3 shade(const Frame&, const Fragment&);
```

输入来自 `Frame.scene` 和当前片元：灯位置、材质的 `ka/kd`、片元世界坐标、归一化前后的法线和纹理 albedo。输出是线性 RGB 的环境光 + 漫反射，不应用高光、灯色、强度、阴影、纹理采样或最终编码。

公式：

```text
N = normalize(pixel.normal)
L = normalize(light.position - pixel.world)
diffuse = max(0, dot(N, L))
linearRGB = pixel.albedo * (material.ka + material.kd * diffuse)
```

`pixel.normal` 或灯向量长度为零时，`safeUnit` 返回零向量，不会除零或放大无效法线。

## 2. 三种着色方式的计算位置

公共管线 `mzj/Raster.cpp` 已经负责并实际调用：

- `prepareLighting`：Flat 在三角形中心用三角形面法线计算一次；Gouraud 在三个顶点用顶点法线计算，并把结果保存在 `Vertex.lighting`。
- 裁剪与投影：顶点或裁剪点按同一参数插值；投影后使用 1/z 校正权重。
- `fragmentColor`：Gouraud 用透视校正权重插值顶点光照；Phong 在片元处归一化插值法线，再调用 `shade`。
- Flat 和 Gouraud 向 `shade` 提供白色 albedo，随后逐片元乘纹理；Phong 向 `shade` 提供纹理采样值。
- 高光、灯色、强度、阴影和最终 gamma 编码仍在 `Raster.cpp`。

因此三种模式共用同一套局部光照公式，差别只在计算位置、法线来源和插值方式。不要在 `shade` 中再次应用灯色、强度或阴影。

## 3. 给周仕晨的光照约定

光追若复用这套直接光，可按下列位置计算：

| 项目 | 计算位置 |
|---|---|
| 环境光 | `albedo * material.ka` |
| 漫反射 | `albedo * material.kd * max(0, N·L)` |
| 高光 | `material.ks * pow(max(0, R·V), material.shininess)`；当前光栅化只在有正向漫反射时计算 |
| 灯色与强度 | `light.color * light.intensity`；应用到漫反射和高光，不重复乘环境光 |
| 遮挡 | 光追用阴影射线；光栅化读同一张阴影图，判断 `lightDepth > shadowDepth + bias` |
| 观察方向 | `normalize(camera.eye - hit.world)`；镜面反射方向另用入射方向和法线 |

光栅化和光追应对同一输入得到同一直接光线性值（不含最后编码）。例如取材质 4（陶罐）或其他非默认材质，且灯色设为暖色：

```text
material = 4
ka = 例如 0.20
kd = 例如 0.55
albedo = (0.80, 0.50, 0.20)
lightColor = (1.00, 0.88, 0.70)
lightIntensity = 1.20
N·L = 0.50
```

局部光照的环境项应为：

```text
(0.80,0.50,0.20) * 0.20 = (0.160,0.100,0.040)
```

漫反射系数为：

```text
0.55 * 0.50 = 0.275
```

所以未乘灯色、强度的环境+漫反射线性项应为：

```text
(0.80,0.50,0.20) * (0.20 + 0.275)
= (0.380,0.2375,0.095)
```

若光源可达，公共管线再乘灯色和强度：

```text
(0.380,0.2375,0.095) * (1.00,0.88,0.70) * 1.20
≈ (0.456,0.2508,0.0798)
```

高光应单独用 `ks/shininess` 计算，不乘纹理 albedo；遮挡时保留环境光，漫反射和高光归零。周仕晨应复用这套公式，不应另写 0.35/0.65 默认常量。

## 4. 实验二复跑

在仓库根目录执行：

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe' `
  .\mzj\Museum.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m /v:minimal /nologo
Set-Location .\mzj
.\build\Release\Museum.exe --check
.\build\Release\Museum.exe --check-shadow
```

正式场景运行时，先按 `2` 固定相机、灯和接影点 P，再只按 `B` 移动挡光台。不要同时移动灯、相机或陶罐。若启动前通过环境变量改变了挡光台位置，先恢复默认值。

三种模式都复测；切换 `F` 或移动相机时阴影图版本和更新时间应不变，移动灯或挡光台后才更新。保存 `exp2-Flat-before/after.ppm`、`exp2-Gouraud-before/after.ppm`、`exp2-Phong-before/after.ppm`、`shadow-before/after.ppm`，不要把生成目录或 PPM 作为提交内容。

日志应记录：

```text
cameraVisible, cameraDepth, texSample, lightDepth,
shadowDepth, bias, mapXY, version, updateTimeMs,
遮挡判定, 最终线性 RGB
```

判定严格使用：

```text
lightDepth > shadowDepth + bias
```

其中 `bias` 为阴影图偏移，默认 0.05。

## 5. 深度语义与异常排查

- `cameraDepth` 是相机观察空间深度，用于相机深度缓冲和判断 P 是否被前方几何遮住，不是光源深度。
- `lightDepth` 是 P 在灯光观察空间中的深度，用于和阴影图比较。
- `shadowDepth` 是灯光阴影图在 P 投影位置保存的最近几何深度。
- `cameraDepth` 不应直接拿去和 `shadowDepth` 比较；若出现遮挡判断异常，先确认是否误用相机深度。
- 若 `lightDepth/shadowDepth` 正确但遮挡状态未随挡光台移动而改变，检查 `shadowMap.version/updateTimeMs` 是否更新，以及 `moveBlocker` 是否标记了 `shadowDirty`。
- 如果在 P 的相机投影位置无法取得深度或纹理，先确认 `cameraVisible=true`、相机深度一致、`mapXY` 合法，再检查日志和像素。

## 6. 当前协作缺口

- `Triangle.objectId` 已在公共头存在，但当前 `yxj/Scene.cpp` 的三角形构造仍未赋值，所有相关三角形仍是默认 `-1`。需要杨鑫杰按约定赋值 101 陶罐 A、102 玉器 B、103 古镜镜面、104 挡光台。
- 本轮只改 `xrx/`，所以物体编号、场景和实验三不能在此处代替完成。
