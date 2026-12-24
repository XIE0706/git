#include "Museum.h"
#include <iostream>

namespace museum {
// 模块负责人：毛子荐。相交边上的位置、UV、法线共用同一个 t，法线在着色前归一化。
Vertex interpolate(const Vertex& a, const Vertex& b, float t) {
    return {a.pos*(1-t)+b.pos*t, a.uv*(1-t)+b.uv*t, a.normal*(1-t)+b.normal*t,
            {a.lighting.matte*(1-t)+b.lighting.matte*t,
             a.lighting.specular*(1-t)+b.lighting.specular*t}};
}

// 电脑逐个平面裁剪多边形。每条边 A→B 的两端若一内一外，就保留交点 Q。
// 各平面约定 d>=0 可见。d(Q)=d(A)+t*(d(B)-d(A))=0，故 t=d(A)/(d(A)-d(B))。
std::vector<Vertex> clipTriangle(const Camera& c, const Triangle& tri) {
    const float ky=c.tanHalfFovY, kx=ky*c.aspect;
    std::vector<Vertex> polygon{tri.a, tri.b, tri.c};
    auto cut = [&](auto distance) {
        if (polygon.empty()) return;
        std::vector<Vertex> out;
        Vertex a = polygon.back();
        float da = distance(toView(c,a.pos));
        for (Vertex b : polygon) {
            float db = distance(toView(c,b.pos));
            if ((da<0 && db>0) || (da>0 && db<0))
                out.push_back(interpolate(a,b,da/(da-db)));
            if (db>=0) out.push_back(b);
            a=b;
            da=db;
        }
        polygon.swap(out);
    };
    cut([&](Vec3 p){ return p.z-c.nearZ; });
    cut([&](Vec3 p){ return c.farZ-p.z; });
    cut([&](Vec3 p){ return p.z*kx+p.x; });
    cut([&](Vec3 p){ return p.z*kx-p.x; });
    cut([&](Vec3 p){ return p.z*ky+p.y; });
    cut([&](Vec3 p){ return p.z*ky-p.y; });
    return polygon;
}

// 和实际裁剪共用同一组输入、同一个插值函数。演示场景取首个三角形的 AB 边。
void logEdge(const Frame& f) {
    if (f.scene.triangles.empty()) return;
    const Triangle& tri=f.scene.triangles.front();
    auto print = [&](const char* name, const Vertex& v) {
        const Vec3 p=toView(f.camera,v.pos);
        std::cout << name << " view=(" << p.x << ", " << p.y << ", " << p.z
                  << ")  UV=(" << v.uv.x << ", " << v.uv.y << ")\n";
    };
    print("A",tri.a);
    print("B",tri.b);
    float da=toView(f.camera,tri.a.pos).z-f.camera.nearZ;
    float db=toView(f.camera,tri.b.pos).z-f.camera.nearZ;
    if ((da<0 && db>0) || (da>0 && db<0)) {
        float t=da/(da-db);
        std::cout << "near=" << f.camera.nearZ << "  t=" << t << "  ";
        print("Q",interpolate(tri.a,tri.b,t));
    } else std::cout << "AB 未严格跨越近平面。\n";
    std::cout << std::flush;
}

// 程序生成的图案便于检查变形。最终工程需要加载两张真实纹理图片。
Vec3 texture(int material, Vec2 uv) {
    const float u=uv.x, v=uv.y;
    const Vec3 gold{.94f,.58f,.20f}, jade{.025f,.19f,.17f}, ivory{.98f,.86f,.62f};
    if (material==8) return {.53f,.26f,.095f}; // B 区挡光展台
    auto fract=[](float x){ return x-std::floor(x); };
    if (material==3) {
        float x=fract(24*u), y=fract(15*v);
        if (x<.018f || y<.022f) return {.09f,.07f,.05f};
        return (int(u*24)+int(v*15))%2 ? Vec3{.31f,.24f,.17f} : Vec3{.40f,.32f,.24f};
    }
    const float edge=std::min({u,1-u,v,1-v});
    if (edge<.025f || (edge>.06f && edge<.072f)) return gold;
    if (edge<.1f) return {.13f,.05f,.03f};
    if (material==0) {
        float x=std::abs(fract(8*u)-.5f), y=std::abs(fract(4*v)-.5f);
        if (x+y<.12f) return ivory;
        if (std::abs(x+y-.38f)<.035f || x+y>.89f) return gold;
        return jade;
    }
    float x=2*u-1, y=2*v-1, r=std::sqrt(x*x+y*y);
    if (material==1) return (std::abs(x)+std::abs(y)<.56f ? gold : Vec3{.48f,.075f,.032f});
    if (r<.53f) return {.39f,.60f,.55f};
    return r<.63f ? gold : jade;
}
}
