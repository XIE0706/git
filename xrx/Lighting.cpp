#include "Museum.h"
#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

namespace museum {
namespace {
struct DefaultMaterialParams {
    float ambient;
    float diffuse;
    float specular;
    float shininess;
};

// 临时默认，等待 Material/Light 接口替换。
constexpr DefaultMaterialParams kTemporaryDefaultMaterial{0.15f, 0.75f, 0.25f, 32.f};
constexpr float kDraftShadowBias = 0.05f;
constexpr bool kEnableLightingDraftLog = false;

struct Mat4Draft {
    float m[4][4]{};
};

struct Vec4Draft {
    float x, y, z, w;
};

struct ShadowMapDraft {
    int width = 0;
    int height = 0;
    std::vector<float> depth;
    Mat4Draft lightViewProj;
    Vec3 lightPosition{};
    Vec3 target{};
    Vec3 lightForward{};
    float nearPlane = 0.f;
    float farPlane = 0.f;
    float fovY = 0.f;
    bool projectionReady = false;
    bool mapReady = false;
    std::uint64_t version = 0;
    std::uint64_t updateTime = 0;
};

struct OcclusionDraftResult {
    bool available = false;
    bool occluded = false;
    float lightDepth = 0.f;
    float shadowDepth = 0.f;
};

Vec3 safeUnit(Vec3 value) {
    const float lengthSquared = dot(value, value);
    if (lengthSquared <= 1.e-20f) return {0.f, 0.f, 0.f};
    return value * (1.f / std::sqrt(lengthSquared));
}

Vec4Draft transformDraft(const Mat4Draft& matrix, Vec3 point) {
    return {
        matrix.m[0][0]*point.x + matrix.m[0][1]*point.y + matrix.m[0][2]*point.z + matrix.m[0][3],
        matrix.m[1][0]*point.x + matrix.m[1][1]*point.y + matrix.m[1][2]*point.z + matrix.m[1][3],
        matrix.m[2][0]*point.x + matrix.m[2][1]*point.y + matrix.m[2][2]*point.z + matrix.m[2][3],
        matrix.m[3][0]*point.x + matrix.m[3][1]*point.y + matrix.m[3][2]*point.z + matrix.m[3][3]
    };
}

[[maybe_unused]] bool computeLightViewProjDraft(ShadowMapDraft& map, Vec3 lightPosition,
                                                 Vec3 target, float nearPlane, float farPlane,
                                                 float fovY, int width, int height) {
    if (width <= 0 || height <= 0 || nearPlane <= 0.f || farPlane <= nearPlane
        || fovY <= 0.f || fovY >= 3.14159265f) return false;

    const Vec3 forward = safeUnit(target - lightPosition);
    if (dot(forward, forward) <= 1.e-20f) return false;
    const Vec3 worldUp = std::abs(dot(forward, Vec3{0.f, 1.f, 0.f})) > 0.99f
        ? Vec3{0.f, 0.f, 1.f} : Vec3{0.f, 1.f, 0.f};
    const Vec3 right = safeUnit(cross(worldUp, forward));
    const Vec3 up = cross(forward, right);
    const float tanHalfFovY = std::tan(fovY * 0.5f);
    if (tanHalfFovY <= 0.f) return false;

    Mat4Draft matrix{};
    const float aspect = float(width) / float(height);
    const float xScale = 1.f / (tanHalfFovY * aspect);
    const float yScale = 1.f / tanHalfFovY;
    const float zScale = farPlane / (farPlane - nearPlane);
    const Vec3 eyeOffset = lightPosition * -1.f;
    matrix.m[0][0] = right.x * xScale;
    matrix.m[0][1] = right.y * xScale;
    matrix.m[0][2] = right.z * xScale;
    matrix.m[0][3] = dot(right, eyeOffset) * xScale;
    matrix.m[1][0] = up.x * yScale;
    matrix.m[1][1] = up.y * yScale;
    matrix.m[1][2] = up.z * yScale;
    matrix.m[1][3] = dot(up, eyeOffset) * yScale;
    matrix.m[2][0] = forward.x * zScale;
    matrix.m[2][1] = forward.y * zScale;
    matrix.m[2][2] = forward.z * zScale;
    matrix.m[2][3] = dot(forward, eyeOffset) * zScale
        - nearPlane * farPlane / (farPlane - nearPlane);
    matrix.m[3][0] = forward.x;
    matrix.m[3][1] = forward.y;
    matrix.m[3][2] = forward.z;
    matrix.m[3][3] = dot(forward, eyeOffset);

    map.width = width;
    map.height = height;
    map.depth.clear();
    map.lightViewProj = matrix;
    map.lightPosition = lightPosition;
    map.target = target;
    map.lightForward = forward;
    map.nearPlane = nearPlane;
    map.farPlane = farPlane;
    map.fovY = fovY;
    map.projectionReady = true;
    map.mapReady = false;
    map.version = 0;
    map.updateTime = 0;
    return true;
}

[[maybe_unused]] OcclusionDraftResult isOccludedDraft(Vec3 worldPoint,
                                                      const ShadowMapDraft& map,
                                                      float bias = kDraftShadowBias) {
    OcclusionDraftResult result{};
    if (!map.projectionReady || !map.mapReady || map.width <= 0 || map.height <= 0
        || map.depth.size() != std::size_t(map.width) * std::size_t(map.height)) return result;

    const Vec4Draft clip = transformDraft(map.lightViewProj, worldPoint);
    if (clip.w <= 1.e-20f) return result;
    const float ndcX = clip.x / clip.w;
    const float ndcY = clip.y / clip.w;
    const float lightDepth = clip.z / clip.w;
    if (ndcX < -1.f || ndcX > 1.f || ndcY < -1.f || ndcY > 1.f
        || lightDepth < 0.f || lightDepth > 1.f) return result;

    const int x = std::clamp(int((ndcX * 0.5f + 0.5f) * map.width), 0, map.width - 1);
    const int y = std::clamp(int((0.5f - ndcY * 0.5f) * map.height), 0, map.height - 1);
    const float shadowDepth = map.depth[std::size_t(y) * std::size_t(map.width) + std::size_t(x)];
    if (!std::isfinite(shadowDepth)) return result;

    result.available = true;
    result.lightDepth = lightDepth;
    result.shadowDepth = shadowDepth;
    result.occluded = lightDepth > shadowDepth + bias;
    return result;
}

std::string vectorText(Vec3 value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(4)
        << '(' << value.x << ',' << value.y << ',' << value.z << ')';
    return out.str();
}

void logLightingDraft(const Fragment& pixel, Vec3 shaded) {
    std::clog << "LightingDraft material=" << pixel.material
              << " object=pending interface world=" << vectorText(pixel.world)
              << " cameraDepth=" << pixel.depth
              << " texSample=" << vectorText(pixel.albedo)
              << " lightDepth=pending interface shadowDepth=pending interface"
              << " bias=" << kDraftShadowBias
              << " occluded=pending interface shadowVersion=pending interface"
              << " shadowUpdateTime=pending interface shaded=" << vectorText(shaded) << '\n';
}

struct Experiment2Record {
    int objectId = -1;
    int material = -1;
    bool hasScreenPosition = false;
    int screenX = 0;
    int screenY = 0;
    bool hasWorld = false;
    Vec3 world{};
    bool hasCameraDepth = false;
    float cameraDepth = 0.f;
    bool hasTexSample = false;
    Vec3 texSample{};
    bool hasLightDepth = false;
    float lightDepth = 0.f;
    bool hasShadowDepthBefore = false;
    float shadowDepthBefore = 0.f;
    bool hasShadowDepthAfter = false;
    float shadowDepthAfter = 0.f;
    float bias = kDraftShadowBias;
    bool hasOccludedBefore = false;
    bool occludedBefore = false;
    bool hasOccludedAfter = false;
    bool occludedAfter = false;
    bool hasShadowMetadata = false;
    std::uint64_t shadowVersion = 0;
    std::uint64_t updateTime = 0;
    std::string note = "pending measurements and interfaces";
};

[[maybe_unused]] std::string formatExperiment2Record(const Experiment2Record& record) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(4) << "Experiment2"
        << " object=" << (record.objectId >= 0 ? std::to_string(record.objectId) : "pending")
        << " material=" << (record.material >= 0 ? std::to_string(record.material) : "pending")
        << " screen=";
    if (record.hasScreenPosition) out << '(' << record.screenX << ',' << record.screenY << ')';
    else out << "pending";
    out << " world=" << (record.hasWorld ? vectorText(record.world) : "pending")
        << " cameraDepth=";
    if (record.hasCameraDepth) out << record.cameraDepth; else out << "pending";
    out << " texSample=" << (record.hasTexSample ? vectorText(record.texSample) : "pending")
        << " lightDepth=";
    if (record.hasLightDepth) out << record.lightDepth; else out << "pending interface";
    out << " shadowDepthBefore=";
    if (record.hasShadowDepthBefore) out << record.shadowDepthBefore; else out << "pending interface";
    out << " shadowDepthAfter=";
    if (record.hasShadowDepthAfter) out << record.shadowDepthAfter; else out << "pending interface";
    out << " bias=" << record.bias << " occludedBefore=";
    if (record.hasOccludedBefore) out << (record.occludedBefore ? "true" : "false");
    else out << "pending interface";
    out << " occludedAfter=";
    if (record.hasOccludedAfter) out << (record.occludedAfter ? "true" : "false");
    else out << "pending interface";
    out << " shadowVersion=";
    if (record.hasShadowMetadata) out << record.shadowVersion; else out << "pending interface";
    out << " updateTime=";
    if (record.hasShadowMetadata) out << record.updateTime; else out << "pending interface";
    out << " note=" << record.note;
    return out.str();
}
} // namespace

Vec3 shade(const Frame& frame, const Fragment& pixel) {
    const Vec3 n = safeUnit(pixel.normal);
    const Vec3 toLight = frame.scene.light - pixel.world;
    const Vec3 l = safeUnit(toLight);
    const Vec3 v = safeUnit(frame.camera.eye - pixel.world);
    const float nDotL = dot(n, l);

    float specular = 0.f;
    if (nDotL > 0.f) {
        const Vec3 h = safeUnit(l + v);
        specular = std::pow(std::max(0.f, dot(n, h)), kTemporaryDefaultMaterial.shininess);
    }
    const float diffuse = std::max(0.f, nDotL);
    const float lighting = kTemporaryDefaultMaterial.ambient
        + kTemporaryDefaultMaterial.diffuse * diffuse;
    const Vec3 color = pixel.albedo * lighting
        + Vec3{1.f, 1.f, 1.f} * (kTemporaryDefaultMaterial.specular * specular);
    const Vec3 result{std::max(0.f, color.x), std::max(0.f, color.y), std::max(0.f, color.z)};

    if (kEnableLightingDraftLog) logLightingDraft(pixel, result);
    return result;
}
}
