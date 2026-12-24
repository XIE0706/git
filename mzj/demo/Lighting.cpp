#include "Museum.h"

namespace museum {
// 联调示例。Raster.cpp 决定调用频率，并在纹理采样后统一处理光源可见性。
Vec3 shade(const Frame& frame, const Fragment& p) {
    const Light light = frame.scene.pointLight();
    const Material m = frame.scene.materialFor(p.material);
    const Vec3 l = unit(light.position - p.world);
    const float diffuse = std::max(0.f, dot(p.normal, l));
    return p.albedo * (m.ka + m.kd * diffuse);
}
}
