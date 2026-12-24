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
    // B 区的背景移到 P 后方，避免相机看不见接影点。
    quad({1.6f,2,8},{6.4f,2,8},{6.4f,-1,8},{1.6f,-1,8},1);
    quad({7.1f,.9f,2},{8.9f,.9f,2},{8.9f,-.9f,2},{7.1f,-.9f,2},2);
    quad({-8,-1,9},{16,-1,9},{16,-1,-6},{-8,-1,-6},3);
    // 与 yxj 场景约定一致，材质 8 的箱体位于灯到 P 的连线上。
    const float x=3.423077f, a=x-.35f, b=x+.35f, y=.2f, z=4.5f, w=5.1f;
    quad({a,y,z},{b,y,z},{b,-1,z},{a,-1,z},8);
    quad({b,y,w},{a,y,w},{a,-1,w},{b,-1,w},8);
    quad({a,y,w},{a,y,z},{a,-1,z},{a,-1,w},8);
    quad({b,y,z},{b,y,w},{b,-1,w},{b,-1,z},8);
    quad({a,y,w},{b,y,w},{b,y,z},{a,y,z},8);
    quad({a,-1,z},{b,-1,z},{b,-1,w},{a,-1,w},8);
    scene.materials[3].ks=.04f;
    scene.materials[8].shininess=16;
    return scene;
}
}
