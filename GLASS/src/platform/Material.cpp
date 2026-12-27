#include "platform/Draw.h"
#include <cmath>

namespace glass::ui {
namespace {
D2D1_COLOR_F rgba(Color c,float a=1){return D2D1::ColorF(c,a);}
}
void Canvas::shade(){
    if(!pixels)return;
    GdiFlush();
    // Sample a continuous distance falloff behind the surface. Only visit
    // the narrow outer band. Repeated stroked outlines produced visible rings.
    static const auto profile=[]{
        std::array<float,513> samples{};
        for(int i=0;i<513;i++){
            float t=i/512.f;
            samples[i]=std::exp(-3.55f*t*t)*(1-t*t);
        }
        return samples;
    }();
    for(auto shadow:shadows){
        auto& r=shadow.rect;
        const float radius=shadow.radius*scale,extent=shadow.extent*scale;
        if(extent<.5f)continue;
        const float l=r.left*scale,rgt=r.right*scale,top=r.top*scale,bottom=r.bottom*scale;
        const int from=std::max(0,int(l-extent)),to=std::min(int(w),int(std::ceil(rgt+extent)));
        const float gain=shadow.menu?27.5f:12.f;
        for(int y=std::max(0,int(top-extent));y<std::min(int(h),int(bottom+extent+1));y++){
            float py=y+.5f;
            float dy=std::max({top+radius-py,0.f,py-bottom+radius});
            float tilt=1+(shadow.menu?.14f:.29f)*std::clamp((py-(top+bottom)*.5f)/(.5f*(bottom-top)),-1.f,1.f);
            int skipFrom=std::max(from,int(std::ceil(l+radius)));
            int skipTo=std::min(to,int(std::floor(rgt-radius)));
            auto apply=[&](int a,int b){
                for(int x=a;x<b;++x){
                    auto& dst=pixels[y*w+x];
                    if((dst>>24)>200)continue;
                    auto dx=std::max({l+radius-x-.5f,0.f,x+.5f-rgt+radius});
                    float d=std::sqrt(dx*dx+dy*dy)-radius;
                    if(d<0 || d>=extent)continue;
                    float loss=profile[std::min(512,int(d*(512/extent)))];
                    unsigned extra=(unsigned)(gain*tilt*loss*(1-(dst>>24)/255.f)+.5f);
                    dst+=extra<<24;
                }
            };
            if(skipTo>skipFrom && py>top && py<bottom){apply(from,skipFrom);apply(skipTo,to);}
            else apply(from,to);
        }
    }
}
void Canvas::surface(FRect field,const Palette& p,bool panel,bool home,float k) {
    float radius=panel?std::min(34*k,height(field)*.49f):height(field)*.5f;
    if(p.contrast) {
        rect(field,p.paper,radius);
        outline(pad(field,k),p.ink,radius-k,1.8f*k);
        return;
    }
    // A translucent white face in light mode keeps the controls continuous
    // with the panel. Dark glass belongs to the dark theme only.
    shadows.push_back({field,radius,k*(panel?24.f:8.f),panel});
    const bool solid=p.mode==Material::opaque;
    const float level=std::clamp(p.transparency*.01f,0.f,1.f);
    const float strength=p.mode==Material::tint?.19f:panel?.29f:.34f;
    const auto tint=p.dark?(p.mode==Material::tint?0x382425:home?0x3e3d42:0x202024):
                           (p.mode==Material::tint?0xfff4f2:0xffffff);
    rect(field,tint,radius,solid?1.f:1.f-level*strength);
    if(!p.dark){
        outline(pad(field,.42f*k),0x333340,radius-.42f*k,.84f*k,.12f);
        gradient(pad(field,1.1f*k),radius-1.1f*k,{midX(field),field.top},{midX(field),field.bottom},
            {{0,rgba(0xffffff,.96f)},{.55f,rgba(0xffffff,.23f)},{1,rgba(0xffffff,.72f)}},1.f*k);
        return;
    }
    gradient(pad(field,-.19f*k),radius+.19f*k,{midX(field),field.top},{midX(field),field.bottom},
      {{0,rgba(0x000000,home?.07f:.009f)},{.43f,rgba(0x000000,home?.67f:.35f)},
       {.57f,rgba(0x000000,home?.67f:.35f)},{1,rgba(0x000000,home?.07f:.009f)}},.57f*k);
    const auto top=Pt{midX(field),field.top};
    const auto bottom=Pt{midX(field),field.bottom};
    // The bright edge is strongest on the horizontal arcs and almost absent
    // halfway along the vertical sides. The luminance tapers over ~5 DIP.
    float rim=panel?.245f:home?.285f:.30f;
    if(p.mode==Material::opaque)rim*=.6f;
    for(int j=4;j>=0;j--) {
        float a=(.38f+j*.67f)*k;
        float amount=rim*std::array<float,5>{1,.42f,.17f,.09f,.045f}[j];
        gradient(pad(field,a),radius-a,top,bottom,
            {{0,rgba(0xffffff,amount)},{.11f,rgba(0xffffff,amount*.40f)},
              {.34f,rgba(0xffffff,amount*.035f)},{.5f,rgba(0xffffff,0)},
              {.66f,rgba(0xffffff,amount*.035f)},{.89f,rgba(0xffffff,amount*.40f)},
              {1,rgba(0xffffff,amount)}},.8f*k);
    }
}
void Canvas::logo(float x,float y,float size) {
    D2D1_MATRIX_3X2_F saved{};rt->GetTransform(&saved);
    float k=size/64;
    auto matrix=D2D1::Matrix3x2F::Scale(k,k)*D2D1::Matrix3x2F::Translation(x,y)*saved;
    rt->SetTransform(D2D1::Matrix3x2F::Rotation(-20)*matrix);
    auto plate=box(-24,-26,43,48);
    gradient(plate,13,{-22,-26},{8,24},{{0,rgba(0xffbeb0)},{.3f,rgba(0xff7063)},{.72f,rgba(0xe13a35)},{1,rgba(0x91272b)}});
    outline(pad(plate,.55f),0xffd3ca,12.5f,1.1f,.76f);
    auto front=box(-15,-18,41,46);
    gradient(front,12,{-15,-16},{23,25},{{0,rgba(0xffcdc3,.75f)},{.32f,rgba(0xff594b,.74f)},
        {.7f,rgba(0xff3634,.85f)},{1,rgba(0xc53531,.97f)}});
    gradient(pad(front,.7f),11.3f,{-12,-18},{22,26},{{0,rgba(0xffffff,.94f)},{.52f,rgba(0xffede9,.53f)},
        {1,rgba(0xa21d23,.52f)}},1.4f);
    rt->SetTransform(matrix);
    constexpr float pi=3.14159265f;
    for(int i=0;i<38;i++) {
        auto a=(-45.f-i*7.2f)*pi/180.f,b=a-7.2f*pi/180.f;
        line(1+13.8f*std::cos(a),1+13.8f*std::sin(a),1+13.8f*std::cos(b),1+13.8f*std::sin(b),0xfaffff,4.7f);
    }
    line(11.25f,10.2f,11.25f,2,0xfaffff,4.7f);
    line(11.25f,2,2,2,0xfaffff,4.7f);
    rt->SetTransform(saved);
}
} // namespace glass::ui
