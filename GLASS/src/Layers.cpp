#include "Browser.h"
#include <cmath>

namespace glass {
using namespace ui;
namespace {
// Exclude covered pixels from previously rendered sheets. This always reads
// the original premultiplied menu raster, never the web page or a prior frame.
void cutOut(Canvas& c,FRect r,float radius) {
    if(!c.pixels || width(r)<=0 || height(r)<=0)return;
    const int w=int(c.w),h=int(c.h);
    const int start=std::clamp(int(std::ceil(r.top-.5f)),0,h);
    const int end=std::clamp(int(std::ceil(r.bottom-.5f)),0,h);
    float rad=std::max(0.f,std::min({radius,width(r)/2,height(r)/2}));
    for(int y=start;y<end;y++){
        float dy=std::max({0.f,r.top+rad-y-.5f,y+.5f-r.bottom+rad});
        float d=dy>0?rad-std::sqrt(std::max(0.f,rad*rad-dy*dy)):0.f;
        int a=std::clamp(int(std::ceil(r.left+d-.5f)),0,w);
        int b=std::clamp(int(std::ceil(r.right-d-.5f)),0,w);
        if(b>a)std::fill_n(c.pixels+size_t(y)*w+a,b-a,0u);
    }
}
FRect screenBox(FRect r,RECT origin,float s){
    return {origin.left+s*r.left,origin.top+s*r.top,origin.left+s*r.right,origin.top+s*r.bottom};
}
bool overlays(Panel parent,Panel next){
    if(parent==next || next==Panel::none)return false;
    switch(parent){
    case Panel::page:
        return next==Panel::history || next==Panel::bookmarks || next==Panel::downloads ||
            next==Panel::settings || next==Panel::selection || next==Panel::connection ||
            next==Panel::folder || next==Panel::find || next==Panel::extra;
    case Panel::settings:
        return next==Panel::choice || next==Panel::accounts || next==Panel::privacy || next==Panel::start;
    case Panel::accounts:return next==Panel::accountName;
    case Panel::start:return next==Panel::settings;
    case Panel::list:return next==Panel::tabActions || next==Panel::tabs;
    case Panel::tabs:case Panel::tabActions:return next==Panel::groups;
    case Panel::groups:return next==Panel::groupName;
    case Panel::bookmarks:return next==Panel::folder;
    default:return false;
    }
}
}
void Window::retainMenu(Panel child){
    if(returning || child==layer)return;
    if(!overlays(layer,child) || !panel.visible || sheet.h<=0 || parents.size()>=4){
        parents.clear();return;
    }
    auto entry=std::make_unique<ParentMenu>();
    if(!entry->surface.create(h,true,true)){parents.clear();return;}
    entry->layer=layer;entry->origin=returnControl;entry->focused=panel.focus?panel.focus:lastCommand;
    entry->scroll=sheet.scroll;entry->choice=choice;entry->folder=folder;
    if(sheetEdit)entry->input=filter.text();
    entry->sheet=sheet;
    entry->sheet.focus=entry->sheet.pressed=0;
    // The parent is an inert visual. Its actions are rebuilt from the live
    // model on return, never invoked from stale tab indexes or pointers.
    POINT clientTop{};ClientToScreen(h,&clientTop);
    entry->x=(panelScreen.left-clientTop.x-content.right*.5f)/dpi;
    entry->y=(clientTop.y+client.bottom-panelScreen.top)/dpi;
    entry->anchorX=sheet.area.right-24;entry->anchorY=midY(sheet.area);
    for(auto& btn:panel.buttons)if(btn.id==entry->focused){
        entry->anchorY=std::clamp(midY(btn.rect),sheet.area.top+14,sheet.area.bottom-14);
        entry->anchorX=std::clamp(midX(btn.rect),sheet.area.left+20,sheet.area.right-20);
        break;
    }
    entry->surface.invoke=[this](int,bool){click(PanelBack);};
    parents.push_back(std::move(entry));
    placeParents();
    for(auto& row:parents.back()->sheet.rows){row.favicon=nullptr;row.preview=nullptr;}
}
void Window::placeParents(){
    panel.underlays.clear();
    if(parents.empty() || !h)return;
    POINT pos{};ClientToScreen(h,&pos);
    auto scale=dpi*panelFactor;
    HWND above=panel.h;
    std::vector<std::pair<FRect,float>> covers;
    if(panel.visible && form.alpha>.02f)
        covers.emplace_back(screenBox(pad(form.face,.25f),panelScreen,scale),std::max(0.f,form.radius-.25f)*scale);
    for(auto it=parents.rbegin();it!=parents.rend();++it){
        auto& m=**it;
        auto& view=m.surface;
        auto& p=m.sheet;
        float width=(p.w+2*p.border)*panelFactor,height=(p.h+2*p.border)*panelFactor;
        float left=std::clamp(content.right/dpi*.5f+m.x,-p.border*panelFactor+6,
            std::max(-p.border*panelFactor+6,content.right/dpi-width+p.border*panelFactor-6));
        float top=std::max(-p.border*panelFactor+6,client.bottom/dpi-m.y);
        auto destination=pixel(box(left,top,width,height),dpi);
        OffsetRect(&destination,pos.x,pos.y);
        auto palette=colors;
        if(!panel.glass && palette.mode==Material::glass)palette.mode=Material::opaque;
        Morph behind;behind.original=p.area;
        auto factor=m.sheet.gallery?.984f:.966f;
        behind.face=box(midX(p.area)-p.w*.5f*factor,p.area.bottom-p.h*factor,p.w*factor,p.h*factor);
        behind.radius=34*factor;behind.axisX=behind.axisY=factor;
        std::vector<float> clip;
        for(auto [r,rad]:covers)
            clip.insert(clip.end(),{r.left-destination.left,r.top-destination.top,
                r.right-destination.left,r.bottom-destination.top,rad});
        if(!view.visible || !EqualRect(&destination,&view.bounds) || view.scale!=scale ||
           view.rest.empty() || clip!=m.clip || palette.mode!=view.restMode){
            if(!view.begin(destination,scale,palette.mode,{},true,true))continue;
            if(!view.reused){
                p.draw(view.canvas,palette,!web(),&behind);
                if(!palette.contrast)view.canvas.rect(behind.face,0x35353a,behind.radius,.15f);
            }
            m.clip=std::move(clip);
            view.optics=[&m](Canvas& c){
                for(size_t i=0;i+4<m.clip.size();i+=5){
                    auto v=m.clip.data()+i;
                    cutOut(c,{v[0],v[1],v[2],v[3]},v[4]);
                }
            };
            view.present({{PanelBack,p.area,L"Назад"}});
        }
        // Keep all UI ink in front of one DWM surface. Sampling a sibling's
        // host backdrop in a second window could yield a black rectangle.
        panel.underlays.emplace_back(screenBox(pad(behind.face,.45f),destination,scale),(behind.radius-.45f)*scale);
        covers.emplace_back(screenBox(pad(behind.face,.25f),destination,scale),(behind.radius-.25f)*scale);
        if(above && GetWindow(above,GW_HWNDNEXT)!=view.h)
            SetWindowPos(view.h,above,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER);
        above=view.h;
    }
    auto base=panel.backing.hwnd();
    if(base && IsWindowVisible(base) && GetWindow(above,GW_HWNDNEXT)!=base)
        SetWindowPos(base,above,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER);
}
void Window::popMenu(){
    if(parents.empty()){hide();return;}
    if(!animation || fluid.fixed || fluid.height.x<.18f || popping){restoreParent();return;}
    if(layer==Panel::find)stopFind();
    popping=true;
    filter.hide();sheetEdit=false;
    panel.passThrough=true;panel.reset();
    fluid.hide(false);app.wake();
}
void Window::restoreParent(){
    popping=false;
    if(parents.empty()){hide();return;}
    auto item=std::move(parents.back());parents.pop_back();
    auto keyboard=panel.keyboard || panelKeyboard;
    choice=item->choice;folder=item->folder;
    item->surface.hide();
    returning=true;
    show(item->layer,item->origin,false);
    returning=false;
    if(!alive || layer!=item->layer)return;
    if(sheetEdit && !item->input.empty())SetWindowText(filter.field,item->input.c_str());
    sheet.scroll=std::clamp(item->scroll,0.f,sheet.maxScroll);
    fluid.targetScroll=sheet.scroll;fluid.scroll.reset(sheet.scroll);
    draw();
    if(keyboard && !app.background()){
        panelKeyboard=true;
        if(panel.controls.contains(item->focused))panel.select(item->focused);
        else if(!sheetEdit)sheetFocus(1);
    }
}
} // namespace glass
