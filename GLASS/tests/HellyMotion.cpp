#include "platform/HellyMotion.h"
#include <iostream>
#include <cstdint>
#include <set>
using namespace glass::ui;
int main() {
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 1;
    int error=0;
    {
        HellyMotion motion; Canvas canvas;
        if(!motion.load()) {std::cerr<<"load failed\n";return 2;}
        auto render=[&](HellyState state,ULONGLONG t,bool animated,int appearance=0){
            if(!canvas.begin(112,112,1,true))return uint64_t{};
            if(appearance)motion.drawMonochrome(canvas,box(8,8,96,96),state,t,animated,appearance==2);
            else motion.draw(canvas,box(8,8,96,96),state,t,animated);
            if(!canvas.end())return uint64_t{};
            size_t pixels{}; uint64_t hash=1469598103934665603ull;
            for(UINT i=0;i<canvas.w*canvas.h;++i) {
                const unsigned px=canvas.pixels[i];
                if(px>>24)++pixels;
                hash=(hash^px)*1099511628211ull;
            }
            if(pixels<1000 || pixels>9000 || (canvas.pixels[0]>>24)) {
                std::cerr<<"bad alpha coverage "<<pixels<<"\n";return uint64_t{};
            }
            return hash;
        };
        std::set<uint64_t> distinct;
        for(auto s:{HellyState::idle,HellyState::thinking,HellyState::navigate,HellyState::success,HellyState::error}) {
            auto a=render(s,250,true),b=render(s,1999,true),m=render(s,233,false),n=render(s,5000,false);
            distinct.insert(b);
            if(!a||!b||a==b||!m||m!=n)error=3;
            std::cout<<"state "<<int(s)<<" frames="<<a<<","<<b<<" reduced="<<m<<","<<n<<"\n";
        }
        auto a=render(HellyState::success,5999,true), b=render(HellyState::success,99999,true);
        if(!a||a!=b||distinct.size()!=5)error=4;
        auto c=render(HellyState::idle,6000,true),d=render(HellyState::idle,12000,true);
        if(!c||c!=d)error=5;
        auto before=render(HellyState::idle,2199,true);
        auto start=render(HellyState::thinking,0,true);
        auto during=render(HellyState::thinking,80,true);
        auto settled=render(HellyState::thinking,160,true);
        if(!before || start!=before || during==before || during==settled || !settled)error=6;
        const auto coral=render(HellyState::thinking,1000,true);
        std::vector<unsigned> original(canvas.pixels,canvas.pixels+canvas.w*canvas.h);
        const auto monoLight=render(HellyState::thinking,1000,true,1);
        std::vector<unsigned> gray(canvas.pixels,canvas.pixels+canvas.w*canvas.h);
        const auto monoDark=render(HellyState::thinking,1000,true,2);
        unsigned long long lightInk=0,darkInk=0;
        for(size_t i=0;i<original.size();++i) {
            const unsigned light=gray[i],dark=canvas.pixels[i],alpha=original[i]>>24;
            auto valid=[&](unsigned px){
                const unsigned b=px&255u,g=(px>>8)&255u,r=(px>>16)&255u,a=px>>24;
                return b==g && g==r && r<=a && a==alpha;
            };
            if(!valid(light)||!valid(dark))error=7;
            lightInk+=light&255u;darkInk+=dark&255u;
        }
        const auto coralAfter=render(HellyState::thinking,1000,true);
        if(!coral||!monoLight||!monoDark||coral==monoLight||monoLight==monoDark||
           coral!=coralAfter||darkInk<=lightInk)error=8;
        for(int appearance:{1,2}) {
            auto m=render(HellyState::thinking,250,true,appearance),n=render(HellyState::thinking,1999,true,appearance);
            auto static1=render(HellyState::thinking,250,false,appearance),static2=render(HellyState::thinking,1999,false,appearance);
            if(!m||!n||m==n||!static1||static1!=static2)error=9;
        }
        std::cout<<"monochrome alpha, contrast, motion, reduced motion and coral state isolation "<<(error>=7?"FAIL":"PASS")<<"\n";
        std::cout<<(error?"FAIL":"PASS")<<"\n";
    }
    CoUninitialize();return error;
}
