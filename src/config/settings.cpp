#include "settings.hpp"
#include "catalog.hpp"
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <charconv>
#include <cmath>
#include <fstream>
#include <map>
#include <stdexcept>
#include <format>

namespace ripple {
namespace {
using namespace winrt::Windows::Data::Json;
// WinRT 仅用于初始化和重载配置，不在逐帧路径解析 JSON。
struct Apartment {
    Apartment(){winrt::init_apartment();}
    ~Apartment(){winrt::uninit_apartment();}
};
int integer(const JsonObject& object,const wchar_t* field,int low,int high){
    auto n=object.GetNamedNumber(field);
    if(!(n>=low && n<=high) || std::floor(n)!=n)throw std::invalid_argument("配置数值越界");
    return int(n);
}
const Descriptor& lookup(std::string key){
    static const auto table=[]{
        std::map<std::string,Descriptor> result;
        auto rows=JsonArray::Parse(winrt::to_hstring(catalogJson));
        for(const auto& item:rows){
            auto m=item.GetObject();
            auto id=winrt::to_string(m.GetNamedString(L"key"));
            result[id]={id,std::wstring(m.GetNamedString(L"label")),std::wstring(m.GetNamedString(L"unit")),
                integer(m,L"digits",0,3),integer(m,L"limit",0,100)};
        }
        for(int i=0;i<256;i++){
            auto id="cpu.thread."+std::to_string(i);
            result[id]={id,L"逻辑处理器 "+std::to_wstring(i),L"%",0,100};
        }
        return result;
    }();
    if(!table.contains(key))throw std::invalid_argument("指标不存在");
    return table.at(key);
}
}
Palette Settings::colors(bool lightMode)const{
    Palette p{0x08141B,0x10232C,0xf2f8fa,0xacc4ce,0x60e3ce,0x29434e,0xffc078};
    if(lightMode)p={0xe5eeef,0xfafdfe,0x142d37,0x48616c,0x007665,0xccdddf,0xa14d13};
    else if(palette=="iris")p={0x110f20,0x201d34,0xf3f1ff,0xbfbad9,0xbda3ff,0x37334b,0xffbf76};
    else if(palette=="ember")p={0x181514,0x292422,0xfff7ec,0xd4c2b5,0xffb875,0x473b33,0xff9b70};
    if(custom && lightMode==light)p.bg=background;
    return p;
}
std::string encodeDefault(){
    return std::string(R"({"version":1,"target":144,"hz":4,"capture":true,"display":true,"screen":"","theme":)")+defaultJson+"}";
}
Settings defaults(){return parseSettings(encodeDefault());}
Settings parseSettings(const std::string& text)try{
    if(text.empty()||text.size()>65536)throw std::invalid_argument("配置大小无效");
    thread_local Apartment runtime;
    auto root=JsonObject::Parse(winrt::to_hstring(text));
    Settings cfg;
    integer(root,L"version",1,1);
    cfg.target=integer(root,L"target",1,1000);
    cfg.hz=integer(root,L"hz",1,10);
    cfg.capture=root.GetNamedBoolean(L"capture");
    if(root.HasKey(L"archive"))cfg.archive=root.GetNamedBoolean(L"archive");
    cfg.display=root.GetNamedBoolean(L"display");
    cfg.screen=winrt::to_string(root.GetNamedString(L"screen"));
    auto theme=root.GetNamedObject(L"theme");
    integer(theme,L"version",1,1);
    cfg.palette=winrt::to_string(theme.GetNamedString(L"palette"));
    if(cfg.palette!="ocean" && cfg.palette!="iris" && cfg.palette!="ember" && cfg.palette!="ice")
        throw std::invalid_argument("未知配色");
    cfg.light=cfg.palette=="ice";
    auto bg=winrt::to_string(theme.GetNamedString(L"background"));
    if(!bg.empty()){
        if(bg.size()!=7 || bg[0]!='#')throw std::invalid_argument("背景颜色无效");
        auto [p,ec]=std::from_chars(bg.data()+1,bg.data()+7,cfg.background,16);
        if(ec!=std::errc{} || p!=bg.data()+7)throw std::invalid_argument("背景颜色无效");
        cfg.custom=true;
    }
    auto tiles=theme.GetNamedArray(L"hardware");
    if(!tiles.Size() || tiles.Size()>24)throw std::invalid_argument("控件数无效");
    for(const auto& row:tiles){
        auto m=row.GetObject();
        Tile t{};
        t.metric=lookup(winrt::to_string(m.GetNamedString(L"key")));
        t.kind=winrt::to_string(m.GetNamedString(L"kind"));
        if(t.kind!="number" && t.kind!="line" && !(t.kind=="bar" && t.metric.limit>0))
            throw std::invalid_argument("显示方式无效");
        t.x=integer(m,L"x",0,1920);t.y=integer(m,L"y",120,1200);
        t.w=integer(m,L"w",320,1920);t.h=integer(m,L"h",180,1080);
        if(t.x+t.w>1920 || t.y+t.h>1200)throw std::invalid_argument("控件越过画布边缘");
        cfg.tiles.push_back(std::move(t));
    }
    auto game=theme.GetNamedArray(L"game");
    if(game.Size()!=4)throw std::invalid_argument("游戏栏必须有四个指标");
    for(uint32_t i=0;i<4;i++)cfg.game[i]=lookup(winrt::to_string(game.GetStringAt(i)));
    return cfg;
}catch(const winrt::hresult_error&){throw std::invalid_argument("JSON 格式错误或缺少字段");}
Settings loadSettings(const std::filesystem::path& path){
    std::ifstream file(path,std::ios::binary|std::ios::ate);
    if(!file || file.tellg()<=0 || file.tellg()>65536)throw std::runtime_error("无法读取配置");
    std::string text(size_t(file.tellg()),'\0');
    file.seekg(0);
    if(!file.read(text.data(),text.size()))throw std::runtime_error("配置读取不完整");
    if(text.starts_with("\xef\xbb\xbf"))text.erase(0,3);
    return parseSettings(text);
}
std::filesystem::path configPath(){
    PWSTR path=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&path)))throw std::runtime_error("找不到本地目录");
    std::filesystem::path base(path);CoTaskMemFree(path);
    return base/L"FrameRipple"/L"settings.json";
}
bool openStudio(){
    wchar_t path[32768]{};
    auto n=GetModuleFileNameW(nullptr,path,32768);
    if(!n || n>=32768)return false;
    auto app=std::filesystem::path(path).parent_path()/L"FrameRipple.Studio.exe";
    return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",app.c_str(),nullptr,nullptr,SW_SHOWNORMAL))>32;
}
}
