#include "Backdrop.h"
#include <DispatcherQueue.h>
#include <dwmapi.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <windows.ui.composition.interop.h>
namespace glass::ui {
namespace wc=winrt::Windows::UI::Composition;
namespace sys=winrt::Windows::System;
namespace desktop=ABI::Windows::UI::Composition::Desktop;
namespace {
struct Composition {
    sys::DispatcherQueueController dispatcher{nullptr};
    wc::Compositor compositor{nullptr};
    void init() {
        if(compositor)return;
        if(!sys::DispatcherQueue::GetForCurrentThread()) {
            DispatcherQueueOptions o{sizeof(o),DQTYPE_THREAD_CURRENT,DQTAT_COM_STA};
            winrt::check_hresult(CreateDispatcherQueueController(o,
                reinterpret_cast<ABI::Windows::System::IDispatcherQueueController**>(winrt::put_abi(dispatcher))));
        }
        compositor=wc::Compositor();
    }
};
thread_local Composition composition;
LRESULT CALLBACK backdropProc(HWND w,UINT m,WPARAM wp,LPARAM lp) {
    if(m==WM_NCHITTEST)return HTTRANSPARENT;
    if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(m==WM_ERASEBKGND)return 1;
    return DefWindowProc(w,m,wp,lp);
}
}
struct Backdrop::Impl {
    HWND h{};
    wc::Desktop::DesktopWindowTarget target{nullptr};
    wc::ContainerVisual root{nullptr};
    wc::CompositionBackdropBrush blur{nullptr};
    std::vector<std::pair<wc::SpriteVisual,wc::CompositionRoundedRectangleGeometry>> pieces;
    std::vector<float> old;
    RECT screen{};
    ~Impl() {
        try { if(target){target.Root(nullptr);target.Close();} }catch(...) {}
        if(h && IsWindow(h))DestroyWindow(h);
    }
};
Backdrop::Backdrop()=default;
Backdrop::~Backdrop()=default;
bool Backdrop::create(HWND owner) {
    try {
        composition.init();
        auto& compositor=composition.compositor;
        auto obj=std::make_unique<Impl>();
        WNDCLASS wcx{};
        wcx.hInstance=GetModuleHandle(nullptr);
        wcx.lpfnWndProc=backdropProc;
        wcx.lpszClassName=L"Glass.OpticalBacking";
        RegisterClass(&wcx);
        obj->h=CreateWindowEx(WS_EX_TRANSPARENT|WS_EX_NOREDIRECTIONBITMAP|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW,
            wcx.lpszClassName,L"",WS_POPUP,0,0,1,1,owner,nullptr,wcx.hInstance,nullptr);
        if(!obj->h)return false;
        BOOL yes=TRUE;
        winrt::check_hresult(DwmSetWindowAttribute(obj->h,DWMWA_USE_HOSTBACKDROPBRUSH,&yes,sizeof(yes)));
        auto interop=compositor.as<desktop::ICompositorDesktopInterop>();
        winrt::check_hresult(interop->CreateDesktopWindowTarget(obj->h,TRUE,
            reinterpret_cast<desktop::IDesktopWindowTarget**>(winrt::put_abi(obj->target))));
        obj->root=compositor.CreateContainerVisual();
        obj->root.RelativeSizeAdjustment({1,1});
        obj->target.Root(obj->root);
        obj->blur=compositor.CreateHostBackdropBrush();
        state=std::move(obj);
        return true;
    } catch(...) {return false;}
}
HWND Backdrop::hwnd()const{return state?state->h:nullptr;}
void Backdrop::hide(){if(hwnd())ShowWindow(hwnd(),SW_HIDE);}
bool Backdrop::place(RECT screen,const std::vector<std::pair<FRect,float>>& masks,float scale) {
    if(!state)return false;
    try {
        std::vector<float> keys{scale};
        for(auto& [r,radius]:masks)keys.insert(keys.end(),{r.left,r.top,r.right,r.bottom,radius});
        if(keys!=state->old) {
            state->old=keys;
            auto& c=composition.compositor;
            auto list=state->root.Children();
            while(state->pieces.size()>masks.size()){
                list.Remove(state->pieces.back().first);state->pieces.pop_back();
            }
            size_t i=0;
            for(auto& [r,radius]:masks) {
                if(state->pieces.size()==i){
                    auto sprite=c.CreateSpriteVisual();auto shape=c.CreateRoundedRectangleGeometry();
                    sprite.Clip(c.CreateGeometricClip(shape));sprite.Brush(state->blur);
                    list.InsertAtTop(sprite);state->pieces.emplace_back(sprite,shape);
                }
                auto& [sprite,shape]=state->pieces[i++];
                sprite.Offset({scale*r.left,scale*r.top,0});
                sprite.Size({width(r)*scale,height(r)*scale});
                shape.Size(sprite.Size());
                shape.CornerRadius({radius*scale,radius*scale});
            }
        }
        if(EqualRect(&state->screen,&screen) && IsWindowVisible(hwnd()))return true;
        state->screen=screen;
        return SetWindowPos(hwnd(),nullptr,screen.left,screen.top,screen.right-screen.left,screen.bottom-screen.top,
                SWP_NOZORDER|SWP_SHOWWINDOW|SWP_NOACTIVATE)!=FALSE;
    } catch(...) {hide();return false;}
}
} // namespace glass::ui
