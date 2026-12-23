#include "Museum.h"

namespace museum {
// 毛子荐 · 演示光栅化。正式联调时与深度和光照模块一起确认缓冲区归属。
struct ScreenPoint { Vec2 xy; float invZ; };
static ScreenPoint project(const Camera& camera, Vec3 world) {
    Vec3 p = toView(camera,world);
    const float y = p.z*camera.tanHalfFovY;
    return {{(1+p.x/(y*camera.aspect))*.5f*W, (1-p.y/y)*.5f*H}, 1/p.z};
}
static float edge(Vec2 a, Vec2 b, Vec2 p) {
    return (b.x-a.x)*(p.y-a.y) - (b.y-a.y)*(p.x-a.x);
}
static unsigned pack(Vec3 c) {
    auto channel=[](float x){ return unsigned(255*std::sqrt(std::clamp(x,0.f,1.f))+.5f); };
    return (channel(c.x)<<16) | (channel(c.y)<<8) | channel(c.z);
}

static void drawTriangle(const Frame& f, const Triangle& tri, Pixels& pixels,
                         std::vector<float>& depth) {
    const Vertex &a=tri.a, &b=tri.b, &c=tri.c;
    auto A=project(f.camera,a.pos), B=project(f.camera,b.pos), C=project(f.camera,c.pos);
    const float area=edge(A.xy,B.xy,C.xy);
    if (area<=1.e-6f) return;  // 屏幕 y 向下，约定顺时针为正面
    int x0=std::max(0,int(std::min({A.xy.x,B.xy.x,C.xy.x})));
    int x1=std::min(W-1,int(std::max({A.xy.x,B.xy.x,C.xy.x})));
    int y0=std::max(0,int(std::min({A.xy.y,B.xy.y,C.xy.y})));
    int y1=std::min(H-1,int(std::max({A.xy.y,B.xy.y,C.xy.y})));
    for (int y=y0; y<=y1; ++y) for (int x=x0; x<=x1; ++x) {
        Vec2 p{x+.5f,y+.5f};
        float wa=edge(B.xy,C.xy,p)/area, wb=edge(C.xy,A.xy,p)/area, wc=edge(A.xy,B.xy,p)/area;
        if (wa<0 || wb<0 || wc<0) continue;

        // 透视校正：此投影下 w=z。先插值 1/z，再把 UV/z 除以它。
        float ka=wa*A.invZ, kb=wb*B.invZ, kc=wc*C.invZ;
        float z=1/(ka+kb+kc);
        int index=y*W+x;
        if (z>=depth[index]) continue;
        depth[index]=z;
        Vec2 uv=(a.uv*ka+b.uv*kb+c.uv*kc)*z;
        Vec3 world=(a.pos*ka+b.pos*kb+c.pos*kc)*z;
        Vec3 normal=unit(a.normal*ka+b.normal*kb+c.normal*kc);
        Fragment fragment{world,normal,texture(tri.material,uv),uv,z,tri.material};
        pixels[index]=pack(shade(f,fragment));
    }
}

void rasterize(const Frame& f, Pixels& pixels) {
    pixels.assign(W*H,0x18242b);
    std::vector<float> depth(W*H,f.camera.farZ+1);
    for (const Triangle& tri : f.scene.triangles) {
        auto poly=clipTriangle(f.camera,tri);
        for (size_t i=1; i+1<poly.size(); ++i)
            drawTriangle(f,{poly[0],poly[i],poly[i+1],tri.material},pixels,depth);
    }
}
}
