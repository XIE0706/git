#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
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
struct Vertex { Vec3 pos; Vec2 uv; Vec3 normal; };
struct Triangle { Vertex a, b, c; int material; };
struct Scene {
    std::vector<Triangle> triangles;
    Vec3 light{-2,3,-1};
};
struct Fragment {
    Vec3 world, normal, albedo;
    Vec2 uv;
    float depth;
    int material;
};
using Pixels = std::vector<std::uint32_t>; // 0x00RRGGBB，由 GDI 输出
struct Frame { Camera camera; Scene scene; };

// 下面三个函数由各组员分开实现。演示文件在 demo 下，没有第二个 main。
Scene buildScene();
Vec3 shade(const Frame& frame, const Fragment& pixel);
bool trace(const Frame& frame, bool oneBounce, Pixels& result);

// 毛子荐：路线参数 0 为入口，1、2、3 为观察点。平移量沿视线计算。
Camera cameraAt(float route, float advance = 0);
void drawMap(Pixels& pixels, const Camera& camera);
Vec3 toView(const Camera& camera, Vec3 world);
Vertex interpolate(const Vertex& a, const Vertex& b, float t);
std::vector<Vertex> clipTriangle(const Camera& camera, const Triangle& tri);
Vec3 texture(int material, Vec2 uv);
void rasterize(const Frame& frame, Pixels& pixels);
void logEdge(const Frame& frame);
} // namespace museum
