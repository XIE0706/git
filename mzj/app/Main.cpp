#include "Museum.h"
#include <windows.h>
#include <iostream>
#include <fstream>
#include <string>

using namespace museum;

int checkShadow(Frame& f);

namespace {
Frame frame;//当前帧的场景和相机信息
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
    else std::cout << "场景中未找到挡光台（材质 8）。\n";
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
        title+=L"  |  1–3 定位   F 着色   B 挡光台   方向键 移灯   D 深度   空格 漫游";
        SetWindowTextW(window,title.c_str());
        const Vec3 l=frame.scene.light;
        std::cout << "\n" << name << "  light=(" << l.x << "," << l.y << "," << l.z
                  << ")  blockerOffset=" << (blockerMoved ? blockerShift : 0.f)
                  << "  shadowVersion=" << frame.shadowMap.version
                  << "  updateTimeMs=" << frame.shadowMap.updateTimeMs << "\n";
        if (route==1 && !showDepth) logEdge(frame);
        if (route==2 && !showDepth) logReceiver(frame,probe);
        std::cout << std::flush;
    }
    InvalidateRect(window,nullptr,FALSE);
}

//处理键盘操作
void pressKey(HWND window, WPARAM key) {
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
        Pixels result(W*H);
        // 两次调用共用冻结帧，R 只有直接光，T 额外开启一次反射。
        if (trace(frame,key=='T',result) && result.size()==W*H) {
            showDepth=false;
            SetWindowTextW(window,key=='T' ? L"展厅 | 一次反射" : L"展厅 | 直接光");
            pixels.swap(result);
            InvalidateRect(window,nullptr,FALSE);
        } else std::cout << "光追接口尚未接入或画面尺寸不符，保留当前画面。\n";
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
        if (playing) {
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

// 无窗口检查，以演示场景为输入。切换到真实模型后应改用组内测试数据。
int checkDemo() {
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
        std::ofstream file(step ? "after.ppm" : "before.ppm",std::ios::binary);
        file << "P6\n" << W << " " << H << "\n255\n";
        for (unsigned rgb : pixels) {
            file.put(char(rgb>>16)); file.put(char(rgb>>8)); file.put(char(rgb));
        }
        if (!file) return 6;
    }
    std::cout << "PASS: demo clipping, UV and CPU pixel output.\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    SetConsoleOutputCP(CP_UTF8);//将控制台的输出编码设置为UTF-8，防止中文输出乱码
    frame.setScene(buildScene());
    initialLight=frame.scene.light;
    if (argc==2 && std::string(argv[1])=="--check") return checkDemo();
    if (argc==2 && std::string(argv[1])=="--check-shadow") {
        const int code=checkShadow(frame);
        if (code) std::cerr << "实验二自检失败，错误码 " << code
                            << "。请使用默认场景参数，查看 app/ShadowCheck.cpp 对应的返回值。\n";
        return code;
    }
    std::cout << "古文物数字展厅 · 联调样例\n"
        << "先点击图形窗口，再按 1，然后按 W。回到这里查看 AB 边和 Q 点的日志。\n"
        << "0 入口，1/2/3 观察点，空格 漫游或暂停，W/S 前后移动，M 小地图与 P 标记，Esc 退出。\n"
        << "实验二：2 复位灯和挡光台，B 右移/复位挡光台，查看控制台 P 点的深度与遮挡结果。\n"
        << "F 切换 Flat/Gouraud/Phong，方向键沿 X/Y 移灯，D 切换光源深度图（近亮远暗）。\n"
        << "R/T 调用直接光和一次反射接口，演示版光追尚未接入。\n";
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
        L"展厅练习   |   0 入口   1–3 定位   空格 漫游/暂停   W/S 前后   M 地图   Esc 退出",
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
    return 0;
}
