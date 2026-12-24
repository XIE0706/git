#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

// 组内接口草案。坐标系为右 X、上 Y、前 Z，UV 原点在左上角。颜色为线性 RGB。
namespace museum {
constexpr int W = 800, H = 450;
struct Vec2 { float x, y; };
struct Vec3 { float x, y, z; };
inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
inline Vec3 operator*(Vec3 a, float t) { return {a.x*t, a.y*t, a.z*t}; }
inline Vec2 operator+(Vec2 a, Vec2 b) { return {a.x+b.x, a.y+b.y}; }
inline Vec2 operator*(Vec2 a, float t) { return {a.x*t, a.y*t}; }
inline float dot(Vec3 a, Vec3 b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
inline Vec3 unit(Vec3 v) { return v * (1.f / std::sqrt(std::max(dot(v,v), 1.e-20f))); }

struct Camera {
    Vec3 eye{0,0,0}, forward{0,0,1}, up{0,1,0};
    float nearZ = 1, farZ = 30, tanHalfFovY = 0.57735027f; // 垂直视角 60 度
    float aspect = float(W)/H;
};
// 毛子荐 · 公共光照接口。相机和灯都用正向观察空间 z 比较深度。
// 实验二按 yxj 的默认场景将挡光台中心从 x=3.423077 移到 x=5.5。
constexpr float blockerShift=5.5f-3.423077f;
enum class ShadingMode { Flat, Gouraud, Phong };
struct Light {
    Vec3 position;
    Vec3 color;
    float intensity;
};
struct Material {
    float ka=.35f, kd=.65f, ks=.12f, shininess=32.f;
};
// 漫反射部分按纹理调制，高光保持灯色。Gouraud 裁剪时两项均随顶点插值。
struct LightingTerms { Vec3 matte{}; float specular=0; };
struct Vertex { Vec3 pos; Vec2 uv; Vec3 normal; LightingTerms lighting{}; };
struct Triangle { Vertex a, b, c; int material; int objectId=-1; };
struct Scene {
    std::vector<Triangle> triangles;
    Vec3 light{1.5f,2.4f,.8f}; // 保留组员现有 scene.light.x 和 scene.light - p.world 写法
    Vec3 lightColor{1.f,.88f,.70f};
    float lightIntensity=1.f;
    Light pointLight() const { return {light,lightColor,lightIntensity}; }
    std::array<Material,9> materials{}; // 展厅当前使用材质 0..8
    Material materialFor(int id) const {
        return id>=0 && id<int(materials.size()) ? materials[id] : Material{};
    }
    Vec3 receiver{4,-1,6}; // 实验二地面上的固定采样点 P，也是光源视锥的目标
};
struct Fragment {
    Vec3 world, normal, albedo;
    Vec2 uv;
    float depth;
    int material;
};
using Pixels = std::vector<std::uint32_t>; // 0x00RRGGBB，由 GDI 输出
struct ShadowMap {
    static constexpr int size=512;
    Camera lightCamera{};
    Vec3 target{};
    std::vector<float> depth;
    float bias=.05f; // 世界单位，未归一化
    std::uint64_t version=0, updateTimeMs=0;
    std::size_t triangleCount=0;
};
struct ShadowSample {
    bool inMap=false, occluded=false;
    int x=-1, y=-1;
    float lightDepth=0, shadowDepth=std::numeric_limits<float>::infinity();
};
struct Frame {
    Camera camera;
    Scene scene;
    ShadingMode mode=ShadingMode::Phong;
    ShadowMap shadowMap;
    bool shadowDirty=true;
    void setScene(Scene next) {
        scene=std::move(next);
        shadowDirty=true; // 即使新旧场景的三角形数量相同也须重建
    }
};
struct ReceiverProbe {
    bool visible=false;
    Vec2 screen{};
    float cameraDepth=std::numeric_limits<float>::infinity();
    Vec3 texel{}, color{};
    ShadowSample shadow{};
};

// 改动三角形位置或替换场景后置 shadowDirty。相机漫游和切换着色不需要重建。
void updateShadowMap(Frame& frame);
ShadowSample sampleShadow(const ShadowMap& map, Vec3 world);
void drawShadowMap(const ShadowMap& map, Pixels& pixels);
bool moveBlocker(Frame& frame, float deltaX);
void moveLight(Frame& frame, Vec3 delta);
void logReceiver(const Frame& frame, const ReceiverProbe& probe);

// 下面三个函数由各组员分开实现。演示文件在 demo 下，没有第二个 main。
Scene buildScene();
// 无阴影、未乘灯色的环境光 + 漫反射。公共管线统一处理高光、灯色和阴影。
Vec3 shade(const Frame& frame, const Fragment& pixel);
bool trace(const Frame& frame, bool oneBounce, Pixels& result);

// 毛子荐：路线参数 0 为入口，1、2、3 为观察点。平移量沿视线计算。
Camera cameraAt(float route, float advance = 0);
void drawMap(Pixels& pixels, const Camera& camera);
Vec3 toView(const Camera& camera, Vec3 world);
Vertex interpolate(const Vertex& a, const Vertex& b, float t);
std::vector<Vertex> clipTriangle(const Camera& camera, const Triangle& tri);
Vec3 texture(int material, Vec2 uv);
void rasterize(const Frame& frame, Pixels& pixels, ReceiverProbe* probe=nullptr);
void logEdge(const Frame& frame);
} // namespace museum
