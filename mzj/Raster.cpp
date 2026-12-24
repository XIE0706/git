#include "RasterTools.h"

namespace museum {
// 毛子荐 · 颜色缓冲只在最后编码一次，之前所有颜色均为线性 RGB。
static unsigned pack(Vec3 c) {
    auto channel=[](float x){ return unsigned(255*std::sqrt(std::clamp(x,0.f,1.f))+.5f); };
    return (channel(c.x)<<16) | (channel(c.y)<<8) | channel(c.z);
}
static Vec3 multiply(Vec3 a, Vec3 b) {
    return {a.x*b.x,a.y*b.y,a.z*b.z};
}

// 三种模式共用这一个入口。Flat/Gouraud 用白色计算光照，再逐像素贴图。
// Phong 在片元处调用，向现有 shade() 传入已采样的纹理颜色。
static LightingTerms evaluate(const Frame& f, const Fragment& p) {
    const Light light=f.scene.pointLight();
    const Material m=f.scene.materialFor(p.material);
    const Vec3 l=unit(light.position-p.world);
    const Vec3 v=unit(f.camera.eye-p.world);
    const float nl=dot(p.normal,l);
    float specular=0;
    if (nl>0 && m.ks>0) {
        Vec3 r=p.normal*(2*nl)-l;
        specular=m.ks*std::pow(std::max(0.f,dot(r,v)),m.shininess);
    }
    return {shade(f,p),specular};
}

static LightingTerms atPoint(const Frame& f, int id, Vec3 world, Vec3 normal, Vec2 uv) {
    return evaluate(f,{world,unit(normal),{1,1,1},uv,toView(f.camera,world).z,id});
}

// 按原始三角形着色。裁剪成多个子三角形后不重复计算面光照。
static LightingTerms prepareLighting(const Frame& f, Triangle& tri) {
    const auto& a=tri.a;
    const auto& b=tri.b;
    const auto& c=tri.c;
    if (f.mode==ShadingMode::Flat) {
        const Vec3 center=(a.pos+b.pos+c.pos)*(1.f/3);
        return atPoint(f,tri.material,center,cross(b.pos-a.pos,c.pos-a.pos),
                       (a.uv+b.uv+c.uv)*(1.f/3));
    }
    if (f.mode==ShadingMode::Gouraud) {
        for (Vertex* v : {&tri.a,&tri.b,&tri.c})
            v->lighting=atPoint(f,tri.material,v->pos,v->normal,v->uv);
    }
    return {};
}

static Vec3 fragmentColor(const Frame& f, const Triangle& tri, const LightingTerms& face,
                          raster::Weights k, ReceiverProbe* probe) {
    const Vertex &a=tri.a, &b=tri.b, &c=tri.c;
    const Vec2 uv=a.uv*k.a+b.uv*k.b+c.uv*k.c;
    const Vec3 world=a.pos*k.a+b.pos*k.b+c.pos*k.c;
    const Vec3 texel=texture(tri.material,uv);
    const Vec3 ambient=texel*f.scene.materialFor(tri.material).ka;
    LightingTerms lit=face;
    if (f.mode==ShadingMode::Gouraud) {
        // k 已做 1/z 校正，绝不能改用屏幕空间的线性重心坐标。
        lit.matte=a.lighting.matte*k.a+b.lighting.matte*k.b+c.lighting.matte*k.c;
        lit.specular=a.lighting.specular*k.a+b.lighting.specular*k.b+c.lighting.specular*k.c;
    }
    if (f.mode==ShadingMode::Phong) {
        Vec3 normal=unit(a.normal*k.a+b.normal*k.b+c.normal*k.c);
        lit=evaluate(f,{world,normal,texel,uv,k.z,tri.material});
    } else {
        lit.matte=multiply(texel,lit.matte);
    }

    // 阴影不随顶点颜色插值。三种模式在同一个世界点查询同一张深度图。
    const ShadowSample shadow=sampleShadow(f.shadowMap,world);
    Vec3 color=ambient;
    if (!shadow.occluded) {
        const Light light=f.scene.pointLight();
        const float s=lit.specular;
        const Vec3 direct=lit.matte-ambient+Vec3{s,s,s};
        color=color+multiply(light.color,direct)*light.intensity;
    }
    if (probe) {
        probe->texel=texel;
        probe->color=color;
        probe->shadow=shadow;
        probe->cameraDepth=k.z;
    }
    return color;
}

void rasterize(const Frame& f, Pixels& pixels, ReceiverProbe* probe) {
    pixels.assign(W*H,0x18242b);
    std::vector<float> depth(W*H,f.camera.farZ+1);
    Vec3 target{};
    Vec2 sample{};
    if (probe) {
        *probe={};
        target=toView(f.camera,f.scene.receiver);
        if (target.z<f.camera.nearZ || target.z>f.camera.farZ) probe=nullptr;
        else {
            sample=raster::projectView(f.camera,target,W,H).xy;
            probe->screen=sample;
            if (sample.x<0 || sample.x>=W || sample.y<0 || sample.y>=H) probe=nullptr;
        }
    }

    for (Triangle tri : f.scene.triangles) {
        const LightingTerms face=prepareLighting(f,tri);
        auto poly=clipTriangle(f.camera,tri);
        for (std::size_t i=1; i+1<poly.size(); ++i) {
            const Triangle t{poly[0],poly[i],poly[i+1],tri.material,tri.objectId};
            const raster::ScreenTriangle screen(f.camera,t,W,H);
            if (screen.area<=1.e-6f) continue; // 屏幕 y 向下，顺时针为正面
            screen.forPixels(W,H,[&](int index,raster::Weights k) {
                if (k.z>=depth[index]) return;
                depth[index]=k.z;
                pixels[index]=pack(fragmentColor(f,t,face,k,nullptr));
            });

            // 在精确投影位置额外采样，避免把相邻像素误认为固定世界点 P。
            raster::Weights k;
            if (probe && screen.weightsAt(sample,k) && k.z<probe->cameraDepth) {
                fragmentColor(f,t,face,k,probe);
                probe->visible=std::abs(k.z-target.z)<1.e-3f;
            }
        }
    }
}
} // namespace museum
