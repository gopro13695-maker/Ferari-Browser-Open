#include "Compact.h"
#include <algorithm>
#include <cmath>
#include <emmintrin.h>
namespace glass::ui {
namespace {
struct Ink {
    float b,g,r,a;
    Ink operator*(float f)const{return {b*f,g*f,r*f,a*f};}
    Ink operator+(Ink x)const{return {b+x.b,g+x.g,r+x.r,a+x.a};}
};
Ink unpack(unsigned p) {
    return {float(p&255),float((p>>8)&255),float((p>>16)&255),float(p>>24)};
}
unsigned component(float v) {return (unsigned)std::clamp(v+.5f,0.f,255.f);}
unsigned pack(Ink p) {
    return component(p.b)|(component(p.g)<<8)|(component(p.r)<<16)|(component(p.a)<<24);
}
// The light kernels are monotonically decreasing and evaluated thousands
// of times per contact. Interpolate a small cache-resident table, sub-ULP
// in the 8-bit output. No per-pixel transcendental calls on the drag path.
inline float fall(float exponent){
    static const auto table=[]{
        std::array<float,1026> v{};
        for(int i=0;i<1026;++i)v[i]=std::exp2(-i/64.f);
        return v;
    }();
    float f=std::clamp(-64*exponent,0.f,1024.f);
    int i=int(f);
    return table[i]+(f-i)*(table[i+1]-table[i]);
}
// An analytic strain field changes slowly compared with the printed glyphs.
// Evaluate the field on a grid in points, then filter the original full-density
// premultiplied text, highlights and material at each display pixel.
using Node=__m128; // x, y (source pixels), light amount, chromatic edge
inline Node point(float x,float y,float strength=0,float fringe=0){
    return _mm_setr_ps(x,y,strength,fringe);
}
inline Node lerpNode(Node a,Node b,Node u){
    return _mm_add_ps(a,_mm_mul_ps(_mm_sub_ps(b,a),u));
}
inline unsigned sampleNode(const unsigned* data,int w,Node v){
    auto whole=_mm_cvttps_epi32(v);
    int index=_mm_cvtsi128_si32(whole)+w*_mm_cvtsi128_si32(_mm_srli_si128(whole,4));
    auto p=data+index;
    auto uv=_mm_sub_ps(v,_mm_cvtepi32_ps(whole));
    auto zero=_mm_setzero_si128();
    auto u=_mm_shuffle_ps(uv,uv,0);
    auto row=[&](const unsigned* q){
        auto pair=_mm_unpacklo_epi8(_mm_loadl_epi64(reinterpret_cast<const __m128i*>(q)),zero);
        auto a=_mm_cvtepi32_ps(_mm_unpacklo_epi16(pair,zero));
        auto b=_mm_cvtepi32_ps(_mm_unpackhi_epi16(pair,zero));
        return lerpNode(a,b,u);
    };
    Node ink=lerpNode(row(p),row(p+w),_mm_shuffle_ps(uv,uv,85));
    Node level=_mm_shuffle_ps(v,v,170);
    Node opacity=_mm_min_ps(_mm_set1_ps(1),_mm_mul_ps(_mm_shuffle_ps(ink,ink,255),_mm_set1_ps(1.f/60)));
    Node light=_mm_mul_ps(level,opacity);
    Node fringe=_mm_mul_ps(_mm_shuffle_ps(v,v,255),_mm_mul_ps(opacity,_mm_setr_ps(1.f,0,-1.f,0)));
    Node tinted=_mm_add_ps(lerpNode(ink,_mm_set1_ps(255),light),fringe);
    Node premul=_mm_min_ps(tinted,_mm_shuffle_ps(tinted,tinted,255));
    auto shorts=_mm_packs_epi32(_mm_cvtps_epi32(premul),zero);
    return unsigned(_mm_cvtsi128_si32(_mm_packus_epi16(shorts,zero)));
}
template<class F> void warp(Canvas& canvas,int l,int t,int r,int b,float pitch,F field){
    int w=canvas.w,h=canvas.h;
    auto out=canvas.pixels;
    if(!out || w<3 || h<3)return;
    l=std::max(l,0);r=std::min(w,r);t=std::max(0,t);b=std::min(h,b);
    if(l>=r || t>=b)return;
    const auto dpi=canvas.scale;
    const int step=std::clamp(int(pitch*dpi+.5f),2,9);
    const int knots=(r-l+step-1)/step+1;
    const int first=std::max(0,t-int(22*dpi)-2),end=std::min(h,b+int(22*dpi)+2);
    thread_local std::vector<unsigned> original;
    original.assign(out+first*w,out+end*w);
    thread_local std::vector<Node> top,bottom;
    top.resize(knots);bottom.resize(knots);
    auto scan=[&](auto& line,int y){
        for(int i=0;i<knots;i++){
            int x=l+i*step;
            auto sample=field((x+.5f)/dpi,(y+.5f)/dpi);
            line[i]=_mm_add_ps(_mm_mul_ps(sample,_mm_setr_ps(dpi,dpi,1,1)),_mm_setr_ps(-.5f,-.5f-first,0,0));
        }
    };
    auto limit=point(w-1.001f,end-first-1.001f,1,32);
    auto min=point(0,0,0,-32);
    auto inv=_mm_set1_ps(1.f/step);
    scan(top,t);
    for(int y=t;y<b;y+=step){
        scan(bottom,y+step);
        for(int row=0;row<step && y+row<b;row++){
            auto v=_mm_set1_ps(float(row)/step);
            auto firstNode=lerpNode(top[0],bottom[0],v);
            auto dest=out+(y+row)*w;
            for(int i=1,x=l;x<r;++i,x+=step){
                auto next=lerpNode(top[i],bottom[i],v);
                auto delta=_mm_mul_ps(_mm_sub_ps(next,firstNode),inv);
                auto q=firstNode;
                for(int j=x;j<std::min(r,x+step);j++,q=_mm_add_ps(q,delta))
                    dest[j]=sampleNode(original.data(),w,_mm_min_ps(limit,_mm_max_ps(min,q)));
                firstNode=next;
            }
        }
        top.swap(bottom);
    }
}
struct Lens {
    float cx,cy,r,half,dx,dy,magnitude,ax,ay,grabX,grabY,energy;
    Pt material(float x,float y)const{
        float a=x-cx,b=y-cy;
        // The long ribbon bends around the grab, while a button stretches as
        // a volume. Inverse mapping is shared by the edge and all of the ink.
        float qx=(x-grabX-7*dx)*.020833f,qy=(y-grabY-7*dy)*.020833f;
        float falloff=half>1?fall(-.49f*qx*qx-.51f*qy*qy):1.f;
        float pull=half>1?10.f:3.75f;
        a-=pull*dx*falloff;b-=pull*dy*falloff;
        if(magnitude<.001f)return {a+cx,b+cy};
        float along=a*ax+b*ay;
        float acrossX=a-ax*along,acrossY=b-ay*along;
        float span=r+std::abs(ax)*half;
        float side=std::clamp(along/span,-1.f,1.f);
        float strain=magnitude*r/span;
        float tension=1+(.27f+.064f*side)*strain;
        float waist=1+magnitude*(.108f-.036f*side+.028f*(1-side*side));
        a=ax*along/tension+acrossX*waist;
        b=ay*along/tension+acrossY*waist;
        float blend=half>1?.75f*falloff:1.f;
        return {cx+a*blend+(x-cx)*(1-blend),cy+b*blend+(y-cy)*(1-blend)};
    }
};
}
void refractControl(Canvas& c,const DockState& s,Material mode,bool restImage) {
    if(!s.pulled || s.editing || s.editAmount>.05f || s.compact>.05f || !c.buffer)return;
    auto g=geometry(s);
    FRect r=s.pulled==Back?g.back:s.pulled==ShowTabs?g.tabs:g.field;
    auto rest=s.pulled==Back?Compact::back:s.pulled==ShowTabs?Compact::tabs:Compact::field;
    refractCapsule(c,r,rest,s,mode,restImage);
}
void refractCapsule(Canvas& c,FRect r,FRect rest,const DockState& s,Material mode,bool restImage) {
    if(!c.buffer || !s.pulled)return;
    const auto magnitude=std::min(1.f,std::hypot(s.pullX,s.pullY));
    if(magnitude<.002f && std::abs(s.lift)<.003f)return;
    GdiFlush();
    auto pressure=std::clamp(s.lift,0.f,1.f);
    float sx=restImage?width(rest)/width(r):1,sy=restImage?height(rest)/height(r):1;
    float tx=restImage?rest.left-r.left*sx:0,ty=restImage?rest.top-r.top*sy:0;
    Lens lens{midX(r),midY(r),height(r)*.5f,std::max(0.f,(width(r)-height(r))*.5f),s.pullX,s.pullY,
        magnitude,s.pullX/std::max(.0001f,magnitude),s.pullY/std::max(.0001f,magnitude),
        s.grabX,s.grabY,pressure};
    float lightX=s.grabX+15*s.pullX,lightY=s.grabY+15*s.pullY;
    float sideL=(restImage?rest.left:r.left)-5,sideR=(restImage?rest.right:r.right)+5;
    // Leave room for a deformed edge without sampling the adjacent button.
    int first=int((r.left-10)*c.scale),last=int((r.right+10)*c.scale);
    warp(c,first,std::max(0,int((r.top-10)*c.scale)),last,std::min(int(c.h),int((r.bottom+10)*c.scale)),1.35f,[&](float x,float y){
        Pt q=lens.material(x,y);
        float a=q.x-lens.cx,b=q.y-lens.cy;
        a-=std::clamp(a,-lens.half,lens.half);
        float distance=std::sqrt(a*a+b*b);
        float edge=lens.r-distance;
        float xx=q.x*sx+tx,yy=q.y*sy+ty;
        if(xx<sideL || xx>sideR) {
            if(x<sideL || x>sideR)return point(x,y);
            return point(std::clamp(xx,sideL,sideR),yy);
        }
        if(edge< -1.5f || mode==Material::opaque)return point(xx,yy);
        float nx=a/std::max(distance,.01f),ny=b/std::max(distance,.01f);
        float lx=(x-lightX)/23,ly=(y-lightY)/23;
        float glow=pressure*fall(-1.7f*(lx*lx+ly*ly));
        float caustic=(lx+.52f*ly)*3.65f;
        float sweep=glow*fall(-caustic*caustic);
        float directional=std::clamp(.17f+.61f*std::abs(ny)+.43f*nx*ny-
             .35f*(nx*s.pullX+ny*s.pullY),0.f,1.f);
        float depth=std::max(0.f,edge)/lens.r;
        float rim=(edge-1.15f)*.8f;
        float shine=fall(-rim*rim)*directional;
        float spread=fall(-depth*8.f)*pressure;
        float add=.16f*glow+.115f*sweep+pressure*.39f*shine+.075f*spread*directional;
        float band=(depth-.08f)*18;
        float fringe=spread*fall(-band*band)*nx*ny*22;
        return point(xx,yy,add,fringe);
    });
}
namespace {
float unit(float x){return std::clamp(x,0.f,1.f);}
float square(float x){return x*x;}
float ramp(float v){v=unit(v);return v*v*(3-2*v);}
float roundedDistance(float x,float y,FRect r,float radius) {
    float u=std::abs(x-midX(r))-.5f*width(r)+radius;
    float v=std::abs(y-midY(r))-.5f*height(r)+radius;
    return std::min(0.f,std::max(u,v))+std::sqrt(square(std::max(0.f,u))+square(std::max(0.f,v)))-radius;
}
Ink overlay(Ink a,Ink b,float t){t=unit(t);return a*(1-t)+b*t;}
Ink illuminate(Ink p,float value,float hue=0) {
    float level=unit(value)*unit(p.a/90);
    auto alpha=p.a+level*(255-p.a);
    return {std::min(alpha,p.b+level*(255-p.b+hue)),p.g+level*(255-p.g),
            std::min(alpha,p.r+level*(255-p.r-hue)),alpha};
}
Ink plate(const Palette& palette,bool home,bool menu) {
    const auto mode=palette.mode;
    if(!palette.dark){
        const float strength=mode==Material::tint?.19f:menu?.29f:.34f;
        const float a=255.f*(1.f-strength*std::clamp(palette.transparency*.01f,0.f,1.f));
        return mode==Material::tint?Ink{a*242/255,a*244/255,a,a}:Ink{a,a,a,a};
    }
    if(home)return unpack(0xff39383d);
    if(mode==Material::tint)return unpack(menu?0xe63d3d40:0xe6444449);
    return unpack(menu?0xcb202023:0xc2202023);
}
struct Raster {
    int w,h;
    float dpi;
    unsigned* dest;
    Raster(Canvas& c):w(c.w),h(c.h),dpi(c.scale),dest(nullptr) {
        GdiFlush();BITMAP bm{};
        if(c.buffer && GetObject(c.buffer,sizeof(bm),&bm))dest=(unsigned*)bm.bmBits;
    }
    template<class F> void region(float l,float t,float r,float b,F&& function) {
        if(!dest)return;
        int right=std::min(w,(int)std::ceil(r*dpi)),bottom=std::min(h,(int)std::ceil(b*dpi));
        for(int j=std::max(0,int(t*dpi));j<bottom;j++)
            for(int i=std::max(0,int(l*dpi));i<right;i++){
                auto& pixel=dest[j*w+i];
                function(pixel,(i+.5f)/dpi,(j+.5f)/dpi);
            }
    }
};
}
// The contact field is solved in screen space, across the two owned windows.
// The plate on the receiving side loses its separate rim before the neck forms.
void healDock(Canvas& c,const DockState& s,float strength,int origin,const Palette& palette,bool home) {
    const auto mode=palette.mode;
    if(mode==Material::opaque || strength<.001f)return;
    auto shape=geometry(s);
    auto r=origin==ShowTabs?shape.tabs:origin==Back?shape.back:shape.field;
    float x0=origin==PageButton?r.left+24:midX(r);
    Raster a(c);
    a.region(x0-35,r.top-6,x0+35,r.top+9,[&](unsigned& px,float x,float y){
        float u=std::abs(x-x0),d=roundedDistance(x,y,r,.5f*height(r));
        float weight=ramp((23.f*std::sqrt(strength)+6-u)/10)*strength;
        if(d>0 || d<-9 || weight<.002f)return;
        auto p=overlay(unpack(px),plate(palette,home,false),weight*ramp((d+6)/3.7f));
        px=pack(illuminate(p,weight*.092f*ramp((d+9)/8)));
    });
}
void refractSheet(Canvas& c,const SheetMotion& m,const Morph& g,const Palette& palette,bool home) {
    const auto mode=palette.mode;
    float touch=std::clamp(m.pressure.x,-.14f,1.14f);
    float energy=std::abs(touch)+std::abs(m.dx.x)+std::abs(m.dy.x);
    if(energy<.001f && g.junction<.001f && std::abs(g.gravity)<.005f)return;
    Raster a(c);
    if(!a.dest || a.w<3 || a.h<3)return;
    auto r=g.face;
    if(g.junction>.002f && mode!=Material::opaque){
        const auto src=g.source;
        const float k=g.junction*23.f;
        const float floor=src.y-24;
        const auto panelPlate=plate(palette,home,true),buttonPlate=plate(palette,home,false);
        // A smooth union between the growing convex surface and its control.
        // The narrowest part breaks as separation exceeds the interaction radius.
        a.region(src.x-43,r.bottom-12,src.x+43,floor+15,[&](unsigned& px,float x,float y){
            float ds=roundedDistance(x,y,r,g.radius);
            float db=std::sqrt(square(x-src.x)+square(y-src.y))-24;
            float bend=unit(.5f+.5f*(db-ds)/k);
            float d=ds*bend+db*(1-bend)-k*bend*(1-bend);
            float mask=ramp((k-std::abs(ds-db))/k*2.7f)*g.junction;
            if(mask<.001f || ds<-6 || d>1.5f)return;
            float fill=unit(.5f-d*a.dpi)*unit(.5f+db*a.dpi);
            auto base=overlay(buttonPlate,panelPlate,bend);
            auto liquid=illuminate(base,.34f*fall(-square((d+1.1f)*.92f))+.065f*mask);
            auto prior=unpack(px);
            if(db<-.5f)px=pack(prior*(1-mask));
            else px=pack(overlay(prior,liquid,fill*mask));
        });
    }
    if(std::abs(g.gravity)>.005f && mode!=Material::opaque){
        auto f=g.gravity;
        a.region(r.left,r.top,r.right,r.top+13,[&](unsigned& px,float x,float y){
            float d=roundedDistance(x,y,r,g.radius);
            if(d<=0 && d>=-12){
                float sweep=(x-g.source.x-f*(r.bottom-y)*.34f)*.016f;
                px=pack(illuminate(unpack(px),.26f*std::abs(f)*fall(-sweep*sweep+d*.34f),9*f));
            }
        });
    }
    if(energy<.002f || g.ink<.5f || !m.lit)return;
    float dx=m.dx.x,dy=m.dy.x;
    const float x0=m.seeded?std::clamp(m.tipX,r.left,r.right):m.grabX+dx*14;
    const float y0=m.seeded?std::clamp(m.tipY,r.top,r.bottom):m.grabY+dy*14;
    if(m.seeded){dx*=.127f;dy*=.127f;touch*=.38f;}
    const float span=111.f;
    float arc=unit(1-2.65f*m.age);
    warp(c,int((x0-span*1.52f)*a.dpi),int((y0-span)*a.dpi),
           int((x0+span*1.52f)*a.dpi),int((y0+span)*a.dpi),2.6f,[&](float x,float y){
        float u=x-x0,v=y-y0;
        float q=square(u*.017f)+square(v*.026f);
        if(q>8.5f)return point(x,y);
        float weight=fall(-q);
        float ring=arc>0?fall(-square((std::sqrt(q)-m.age*5.8f)*5))*arc:0;
        float dilation=(.084f*touch*(q-.52f)+.031f*ring)*weight;
        float tx=x-10.7f*dx*weight-u*dilation;
        float ty=y-9.85f*dy*weight-v*dilation;
        if(mode==Material::opaque)return point(tx,ty);
        float d=roundedDistance(tx,ty,r,g.radius);
        if(d>1.5f)return point(tx,ty);
        float line=fall(-square((u*.032f+v*.046f)-dx+.8f*dy));
        float power=std::max(0.f,touch)*(.112f+.097f*line)*weight;
        float rim=fall(-square((d+1.4f)*.73f))*(power*2.2f+.18f*ring);
        float amount=power+rim+.073f*ring;
        return point(tx,ty,amount,amount*(9.f*dx+5.f*dy));
    });
}
} // namespace glass::ui
