#include "Museum.h"

namespace museum {
namespace {
Vec3 safeUnit(Vec3 value) {
    const float lengthSquared = dot(value, value);
    if (lengthSquared <= 1.e-20f) return {};
    return value * (1.f / std::sqrt(lengthSquared));
}
} // namespace

// 谢润鑫：只计算局部光照的环境光与漫反射。
// 高光、灯色、强度、贴图、阴影和最终编码由 mzj/Raster.cpp 统一处理。
Vec3 shade(const Frame& frame, const Fragment& pixel) {
    const Light light = frame.scene.pointLight();
    const Material material = frame.scene.materialFor(pixel.material);
    const Vec3 normal = safeUnit(pixel.normal);
    const Vec3 toLight = safeUnit(light.position - pixel.world);
    const float diffuse = std::max(0.f, dot(normal, toLight));
    return pixel.albedo * (material.ka + material.kd * diffuse);
}
} // namespace museum
