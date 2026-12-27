#include "Floating.h"
#include <commctrl.h>
#include <windowsx.h>
#include <initguid.h>
#include <oleacc.h>
#include <cmath>

namespace glass::ui {
namespace {
constexpr UINT_PTR Hold=Floating::HoldTimer;
COLORREF colorref(Color c){return RGB(c>>16,(c>>8)&255,c&255);}
void registerWindow(const wchar_t* name,WNDPROC proc) {
    WNDCLASSEX wc{sizeof(wc)};
    wc.hInstance=GetModuleHandle(nullptr);
    wc.lpfnWndProc=proc;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.lpszClassName=name;
    RegisterClassEx(&wc);
}
void accessibleName(HWND hwnd,const Str& name) {
    Microsoft::WRL::ComPtr<IAccPropServices> props;
    if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&props))))
        props->SetHwndPropStr(hwnd,(DWORD)OBJID_CLIENT,CHILDID_SELF,PROPID_ACC_NAME,name.c_str());
}
}
bool Floating::create(HWND main,bool menu,bool shared) {
    sharedBacking=shared;
    owner=main;panel=menu;
    registerWindow(L"Glass.Floating",proc);
    h=CreateWindowEx(WS_EX_LAYERED|WS_EX_TOOLWINDOW,L"Glass.Floating",menu?L"Меню Ferari":L"Навигация Ferari",
        WS_POPUP|WS_CLIPCHILDREN,0,0,1,1,owner,nullptr,GetModuleHandle(nullptr),this);
    glass=shared || backing.create(owner);
    return h!=nullptr;
}
bool Floating::begin(RECT region,float s,Material& requested,const std::vector<std::pair<FRect,float>>& masks,
                     bool cache,bool reuse) {
    if(!h)return false;
    bounds=region;scale=s;
    if(!sharedBacking && requested==Material::glass){
        bool ready=false;
        if(glass && underlays.empty())ready=backing.place(region,masks,scale);
        else if(glass){
            RECT total=region;
            for(auto& [face,radius]:underlays){
                RECT rect{LONG(std::floor(face.left)),LONG(std::floor(face.top)),LONG(std::ceil(face.right)),LONG(std::ceil(face.bottom))};
                UnionRect(&total,&total,&rect);
            }
            std::vector<std::pair<FRect,float>> all;
            for(auto& [face,radius]:underlays)all.push_back({
                {face.left-total.left,face.top-total.top,face.right-total.left,face.bottom-total.top},radius});
            for(auto& [face,radius]:masks)all.push_back({
                {region.left-total.left+face.left*scale,region.top-total.top+face.top*scale,
                 region.left-total.left+face.right*scale,region.top-total.top+face.bottom*scale},radius*scale});
            ready=backing.place(total,all,1.f);
        }
        if(!ready)requested=Material::opaque;
    }
    if(requested!=Material::glass)backing.hide();
    const auto w=UINT(region.right-region.left),ht=UINT(region.bottom-region.top);
    if(canvas.w!=w || canvas.h!=ht || canvas.scale!=s || !canvas.rt || restMode!=requested){ink.Reset();plate.Reset();}
    captureRest=cache;
    reused=cache && reuse && restMode==requested && canvas.pixels && canvas.w==w && canvas.h==ht &&
        canvas.scale==s && rest.size()==size_t(w)*ht;
    if(reused){
        // The DIB already contains the last frame. Always resample from the
        // pristine raster, never from a previous deformation.
        GdiFlush();
        memcpy(canvas.pixels,rest.data(),rest.size()*sizeof(unsigned));
        return true;
    }
    restMode=requested;
    rest.clear();
    return canvas.begin(w,ht,scale,true);
}
int Floating::at(POINT point)const{
    for(auto& b:buttons)if(b.enabled && hit(b.rect,point.x/scale,point.y/scale))return b.id;
    return 0;
}
void Floating::select(int id,bool ring) {
    auto it=controls.find(id);
    if(it==controls.end() || !IsWindowEnabled(it->second))return;
    keyboard=ring;
    SetFocus(it->second);
    focus=ring?id:0;
    if(changed)changed();
}
void Floating::move(int direction) {
    if(buttons.empty())return;
    int index=direction>0?-1:0;
    for(int i=0;i<(int)buttons.size();i++)if(buttons[i].id==focus)index=i;
    int n=(int)buttons.size();
    for(int i=0;i<n;++i) {
        index=(index+direction+n)%n;
        if(buttons[index].enabled){select(buttons[index].id);return;}
    }
}
bool Floating::present(const std::vector<Button>& items,BYTE alpha) {
    opacity=alpha;
    if(!reused){
        if(!canvas.end())return false;
        if(captureRest && canvas.pixels){
            GdiFlush();
            rest.assign(canvas.pixels,canvas.pixels+size_t(canvas.w)*canvas.h);
        }
    }
    if(optics)optics(canvas);
    auto old=std::move(buttons);
    buttons=items;
    for(auto it=controls.begin();it!=controls.end();) {
        if(std::none_of(items.begin(),items.end(),[&](auto& b){return b.id==it->first;})) {
            if(focus==it->first)focus=0;
            DestroyWindow(it->second);
            it=controls.erase(it);
        } else ++it;
    }
    HDWP batch{};
    bool failedBatch=false;
    for(auto& b:items) {
        auto r=pixel(b.rect,scale);
        auto& control=controls[b.id];
        if(!control) {
            control=CreateWindowEx(0,L"BUTTON",b.name.c_str(),WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW|BS_NOTIFY,
                r.left,r.top,r.right-r.left,r.bottom-r.top,h,(HMENU)(INT_PTR)b.id,GetModuleHandle(nullptr),nullptr);
            if(control)SetWindowSubclass(control,child,1,reinterpret_cast<DWORD_PTR>(this));
        }else{
            auto prev=std::find_if(old.begin(),old.end(),[&](auto& candidate){return candidate.id==b.id;});
            if(prev==old.end() || b.name!=prev->name)SetWindowText(control,b.name.c_str());
            RECT before=prev==old.end()?RECT{}:pixel(prev->rect,priorScale);
            if(!EqualRect(&before,&r) && !failedBatch){
                if(!batch)batch=BeginDeferWindowPos((int)items.size());
                if(batch)batch=DeferWindowPos(batch,control,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
                    SWP_NOACTIVATE|SWP_NOZORDER|SWP_NOREDRAW|SWP_NOCOPYBITS);
                failedBatch=!batch;
            }
        }
        if(!!IsWindowEnabled(control)!=b.enabled)EnableWindow(control,b.enabled);
    }
    if(batch && !EndDeferWindowPos(batch))failedBatch=true;
    if(failedBatch)for(auto& b:items){
        auto r=pixel(b.rect,scale);
        SetWindowPos(controls[b.id],nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
    }
    priorScale=scale;
    POINT dest{bounds.left,bounds.top},src{};
    SIZE sz{bounds.right-bounds.left,bounds.bottom-bounds.top};
    BLENDFUNCTION blend{AC_SRC_OVER,0,alpha,AC_SRC_ALPHA};
    if(!UpdateLayeredWindow(h,nullptr,&dest,&sz,canvas.dc,&src,0,&blend,ULW_ALPHA))return false;
    if(!visible) {
        ShowWindow(h,SW_SHOWNOACTIVATE);
        visible=true;
    }
    if(underlays.empty() && backing.hwnd() && IsWindowVisible(backing.hwnd()) && GetWindow(h,GW_HWNDNEXT)!=backing.hwnd()) SetWindowPos(backing.hwnd(),h,0,0,0,0,
       SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER);
    return true;
}
void Floating::hide(){
    visible=false;backing.hide();
    invalidate();
    if(rest.capacity()>256*1024)std::vector<unsigned>().swap(rest);
    if(h)ShowWindow(h,SW_HIDE);
    reset();
}
void Floating::cancelTouch(){
    if(!tracking)return;
    tracking=false;
    if(lifted)lifted(pointer,true);
    if(GetCapture()==h)ReleaseCapture();
}
void Floating::reset(){
    cancelTouch();
    pressed=focus=0;keyboard=false;
    panning=false;
    if(h && GetCapture() && (GetCapture()==h || IsChild(h,GetCapture())))ReleaseCapture();
    if(h)KillTimer(h,Hold);
}
void Floating::destroy(){
    hide();
    if(h)DestroyWindow(h);
    controls.clear();h=nullptr;
}
LRESULT CALLBACK Floating::child(HWND control,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    auto f=reinterpret_cast<Floating*>(data);
    auto id=GetDlgCtrlID(control);
    switch(msg) {
    case WM_MOUSEMOVE:
        if(f->pressed==id && GetCapture()==control){
            POINT next{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            ClientToScreen(control,&next);
            if(next.x==f->pointer.x && next.y==f->pointer.y)return 0;
            f->pointer=next;
            if(std::abs(next.x-f->dragStart.x)+std::abs(next.y-f->dragStart.y)>6*f->scale)KillTimer(f->h,Hold);
            if(f->dragged)f->dragged();
        }
        // Never redraw or request hover tracking just because the cursor moved.
        return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursor(nullptr,id==Address?IDC_IBEAM:IDC_HAND));return TRUE;
    case WM_LBUTTONDBLCLK:case WM_LBUTTONDOWN:
        if(f->touch){
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(control,&pt);
            if(f->touch(id,pt))return 0;
        }
        f->keyboard=false;f->focus=0;f->pressed=id;f->pressedAt=GetTickCount64();
        f->dragStart={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ClientToScreen(control,&f->dragStart);f->pointer=f->dragStart;f->pressure=1;
        SetCapture(control);
        if(id==ShowTabs || id==Address || id==Back || id==PageButton)SetTimer(f->h,Hold,480,nullptr);
        if(f->changed)f->changed();
        return 0;
    case WM_LBUTTONUP:{
        KillTimer(f->h,Hold);
        int pressed=f->pressed; f->pressed=0;
        if(GetCapture()==control)ReleaseCapture();
        if(f->changed)f->changed();
        if(pressed!=id)return 0;
        POINT screen{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(control,&screen);
        POINT point=screen; ScreenToClient(f->h,&point);
        int other=f->at(point);
        if(f->drag && id>=FirstItem && id<FirstExtra && other>=FirstItem && other<FirstExtra && id!=other){
            f->drag(id,other);return 0;
        }
        if(id==Address){
            float dx=(screen.x-f->dragStart.x)/f->scale,dy=(screen.y-f->dragStart.y)/f->scale;
            if(dy<-38 && -dy>std::abs(dx)*1.15f){if(f->invoke)f->invoke(Overview,false);return 0;}
            if(std::abs(dx)>35 && std::abs(dx)>std::abs(dy)){
                if(f->invoke)f->invoke(dx>0?PreviousTab:NextTab,false);return 0;
            }
        }
        if(other==id && f->invoke)f->invoke(id,false);
        return 0;
    }
    case WM_CAPTURECHANGED:if(f->pressed){KillTimer(f->h,Hold);f->pressed=0;if(f->changed)f->changed();}break;
    case WM_MBUTTONUP:if(f->invoke)f->invoke(id==ShowTabs?NewTab:id,true);return 0;
    case WM_CONTEXTMENU:if(f->invoke)f->invoke(id,true);return 0;
    case WM_SETFOCUS:
        f->focus=f->keyboard?id:0;
        if(f->changed)f->changed();
        break;
    case WM_KILLFOCUS:
        if(f->focus==id){f->focus=0;if(f->changed)f->changed();}break;
    case WM_NCDESTROY:RemoveWindowSubclass(control,child,1);break;
    }
    return DefSubclassProc(control,msg,wp,lp);
}
LRESULT CALLBACK Floating::proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE)SetWindowLongPtr(hwnd,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)lp)->lpCreateParams);
    auto f=reinterpret_cast<Floating*>(GetWindowLongPtr(hwnd,GWLP_USERDATA));
    if(!f)return DefWindowProc(hwnd,msg,wp,lp);
    switch(msg){
    case WM_LBUTTONDOWN:case WM_LBUTTONDBLCLK:
        if(f->touch){
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
            auto id=f->at(pt);ClientToScreen(hwnd,&pt);
            if(f->touch(id,pt))return 0;
        }
        break;
    case WM_MOUSEMOVE:case WM_LBUTTONUP:
        if(f->tracking && GetCapture()==hwnd){
            POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&pt);
            if(msg==WM_LBUTTONUP){
                f->tracking=false;
                if(f->lifted)f->lifted(pt,false);
                if(GetCapture()==hwnd)ReleaseCapture();
            }else if(f->motion)f->motion(pt);
            return 0;
        }
        if(f->panning && GetCapture()==hwnd){
            f->pointer={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};ClientToScreen(hwnd,&f->pointer);
            if(f->pan)f->pan(msg==WM_LBUTTONUP);
            if(msg==WM_LBUTTONUP){f->panning=false;ReleaseCapture();}
            return 0;
        }
        break;
    case WM_CANCELMODE:case WM_CAPTURECHANGED:
        f->panning=false;f->cancelTouch();break;
    case WM_TIMER:
        if(wp==Hold && f->pressed){
            KillTimer(hwnd,wp);
            POINT pt=f->pointer;ScreenToClient(hwnd,&pt);
            if(f->at(pt)==f->pressed && GetCapture() && IsChild(hwnd,GetCapture())){
                int id=f->pressed;f->pressed=0;ReleaseCapture();
                if(f->longPress)f->longPress(id,f->pointer);
                else if(f->invoke)f->invoke(id,true);
            }
        }
        return 0;
    case WM_COMMAND: if(HIWORD(wp)==BN_CLICKED && f->invoke)f->invoke(LOWORD(wp),false);return 0;
    case WM_CLOSE:PostMessage(f->owner,WM_CLOSE,0,0);return 0;
    case WM_ACTIVATE:if(f->activated)f->activated(LOWORD(wp)!=WA_INACTIVE);break;
    case WM_MOUSEWHEEL:if(f->wheel)f->wheel(GET_WHEEL_DELTA_WPARAM(wp));return 0;
    case WM_DRAWITEM:case WM_ERASEBKGND:return TRUE;
    case WM_NCHITTEST:{
        if(f->passThrough)return HTTRANSPARENT;
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&pt);
        if(f->panel || f->at(pt))return HTCLIENT;
        for(auto& b:f->buttons)if(!b.enabled && hit(b.rect,pt.x/f->scale,pt.y/f->scale))return HTCLIENT;
        return HTTRANSPARENT;
    }
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}
bool Editor::create(HWND ownerWindow,int controlId,bool multi) {
    owner=ownerWindow;id=controlId;multiline=multi;
    registerWindow(L"Glass.Input",proc);
    window=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"Glass.Input",L"Ввод",WS_POPUP|WS_CLIPCHILDREN,
        0,0,10,10,owner,nullptr,GetModuleHandle(nullptr),this);
    field=CreateWindowEx(0,L"EDIT",L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_NOHIDESEL|(multiline?(ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN):ES_AUTOHSCROLL),
        0,0,10,10,window,(HMENU)(INT_PTR)id,GetModuleHandle(nullptr),nullptr);
    if(field)SetWindowSubclass(field,editProc,1,reinterpret_cast<DWORD_PTR>(this));
    SendMessage(field,EM_SETLIMITTEXT,16384,0);
    SendMessage(field,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
    return window && field;
}
void Editor::fade(float amount){
    auto desired=BYTE(std::lround(255*std::clamp(amount,0.f,1.f)));
    if(window&&desired!=alpha){alpha=desired;renderInk();}
}
void Editor::renderInk(){
    if(rendering||!window||!field||!bg||!font)return;
    const int w=placed.right-placed.left,h=placed.bottom-placed.top;
    if(w<=0||h<=0)return;
    rendering=true;
    if(!glyphs.begin(w,h,1,true)||!glyphs.end()){rendering=false;return;}
    RECT area{0,0,w,h};FillRect(glyphs.dc,&area,bg);
    RECT edit{};GetWindowRect(field,&edit);MapWindowPoints(HWND_DESKTOP,window,reinterpret_cast<POINT*>(&edit),2);
    const auto saved=SaveDC(glyphs.dc);
    SetViewportOrgEx(glyphs.dc,edit.left,edit.top,nullptr);
    SendMessageW(field,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(glyphs.dc),PRF_CLIENT|PRF_ERASEBKGND);
    RestoreDC(glyphs.dc,saved);GdiFlush();
    // Alpha 1 keeps blank areas clickable. Native selection and IME marks
    // retain their own colors. Remove the matte from antialiased text.
    const auto green=[](Color c){return int((c>>8)&255);};
    const int from=green(background),range=green(ink)-from;
    for(size_t i=0;i<size_t(w)*h;++i){
        auto& px=glyphs.pixels[i];const unsigned rgb=px&0xffffff;
        if(rgb==background){px=0x01000000;continue;}
        px=0xff000000|rgb;
        // Only remove the matte along the foreground/background color line.
        // Colored highlights, IME underlines and selection text stay opaque.
        const int g=green(rgb),r=int(rgb>>16),b=int(rgb&255);
        if(std::abs(range)<96||std::max({r,g,b})-std::min({r,g,b})>=12)continue;
        const int a=(g-from)*255/range;
        if(a<1||a>255)continue;
        auto premul=[a](unsigned v){return (((v&255)*a+127)/255);};
        px=(unsigned(a)<<24)|(premul(ink>>16)<<16)|(premul(ink>>8)<<8)|premul(ink);
    }
    if(caretOn&&GetFocus()==field){
        POINT pos{};DWORD from=0,to=0;
        SendMessageW(field,EM_GETSEL,reinterpret_cast<WPARAM>(&from),reinterpret_cast<LPARAM>(&to));
        if(from==to&&GetCaretPos(&pos)){
            const int x=pos.x+edit.left,y=pos.y+edit.top;
            if(x>=0&&x<w)for(int j=std::max(0,y);j<std::min(h,y+lineHeight);++j)
                glyphs.pixels[size_t(j)*w+x]=0xff000000|ink;
        }
    }
    POINT dest{placed.left,placed.top},origin{};SIZE dims{w,h};
    BLENDFUNCTION blend{AC_SRC_OVER,0,alpha,AC_SRC_ALPHA};
    inkPresented=UpdateLayeredWindow(window,nullptr,&dest,&dims,glyphs.dc,&origin,0,&blend,ULW_ALPHA)!=FALSE;
    rendering=false;
}
int editLineHeight(HFONT font){
    HDC dc=GetDC(nullptr);
    if(!dc)return 0;
    auto was=SelectObject(dc,font);
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc,&metrics);
    SelectObject(dc,was);
    ReleaseDC(nullptr,dc);
    return metrics.tmHeight;
}
void Editor::reposition(RECT r,float fontHeight,Color surface,Color foreground,int lines){
    if(!window)return;
    // Reserve pure white for Windows' selection foreground. A nearly white
    // scratch matte disappears before presentation, even over colored glass.
    if(surface==0xffffff&&foreground==0x1d1d1f)surface=0xf7f7f9;
    int z=std::lround(fontHeight);
    if(bg && background==surface && ink==foreground && size==z && visibleLines==lines && EqualRect(&r,&placed))return;
    visibleLines=lines;
    placed=r;
    ink=foreground;
    if(!bg || background!=surface){
        if(bg)DeleteObject(bg);
        background=surface;bg=CreateSolidBrush(colorref(surface));
    }
    if(size!=z){
        size=z;
        HFONT prior=font;
        font=CreateFont(-z,0,0,0,FW_MEDIUM,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,typeface());
        SendMessage(field,WM_SETFONT,(WPARAM)font,FALSE);
        SendMessage(field,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
        lineHeight=std::max(z,editLineHeight(font));
        if(prior) DeleteObject(prior);
    }
    int w=r.right-r.left,h=r.bottom-r.top;
    SetWindowPos(window,nullptr,r.left,r.top,w,h,SWP_NOACTIVATE|SWP_NOZORDER);
    // A standard EDIT draws the first line at its top edge. Centre exactly
    // the visible line boxes, using the selected font's physical pixel metrics.
    const int eh=std::min(h,lineHeight*visibleLines);
    SetWindowPos(field,nullptr,0,(h-eh)/2,w,eh,SWP_NOZORDER|SWP_NOACTIVATE);
    if(multiline){
        RECT format{0,0,w,eh};
        SendMessageW(field,EM_SETRECTNP,0,reinterpret_cast<LPARAM>(&format));
        SendMessageW(field,EM_SCROLLCARET,0,0);
    }
    InvalidateRect(window,nullptr,TRUE);InvalidateRect(field,nullptr,TRUE);renderInk();
}
void Editor::show(RECT r,float fontHeight,const Str& value,const Str& hint,Color surface,Color foreground,bool selectAll) {
    reposition(r,fontHeight,surface,foreground);
    SetWindowText(field,value.c_str());
    accessibleName(field,hint);
    placeholder=hint;
    InvalidateRect(field,nullptr,TRUE);
    ShowWindow(window,r.left < -20000?SW_SHOWNOACTIVATE:SW_SHOW);
    if(r.left>=-20000)SetFocus(field);
    SendMessage(field,EM_SETSEL,selectAll?0:-1,-1);renderInk();
}
LRESULT CALLBACK Editor::editProc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp,UINT_PTR,DWORD_PTR data){
    if(m==WM_NCDESTROY)RemoveWindowSubclass(hwnd,editProc,1);
    auto self=reinterpret_cast<Editor*>(data);
    if(self&&!self->rendering){
        if(m==WM_TIMER&&wp==0x661){self->caretOn=!self->caretOn;self->renderInk();return 0;}
        if(m==WM_SETFOCUS){
            self->caretOn=true;auto period=GetCaretBlinkTime();
            if(period&&period!=INFINITE)SetTimer(hwnd,0x661,period,nullptr);
        }
        if(m==WM_KILLFOCUS||m==WM_NCDESTROY)KillTimer(hwnd,0x661);
        if(m==WM_PAINT||m==WM_SETFOCUS||m==WM_KILLFOCUS||m==EM_SETSEL||m==WM_KEYDOWN||
           m==WM_KEYUP||m==WM_CHAR||m==WM_PASTE||m==WM_CUT||m==WM_CLEAR||m==WM_UNDO||
           m==WM_IME_COMPOSITION||m==WM_LBUTTONDOWN||m==WM_LBUTTONUP||m==WM_MOUSEWHEEL||
           (m==WM_MOUSEMOVE&&(wp&MK_LBUTTON))){
            auto result=DefSubclassProc(hwnd,m,wp,lp);
            if(m!=WM_PAINT)self->caretOn=true;
            self->renderInk();return result;
        }
    }
    // Standard multiline EDIT deliberately does not send EN_CHANGE for WM_SETTEXT.
    // Notify after replacement so programmatically inserted/pasted drafts follow
    // exactly the same layout and enabled-state path as keyboard input.
    if(m==WM_SETTEXT){
        auto result=DefSubclassProc(hwnd,m,wp,lp);
        if(result&&self->multiline&&self->onChange)self->onChange();
        self->renderInk();
        return result;
    }
    if((m==WM_PAINT || m==WM_PRINTCLIENT) && !self->placeholder.empty() && !GetWindowTextLength(hwnd)){
        auto result=DefSubclassProc(hwnd,m,wp,lp);
        auto dc=m==WM_PRINTCLIENT?reinterpret_cast<HDC>(wp):GetDC(hwnd);
        if(dc){
            RECT box{};GetClientRect(hwnd,&box);
            auto prev=SaveDC(dc);
            SelectObject(dc,self->font);
            SetBkMode(dc,TRANSPARENT);
            SetTextColor(dc,colorref(mix(self->background,self->ink,.64f)));
            DrawText(dc,self->placeholder.c_str(),-1,&box,DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
            RestoreDC(dc,prev);
            if(m==WM_PAINT)ReleaseDC(hwnd,dc);
        }
        return result;
    }
    return DefSubclassProc(hwnd,m,wp,lp);
}
Str Editor::text()const {
    Str value(GetWindowTextLength(field)+1,L'\0');
    int len=GetWindowText(field,value.data(),(int)value.size());
    value.resize(len);return value;
}
void Editor::hide(){if(window)ShowWindow(window,SW_HIDE);}
void Editor::destroy(){
    if(window)DestroyWindow(window);
    if(font)DeleteObject(font);
    if(bg)DeleteObject(bg);
    glyphs.release();field=window=nullptr;font=nullptr;bg=nullptr;
}
LRESULT CALLBACK Editor::proc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
    if(msg==WM_NCCREATE)SetWindowLongPtr(hwnd,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)lp)->lpCreateParams);
    auto self=reinterpret_cast<Editor*>(GetWindowLongPtr(hwnd,GWLP_USERDATA));
    if(self){
        switch(msg){
        case WM_CLOSE:PostMessage(self->owner,WM_CLOSE,0,0);return 0;
        case WM_ERASEBKGND:{RECT r{};GetClientRect(hwnd,&r);if(self->bg)FillRect((HDC)wp,&r,self->bg);return TRUE;}
        case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:
            SetTextColor((HDC)wp,colorref(self->ink)); SetBkColor((HDC)wp,colorref(self->background));return (LRESULT)self->bg;
        case WM_COMMAND:
            if(HIWORD(wp)==EN_CHANGE && self->onChange)self->onChange();
            if(HIWORD(wp)==EN_KILLFOCUS && self->lost)self->lost();
            return 0;
        case WM_SETFOCUS:if(self->field)SetFocus(self->field);return 0;
        }
    }
    return DefWindowProc(hwnd,msg,wp,lp);
}
} // namespace glass::ui
