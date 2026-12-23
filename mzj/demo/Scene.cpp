#include "Museum.h"

namespace museum {
// 仅供联调的展板和地面。场景模块接入后由 ../yxj/Scene.cpp 替代本文件。
Scene buildScene() {
    Scene scene;
    auto quad = [&](Vec3 a, Vec3 b, Vec3 c, Vec3 d, int material) {
        const Vec3 n = unit(cross(b-a, c-a));
        Vertex A{a,{0,0},n}, B{b,{1,0},n}, C{c,{1,1},n}, D{d,{0,1},n};
        scene.triangles.push_back({A,B,C,material});
        scene.triangles.push_back({A,C,D,material});
    };
    // 第一块展板的上边 AB 用作实验一的练习输入。
    quad({-1.1f,.5f,1.5f},{1.1f,.5f,3.5f},{1.1f,-.5f,3.5f},{-1.1f,-.5f,1.5f},0);
    quad({2.8f,.8f,2},{5.2f,.8f,2},{5.2f,-.8f,2},{2.8f,-.8f,2},1);
    quad({7.1f,.9f,2},{8.9f,.9f,2},{8.9f,-.9f,2},{7.1f,-.9f,2},2);
    quad({-8,-1,9},{16,-1,9},{16,-1,-6},{-8,-1,-6},3);
    return scene;
}
}
