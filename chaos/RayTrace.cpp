#include "Museum.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

namespace museum {
// 模块负责人：周仕晨（chaos）
// 同机位 CPU 光追：主射线 + 最近有效三角形交点 + 直接光照与阴影 + 一次镜面反射。
// 使用传入的 frame.camera 与 frame.scene，不另建相机或场景，不修改输入帧。
// R 对应 oneBounce=false（直接光与阴影），T 对应 oneBounce=true（额外一次镜面反射）。
//
// 说明：
// 1. 每次 trace() 都按当前 frame.scene 重建 BVH，不使用跨帧缓存，因此移动陶罐、
//    挡光台或替换场景后再次按 T 一定使用最新三角形（不依赖三角形数量判断）。
// 2. 直接光复用公共 texture() 与 shade()，高光、灯色、强度和阴影按 Raster.cpp 的
//    evaluate()/fragmentColor() 同一顺序计算：ambient 与 diffuse 来自 shade()，
//    specular=ks*pow(max(0,r·v),shininess)，color=ambient+light.color*direct*intensity；
//    阴影只通过可见性控制直射项，被遮挡时保留环境光。
// 3. 镜面强度 reflectivity() 按当前约定：只有古镜（材质 5）为 0.85，其余非镜面材质
//    反射率为 0，不产生多余二次射线。陶罐与玉器本身不反射，但会作为反射目标出现在镜中。

namespace {

struct Ray {
    Vec3 origin;
    Vec3 dir;
};

struct Hit {
    float t = 0.f;
    Vec3 point{};
    Vec3 normal{};
    Vec2 uv{};
    int material = -1;
    int objectId = -1;             // 从实际命中三角形读取；-1 表示场景尚未赋号
    std::size_t triangleIndex = static_cast<std::size_t>(-1);
};

static constexpr std::size_t kNoTriangle = static_cast<std::size_t>(-1);
static constexpr float kBias = 1.e-3f;   // 自相交偏移（世界单位）
static constexpr float kEps = 1.e-5f;    // 裁剪面边界容差
static constexpr int kMaterialMirror = 5;

struct Basis {
    Vec3 forward, right, up;
    explicit Basis(const Camera& camera)
        : forward(unit(camera.forward)),
          right(unit(cross(camera.up, unit(camera.forward)))),
          up(cross(unit(camera.forward), unit(cross(camera.up, unit(camera.forward))))) {}
};

// 与 Raster.cpp 的 project() 严格互逆：project 把视空间 (vx,vy,vz) 投到
// sx = (1 + vx/(vz*ky*aspect))*W/2, sy = (1 - vy/(vz*ky))*H/2。
// 故屏幕点 (x+0.5, y+0.5) 对应 dir = forward + right*u + up*v。
Vec3 rayDirection(const Basis& b, const Camera& camera, int x, int y) {
    const float u = (2.f * (x + .5f) / W - 1.f) * camera.tanHalfFovY * camera.aspect;
    const float v = (1.f - 2.f * (y + .5f) / H) * camera.tanHalfFovY;
    return unit(b.forward + b.right * u + b.up * v);
}

// Moller-Trumbore 求交，t 限制在 [tMin, tMax]。
// det = dot(e1, cross(dir, e2)) = -dot(dir, cross(e1, e2))：
// det > 0 即射线从正面命中，与 Raster.cpp 的背面剔除约定一致。
// 交点处的重心坐标 (1-u-v, u, v) 即透视校正后的插值权重，与 Raster.cpp 的 wa/wb/wc 相同。
bool intersectTriangle(const Ray& ray, const Triangle& tri,
                       int triangleIndex, float tMin, float tMax, Hit& hit) {
    const Vec3 e1 = tri.b.pos - tri.a.pos;
    const Vec3 e2 = tri.c.pos - tri.a.pos;
    const Vec3 h = cross(ray.dir, e2);
    const float det = dot(e1, h);
    if (det <= 1.e-8f) return false;

    const float invDet = 1.f / det;
    const Vec3 s = ray.origin - tri.a.pos;
    const float u = dot(s, h) * invDet;
    if (u < 0.f || u > 1.f) return false;

    const Vec3 q = cross(s, e1);
    const float v = dot(ray.dir, q) * invDet;
    if (v < 0.f || u + v > 1.f) return false;

    const float t = dot(e2, q) * invDet;
    // 与 ClipTexture.cpp 的 db>=0 一致，裁剪面边界按可见处理，留少量浮点容差。
    if (t < tMin - kEps || t > tMax + kEps) return false;

    const float w = 1.f - u - v;
    hit.t = t;
    hit.point = ray.origin + ray.dir * t;
    hit.normal = unit(tri.a.normal * w + tri.b.normal * u + tri.c.normal * v);
    hit.uv = tri.a.uv * w + tri.b.uv * u + tri.c.uv * v;
    hit.material = tri.material;
    hit.objectId = tri.objectId;
    hit.triangleIndex = static_cast<std::size_t>(triangleIndex);
    return true;
}

// ---------------- AABB / BVH（每次 trace 重建） ----------------
struct AABB {
    Vec3 lo{std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::infinity(),
            std::numeric_limits<float>::infinity()};
    Vec3 hi{-std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity()};
};

inline float component(const Vec3& v, int axis) {
    return axis == 0 ? v.x : (axis == 1 ? v.y : v.z);
}

inline void expand(AABB& b, const Vec3& p) {
    b.lo.x = std::min(b.lo.x, p.x); b.lo.y = std::min(b.lo.y, p.y); b.lo.z = std::min(b.lo.z, p.z);
    b.hi.x = std::max(b.hi.x, p.x); b.hi.y = std::max(b.hi.y, p.y); b.hi.z = std::max(b.hi.z, p.z);
}

inline void expand(AABB& b, const AABB& o) {
    expand(b, o.lo);
    expand(b, o.hi);
}

struct BvhNode {
    AABB bounds;
    int left = -1;     // 内部节点
    int right = -1;
    int start = 0;     // 叶子节点：order[start, start+count)
    int count = 0;
};

struct Bvh {
    std::vector<BvhNode> nodes;
    std::vector<int> order;
    std::vector<AABB> triBounds;

    int buildNode(int start, int count) {
        const int index = static_cast<int>(nodes.size());
        nodes.push_back(BvhNode{});
        AABB bounds;
        for (int i = 0; i < count; ++i) expand(bounds, triBounds[order[start + i]]);
        nodes[index].bounds = bounds;
        if (count <= 4) {
            nodes[index].start = start;
            nodes[index].count = count;
            return index;
        }

        AABB centroidBounds;
        for (int i = 0; i < count; ++i) {
            const AABB& tb = triBounds[order[start + i]];
            expand(centroidBounds, (tb.lo + tb.hi) * 0.5f);
        }
        const Vec3 ext = centroidBounds.hi - centroidBounds.lo;
        int axis = 0;
        if (ext.y > component(ext, axis)) axis = 1;
        if (ext.z > component(ext, axis)) axis = 2;
        if (component(ext, axis) < 1.e-12f) {
            nodes[index].start = start;
            nodes[index].count = count;
            return index;
        }

        const int mid = start + count / 2;
        std::nth_element(order.begin() + start, order.begin() + mid,
                         order.begin() + start + count,
                         [&](int a, int b) {
                             const AABB& ta = triBounds[a];
                             const AABB& tb = triBounds[b];
                             return component(ta.lo, axis) + component(ta.hi, axis)
                                  < component(tb.lo, axis) + component(tb.hi, axis);
                         });
        const int left = buildNode(start, mid - start);
        const int right = buildNode(mid, start + count - mid);
        nodes[index].left = left;
        nodes[index].right = right;
        return index;
    }

    void build(const Scene& scene) {
        const int n = static_cast<int>(scene.triangles.size());
        nodes.clear();
        order.resize(n);
        triBounds.resize(n);
        for (int i = 0; i < n; ++i) {
            order[i] = i;
            AABB b;
            const Triangle& t = scene.triangles[static_cast<std::size_t>(i)];
            expand(b, t.a.pos); expand(b, t.b.pos); expand(b, t.c.pos);
            triBounds[i] = b;
        }
        if (n > 0) buildNode(0, n);
    }
};

inline Vec3 safeInvDir(const Vec3& d) {
    return {1.f / (d.x == 0.f ? 1.e-20f : d.x),
            1.f / (d.y == 0.f ? 1.e-20f : d.y),
            1.f / (d.z == 0.f ? 1.e-20f : d.z)};
}

inline bool intersectAABB(const Ray& ray, const Vec3& invDir, const AABB& b,
                          float tMin, float tMax) {
    float t0 = tMin, t1 = tMax;
    const float tx1 = (b.lo.x - ray.origin.x) * invDir.x;
    const float tx2 = (b.hi.x - ray.origin.x) * invDir.x;
    t0 = std::max(t0, std::min(tx1, tx2));
    t1 = std::min(t1, std::max(tx1, tx2));
    if (t0 > t1) return false;
    const float ty1 = (b.lo.y - ray.origin.y) * invDir.y;
    const float ty2 = (b.hi.y - ray.origin.y) * invDir.y;
    t0 = std::max(t0, std::min(ty1, ty2));
    t1 = std::min(t1, std::max(ty1, ty2));
    if (t0 > t1) return false;
    const float tz1 = (b.lo.z - ray.origin.z) * invDir.z;
    const float tz2 = (b.hi.z - ray.origin.z) * invDir.z;
    t0 = std::max(t0, std::min(tz1, tz2));
    t1 = std::min(t1, std::max(tz1, tz2));
    return t0 <= t1;
}

// ---------------- 求交加速器：BVH 或暴力遍历（用于前后对比） ----------------
struct Accelerator {
    const Scene* scene = nullptr;
    bool useBvh = true;
    Bvh bvh;

    void build(const Scene& s, bool bruteForce) {
        scene = &s;
        useBvh = !bruteForce;
        if (useBvh) bvh.build(s);
    }

    bool closest(const Ray& ray, float tMin, float tMax, std::size_t skipTriangle,
                 Hit& best) const {
        if (!scene || scene->triangles.empty()) return false;
        bool found = false;
        float bestT = tMax;
        if (!useBvh) {
            for (std::size_t i = 0; i < scene->triangles.size(); ++i) {
                if (i == skipTriangle) continue;
                Hit h;
                if (intersectTriangle(ray, scene->triangles[i], static_cast<int>(i),
                                      tMin, bestT, h)
                    && (!found || h.t < best.t)) {
                    best = h;
                    bestT = h.t;
                    found = true;
                }
            }
            return found;
        }
        if (bvh.nodes.empty()) return false;
        const Vec3 invDir = safeInvDir(ray.dir);
        int stack[64];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0) {
            const int ni = stack[--sp];
            const BvhNode& node = bvh.nodes[static_cast<std::size_t>(ni)];
            if (!intersectAABB(ray, invDir, node.bounds, tMin, found ? std::min(bestT, tMax) : tMax))
                continue;
            if (node.count > 0) {
                for (int k = 0; k < node.count; ++k) {
                    const int ti = bvh.order[static_cast<std::size_t>(node.start + k)];
                    if (static_cast<std::size_t>(ti) == skipTriangle) continue;
                    Hit h;
                    if (intersectTriangle(ray, scene->triangles[static_cast<std::size_t>(ti)],
                                          ti, tMin, found ? bestT : tMax, h)
                        && (!found || h.t < best.t)) {
                        best = h;
                        bestT = h.t;
                        found = true;
                    }
                }
            } else {
                stack[sp++] = node.left;
                stack[sp++] = node.right;
            }
        }
        return found;
    }

    bool any(const Ray& ray, float tMin, float tMax, std::size_t skipTriangle) const {
        if (!scene || scene->triangles.empty()) return false;
        if (!useBvh) {
            for (std::size_t i = 0; i < scene->triangles.size(); ++i) {
                if (i == skipTriangle) continue;
                Hit h;
                if (intersectTriangle(ray, scene->triangles[i], static_cast<int>(i),
                                      tMin, tMax, h))
                    return true;
            }
            return false;
        }
        if (bvh.nodes.empty()) return false;
        const Vec3 invDir = safeInvDir(ray.dir);
        int stack[64];
        int sp = 0;
        stack[sp++] = 0;
        while (sp > 0) {
            const int ni = stack[--sp];
            const BvhNode& node = bvh.nodes[static_cast<std::size_t>(ni)];
            if (!intersectAABB(ray, invDir, node.bounds, tMin, tMax)) continue;
            if (node.count > 0) {
                for (int k = 0; k < node.count; ++k) {
                    const int ti = bvh.order[static_cast<std::size_t>(node.start + k)];
                    if (static_cast<std::size_t>(ti) == skipTriangle) continue;
                    Hit h;
                    if (intersectTriangle(ray, scene->triangles[static_cast<std::size_t>(ti)],
                                          ti, tMin, tMax, h))
                        return true;
                }
            } else {
                stack[sp++] = node.left;
                stack[sp++] = node.right;
            }
        }
        return false;
    }
};

// ---------------- 一次镜面反射的可复查日志 ----------------
// 记录实验三需要的全部字段；objectId 从实际命中的三角形读取，未赋号时为 -1，
// 不能用材质号或三角形序号冒充。未命中时三角形序号/材质/objectId 均为 -1、t 为 -1、
// 目标颜色与反射贡献为 0。
struct ReflectionLog {
    int pixelX = 0, pixelY = 0;
    Vec3 mirrorPoint{};
    Vec3 normal{};
    Vec3 reflectDir{};
    int objectId = -1;
    int material = -1;
    int triangleIndex = -1;
    float t = -1.f;
    bool reflectedHit = false;
    float reflectivity = 0.f;
    Vec3 targetColor{};          // 反射目标着色后的线性 RGB
    Vec3 contribution{};         // targetColor * reflectivity
    Vec3 receiverLinearRGB{};    // 镜面接收点最终线性 RGB（局部直接光 + 反射贡献）
};

std::vector<ReflectionLog>& reflectionLogStorage() {
    static std::vector<ReflectionLog> log;
    return log;
}
const std::vector<ReflectionLog>& reflectionLog() { return reflectionLogStorage(); }

// 临时镜面强度规则：Triangle 没有独立镜面字段，用场景材质编号区分。
// 材质 5（古镜）为主要镜面；玉器、青铜、瓷器等只保留较弱反光；壁画不反射。
float reflectivity(int material) {
    return material == kMaterialMirror ? 0.85f : 0.f; // 仅古镜（材质 5）反射
}

// 直接光照与阴影，按公共契约：
//   ambient = albedo * ka
//   可见且 ndl>0：diffuse = albedo * (kd*ndl)，specular = ks * pow(max(0, r·v), shininess)
//   color = ambient + light.color * light.intensity * (diffuse + {specular, specular, specular})
// 被遮挡时只保留环境光。albedo 只在这里采样一次；高光与灯色只乘一次。
// viewDir 是观察方向（从交点指向观察者/上一级入射点），次级命中时取反射射线反向。
Vec3 directLight(const Frame& frame, const Accelerator& accel, const Hit& hit,
                 const Vec3& viewDir, float& visibility) {
    const Material mat = frame.scene.materialFor(hit.material);
    const Vec3 albedo = texture(hit.material, hit.uv);
    const Vec3 ambient = albedo * mat.ka;
    visibility = 0.f;

    const Light light = frame.scene.pointLight();
    const Vec3 delta = light.position - hit.point;
    const float dist = std::sqrt(dot(delta, delta));
    if (dist < 1.e-6f) return ambient;

    const Vec3 normal = unit(hit.normal);
    const Vec3 l = delta * (1.f / dist);
    const float ndl = dot(normal, l);
    if (ndl <= 0.f) return ambient;

    const Ray shadowRay{hit.point + normal * kBias, l};
    if (accel.any(shadowRay, 0.f, dist, hit.triangleIndex)) return ambient;
    visibility = 1.f;

    // 与 Raster.cpp 共用同一套材质/光照公共函数，避免环境光与漫反射重复编码。
    const Fragment fragment{hit.point, normal, albedo, hit.uv, 0.f, hit.material};
    const Vec3 matte = shade(frame, fragment);
    const Vec3 diffuse = matte - ambient;
    float specular = 0.f;
    if (mat.ks > 0.f) {
        const Vec3 r = normal * (2.f * ndl) - l;
        specular = mat.ks * std::pow(std::max(0.f, dot(r, unit(viewDir))), mat.shininess);
    }
    const Vec3 direct = diffuse + Vec3{specular, specular, specular};
    return ambient + Vec3{light.color.x * direct.x,
                          light.color.y * direct.y,
                          light.color.z * direct.z} * light.intensity;
}

unsigned pack(Vec3 c) {
    auto channel = [](float x) {
        return unsigned(255.f * std::sqrt(std::clamp(x, 0.f, 1.f)) + .5f);
    };
    return (channel(c.x) << 16) | (channel(c.y) << 8) | channel(c.z);
}

bool envFlag(const char* name) {
    const char* v = std::getenv(name);
    return v && *v && std::strcmp(v, "0") != 0;
}

void writeReflectionCsv(const std::vector<ReflectionLog>& log, const std::string& path) {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out) {
        std::cerr << "[chaos][trace] 无法写入 CSV: " << path << "\n";
        return;
    }
    out << "pixelX,pixelY,mirrorX,mirrorY,mirrorZ,normalX,normalY,normalZ,"
           "dirX,dirY,dirZ,objectId,material,triangleIndex,t,reflectedHit,"
           "reflectivity,targetR,targetG,targetB,contributionR,contributionG,"
           "contributionB,receiverR,receiverG,receiverB\n";
    out << std::fixed << std::setprecision(6);
    for (const ReflectionLog& r : log) {
        out << r.pixelX << ',' << r.pixelY << ','
            << r.mirrorPoint.x << ',' << r.mirrorPoint.y << ',' << r.mirrorPoint.z << ','
            << r.normal.x << ',' << r.normal.y << ',' << r.normal.z << ','
            << r.reflectDir.x << ',' << r.reflectDir.y << ',' << r.reflectDir.z << ','
            << r.objectId << ',' << r.material << ',' << r.triangleIndex << ','
            << r.t << ',' << (r.reflectedHit ? 1 : 0) << ',' << r.reflectivity << ','
            << r.targetColor.x << ',' << r.targetColor.y << ',' << r.targetColor.z << ','
            << r.contribution.x << ',' << r.contribution.y << ',' << r.contribution.z << ','
            << r.receiverLinearRGB.x << ',' << r.receiverLinearRGB.y << ','
            << r.receiverLinearRGB.z << '\n';
    }
}

void printRepresentativeReflection(const std::vector<ReflectionLog>& log) {
    constexpr int px = 584;
    constexpr int py = 182;
    auto it = std::find_if(log.begin(), log.end(), [=](const ReflectionLog& r) {
        return r.pixelX == px && r.pixelY == py;
    });
    std::ostringstream out;
    out << std::fixed << std::setprecision(6);
    out << "[chaos][exp3] representative mirror pixel (" << px << ',' << py << ")\n";
    if (it == log.end()) {
        out << "  (no mirror hit at this pixel)\n";
        std::cout << out.str();
        return;
    }
    const ReflectionLog& r = *it;
    out << "  mirrorPoint=(" << r.mirrorPoint.x << ", " << r.mirrorPoint.y
        << ", " << r.mirrorPoint.z << ")\n";
    out << "  normal=(" << r.normal.x << ", " << r.normal.y << ", " << r.normal.z << ")\n";
    out << "  reflectDir=(" << r.reflectDir.x << ", " << r.reflectDir.y
        << ", " << r.reflectDir.z << ")\n";
    out << "  objectId=" << r.objectId << " material=" << r.material
        << " triangle=" << r.triangleIndex << " t=" << r.t
        << " reflectedHit=" << (r.reflectedHit ? 1 : 0)
        << " reflectivity=" << r.reflectivity << "\n";
    out << "  targetLinearRGB=(" << r.targetColor.x << ", " << r.targetColor.y
        << ", " << r.targetColor.z << ")\n";
    out << "  receiverLinearRGB=(" << r.receiverLinearRGB.x << ", "
        << r.receiverLinearRGB.y << ", " << r.receiverLinearRGB.z << ")\n";
    std::cout << out.str();
}

} // namespace

bool trace(const Frame& frame, bool oneBounce, Pixels& result) {
    const auto startTime = std::chrono::steady_clock::now();
    const Camera& camera = frame.camera;
    const Basis basis(camera);
    result.assign(W * H, 0x00000000);   // 黑底

    auto& log = reflectionLogStorage();
    log.clear();

    const bool bruteForce = envFlag("CHAOS_TRACE_BRUTE");
    Accelerator accel;
    accel.build(frame.scene, bruteForce);

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const Vec3 dir = rayDirection(basis, camera, x, y);
            const Ray ray{camera.eye, dir};
            // nearZ/farZ 是视空间 Z 裁剪面，射线距离 t 需除以方向在 forward 上的分量。
            const float forwardCos = dot(dir, basis.forward);
            const float tMin = camera.nearZ / forwardCos;
            const float tMax = camera.farZ / forwardCos;
            Hit hit;
            if (!accel.closest(ray, tMin, tMax, kNoTriangle, hit)) continue;

            float visibility = 0.f;
            const Vec3 viewDir = unit(camera.eye - hit.point);
            const Vec3 localColor = directLight(frame, accel, hit, viewDir, visibility);
            Vec3 finalColor = localColor;

            if (oneBounce) {
                const float reflectWeight = reflectivity(hit.material);
                if (reflectWeight > 0.f) {
                    // 反射方向：镜面反射公式；原点沿法线偏移避免与接收点自相交。
                    const float cosIn = dot(dir, hit.normal);
                    const Vec3 reflectDir = unit(dir - hit.normal * (2.f * cosIn));
                    const Ray reflectRay{hit.point + hit.normal * kBias, reflectDir};
                    Hit reflected;
                    const bool reflectedHit = accel.closest(reflectRay, 0.f, camera.farZ,
                                                            hit.triangleIndex, reflected);
                    Vec3 targetColor{0.f, 0.f, 0.f};
                    if (reflectedHit) {
                        float reflectedVisibility = 0.f;
                        // 次级命中点的观察方向为反射射线的反向。
                        targetColor = directLight(frame, accel, reflected,
                                                  reflectDir * -1.f, reflectedVisibility);
                    }
                    // 反射项不受镜面点对灯的直接可见性控制：即使镜面点被灯照不到，
                    // 其他物体仍会映在镜面上。只反射一次，这里终止。
                    const Vec3 contribution = targetColor * reflectWeight;
                    finalColor = finalColor + contribution;

                    if (hit.material == kMaterialMirror) {
                        ReflectionLog r;
                        r.pixelX = x;
                        r.pixelY = y;
                        r.mirrorPoint = hit.point;
                        r.normal = hit.normal;
                        r.reflectDir = reflectDir;
                        r.objectId = reflectedHit ? reflected.objectId : -1;
                        r.material = reflectedHit ? reflected.material : -1;
                        r.triangleIndex = reflectedHit
                            ? static_cast<int>(reflected.triangleIndex) : -1;
                        r.t = reflectedHit ? reflected.t : -1.f;
                        r.reflectedHit = reflectedHit;
                        r.reflectivity = reflectWeight;
                        r.targetColor = targetColor;
                        r.contribution = contribution;
                        r.receiverLinearRGB = finalColor;
                        log.push_back(r);
                    }
                }
            }
            result[static_cast<std::size_t>(y * W + x)] = pack(finalColor);
        }
    }

    const auto endTime = std::chrono::steady_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(endTime - startTime).count();

    std::string csvPath;
    if (oneBounce) {
        const char* envPath = std::getenv("CHAOS_TRACE_CSV");
        csvPath = (envPath && *envPath) ? envPath : "chaos-reflection-log.csv";
        writeReflectionCsv(log, csvPath);
        printRepresentativeReflection(log);
    }

    std::ostringstream msg;
    msg << std::fixed << std::setprecision(2)
        << "[chaos][trace] " << W << 'x' << H
        << " mode=" << (oneBounce ? "T" : "R")
        << " triangles=" << frame.scene.triangles.size()
        << " accel=" << (bruteForce ? "brute" : "bvh")
        << " ms=" << ms
        << " mirrorPixels=" << log.size();
    if (!csvPath.empty()) msg << " csv=" << csvPath;
    std::cout << msg.str() << '\n';

    return result.size() == static_cast<std::size_t>(W) * H;
}

} // namespace museum
