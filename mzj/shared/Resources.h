#pragma once
#include "Museum.h"

namespace museum {
// 毛子荐。加载时定位资源，绘制时只读 CPU 缓存。
bool loadTextures();
bool checkTextures();
Vec3 sampleImage(int material, Vec2 uv);
Scene loadMuseumScene();
}
