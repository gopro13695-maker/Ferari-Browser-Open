#include "Browser.h"
#include <cmath>
namespace glass {
using namespace ui;
void Window::preparePanel(){
    auto& p=sheet;
    auto which=layer==Panel::none?lastSheet:layer;
    const auto b=Sheet::border;
    POINT pos{};ClientToScreen(h,&pos);
    auto cw=content.right/dpi,ch=client.bottom/dpi;
    float bottom=(dockScreen.top-pos.y)/dpi+12*dockFactor-9*panelFactor;
    if(which==Panel::context)bottom=ch-6;
    float maxHeight=std::max(180.f,(bottom-8)/panelFactor);
    if(p.prompt && p.description.size()>90)maxHeight=std::max(maxHeight,(ch-12)/panelFactor);
    if(p.gallery) {
        float target=tabs.items.size()==1?375.f:tabs.items.size()==2?620.f:868.f;
        p.w=std::max(230.f,std::min(target*p.textFactor,(cw-28)/panelFactor));
        maxHeight=std::min(maxHeight,696.f);
    }else if(which==Panel::history || which==Panel::bookmarks)maxHeight=std::min(maxHeight,565.f);
    else if(p.preferences)maxHeight=std::min(maxHeight,650.f*p.textFactor);
    p.layout(dock.canvas,maxHeight);
    if(lastPanelFocus) {p.reveal(lastPanelFocus);fluid.targetScroll=p.scroll;fluid.scroll.reset(p.scroll);lastPanelFocus=0;}
    fluid.targetScroll=std::min(fluid.targetScroll,p.maxScroll);
    float left;
    bool child=!parents.empty() && !p.prompt;
    Pt anchorPoint{};
    if(child){
        auto& m=*parents.back();
        auto outer=m.surface.bounds;
        auto boxLeft=(outer.left-pos.x)/dpi;
        auto boxTop=(outer.top-pos.y)/dpi;
        auto parentLeft=boxLeft+b*panelFactor;
        auto parentRight=parentLeft+m.sheet.w*panelFactor;
        anchorPoint={boxLeft+m.anchorX*panelFactor,boxTop+m.anchorY*panelFactor};
        auto panelWidth=p.w*panelFactor;
        // Keep the new sheet over the row. The inactive menu remains visible
        // underneath, even when the desktop has room for a horizontal flyout.
        left=(parentLeft+parentRight-panelWidth)*.5f;
        if(m.sheet.gallery)left=anchorPoint.x-panelWidth*.52f;
        auto edge=std::min(bottom,boxTop+(m.sheet.area.bottom-12)*panelFactor);
        float ideal=anchorPoint.y+p.h*.60f*panelFactor;
        if(p.groupMenu)ideal=edge;
        else if(p.preferences || p.h>=m.sheet.h*.8f){
            left+=std::min(32.f,p.w*.08f)*panelFactor;
            ideal=bottom-9*panelFactor;edge=bottom;
        }
        bottom=std::clamp(ideal,std::min(bottom,p.h*panelFactor+8),
                              std::min(bottom,std::max(edge,p.h*panelFactor+8)));
    }else if(which==Panel::context){
        left=(contextPoint.x-pos.x)/dpi;
        bottom=std::clamp((contextPoint.y-pos.y)/dpi+p.h*panelFactor,std::min(ch-6,6+p.h*panelFactor),ch-6);
    }else if(p.gallery)left=(cw-p.w*panelFactor)*.5f;
    else if(p.prompt) {
        left=(cw-p.w*panelFactor)*.5f;
        bottom=std::min(ch-6,(ch+p.h*panelFactor)*.5f);
    }else if(fluid.origin==ShowTabs)
        left=(dockScreen.right-pos.x)/dpi-4*dockFactor-p.w*panelFactor;
    else left=(dockScreen.left-pos.x)/dpi+(fluid.origin==Back?2:58)*dockFactor;
    left=std::clamp(left,6.f,std::max(6.f,cw-p.w*panelFactor-6));
    auto outer=box(left-b*panelFactor,bottom-(p.h+b)*panelFactor,(p.w+2*b)*panelFactor,(p.h+2*b)*panelFactor);
    panelScreen=pixel(outer,dpi);
    OffsetRect(&panelScreen,pos.x,pos.y);
    bool attach=!child && which!=Panel::context && !p.prompt && dockFactor==panelFactor;
    const float x=fluid.origin==ShowTabs?313.f:fluid.origin==Back?36.f:fluid.origin==Address?174.5f:92.f;
    Pt source{(dockScreen.left-panelScreen.left+x*dpi*dockFactor)/(dpi*panelFactor),
              (dockScreen.top-panelScreen.top+36*dpi*dockFactor)/(dpi*panelFactor)};
    if(child){
        source={std::clamp((pos.x+anchorPoint.x*dpi-panelScreen.left)/(dpi*panelFactor),p.area.left+24,p.area.right-24),
                std::clamp((pos.y+anchorPoint.y*dpi-panelScreen.top)/(dpi*panelFactor),p.area.top+24,p.area.bottom-24)};
    }else if(!attach) {
        source={std::clamp((contextPoint.x-panelScreen.left)/(dpi*panelFactor),p.area.left+24,p.area.right-24),
                std::clamp((contextPoint.y-panelScreen.top)/(dpi*panelFactor),p.area.top+24,p.area.bottom-24)};
        if(which!=Panel::context)source={midX(p.area),p.area.bottom-22};
    }
    form=sheetGeometry(fluid,p.area,source,attach);
    if(child && !p.preferences && !sheetEdit && fluid.height.x<1){
        // Begin at the selected capsule, not a dot at the edge of the screen.
        float t=std::clamp(1-fluid.height.x,0.f,1.f);
        float y=source.y;
        float startH=p.groupMenu?79.f:44.f;
        float margin=9.5f*t;
        form.face.left=p.area.left+margin;form.face.right=p.area.right-margin;
        form.face.top=p.area.top+(y-startH*.5f-p.area.top)*t;
        form.face.bottom=p.area.bottom+(y+startH*.5f-p.area.bottom)*t;
        form.axisX=width(form.face)/p.w;form.axisY=height(form.face)/p.h;
        form.radius=34-12*t;
        form.ink=std::min(1.f,(1-t)*1.48f);
    }
}
void Window::drawPanel(){
    auto& p=sheet;
    auto scale=dpi*panelFactor;
    auto palette=colors;
    if(p.prompt)palette.mode=Material::opaque;
    std::vector<std::pair<FRect,float>> clips{{pad(form.face,.45f),form.radius-.45f}};
    p.focus=sheetEdit && GetFocus()==filter.field?PanelEdit:panel.focus;p.pressed=panel.tracking?0:panel.pressed;
    auto settled=[](float x){return std::abs(x-1.f)<.0008f;};
    const bool cache=!p.prompt && form.junction<.001f && form.ink>.999f && settled(fluid.height.x) &&
        settled(fluid.width.x) && settled(fluid.change.x);
    bool home=!web();
    bool same=colors==sheetPalette && p.scroll==restScroll && p.focus==restFocus &&
              p.pressed==restPress && home==restHome;
    if(parents.empty())panel.underlays.clear();
    else placeParents();
    if(!panel.begin(panelScreen,scale,palette.mode,clips,cache,same))return;
    panel.optics=[this,palette,home=!web() && palette.dark,cache](Canvas& c){
        if(!sheet.prompt && cache && fluid.seeded)drawContact(c);
        if(!sheet.prompt && animation)refractSheet(c,fluid,form,palette,home);
    };
    if(!panel.reused){
        panel.plate.Reset();
        if(!same)panel.ink.Reset();
        sheetPalette=colors;restScroll=p.scroll;restPress=p.pressed;restFocus=p.focus;restHome=home;
        auto& surface=panel.canvas;
        // The text and symbols of a sheet don't change during its spring.
        // Rasterize them once at the destination DPI. Keep edges and anchorPoint
        // lighting live so the outline can move independently of the text.
        if(!cache && !p.prompt && animation && !panel.ink && form.ink>.001f){
            p.draw(surface,palette,home,nullptr,true);
            if(!surface.end())return;
            GdiFlush();
            auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
                scale*96,scale*96);
            surface.rt->CreateBitmap({surface.w,surface.h},surface.pixels,surface.w*4,props,&panel.ink);
            if(!surface.begin(surface.w,surface.h,scale,true)){panel.ink.Reset();return;}
        }
        p.draw(surface,palette,home,cache?nullptr:&form,false,panel.ink.Get());
    }
    std::vector<Button> buttons;
    if(p.header){
        if(p.hasBack)buttons.push_back({PanelBack,p.backButton,L"Назад"});
        buttons.push_back({HidePanel,p.closeButton,L"Закрыть меню"});
    }
    for(auto& row:p.rows) {
        if(!row.command)continue;
        auto r=p.itemArea(row);
        if(p.gallery && row.command<FirstItem){
            buttons.push_back({row.command,r,row.text,row.enabled});continue;
        }
        auto y=midY(r);
        if(p.gallery){
            auto tool=[&](int cmd,float x,const Str& name){
                auto region=box(x-17,r.top+4,34,34);
                region.top=std::max(region.top,p.visibleTop);
                region.bottom=std::min(region.bottom,p.visibleBottom);
                if(height(region)>12)buttons.push_back({cmd,region,name+row.text});
            };
            tool(row.extra,r.right-21,L"Закрыть · ");tool(row.secondary,r.left+21,L"Действия · ");
            r.top=std::max(r.top,p.visibleTop);r.bottom=std::min(r.bottom,p.visibleBottom);
            if(height(r)>12)buttons.push_back({row.command,r,(row.checked?L"Выбрано · ":Str{})+row.text+L" · "+row.detail});
            continue;
        }
        r.top=std::max(p.visibleTop,r.top);r.bottom=std::min(p.visibleBottom,r.bottom);
        if(r.bottom-r.top<6)continue;
        float right=r.right-9;
        auto extra=[&](int id,Icon ico){
            if(!id)return;
            auto area=box(right-36,y-18,36,36);
            area.top=std::max(area.top,p.visibleTop);area.bottom=std::min(area.bottom,p.visibleBottom);
            if(height(area)>4)buttons.push_back({id,area,(ico==Icon::folder?L"В папку · ":ico==Icon::more?L"Действия · ":
                ico==Icon::cancel?L"Отменить · ":ico==Icon::clear?L"Удалить · ":L"Закрыть · ")+row.text});
            right-=36;
        };
        extra(row.extra,row.extraIcon);extra(row.secondary,row.secondaryIcon);
        if(!p.preferences && !p.pageMenu)r.right=right+1;
        auto state=row.style==Style::toggle?(row.checked?L"Вкл. · ":L"Выкл. · "):row.checked?L"Выбрано · ":L"";
        buttons.push_back({row.command,r,state+row.text+(row.detail.empty()?L"":L" · "+row.detail),row.enabled});
    }
    if(fluid.closing)buttons.clear();
    else if(!cache || fluid.seeded)for(auto& btn:buttons)btn.rect=form.map(btn.rect);
    panel.present(buttons,(BYTE)std::lround(255*form.alpha));
    if(!parents.empty())placeParents();
    if(fluid.closing)return;
    if(!p.fieldHint.empty()){
        auto area=p.input;area.left+=16;area.right-=16;area.top+=4;area.bottom-=4;
        RECT dest=pixel(area,scale);OffsetRect(&dest,panelScreen.left,panelScreen.top);
        Color base=palette.editFace(),fg=palette.glassInk();
        filter.fade(animation?std::clamp((form.axisY-.88f)*9.f,0.f,1.f):1.f);
        if(!sheetEdit) {
            refreshing=true;sheetEdit=true;
            Str value;
            if(layer==Panel::accountName && changingName)value=app.accounts.name;
            if(layer==Panel::folder)for(auto& e:app.data.bookmarks)if(e.url==confirmationURL)value=e.folder;
            filter.show(dest,16*scale*p.textFactor,value,p.fieldHint,base,fg,true);
            refreshing=false;
        }else filter.reposition(dest,16*scale*p.textFactor,base,fg);
    }else if(sheetEdit){filter.hide();sheetEdit=false;}
}
void Window::sheetFocus(int direction) {
    std::vector<int> order;
    if(sheetEdit)order.push_back(PanelEdit);
    for(auto& row:sheet.rows)if(row.command && row.enabled) {
        order.push_back(row.command);
        if(row.secondary)order.push_back(row.secondary);
        if(row.extra)order.push_back(row.extra);
    }
    if(sheet.header){if(sheet.hasBack)order.push_back(PanelBack);order.push_back(HidePanel);}
    if(order.empty())return;
    int focused=sheetEdit && GetFocus()==filter.field?PanelEdit:panel.focus;
    auto at=std::find(order.begin(),order.end(),focused);
    int index=at==order.end()?(direction>0?-1:0):(int)(at-order.begin());
    int n=(int)order.size();
    int next=order[(n+index+direction)%n];
    if(next==PanelEdit){SetFocus(filter.field);return;}
    panelKeyboard=true;sheet.reveal(next);fluid.targetScroll=sheet.scroll;fluid.scroll.reset(sheet.scroll);
    draw();
    panel.select(next);
}
} // namespace glass
