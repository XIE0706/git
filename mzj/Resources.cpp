#include "Resources.h"
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <filesystem>
#include <iostream>

namespace museum {
namespace fs=std::filesystem;
namespace {
// 毛子荐。几何、光照、滤波均由 CPU 完成，Windows WIC 只负责解码 PNG。
using Microsoft::WRL::ComPtr;

fs::path projectRoot() {
    // VS 默认输出为 mzj/build/{Release,Debug}/Museum.exe。
    std::wstring filename(32768,L'\0');
    DWORD len=GetModuleFileNameW(nullptr,filename.data(),DWORD(filename.size()));
    filename.resize(len);
    const auto parent=fs::path(filename).parent_path();
    for (auto dir : {parent.parent_path().parent_path(),parent,fs::path("mzj"),fs::path(".")}) {
        if (fs::is_regular_file(dir/"Museum.vcxproj") || fs::is_directory(dir/"assets"/"textures"))
            return fs::absolute(dir).lexically_normal();
    }
    return parent;
}

struct Bitmap {
    int width=0, height=0;
    std::vector<Vec3> texels;

    bool read(IWICImagingFactory* factory, const fs::path& path) {
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> rgb;
        UINT w=0,h=0;
        if (!factory || FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,
                WICDecodeMetadataCacheOnLoad,&decoder))
            || FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h))
            || !w || !h || w>8192 || h>8192 || w*h>16777216u
            || FAILED(factory->CreateFormatConverter(&rgb))
            || FAILED(rgb->Initialize(frame.Get(),GUID_WICPixelFormat24bppRGB,WICBitmapDitherTypeNone,
                                      nullptr,0,WICBitmapPaletteTypeCustom))) return false;
        std::vector<BYTE> bytes(3*w*h);
        if (FAILED(rgb->CopyPixels(nullptr,3*w,UINT(bytes.size()),bytes.data()))) return false;
        width=int(w); height=int(h);
        // 与光栅化和光追 pack() 的 sqrt 编码互逆，按 gamma≈2 解码一次。
        auto linear=[](BYTE c){ float x=c/255.f; return x*x; };
        texels.resize(w*h);
        for (size_t i=0;i<texels.size();++i)
            texels[i]={linear(bytes[3*i]),linear(bytes[3*i+1]),linear(bytes[3*i+2])};
        return true;
    }

    Vec3 sample(Vec2 uv, bool repeat) const {
        if (texels.empty()) return {1.f,0.f,1.f}; // 缺图在窗口中也能看出来
        // PNG 行首在左上，与组内 UV 同向。重复纹理在接缝处混合首尾两个像素。
        auto axis=[repeat](float f,int n,int& a,int& b) {
            float s=repeat ? (f-std::floor(f))*n-.5f : std::clamp(f,0.f,1.f)*(n-1);
            int left=int(std::floor(s));
            a=left<0 ? n-1 : left;
            b=a+1<n ? a+1 : (repeat ? 0 : a);
            return s-left;
        };
        int x0,x1,y0,y1;
        float tx=axis(uv.x,width,x0,x1),ty=axis(uv.y,height,y0,y1);
        auto row=[&](int y) { return texels[y*width+x0]*(1-tx)+texels[y*width+x1]*tx; };
        return row(y0)*(1-ty)+row(y1)*ty;
    }
};

struct Textures {
    Bitmap mural,brick;
    Textures() {
        const auto dir=projectRoot()/"assets"/"textures";
        HRESULT hr=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
        {
            ComPtr<IWICImagingFactory> factory;
            if (SUCCEEDED(hr) || hr==RPC_E_CHANGED_MODE)
                CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,
                                 IID_PPV_ARGS(factory.GetAddressOf()));
            auto load=[&](Bitmap& bitmap,const char* name) {
                const auto path=dir/name;
                bool ok=bitmap.read(factory.Get(),path);
                std::cout << "[PNG] " << path.lexically_relative(fs::current_path()).generic_u8string()
                          << "  " << bitmap.width << "x" << bitmap.height
                          << (ok ? "  OK" : "  FAILED") << "\n";
                if (!ok) std::cerr << "请检查图片是否存在、可读且格式正确，缺图显示品红色。"
                                   << path.u8string() << "\n";
            };
            load(mural,"cranes.png");
            load(brick,"limestone.png");
        }
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

const Textures& textures() {
    static const Textures cache;
    return cache;
}
} // namespace

bool loadTextures() {
    const auto& t=textures();
    return !t.mural.texels.empty() && !t.brick.texels.empty();
}

Vec3 sampleImage(int material, Vec2 uv) {
    const auto& t=textures();
    if (material==0) return t.mural.sample(uv,false);
    return t.brick.sample({uv.x*8,uv.y*6},true); // 地面与后墙共用材质 3
}

bool checkTextures() {
    if (!loadTextures()) return false;
    const auto& mural=textures().mural;
    auto same=[](Vec3 a,Vec3 b){return dot(a-b,a-b)<1.e-8f;};
    return same(texture(0,{-1,-1}),mural.texels.front())
        && same(texture(0,{1,0}),mural.texels[mural.width-1])
        && same(texture(0,{0,1}),mural.texels[(mural.height-1)*mural.width])
        && same(texture(0,{2,2}),mural.texels.back())
        && same(texture(3,{-.0625f,0}),texture(3,{.0625f,1}))
        && same(texture(3,{0,.25f}),texture(3,{1,-.75f}));
}

Scene loadMuseumScene() {
    // Scene.cpp 以仓库根或 mzj 为基准找 OBJ。只在建场景期间调整目录，然后恢复输出位置。
    const fs::path root=projectRoot();
    const auto saved=fs::current_path();
    if (fs::is_directory(root.parent_path()/"yxj"/"models")) fs::current_path(root);
    try {
        Scene scene=buildScene();
        fs::current_path(saved);
        return scene;
    } catch (...) {
        fs::current_path(saved);
        throw;
    }
}
} // namespace museum
