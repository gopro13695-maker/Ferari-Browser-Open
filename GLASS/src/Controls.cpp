#include "Browser.h"
#include <cmath>

namespace glass {
using namespace ui;
namespace {
const Row* findLens(const Sheet& s,int id){
    auto it=std::find_if(s.rows.begin(),s.rows.end(),[&](const Row& row){return row.command==id;});
    return it==s.rows.end()?nullptr:&*it;
}
Pt normalized(const Window& win,const Row& row,POINT point){
    auto track=row.style==Style::slider?win.sheet.sliderTrack():win.sheet.switchTrack(row);
    auto r=win.form.map(track);
    float span=std::max(1.f,width(r));
    return {((point.x-win.panelScreen.left)/win.panel.scale-midX(r))/span,
            ((point.y-win.panelScreen.top)/win.panel.scale-midY(r))/span};
}
}
void Window::syncLenses(bool reset){
    if(reset)lenses.clear();
    for(auto& row:sheet.rows){
        if(row.style!=Style::toggle && row.style!=Style::slider)continue;
        bool toggle=row.style==Style::toggle;
        auto [it,created]=lenses.try_emplace(row.command,toggle?controls::Kind::Switch:controls::Kind::Slider);
        auto& control=it->second;
        float value=toggle?float(row.checked):row.value*.01f;
        bool changed=toggle?control.selection!=int(row.checked):std::abs(control.slider-value)>.0051f;
        if(!control.held && (created || changed))control.change(value,!created && animation);
        if(created || !animation)control.advance(0,true);
        row.lens=control.pose();
    }
}
void Window::animateLenses(float dt){
    for(auto& row:sheet.rows){
        auto it=lenses.find(row.command);
        if(it==lenses.end())continue;
        auto& control=it->second;
        bool moving=control.advance(dt,!animation);
        auto pose=control.pose();
        if(!(pose==row.lens)){
            row.lens=pose;
            panel.invalidate();overlayDirty=true;
        }
        // Taps have a deliberate pickup interval before the thumb moves.
        if(moving)app.wake();
    }
}
bool Window::grabLens(int id,POINT point){
    if(layer==Panel::none || popping || fluid.closing || !sheet.preferences || !lenses.contains(id))return false;
    auto row=findLens(sheet,id);
    if(!row || !row->enabled || form.axisX<=.1f)return false;
    auto p=normalized(*this,*row,point);
    bool toggle=row->style==Style::toggle;
    // The label retains normal tap and vertical scroll semantics.
    if(toggle && std::abs(p.x)>.65f)return false;
    if(!toggle && std::abs(p.y)>.080f)return false;
    panel.cancelTouch();
    SetCapture(panel.h);
    if(GetCapture()!=panel.h)return false;
    panel.focus=0;panel.keyboard=panelKeyboard=false;
    panel.tracking=true;activeLens=id;
    panel.dragStart=panel.pointer=point;panel.pressedAt=GetTickCount64();panel.pressed=id;
    fluid.targetScroll=sheet.scroll;fluid.scroll.reset(sheet.scroll);
    auto& control=lenses.at(id);
    control.press(p.x,p.y,toggle?.033f:.009f);
    if(!toggle)slideTo=int(std::lround(100*control.slider));
    overlayDirty=true;app.wake();
    return true;
}
void Window::moveLens(POINT point){
    if(!activeLens || !lenses.contains(activeLens))return;
    auto row=findLens(sheet,activeLens);
    if(!row)return;
    panel.pointer=point;
    auto p=normalized(*this,*row,point);
    auto& control=lenses.at(activeLens);
    control.move(p.x,p.y);
    if(row->style==Style::slider)slideTo=int(std::lround(100*control.slider));
    app.wake();
}
void Window::releaseLens(POINT point,bool cancel){
    int id=activeLens;
    if(!cancel && (point.x!=panel.pointer.x || point.y!=panel.pointer.y))moveLens(point);
    activeLens=panel.pressed=0;
    auto it=lenses.find(id);
    if(it==lenses.end())return;
    const auto* row=findLens(sheet,id);
    auto& control=it->second;
    if(!row || !row->enabled || !alive || layer==Panel::none)cancel=true;
    if(control.kind==controls::Kind::Switch && row && std::abs(normalized(*this,*row,point).y)>.72f)
        cancel=true;
    control.release(cancel);
    if(control.kind==controls::Kind::Slider)slideTo=int(std::lround(100*control.slider));
    else if(!cancel && control.selection!=int(row->checked))click(id);
    overlayDirty=true;app.wake();
}
} // namespace glass
