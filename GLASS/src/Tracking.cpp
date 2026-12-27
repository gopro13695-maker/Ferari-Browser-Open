#include "Browser.h"
#include <cmath>

namespace glass {
using namespace ui;
namespace {
float distanceInPoints(POINT a,POINT b,float scale){
    float x=(a.x-b.x)/scale,y=(a.y-b.y)/scale;
    return std::sqrt(x*x+y*y);
}
bool inSheet(const Sheet& s,float x,float y){
    if(!hit(s.area,x,y))return false;
    float r=std::min({34.f,s.w*.5f,s.h*.5f});
    float dx=x-std::clamp(x,s.area.left+r,s.area.right-r);
    float dy=y-std::clamp(y,s.area.top+r,s.area.bottom-r);
    return dx*dx+dy*dy<=r*r;
}
bool isBranch(const Sheet& s,int id) {
    return id && std::any_of(s.rows.begin(),s.rows.end(),[&](const Row& row){
        return row.command==id && row.enabled && row.submenu;
    });
}
}
void Window::holdDock(int id,POINT point){
    if(!alive || !dock.visible || (layer!=Panel::none && sheet.prompt) || layer==Panel::permission)return;
    action(id,true);
    if((layer==Panel::tabs || layer==Panel::page) && !sheet.prompt)
        beginContact(0,point,true);
    barDirty=true;app.wake();
}

bool Window::beginContact(int id,POINT point,bool fromDock){
    if(!alive || layer==Panel::none || popping || fluid.closing || panel.passThrough)return false;
    // Leave text editing, modal decisions, switches, the slider and tab
    // reordering on their own controls. They cannot be selected by scrubbing.
    if(sheet.gallery || sheet.prompt || sheet.preferences || sheetEdit ||
       id==Transparency || id==HidePanel || (id==PanelBack && !sheet.groupMenu))return false;
    if(contact.active)panel.cancelTouch();
    SetCapture(panel.h);
    if(GetCapture()!=panel.h)return false;
    panel.tracking=true;
    panel.focus=0;panel.keyboard=panelKeyboard=false;
    panel.dragStart=panel.pointer=point;panel.pressedAt=app.probe?app.probe->contactTime():GetTickCount64();
    contact={};
    contact.active=true;contact.held=fromDock;contact.waiting=fromDock;
    contact.initial=fromDock?0:id;
    contact.start=contact.last=point;contact.since=contact.rowSince=panel.pressedAt;
    fluid.targetScroll=sheet.scroll;fluid.scroll.reset(sheet.scroll);
    if(!fromDock)moveContact(point);
    overlayDirty=true;app.wake();
    return true;
}
void Window::moveContact(POINT point){
    auto& t=contact;
    if(!t.active)return;
    auto now=app.probe?app.probe->contactTime():GetTickCount64();
    panel.pointer=point;
    const auto scale=panel.scale;
    if(t.waiting && distanceInPoints(point,t.start,scale)<5.f)return;
    t.waiting=false;
    float dx=(point.x-t.start.x)/scale,dy=(point.y-t.start.y)/scale;
    if(!t.panning && !t.held && sheet.maxScroll>0 && now-t.since<180 &&
       std::abs(dy)>10 && std::abs(dy)>1.3f*std::abs(dx)){
        t.panning=true;t.target=0;panel.pressed=0;fluid.letGo();
        panStart=panLast=sheet.scroll;panVelocity=0;panAt=std::chrono::steady_clock::now();
    }
    if(t.panning){panel.pan(false);return;}

    const float px=(point.x-panelScreen.left)/scale,py=(point.y-panelScreen.top)/scale;
    // Use the rendered coordinates to hit-test, including the inverse
    // deformation. The motion itself is relative to the stationary plate.
    const float x=sheet.area.left+(px-form.face.left)/std::max(.03f,form.axisX);
    const float y=sheet.area.top+(py-form.face.top)/std::max(.03f,form.axisY);
    const bool inside=inSheet(sheet,x,y);
    if(inside || t.initial)t.entered=true;
    if(!t.entered)return;
    if(!fluid.tracking)fluid.point(px,py,t.initial?t.initial:PanelMenu,panel.pressedAt);
    fluid.track(px,py,midX(sheet.area),midY(sheet.area),sheet.w,sheet.h);
    int id=0;
    FRect target{};
    if(inside && !sheet.prompt && y>=sheet.visibleTop && y<=sheet.visibleBottom){
        for(auto& row:sheet.rows){
            if(!row.command || !row.enabled)continue;
            auto r=sheet.itemArea(row);
            if(row.style!=Style::quick){r.left=sheet.area.left;r.right=sheet.area.right;}
            r.top=std::max(r.top,sheet.visibleTop);r.bottom=std::min(r.bottom,sheet.visibleBottom);
            if(height(r)<6 || !hit(r,x,y))continue;
            id=row.command;
            float right=row.r.right-9;
            for(int extra:{row.extra,row.secondary}){
                if(!extra)continue;
                if(x>=right-36 && x<=right && std::abs(y-midY(r))<18){
                    id=extra;r=box(right-36,midY(r)-18,36,36);break;
                }
                right-=36;
            }
            if(id==row.command && (row.extra || row.secondary))r.right=right;
            const float edge=row.style==Style::quick || id!=row.command?3.f:9.5f;
            float inset=std::min(5.5f,height(r)*.12f);
            target={r.left+edge,r.top+inset,r.right-edge,r.bottom-inset};
            break;
        }
    }
    if(!t.held && !t.target && t.initial && distanceInPoints(point,t.start,scale)<2.f && !id)
        id=t.initial;
    if(t.target!=id){
        t.target=id;t.rowSince=now;
        if(id && isBranch(sheet,id))t.last=point;
    }else if(id && distanceInPoints(point,t.last,scale)>9){
        t.last=point;t.rowSince=now;
    }
    panel.pressed=id;
    if(id && width(target)>0 && height(target)>0)
        fluid.aim(midX(target),midY(target),width(target),height(target));
    else fluid.aimed=false;
    overlayDirty=true;app.wake();
}
void Window::endContact(POINT point,bool cancel){
    if(!contact.active)return;
    if(!cancel && (point.x!=panel.pointer.x || point.y!=panel.pointer.y))moveContact(point);
    auto t=contact;
    contact={};panel.pressed=0;fluid.letGo();fluid.hold=0;
    if(t.panning && !cancel)panel.pan(true);
    overlayDirty=true;app.wake();
    if(cancel || t.waiting || t.panning || !alive || popping || layer==Panel::none)return;
    // A tap on an animating sheet still belongs to the row that received it.
    int id=t.initial && distanceInPoints(point,t.start,panel.scale)<4.f?t.initial:t.target;
    if(id)click(id);
}
void Window::dwellContact(ULONGLONG now,float dt){
    auto& t=contact;
    if(!t.active || !panel.tracking || t.waiting || t.panning)return;
    if(GetCapture()!=panel.h){panel.cancelTouch();return;}
    if(sheet.maxScroll>0 && (t.held || now>=t.since+180)){
        float y=(panel.pointer.y-panel.bounds.top)/panel.scale;
        float rate=y<sheet.visibleTop+18?y-sheet.visibleTop-18:y>sheet.visibleBottom-18?y-sheet.visibleBottom+18:0;
        float next=std::clamp(fluid.targetScroll+std::clamp(rate*9,-390.f,390.f)*dt,0.f,sheet.maxScroll);
        if(next!=fluid.targetScroll || std::abs(fluid.scroll.v)>1){
            fluid.targetScroll=next;moveContact(panel.pointer);t.rowSince=now;return;
        }
    }
    // A short rest on a disclosure continues the same press into the child.
    // Never activate leaves, text fields, or destructive choices on a timer.
    if(!t.target || !isBranch(sheet,t.target) || now<t.rowSince+440 || form.ink<.96f)return;
    auto point=panel.pointer;
    auto before=layer;
    int branch=t.target;
    panel.cancelTouch();
    action(branch);
    if(alive && layer!=before && !parents.empty() && !sheetEdit && !sheet.prompt)
        beginContact(0,point,true);
}
void Window::drawContact(Canvas& c){
    // Use the pristine DIB like a texture. A full-size sheet is rasterized
    // once, including its type. Drag frames only rescale this local texture.
    const auto& m=fluid;
    if(!c.rt || !c.pixels || panel.rest.empty())return;
    if(!m.tracking && std::abs(m.pullX.x)+std::abs(m.pullY.x)+std::abs(m.light.x)+
       std::abs(m.pressure.x)+std::abs(m.dx.x)+std::abs(m.dy.x)<.001f){
        fluid.seeded=false;return;
    }
    if(!panel.plate){
        auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
            c.scale*96,c.scale*96);
        if(FAILED(c.rt->CreateBitmap({c.w,c.h},panel.rest.data(),c.w*4,props,&panel.plate)))return;
    }
    if(!c.begin(c.w,c.h,c.scale,true)){panel.plate.Reset();return;}
    auto destination=form.map(box(0,0,c.w/c.scale,c.h/c.scale));
    c.rt->DrawBitmap(panel.plate.Get(),destination,1.f,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    float alpha=std::clamp(m.light.x,0.f,1.f);
    if(alpha>.001f){
        float x=m.centerX.x,y=m.centerY.x;
        float hw=std::min(m.halfW.x,sheet.w*.5f-5),hh=m.halfH.x;
        FRect area{std::max(x-hw,sheet.area.left+5),std::max(y-hh,sheet.visibleTop),
                    std::min(x+hw,sheet.area.right-5),std::min(y+hh,sheet.visibleBottom)};
        if(height(area)>2 && width(area)>2){
            auto target=form.map(area);
            float corner=std::min({23.f,height(target)*.487f,width(target)*.49f});
            if(colors.contrast)c.outline(target,colors.focus,corner,2.f,alpha);
            else c.rect(target,0xffffff,corner,.158f*alpha);
        }
    }
    if(!c.end())panel.invalidate();
}
} // namespace glass
