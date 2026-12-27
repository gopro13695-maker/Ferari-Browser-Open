#include "Browser.h"
#include <dwmapi.h>
#include <commctrl.h>
#include <windowsx.h>
#include <cmath>

namespace glass {
using namespace ui;
namespace {
constexpr UINT paintMessage=WM_APP+22;
constexpr int HomeAction=821,LiveStatus=822,HomeSettings=823;
COLORREF color(Color v){return RGB(v>>16,(v>>8)&255,v&255);}
bool anyFull(const Window& w){return w.winFullscreen || w.pageFullscreen;}
}
bool Window::create(Session savedTabs){
    WNDCLASSEX wc{sizeof(wc)};
    wc.hInstance=app.instance;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hIcon=LoadIcon(app.instance,MAKEINTRESOURCE(1));wc.hIconSm=wc.hIcon;
    wc.lpfnWndProc=proc;wc.lpszClassName=L"Glass.Browser";
    RegisterClassEx(&wc);
    auto sys=GetDpiForSystem();
    RECT work{};SystemParametersInfo(SPI_GETWORKAREA,0,&work,0);
    int w=std::min(MulDiv(1240,sys,96),int(work.right-work.left-32));
    int ht=std::min(MulDiv(826,sys,96),int(work.bottom-work.top-32));
    int cascade=int((app.windows.size()-1)%5)*18;
    h=CreateWindowEx(0,wc.lpszClassName,L"Ferari",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
        work.left+std::max(0,(int(work.right-work.left)-w)/2+cascade),
        work.top+std::max(0,(int(work.bottom-work.top)-ht)/2+cascade),w,ht,
        nullptr,nullptr,app.instance,this);
    if(!h)return false;
    if(!app.probe && !app.temporary && !privateMode)
        SetProp(h,(L"GLASS.Local."+app.accounts.active).c_str(),reinterpret_cast<HANDLE>(1));
    homeAction=CreateWindow(L"BUTTON",L"Введите адрес или запрос",WS_CHILD|BS_OWNERDRAW|WS_TABSTOP,
        0,0,1,1,h,(HMENU)(INT_PTR)HomeAction,app.instance,nullptr);
    homeSettings=CreateWindow(L"BUTTON",L"Настройки",WS_CHILD|BS_OWNERDRAW|WS_TABSTOP,
        0,0,1,1,h,(HMENU)(INT_PTR)HomeSettings,app.instance,nullptr);
    status=CreateWindow(L"STATIC",L"",WS_CHILD|SS_OWNERDRAW,0,0,1,1,h,(HMENU)(INT_PTR)LiveStatus,app.instance,nullptr);
    if(!dock.create(h,false) || !panel.create(h,true) ||
       !address.create(dock.h,Edit) || !filter.create(panel.h,PanelEdit))return false;
    for(auto* bar:{&dock,&panel}) {
        bar->dragged=[this]{app.wake();};
        bar->invoke=[this](int cmd,bool held){click(cmd,held);};
    }
    // Menu capture lives on the stable popup, never on a row HWND that
    // may disappear during scroll or while a submenu unfolds.
    dock.longPress=[this](int id,POINT pt){holdDock(id,pt);};
    panel.touch=[this](int id,POINT pt){return grabLens(id,pt) || beginContact(id,pt);};
    panel.motion=[this](POINT pt){if(activeLens)moveLens(pt);else moveContact(pt);};
    panel.lifted=[this](POINT pt,bool cancel){if(activeLens)releaseLens(pt,cancel);else endContact(pt,cancel);};
    dock.wheel=[this](int amount){shift(amount<0?1:-1);};
    panel.pan=[this](bool release){
        auto now=std::chrono::steady_clock::now();
        float delta=std::chrono::duration<float>(now-panAt).count();
        float position=std::clamp(panStart+(panel.dragStart.y-panel.pointer.y)/panel.scale,0.f,sheet.maxScroll);
        if(delta>.001f){
            auto speed=std::clamp((position-panLast)/delta,-2400.f,2400.f);
            panVelocity=delta>.090f?0:panVelocity*.55f+speed*.45f;
            panAt=now;panLast=position;
        }
        fluid.targetScroll=std::clamp(position+(animation && release?panVelocity*.15f:0),0.f,sheet.maxScroll);
        if(!animation){sheet.scroll=fluid.targetScroll;fluid.scroll.reset(sheet.scroll);}
        overlayDirty=true;app.wake();
    };
    panel.dragged=[this]{
        if(sheet.maxScroll>0 && !sheet.prompt && !sheet.gallery && !panel.panning){
            auto dy=std::abs(panel.pointer.y-panel.dragStart.y),dx=std::abs(panel.pointer.x-panel.dragStart.x);
            if(dy>9*panel.scale && dy>1.3f*dx){
                panStart=panLast=sheet.scroll;panVelocity=0;panAt=std::chrono::steady_clock::now();
                SetCapture(panel.h);
                panel.panning=GetCapture()==panel.h;
                if(panel.panning)panel.pan(false);
            }
        }
        app.wake();
    };
    dock.changed=[this]{
        if(dock.pressed && animation && dock.pressedAt!=physics.started)
            physics.step(dock.pressed,dock.pressedAt,0,0,false,editing,.005f,false);
        barDirty=true;app.wake();
    };
    panel.changed=[this]{
        if(panel.pressed && !lenses.contains(panel.pressed)){
            float x=(panel.pointer.x-panel.bounds.left)/panel.scale;
            float y=(panel.pointer.y-panel.bounds.top)/panel.scale;
            fluid.point(x,y,panel.pressed,panel.pressedAt,panel.pressure);
        }
        overlayDirty=true;app.wake();
    };
    panel.drag=[this](int from,int to){
        if(layer==Panel::list && tabs.reorder(from-FirstItem,to-FirstItem)){
            app.mark();updatePanel();repaint();
        }
    };
    panel.wheel=[this](int delta){
        fluid.targetScroll=std::clamp(fluid.targetScroll-delta*.48f,0.f,sheet.maxScroll);
        if(!animation){sheet.scroll=fluid.targetScroll;fluid.scroll.reset(sheet.scroll);}
        overlayDirty=true;app.wake();
    };
    panel.activated=[this](bool on){
        if(!on)later([](Window& w){
            auto focus=GetForegroundWindow();
            if(w.layer!=Panel::none && (focus==w.h || focus==w.dock.h) && !w.inCommand)
                w.hide(false);
        });
    };
    address.lost=[this]{later([](Window& w){
        if(w.editing && GetFocus()!=w.address.field && !w.inCommand && GetForegroundWindow()!=w.address.window)
            w.dismissEdit(false);
    });};
    filter.onChange=[this]{
        if(refreshing)return;
        if(layer==Panel::history || layer==Panel::bookmarks){sheet.scroll=0;updatePanel();}
        if(layer==Panel::find){findText.clear();stopFind();}
    };
    if(!helly.create(*this))helly.destroy();
    if(savedTabs.urls.empty())tabs.add();
    for(size_t i=0;i<savedTabs.urls.size();++i){
        auto id=tabs.add(savedTabs.urls[i],false);
        if(savedTabs.groups.contains(i))tabs.find(id)->group=savedTabs.groups.at(i);
    }
    tabs.selected=std::min(savedTabs.selected,tabs.items.size()-1);
    shown=true;
    refreshTheme();
    if(app.background())SetWindowPos(h,HWND_BOTTOM,-24000,-800,0,0,SWP_SHOWWINDOW|SWP_NOSIZE|SWP_NOACTIVATE);
    else ShowWindow(h,SW_SHOW);
    UpdateWindow(h);
    select(tabs.active()->id);
    draw();
    return true;
}
bool Window::owns(HWND target)const {
    if(!target)return false;
    if(helly.owns(target))return true;
    auto top=GetAncestor(target,GA_ROOT);
    for(auto& item:parents)if(item->surface.h==top)return true;
    return top==h || top==dock.h || top==address.window || top==panel.h || top==filter.window;
}
void Window::later(std::function<void(Window&)> job){
    auto weak=weak_from_this();
    app.post([weak,job=std::move(job)]{if(auto w=weak.lock();w && w->alive)job(*w);});
}
void Window::report(const char* test,Id id){if(app.probe)app.probe->event(test,*this,id);}
void Window::requestClose(){
    if(!alive || closing)return;
    if(std::any_of(downloads.begin(),downloads.end(),[](auto& d){return d->active();})){
        promptUser(Prompt::closeWindow);return;
    }
    closing=true;
    later([](auto& self){self.app.close(self);});
}
void Window::destroy(){
    if(!alive)return;
    alive=false;
    helly.destroy();
    for(auto& d:deferred)d->settle();
    for(auto& item:downloads)if(item->active())stopDownload(item);
    downloads.clear();
    for(auto& [id,v]:views)v.close();
    views.clear();
    parents.clear();filter.destroy();address.destroy();panel.destroy();dock.destroy();
    if(h){
        if(!app.probe && !app.temporary && !privateMode)RemoveProp(h,(L"GLASS.Local."+app.accounts.active).c_str());
        DestroyWindow(h);
    }
    h=nullptr;
    profile.reset();
}
void Window::refreshTheme(){
    dpi=GetDpiForWindow(h)/96.f;
    textFactor=textScale();
    animation=motion(app.data.settings);
    colors=Palette::get(app.data.settings,privateMode);
    BOOL dark=colors.dark;
    if(auto icon=LoadIcon(app.instance,MAKEINTRESOURCE(dark?2:1))){SendMessage(h,WM_SETICON,ICON_BIG,(LPARAM)icon);SendMessage(h,WM_SETICON,ICON_SMALL,(LPARAM)icon);}
    DwmSetWindowAttribute(h,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    auto caption=colors.contrast?DWMWA_COLOR_DEFAULT:color(colors.base);
    DwmSetWindowAttribute(h,DWMWA_CAPTION_COLOR,&caption,sizeof(caption));
    if(layer!=Panel::none)updatePanel();
    helly.refresh();
    for(auto& entry:parents)entry->surface.invalidate();
    layout();
}
void Window::layout(bool fullRedraw){
    if(!alive || !shown || !h || !tabs.active())return;
    if(IsIconic(h)){
        for(auto& m:parents)m->surface.hide();
        dock.hide();panel.hide();address.hide();filter.hide();editing=false;helly.hideNative();
        if(auto v=current())v->page.show(false,{});
        return;
    }
    GetClientRect(h,&client);
    if(!client.right || !client.bottom)return;
    POINT pos{};ClientToScreen(h,&pos);
    // Helly overlays the entire browser canvas; the start page and dock
    // have the same center and dimensions in open/closed states.
    float cw=client.right/dpi,ch=client.bottom/dpi;
    // The central dock is window-relative, not content-relative. Helly must
    // never change its scale or center.
    const float windowWidth=cw;
    float fit=std::min((windowWidth-8)/Compact::total,(ch-100)/Compact::high);
    float unit=textFactor>1.f?1.f:app.data.settings.toolbar/48.f;
    dockFactor=std::max(.35f,std::min(fit,textFactor*unit));
    panelFactor=unit;
    const float bottom=2*Compact::inset(ch);
    dockScreen=pixel(box((windowWidth-Compact::total*dockFactor)/2,ch-bottom-60*dockFactor,
        Compact::total*dockFactor,Compact::high*dockFactor),dpi);
    OffsetRect(&dockScreen,pos.x,pos.y);
    if(!parents.empty())placeParents();
    content=client;
    bool banner=!pageFullscreen && !notice.empty();
    int barHeight=std::lround(42*dpi*textFactor);
    if(banner)content.top=barHeight;
    SetWindowPos(status,HWND_TOP,0,0,content.right,barHeight,SWP_NOACTIVATE|(banner?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
    auto& t=*tabs.active();
    auto page=current();
    bool visible=page && page->page.controller && !t.failed && (!t.url.empty() || !t.pending.empty() || page->popup);
    if(visible && !testTexture && homeCanvas.buffer)homeCanvas.release();
    // The document continues behind Helly; the dock remains centered.
    // The pane yields its bottom edge on compact windows if necessary.
    if(page)page->page.show(visible,content);
    if(page && page->page.controller)page->page.controller->NotifyParentWindowPositionChanged();
    float center=std::max(100.f,(ch-85*dockFactor)*.47f);
    layoutStart(!visible && !t.loading && !t.failed && t.url.empty() && !privateMode);
    bool home=!visible && !t.loading && !t.failed && t.url.empty();
    auto gear=pixel(box(onStart && !tiles.empty()?cw-startContentX-37:cw-61,
        onStart && !tiles.empty()?startY+17*textFactor-20:18,40,40),dpi);
    SetWindowPos(homeSettings,HWND_TOP,gear.left,gear.top,gear.right-gear.left,gear.bottom-gear.top,SWP_NOACTIVATE|
        (home?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
    float bw=std::min(cw-30,(onStart?134:320)*textFactor),bh=(onStart?40:46)*textFactor;
    auto r=pixel(box((cw-bw)*.5f,onStart?editTop:center+22*textFactor,bw,bh),dpi);
    SetWindowPos(homeAction,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|
        (!visible && !t.loading?SWP_SHOWWINDOW:SWP_HIDEWINDOW));
    SetWindowText(homeAction,t.failed?L"Повторить":onStart?L"Изменить":L"Введите адрес или запрос");
    helly.place(client);
    updateTitle();
    repaint(fullRedraw);
}
void Window::updateTitle(){
    if(!alive || !h || !tabs.active())return;
    auto& t=*tabs.active();
    Str label=privateMode?L"Ferari  ·  Частный доступ":L"Ferari";
    if(!privateMode && (app.accounts.active!=L"main" || app.accounts.name!=L"Личный"))
        label+=L"  ·  "+app.accounts.name;
    if(!t.url.empty() || !t.pending.empty()){
        auto domain=parse(t.url.empty()?t.pending:t.url);
        if(domain && !privateMode)label=domain->host+domain->port+L"  —  "+label;
    }
    if(t.loading)label+=L"  ·  Загрузка";
    if(t.failed)label+=L"  ·  Ошибка";
    SetWindowText(h,label.c_str());
}
void Window::paint(HDC dc) {
    if(!shown || !tabs.active() || !client.right)return;
    if(!testTexture && current() && current()->page.visible)return;
    auto t=tabs.active();
    if(!homeCanvas.begin(client.right,client.bottom,dpi))return;
    auto& c=homeCanvas;
    c.rt->Clear(D2D1::ColorF(colors.base));
    // Helly overlays the entire browser canvas; the start page and dock
    // have the same center and dimensions in open/closed states.
    float cw=client.right/dpi,ch=client.bottom/dpi;
    float center=std::max(100.f,(ch-85*dockFactor)*.47f);
    if(t->failed) {
        c.symbol(Icon::warn,cw/2,center-78*textFactor,colors.glassIcon(),42*textFactor);
        c.text(t->crashed?L"Вкладка остановлена":L"Не удалось открыть страницу",
            box(12,center-53*textFactor,cw-24,35*textFactor),22*textFactor,colors.ink,600,1);
        c.text(t->message,box(24,center-18*textFactor,cw-48,38*textFactor),14*textFactor,colors.muted,450,1,true);
    }else if(onStart)drawStart(c);
    else if(!t->loading && t->url.empty()) {
        c.symbol(Icon::hand,cw/2,center-62*textFactor,colors.glassIcon(),49*textFactor);
        c.text(L"Частный доступ",box(0,center-15*textFactor,cw,37*textFactor),
                23*textFactor,colors.ink,600,1);
    }else if(t->loading && !web()){
        c.text(L"Загрузка…",box(0,center-28,cw,56),17*textFactor,colors.muted,500,1);
    }
    if(testTexture){
        for(float x=-128;x<cw+128;x+=64){
            c.rect(box(x+testPhase,ch-160,32,160),0x184b69);
            c.rect(box(x+testPhase+32,ch-160,32,160),0xf3fbfc);
        }
    }
    if(c.end())c.blit(dc,0,0,client.right,client.bottom,0,0);
}
void Window::repaint(bool all) {
    if(!alive || !h || !shown)return;
    app.wake();
    if(all) {
        InvalidateRect(h,nullptr,FALSE);InvalidateRect(status,nullptr,FALSE);
        InvalidateRect(homeAction,nullptr,FALSE);
        InvalidateRect(homeSettings,nullptr,FALSE);
    }
    if(!invalidate){invalidate=true;PostMessage(h,paintMessage,0,0);}
}
void Window::draw(bool bar,bool overlay){
    if(!alive || !h || !shown || painting || IsIconic(h) || !tabs.active())return;
    if(!IsWindowVisible(h)){dock.hide();panel.hide();address.hide();filter.hide();helly.hideNative();return;}
    painting=true;
    if(bar && overlay)invalidate=false;
    const bool showOverlay=layer!=Panel::none || fluid.visible;
    const bool fused=form.junction>.001f;
    if(showOverlay && overlay)preparePanel();
    else if(!showOverlay)form={};
    if(pageFullscreen && layer==Panel::none){
        barDirty=false;
        if(dock.visible)dock.hide();
    }else if(bar || (overlay && (fused || form.junction>.001f))){barDirty=false;drawBar();}
    if(overlay){overlayDirty=false;if(showOverlay)drawPanel();}
    if((layer!=Panel::none && helly.launcher.visible) || (layer==Panel::none && !helly.launcher.visible && !helly.open && helly.slide==0))helly.drawLauncher();
    painting=false;
}
void Window::drawBar(){
    using D=Compact;
    auto& t=*tabs.active();
    auto palette=colors;
    DockState s;
    auto u=parse(t.loading && !t.pending.empty()?t.pending:t.url);
    s.text=u?u->host+u->port:L"";
    s.secure=u && u->scheme==L"https";
    s.failed=t.failed;s.canBack=t.canBack;
    s.loading=t.loading;s.home=!u && !t.failed && !t.loading;s.editing=editing;
    s.isPrivate=privateMode;s.focused=dock.focus;s.pressed=dock.pressed;
    s.fontScale=std::max(1.f,textFactor/std::max(1.f,dockFactor));
    s.pulled=physics.piece;s.lift=physics.touch.x;s.pullX=physics.x.x;s.pullY=physics.y.x;
    if(form.junction>0 && s.pulled==fluid.origin) {
        float weight=std::max(0.f,1.f-1.6f*form.junction);
        s.lift*=weight;s.pullX*=weight;s.pullY*=weight;
    }
    s.compact=s.home?0:physics.compact.x;s.editAmount=physics.edit.x;
    if(s.pulled) {
        s.grabX=(dock.dragStart.x-dockScreen.left)/(dpi*dockFactor);
        s.grabY=(dock.dragStart.y-dockScreen.top)/(dpi*dockFactor);
    }
    auto shape=geometry(s);
    std::vector<std::pair<FRect,float>> masks;
    auto lens=[&](FRect mask){masks.emplace_back(pad(mask,.35f),height(mask)*.5f-.35f);};
    if(shape.iconAlpha>.01f){lens(shape.back);lens(shape.tabs);}
    lens(shape.field);
    auto v=current();
    if(t.loading)s.progress=v?.12f+.8f*(1.f-std::exp(-float(GetTickCount64()-v->progressTime)/1900.f)):.12f;
    if(t.loading && !typedQuery.empty() && editingTab==t.id){s.text=typedQuery;s.search=true;}
    const bool cache=!s.editing && s.editAmount==0 && s.compact==0 && !palette.contrast && animation;
    auto key=s;
    if(cache){
        key.pressed=key.pulled=0;key.lift=key.pullX=key.pullY=key.grabX=key.grabY=0;
    }
    if(!dock.begin(dockScreen,dpi*dockFactor,palette.mode,masks,cache,key==restDock && colors==dockPalette))return;
    dock.optics=[s,palette,amount=form.junction,origin=fluid.origin,home=s.home && palette.dark,cache](Canvas& c){
        refractControl(c,s,palette.mode,cache);
        if(amount>.001f)healDock(c,s,amount,origin,palette,home);
    };
    if(!dock.reused){restDock=key;dockPalette=colors;drawDock(dock.canvas,palette,key);}
    std::vector<Button> buttons{{Back,D::back,L"Назад",t.canBack}};
    if(s.compact>.55f && !editing){
        buttons={{Address,shape.field,L"Развернуть · "+s.text}};
    }else if(!editing){
        buttons.push_back({PageButton,D::left,s.home?L"Поиск. Удерживайте для меню":L"Меню страницы"});
        buttons.push_back({Address,D::center,s.home?L"Адрес или поиск":(t.loading?L"Загрузка · ":L"Адрес · ")+t.url});
        buttons.push_back({Refresh,D::right,s.home?L"Голосовой ввод Windows":t.loading?L"Остановить загрузку":L"Обновить"});
        buttons.push_back({ShowTabs,D::tabs,(privateMode?L"Частные вкладки · ":L"Вкладки · ")+std::to_wstring(tabs.items.size())});
    }else {
        buttons.clear();
        buttons.push_back({Address,{shape.field.left,shape.field.top,shape.field.right-40,shape.field.bottom},L"Ввод адреса"});
        buttons.push_back({Escape,box(shape.field.right-40,shape.field.top,40,height(shape.field)),L"Отменить ввод"});
    }
    dock.present(buttons);
    if(editing){
        address.fade(animation?std::clamp(s.editAmount*2.f,0.f,1.f):1.f);
        auto edit=shape.field;edit.left+=40;edit.right-=40;edit.top+=8;edit.bottom-=8;
        RECT r=pixel(edit,dock.scale);OffsetRect(&r,dockScreen.left,dockScreen.top);
        address.reposition(r,15.8f*dock.scale,colors.editFace(),colors.glassInk());
    }
}
void Window::toast(Str value,int duration){
    notice=std::move(value);notifyUntil=GetTickCount64()+duration;
    SetWindowText(status,notice.c_str());
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE,status,OBJID_CLIENT,CHILDID_SELF);
    layout();
}
void Window::tick(ULONGLONG now){
    if(!alive)return;
    helly.tick(now);
    idleMemory(now);
    if(slideTo>=0){setTransparency(slideTo);slideTo=-1;}
    if(dirtyPanel && layer==Panel::downloads)updatePanel();
    if(!notice.empty() && now>=notifyUntil){notice.clear();layout();}
    auto copy=deferred;
    for(auto& task:copy)if(task && !task->done && now>task->deadline)task->settle();
    std::erase_if(deferred,[](auto& d){return d->done;});
    if(IsIconic(h) || !IsWindowVisible(h))return;
    auto clock=std::chrono::steady_clock::now();
    float dt=std::clamp(std::chrono::duration<float>(clock-frameAt).count(),.001f,.034f);
    frameAt=clock;
    if(app.probe)dt=app.probe->animationStep(dt);
    POINT cursor=dock.pointer;
    barDirty|=physics.step(dock.pressed,dock.pressedAt,(cursor.x-dock.dragStart.x)/dock.scale,
         (cursor.y-dock.dragStart.y)/dock.scale,condensed && !editing && !pageFullscreen && layer==Panel::none,editing,dt,!animation);
    if(fluid.visible){
        if(contact.active)dwellContact(app.probe?app.probe->contactTime():now,dt);
        if(!lenses.empty())animateLenses(dt);
        auto x=(panel.pointer.x-panelScreen.left)/panel.scale,y=(panel.pointer.y-panelScreen.top)/panel.scale;
        overlayDirty|=fluid.step(dt,lenses.contains(panel.pressed)?0:panel.pressed,x,y,sheet.maxScroll,!animation || sheet.prompt);
        sheet.scroll=std::clamp(fluid.scroll.x,0.f,sheet.maxScroll);
        if(!fluid.visible){
            if(popping){restoreParent();return;}
            panel.hide();form={};barDirty=true;
        }
    }
    if(now>=observeAt && !observing && !app.background() && !editing && !pageFullscreen &&
        !dock.pressed && !overlayDirty &&
        !IsIconic(h) && layer==Panel::none && web() && owns(GetForegroundWindow())) {
        observeAt=now+84;observeScroll();
    }
    if(tabs.active() && tabs.active()->loading && now-lastPulse>90){
        lastPulse=now;barDirty=true;
    }
    if(barDirty || overlayDirty){
        app.wake();
        if(!invalidate)draw(barDirty,overlayDirty);
    }
}
void Window::focusPage(){
    if(!alive || app.background())return;
    if(auto v=current();v && v->page.controller && !tabs.active()->failed)v->page.focus();
    else SetFocus(h);
}
void Window::focusAddress(bool selectAll){
    expand();
    if(pageFullscreen)leavePageFull();
    if(layer!=Panel::none)hide(false);
    if(editing && address.visible()) {
        SetFocus(address.field);if(selectAll)SendMessage(address.field,EM_SETSEL,0,-1);return;
    }
    editing=true;editingTab=tabs.active()->id;dock.focus=0;
    if(!animation)physics.edit.reset(1.f);
    draw();
    auto r=address.placed;
    if(IsRectEmpty(&r)){r=pixel(Compact::edit,dock.scale);OffsetRect(&r,dockScreen.left,dockScreen.top);}
    address.show(r,15.8f*dock.scale,tabs.active()->url,L"Запрос или сайт",
        colors.editFace(),colors.glassInk(),selectAll);
    report("focus-address",editingTab);
}
void Window::dismissEdit(bool focus){
    if(!editing)return;
    editing=false;address.hide();addressError=false;
    if(focus)focusPage();
    repaint();
}
void Window::submit(){
    if(!editing || !isActive(editingTab))return;
    auto input=resolve(address.text(),app.data.settings.search);
    if(input.kind==Kind::empty){dismissEdit(true);return;}
    if(input.kind==Kind::rejected){
        toast(L"Этот адрес не поддерживается. Используйте http или https.");
        SendMessage(address.field,EM_SETSEL,0,-1);return;
    }
    typedQuery=input.kind==Kind::search?cleanLabel(address.text(),96):Str{};
    dismissEdit(false);
    navigate(editingTab,input.target);
}
void Window::setFull(bool window,bool page){
    bool before=anyFull(*this);
    winFullscreen=window;pageFullscreen=page;
    if(page){
        // HTML fullscreen owns the entire viewport. F11 only changes window bounds.
        if(layer!=Panel::none)hide(false);
        dismissEdit(false);
        dock.hide();panel.hide();helly.hideNative();fluid.hide(true);form={};
        notice.clear();
    }
    if(!page){observeAt=0;holdExpandedUntil=0;}
    if(anyFull(*this) && !before) {
        GetWindowPlacement(h,&saved);savedStyle=GetWindowLongPtr(h,GWL_STYLE);
        MONITORINFO mi{sizeof(mi)};GetMonitorInfo(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi);
        auto r=mi.rcMonitor;
        if(app.background())OffsetRect(&r,-24000-r.left,-800-r.top);
        SetWindowLongPtr(h,GWL_STYLE,savedStyle&~WS_OVERLAPPEDWINDOW);
        SetWindowPos(h,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_FRAMECHANGED|SWP_NOZORDER|SWP_NOACTIVATE);
    }else if(!anyFull(*this) && before) {
        SetWindowLongPtr(h,GWL_STYLE,savedStyle);
        SetWindowPlacement(h,&saved);
        SetWindowPos(h,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOSIZE|SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    }
    layout();
}
void Window::leavePageFull(){
    if(!pageFullscreen)return;
    setFull(winFullscreen,false);
    if(auto w=web())w->ExecuteScript(L"if(document.fullscreenElement) document.exitFullscreen().catch(()=>{});",nullptr);
}
LRESULT CALLBACK Window::proc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp) {
    if(m==WM_NCCREATE) {
        auto self=(Window*)((CREATESTRUCT*)lp)->lpCreateParams;
        self->h=hwnd;SetWindowLongPtr(hwnd,GWLP_USERDATA,(LONG_PTR)self);
    }
    auto w=(Window*)GetWindowLongPtr(hwnd,GWLP_USERDATA);
    if(!w || !w->alive)return DefWindowProc(hwnd,m,wp,lp);
    switch(m) {
    case WM_SHOWWINDOW:
        if(!wp && w->shown){w->dock.hide();w->panel.hide();w->address.hide();w->filter.hide();w->helly.hideNative();}
        else if(wp && w->shown)w->repaint(true);
        break;
    case WM_GETMINMAXINFO:{
        auto mm=(MINMAXINFO*)lp;auto dp=GetDpiForWindow(hwnd);
        RECT r{0,0,MulDiv((int)std::max(640.f,355*w->textFactor),dp,96),MulDiv((int)std::max(480.f,300*w->textFactor),dp,96)};
        AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,dp);
        mm->ptMinTrackSize={r.right-r.left,r.bottom-r.top};
        if(w->app.background())mm->ptMaxTrackSize={8192,8192};
        return 0;
    }
    case WM_DPICHANGED:{
        auto r=(RECT*)lp;w->dpi=HIWORD(wp)/96.f;
        SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        w->refreshTheme();return 0;}
    case WM_SETTINGCHANGE:case WM_THEMECHANGED:case WM_SYSCOLORCHANGE:
        if(w->shown)w->refreshTheme();break;
    case WM_SIZE:case WM_MOVE:
        if(w->shown){w->layout(m==WM_SIZE);if(w->inSize)w->draw();}return 0;
    case WM_ENTERSIZEMOVE:w->inSize=true;break;
    case WM_EXITSIZEMOVE:w->inSize=false;w->layout();break;
    case WM_ERASEBKGND:return TRUE;
    case WM_PAINT:{PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);w->paint(dc);EndPaint(hwnd,&ps);return 0;}
    case paintMessage:if(w->invalidate){w->invalidate=false;w->draw();}return 0;
    case WM_DRAWITEM:{
        auto item=(DRAWITEMSTRUCT*)lp;
        if(w->drawShortcut(*item))return TRUE;
        Canvas c;
        auto& p=w->colors;
        int a=item->rcItem.right,b=item->rcItem.bottom;
        if(!c.begin(a,b,w->dpi))return FALSE;
        auto r=box(0,0,a/w->dpi,b/w->dpi);
        c.rt->Clear(D2D1::ColorF(p.base));
        if(item->CtlID==HomeSettings||item->CtlID==HomeAction)w->startBackground(c,item->hwndItem);
        if(item->CtlID==HomeSettings){
            float cx=midX(r),cy=midY(r);
            c.circle(cx,cy,17,p.contrast?p.paper:(item->itemState&ODS_SELECTED)?brandCoral:p.dark?0x47474b:p.paper);
            c.circle(cx,cy,17,p.ink,.8f,.12f);
            c.symbol(Icon::gear,cx,cy,p.glassIcon(),20);
            if(item->itemState&ODS_FOCUS)c.circle(cx,cy,18,p.ink,1.3f);
        }else if(item->CtlID==HomeAction){
            auto failed=w->tabs.active() && w->tabs.active()->failed;
            if(w->onStart && !p.contrast){
                c.rect(pad(r,1.5f),(item->itemState&ODS_SELECTED)?p.wash:p.paper,height(r)/2-1.5f);
                c.outline(pad(r,2),p.ink,height(r)/2-2,.7f,.085f);
            }
            c.text(failed?L"Повторить":w->onStart?L"Изменить":L"Введите адрес или запрос",
                r,15*w->textFactor,failed?p.danger:w->onStart?p.accentInk():p.muted,600,1);
            if(item->itemState&ODS_FOCUS)c.outline(pad(r,2),p.ink,height(r)*.49f,1.25f);
        }else{
            c.text(w->notice,pad(r,5),14*w->textFactor,p.ink,550,1);
        }
        if(c.end())c.blit(item->hDC,0,0,a,b,0,0);return TRUE;
    }
    case WM_COMMAND:
        if(HIWORD(wp)==BN_CLICKED){
            int command=LOWORD(wp);
            if(command==HomeAction)w->click(w->tabs.active()->failed?Retry:w->onStart?Home:Address);
            else if(command==HomeSettings)w->click(SettingsPanel);
            else w->startCommand(command);
        }
        return 0;
    case WM_LBUTTONDOWN:w->hide(false);w->dismissEdit(true);break;
    case WM_APPCOMMAND:
        if(GET_APPCOMMAND_LPARAM(lp)==APPCOMMAND_BROWSER_BACKWARD){w->click(Back);return TRUE;}
        if(GET_APPCOMMAND_LPARAM(lp)==APPCOMMAND_BROWSER_FORWARD){w->click(Next);return TRUE;}break;
    case WM_XBUTTONUP:w->click(GET_XBUTTON_WPARAM(wp)==XBUTTON1?Back:Next);return TRUE;
    case WM_CLOSE:w->requestClose();return 0;
    case WM_QUERYENDSESSION:w->app.save(false);return TRUE;
    case WM_ENDSESSION:if(wp)w->app.exit();return 0;
    }
    return DefWindowProc(hwnd,m,wp,lp);
}
} // namespace glass
