#include "Jar.h"
#include "Resources.h"
#include <cstdlib>
#include <iostream>
#include <string>

namespace museum {
namespace {
// 毛子荐。只有陶罐 A 使用这个物体编号，材质 4 不能单独用来识别物体。
constexpr int jarId=101, pottery=4;
constexpr float shift=1.8f;
constexpr char variable[]="YXJ_JAR_A_OFFSET";
Vec3 xs(const Triangle& t) { return {t.a.pos.x,t.b.pos.x,t.c.pos.x}; }
bool equal(Vec3 a,Vec3 b) { return a.x==b.x && a.y==b.y && a.z==b.z; }
bool translated(Vec3 a,Vec3 b,float delta) {
    return a.y==b.y && a.z==b.z && std::abs((b.x-a.x)-delta)<1.e-5f;
}
std::string readOffset() {
    char* text=nullptr;
    _dupenv_s(&text,nullptr,variable);
    std::string value=text ? text : "";
    std::free(text);
    return value;
}
// 环境变量只影响本进程。仅在尚无编号的正式场景中，首次按 J 时对照一次。
struct OffsetScope {
    std::string old=readOffset();
    ~OffsetScope() { _putenv_s(variable,old.c_str()); }
};
} // namespace

JarSwitch::JarSwitch() {
    const auto value=readOffset();
    if (!value.empty()) start=std::strtof(value.c_str(),nullptr);
}
float JarSwitch::offset() const { return flipped ? shift-start : start; }

bool JarSwitch::prepare(const Scene& scene) {
    if (start!=0 && start!=shift) {
        std::cerr << "[J] 自定义偏移已保留。使用 J 请把 YXJ_JAR_A_OFFSET 设为 0 或 1.8 后重新启动。\n";
        return false;
    }
    std::vector<Part> found;
    const float delta=start==0 ? shift : -shift;
    const auto& tris=scene.triangles;
    bool identified=std::any_of(tris.begin(),tris.end(),[](const Triangle& t){return t.objectId==jarId;});
    if (identified) {
        for (size_t i=0;i<tris.size();++i) {
            const Triangle& t=tris[i];
            if (t.objectId!=jarId) continue;
            if (t.material!=pottery) return false; // 已有编号冲突，暂停移动
            Vec3 x=xs(t);
            found.push_back({i,x,x+Vec3{delta,delta,delta}});
        }
    } else {
        // 旧版 yxj：重建另一偏移的参考场景。只采纳经核对确实整面平移的陶罐三角形。
        // 不替换当前场景，保留交互中改过的灯和挡光台，也不替同学伪造 objectId。
        OffsetScope restore;
        if (_putenv_s(variable,start==0 ? "1.8" : "0")!=0) return false;
        const Scene reference=loadMuseumScene();
        if (reference.triangles.size()!=tris.size()) return false;
        for (size_t i=0;i<tris.size();++i) {
            const auto& a=tris[i];
            const auto& b=reference.triangles[i];
            if (a.material!=b.material || a.objectId!=b.objectId) return false;
            if (a.material!=pottery) continue;
            if (equal(a.a.pos,b.a.pos) && equal(a.b.pos,b.b.pos) && equal(a.c.pos,b.c.pos)) continue;
            if (a.objectId!=-1 || !translated(a.a.pos,b.a.pos,delta)
                || !translated(a.b.pos,b.b.pos,delta) || !translated(a.c.pos,b.c.pos,delta))
                return false;
            found.push_back({i,xs(a),xs(b)});
        }
    }
    if (found.empty()) return false;
    parts=std::move(found);
    std::cout << "[J] " << (identified ? "objectId=101" : "未赋号，已核对两次建模的位移")
              << "  triangles=" << parts.size() << "\n";
    return true;
}

bool JarSwitch::toggle(Frame& frame) {
    if (parts.empty() && !prepare(frame.scene)) {
        std::cerr << "[J] 无法安全识别陶罐 A，场景未改。可用 YXJ_JAR_A_OFFSET=0 和 1.8 分别启动。\n";
        return false;
    }
    for (const Part& p:parts) {
        Triangle& t=frame.scene.triangles[p.index];
        Vec3 x=flipped ? p.originalX : p.otherX;
        t.a.pos.x=x.x; t.b.pos.x=x.y; t.c.pos.x=x.z;
    }
    flipped=!flipped;
    frame.shadowDirty=true;
    std::cout << "[J] 陶罐 A  offsetX=" << offset() << "  shadowDirty=1\n";
    return true;
}

// 无窗口复验走同一个开关。对全部三角形逐顶点核对，切回时要求精确相等。
int checkJar(Frame& f) {
    f.camera=cameraAt(3);
    updateShadowMap(f);
    const Camera camera=f.camera;
    const Scene baseline=f.scene;
    const auto env=readOffset();
    JarSwitch jar;
    const float origin=jar.offset();
    for (int step=1;step<=4;++step) {
        auto version=f.shadowMap.version;
        if (!jar.toggle(f) || !f.shadowDirty || readOffset()!=env) return 31;
        if (!equal(camera.eye,f.camera.eye) || !equal(camera.forward,f.camera.forward)
            || !equal(baseline.light,f.scene.light) || baseline.triangles.size()!=f.scene.triangles.size())
            return 32;
        size_t moved=0;
        for (size_t i=0;i<baseline.triangles.size();++i) {
            const Triangle &a=baseline.triangles[i], &b=f.scene.triangles[i];
            if (equal(a.a.pos,b.a.pos) && equal(a.b.pos,b.b.pos) && equal(a.c.pos,b.c.pos)) continue;
            const float dx=jar.offset()-origin;
            if (step%2==0 || a.material!=pottery || (a.objectId!=-1 && a.objectId!=jarId)
                || !translated(a.a.pos,b.a.pos,dx) || !translated(a.b.pos,b.b.pos,dx)
                || !translated(a.c.pos,b.c.pos,dx)) return 33;
            ++moved;
        }
        if ((step%2!=0)!=(moved!=0)) return 34;
        updateShadowMap(f);
        if (f.shadowDirty || f.shadowMap.version!=version+1) return 35;
        std::cout << "[check-jar] moved=" << moved << " version=" << f.shadowMap.version << "\n";
    }
    std::cout << "PASS: camera 3, jar only, exact restoration, light and shadow cache.\n";
    return 0;
}
} // namespace museum
