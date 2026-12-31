# chaos（周仕晨）· CPU 光追与镜面反射

负责人：周仕晨（chaos）。只修改本目录；实现文件为 [RayTrace.cpp](RayTrace.cpp)，接口保持 `bool trace(const Frame& frame, bool oneBounce, Pixels& result)`，不另写 `main()`，不修改输入帧。`R` 为直接光 + 阴影，`T` 在 R 的基础上额外叠加一次镜面反射。

## 实现说明

- **主射线与加速结构**：按像素中心发射线；`nearZ/farZ` 按视空间 Z 裁剪面除以 `dot(dir,forward)` 换算为射线距离。对全部三角形使用 Moller-Trumbore 求交，与 `mzj/Raster.cpp` 的投影和正面/背面约定一致。**每帧重建 BVH**（AABB + 中位分割，叶子 ≤4，遍历栈 64）；设置环境变量 `CHAOS_TRACE_BRUTE=1` 可切回逐三角形暴力遍历作对照，默认 `0` 使用 BVH。每次 `trace()` 都会重建，因此陶罐 A 等物体移动后无需额外失效缓存。
- **直接光与阴影（R，`oneBounce=false`）**：不再写死 0.35/0.65。读取材质 `ka/kd/ks/shininess`：`albedo=texture(material,uv)`，`ambient=albedo*ka`；若 `ndl>0`，从 `hit.point + hit.normal*1e-3` 向点光源发阴影射线（跳过主命中三角形），可见时叠加 `light.color * light.intensity * (albedo*kd*ndl + (spec,spec,spec))`，其中 `spec=ks*pow(max(0,r·viewDir),shininess)`；被遮挡或背光时只保留 ambient。输出与 `mzj/Raster.cpp` 的 `ambient + lightColor*(diffuse+spec)*intensity` 同口径，不使用 `xrx/Lighting.cpp` 中尚未对齐契约的旧草稿 `shade()`。
- **一次镜面反射（T，`oneBounce=true`）**：对所有材质按 `reflectivity(material)` 加权（古镜 mat5=0.85 为主镜，其它材质为小于镜面的弱反射，避免把镜面公式写死成单一材质）：

  | 材质 | 内容 | reflectivity |
  | --- | --- | --- |
  | 0 | 壁画 | 0 |
  | 1 | 青铜鼎 | 0.12 |
  | 2 | 玉器 B | 0.15 |
  | 3 | 地面/后墙 | 0.02 |
  | 4 | 陶罐 A | 0.05 |
  | 5 | 古镜 | 0.85 |
  | 6 | 瓷瓶 | 0.10 |
  | 7 | 展台 | 0.04 |
  | 8 | 挡光展台 | 0.02 |

  反射方向 `unit(dir - normal*2*dot(dir,normal))`，从镜面点沿法线偏移 `1e-3` 后只再发射一条射线（跳过主命中三角形），命中后按与 R 相同的直接光+阴影计算目标颜色，`contribution = targetColor * reflectWeight`。**反射项不再乘以镜面点对灯光的 visibility**：镜面点本身处于阴影不影响其它物体映在镜面上。只反射一次，不递归。
- **反射日志**：只记录主命中材质为古镜（mat5）的像素，共 26 列：`pixelX,pixelY,mirrorX,mirrorY,mirrorZ,normalX,normalY,normalZ,dirX,dirY,dirZ,objectId,material,triangleIndex,t,reflectedHit,reflectivity,targetR,targetG,targetB,contributionR,contributionG,contributionB,receiverR,receiverG,receiverB`。`T` 模式会把 CSV 写到 `CHAOS_TRACE_CSV` 指定的路径；未设置时写到当前工作目录的 `chaos-reflection-log.csv`。未命中时 `reflectedHit=0,t=-1,material=-1,triangleIndex=-1`，目标与贡献为 0。`objectId` 读取 `Triangle::objectId`，当前场景未赋稳定编号所以均为 `-1`（不拿材质号或三角形编号冒充）。
- **输出**：`pack()` 使用 `255*sqrt(clamp(x,0,1))+0.5` 编码 gamma；`result` 为 `W*H` 个 `0x00RRGGBB`，黑底，行优先、左上角原点，完成后返回 `true`。
- **终端摘要**：每次 `trace()` 输出 `[chaos][trace] 800x450 mode=R/T triangles=... accel=bvh/brute ms=... mirrorPixels=... [csv=...]`，便于检查加速比和日志路径。

**接口待组员配合**：`Triangle` 目前没有稳定物体编号，且场景加载时未写入 `objectId`，需要杨鑫杰在 `yxj/Scene.cpp` 给陶罐 A、玉器 B、古镜等绑定稳定编号；镜面材质目前按材质号规则识别，稳定材质/镜面标记需要公共接口约定；陶罐 A 目前由 `YXJ_JAR_A_OFFSET` 在构建场景时控制（0 / 1.8），若要运行中移开需要毛子荐提供控制接口。`xrx/Lighting.cpp` 仍需对齐 README 的 `shade()` 契约（见下方自检失败说明）。

## 验证与复跑

在 Visual Studio 打开 `mzj/Museum.sln`，Release x64，生成/重新生成解决方案后按 Ctrl+F5；点击图形窗口按 `R`（直接光与阴影）或 `T`（额外一次镜面反射），按 `1/2/3` 切换观察点、`W/S` 前进后退。命令行：

```bat
Museum.exe --check
Museum.exe --check-shadow
set CHAOS_TRACE_BRUTE=1
set CHAOS_TRACE_CSV=chaos-reflection-log.csv
set YXJ_JAR_A_OFFSET=1.8
Museum.exe
```

本次实测（2026-12-31，Release x64，在临时副本中以当前工作区源码编译，避免向受控工程目录写入构建产物；800×450=360000 像素）：

1. **编译**：Release x64 编译成功，仅 MSVC C4996 `std::getenv` 与 MSB8029 警告。
2. **`--check`**：`PASS: demo clipping, UV and CPU pixel output.`（生成 `before.ppm`、`after.ppm`）。
3. **`--check-shadow`**：**失败，错误码 17**。日志中移开挡光台前 Flat/Gouraud/Phong 的 `linearRGB=(0.14,0.112,0.084)`，移开后为 `(0.138076,0.110646,0.083192)`，变暗导致 `mzj/app/ShadowCheck.cpp:69` 的 `p.color.x<=a.color.x` 报错。根因是 `xrx/Lighting.cpp` 仍为旧草稿 `shade()`（ambient=0.15、diffuse=0.75、Blinn 高光），不是 chaos 光追模块；光追内部已按材质契约自行计算直接光。该故障需要谢润鑫修正 `shade()` 后再复跑。
4. **第三机位 route=3（`cameraAt(3,0)`，eye=(8,0,0)），陶罐 A 移开量 0 / 1.8**：
   - `YXJ_JAR_A_OFFSET=0`：R 187.37 ms，T 466.77 ms；古镜日志 10824 行。
   - `YXJ_JAR_A_OFFSET=1.8`：R 204.06 ms，T 493.47 ms；古镜日志 10824 行。
   - 玉器 B 的 1440 个材质 2 三角形在该机位的投影包围盒为 `(1150.94,171.214)-(1351.2,378.327)`，中心 `(1235.1,252.837)`，**完全落在 800×450 画面之外**，因此 B 只能通过反射看到。
   - 同一镜面像素 `(561,212)` 的镜面点、法线、反射方向完全一致：`mirror=(10.276709,0.176216,5.493866)`，`normal=(0.257815,-0.182944,-0.948717)`，`dir=(0.786312,-0.256804,-0.561930)`。offset=0 时反射命中材质 4/三角形 6891，`t=2.671522`，贡献 RGB=(0.302471,0.430920,0.347681)；offset=1.8 时同一射线命中材质 2/三角形 11715，`t=4.469090`，贡献 RGB=(0.623881,0.359460,0.110768)。10824 个共同镜面像素中有 **1105** 个发生由材质 4 到材质 2 的切换；先前报告的两个候选像素 `(565,202)`、`(584,182)` 在本版运行中也确实由材质 4 变为材质 2。
   - R 与 T 对比：offset=0 有 177847 个像素变亮、offset=1.8 有 177825 个像素变亮；逐通道检查没有任何像素变暗（`darker=0`）。差异不只出现在古镜，因为 T 会给所有非零反射率材质叠加一次反射；古镜日志始终为 10824 像素。
5. **BVH 加速对比**（route=3，offset=0，T 模式）：BVH 约 353 ms，`CHAOS_TRACE_BRUTE=1` 暴力遍历 177174 ms，速度约 **490–500×**，两者逐像素比对 **0 差异**。R 模式 BVH 约 187 ms。

**限制与待验证项**：

- 未在真实窗口人工目视 `R/T` 画面；以上结论来自实际编译运行后的像素、CSV 与投影数值检查，最终观感需人工在 Release 窗口确认。
- `objectId` 当前均为 `-1`，稳定物体编号和镜面标记需杨鑫杰、毛子荐、谢润鑫配合；`--check-shadow` 失败源于 `xrx/Lighting.cpp` 旧草稿，需修正后复验。
- 陶罐 A 目前只能在构建场景时通过 `YXJ_JAR_A_OFFSET` 移动；如需运行中按约定时间移开，需要控制接口。
- 本次未修改 `mzj/`、`yxj/`、`xrx/`、`demo/`，未提交或推送任何 git 变更。
