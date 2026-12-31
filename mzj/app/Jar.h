#pragma once
#include "Museum.h"

namespace museum {
// 毛子荐。保存启动时和切换后的顶点 X，来回移动只赋值，不累计加减。
class JarSwitch {
    struct Part { std::size_t index; Vec3 originalX,otherX; };
    std::vector<Part> parts;
    float start=0;
    bool flipped=false;
    bool prepare(const Scene& scene);
public:
    JarSwitch();
    bool toggle(Frame& frame);
    float offset() const;
};
int checkJar(Frame& frame);
}
