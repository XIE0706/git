#pragma once
#include "Museum.h"

// 毛子荐 · 主相机和光源共享投影、像素中心和深度插值，避免两套坐标约定。
namespace museum::raster {
struct ScreenPoint { Vec2 xy; float invZ; };

inline ScreenPoint projectView(const Camera& camera, Vec3 view, int width, int height) {
    const float halfHeight=view.z*camera.tanHalfFovY;
    return {{(1+view.x/(halfHeight*camera.aspect))*.5f*width,
             (1-view.y/halfHeight)*.5f*height}, 1/view.z};
}

inline float edge(Vec2 a, Vec2 b, Vec2 p) {
    return (b.x-a.x)*(p.y-a.y) - (b.y-a.y)*(p.x-a.x);
}

struct Weights { float a,b,c,z; };
struct ScreenTriangle {
    ScreenPoint A,B,C;
    float area;
    ScreenTriangle(const Camera& camera, const Triangle& tri, int width, int height) {
        A=projectView(camera,toView(camera,tri.a.pos),width,height);
        B=projectView(camera,toView(camera,tri.b.pos),width,height);
        C=projectView(camera,toView(camera,tri.c.pos),width,height);
        area=edge(A.xy,B.xy,C.xy);
    }

    // 观察空间中 w=z。先插值 1/z，再得到三个经过透视校正的权重。
    bool weightsAt(Vec2 p, Weights& k) const {
        float a=edge(B.xy,C.xy,p)/area;
        float b=edge(C.xy,A.xy,p)/area;
        float c=edge(A.xy,B.xy,p)/area;
        if (a<0 || b<0 || c<0) return false;
        a*=A.invZ; b*=B.invZ; c*=C.invZ;
        float z=1/(a+b+c);
        k={a*z,b*z,c*z,z};
        return true;
    }

    template<class Visit>
    void forPixels(int width, int height, Visit visit) const {
        int x0=std::max(0,int(std::min({A.xy.x,B.xy.x,C.xy.x})));
        int x1=std::min(width-1,int(std::max({A.xy.x,B.xy.x,C.xy.x})));
        int y0=std::max(0,int(std::min({A.xy.y,B.xy.y,C.xy.y})));
        int y1=std::min(height-1,int(std::max({A.xy.y,B.xy.y,C.xy.y})));
        for (int y=y0; y<=y1; ++y) for (int x=x0; x<=x1; ++x) {
            Weights k;
            if (weightsAt({x+.5f,y+.5f},k)) visit(y*width+x,k);
        }
    }
};
} // namespace museum::raster
