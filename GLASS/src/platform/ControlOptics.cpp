#include "Compact.h"
#include <cmath>

namespace glass::ui {
namespace {
// Local software equivalent of the switch and slider paths in
// LiquidGlass/src/Glass.hlsl. Evaluate the field only around the small thumb.
// The rest of the track is drawn in D2D. No GPU readback or desktop sampling.
struct RGBf {
    float r,g,b;
    RGBf operator+(RGBf p)const{return {r+p.r,g+p.g,b+p.b};}
    RGBf operator*(float v)const{return {r*v,g*v,b*v};}
};
float sq(float a){return a*a;}
float unit(float a){return std::clamp(a,0.f,1.f);}
float smooth(float l,float r,float a){float x=unit((a-l)/(r-l));return x*x*(3-2*x);}
float cover(float dist,float blur){return 1-smooth(-blur,blur,dist);}
RGBf rgb(Color v){return {float((v>>16)&255),float((v>>8)&255),float(v&255)};}
RGBf blend(RGBf a,RGBf b,float f){return a*(1.f-f)+b*f;}
constexpr RGBf white{255,255,255};
unsigned byte(float v){return unsigned(std::clamp(v+.5f,0.f,255.f));}
unsigned pixel(RGBf c,float mask,float shadow){
    float alpha=mask+shadow*(1-mask);
    return (byte(alpha*255)<<24)|(byte(std::clamp(c.r,0.f,255.f)*mask)<<16)|
        (byte(std::clamp(c.g,0.f,255.f)*mask)<<8)|byte(std::clamp(c.b,0.f,255.f)*mask);
}
struct Field { float d,nx,ny; };
Field shape(float x,float y,float a,float b,float continuity=.57f){
    float flat=std::max(.001f,a-b),k=std::max(.001f,std::min(flat,b*continuity));
    float q=std::abs(x)-flat,t=unit(.5f+.5f*q/k);
    float u=std::max(0.f,q-k)+k*t*t,gx=std::copysign(u*t,x);
    float length=std::sqrt(u*u+y*y);
    float inv=1/std::sqrt(std::max(.00001f,gx*gx+y*y));
    return {(length-b)*std::clamp(length*inv,1.f,1.08f),gx*inv,y*inv};
}
struct Lens {
    float w,h,cx,cy,hw,r,value,lift,rim;
    RGBf paint;
    float aa;
    RGBf shade(float x,float y,Field f,float d,bool toggle)const{
        float v=unit(.5f+y/(2*r));
        float a=lift;
        float angle=2*f.nx*f.ny;
        float restLight=1-.022f*sq(unit(1-v*1.6f));
        auto rest=white*restLight;
        if(a<.003f)return rest;
        auto clear=white*((249-28*sq(unit(1-v*1.69f)))/255);
        RGBf c;
        if(toggle){
            float thickness=r+(h*1.4f-r)*smooth(.35f,.91f,a);
            float z=d*r/thickness;
            float b=.735f*std::exp2(-10.52f*z)*(1-smooth(.15f,.43f,z));
            auto t=shape(x+cx-f.nx*thickness*b,y+cy-f.ny*thickness*b,w*.78f*a,h*.78f*a,.46f);
            float blur=std::max(aa,r*(.031f+.24f*(1-a)+.04f*b));
            float fringe=r*std::min(.046f,b*.27f)*sq(angle)*smooth(.15f,.55f,a)*
                unit((t.nx*f.nx+t.ny*f.ny)*2.8f)*(.12f+.88f*value)*smooth(.05f,.17f,z);
            float glow=unit(1-(sq(x/hw)+sq(y/r))*.78f);
            auto transmitted=paint+RGBf{5+10*value,9,5+10*value}+
                white*((glow*(3+11*value)+4*(a-1)-17*sq(unit(-y/r)))/255);
            c={clear.r+(transmitted.r-clear.r)*cover(t.d-fringe,blur),
               clear.g+(transmitted.g-clear.g)*cover(t.d,blur),
               clear.b+(transmitted.b-clear.b)*cover(t.d+fringe,blur)};
            float warm=unit(-angle)*std::exp2(-sq((d-.074f)/.07f));
            float cool=unit(angle)*std::exp2(-sq((d-.06f)/.045f));
            float strength=smooth(.53f,1,a);
            c=c+blend(RGBf{25,19,-18}*warm,RGBf{-37,14,30}*cool,unit(f.nx+.4f))*value;
            float glint=unit(.9f-.65f*f.ny)*smooth(.67f,.96f,f.nx);
            c=c+RGBf{22,70,23}*(glint*std::exp2(-sq((d-.032f)/.039f))*strength);
            float light=unit(.35f+.95f*f.ny-.48f*f.nx+1.1f*(1-strength));
            float band=1-smooth(.034f+.004f*f.ny,.045f+.001f*f.ny,d);
            c=blend(c,white,band*light);
            auto edge=blend({116,116,116},{3,178,34},value);
            edge=blend(edge,{133,244,218},unit(-angle*1.25f)*unit(f.nx*2)*value);
            c=blend(c,edge,(1-smooth(.014f,.028f,d))*strength*unit(1.45f-1.6f*f.ny)*.94f);
            c=blend(c,white,smooth(.02f,.030f,d)*(1-smooth(.033f,.055f,d))*strength*unit(-f.nx-.65f*f.ny*f.nx));
            return blend(rest,c,smooth(.015f,.27f,a));
        }
        float bend=std::exp2(-14.35f*d);
        float px=x+cx-f.nx*r*.95f*bend,py=y+cy-f.ny*r*.95f*bend;
        float blur=aa+r*(bend*.22f+.46f*sq(1-lift));
        auto rail=[&](float end){
            float u=std::max({-w+h-px,px-end+h,0.f});
            return cover(std::sqrt(u*u+py*py)-h,blur);
        };
        c=blend(clear,{230,230,230},rail(w));
        // The locally refracted slider rail inherits the real track's coral,
        // including pressed/rim shading, instead of the former baked blue.
        c=blend(c,blend(paint,white,.24f),rail(2*w*value));
        c=c+RGBf{4,-12,-10}*(bend*std::abs(f.nx))+RGBf{-12,5,4}*(unit(-f.nx)*std::exp2(-sq((d-.048f)/.054f)));
        RGBf edge=blend(paint*.72f,blend(paint,white,.38f),unit(f.nx));
        float dark=unit(.87f-1.08f*f.ny);
        c=blend(c,edge,std::exp2(-d*70)*dark);
        c=blend(c,blend(edge,paint*.58f,unit(-f.nx)),dark*(1-smooth(.006f,.018f,d)));
        c=blend(c,white,(1-smooth(.016f+.012f*f.ny,.034f+.011f*f.ny,d))*unit(f.ny*1.4f+.12f));
        return blend(rest,c,lift);
    }
};
}
FRect Sheet::switchTrack(const Row& row)const{
    auto r=itemArea(row);
    constexpr float span=60.f,tall=span*4/9;
    return box(r.right-15-span,midY(r)-tall*.5f,span,tall);
}
void drawLens(Canvas& c,const Palette& p,FRect track,const controls::Pose& pose,bool toggle,bool enabled){
    if(width(track)<1 || height(track)<1 || !c.rt)return;
    const float w=width(track),r=height(track)*.5f;
    const float x=midX(track),y=midY(track);
    Color paint=toggle?mix(p.dark?0x606066:0xc6c6c8,accentCoral,unit(pose.value)):
                       accentCoral;
    if(p.contrast)paint=p.ink;
    auto alpha=enabled?1.f:.46f;
    if(toggle){
        c.rect(track,paint,r,p.contrast?.48f:alpha);
        if(p.contrast)c.outline(track,p.ink,r,1.5f);
    }else{
        c.rect(track,p.ink,r,alpha*(p.contrast?.47f:.20f));
        float end=std::clamp(x+pose.value*w,track.left,track.right);
        if(end-track.left>.5f)c.rect({track.left,track.top,end,track.bottom},paint,r,alpha);
    }
    const auto k=c.scale;
    Lens lens{w*.5f,r,pose.x*w,-w*(toggle?.0073f*pose.lift:.00095f+.0014f*pose.lift),
              w*pose.w*.5f,w*pose.h*.5f,pose.value,pose.lift,pose.rim,rgb(paint),.95f/k};
    if(lens.r<=0 || lens.hw<=0)return;
    float cx=x+lens.cx,cy=y+lens.cy;
    if(p.contrast){
        auto knob=box(cx-lens.hw,cy-lens.r,lens.hw*2,lens.r*2);
        c.rect(knob,p.ink,lens.r);
        c.outline(pad(knob,1),p.paper,lens.r-1,2);
        return;
    }
    float padding=std::min(9.f,lens.r*.66f);
    int left=(int)std::floor((cx-lens.hw-padding)*k),top=(int)std::floor((cy-lens.r-padding)*k);
    int wide=(int)std::ceil((cx+lens.hw+padding)*k)-left,tall=(int)std::ceil((cy+lens.r+padding+2)*k)-top;
    thread_local std::vector<unsigned> pixels;
    pixels.resize(size_t(wide)*tall);
    float inverse=toggle?1:lens.r*1.53f/lens.hw;
    float halfBlur=std::clamp(.015f*lens.r,.64f/k,1.1f/k);
    for(int j=0;j<tall;j++)for(int i=0;i<wide;i++){
        float qx=(i+left+.5f)/k-cx,qy=(j+top+.5f)/k-cy;
        auto f=shape(qx*inverse,qy,lens.hw*inverse,lens.r);
        float mask=cover(f.d,halfBlur);
        float sd=shape(qx*inverse,qy-.27f*lens.r,lens.hw*inverse,lens.r).d;
        float shadow=std::exp2(-sq(std::max(0.f,sd/lens.r+.34f)/.53f))*(.29f-.1f*pose.lift);
        auto color=mask>0?lens.shade(qx,qy,f,unit(-f.d/lens.r),toggle):white;
        pixels[j*wide+i]=pixel(color,mask,shadow);
    }
    auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96*k,96*k);
    ComPtr<ID2D1Bitmap> bitmap;
    if(SUCCEEDED(c.rt->CreateBitmap({UINT(wide),UINT(tall)},pixels.data(),wide*4,props,&bitmap)))
        c.rt->DrawBitmap(bitmap.Get(),box(left/k,top/k,wide/k,tall/k),c.inkOpacity*alpha);
}
} // namespace glass::ui
