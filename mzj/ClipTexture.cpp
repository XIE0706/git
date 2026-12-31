#include "Resources.h"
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

// 和实际裁剪共用同一组输入、同一个插值函数。场景前两个三角形为壁画，取首个三角形的 AB 边。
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

// 与光追共享的线性反照率。材质决定表面底色，反射强度由光追模块处理。
Vec3 texture(int material, Vec2 uv) {
    if (material==0 || material==3) return sampleImage(material,uv);
    const float u=uv.x, v=uv.y;
    constexpr float tau=6.2831853f;
    switch (material) {
    case 1: { // 青铜鼎：铜绿与铸纹
        const float patina=.5f+.5f*std::sin(tau*(4*u+v))*std::sin(tau*(7*v-u));
        return Vec3{.22f,.13f,.046f}*(1-patina)+Vec3{.042f,.24f,.18f}*patina;
    }
    case 2: { // 玉璧：冷色玉质，保留明亮的青绿色
        const float vein=std::sin(tau*(3*u+2*v)+.8f*std::sin(tau*4*v));
        return Vec3{.045f,.78f,.56f}*(.91f+.09f*vein);
    }
    case 4: { // 陶罐 A：暖色红陶和两道赭色弦纹
        const bool band=std::abs(v-.33f)<.018f || std::abs(v-.49f)<.018f;
        const Vec3 clay=band ? Vec3{.62f,.13f,.025f} : Vec3{.90f,.135f,.040f};
        return clay*(.96f+.04f*std::sin(tau*18*v));
    }
    case 5: { // 古镜：暗金属镜面。圆盘 UV 中心为 (0.5,0.5)，半径 0.48
        const float x=u-.5f, y=v-.5f;
        const float r2=x*x+y*y;
        if (r2>.465f*.465f) return {.25f,.11f,.032f};
        if (r2>.442f*.442f || std::abs(r2-.42f*.42f)<.003f) return {.70f,.39f,.095f};
        return {.033f,.042f,.050f};
    }
    case 6: { // 青花瓷：白釉、口足圈线和缠枝波纹
        const float wave=.065f*std::sin(tau*6*u);
        const bool blue=v<.04f || v>.96f || std::abs(v-.20f)<.012f
                      || std::abs(v-.80f)<.012f || std::abs(std::abs(v-.50f)-std::abs(wave))<.015f;
        return blue ? Vec3{.025f,.10f,.37f} : Vec3{.85f,.91f,.93f};
    }
    case 7: { // 木展台：深棕木纹与上下收边
        const float grain=std::sin(tau*14*v+1.5f*std::sin(tau*3*u));
        if (v<.07f || v>.93f) return {.105f,.035f,.014f};
        return Vec3{.245f,.083f,.029f}*(.89f+.11f*grain);
    }
    case 8: return {.53f,.26f,.095f}; // 挡光台
    default: return {.5f,.5f,.5f};
    }
}
} // namespace museum
