// 负责人：杨鑫杰
// 文件：yxj/tools/scene_selftest.cpp
// 用途：离线验证 buildScene() 的物体编号、细分参数、陶罐 A 平移和实验三反射几何。
//       不属于 Museum.sln，不参与程序运行；这是独立的自测程序，不是第二个 Museum 入口。
//       只做几何求交（Möller–Trumbore），不着色、不代表周仕晨的正式光追结果。
// 编译（仓库根目录，VS x64 开发者命令行）：
//   mkdir yxj\tools\build
//   cl /nologo /utf-8 /std:c++17 /EHsc /O2 /W4 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I mzj\shared /Fo:yxj\tools\build\ /Fe:yxj\tools\build\scene_selftest.exe ^
//      yxj\tools\scene_selftest.cpp mzj\Camera.cpp mzj\ClipTexture.cpp
// 运行（仓库根目录，模型从 yxj/models/ 相对路径加载）：yxj\tools\build\scene_selftest.exe
// 说明：mzj/Camera.cpp、mzj/ClipTexture.cpp 只读复用（cameraAt / toView / clipTriangle），未修改。
#include "../Scene.cpp"

#include <windows.h>
#include <cstdio>
#include <iostream>
#include <map>
#include <sstream>

using namespace museum;

namespace {
int failures = 0;
void expect(bool ok, const std::string& what) {
    std::cout << (ok ? "[PASS] " : "[FAIL] ") << what << "\n";
    if (!ok) ++failures;
}

// 每次 buildScene 后立刻保存一份逐三角形物体编号快照。
// 旧版 Museum.h 没有 Triangle.objectId 时，编号只在 yxj 内部表 lastObjectIds() 中，
// 而该表只反映“最近一次”构建，因此多次构建做对比时必须各自快照。
struct Built : Scene { std::vector<int> ids; };
template <class T> int idOfTri(const T& tri, const std::vector<int>& ids, std::size_t i) {
    if constexpr (HasObjectId<T>::value) { (void)ids; (void)i; return tri.objectId; }
    else { (void)tri; return i < ids.size() ? ids[i] : OID_UNASSIGNED; }
}
int idOf(const Built& b, std::size_t i) { return idOfTri(b.triangles[i], b.ids, i); }

// 读取一组环境变量后调用 buildScene()；buildScene 的大量日志临时丢弃，只保留最后的物体表
Built buildWith(const std::vector<std::pair<const char*, const char*>>& env, bool showLog = false) {
    const char* names[] = {"YXJ_VASE_NU", "YXJ_VASE_NV", "YXJ_STAND_NU", "YXJ_STAND_NV",
                           "YXJ_BLOCKER_X", "YXJ_JAR_A_OFFSET", "YXJ_LIGHT_X", "YXJ_LIGHT_Y", "YXJ_LIGHT_Z"};
    for (const char* n : names) _putenv_s(n, "");           // 先清空，避免两次运行互相叠加
    for (const auto& kv : env) _putenv_s(kv.first, kv.second);
    std::ostringstream sink;
    std::streambuf* old = std::cout.rdbuf(sink.rdbuf());
    Built s;
    static_cast<Scene&>(s) = buildScene();
    s.ids = lastObjectIds();
    std::cout.rdbuf(old);
    if (showLog) {
        const std::string log = sink.str();
        const std::size_t p = log.find("[OBJ]");
        // 只回显 OBJ 加载行与物体编号表
        std::istringstream lines(log);
        std::string line;
        while (std::getline(lines, line))
            if (line.find("[OBJ]") != std::string::npos || line.find("[物体编号]") != std::string::npos
                || line.find(" | ") != std::string::npos)
                std::cout << "  " << line << "\n";
        (void)p;
    }
    for (const char* n : names) _putenv_s(n, "");
    return s;
}

struct Summary { int material = -1; int count = 0; bool mixedMaterial = false; };
std::map<int, Summary> summarize(const Built& s, int& unassigned) {
    std::map<int, Summary> out;
    unassigned = 0;
    for (std::size_t i = 0; i < s.triangles.size(); ++i) {
        const int id = idOf(s, i);
        if (id == OID_UNASSIGNED) { ++unassigned; continue; }
        Summary& sm = out[id];
        if (sm.count == 0) sm.material = s.triangles[i].material;
        else if (sm.material != s.triangles[i].material) sm.mixedMaterial = true;
        ++sm.count;
    }
    return out;
}

std::vector<std::size_t> trianglesOf(const Built& s, int id) {
    std::vector<std::size_t> r;
    for (std::size_t i = 0; i < s.triangles.size(); ++i) if (idOf(s, i) == id) r.push_back(i);
    return r;
}

bool sameVec(Vec3 a, Vec3 b, float eps) {
    return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps && std::abs(a.z - b.z) <= eps;
}
bool sameVertex(const Vertex& a, const Vertex& b, Vec3 shift, float eps) {
    return sameVec(a.pos + shift, b.pos, eps) && sameVec(a.normal, b.normal, 1e-6f)
        && std::abs(a.uv.x - b.uv.x) <= 1e-6f && std::abs(a.uv.y - b.uv.y) <= 1e-6f;
}

// ---- 几何求交（双面 Möller–Trumbore）----
struct Hit { bool ok = false; float t = 1e30f; std::size_t index = 0; int objectId = OID_UNASSIGNED; int material = -1; Vec3 point{}; };
Hit closestHit(const Built& s, Vec3 o, Vec3 d, float tMin, std::size_t skip = SIZE_MAX) {
    Hit h;
    for (std::size_t i = 0; i < s.triangles.size(); ++i) {
        if (i == skip) continue;
        const Triangle& tri = s.triangles[i];
        const Vec3 e1 = tri.b.pos - tri.a.pos, e2 = tri.c.pos - tri.a.pos;
        const Vec3 p = cross(d, e2);
        const float det = dot(e1, p);
        if (std::abs(det) < 1e-12f) continue;
        const float inv = 1.0f / det;
        const Vec3 tv = o - tri.a.pos;
        const float u = dot(tv, p) * inv;
        if (u < 0.0f || u > 1.0f) continue;
        const Vec3 q = cross(tv, e1);
        const float v = dot(d, q) * inv;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float t = dot(e2, q) * inv;
        if (t > tMin && t < h.t) { h.ok = true; h.t = t; h.index = i; }
    }
    if (h.ok) { h.objectId = idOf(s, h.index); h.material = s.triangles[h.index].material; h.point = o + d * h.t; }
    return h;
}

// 与 mzj/Raster.cpp 的 project() 互逆：像素中心 (px+0.5, py+0.5) -> 世界方向（单位向量）
Vec3 pixelRay(const Camera& c, int px, int py) {
    const Vec3 z = unit(c.forward), x = unit(cross(c.up, z)), y = cross(z, x);
    const float sx = (2.0f * (float(px) + 0.5f) / float(W) - 1.0f) * c.tanHalfFovY * c.aspect;
    const float sy = (1.0f - 2.0f * (float(py) + 0.5f) / float(H)) * c.tanHalfFovY;
    return unit(x * sx + y * sy + z);
}
Vec2 projectPoint(const Camera& c, Vec3 w) { // 同 Raster.cpp project()
    const Vec3 p = toView(c, w);
    const float yy = p.z * c.tanHalfFovY;
    return {(1 + p.x / (yy * c.aspect)) * .5f * W, (1 - p.y / yy) * .5f * H};
}

struct Reflection { Hit primary; Vec3 normal{}; Vec3 dir{}; Hit second; };
Reflection reflectThroughPixel(const Built& s, const Camera& cam, int px, int py) {
    Reflection r;
    const Vec3 d = pixelRay(cam, px, py);
    r.primary = closestHit(s, cam.eye, d, 1e-4f);
    if (!r.primary.ok || r.primary.objectId != OID_MIRROR) return r;
    const Triangle& m = s.triangles[r.primary.index];
    Vec3 n = unit(cross(m.b.pos - m.a.pos, m.c.pos - m.a.pos));
    if (dot(n, d) > 0) n = n * -1.0f;                    // 取迎着入射光线的一侧
    r.normal = n;
    r.dir = unit(d - n * (2.0f * dot(d, n)));            // r = d - 2(d·n)n
    r.second = closestHit(s, r.primary.point + n * 1e-4f, r.dir, 1e-4f, r.primary.index);
    return r;
}

bool objectOutsideView(const Built& s, const Camera& cam, int id, int& visibleTris) {
    visibleTris = 0;
    for (std::size_t i : trianglesOf(s, id))
        if (!clipTriangle(cam, s.triangles[i]).empty()) ++visibleTris;
    return visibleTris == 0;
}

std::string v3(Vec3 v) {
    std::ostringstream o; o << "(" << v.x << ", " << v.y << ", " << v.z << ")"; return o.str();
}
} // namespace

int main() {
    SetConsoleOutputCP(CP_UTF8);
    std::cout.setf(std::ios::fixed); std::cout.precision(5);

    // 0) SFINAE 兼容：模拟新版 Triangle（带 objectId，默认 -1），确认 writeObjectId 会写入字段
    {
        struct TriWithId { Vertex a, b, c; int material; int objectId = -1; };
        TriWithId t{};
        writeObjectId(t, OID_JAR_A);
        expect(HasObjectId<TriWithId>::value && t.objectId == OID_JAR_A, "新版 Triangle 有 objectId 时 writeObjectId 写入字段");
        std::cout << "  当前 Museum.h 的 Triangle.objectId：" << (kTriangleHasObjectId ? "存在" : "不存在（使用 yxj 内部表）") << "\n";
    }

    // 1) 默认细分 vs 6×4 细分：物体编号集合稳定、未赋号 = 0、曲面三角形数变化
    std::cout << "\n== 1. 物体编号与细分参数（默认 vs 瓷瓶/展台均 6×4）==\n";
    const Built sDef = buildWith({}, true);
    const Built sLow = buildWith({{"YXJ_VASE_NU", "6"}, {"YXJ_VASE_NV", "4"}, {"YXJ_STAND_NU", "6"}, {"YXJ_STAND_NV", "4"}});
    int unDef = 0, unLow = 0;
    const auto mDef = summarize(sDef, unDef), mLow = summarize(sLow, unLow);
    std::cout << "  物体编号 | 材质 | 默认三角形 | 6×4 三角形\n";
    bool sameIds = mDef.size() == mLow.size(), sameMat = true, mixed = false;
    for (const auto& kv : mDef) {
        const auto it = mLow.find(kv.first);
        const int low = it == mLow.end() ? -1 : it->second.count;
        if (it == mLow.end()) sameIds = false; else if (it->second.material != kv.second.material) sameMat = false;
        mixed = mixed || kv.second.mixedMaterial;
        std::cout << "  " << kv.first << " | " << kv.second.material << " | " << kv.second.count << " | " << low << "\n";
    }
    std::cout << "  总数 " << sDef.triangles.size() << " -> " << sLow.triangles.size()
              << "，未赋号 " << unDef << " -> " << unLow << "\n";
    expect(unDef == 0 && unLow == 0, "两组细分参数下未赋号三角形均为 0");
    expect(sameIds && sameMat, "两组细分参数下物体编号集合与材质对应完全一致");
    expect(!mixed, "每个物体内部只有一种材质");
    expect(mDef.size() == 12, "共 12 个物体编号（101–106、201–203、301–303）");
    const int changing[] = {OID_VASE, OID_STAND_DING, OID_STAND_VASE, OID_STAND_MIRROR};
    bool changed = true;
    for (int id : changing) changed = changed && mDef.at(id).count != mLow.at(id).count;
    expect(changed, "瓷瓶 106 与展台 201/202/203 的三角形数随细分变化");
    const int fixedIds[] = {OID_JAR_A, OID_JADE_B, OID_MIRROR, OID_BLOCKER, OID_DING, OID_MURAL, OID_FLOOR, OID_BACK_WALL};
    bool fixedSame = true;
    for (int id : fixedIds) fixedSame = fixedSame && mDef.at(id).count == mLow.at(id).count;
    expect(fixedSame, "其余物体三角形数不受曲面细分影响");
    expect(mDef.at(OID_DING).count == 5914 && mDef.at(OID_JAR_A).count == 5256 && mDef.at(OID_JADE_B).count == 1440,
           "三个 OBJ 实际加载：鼎 5914、陶罐A 5256、玉器B 1440 个三角形");
    expect(mDef.at(OID_MURAL).count == 2 && idOf(sDef, 0) == OID_MURAL && idOf(sDef, 1) == OID_MURAL,
           "壁画仍是第 1、2 个三角形，编号 301");

    // 2) 实验一 / 实验二初值未被破坏
    std::cout << "\n== 2. 实验一 AB 边、实验二 P/灯/挡光台初值 ==\n";
    {
        const Triangle& t0 = sDef.triangles[0];
        expect(sameVec(t0.a.pos, {-1.1f, 0.5f, 1.5f}, 1e-6f) && sameVec(t0.b.pos, {1.1f, 0.5f, 3.5f}, 1e-6f)
               && t0.a.uv.x == 0 && t0.a.uv.y == 0 && t0.b.uv.x == 1 && t0.b.uv.y == 0 && t0.material == MAT_MURAL,
               "triangles[0] 的 A(-1.1,0.5,1.5) UV(0,0)、B(1.1,0.5,3.5) UV(1,0)、材质 0 不变");
        expect(sameVec(sDef.light, {1.5f, 2.4f, 0.8f}, 1e-6f), "灯默认 (1.5, 2.4, 0.8)");
        const Vec3 P = RECEIVER_P;
        expect(sameVec(P, {4, -1, 6}, 1e-6f), "接影点 P=(4,-1,6)");
        const Vec3 toL = sDef.light - P;
        const float dist = std::sqrt(dot(toL, toL));
        const Hit occ = closestHit(sDef, P + Vec3{0, 1e-3f, 0}, unit(toL), 1e-4f);
        std::cout << "  P->灯 距离 " << dist << "，最近遮挡 objectId=" << occ.objectId << " t=" << occ.t << "\n";
        expect(occ.ok && occ.objectId == OID_BLOCKER && occ.t < dist, "默认挡光台 104 遮挡 P->灯");
        const Built sMoved = buildWith({{"YXJ_BLOCKER_X", "5.5"}});
        const Hit occ2 = closestHit(sMoved, P + Vec3{0, 1e-3f, 0}, unit(toL), 1e-4f);
        expect(!occ2.ok || occ2.t >= dist, "YXJ_BLOCKER_X=5.5 时 P->灯 无遮挡");
        // 地面 UV（与 ClipTexture.cpp texture(3, uv) 的 fract 重复采样配套）
        const float u = (P.x + 14.0f) / 40.0f * 1.4f, v = (14.0f - P.z) / 22.0f;
        const Vec3 cam2 = cameraAt(2).eye;
        const Hit seeP = closestHit(sDef, cam2, unit(P - cam2), 1e-4f);
        std::cout << "  停靠点2 -> P 最近命中 objectId=" << seeP.objectId << " 点" << v3(seeP.point)
                  << "，P 的地面 UV 约 (" << u << ", " << v << ")\n";
        expect(seeP.objectId == OID_FLOOR && sameVec(seeP.point, P, 1e-3f), "停靠点 2 直接看到 P，命中地面 302");
    }

    // 3) 实验三：第三机位固定，仅 YXJ_JAR_A_OFFSET 0 -> 1.8
    std::cout << "\n== 3. 第三机位，YXJ_JAR_A_OFFSET 0 -> 1.8 ==\n";
    const Built s0 = buildWith({{"YXJ_JAR_A_OFFSET", "0"}});
    const Built s1 = buildWith({{"YXJ_JAR_A_OFFSET", "1.8"}});
    {
        bool jarShift = true, othersSame = true, orderSame = s0.triangles.size() == s1.triangles.size();
        for (const auto& kv : mDef) {
            const auto a = trianglesOf(s0, kv.first), b = trianglesOf(s1, kv.first);
            if (a.size() != b.size()) { orderSame = false; continue; }
            const Vec3 shift = kv.first == OID_JAR_A ? Vec3{1.8f, 0, 0} : Vec3{0, 0, 0};
            const float eps = kv.first == OID_JAR_A ? 1e-5f : 0.0f;
            bool ok = true;
            for (std::size_t k = 0; k < a.size(); ++k) {
                const Triangle &ta = s0.triangles[a[k]], &tb = s1.triangles[b[k]];
                ok = ok && sameVertex(ta.a, tb.a, shift, eps) && sameVertex(ta.b, tb.b, shift, eps)
                        && sameVertex(ta.c, tb.c, shift, eps) && ta.material == tb.material;
            }
            if (kv.first == OID_JAR_A) jarShift = ok; else othersSame = othersSame && ok;
        }
        expect(orderSame, "两次场景三角形总数及各物体三角形数相同");
        expect(jarShift, "陶罐 A(101) 所有顶点整体平移 (+1.8, 0, 0)，法线/UV 不变");
        expect(othersSame && sameVec(s0.light, s1.light, 0), "其余 11 个物体与灯逐顶点完全不变");
    }
    const Camera cam = cameraAt(3);
    std::cout << "  相机 cameraAt(3): eye" << v3(cam.eye) << " forward" << v3(cam.forward) << "\n";
    int visJade0 = 0, visJade1 = 0, visJar0 = 0, visJar1 = 0;
    expect(objectOutsideView(s0, cam, OID_JADE_B, visJade0) && objectOutsideView(s1, cam, OID_JADE_B, visJade1),
           "玉器 B(102) 所有三角形经 clipTriangle 后为空：直接视野外");
    objectOutsideView(s0, cam, OID_JAR_A, visJar0);
    objectOutsideView(s1, cam, OID_JAR_A, visJar1);
    std::cout << "  陶罐 A 直接视野内三角形数：offset0=" << visJar0 << "  offset1.8=" << visJar1 << "\n";

    // 3a) 设计光线：相机 -> 镜心
    {
        const Vec2 c = projectPoint(cam, MIRROR_CENTER);
        std::cout << "  镜心投影到屏幕 (" << c.x << ", " << c.y << ")\n";
    }
    // 3b) 扫描古镜覆盖的像素，统计反射命中，挑出距镜心投影最近且 0->1.8 由 101 变 102 的像素
    int mirrorPixels = 0, jarThenJade = 0;
    std::map<std::pair<int, int>, int> combos;
    int bestX = -1, bestY = -1; float bestD = 1e9f;
    const Vec2 mc = projectPoint(cam, MIRROR_CENTER);
    for (int py = std::max(0, int(mc.y) - 70); py <= std::min(H - 1, int(mc.y) + 70); ++py)
        for (int px = std::max(0, int(mc.x) - 70); px <= std::min(W - 1, int(mc.x) + 70); ++px) {
            const Reflection r0 = reflectThroughPixel(s0, cam, px, py);
            if (!r0.primary.ok || r0.primary.objectId != OID_MIRROR) continue;
            ++mirrorPixels;
            const Reflection r1 = reflectThroughPixel(s1, cam, px, py);
            ++combos[{r0.second.objectId, r1.second.objectId}];
            if (r0.second.objectId == OID_JAR_A && r1.second.objectId == OID_JADE_B) {
                ++jarThenJade;
                const float d = std::hypot(px + .5f - mc.x, py + .5f - mc.y);
                if (d < bestD) { bestD = d; bestX = px; bestY = py; }
            }
        }
    std::cout << "  古镜可见像素=" << mirrorPixels << "；反射命中组合 (offset0 -> offset1.8) 像素数：\n";
    for (const auto& kv : combos)
        std::cout << "    " << kv.first.first << " -> " << kv.first.second << " : " << kv.second << "\n";
    expect(jarThenJade > 0, "存在像素：同一反射射线 offset0 命中陶罐 A(101)，offset1.8 命中玉器 B(102)");
    if (bestX >= 0) {
        const Reflection r0 = reflectThroughPixel(s0, cam, bestX, bestY);
        const Reflection r1 = reflectThroughPixel(s1, cam, bestX, bestY);
        const Triangle& mt = s0.triangles[r0.primary.index];
        const Vec2 a = projectPoint(cam, mt.a.pos), b = projectPoint(cam, mt.b.pos), c = projectPoint(cam, mt.c.pos);
        const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        std::cout << "  推荐复查像素 (x=" << bestX << ", y=" << bestY << ")，像素中心 (" << bestX + 0.5f << ", " << bestY + 0.5f
                  << ")，左上角为原点，W=" << W << " H=" << H << "\n"
                  << "    主射线方向 " << v3(pixelRay(cam, bestX, bestY)) << "\n"
                  << "    镜面点 " << v3(r0.primary.point) << " t=" << r0.primary.t << " 镜面三角形序号=" << r0.primary.index
                  << "（序号仅供本次核对，随细分可能变化）\n"
                  << "    镜面法线(迎光侧) " << v3(r0.normal) << "  反射方向 " << v3(r0.dir) << "\n"
                  << "    offset0  : objectId=" << r0.second.objectId << " material=" << r0.second.material
                  << " t=" << r0.second.t << " 点" << v3(r0.second.point) << "\n"
                  << "    offset1.8: objectId=" << r1.second.objectId << " material=" << r1.second.material
                  << " t=" << r1.second.t << " 点" << v3(r1.second.point) << "\n"
                  << "    该镜面三角形屏幕有向面积=" << area << (area > 0 ? "（>0，Raster.cpp 视为正面，会被光栅化）" : "（<=0，会被背面剔除）") << "\n";
        expect(area > 0, "推荐像素所在镜面三角形朝向相机（不会被 Raster.cpp 剔除）");
    }

    std::cout << "\n" << (failures == 0 ? "ALL PASS" : "存在失败项") << "（失败 " << failures << " 项）\n"
              << "注意：以上为几何求交验证，未经过 chaos/RayTrace.cpp 的正式光追与着色。\n";
    return failures == 0 ? 0 : 1;
}
