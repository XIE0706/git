# chaos（周仕晨）· CPU 光追与镜面反射

负责人：周仕晨（chaos）。只修改本目录；实现文件为 [RayTrace.cpp](RayTrace.cpp)，接口保持 `bool trace(const Frame& frame, bool oneBounce, Pixels& result)`，不另写 `main()`，不修改输入帧。`R` 为直接光 + 阴影，`T` 在 R 的基础上额外叠加一次镜面反射。

## 实现说明

- **主射线与加速结构**：按像素中心发射线；`nearZ/farZ` 按视空间 Z 裁剪面除以 `dot(dir, forward)` 换算为射线距离。所有三角形用 Moller-Trumbore 求交，与 `mzj/Raster.cpp` 的投影和正面/背面约定一致。每次 `trace()` 都按当前 `frame.scene` 重建 BVH（AABB + 中位分割，叶子不超过 4 个三角形，遍历栈 64），不使用跨帧缓存，因此陶罐移动或场景替换后必然使用最新三角形。设置 `CHAOS_TRACE_BRUTE=1` 可切换为逐三角形暴力遍历作对照。
- **直接光与阴影（R，`oneBounce=false`）**：没有写死材质参数，也不重复实现光照公式。调用公共 `texture(material, uv)` 取 `albedo`，用公共 `shade(frame, fragment)`（`xrx/Lighting.cpp`）取 `matte = albedo * (ka + kd * ndl)`，再按与 `mzj/Raster.cpp` 的 `evaluate()`/`fragmentColor()` 相同的顺序计算：

  ```text
  ambient  = albedo * ka
  diffuse  = shade(frame, fragment) - ambient
  specular = ks * pow(max(0, dot(r, unit(viewDir))), shininess)   (ndl>0 且 ks>0)
  direct   = diffuse + (specular, specular, specular)
  color    = ambient + light.color * direct * light.intensity
  ```

  其中 `l = unit(light.position - hit.point)`、`r = normal * (2*ndl) - l`、`ndl = dot(normal, l)`。从 `hit.point + normal*1e-3` 向点光源发阴影射线（跳过主命中三角形）；被遮挡或背光时只保留 `ambient`。高光、灯色、强度、材质参数和阴影处理均与光栅化 Phong 同一公式；阴影在光追中按精确求交判定，光栅化使用 shadow map，因此两者不保证逐像素相同。
- **一次镜面反射（T，`oneBounce=true`）**：反射率只由古镜材质决定：

  | 材质 | 内容 | reflectivity |
  | --- | --- | --- |
  | 5 | 古镜 | 0.85 |
  | 其它（0–4、6–8） | 壁画/青铜/玉器/地面/陶罐/瓷瓶/展台/挡光台 | 0 |

  只有 `reflectivity > 0` 的镜面像素才会发反射射线，避免非镜面物体的多余二次射线。反射方向 `unit(dir - normal * 2 * dot(dir, normal))`，从镜面点沿法线偏移 `1e-3` 后只再发一条射线（跳过主命中三角形）；命中后按与 R 相同的直接光+阴影计算目标颜色，`contribution = targetColor * 0.85`。**反射项不乘以镜面点对灯光的 visibility**：镜面点本身处于阴影不影响其它物体映在镜面上。只反射一次，不递归。陶罐 A（材质 4）和玉器 B（材质 2）自身不反射，但会作为反射目标出现在镜中。
- **反射日志与现场演示输出**：只记录主命中材质为古镜（材质 5）的像素。T 模式会把 CSV 写到 `CHAOS_TRACE_CSV` 指定的路径；未设置时写到当前工作目录的 `chaos-reflection-log.csv`。CSV 共 26 列：`pixelX,pixelY,mirrorX,mirrorY,mirrorZ,normalX,normalY,normalZ,dirX,dirY,dirZ,objectId,material,triangleIndex,t,reflectedHit,reflectivity,targetR,targetG,targetB,contributionR,contributionG,contributionB,receiverR,receiverG,receiverB`。未命中时 `reflectedHit=0,t=-1,material=-1,triangleIndex=-1`，目标与贡献为 0。`objectId` 读取 `Triangle::objectId`，不拿材质号或三角形编号冒充。每次 T 还会在控制台打印代表像素 `(584,182)` 的镜面点、法线、反射方向、`objectId`、材质、三角形序号、`t`、反射目标线性 RGB 和接收点最终线性 RGB：

  ```text
  [chaos][exp3] representative mirror pixel (584,182)
    mirrorPoint=(...)
    normal=(...)
    reflectDir=(...)
    objectId=... material=... triangle=... t=... reflectedHit=1 reflectivity=0.850000
    targetLinearRGB=(...)
    receiverLinearRGB=(...)
  ```

- **输出**：`pack()` 使用 `255*sqrt(clamp(x,0,1))+0.5` 编码；`result` 为 `W*H` 个 `0x00RRGGBB`，黑底，行优先、左上角原点，完成后返回 `true`。
- **终端摘要**：每次 `trace()` 输出 `[chaos][trace] 800x450 mode=R/T triangles=... accel=bvh/brute ms=... mirrorPixels=... [csv=...]`。

**接口约定**：镜面材质按材质号 5 识别，`objectId` 直接读取 `Triangle::objectId`；若场景未赋物体编号则日志为 `-1`。陶罐移动由 `mzj/app/Jar.cpp` 的 `JarSwitch` 控制，`trace()` 每次重建 BVH 自动跟随。

## 验证与复跑

Visual Studio 打开 `mzj/Museum.sln`，Release x64 重新生成后 Ctrl+F5。交互：按 `3` 到第三机位，按 `R` 看直接光，按 `T` 看镜面反射，按 `J` 移开/复位陶罐后再按 `T`。命令行模式：

```bat
Museum.exe --check
Museum.exe --check-jar
Museum.exe --check-shadow
Museum.exe --trace-r
Museum.exe --trace-t
Museum.exe --trace-t --toggle-jar
set CHAOS_TRACE_CSV=chaos-reflection-log.csv
set CHAOS_TRACE_BRUTE=1
Museum.exe
```

`--trace-r`/`--trace-t` 使用第三机位，分别输出 `trace-R-base.ppm`、`trace-T-base.ppm`（陶罐移开时输出 `trace-T-shift.ppm`）。

### 本次实测（2026-12-31，Release x64，800×450=360000 像素）

在临时副本中用当前工作区源码 + VS2026 `vcvars64` 编译，避免向受控工程目录写入构建产物。工程需要 `NOMINMAX`、`WIN32_LEAN_AND_MEAN`、`UNICODE`、`_UNICODE` 定义（与 .vcxproj 一致）。

1. **编译**：成功，仅有 `std::getenv` 的 C4996 警告。
2. **自检**：`--check` PASS；`--check-jar` PASS（陶罐移动 5256 三角形、切回复位精确）；`--check-shadow` PASS（谢润鑫光照契约更新后已修复）。
3. **耗时**（第三机位，机器负载导致单次有波动）：BVH 下 `--trace-r` **251.15 ms**；`--trace-t` **305.15 ms**；`--trace-t --toggle-jar` **248.67 ms**。同一 `--trace-t` 设置 `CHAOS_TRACE_BRUTE=1` 的暴力遍历耗时 **122257.09 ms**（约 400 倍），且两者导出的 10824 行古镜 CSV 逐字节一致，证明 BVH 未改变求交结果。古镜日志均为 **10824 行**，`reflectivity` 全部为 `0.850000`。
4. **R 与 T 对比**：R/T 有 8559 个像素不同，全部落在古镜日志的 10824 个像素内（非镜面像素 0 差异）；其余 2265 个镜面像素因反射贡献为 0 或量化相同而未变色。验证了非镜面材质不再产生二次反射。
5. **代表像素 `(584,182)`**：
   - 陶罐在原位：`mirrorPoint=(10.604424, 0.599935, 5.501215)`，`normal=(0.257815, -0.182944, -0.948717)`，`reflectDir=(0.818485, -0.180532, -0.545427)`；命中材质 4、三角形 8037、`t=2.541376`；目标线性 RGB=(0.299541, 0.430732, 0.353450)，接收点线性 RGB=(0.434569, 0.634960, 0.535835)。
   - `--toggle-jar` 后：同一像素 `reflectDir` 完全相同；命中材质 2、三角形 11176、`t=4.387728`；目标线性 RGB=(0.300360, 0.431842, 0.354259)，接收点线性 RGB=(0.435266, 0.635903, 0.536523)。
   - 复位后：CSV 与初始文件逐字节一致，接收点 RGB 在全部 10824 个共同像素上 0 差异。
   - 初始与移开两次运行的全部 10824 个共同镜面像素，反射方向均一致（`dir_diff=0`）；移开后有 4426 个镜面像素的接收点 RGB 发生变化。
6. **物体编号**：当前 main 的 `yxj/Scene.cpp` 尚未给三角形赋 `objectId`，`--trace-t` 日志中 `objectId=-1`（不伪造）。在临时测试程序中把陶罐材质 4 的 5256 个三角形赋 `objectId=101`、玉器材质 2 的 1440 个三角形赋 `objectId=102` 后，同一像素依次得到 **101 → 102 → 101**：初始 `objectId=101 material=4 triangle=8037`，移开后 `objectId=102 material=2 triangle=11176`，复位后 `objectId=101 material=4 triangle=8037`；三次的 10824 个镜面反射方向全部相同，初始与复位 CSV 一致。待杨鑫杰的物体编号合并进 main 后，正式程序无需再改 `chaos/RayTrace.cpp` 即可直接读到这些编号。
7. **光照公式核对**：`directLight()` 已复用公共 `texture()` 与 `shade()`，高光、灯色、强度、材质参数和阴影顺序按 `mzj/Raster.cpp` 的 `evaluate()`/`fragmentColor()` 对齐。与光栅化 Phong 做全帧数值对照时仍有差异（24726 个像素不同，最大通道差 97/255），主要来自光追精确阴影射线与光栅化 shadow map 的遮挡判定差异；因此这里只宣称公式一致，不宣称两者逐像素相同。

### 限制与待人工确认

- 未在真实图形窗口人工目视 R/T 画面，以上结论来自编译运行后的像素、CSV 和打印数值；最终观感需人工在 Release 窗口确认。
- 当前 main 的材质贴图回退中，材质 2（玉器）和材质 4（陶罐）使用同一套程序化纹样，因此代表像素 `(584,182)` 的镜中目标颜色变化很小（约 0.3%），尚未复现“红褐色→青绿色”的明显观感；移开陶罐后确有 4122 个镜面像素的命中材质发生变化，最大接收点 RGB 差约 0.668。待毛子荐的新材质代码/正式贴图合并后再做颜色与目视复验。
- `objectId` 正式值依赖杨鑫杰在 `yxj/Scene.cpp` 给陶罐 A/玉器 B/古镜赋稳定编号；镜面识别目前按材质号 5 约定。
- 本次只修改 `chaos/RayTrace.cpp` 与本说明文档，未修改 `mzj/`、`yxj/`、`xrx/`，未提交或推送 git。
