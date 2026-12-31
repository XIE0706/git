#include "RasterTools.h"
#include <fstream>
#include <iostream>
#include <string>

using namespace museum;

namespace {
bool saveImage(const std::string& path, const Pixels& pixels) {
    std::ofstream out(path,std::ios::binary);
    out << "P6\n" << W << ' ' << H << "\n255\n";
    for (auto rgb : pixels) {
        out.put(char(rgb>>16)); out.put(char(rgb>>8)); out.put(char(rgb));
    }
    return out.good();
}

bool closeTo(float a, float b) { return std::abs(a-b)<1.e-4f; }

// 毛子荐：含同材质的其他物体、错误材质和未编号三角形，B 键只能移动挡光台。
bool checkBlockerSelection() {
    Frame test;
    auto& tris=test.scene.triangles;
    tris={{{},{},{},8,104},{{},{},{},8,105},{{},{},{},7,104},
          {{},{},{},8,-1},{{},{},{},8,104}};
    test.shadowDirty=false;
    if (!moveBlocker(test,1.f) || !test.shadowDirty) return false;
    for (size_t i=0;i<tris.size();++i) {
        const float expected=(i==0 || i==4) ? 1.f : 0.f;
        for (const auto* v:{&tris[i].a,&tris[i].b,&tris[i].c})
            if (v->pos.x!=expected || v->pos.y!=0 || v->pos.z!=0) return false;
    }
    tris={{{},{},{},8,105},{{},{},{},8,-1}};
    test.shadowDirty=false;
    if (moveBlocker(test,1.f) || test.shadowDirty) return false;
    tris={{{},{},{},8,-1},{{},{},{},7,-1}};
    return moveBlocker(test,1.f) && test.shadowDirty && tris[0].a.pos.x==1 && tris[1].a.pos.x==0;
}

// 屏幕重心处三顶点投影权重相同，校正后应为 4:2:1，而非 1:1:1。
bool checkInterpolation() {
    Camera cam;
    Triangle t{{{-1,0,1},{},{},{{1,0,0},0}},{{0,1,2},{},{},{{0,1,0},1}},
               {{1,0,4},{},{},{{0,0,1},0}},0};
    const auto q=interpolate(t.a,t.b,.25f);
    const raster::ScreenTriangle s(cam,t,W,H);
    raster::Weights k;
    return closeTo(q.lighting.matte.x,.75f) && closeTo(q.lighting.specular,.25f)
        && s.weightsAt((s.A.xy+s.B.xy+s.C.xy)*(1.f/3),k)
        && closeTo(k.a,4.f/7) && closeTo(k.b,2.f/7) && closeTo(k.c,1.f/7);
}
} // namespace

// 无窗口实验二。先固定灯和相机，只让挡光台动一次，再独立检查移灯与缓存。
int checkShadow(Frame& f) {
    if (!checkInterpolation()) return 10;
    if (!checkBlockerSelection()) return 26;
    std::cout << "PASS: blocker ID 104, material 8, unrelated objects and legacy scene.\n";
    f.camera=cameraAt(2);
    const Vec3 light=f.scene.light;
    const ShadingMode modes[]={ShadingMode::Flat,ShadingMode::Gouraud,ShadingMode::Phong};
    const char* names[]={"Flat","Gouraud","Phong"};
    ReceiverProbe before[3];
    Pixels pixels;
    for (int step=0;step<2;++step) {
        if (step && (!moveBlocker(f,blockerShift) || !f.shadowDirty)) return 11;
        const std::string state=step ? "after" : "before";
        const auto version=f.shadowMap.version+1;
        updateShadowMap(f);
        if (f.shadowDirty || f.shadowMap.version!=version) return 12;
        const auto time=f.shadowMap.updateTimeMs;
        drawShadowMap(f.shadowMap,pixels);
        if (!saveImage("shadow-"+state+".ppm",pixels)) return 13;
        Pixels previous;
        for (int i=0;i<3;++i) {
            f.mode=modes[i];
            updateShadowMap(f);
            ReceiverProbe p;
            rasterize(f,pixels,&p);
            std::cout << state << " " << names[i] << " ";
            logReceiver(f,p);
            if (f.shadowMap.version!=version || f.shadowMap.updateTimeMs!=time) return 14;
            if (!p.visible || !p.shadow.inMap || p.shadow.occluded!=(step==0)) return 15;
            if (!closeTo(p.cameraDepth,6) || !std::isfinite(p.shadow.shadowDepth)) return 16;
            if (!step) before[i]=p;
            else {
                const auto& a=before[i];
                const Vec3 diff=a.texel-p.texel;
                if (dot(diff,diff)>1.e-8f || !closeTo(a.shadow.lightDepth,p.shadow.lightDepth)
                    || a.shadow.x!=p.shadow.x || a.shadow.y!=p.shadow.y
                    || a.shadow.shadowDepth>=p.shadow.shadowDepth || p.color.x<=a.color.x) return 17;
            }
            if (pixels==previous) return 18;
            if (!saveImage("exp2-"+std::string(names[i])+"-"+state+".ppm",pixels)) return 19;
            previous=pixels;
        }
    }
    const auto version=f.shadowMap.version;
    f.camera=cameraAt(1);
    updateShadowMap(f);
    if (f.shadowMap.version!=version || sampleShadow(f.shadowMap,light).inMap) return 20;
    moveLight(f,{.5f,0,0});
    if (!f.shadowDirty) return 21;
    updateShadowMap(f);
    if (f.shadowMap.version!=version+1 || !closeTo(f.shadowMap.lightCamera.eye.x,light.x+.5f)) return 22;
    updateShadowMap(f);
    if (f.shadowMap.version!=version+1) return 23;
    f.setScene(f.scene);
    if (!f.shadowDirty) return 24;
    updateShadowMap(f);
    if (f.shadowMap.version!=version+2) return 25;
    std::cout << "PASS: Flat/Gouraud/Phong, perspective, visibility, blocker, light and cache.\n";
    return 0;
}
