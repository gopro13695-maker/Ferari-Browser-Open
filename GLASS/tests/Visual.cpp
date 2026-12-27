#include "platform/Compact.h"
#include "platform/Motion.h"
#include <io.h>
#include <fcntl.h>
#include <cmath>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <cstring>
#include <iterator>
using namespace glass;
using namespace glass::ui;
namespace fs=std::filesystem;
#include "Save.inl"
bool icon(const fs::path& dest){
    std::ofstream out(dest,std::ios::binary);
    auto word=[&](uint16_t v){out.write((char*)&v,2);};
    auto number=[&](uint32_t v){out.write((char*)&v,4);};
    word(0);word(1);word(5);
    unsigned offset=6+5*16;
    for(unsigned size:{16,24,32,48,64}) {
        unsigned length=40+size*size*4+size*4*((size+31)/32);
        word(static_cast<uint16_t>(size*257));word(0);word(1);word(32);number(length);number(offset);
        offset+=length;
    }
    for(unsigned size:{16,24,32,48,64}) {
        Canvas c;
        if(!c.begin(size,size,1,true))return false;
        c.logo(size*.5f,size*.5f,(float)size);
        if(!c.end())return false;
        GdiFlush();
        BITMAP bm{};GetObject(c.buffer,sizeof(bm),&bm);
        auto pixels=(unsigned char*)bm.bmBits;
        number(40);number(size);number(size*2);word(1);word(32);
        for(int i=0;i<6;i++)number(0);
        for(int y=(int)size-1;y>=0;y--) {
            for(unsigned x=0;x<size;x++) {
                auto p=pixels+(y*size+x)*4;
                for(int j=0;j<3;j++)out.put(p[3]?char(std::min(255,255*p[j]/p[3])):0);
                out.put(p[3]);
            }
        }
        for(unsigned n=0;n<size*((size+31)/32);n++)number(0);
    }
    return out.good();
}
int movie(){
    _setmode(_fileno(stdout),_O_BINARY);
    Canvas c,output;
    Settings cfg;cfg.theme=Theme::dark;
    auto palette=Palette::get(cfg);
    Motion spring;
    DockState s;
    s.secure=true;s.canBack=true;
    s.text=L"tapi.blook.app";
    constexpr int frames=540,w=1180,h=380;
    auto move=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);};
    for(int i=0;i<frames;i++) {
        float time=i/60.f;
        int id=0;
        float dx=0,dy=0;
        auto pull=[&](int cmd,float start,float duration,float x,float y,float a,float b) {
            if(time<start || time>=start+duration)return;
            id=cmd;s.grabX=x;s.grabY=y;
            float t=(time-start)/duration;
            dx=a*move(t*2.7f)+b*.33f*std::sin(t*6.2832f);
            dy=b*move(t*3.f)-a*.27f*std::sin(t*6.2832f);
        };
        pull(ShowTabs,.46f,1.31f,315,32,55,-42);
        pull(Address,2.38f,1.42f,154,36,26,-76);
        pull(Back,4.52f,.96f,33,38,-42,25);
        pull(Refresh,6.12f,.18f,257,35,0,0);
        s.loading=time>6.30f && time<7.06f;
        s.progress=move((time-6.3f)/.76f);
        spring.step(id,static_cast<unsigned long long>(id),dx,dy,time>=7.32f && time<8.24f,false,1.f/60.f,false);
        s.pulled=spring.piece;s.lift=spring.touch.x;s.pullX=spring.x.x;s.pullY=spring.y.x;
        s.compact=spring.compact.x;s.pressed=id;
        if(!c.begin(1047,216,3,true))return 5;
        drawDock(c,palette,s);
        if(!c.end())return 6;
        refractControl(c,s,palette.mode);
        if(!output.begin(w,h,1))return 7;
        output.rt->Clear(D2D1::ColorF(0x151517u));
        if(!output.end())return 8;
        AlphaBlend(output.dc,66,82,1047,216,c.dc,0,0,1047,216,{AC_SRC_OVER,0,255,AC_SRC_ALPHA});
        BITMAP bitmap{};GdiFlush();GetObject(output.buffer,sizeof(bitmap),&bitmap);
        if(i==81 || i==199 || i==314 || i==459)save(output,fs::path("renders")/("motion"+std::to_string(i)+".png"));
        if(std::fwrite(bitmap.bmBits,4,w*h,stdout)!=w*h)return 9;
    }
    return 0;
}
#include "Film.inl"
#include "Symbols.inl"
// Independent brand verification: exact mascot hue, accessible semantic
// derivatives in both themes and a non-clipped native glyph at practical DIPs.
static double luminance(Color color){
    auto channel=[](unsigned byte){
        double x=byte/255.0;
        return x<=.04045?x/12.92:std::pow((x+.055)/1.055,2.4);
    };
    return .2126*channel((color>>16)&255)+.7152*channel((color>>8)&255)+.0722*channel(color&255);
}
static double contrastRatio(Color a,Color b){
    double x=luminance(a),y=luminance(b);
    return (std::max(x,y)+.05)/(std::min(x,y)+.05);
}
static bool brandSystem(){
    static_assert(brandCoral==0xff3634);
    Settings cfg;
    for(auto theme:{Theme::light,Theme::dark}){
        cfg.theme=theme;
        auto p=Palette::get(cfg);
        if(p.contrast){
            if(p.accentFill()!=p.focus||p.accentInk()!=p.focus||p.accentOnGlass()!=p.focus)return false;
            continue;
        }
        if(p.glassIcon().color!=(p.dark?0xffffff:p.ink)||p.glassIcon().shadow||
            contrastRatio(p.glassIcon().color,p.editFace())<4.5||
            contrastRatio(p.glassInk(),p.editFace())<4.5||p.focus!=p.accentInk()||contrastRatio(p.accentFill(),p.onAccent())<4.5||
            contrastRatio(p.accentInk(),p.paper)<4.5)return false;
    }
    return glyphCoverage();
}
int main(int argc,char** argv){
    if(FAILED(OleInitialize(nullptr)))return 1;
    if(argc>1 && std::string(argv[1])=="--icon")return icon(L"Glass.ico")?0:4;
    fs::create_directories(L"renders");
    if(argc>1 && std::string(argv[1])=="--symbols")return glyphSheet()?0:13;
    if(argc>1 && std::string(argv[1])=="--local-symbols"){
        if(localSymbolCount()!=static_cast<unsigned>(Icon::count)-2){
            std::cerr<<"Expected exact local font and complete symbol coverage, actual "<<localSymbolCount()<<"\n";return 14;
        }
        if(!glyphCoverage()||!glyphSheet())return 15;
        if(localRenderedSymbolCount()!=static_cast<unsigned>(Icon::count)-3||localRenderedSymbolCount(true)!=6){
            std::cerr<<"Verified local font, but native outline usage incomplete: "<<localRenderedSymbolCount()
                <<" standard, "<<localRenderedSymbolCount(true)<<" compact\n";return 16;
        }
        std::cout<<"PASS 65 local vector outlines and six compact optical profiles, plus original page-menu vector\n";
        return 0;
    }
    if(argc>1 && std::string(argv[1])=="--motion")return movie();
    if(argc>1 && std::string(argv[1])=="--menus")return menus(true);
    if(!brandSystem()){std::cerr<<"Brand palette or glyph coverage failed\n";return 12;}
    Settings settings;
    settings.transparency=50;
    std::wcout<<L"DirectWrite font = "<<typeface()<<L"\n";
    for(int i=0;i<3;i++) {
        settings.theme=i==2?Theme::light:Theme::dark;
        auto p=Palette::get(settings);
        Canvas bar,output;
        int h=i==0?296:i==1?290:292;
        if(!output.begin(1179,h,1) || !bar.begin(1047,216,3,true))return 2;
        output.rt->Clear(D2D1::ColorF(i==1?0u:p.base));
        if(!output.end())return 3;
        DockState state{};
        state.home=i==0;state.search=state.loading=state.voice=i==1;
        state.secure=true;state.text=i==2?L"tapi.blook.app":L"hgg";state.canBack=i==2;
        drawDock(bar,p,state);
        if(!bar.end())return 5;
        int y=i==0?26:20;
        if(!AlphaBlend(output.dc,66,y,1047,216,bar.dc,0,0,1047,216,{AC_SRC_OVER,0,255,AC_SRC_ALPHA}))return 6;
        if(!save(output,fs::path("renders")/(std::to_string(5558+i)+".png")))return 7;
        if(!p.contrast && p.mode==Material::glass){
            int red=GetRValue(GetPixel(output.dc,400,y+108));
            // Glass responds to the active theme at 50% transparency.
            int expected=i==0?55:i==1?27:253;
            std::cout<<"Reference "<<5558+i<<" flat red="<<red<<" expected="<<expected<<"\n";
            if(std::abs(red-expected)>4)return 8;
        }
    }
    std::cout<<"PASS compact bar, 3 states, 3x scale\n";
    if(int status=menus(false))return status;
    OleUninitialize();
}
