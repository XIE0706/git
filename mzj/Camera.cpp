#include "Museum.h"

namespace museum {
// 模块负责人：毛子荐。每段有一个独立的控制点，P(t) 为二次 Bézier 曲线。
Camera cameraAt(float route, float advance) {
    const Vec3 stops[] = {{-2,0,-3}, {0,0,0}, {4,0,0}, {8,0,0}};
    const Vec3 controls[] = {{0,0,-3}, {2,0,-2}, {6,0,-2}};
    route = std::clamp(route, 0.f, 3.f);
    const int i = std::min(2, int(route));
    const float t = route - i, s = 1-t;
    Camera camera;
    camera.eye = stops[i]*(s*s) + controls[i]*(2*s*t) + stops[i+1]*(t*t);
    // 练习中各观察点均朝向 +Z。之后可为每个点单独设置朝向。
    camera.eye = camera.eye + camera.forward*advance;
    return camera;
}

Vec3 toView(const Camera& camera, Vec3 world) {
    Vec3 z = unit(camera.forward), x = unit(cross(camera.up,z)), y = cross(z,x);
    Vec3 delta = world - camera.eye;
    return {dot(delta,x), dot(delta,y), dot(delta,z)};
}

// 俯视图：把 X、Z 换到屏幕坐标。相邻采样点用线段连接，圆盘用逐行填充。
void drawMap(Pixels& pixels, const Camera& camera) {
    auto plot = [&](int x, int y, unsigned rgb) {
        if (x>=16 && x<196 && y>=16 && y<106) pixels[y*W+(W-212+x)]=rgb;
    };
    auto map = [](Vec3 p) { return Vec2{60+14*p.x, 48-14*p.z}; };
    auto disk = [&](Vec2 p, int r, unsigned rgb) {
        for (int y=-r; y<=r; ++y) {
            int half = int(std::sqrt(float(r*r-y*y)));
            for (int x=-half; x<=half; ++x) plot(int(p.x)+x, int(p.y)+y, rgb);
        }
    };
    auto line = [&](Vec2 a, Vec2 b, unsigned rgb) {
        int count = 1 + int(std::max(std::abs(b.x-a.x),std::abs(b.y-a.y)));
        for (int i=0; i<=count; ++i) {
            float t = float(i)/count;
            Vec2 p = a*(1-t)+b*t;
            plot(int(p.x),int(p.y),rgb);
        }
    };
    for (int y=16; y<106; ++y)
        for (int x=16; x<196; ++x) plot(x,y,0x10262a);
    Vec2 last = map(cameraAt(0).eye);
    for (int i=1; i<=90; ++i) {
        Vec2 p = map(cameraAt(i/30.f).eye);
        line(last,p,0x79c6b2);
        last=p;
    }
    for (int i=0; i<=3; ++i) disk(map(cameraAt(float(i)).eye),3,0xeee1c1);
    Vec2 here = map(camera.eye);
    line(here,map(camera.eye+camera.forward*.8f),0xffb553);
    disk(here,4,0xffb553);
}
}
