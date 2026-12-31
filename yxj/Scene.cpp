// 负责人：杨鑫杰
// 文件：yxj/Scene.cpp
// 模块：606 组《古文物数字展厅》——场景装配、OBJ 解析、CPU Bézier 曲面采样、模型变换
// 接口：museum::Scene buildScene()（唯一对外入口；不包含 main，不修改公共工程）
// 坐标系：X 向右、Y 向上、Z 向前；UV 原点在左上；floor 地面高度为 y = -1（沿用演示场景）。
//
// 资源相对路径（均位于仓库 yxj/models/）：
//   yxj/models/bronze_ding.obj   青铜鼎（OBJ 展品 1）
//   yxj/models/pottery_jar_a.obj 陶罐 A（OBJ 展品 2，实验三较近反射目标）
//   yxj/models/jade_bi.obj       玉器 B（OBJ 展品 3，实验三视野外较远反射目标）
// buildScene 只在下列相对路径中依次尝试，绝不使用本机绝对路径：
//   "yxj/models/…"（当前目录=仓库根）、"../yxj/models/…"（当前目录=mzj，VS 默认）、
//   "../../yxj/models/…"（当前目录=mzj/build/Release）。
//
// 运行时参数（环境变量，均为可选；不改任何公共文件即可做“改前/改后”对比）：
//   YXJ_VASE_NU / YXJ_VASE_NV       瓷瓶 Bézier 曲面 u（环向）/ v（母线）细分数
//   YXJ_STAND_NU / YXJ_STAND_NV     展台 Bézier 曲面细分数
//   YXJ_BLOCKER_X                   B 区挡光展台中心的 X 坐标（横向移动）
//   YXJ_JAR_A_OFFSET                陶罐 A 沿 +X 的移开量（0 = 复位在光路上）
//   YXJ_LIGHT_X / _Y / _Z           点光源位置（默认暖色点光源）
// 也可以在 yxj/Scene.cpp 的 SceneConfig 默认值中直接改；buildScene 会在控制台打印
// “默认值 → 实际值”以及三角形数量、包围盒的变化，便于实验报告截图。

#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS // 允许使用标准 std::getenv 读取可选的 YXJ_* 参数
#endif

#include "Museum.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace museum {
namespace {

// ===========================================================================
// 0. 材质编号（注意：当前 Museum.h 只有 Triangle.material，没有独立物体编号）
//    材质编号用于 texture(material, uv) 与 shade()；它不能替代“物体编号”。
// ===========================================================================
constexpr int MAT_MURAL     = 0;  // A 区倾斜纹理壁画（对应现有 texture(0) 纹样）
constexpr int MAT_BRONZE    = 1;  // 青铜鼎（现有 texture(1) 为红金纹样，接入真实贴图后替换）
constexpr int MAT_JADE      = 2;  // 玉器 B（现有 texture(2) 为金玉圆形纹样）
constexpr int MAT_BRICK     = 3;  // 仿古石砖：地面接影面 + 后墙（现有 texture(3) 为砖纹）
constexpr int MAT_POTTERY   = 4;  // 陶罐 A
constexpr int MAT_MIRROR    = 5;  // 古镜镜面（周仕晨光追可据此识别镜面材质）
constexpr int MAT_PORCELAIN = 6;  // 瓷瓶（Bézier 曲面）
constexpr int MAT_WOOD      = 7;  // 展台（Bézier 曲面鼓形台座）
constexpr int MAT_BLOCKER   = 8;  // B 区可移动挡光展台

// ===========================================================================
// 0.1 物体编号 objectId（负责人：杨鑫杰）
//    物体编号回答“这是哪一件东西”，材质编号回答“表面怎么取色”，三角形序号只是数组下标。
//    三者分开：共享材质 3 的地面/后墙、共享材质 7 的三个展台都能用物体编号区分。
//    编号写死在生成该物体的代码处，与三角形位置、数量、细分数和 OBJ 加载顺序无关。
//    101–104 为全组约定（陶罐A/玉器B/古镜镜面/挡光台），其余为本模块分配的稳定编号。
// ===========================================================================
constexpr int OID_UNASSIGNED     = -1;  // 未赋号（与 Museum.h 新版默认值 -1 一致）
constexpr int OID_JAR_A          = 101; // 陶罐 A（材质 4）
constexpr int OID_JADE_B         = 102; // 玉器 B（材质 2）
constexpr int OID_MIRROR         = 103; // 古镜镜面（材质 5）
constexpr int OID_BLOCKER        = 104; // B 区挡光台（材质 8）
constexpr int OID_DING           = 105; // 青铜鼎（材质 1）
constexpr int OID_VASE           = 106; // 瓷瓶曲面 + 瓶口封盖（材质 6）
constexpr int OID_STAND_DING     = 201; // 青铜鼎展台 侧面 + 顶盖（材质 7）
constexpr int OID_STAND_VASE     = 202; // 瓷瓶展台 侧面 + 顶盖（材质 7）
constexpr int OID_STAND_MIRROR   = 203; // 古镜展台 侧面 + 顶盖（材质 7）
constexpr int OID_MURAL          = 301; // A 区壁画（材质 0）
constexpr int OID_FLOOR          = 302; // 石砖地面 / 实验二接影面（材质 3）
constexpr int OID_BACK_WALL      = 303; // 后墙（材质 3）

// 兼容两种 Museum.h：新版 Triangle 有 objectId 字段时写入字段；旧版没有时编译期跳过。
// 无论哪种，本模块都在内部表 lastObjectIds() 中留一份，供 yxj/tools 自测读取。
template <class T, class = void> struct HasObjectId : std::false_type {};
template <class T>
struct HasObjectId<T, std::void_t<decltype(std::declval<T&>().objectId)>> : std::true_type {};
constexpr bool kTriangleHasObjectId = HasObjectId<Triangle>::value;

template <class T> void writeObjectId(T& tri, int id) {
    if constexpr (HasObjectId<T>::value) tri.objectId = id;
    else (void)tri, (void)id;
}

std::vector<int>& lastObjectIds() { // 最近一次 buildScene 的逐三角形物体编号（仅 yxj 内部 / 自测用）
    static std::vector<int> ids;
    return ids;
}

// 读取第 i 个三角形的物体编号：有字段读字段，否则读内部表
// （必须写成模板：非模板函数里 if constexpr 的丢弃分支仍会被检查，旧头文件下会编译失败）
template <class T> int objectIdOf(const T& tri, std::size_t i) {
    if constexpr (HasObjectId<T>::value) {
        (void)i;
        return tri.objectId;
    } else {
        (void)tri;
        const std::vector<int>& ids = lastObjectIds();
        return i < ids.size() ? ids[i] : OID_UNASSIGNED;
    }
}
int readObjectId(const Scene& scene, std::size_t i) { return objectIdOf(scene.triangles[i], i); }

struct ObjectRecord { int objectId; int material; std::string name; int triangles; int materialMismatch; };

// 给 [first, 末尾) 这段新生成的三角形统一写入 objectId，并登记名称/材质/数量。
// first 必须在生成该物体（含封口、顶盖等附属面）之前用 scene.triangles.size() 记下。
void tagObject(Scene& scene, std::vector<ObjectRecord>& registry, std::size_t first,
               int objectId, int material, const std::string& name) {
    std::vector<int>& ids = lastObjectIds();
    ids.resize(scene.triangles.size(), OID_UNASSIGNED);
    int mismatch = 0;
    for (std::size_t i = first; i < scene.triangles.size(); ++i) {
        writeObjectId(scene.triangles[i], objectId);
        ids[i] = objectId;
        if (scene.triangles[i].material != material) ++mismatch;
    }
    registry.push_back({objectId, material, name, int(scene.triangles.size() - first), mismatch});
}

// 汇总：逐物体输出 编号/材质/三角形数，并统计未赋号、重复编号、材质不一致
void reportObjects(const Scene& scene, const std::vector<ObjectRecord>& registry) {
    lastObjectIds().resize(scene.triangles.size(), OID_UNASSIGNED);
    int unassigned = 0;
    for (std::size_t i = 0; i < scene.triangles.size(); ++i)
        if (readObjectId(scene, i) == OID_UNASSIGNED) ++unassigned;
    int duplicates = 0, mismatches = 0;
    std::cout << "[物体编号] Museum.h 的 Triangle.objectId 字段："
              << (kTriangleHasObjectId ? "存在，已写入字段" : "不存在（当前分支旧头文件），编号只记录在 yxj 内部表")
              << "\n[物体编号] 名称 | 物体编号 | 材质编号 | 三角形数\n";
    for (std::size_t r = 0; r < registry.size(); ++r) {
        const ObjectRecord& o = registry[r];
        for (std::size_t k = 0; k < r; ++k) if (registry[k].objectId == o.objectId) ++duplicates;
        mismatches += o.materialMismatch;
        std::cout << "    " << o.name << " | " << o.objectId << " | " << o.material << " | " << o.triangles
                  << (o.triangles == 0 ? "（未生成，可能资源缺失）" : "") << "\n";
    }
    std::cout << "[物体编号] 总三角形=" << scene.triangles.size() << "  未赋号=" << unassigned
              << "  重复编号=" << duplicates << "  材质不一致=" << mismatches
              << ((unassigned | duplicates | mismatches) == 0 ? "  -> OK" : "  -> 需检查") << "\n";
}

// ===========================================================================
// 1. 场景布局常量（与 mzj/Camera.cpp 现有 4 个停靠点配套；只在本文件内定义）
// ===========================================================================
constexpr float FLOOR_Y = -1.0f;          // 地面高度（沿用演示场景）
constexpr float PI = 3.14159265358979323846f;

const char* const OBJ_DING = "bronze_ding.obj";
const char* const OBJ_JAR  = "pottery_jar_a.obj";
const char* const OBJ_JADE = "jade_bi.obj";

// 模型变换位置（世界坐标）
const Vec3 DING_POS{-5.60f, 0.225f, 6.20f};    // 青铜鼎：站在展台顶面 y≈0.22 上（停靠点1 时位于壁画左侧可见）
const Vec3 VASE_POS{ 2.55f, 0.155f, 5.00f};    // 瓷瓶：站在展台顶面 y≈0.15 上
constexpr float VASE_SCALE = 1.25f;
const Vec3 JADE_POS{14.00f, FLOOR_Y, 2.80f};   // 玉器 B：OBJ 内底座在 y=0，平移到地面
const Vec3 JADE_CENTER{14.00f, -0.20f, 2.80f}; // 玉器 B 的玉璧中心（供光追求交参考）
// 镜面反射瞄准点：玉璧环面上的一点（局部半径 0.36，在内孔 0.19 与外缘 0.58 之间；
// 玉器绕 Y 轴旋转后局部 +X 指向 (0.622, 0, 0.783)，故偏移 (0.224, 0, 0.282)）。
// 若瞄准几何中心会从玉璧中孔穿过去，所以必须瞄准环面实体。
const Vec3 JADE_AIM{JADE_CENTER.x + 0.224f, JADE_CENTER.y, JADE_CENTER.z + 0.282f};

// 展台：Bézier 鼓形台座 (x, topY, z, height, radiusScale)
struct StandSpec { Vec3 center; float height; float radiusScale; };
const StandSpec DING_STAND{{-5.60f, 0.22f, 6.20f}, 1.22f, 1.00f};
const StandSpec VASE_STAND{{ 2.55f, 0.15f, 5.00f}, 1.15f, 1.00f};

// C 区：古镜、陶罐 A、玉器 B
const Vec3 CAM_STOP3{8.0f, 0.0f, 0.0f};              // mzj/Camera.cpp 的第 3 个停靠点
const Vec3 MIRROR_CENTER{10.60f, 0.60f, 5.50f};      // 古镜中心
constexpr float MIRROR_RADIUS = 0.90f;
const StandSpec MIRROR_STAND{{10.60f, -0.32f, 5.50f}, 0.68f, 0.95f};

// B 区：实验二接影面采样点 P（位于石砖地面 y=-1 上）与挡光展台
const Vec3 RECEIVER_P{4.00f, FLOOR_Y, 6.00f};
constexpr float BLOCKER_Z = 4.80f;                    // 挡光展台中心 z（固定）
const Vec3 BLOCKER_HALF{0.35f, 0.60f, 0.30f};         // 半长：0.70 × 1.20 × 0.60，中心 y=-0.4，顶面 y=0.20
const float BLOCKER_DEFAULT_X = 1.5f + (RECEIVER_P.x - 1.5f) * (BLOCKER_Z - 0.8f) / (RECEIVER_P.z - 0.8f);

// ===========================================================================
// 2. 自编 CPU 4×4 齐次矩阵：平移、缩放、绕轴旋转、点变换、法线变换
//    负责人：杨鑫杰
// ===========================================================================
struct Mat4 { float m[4][4]; };

Mat4 identity4() {
    Mat4 r{};
    for (int i = 0; i < 4; ++i) r.m[i][i] = 1.0f;
    return r;
}

Mat4 multiply(const Mat4& a, const Mat4& b) { // 结果 = a * b（先施加 b，再施加 a）
    Mat4 r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            float s = 0.0f;
            for (int k = 0; k < 4; ++k) s += a.m[i][k] * b.m[k][j];
            r.m[i][j] = s;
        }
    return r;
}

Mat4 translate4(Vec3 t) {
    Mat4 r = identity4();
    r.m[0][3] = t.x; r.m[1][3] = t.y; r.m[2][3] = t.z;
    return r;
}

Mat4 scale4(Vec3 s) {
    Mat4 r = identity4();
    r.m[0][0] = s.x; r.m[1][1] = s.y; r.m[2][2] = s.z;
    return r;
}

// 绕任意过原点单位轴 axis 旋转 angle 弧度（Rodrigues 公式）
Mat4 rotateAxis4(Vec3 axis, float angle) {
    const Vec3 a = unit(axis);
    const float c = std::cos(angle), s = std::sin(angle), t = 1.0f - c;
    Mat4 r = identity4();
    r.m[0][0] = c + a.x * a.x * t;        r.m[0][1] = a.x * a.y * t - a.z * s; r.m[0][2] = a.x * a.z * t + a.y * s;
    r.m[1][0] = a.y * a.x * t + a.z * s;  r.m[1][1] = c + a.y * a.y * t;       r.m[1][2] = a.y * a.z * t - a.x * s;
    r.m[2][0] = a.z * a.x * t - a.y * s;  r.m[2][1] = a.z * a.y * t + a.x * s; r.m[2][2] = c + a.z * a.z * t;
    return r;
}

// 把单位向量 from 旋到 to 的最短旋转（绕 cross(from,to) 转 acos(dot)）
Mat4 rotateFromTo4(Vec3 from, Vec3 to) {
    const Vec3 f = unit(from), g = unit(to);
    const Vec3 axis = cross(f, g);
    const float s = std::sqrt(std::max(dot(axis, axis), 0.0f));
    const float c = std::clamp(dot(f, g), -1.0f, 1.0f);
    if (s < 1.e-6f) {
        if (c > 0.0f) return identity4();
        Vec3 ortho = std::abs(f.x) < 0.9f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
        return rotateAxis4(unit(cross(f, ortho)), PI);
    }
    return rotateAxis4(axis, std::atan2(s, c));
}

// 点变换：p' = (M * (p,1)^T) 的前三分量
Vec3 transformPoint(const Mat4& M, Vec3 p) {
    return {
        M.m[0][0] * p.x + M.m[0][1] * p.y + M.m[0][2] * p.z + M.m[0][3],
        M.m[1][0] * p.x + M.m[1][1] * p.y + M.m[1][2] * p.z + M.m[1][3],
        M.m[2][0] * p.x + M.m[2][1] * p.y + M.m[2][2] * p.z + M.m[2][3]
    };
}

// 法线变换：n' = normalize( (A^{-1})^T * n )，A 为 M 的左上 3×3。
// 对旋转/均匀缩放它与 A*n 同向；对非均匀缩放必须用逆转置，否则法线不再垂直于表面。
Vec3 transformNormal(const Mat4& M, Vec3 n) {
    const Vec3 c0{M.m[0][0], M.m[1][0], M.m[2][0]}; // 第 0 列
    const Vec3 c1{M.m[0][1], M.m[1][1], M.m[2][1]}; // 第 1 列
    const Vec3 c2{M.m[0][2], M.m[1][2], M.m[2][2]}; // 第 2 列
    // A^{-1} 的三行分别是 (c1×c2)/det、(c2×c0)/det、(c0×c1)/det，
    // 因此 (A^{-1})^T n = Σ_j n_j · (A^{-1} 的第 j 行)。
    const Vec3 r0 = cross(c1, c2), r1 = cross(c2, c0), r2 = cross(c0, c1);
    const float det = dot(c0, r0);
    if (std::abs(det) < 1.e-20f) return unit(n); // 退化变换兜底（本场景不会发生）
    const Vec3 invT = (r0 * n.x + r1 * n.y + r2 * n.z) * (1.0f / det);
    return unit(invT);
}

// 组合变换：先缩放 scale，再旋转 rot，最后平移 pos
Mat4 modelMatrix(Vec3 pos, Vec3 scale, const Mat4& rot = identity4()) {
    return multiply(translate4(pos), multiply(rot, scale4(scale)));
}

// ===========================================================================
// 3. OBJ 解析：先按“面 + 角点属性（v / vt / vn 索引）”保存，再展开为 Triangle
//    负责人：杨鑫杰
// ===========================================================================
struct ObjCorner { int v = 0, vt = 0, vn = 0; }; // 0 表示缺省；1 起始；负数已换算为绝对下标
struct ObjFace { std::vector<ObjCorner> corners; };
struct ObjMesh {
    std::vector<Vec3> positions;   // v
    std::vector<Vec2> texcoords;   // vt（本项目约定 v 轴向下，原点左上）
    std::vector<Vec3> normals;     // vn
    std::vector<ObjFace> faces;    // 每个面的各角点属性索引
};

bool parseObjCorner(const std::string& token, ObjCorner& out) {
    // 支持 v、v/vt、v//vn、v/vt/vn 四种写法；空字段（如 v//vn 的 vt）记为 0（缺省）
    int idx[3] = {0, 0, 0};
    int field = 0;
    std::size_t start = 0;
    for (;;) {
        const std::size_t slash = token.find('/', start);
        const std::string part = token.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (part.empty()) {
            if (field == 0) return false;          // 位置索引不能为空
        } else {
            try { idx[field] = std::stoi(part); } catch (...) { return false; }
        }
        if (slash == std::string::npos) break;
        ++field;
        if (field > 2) return false;               // 最多三段 v/vt/vn
        start = slash + 1;
    }
    if (idx[0] == 0) return false;                  // 位置索引必须非 0
    out.v = idx[0]; out.vt = idx[1]; out.vn = idx[2];
    return true;
}

// 解析 OBJ 文本为“面 + 角点”结构。若索引越界或面角点数不足 3，返回 false 并写 error。
bool loadObj(const std::string& path, ObjMesh& mesh, std::string& error) {
    std::ifstream in(path);
    if (!in) { error = "无法打开文件 " + path; return false; }
    mesh = ObjMesh{};
    std::string line;
    int lineNo = 0;
    while (std::getline(in, line)) {
        ++lineNo;
        const std::size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        std::istringstream ss(line);
        std::string tag;
        if (!(ss >> tag)) continue;
        if (tag == "v") {
            Vec3 p{};
            if (!(ss >> p.x >> p.y >> p.z)) { error = path + " 第 " + std::to_string(lineNo) + " 行 v 顶点格式错误"; return false; }
            mesh.positions.push_back(p);
        } else if (tag == "vt") {
            Vec2 t{};
            if (!(ss >> t.x >> t.y)) { error = path + " 第 " + std::to_string(lineNo) + " 行 vt 纹理坐标格式错误"; return false; }
            mesh.texcoords.push_back(t);
        } else if (tag == "vn") {
            Vec3 n{};
            if (!(ss >> n.x >> n.y >> n.z)) { error = path + " 第 " + std::to_string(lineNo) + " 行 vn 法线格式错误"; return false; }
            mesh.normals.push_back(n);
        } else if (tag == "f") {
            ObjFace face;
            std::string token;
            while (ss >> token) {
                ObjCorner c;
                if (!parseObjCorner(token, c)) { error = path + " 第 " + std::to_string(lineNo) + " 行面角点格式错误: " + token; return false; }
                face.corners.push_back(c);
            }
            if (face.corners.size() < 3) { error = path + " 第 " + std::to_string(lineNo) + " 行面少于 3 个角点"; return false; }
            mesh.faces.push_back(std::move(face));
        }
        // 其余 o / g / s / usemtl / mtllib 等不影响本模块的几何解析，忽略。
    }
    // 索引检查：OBJ 索引从 1 开始；负数表示从当前列表末尾倒数（-1 = 最后一个）
    const int nv = int(mesh.positions.size()), nt = int(mesh.texcoords.size()), nn = int(mesh.normals.size());
    for (ObjFace& f : mesh.faces) {
        for (ObjCorner& c : f.corners) {
            auto resolve = [](int& idx, int count) -> bool {
                if (idx > 0) { if (idx > count) return false; return true; }
                if (idx < 0) { idx = count + idx + 1; return idx >= 1 && idx <= count; }
                return true;
            };
            if (!resolve(c.v, nv) || !resolve(c.vt, nt) || !resolve(c.vn, nn)) {
                error = path + " 存在越界的 v/vt/vn 索引";
                return false;
            }
        }
    }
    return true;
}

// 收集的统计信息，便于控制台报告
struct ObjStats { int positions = 0, texcoords = 0, normals = 0, faces = 0, triangles = 0, fallbackNormals = 0, missingUv = 0; };

// 计算缺失法线的兜底：按位置下标累加面积加权面法线（平滑法线）
std::vector<Vec3> computeFallbackNormals(const ObjMesh& mesh) {
    std::vector<Vec3> acc(mesh.positions.size(), Vec3{0, 0, 0});
    for (const ObjFace& f : mesh.faces) {
        const Vec3& p0 = mesh.positions[std::size_t(f.corners[0].v - 1)];
        for (std::size_t i = 1; i + 1 < f.corners.size(); ++i) {
            const Vec3& p1 = mesh.positions[std::size_t(f.corners[i].v - 1)];
            const Vec3& p2 = mesh.positions[std::size_t(f.corners[i + 1].v - 1)];
            const Vec3 fn = cross(p1 - p0, p2 - p0); // 面积加权
            acc[std::size_t(f.corners[0].v - 1)]  = acc[std::size_t(f.corners[0].v - 1)] + fn;
            acc[std::size_t(f.corners[i].v - 1)]  = acc[std::size_t(f.corners[i].v - 1)] + fn;
            acc[std::size_t(f.corners[i + 1].v - 1)] = acc[std::size_t(f.corners[i + 1].v - 1)] + fn;
        }
    }
    for (Vec3& n : acc) {
        if (dot(n, n) < 1.e-20f) n = {0, 1, 0};
        else n = unit(n);
    }
    return acc;
}

// 展开：把“面 + 角点索引”按扇形三角化，逐角点取 位置/UV/法线，经模型矩阵变换后生成 Triangle。
// 多边形（四边形等）以 corners[0] 为公共顶点三角化为 (0, i, i+1)。
std::vector<Triangle> expandObj(const ObjMesh& mesh, int material, const Mat4& model, ObjStats& stats) {
    std::vector<Triangle> tris;
    const std::vector<Vec3> fallback = computeFallbackNormals(mesh);
    auto resolveCorner = [&](const ObjCorner& c) -> Vertex {
        Vertex out;
        out.pos = transformPoint(model, mesh.positions[std::size_t(c.v - 1)]);
        if (c.vt > 0) out.uv = mesh.texcoords[std::size_t(c.vt - 1)];
        else { out.uv = {0.0f, 0.0f}; ++stats.missingUv; }
        Vec3 n;
        if (c.vn > 0) n = mesh.normals[std::size_t(c.vn - 1)];
        else { n = fallback[std::size_t(c.v - 1)]; ++stats.fallbackNormals; }
        out.normal = transformNormal(model, n); // 归一化 + 逆转置
        return out;
    };
    for (const ObjFace& f : mesh.faces) {
        const Vertex a = resolveCorner(f.corners[0]);
        for (std::size_t i = 1; i + 1 < f.corners.size(); ++i) {
            const Vertex b = resolveCorner(f.corners[i]);
            const Vertex c = resolveCorner(f.corners[i + 1]);
            tris.push_back({a, b, c, material});
        }
    }
    stats.positions = int(mesh.positions.size());
    stats.texcoords = int(mesh.texcoords.size());
    stats.normals = int(mesh.normals.size());
    stats.faces = int(mesh.faces.size());
    stats.triangles = int(tris.size());
    return tris;
}

// 只在 3 个相对路径中查找模型（当前目录=仓库根 / mzj / mzj/build/Release）
bool loadExhibit(const char* fileName, int material, const Mat4& model, const char* label,
                 Scene& scene, std::string& usedRelativePath) {
    static const char* const prefixes[] = {"yxj/models/", "../yxj/models/", "../../yxj/models/"};
    std::string tried, error;
    for (const char* prefix : prefixes) {
        const std::string rel = std::string(prefix) + fileName;
        tried += (tried.empty() ? "" : " | ") + rel;
        ObjMesh mesh;
        if (!loadObj(rel, mesh, error)) {
            if (mesh.faces.empty() && error.rfind("无法打开文件", 0) == 0) continue; // 换下一个相对前缀
            std::cerr << "[OBJ][错误] " << label << " " << error << "\n";
            return false;
        }
        ObjStats stats;
        const std::vector<Triangle> tris = expandObj(mesh, material, model, stats);
        scene.triangles.insert(scene.triangles.end(), tris.begin(), tris.end());
        usedRelativePath = rel;
        std::cout << "[OBJ] " << label << " 加载 \"" << rel << "\"  材质=" << material
                  << "  v=" << stats.positions << " vt=" << stats.texcoords << " vn=" << stats.normals
                  << "  原始面=" << stats.faces << "  展开三角形=" << stats.triangles
                  << "  缺省UV角点=" << stats.missingUv << "  缺失法线兜底角点=" << stats.fallbackNormals << "\n";
        return true;
    }
    std::cerr << "[OBJ][缺少资源] " << label << " 未找到（已尝试相对路径：" << tried << "）\n";
    return false;
}

// ===========================================================================
// 4. 基本几何辅助：面片、盒子、圆盘（全部 CPU 生成 Vertex/Triangle）
// ===========================================================================
// 按给定法线自动纠正绕序：保证 cross(b-a, c-a) 与顶点法线同向（正面朝外/朝观察者）
void addOrientedTri(Scene& scene, const Vertex& a, const Vertex& b, const Vertex& c, int material) {
    const Vec3 geom = cross(b.pos - a.pos, c.pos - a.pos);
    const Vec3 nrm = a.normal + b.normal + c.normal;
    if (dot(geom, nrm) < 0.0f) scene.triangles.push_back({a, c, b, material});
    else scene.triangles.push_back({a, b, c, material});
}

// 四边形 a-b-c-d：a 左上、b 右上、c 右下、d 左下（UV 原点左上），法线 = cross(b-a, c-a)
void addQuad(Scene& scene, Vec3 a, Vec3 b, Vec3 c, Vec3 d, int material, Vec2 ua, Vec2 ub, Vec2 uc, Vec2 ud) {
    const Vec3 n = unit(cross(b - a, c - a));
    const Vertex A{a, ua, n}, B{b, ub, n}, C{c, uc, n}, D{d, ud, n};
    scene.triangles.push_back({A, B, C, material});
    scene.triangles.push_back({A, C, D, material});
}

// 轴对齐盒子（挡光展台）：每个面独立法线，UV 0..1，顶点顺序保证朝外
void addBox(Scene& scene, Vec3 center, Vec3 half, int material) {
    const float x0 = center.x - half.x, x1 = center.x + half.x;
    const float y0 = center.y - half.y, y1 = center.y + half.y;
    const float z0 = center.z - half.z, z1 = center.z + half.z;
    const Vec2 uv0{0, 0}, uv1{1, 0}, uv2{1, 1}, uv3{0, 1};
    // +X
    addQuad(scene, {x1, y1, z0}, {x1, y1, z1}, {x1, y0, z1}, {x1, y0, z0}, material, uv0, uv1, uv2, uv3);
    // -X
    addQuad(scene, {x0, y1, z1}, {x0, y1, z0}, {x0, y0, z0}, {x0, y0, z1}, material, uv0, uv1, uv2, uv3);
    // +Y（顶面）
    addQuad(scene, {x0, y1, z1}, {x1, y1, z1}, {x1, y1, z0}, {x0, y1, z0}, material, uv0, uv1, uv2, uv3);
    // -Y（底面）
    addQuad(scene, {x0, y0, z0}, {x1, y0, z0}, {x1, y0, z1}, {x0, y0, z1}, material, uv0, uv1, uv2, uv3);
    // +Z（从 +Z 侧看：屏幕右为 -X，故左上角是 (x1,y1)）
    addQuad(scene, {x1, y1, z1}, {x0, y1, z1}, {x0, y0, z1}, {x1, y0, z1}, material, uv0, uv1, uv2, uv3);
    // -Z（从 -Z 侧看：屏幕右为 +X）
    addQuad(scene, {x0, y1, z0}, {x1, y1, z0}, {x1, y0, z0}, {x0, y0, z0}, material, uv0, uv1, uv2, uv3);
}

// 圆盘（三角扇）：法线 normal，UV 采用平面映射（原点左上）
void addDisc(Scene& scene, Vec3 center, Vec3 normal, float radius, int segments, int material, float uvRadius = 0.48f) {
    const Vec3 n = unit(normal);
    Vec3 ex = cross(n, Vec3{0, 1, 0});
    if (dot(ex, ex) < 1.e-8f) ex = Vec3{1, 0, 0};
    ex = unit(ex);                 // 盘面“右”
    const Vec3 ey = unit(cross(ex, n)); // 盘面“上”
    std::vector<Vertex> ring;
    ring.reserve(std::size_t(segments));
    for (int i = 0; i < segments; ++i) {
        const float th = 2.0f * PI * float(i) / float(segments);
        const float cx = std::cos(th), sy = std::sin(th);
        ring.push_back({center + ex * (radius * cx) + ey * (radius * sy),
                        {0.5f + uvRadius * cx, 0.5f - uvRadius * sy}, n});
    }
    const Vertex c{center, {0.5f, 0.5f}, n};
    for (int i = 0; i < segments; ++i)
        addOrientedTri(scene, c, ring[std::size_t(i)], ring[std::size_t((i + 1) % segments)], material);
}

// ===========================================================================
// 5. CPU Bézier 曲面采样（瓷瓶 + 展台）
//    负责人：杨鑫杰
//    原理：一张双三次 Bézier 曲面片由 4×4 控制点定义
//      P(u,v) = Σ_i Σ_j B_i^3(u) B_j^3(v) P[i][j]
//    切向量：dP/du = Σ Σ B'_i(u) B_j(v) P[i][j]，dP/dv 同理；
//    参数曲面法线 n = normalize( cross(dP/dv, dP/du) )（本场景取该方向朝外）。
//    旋转体（瓷瓶/展台）用 4 段三次 Bézier 圆弧（每段 90°）沿环向，
//    母线（侧面轮廓）用 1~3 段三次 Bézier 曲线；两者张量积得到 4×段数 张曲面片。
// ===========================================================================
struct BezierPatch { Vec3 cp[4][4]; }; // cp[i][j]：i 沿 u（环向），j 沿 v（母线）

void bezierBasis3(float t, float b[4]) {
    const float s = 1.0f - t;
    b[0] = s * s * s;
    b[1] = 3.0f * t * s * s;
    b[2] = 3.0f * t * t * s;
    b[3] = t * t * t;
}

void bezierBasisDeriv3(float t, float d[4]) {
    const float s = 1.0f - t;
    d[0] = -3.0f * s * s;
    d[1] = 3.0f * s * s - 6.0f * t * s;
    d[2] = 6.0f * t * s - 3.0f * t * t;
    d[3] = 3.0f * t * t;
}

Vec3 evalPatch(const BezierPatch& p, float u, float v) {
    float bu[4], bv[4];
    bezierBasis3(u, bu);
    bezierBasis3(v, bv);
    Vec3 pos{0, 0, 0};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            pos = pos + p.cp[i][j] * (bu[i] * bv[j]);
    return pos;
}

Vec3 evalPatchNormal(const BezierPatch& p, float u, float v) {
    float bu[4], bv[4], du[4], dv[4];
    bezierBasis3(u, bu);
    bezierBasis3(v, bv);
    bezierBasisDeriv3(u, du);
    bezierBasisDeriv3(v, dv);
    Vec3 tU{0, 0, 0}, tV{0, 0, 0};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) {
            tU = tU + p.cp[i][j] * (du[i] * bv[j]);
            tV = tV + p.cp[i][j] * (bu[i] * dv[j]);
        }
    const Vec3 n = cross(tV, tU); // 朝外
    return unit(n);
}

// 1/4 圆弧的三次 Bézier 控制点（单位圆，XY 平面）：k = 4/3 * tan(pi/8) ≈ 0.55228475
std::array<Vec2, 4> quarterArc(int quarter) {
    const float k = 0.5522847498f;
    const float a0 = float(quarter) * (PI * 0.5f);
    const float a1 = a0 + PI * 0.5f;
    const float c0 = std::cos(a0), s0 = std::sin(a0), c1 = std::cos(a1), s1 = std::sin(a1);
    return {Vec2{c0, s0}, Vec2{c0 - k * s0, s0 + k * c0}, Vec2{c1 + k * s1, s1 - k * c1}, Vec2{c1, s1}};
}

// 由母线各段控制点 [(r,y) × 4] 生成绕竖直轴旋转的 4×段数 张 Bézier 曲面片
std::vector<BezierPatch> makeRevolvedPatches(const std::vector<std::array<Vec2, 4>>& profileSegments,
                                             Vec2 centerXZ, float rScale, float yScale, float yOffset) {
    std::vector<BezierPatch> patches;
    for (std::size_t seg = 0; seg < profileSegments.size(); ++seg) {
        for (int q = 0; q < 4; ++q) {
            const std::array<Vec2, 4> arc = quarterArc(q);
            BezierPatch patch;
            for (int i = 0; i < 4; ++i) {
                for (int j = 0; j < 4; ++j) {
                    const float r = profileSegments[seg][std::size_t(j)].x * rScale;
                    const float y = profileSegments[seg][std::size_t(j)].y * yScale + yOffset;
                    patch.cp[i][j] = {centerXZ.x + r * arc[std::size_t(i)].x, y, centerXZ.y + r * arc[std::size_t(i)].y};
                }
            }
            patches.push_back(patch);
        }
    }
    return patches;
}

// 把一张曲面片按 nu×nv 细分采样为四边形，每个四边形拆成 2 个 Triangle（共享顶点数据，逐顶点位置/法线/UV）
void addBezierPatch(Scene& scene, const BezierPatch& patch, int nu, int nv, int material,
                    float uBase, float uSpan, float vBase, float vSpan) {
    std::vector<Vertex> grid(std::size_t(nu + 1) * std::size_t(nv + 1));
    for (int k = 0; k <= nu; ++k) {
        const float s = float(k) / float(nu);
        const float u = s;
        for (int l = 0; l <= nv; ++l) {
            const float t = float(l) / float(nv);
            const float v = t;
            Vertex& vert = grid[std::size_t(k) * std::size_t(nv + 1) + std::size_t(l)];
            vert.pos = evalPatch(patch, u, v);
            vert.normal = evalPatchNormal(patch, u, v);
            // UV 原点在左上：母线顶部 v 小、底部 v 大；环向 u 沿一段圆弧累加
            vert.uv = {uBase + uSpan * s, 1.0f - (vBase + vSpan * t)};
        }
    }
    auto at = [&](int k, int l) -> const Vertex& {
        return grid[std::size_t(k) * std::size_t(nv + 1) + std::size_t(l)];
    };
    for (int k = 0; k < nu; ++k) {
        for (int l = 0; l < nv; ++l) {
            // 顶点顺序 (u,v) -> (u,v+1) -> (u+1,v)：cross(dP/dv, dP/du) 与法线同向
            const Vertex& A = at(k, l);
            const Vertex& B = at(k, l + 1);
            const Vertex& C = at(k + 1, l);
            const Vertex& D = at(k + 1, l + 1);
            scene.triangles.push_back({A, B, C, material});
            scene.triangles.push_back({C, B, D, material});
        }
    }
}

// 生成整套旋转 Bézier 曲面（4 圆弧 × 各母线段的曲面片），返回新增三角形数
int addRevolvedBezier(Scene& scene, const std::vector<std::array<Vec2, 4>>& profileSegments,
                      Vec2 centerXZ, float rScale, float yScale, float yOffset,
                      int nu, int nv, int material) {
    const int before = int(scene.triangles.size());
    const std::vector<BezierPatch> patches = makeRevolvedPatches(profileSegments, centerXZ, rScale, yScale, yOffset);
    const int segs = int(profileSegments.size());
    for (int p = 0; p < int(patches.size()); ++p) {
        const int seg = p / 4;      // 母线第几段
        const int q = p % 4;        // 环向第几段圆弧
        addBezierPatch(scene, patches[std::size_t(p)], nu, nv, material,
                       float(q) * 0.25f, 0.25f, float(seg) / float(segs), 1.0f / float(segs));
    }
    return int(scene.triangles.size()) - before;
}

// 独立于三角形生成，统计给定细分数下采样顶点的包围盒与最大径向半径（用于对比“轮廓变化”）
struct BezierOutline { long long triangles = 0; Vec3 bmin{1e9f, 1e9f, 1e9f}, bmax{-1e9f, -1e9f, -1e9f}; float maxRadius = 0.0f; };
BezierOutline bezierOutline(const std::vector<std::array<Vec2, 4>>& profileSegments, Vec2 centerXZ,
                            float rScale, float yScale, float yOffset, int nu, int nv) {
    BezierOutline out;
    const std::vector<BezierPatch> patches = makeRevolvedPatches(profileSegments, centerXZ, rScale, yScale, yOffset);
    out.triangles = (long long)patches.size() * nu * nv * 2;
    for (const BezierPatch& p : patches) {
        for (int k = 0; k <= nu; ++k) {
            for (int l = 0; l <= nv; ++l) {
                const Vec3 q = evalPatch(p, float(k) / float(nu), float(l) / float(nv));
                out.bmin.x = std::min(out.bmin.x, q.x); out.bmin.y = std::min(out.bmin.y, q.y); out.bmin.z = std::min(out.bmin.z, q.z);
                out.bmax.x = std::max(out.bmax.x, q.x); out.bmax.y = std::max(out.bmax.y, q.y); out.bmax.z = std::max(out.bmax.z, q.z);
                const float dx = q.x - centerXZ.x, dz = q.z - centerXZ.y;
                out.maxRadius = std::max(out.maxRadius, std::sqrt(dx * dx + dz * dz));
            }
        }
    }
    return out;
}

// 瓷瓶母线：3 段三次 Bézier（r,y），从瓶底到瓶口；鼓腹、束颈、撇口
const std::vector<std::array<Vec2, 4>> VASE_PROFILE = {
    {{{0.20f, 0.00f}, {0.24f, 0.04f}, {0.42f, 0.16f}, {0.47f, 0.46f}}},
    {{{0.47f, 0.46f}, {0.52f, 0.82f}, {0.20f, 0.92f}, {0.16f, 1.16f}}},
    {{{0.16f, 1.16f}, {0.13f, 1.28f}, {0.12f, 1.34f}, {0.21f, 1.44f}}}
};
constexpr float VASE_TOP_RADIUS = 0.21f;   // 瓶口半径（局部）
constexpr float VASE_HEIGHT = 1.44f;       // 瓶高（局部，未乘缩放）

// 展台母线：2 段三次 Bézier，底部略外撇、中段收腰、顶部承台。
// 母线用 yUnit∈[0,1]（0 顶、1 底）表示，生成时映射到世界 y = topY - yUnit * height
const std::vector<std::array<Vec2, 4>> STAND_PROFILE = {
    {{{0.68f, 1.00f}, {0.76f, 0.86f}, {0.74f, 0.62f}, {0.56f, 0.45f}}},
    {{{0.56f, 0.45f}, {0.50f, 0.37f}, {0.54f, 0.14f}, {0.64f, 0.00f}}}
};
constexpr float STAND_TOP_RADIUS = 0.64f;

// ===========================================================================
// 6. 参数配置（默认值 + 环境变量覆盖，日志输出默认→实际）
// ===========================================================================
struct SceneConfig {
    int vaseNu = 16, vaseNv = 10;     // 瓷瓶：环向 16 × 母线 10
    int standNu = 14, standNv = 5;    // 展台：环向 14 × 母线 5
    float blockerX = BLOCKER_DEFAULT_X;
    float jarAOffsetX = 0.0f;         // 陶罐 A 移开量（沿 +X）；0 = 复位
    Vec3 light{1.5f, 2.4f, 0.8f};     // 暖色点光源位置

    bool fromEnv[9] = {false, false, false, false, false, false, false, false, false};
};

bool readEnvFloat(const char* name, float& value) {
    const char* raw = std::getenv(name);
    if (!raw || !*raw) return false;
    char* end = nullptr;
    const float v = std::strtof(raw, &end);
    if (end == raw || !std::isfinite(v)) return false;
    value = v;
    return true;
}

bool readEnvInt(const char* name, int& value) {
    float f = 0.0f;
    if (!readEnvFloat(name, f)) return false;
    value = int(std::lround(f));
    return true;
}

SceneConfig readConfig() {
    SceneConfig c;
    int v = 0;
    if (readEnvInt("YXJ_VASE_NU", v))  { c.vaseNu = std::clamp(v, 4, 96);   c.fromEnv[0] = true; }
    if (readEnvInt("YXJ_VASE_NV", v))  { c.vaseNv = std::clamp(v, 2, 64);   c.fromEnv[1] = true; }
    if (readEnvInt("YXJ_STAND_NU", v)) { c.standNu = std::clamp(v, 4, 64);  c.fromEnv[2] = true; }
    if (readEnvInt("YXJ_STAND_NV", v)) { c.standNv = std::clamp(v, 2, 32);  c.fromEnv[3] = true; }
    float f = 0.0f;
    if (readEnvFloat("YXJ_BLOCKER_X", f))    { c.blockerX = f;             c.fromEnv[4] = true; }
    if (readEnvFloat("YXJ_JAR_A_OFFSET", f)) { c.jarAOffsetX = f;          c.fromEnv[5] = true; }
    if (readEnvFloat("YXJ_LIGHT_X", f))      { c.light.x = f;              c.fromEnv[6] = true; }
    if (readEnvFloat("YXJ_LIGHT_Y", f))      { c.light.y = f;              c.fromEnv[7] = true; }
    if (readEnvFloat("YXJ_LIGHT_Z", f))      { c.light.z = f;              c.fromEnv[8] = true; }
    return c;
}

void logParam(const char* envName, const char* label, float def, float actual, bool changed) {
    if (changed) {
        std::cout << "[参数][已修改] " << envName << " " << label << ": 默认 " << def << " -> 实际 " << actual
                  << "  (变化量 " << (actual - def) << ")\n";
    } else {
        std::cout << "[参数][默认]   " << envName << " " << label << " = " << actual << "\n";
    }
}

// 古镜法线：取 (镜心->相机) 与 (镜心->玉璧环面瞄准点) 两个单位方向的角平分线，
// 使“相机->镜心”的反射光线恰好指向玉器 B 的环面（镜面反射定律 r = d - 2(d·n)n）。
Vec3 mirrorNormal() {
    const Vec3 toEye = unit(CAM_STOP3 - MIRROR_CENTER);
    const Vec3 toJade = unit(JADE_AIM - MIRROR_CENTER);
    return unit(toEye + toJade);
}

// 陶罐 A 的默认底座位置：在镜心 M 沿“M->玉器B 瞄准点”方向 s=2.8 处，恰好落在反射光线上
constexpr float JAR_A_RAY_S = 2.8f;
Vec3 jarAPosition() {
    const Vec3 dir = unit(JADE_AIM - MIRROR_CENTER);
    return {MIRROR_CENTER.x + dir.x * JAR_A_RAY_S, FLOOR_Y, MIRROR_CENTER.z + dir.z * JAR_A_RAY_S};
}

} // namespace

// ===========================================================================
// 7. 唯一对外入口 buildScene()
//    负责人：杨鑫杰
//    输入：无参数；资源来自 yxj/models/*.obj 与环境变量（可选）
//    功能：按“壁画 → 地面/墙体 → OBJ 展品与展台 → 瓷瓶 → B 区挡光展台 → C 区古镜/陶罐A/玉器B”
//          顺序装配场景，并打印加载与参数日志
//    输出：Scene（triangles + light），返回给 mzj/app/Main.cpp 的 frame.scene
//    调用者：mzj/app/Main.cpp 的 main() / checkDemo()
// ===========================================================================
Scene buildScene() {
    Scene scene;
    const SceneConfig cfg = readConfig();
    std::vector<ObjectRecord> objects;   // 本次装配的物体登记表
    lastObjectIds().clear();
    std::size_t first = 0;               // 每个物体生成前的三角形数，用于给新增范围赋号

    std::cout << "================ 杨鑫杰 · 场景模块 buildScene() ================\n";

    // ---- 7.1 A 区：倾斜纹理壁画（必须是第 1、2 个三角形！）----
    // 保留 mzj/demo/Scene.cpp 的原始几何与 UV：AB 边用于实验一跨近裁剪平面，
    // Raster.cpp / ClipTexture.cpp / Main.cpp 的测试边与 --check 都取 triangles.front()。
    // 第 1 个三角形：A(-1.1,0.5,1.5) B(1.1,0.5,3.5) C(1.1,-0.5,3.5)，UV 分别 (0,0)(1,0)(1,1)。
    // 第 2 个三角形：A C D，D(-1.1,-0.5,1.5) UV(0,1)。
    first = scene.triangles.size();
    addQuad(scene, {-1.1f, 0.5f, 1.5f}, {1.1f, 0.5f, 3.5f}, {1.1f, -0.5f, 3.5f}, {-1.1f, -0.5f, 1.5f},
            MAT_MURAL, {0, 0}, {1, 0}, {1, 1}, {0, 1});
    tagObject(scene, objects, first, OID_MURAL, MAT_MURAL, "A区壁画");

    // ---- 7.2 仿古石砖地面（实验二接影面，带 UV）+ 后墙：同材质 3，不同物体编号 ----
    first = scene.triangles.size();
    addQuad(scene, {-14.0f, FLOOR_Y, 14.0f}, {26.0f, FLOOR_Y, 14.0f}, {26.0f, FLOOR_Y, -8.0f}, {-14.0f, FLOOR_Y, -8.0f},
            MAT_BRICK, {0, 0}, {1.4f, 0}, {1.4f, 1.0f}, {0, 1.0f});
    tagObject(scene, objects, first, OID_FLOOR, MAT_BRICK, "石砖地面(接影面)");
    first = scene.triangles.size();
    addQuad(scene, {-14.0f, 7.0f, 13.5f}, {26.0f, 7.0f, 13.5f}, {26.0f, FLOOR_Y, 13.5f}, {-14.0f, FLOOR_Y, 13.5f},
            MAT_BRICK, {0, 0}, {1.4f, 0}, {1.4f, 0.9f}, {0, 0.9f});
    tagObject(scene, objects, first, OID_BACK_WALL, MAT_BRICK, "后墙");

    // ---- 7.3 点光源（暖色点光源位置；暖色系数由 shade() 模块实现）----
    scene.light = cfg.light;

    // ---- 7.4 三个 OBJ 展品（相对路径 + 自编模型变换）----
    const Mat4 dingModel  = modelMatrix(DING_POS, Vec3{1.0f, 1.0f, 1.0f});                 // 平移放置
    const Mat4 jarModel   = modelMatrix(jarAPosition() + Vec3{cfg.jarAOffsetX, 0.0f, 0.0f},
                                        Vec3{1.0f, 1.0f, 1.0f});                            // 平移（+ 移开量）
    // 玉器 B：绕 Y 轴旋转，使模型正面 +Z 朝向古镜（只取水平方向，底座保持竖直），再平移到地面
    const Mat4 jadeRot   = rotateFromTo4(Vec3{0.0f, 0.0f, 1.0f}, unit(Vec3{MIRROR_CENTER.x - JADE_CENTER.x, 0.0f, MIRROR_CENTER.z - JADE_CENTER.z}));
    const Mat4 jadeModel = modelMatrix(JADE_POS, Vec3{1.0f, 1.0f, 1.0f}, jadeRot);
    std::string usedDing, usedJar, usedJade;
    first = scene.triangles.size();
    bool okDing = loadExhibit(OBJ_DING, MAT_BRONZE, dingModel, "青铜鼎", scene, usedDing);
    tagObject(scene, objects, first, OID_DING, MAT_BRONZE, "青铜鼎(OBJ)");
    first = scene.triangles.size();
    bool okJar  = loadExhibit(OBJ_JAR,  MAT_POTTERY, jarModel, "陶罐 A", scene, usedJar);
    tagObject(scene, objects, first, OID_JAR_A, MAT_POTTERY, "陶罐A(OBJ)");
    first = scene.triangles.size();
    bool okJade = loadExhibit(OBJ_JADE, MAT_JADE, jadeModel, "玉器 B", scene, usedJade);
    tagObject(scene, objects, first, OID_JADE_B, MAT_JADE, "玉器B(OBJ)");
    if (!okDing || !okJar || !okJade)
        std::cout << "[OBJ] 提示：仓库最初不含正式展品 OBJ，本工程使用 yxj/models/ 下自建的 3 个正式模型；"
                     "缺失项不会用测试三角形冒充展品。\n";

    // ---- 7.5 Bézier 曲面一：瓷瓶（可调 nu/nv）----
    const std::string vaseLabel = "瓷瓶";
    const Vec3 vaseTopCenter{VASE_POS.x, VASE_POS.y + VASE_HEIGHT * VASE_SCALE, VASE_POS.z};
    first = scene.triangles.size();
    const int vaseTris = addRevolvedBezier(scene, VASE_PROFILE, Vec2{VASE_POS.x, VASE_POS.z},
                                           VASE_SCALE, VASE_SCALE, VASE_POS.y, cfg.vaseNu, cfg.vaseNv, MAT_PORCELAIN);
    // 瓶口封盖（避免俯视时看到内部空洞）
    addDisc(scene, vaseTopCenter, Vec3{0, 1, 0}, VASE_TOP_RADIUS * VASE_SCALE, 28, MAT_PORCELAIN);
    tagObject(scene, objects, first, OID_VASE, MAT_PORCELAIN, "瓷瓶(Bézier+瓶口封盖)");
    std::cout << "[Bézier] " << vaseLabel << "（材质 " << MAT_PORCELAIN << "，位于 (" << VASE_POS.x << ", "
              << VASE_POS.y << ", " << VASE_POS.z << ")，缩放 " << VASE_SCALE << "）: 4 段圆弧 × 3 段母线 = 12 张曲面片，"
              << "nu=" << cfg.vaseNu << ", nv=" << cfg.vaseNv << " -> " << vaseTris << " 个三角形\n";

    // ---- 7.6 Bézier 曲面二：展台（可调 nu/nv，3 个鼓形台座）----
    struct StandPlacement { StandSpec spec; const char* name; int objectId; };
    const StandPlacement stands[] = {
        {DING_STAND, "青铜鼎展台", OID_STAND_DING}, {VASE_STAND, "瓷瓶展台", OID_STAND_VASE},
        {MIRROR_STAND, "古镜展台", OID_STAND_MIRROR}
    };
    int standTrisTotal = 0;
    for (const StandPlacement& s : stands) {
        first = scene.triangles.size();
        // 母线局部 yUnit∈[0,1]（0 顶、1 底）映射到世界：y = topY - yUnit * height
        const float yScale = -s.spec.height;
        const float yOffset = s.spec.center.y;
        const int t = addRevolvedBezier(scene, STAND_PROFILE, Vec2{s.spec.center.x, s.spec.center.z},
                                        s.spec.radiusScale, yScale, yOffset, cfg.standNu, cfg.standNv, MAT_WOOD);
        addDisc(scene, {s.spec.center.x, s.spec.center.y, s.spec.center.z}, Vec3{0, 1, 0},
                STAND_TOP_RADIUS * s.spec.radiusScale, 32, MAT_WOOD);
        tagObject(scene, objects, first, s.objectId, MAT_WOOD, std::string(s.name) + "(Bézier+顶盖)");
        standTrisTotal += t;
        std::cout << "[Bézier] 展台 " << s.name << "（材质 " << MAT_WOOD << "，中心 x=" << s.spec.center.x
                  << ", z=" << s.spec.center.z << "，顶面 y=" << s.spec.center.y << "，高 " << s.spec.height
                  << "）: 8 张曲面片，nu=" << cfg.standNu << ", nv=" << cfg.standNv << " -> " << t << " 个三角形\n";
    }
    std::cout << "[Bézier] 展台合计 " << standTrisTotal << " 个三角形（另含顶盖圆盘）\n";

    // ---- 7.7 细分数对比（三角形数量 + 采样顶点包围盒/最大半径，说明轮廓随细分收敛）----
    struct Level { int nu, nv; };
    const Level levels[] = {{6, 4}, {8, 6}, {12, 8}, {16, 10}, {24, 16}, {32, 24}};
    std::cout << "[Bézier-对比][瓷瓶] 不同细分数 (环向 nu × 母线 nv) 下的三角形数与轮廓（局部坐标，未缩放）:\n";
    for (const Level& lv : levels) {
        const BezierOutline o = bezierOutline(VASE_PROFILE, Vec2{0, 0}, 1.0f, 1.0f, 0.0f, lv.nu, lv.nv);
        std::cout << "    nu=" << lv.nu << ", nv=" << lv.nv << " -> 三角形=" << o.triangles
                  << "  轮廓包围盒: rMax=" << o.maxRadius << "  y=[" << o.bmin.y << ", " << o.bmax.y << "]"
                  << ((lv.nu == cfg.vaseNu && lv.nv == cfg.vaseNv) ? "   <== 当前采用" : "") << "\n";
    }
    {
        const BezierOutline def = bezierOutline(VASE_PROFILE, Vec2{0, 0}, 1.0f, 1.0f, 0.0f, 16, 10);
        const BezierOutline cur = bezierOutline(VASE_PROFILE, Vec2{0, 0}, 1.0f, 1.0f, 0.0f, cfg.vaseNu, cfg.vaseNv);
        std::cout << "    [当前 vs 默认 16×10] 瓷瓶三角形 " << def.triangles << " -> " << cur.triangles
                  << "（差 " << (cur.triangles - def.triangles) << "），rMax " << def.maxRadius << " -> " << cur.maxRadius
                  << "，y 上界 " << def.bmax.y << " -> " << cur.bmax.y << "\n";
        const BezierOutline sDef = bezierOutline(STAND_PROFILE, Vec2{0, 0}, 1.0f, -1.0f, 0.0f, 14, 5);
        const BezierOutline sCur = bezierOutline(STAND_PROFILE, Vec2{0, 0}, 1.0f, -1.0f, 0.0f, cfg.standNu, cfg.standNv);
        std::cout << "[Bézier-对比][展台(单个)] 默认 nu=14,nv=5 -> 三角形=" << sDef.triangles << "，rMax=" << sDef.maxRadius
                  << "；当前 nu=" << cfg.standNu << ",nv=" << cfg.standNv << " -> 三角形=" << sCur.triangles
                  << "（差 " << (sCur.triangles - sDef.triangles) << "），rMax=" << sCur.maxRadius << "\n";
    }

    // ---- 7.8 B 区：可移动挡光展台（位置可配置，默认正好挡在 光源→P 的连线上）----
    const Vec3 blockerCenter{cfg.blockerX, FLOOR_Y + BLOCKER_HALF.y, BLOCKER_Z};
    first = scene.triangles.size();
    addBox(scene, blockerCenter, BLOCKER_HALF, MAT_BLOCKER);
    tagObject(scene, objects, first, OID_BLOCKER, MAT_BLOCKER, "B区挡光台");
    std::cout << "[B区][实验二] 接影点 P=(" << RECEIVER_P.x << ", " << RECEIVER_P.y << ", " << RECEIVER_P.z
              << ")（地面材质 " << MAT_BRICK << "，对相机停靠点2 (4,0,0) 可见）\n";
    std::cout << "[B区][实验二] 挡光展台 中心=(" << blockerCenter.x << ", " << blockerCenter.y << ", " << blockerCenter.z
              << ") 半长=(" << BLOCKER_HALF.x << ", " << BLOCKER_HALF.y << ", " << BLOCKER_HALF.z
              << ") 材质=" << MAT_BLOCKER << "；相对默认 X=" << BLOCKER_DEFAULT_X << " 的偏移="
              << (cfg.blockerX - BLOCKER_DEFAULT_X) << "\n";

    // ---- 7.9 C 区：古镜（金属镜面圆盘）+ 陶罐 A / 玉器 B 光路日志 ----
    const Vec3 mNormal = mirrorNormal();
    first = scene.triangles.size();
    addDisc(scene, MIRROR_CENTER, mNormal, MIRROR_RADIUS, 48, MAT_MIRROR);
    tagObject(scene, objects, first, OID_MIRROR, MAT_MIRROR, "古镜镜面");
    std::cout << "[C区][实验三] 古镜 中心=(" << MIRROR_CENTER.x << ", " << MIRROR_CENTER.y << ", " << MIRROR_CENTER.z
              << ") 半径=" << MIRROR_RADIUS << " 法线=(" << mNormal.x << ", " << mNormal.y << ", " << mNormal.z
              << ") 材质=" << MAT_MIRROR << "\n";
    const Vec3 jarPos = jarAPosition() + Vec3{cfg.jarAOffsetX, 0.0f, 0.0f};
    std::cout << "[C区][实验三] 陶罐A 底座=(" << jarPos.x << ", " << jarPos.y << ", " << jarPos.z << ") 材质=" << MAT_POTTERY
              << " 移开量X=" << cfg.jarAOffsetX << "（0=复位到反射光路）\n";
    std::cout << "[C区][实验三] 玉器B 底座=(" << JADE_POS.x << ", " << JADE_POS.y << ", " << JADE_POS.z
              << ") 玉璧中心=(" << JADE_CENTER.x << ", " << JADE_CENTER.y << ", " << JADE_CENTER.z
              << ") 反射瞄准点=(" << JADE_AIM.x << ", " << JADE_AIM.y << ", " << JADE_AIM.z << ") 材质=" << MAT_JADE
              << "；相机停靠点3 (8,0,0) 朝 +Z 时其水平角超出视锥，直接视野外\n";

    // ---- 7.10 参数日志（默认→实际）----
    logParam("YXJ_VASE_NU", "瓷瓶环向细分数", 16.0f, float(cfg.vaseNu), cfg.fromEnv[0]);
    logParam("YXJ_VASE_NV", "瓷瓶母线细分数", 10.0f, float(cfg.vaseNv), cfg.fromEnv[1]);
    logParam("YXJ_STAND_NU", "展台环向细分数", 14.0f, float(cfg.standNu), cfg.fromEnv[2]);
    logParam("YXJ_STAND_NV", "展台母线细分数", 5.0f, float(cfg.standNv), cfg.fromEnv[3]);
    logParam("YXJ_BLOCKER_X", "挡光展台中心X", BLOCKER_DEFAULT_X, cfg.blockerX, cfg.fromEnv[4]);
    logParam("YXJ_JAR_A_OFFSET", "陶罐A移开量X", 0.0f, cfg.jarAOffsetX, cfg.fromEnv[5]);
    logParam("YXJ_LIGHT_X", "点光源X", 1.5f, cfg.light.x, cfg.fromEnv[6]);
    logParam("YXJ_LIGHT_Y", "点光源Y", 2.4f, cfg.light.y, cfg.fromEnv[7]);
    logParam("YXJ_LIGHT_Z", "点光源Z", 0.8f, cfg.light.z, cfg.fromEnv[8]);

    // ---- 7.11 汇总 ----
    std::cout << "[Scene] 点光源 light=(" << scene.light.x << ", " << scene.light.y << ", " << scene.light.z
              << ")；三角形总数=" << scene.triangles.size() << "\n";
    reportObjects(scene, objects);
    std::cout << "[Scene] 第 1 个三角形=A 区壁画 ABC（A(-1.1,0.5,1.5) B(1.1,0.5,3.5) C(1.1,-0.5,3.5)，"
                 "UV A(0,0) B(1,0) C(1,1)），AB 边保留给实验一\n";
    std::cout << "================================================================\n";
    return scene;
}

} // namespace museum
