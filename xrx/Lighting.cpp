#include "Museum.h"

namespace museum {
// 仅作联调，采用环境光和漫反射。正式模块需补三种着色及阴影。
Vec3 shade(const Frame& frame, const Fragment& p) {
    const Vec3 l = unit(frame.scene.light - p.world);
    const float diffuse = std::max(0.f, dot(p.normal, l));
    return p.albedo * (0.35f + 0.65f * diffuse);
}
}
