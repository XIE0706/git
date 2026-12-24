#include "Museum.h"

namespace museum {
// 模块负责人：周仕晨（chaos）
// 同机位 CPU 光追：主射线 + 最近有效三角形交点 + 直接光照与阴影 + 一次镜面反射。
// 使用传入的 frame.camera 与 frame.scene，不另建相机或场景，不修改输入帧。
// R 对应 oneBounce=false（直接光与阴影），T 对应 oneBounce=true（额外一次镜面反射）。
// 当前 Triangle 只有 material、没有物体编号或镜面材质标记，因此镜面强度先用
// demo 材质编号的临时规则；稳定物体编号与镜面材质需求已列给杨鑫杰、毛子荐。

struct Ray {
    Vec3 origin;
    Vec3 dir;
};

struct Hit {
    float t;
    Vec3 point;
    Vec3 normal;
    Vec2 uv;
    int material;
    size_t triangleIndex;
};

struct Basis {
    Vec3 forward, right, up;
    explicit Basis(const Camera& camera)
        : forward(unit(camera.forward)),
          right(unit(cross(camera.up, unit(camera.forward)))),
          up(cross(unit(camera.forward), unit(cross(camera.up, unit(camera.forward))))) {}
};

// 一次镜面反射的可复查日志：屏幕像素、镜面点、法线、反射方向、命中三角形/材质、参数 t 与线性 RGB。
// 未命中时 t 为 -1、nearestTriangle 为 kNoTriangle、nearestMaterial 为 -1、linearRGB 为 0，
// 保证每条记录的所有字段都已初始化，便于逐条复查。
struct ReflectionLog {
    int pixelX, pixelY;
    Vec3 mirrorPoint, normal, reflectDir, linearRGB;
    size_t nearestTriangle;
    int nearestMaterial;
    float t;
    bool reflectedHit;
};
static constexpr size_t kNoTriangle = static_cast<size_t>(-1);
std::vector<ReflectionLog>& reflectionLogStorage() {
    static std::vector<ReflectionLog> log;
    return log;
}
const std::vector<ReflectionLog>& reflectionLog() { return reflectionLogStorage(); }

static constexpr float kBias = 1.e-3f;   // 自相交偏移
static constexpr float kEps = 1.e-5f;    // 裁剪面边界容差

// 与 Raster.cpp 的 project() 严格互逆：project 把视空间 (vx,vy,vz) 投到
// sx = (1 + vx/(vz*ky*aspect))*W/2, sy = (1 - vy/(vz*ky))*H/2。
// 故屏幕点 (x+0.5, y+0.5) 对应 dir = forward + right*u + up*v。
static Vec3 rayDirection(const Basis& b, const Camera& camera, int x, int y) {
    const float u = (2.f * (x + .5f) / W - 1.f) * camera.tanHalfFovY * camera.aspect;
    const float v = (1.f - 2.f * (y + .5f) / H) * camera.tanHalfFovY;
    return unit(b.forward + b.right * u + b.up * v);
}

// Moller-Trumbore 求交，t 限制在 [tMin, tMax]（主射线已按近远平面换算为射线距离）。
// det = dot(e1, cross(dir, e2)) = -dot(dir, cross(e1, e2))：
// det > 0 即射线从正面命中，与 Raster.cpp 的背面剔除约定一致。
// 交点处的重心坐标 (1-u-v, u, v) 即透视校正后的插值权重，与 Raster.cpp 的 wa/wb/wc 相同。
static bool intersectTriangle(const Ray& ray, const Triangle& tri,
                              float tMin, float tMax, Hit& hit,
                              size_t triangleIndex = 0) {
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
    hit.triangleIndex = triangleIndex;
    return true;
}

static bool intersectScene(const Ray& ray, const Scene& scene,
                           float tMin, float tMax, Hit& best) {
    bool found = false;
    for (size_t i = 0; i < scene.triangles.size(); ++i) {
        Hit hit;
        if (intersectTriangle(ray, scene.triangles[i], tMin, tMax, hit, i)
            && (!found || hit.t < best.t)) {
            best = hit;
            found = true;
        }
    }
    return found;
}

// 向点光源发射阴影射线。命中任意正面三角形即被遮挡；起点沿法线偏移避免自相交。
static bool inShadow(const Frame& frame, const Hit& hit, const Vec3& toLight, float dist) {
    const Vec3 origin = hit.point + hit.normal * kBias;
    const Ray ray{origin, toLight};
    Hit blocker;
    return intersectScene(ray, frame.scene, kBias, dist - kBias, blocker);
}

// 直接光：与 demo/Lighting.cpp 的 shade() 同公式，未遮挡部分保证与光栅化逐像素一致。
// 阴影区只保留 0.35 环境光，漫反射项被遮挡时归零。
static Vec3 directLight(const Frame& frame, const Hit& hit, float& visibility) {
    const Vec3 albedo = texture(hit.material, hit.uv);
    const Vec3 delta = frame.scene.light - hit.point;
    const float dist = std::sqrt(dot(delta, delta));
    if (dist < 1.e-6f) {
        visibility = 1.f;
        return albedo;
    }
    const Vec3 l = delta * (1.f / dist);
    const float ndl = std::max(0.f, dot(hit.normal, l));
    visibility = (ndl > 0.f && !inShadow(frame, hit, l, dist)) ? 1.f : 0.f;
    return albedo * (0.35f + 0.65f * ndl * visibility);
}

// 临时镜面强度规则：当前 Triangle 没有镜面材质字段，用 demo 材质编号区分。
// 材质 2（玉盘/镜面展板）为主镜面，材质 1 次之，其余仅保留较弱反光。
static float reflectivity(int material) {
    if (material == 2) return 0.60f;
    if (material == 1) return 0.35f;
    return 0.12f;
}

static unsigned pack(Vec3 c) {
    auto channel = [](float x) { return unsigned(255.f * std::sqrt(std::clamp(x, 0.f, 1.f)) + .5f); };
    return (channel(c.x) << 16) | (channel(c.y) << 8) | channel(c.z);
}

bool trace(const Frame& frame, bool oneBounce, Pixels& result) {
    const Camera& camera = frame.camera;
    const Basis basis(camera);
    result.assign(W * H, 0x00000000);  // 黑底
    auto& log = reflectionLogStorage();
    log.clear();
    if (oneBounce) log.reserve(256);

    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const Vec3 dir = rayDirection(basis, camera, x, y);
            const Ray ray{camera.eye, dir};
            // nearZ/farZ 是视空间 Z 裁剪面，射线距离 t 需除以方向在 forward 上的分量。
            const float forwardCos = dot(dir, basis.forward);
            const float tMin = camera.nearZ / forwardCos;
            const float tMax = camera.farZ / forwardCos;
            Hit hit;
            if (!intersectScene(ray, frame.scene, tMin, tMax, hit)) continue;

            float visibility = 0.f;
            Vec3 linearRGB = directLight(frame, hit, visibility);
            if (oneBounce) {
                const float r = reflectivity(hit.material);
                if (r > 0.f) {
                    const Vec3 reflectDir = unit(dir - hit.normal * (2.f * dot(dir, hit.normal)));
                    const Vec3 origin = hit.point + hit.normal * kBias;
                    Hit reflected;
                    bool reflectedHit = intersectScene(
                        Ray{origin, reflectDir}, frame.scene, kBias, camera.farZ, reflected);
                    Vec3 reflectedColor{0.f, 0.f, 0.f};
                    if (reflectedHit) {
                        float reflectedVisibility = 0.f;
                        reflectedColor = directLight(frame, reflected, reflectedVisibility);
                    }
                    // 镜面反射只在可见面发生；遮挡面不额外加反射光。
                    linearRGB = linearRGB + reflectedColor * (r * visibility);
                    log.push_back({x, y, hit.point, hit.normal, reflectDir, reflectedColor,
                                   reflectedHit ? reflected.triangleIndex : kNoTriangle,
                                   reflectedHit ? reflected.material : -1,
                                   reflectedHit ? reflected.t : -1.f, reflectedHit});
                }
            }
            result[y * W + x] = pack(linearRGB);
        }
    }
    return result.size() == W * H;
}
} // namespace museum
