#include "Resources.h"
#include "Jar.h"
#include <chrono>
#include <future>
#include <windows.h>
#include <iostream>
#include <fstream>
#include <string>

using namespace museum;

int checkShadow(Frame& f);

namespace {
Frame frame;//当前帧的场景和相机信息
JarSwitch jar;
std::future<Pixels> pending;
bool tracingBounce=false;
Pixels pixels;//存储渲染后的像素信息
float route = 1, advance = 0;//route:相机在漫游路线中的位置 advance：相机额外前进或后退的偏移量
bool playing = false, showMap = true;//是否在自动漫游/显示小地图
bool showDepth=false, blockerMoved=false;
Vec3 initialLight{};
ULONGLONG previousTime = 0;//上一次更新时间

const char* modeName(ShadingMode mode) {
    if (mode==ShadingMode::Flat) return "Flat";
    if (mode==ShadingMode::Gouraud) return "Gouraud";
    return "Phong";
}

void toggleBlocker() {
    if (moveBlocker(frame,blockerMoved ? -blockerShift : blockerShift))
        blockerMoved=!blockerMoved;
    else std::cout << "未找到符合条件的挡光台，请核对编号 104 和材质 8。旧场景仅按材质 8 识别。\n";
}

// 仅给屏幕加四条短线，保留 P 点和附近的原始像素。按 M 可隐藏。
void markReceiver(const ReceiverProbe& p) {
    const int x=int(p.screen.x), y=int(p.screen.y);
    if (!p.visible || x<10 || y<10 || x>=W-10 || y>=H-10) return;
    for (int sign : {-1,1}) for (int d=5;d<=9;++d) for (int i=-1;i<=1;++i) {
        unsigned color=i==0 ? 0xffdd63u : 0x172328u;
        pixels[(y+i)*W+x+sign*d]=color;
        pixels[(y+sign*d)*W+x+i]=color;
    }
}

// 一个程序只有这个入口文件。组员各自实现 Museum.h 中的函数。
//更新相机并渲染画面
void refresh(HWND window, bool printLog) {
    frame.camera = cameraAt(route,advance);
    updateShadowMap(frame); // 每帧只检查一次，脏图才重建
    ReceiverProbe probe;
    if (showDepth) drawShadowMap(frame.shadowMap,pixels);
    else {
        rasterize(frame,pixels,route==2 && (printLog || showMap) ? &probe : nullptr);
        if (showMap) {
            drawMap(pixels,frame.camera);
            if (probe.visible) markReceiver(probe);
        }
    }
    if (printLog) {
        const std::string name=modeName(frame.mode);
        std::wstring title=L"展厅  |  ";
        title+=showDepth ? L"灯光深度" : std::wstring(name.begin(),name.end());
        if (route==3)
            title+=jar.offset()==0 ? L"  |  陶罐在原位" : L"  |  陶罐已移动";
        title+=L"  |  1–3 定位   F 着色   B 挡光台   J 陶罐   R 直接光   T 反射   D 深度";
        SetWindowTextW(window,title.c_str());
        const Vec3 l=frame.scene.light;
        std::cout << "\n" << name << "  light=(" << l.x << "," << l.y << "," << l.z
                  << ")  blockerOffset=" << (blockerMoved ? blockerShift : 0.f)
                  << "  jarOffset=" << jar.offset()
                  << "  shadowVersion=" << frame.shadowMap.version
                  << "  updateTimeMs=" << frame.shadowMap.updateTimeMs << "\n";
        if (route==1 && !showDepth) logEdge(frame);
        if (route==2 && !showDepth) logReceiver(frame,probe);
        std::cout << std::flush;
    }
    InvalidateRect(window,nullptr,FALSE);
}

// 光追和光栅化共用当前帧，R/T 唯一的模式差异是 oneBounce。求交由 chaos 负责。
Pixels renderTrace(const Frame& current,bool oneBounce) {
    const auto start=std::chrono::steady_clock::now();
    const Vec3 eye=current.camera.eye,light=current.scene.light;
    std::cout << "[trace] " << (oneBounce ? "T" : "R") << " camera=("
              << eye.x << "," << eye.y << "," << eye.z << ") light=("
              << light.x << "," << light.y << "," << light.z << ") version="
              << current.shadowMap.version << " jarOffset=" << jar.offset() << std::endl;
    Pixels result(W*H);
    if (!trace(current,oneBounce,result) || result.size()!=W*H) return {};
    double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    std::cout << "[trace] " << W << "x" << H << "  seconds=" << seconds << std::endl;
    return result;
}

void finishTrace(HWND window) {
    if (pending.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    Pixels result=pending.get();
    if (result.empty()) {
        std::cerr << "光追未返回完整图像，请检查 chaos/RayTrace.cpp 和输出尺寸。\n";
        SetWindowTextW(window,L"展厅 | 光追失败，保留原画面");
        return;
    }
    showDepth=false;
    pixels.swap(result);
    SetWindowTextW(window,tracingBounce ? L"展厅 | T 一次反射   J 切换陶罐后再按 T    R 直接光"
                                       : L"展厅 | R 直接光   T 开启一次反射");
    InvalidateRect(window,nullptr,FALSE);
}

//处理键盘操作
void pressKey(HWND window, WPARAM key) {
    if (pending.valid() && key!=VK_ESCAPE) return; // 完成前冻结场景，窗口仍可重绘
    if (key>='0' && key<='3') {
        route=float(key-'0');
        advance=0;
        playing=false;
        showDepth=false;
        if (key=='2') {
            if (blockerMoved) toggleBlocker();
            moveLight(frame,initialLight-frame.scene.light);
        }
    } else if (key==VK_SPACE) {
        playing=!playing;
        if (playing && route>=3) route=0;
        if (playing) advance=0;
        previousTime=GetTickCount64();
    } else if (key=='W' || key=='S') {
        playing=false;
        advance=std::clamp(advance+(key=='W' ? 1.f : -1.f),-2.f,2.f);
    } else if (key=='M') {
        showMap=!showMap;
    } else if (key=='F') {
        frame.mode=frame.mode==ShadingMode::Phong ? ShadingMode::Flat :
                   frame.mode==ShadingMode::Flat ? ShadingMode::Gouraud : ShadingMode::Phong;
    } else if (key=='B') {
        playing=false;
        toggleBlocker();
    } else if (key=='J') {
        playing=false;
        if (route!=3) std::cout << "请先按 3 定位到古镜，再按 J。\n";
        else if (jar.toggle(frame)) {
            showDepth=false;
            std::cout << "已回到光栅化画面，按 T 观察新位置的反射。\n";
        }
    } else if (key=='D') {
        playing=false;
        showDepth=!showDepth;
    } else if (key==VK_LEFT || key==VK_RIGHT || key==VK_UP || key==VK_DOWN) {
        playing=false;
        Vec3 delta{};
        if (key==VK_LEFT || key==VK_RIGHT) delta.x=key==VK_LEFT ? -.5f : .5f;
        else delta.y=key==VK_UP ? .5f : -.5f;
        moveLight(frame,delta);
    } else if (key=='R' || key=='T') {
        playing=false;
        tracingBounce=key=='T';
        SetWindowTextW(window,tracingBounce ? L"展厅 | 正在计算 T 一次反射，请稍候…"
                                            : L"展厅 | 正在计算 R 直接光，请稍候…");
        pending=std::async(std::launch::async,renderTrace,std::cref(frame),tracingBounce);
        return;
    } else if (key==VK_ESCAPE) {
        DestroyWindow(window);
        return;
    } else return;
    refresh(window,true);
}

LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM key, LPARAM arg) {
    switch (msg) {
    case WM_KEYDOWN:
        if ((arg & (1LL<<30))==0) pressKey(window,key);
        return 0;
    case WM_TIMER:
        if (pending.valid()) finishTrace(window);
        else if (playing) {
            ULONGLONG now=GetTickCount64();
            route=std::min(3.f,route+float(now-previousTime)/3500.f);
            previousTime=now;
            if (route>=3) playing=false;
            refresh(window,!playing);
        }
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint{};
        HDC dc=BeginPaint(window,&paint);
        BITMAPINFO info{};
        info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth=W;
        info.bmiHeader.biHeight=-H;
        info.bmiHeader.biPlanes=1;
        info.bmiHeader.biBitCount=32;
        info.bmiHeader.biCompression=BI_RGB;
        RECT r{};
        GetClientRect(window,&r);
        // GDI 只把 CPU 计算好的像素送到窗口。
        if (!pixels.empty())
            StretchDIBits(dc,0,0,r.right,r.bottom,0,0,W,H,pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
        EndPaint(window,&paint);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(window,msg,key,arg);
}

bool writeImage(const std::string& path,const Pixels& image) {
    std::ofstream file(path,std::ios::binary);
    file << "P6\n" << W << " " << H << "\n255\n";
    for (unsigned rgb:image) {
        file.put(char(rgb>>16)); file.put(char(rgb>>8)); file.put(char(rgb));
    }
    file.close();
    return file.good();
}

// 实验一。正式场景与备用场景均把壁画 AB 放在首个三角形。
int checkClipping() {
    if (frame.scene.triangles.empty()) return 1;
    updateShadowMap(frame);
    const Triangle& first=frame.scene.triangles.front();
    for (int step=0; step<2; ++step) {
        frame.camera=cameraAt(1,float(step));
        logEdge(frame);
        auto poly=clipTriangle(frame.camera,first);
        if (poly.size() != (step==0 ? 3u : 4u)) return 2;
        bool foundQ=false;
        for (auto v : poly) {
            float z=toView(frame.camera,v.pos).z;
            if (z<frame.camera.nearZ-0.0001f) return 3;
            if (std::abs(z-1)<0.0001f && std::abs(v.uv.x-.25f)<0.0001f
                && std::abs(v.uv.y)<0.0001f) foundQ=true;
        }
        if (step==1 && !foundQ) return 4;
        rasterize(frame,pixels);
        if (pixels[H/2*W+W/2]==0x18242b) return 5;
        drawMap(pixels,frame.camera);
        if (!writeImage(step ? "after.ppm" : "before.ppm",pixels)) return 6;
    }
    std::cout << "PASS: mural clipping, UV and CPU pixel output.\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);//将控制台的输出编码设置为UTF-8，防止中文输出乱码
    const bool texturesReady=loadTextures();
    if (argc>1 && (!texturesReady || !checkTextures())) {
        std::cerr << "自检中止，请核对 PNG 文件、UV 边界与平铺。\n";
        return 7;
    }
    frame.setScene(loadMuseumScene());
    initialLight=frame.scene.light;
    const std::string option=argc>1 ? argv[1] : "";
    if (option=="--check-assets") {
        for (int mat:{1,4,2}) {
            const auto& tris=frame.scene.triangles;
            if (std::none_of(tris.begin(),tris.end(),[mat](const Triangle& t){return t.material==mat;}))
                return 8;
        }
        // 在同一 UV 比较底色。检查陶罐的红色、玉器的绿色和镜心的低亮度。
        const Vec2 center{.5f,.5f};
        const Vec3 jarColor=texture(4,center), jade=texture(2,center), mirror=texture(5,center);
        if (!(jarColor.x>jarColor.y && jade.y>jade.x &&
              dot(mirror,mirror)<std::min(dot(jarColor,jarColor),dot(jade,jade)))) {
            std::cerr << "请检查材质 4 红陶、2 青玉和 5 暗金属的底色。\n";
            return 9;
        }
        std::cout << "PASS: PNG, UV, repeat, exhibit geometry, terracotta, jade and mirror colors.\n";
        return 0;
    }
    if (option=="--check-jar") return checkJar(frame);
    if (option=="--trace-r" || option=="--trace-t") {
        frame.camera=cameraAt(3);
        if (argc>2 && (std::string(argv[2])!="--toggle-jar" || !jar.toggle(frame))) return 36;
        updateShadowMap(frame);
        const bool bounce=option=="--trace-t";
        const Pixels image=renderTrace(frame,bounce);
        const std::string name=std::string("trace-")+(bounce?"T":"R")+(jar.offset()==0?"-base":"-shift")+".ppm";
        if (image.empty() || !writeImage(name,image)) return 37;
        std::cout << "PASS: " << name << "\n";
        return 0;
    }
    if (option=="--check") return checkClipping();
    if (argc==2 && std::string(argv[1])=="--check-shadow") {
        const int code=checkShadow(frame);
        if (code) std::cerr << "实验二自检失败，错误码 " << code
                            << "。请使用默认场景参数，查看 app/ShadowCheck.cpp 对应的返回值。\n";
        return code;
    }
    std::cout << "古文物数字展厅 · 606 组\n"
        << "先点击图形窗口，再按 1，然后按 W。回到这里查看 AB 边和 Q 点的日志。\n"
        << "0 入口，1/2/3 观察点，空格 漫游或暂停，W/S 前后移动，M 小地图与 P 标记，Esc 退出。\n"
        << "实验二：2 复位灯和挡光台，B 右移/复位挡光台，查看控制台 P 点的深度与遮挡结果。\n"
        << "F 切换 Flat/Gouraud/Phong，方向键沿 X/Y 移灯，D 切换光源深度图（近亮远暗）。\n"
        << "实验三：3 定位古镜，R 直接光，T 一次反射。J 切换陶罐后再按 T 对比。光追期间暂停操作。\n";
    WNDCLASSW wc{};
    wc.lpfnWndProc=windowProc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.lpszClassName=L"MuseumLearningWindow";
    if (!RegisterClassW(&wc)) return 1;
    constexpr DWORD style=WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rect{0,0,W,H};
    AdjustWindowRect(&rect,style,FALSE);
    HWND window=CreateWindowW(wc.lpszClassName,
        L"古文物数字展厅   |   0 入口   1–3 定位   空格 漫游/暂停   W/S 前后   M 地图   Esc 退出",
        style,CW_USEDEFAULT,CW_USEDEFAULT,rect.right-rect.left,rect.bottom-rect.top,
        nullptr,nullptr,wc.hInstance,nullptr);
    if (!window) return 2;
    refresh(window,true);
    ShowWindow(window,SW_SHOW);
    SetTimer(window,1,30,nullptr);
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (pending.valid()) pending.wait(); // 析构纹理与场景之前等待只读任务退出
    return 0;
}
