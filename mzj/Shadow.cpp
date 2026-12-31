#include "RasterTools.h"
#include <chrono>
#include <iostream>

namespace museum {
// 毛子荐 · B 区单张透视阴影图。灯看向接影点 P，深度为沿灯前向的距离。
static bool samePoint(Vec3 a, Vec3 b) {
    return a.x==b.x && a.y==b.y && a.z==b.z;
}

void moveLight(Frame& f, Vec3 delta) {
    if (samePoint(delta,{})) return;
    f.scene.light=f.scene.light+delta;
    f.shadowDirty=true;
}

bool moveBlocker(Frame& f, float deltaX) {
    if (deltaX==0) return false;
    // 有物体编号时只认 104，并校验材质。仅全场未赋号的旧场景按材质 8 兼容。
    auto& triangles=f.scene.triangles;
    const bool legacy=std::all_of(triangles.begin(),triangles.end(),
        [](const Triangle& t){ return t.objectId==-1; });
    bool moved=false;
    for (Triangle& tri : triangles) {
        if (tri.material!=8 || (!legacy && tri.objectId!=104)) continue;
        tri.a.pos.x+=deltaX;
        tri.b.pos.x+=deltaX;
        tri.c.pos.x+=deltaX;
        moved=true;
    }
    if (moved) f.shadowDirty=true;
    return moved;
}

void updateShadowMap(Frame& f) {
    ShadowMap& map=f.shadowMap;
    const Scene& scene=f.scene;
    const int n=ShadowMap::size;
    // 只缓存光源几何深度。相机、着色模式、光色和强度不改变遮挡关系。
    if (!f.shadowDirty && map.version && samePoint(map.lightCamera.eye,scene.light)
        && samePoint(map.target,scene.receiver) && map.triangleCount==scene.triangles.size())
        return;

    Camera& c=map.lightCamera;
    c.eye=scene.light;
    map.target=scene.receiver;
    Vec3 aim=map.target-c.eye;
    c.forward=dot(aim,aim)>1.e-10f ? unit(aim) : Vec3{0,-1,0};
    c.up=std::abs(c.forward.y)>.99f ? Vec3{0,0,1} : Vec3{0,1,0};
    c.aspect=1.f;
    c.tanHalfFovY=1.f; // 垂直 FOV 90 度
    c.nearZ=.1f;
    c.farZ=30.f;
    map.depth.assign(n*n,std::numeric_limits<float>::infinity());

    for (const Triangle& tri : scene.triangles) {
        const auto poly=clipTriangle(c,tri);
        for (std::size_t i=1; i+1<poly.size(); ++i) {
            const Triangle t{poly[0],poly[i],poly[i+1],tri.material,tri.objectId};
            const raster::ScreenTriangle screen(c,t,n,n);
            // 灯必须能看到挡光板的两面。
            if (std::abs(screen.area)<1.e-6f) continue;
            screen.forPixels(n,n,[&](int index,raster::Weights k) {
                map.depth[index]=std::min(map.depth[index],k.z);
            });
        }
    }
    map.triangleCount=scene.triangles.size();
    ++map.version;
    map.updateTimeMs=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    f.shadowDirty=false;
}

ShadowSample sampleShadow(const ShadowMap& map, Vec3 world) {
    ShadowSample sample;
    constexpr int n=ShadowMap::size;
    if (map.depth.size()!=n*n) return sample;
    const Camera& c=map.lightCamera;
    const Vec3 v=toView(c,world);
    sample.lightDepth=v.z;
    if (v.z<c.nearZ || v.z>c.farZ) return sample;
    const Vec2 uv=raster::projectView(c,v,n,n).xy;
    // 单张图只覆盖灯朝向 P 的视锥。图外不取边缘深度，按未遮挡处理。
    if (!(uv.x>=0 && uv.x<n && uv.y>=0 && uv.y<n)) return sample;
    sample.inMap=true;
    sample.x=int(uv.x);
    sample.y=int(uv.y);
    sample.shadowDepth=map.depth[sample.y*n+sample.x];
    sample.occluded=(sample.lightDepth > sample.shadowDepth + map.bias);
    return sample;
}

void drawShadowMap(const ShadowMap& map, Pixels& pixels) {
    constexpr int n=ShadowMap::size;
    constexpr int side=W<H ? W : H;
    pixels.assign(W*H,0x132327);
    if (map.depth.size()!=n*n) return;
    // 等比例居中显示。非线性灰度只用于观察，采样仍返回真实的线性深度。
    for (int y=0;y<side;++y) for (int x=0;x<side;++x) {
        int sx=(2*x+1)*n/(2*side), sy=(2*y+1)*n/(2*side);
        float d=map.depth[sy*n+sx];
        unsigned gray=std::isfinite(d) ? unsigned(255.f/(1+d*.16f)) : 0;
        pixels[(y+(H-side)/2)*W+x+(W-side)/2]=gray*0x010101u;
    }
}

void logReceiver(const Frame& f, const ReceiverProbe& p) {
    const auto& s=p.shadow;
    const auto& target=f.scene.receiver;
    std::cout << "P=(" << target.x << "," << target.y << "," << target.z
              << ")  cameraVisible=" << p.visible << "  cameraDepth=" << p.cameraDepth;
    if (!p.visible) {
        std::cout << "  P 不可见，请按 2 恢复机位。\n";
        return;
    }
    std::cout << "  texSample=(" << p.texel.x << "," << p.texel.y << "," << p.texel.z
              << ")  lightDepth=" << s.lightDepth << "  shadowDepth=" << s.shadowDepth
              << "  mapXY=(" << s.x << "," << s.y << ")  bias=" << f.shadowMap.bias
              << "  version=" << f.shadowMap.version << "  updateTimeMs=" << f.shadowMap.updateTimeMs << "  "
              << (!s.inMap ? "outside" : s.occluded ? "occluded" : "lit")
              << "  linearRGB=(" << p.color.x << "," << p.color.y << "," << p.color.z << ")\n";
}
} // namespace museum
