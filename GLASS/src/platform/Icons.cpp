#include "platform/Draw.h"
#include <iterator>
#include <cstring>
#include <cwchar>
#include <shellapi.h>
#include <wincrypt.h>

namespace glass::ui {
namespace {
struct Command { char kind; float p[7]; };
struct Glyph { const Command* commands{}; size_t count{}; bool filled{}; };
#include "TablerGeometry.inl"
// Both outline providers render on the same 24-unit grid. A small, feathered
// shadow follows the glyph itself and is omitted on dark or high-contrast UI.
static void symbolShadow(Canvas& c,ID2D1Geometry* shape,float weight,float opacity) {
    D2D1_MATRIX_3X2_F origin{};
    c.rt->GetTransform(&origin);
    c.rt->SetTransform(D2D1::Matrix3x2F::Translation(0,.55f)*origin);
    constexpr float falloff[]={.026f,.045f,.075f,.125f,.19f,.24f};
    for(int i=0;i<6;++i){
        if(i==4)c.rt->SetTransform(origin);
        c.rt->DrawGeometry(shape,c.ink(0x20202c,falloff[i]*opacity),weight+6.2f-i,c.roundStroke.Get());
    }
}
#include "LocalSymbols.inl"

// Paths are native D2D resources independent of render target and theme.
// Cached per UI thread/factory: no reparsing or rebuilding paths per frame.
struct GeometryCache {
    ComPtr<ID2D1Factory> factory;
    std::array<ComPtr<ID2D1PathGeometry>,static_cast<size_t>(Icon::count)> icons;
};
static ID2D1PathGeometry* pathFor(Canvas& c,Icon icon,const Glyph& glyph) {
    static thread_local GeometryCache cache;
    const auto index=static_cast<size_t>(icon);
    if(index>=cache.icons.size() || !glyph.commands || !glyph.count)return nullptr;
    ComPtr<ID2D1Factory> factory;
    c.rt->GetFactory(factory.GetAddressOf());
    if(factory.Get()!=cache.factory.Get()) {
        cache.icons={};
        cache.factory=factory;
    }
    auto& geometry=cache.icons[index];
    if(geometry)return geometry.Get();
    ComPtr<ID2D1PathGeometry> created;
    if(FAILED(factory->CreatePathGeometry(&created)))return nullptr;
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(created->Open(&sink)))return nullptr;
    sink->SetFillMode(D2D1_FILL_MODE_WINDING);
    bool open=false;
    auto finish=[&](bool closed=false) {
        if(!open)return;
        sink->EndFigure(closed||glyph.filled?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        open=false;
    };
    for(size_t i=0;i<glyph.count;++i) {
        const auto& command=glyph.commands[i];
        const auto* p=command.p;
        switch(command.kind) {
        case 'M':
            finish();
            sink->BeginFigure({p[0],p[1]},glyph.filled?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
            open=true;
            break;
        case 'L':
            sink->AddLine({p[0],p[1]});
            break;
        case 'C':
            sink->AddBezier({{p[0],p[1]},{p[2],p[3]},{p[4],p[5]}});
            break;
        case 'A':
            sink->AddArc(D2D1::ArcSegment({p[0],p[1]},{p[2],p[3]},p[4],
                p[6]!=0?D2D1_SWEEP_DIRECTION_CLOCKWISE:D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE,
                p[5]!=0?D2D1_ARC_SIZE_LARGE:D2D1_ARC_SIZE_SMALL));
            break;
        case 'Z':
            finish(true);
            break;
        default:
            return nullptr;
        }
    }
    finish();
    if(FAILED(sink->Close()))return nullptr;
    geometry=created;
    return geometry.Get();
}
void renderSymbol(Canvas& c,Icon icon,float x,float y,SymbolPaint paint,float size,float opacity,
                  bool semibold=false,bool compact=false) {
    if(icon==Icon::none || size<=0 || opacity<=0 || !c.rt)return;
    if(icon==Icon::logo){c.logo(x,y,size);return;}
    // Exact Ferari page-menu silhouette is product-specific; keep the same
    // native vector across installed-symbol and fallback modes.
    if(icon!=Icon::pageMenu&&renderLocalGlyph(c,icon,x,y,paint,size,opacity,compact))return;
    // The common SVG family is built on a 24-unit optical grid. Small symbols
    // gain a fraction of a unit of weight; large symbols become slightly lighter.
    auto glyph=geometryFor(icon);
    auto* geometry=pathFor(c,icon,glyph);
    if(!geometry)return;
    float weight=std::clamp(2.78f+(20.f-size)*.019f,2.55f,2.95f);
    if(semibold)weight=std::max(weight,2.95f);
    // Checkmarks and the active send arrow are terse emphasis marks.
    if(icon==Icon::check||icon==Icon::send)weight=std::max(weight,3.05f);
    D2D1_MATRIX_3X2_F saved{};
    c.rt->GetTransform(&saved);
    c.rt->SetTransform(D2D1::Matrix3x2F::Translation(-12,-12)*
        D2D1::Matrix3x2F::Scale(size/24,size/24)*
        D2D1::Matrix3x2F::Translation(x,y)*saved);
    if(paint.shadow)symbolShadow(c,geometry,glyph.filled?0.f:weight,opacity);
    const Color color=paint.color;
    if(glyph.filled)c.rt->FillGeometry(geometry,c.ink(color,opacity));
    else c.rt->DrawGeometry(geometry,c.ink(color,opacity),weight,c.roundStroke.Get());
    c.rt->SetTransform(saved);
}
} // namespace

unsigned localSymbolCount(){return localGlyphs().loaded;}
unsigned localRenderedSymbolCount(bool compact){
    const auto& used=localGlyphs().nativeUsed;
    unsigned count=0;
    for(size_t i=compact?1:0;i<used.size();i+=2)if(used[i])++count;
    return count;
}

void Canvas::symbol(Icon icon,float x,float y,SymbolPaint color,float size) {
    renderSymbol(*this,icon,x,y,color,size,1);
}
void Canvas::compactIcon(Icon icon,float x,float y,float k,SymbolPaint color,float opacity) {
    // Geometry always comes from the same shared family as menus and chat.
    // Navigate via a chevron (versus command arrow in menus) and compensate
    // for its narrower optical box. Overlapping tabs preserve their larger
    // visual silhouette. During dock morphs the caller's k/opacity still drive
    // both size and transparency continuously.
    float size=24;
    bool semibold=false;
    if(icon==Icon::back){icon=Icon::chevronBack;size=33;semibold=true;}
    else if(icon==Icon::tabs){size=localSymbolCount()?26.f:29.f;semibold=true;}
    else if(icon==Icon::close){size=22;semibold=true;}
    else if(icon==Icon::pageMenu){size=24;semibold=true;}
    else if(icon==Icon::search||icon==Icon::reload){size=23;semibold=true;}
    else if(icon==Icon::microphone)size=23;
    renderSymbol(*this,icon,x,y,color,size*k,opacity,semibold,true);
}
} // namespace glass::ui
