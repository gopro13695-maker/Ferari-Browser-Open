#include "Browser.h"
namespace glass {
using namespace wv;
HRESULT Window::attach(Id id){
    auto& host=views.at(id);
    auto& web=host.page.web;
    auto& controller=host.page.controller;
    auto lock=[weak=weak_from_this(),id,gen=host.generation](){
        auto self=weak.lock();
        return self && self->validPage(id,gen)?self:std::shared_ptr<Window>{};
    };
    EventRegistrationToken t{};
#define CHECK(x) do { HRESULT rc=(x);if(FAILED(rc))return rc; } while(false)
    CHECK(controller->add_GotFocus(Callback<ICoreWebView2FocusChangedEventHandler>(
        [lock,id](auto*,auto*){
            if(auto w=lock(); w && w->isActive(id)){
                if(w->dock.focus){w->dock.focus=0;w->dock.keyboard=false;w->repaint();}
                w->observeAt=0;
            }
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [lock,id](auto*,auto* a){
            if(auto w=lock())w->onStarted(id,a);else a->put_Cancel(TRUE);
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_FrameNavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [lock](auto*,auto* a){
            Text u;a->get_Uri(&u.p);
            auto url=u.str();auto owner=lock();
            if(!owner || (!owner->networkAllowed(url) && url!=L"about:blank" && url!=L"about:srcdoc" &&
                 !url.starts_with(L"data:") && !url.starts_with(L"blob:")))a->put_Cancel(TRUE);
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
        [lock,id](auto*,auto* a){if(auto w=lock())w->onComplete(id,a);return S_OK;}).Get(),&t));
    CHECK(web->add_SourceChanged(Callback<ICoreWebView2SourceChangedEventHandler>(
        [lock,id](auto*,auto*){if(auto w=lock())w->source(id);return S_OK;}).Get(),&t));
    CHECK(web->add_HistoryChanged(Callback<ICoreWebView2HistoryChangedEventHandler>(
        [lock,id](auto*,auto*){if(auto w=lock())w->history(id);return S_OK;}).Get(),&t));
    CHECK(web->add_FaviconChanged(Callback<ICoreWebView2FaviconChangedEventHandler>(
        [lock,id](auto*,auto*){if(auto w=lock())w->favicon(id);return S_OK;}).Get(),&t));
    CHECK(web->add_DocumentTitleChanged(Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
        [lock,id](auto* s,auto*){
            if(auto w=lock(); w && w->tabs.find(id) && !w->tabs.find(id)->failed){
                Text title;s->get_DocumentTitle(&title.p);
                w->tabs.find(id)->title=cleanLabel(title.str());
                if(w->layer==Panel::list)w->updatePanel();
            }
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_IsDocumentPlayingAudioChanged(Callback<ICoreWebView2IsDocumentPlayingAudioChangedEventHandler>(
        [lock,id](auto*,auto*){
            if(auto w=lock();w && w->tabs.find(id)){
                BOOL sound{};w->views[id].page.web->get_IsDocumentPlayingAudio(&sound);
                if(sound)w->views[id].page.constrain(false);
                w->tabs.find(id)->sound=sound!=0;if(w->layer==Panel::list)w->updatePanel();
            }
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_ProcessFailed(Callback<ICoreWebView2ProcessFailedEventHandler>(
        [lock,id](auto*,auto* a){
            COREWEBVIEW2_PROCESS_FAILED_KIND kind{};a->get_ProcessFailedKind(&kind);
            if(auto w=lock())w->later([lock,id,kind](Window& self){if(lock())self.failed(id,kind);});
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_WindowCloseRequested(Callback<ICoreWebView2WindowCloseRequestedEventHandler>(
        [lock,id](auto*,auto*){
            if(auto w=lock();w && w->views[id].popup)w->later([id](Window& self){self.closeTab(id);});
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_ContainsFullScreenElementChanged(Callback<ICoreWebView2ContainsFullScreenElementChangedEventHandler>(
        [lock,id](auto* s,auto*){
            BOOL value{};s->get_ContainsFullScreenElement(&value);
            if(auto w=lock())w->later([id,lock,value](Window& self){
                if(!lock() || !self.isActive(id))return;
                if(value && self.layer!=Panel::none){self.hide(false);}
                if(value)self.dismissEdit(false);
                self.setFull(self.winFullscreen,!!value);self.report(value?"full-on":"full-off",id);
            });
            return S_OK;
        }).Get(),&t));
    CHECK(web->add_ContextMenuRequested(Callback<ICoreWebView2ContextMenuRequestedEventHandler>(
        [lock,id](auto*,auto* a){
            a->put_Handled(TRUE);if(auto w=lock())w->contextMenu(id,a);return S_OK;
        }).Get(),&t));
    ComPtr<ICoreWebView2Settings> settings;
    CHECK(web->get_Settings(&settings));
    CHECK(settings->put_AreDefaultContextMenusEnabled(TRUE));
    CHECK(controller->add_AcceleratorKeyPressed(Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
        [lock,id](auto*,auto* a){
            COREWEBVIEW2_KEY_EVENT_KIND kind{};a->get_KeyEventKind(&kind);
            if(kind!=COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN && kind!=COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)return S_OK;
            UINT key{};a->get_VirtualKey(&key);
            auto w=lock();
            if(!w || !w->isActive(id))return S_OK;
            bool ctrl=GetKeyState(VK_CONTROL)<0,shift=GetKeyState(VK_SHIFT)<0,alt=GetKeyState(VK_MENU)<0;
            if(w->key(key,ctrl,shift,alt,nullptr,false)){
                a->put_Handled(TRUE);
                w->later([lock,id,key,ctrl,shift,alt](Window& self){
                    if(lock() && self.isActive(id))self.key(key,ctrl,shift,alt,nullptr,true);
                });
            }
            return S_OK;
        }).Get(),&t));
    CHECK(controller->add_MoveFocusRequested(Callback<ICoreWebView2MoveFocusRequestedEventHandler>(
        [lock,id](auto*,auto* a){
            if(auto w=lock();w && w->isActive(id)){
                COREWEBVIEW2_MOVE_FOCUS_REASON reason{};a->get_Reason(&reason);a->put_Handled(TRUE);
                w->later([reason](auto& self){self.dock.select(reason==COREWEBVIEW2_MOVE_FOCUS_REASON_NEXT?ui::PageButton:ui::ShowTabs);});
            }
            return S_OK;
        }).Get(),&t));
    CHECK(controller->add_GotFocus(Callback<ICoreWebView2FocusChangedEventHandler>(
        [lock,id](auto*,auto*) {
            if(auto w=lock();w && w->isActive(id))w->later([id](Window& self){
                if(!self.isActive(id) || GetForegroundWindow()!=self.h)return;
                if(self.layer!=Panel::none && self.layer!=Panel::permission && self.layer!=Panel::recover)self.hide(false);
                if(self.editing)self.dismissEdit(false);
            });
            return S_OK;
        }).Get(),&t));
    CHECK(controller->add_ZoomFactorChanged(Callback<ICoreWebView2ZoomFactorChangedEventHandler>(
        [lock,id](auto* s,auto*) {
            if(auto w=lock();w && w->tabs.find(id))s->get_ZoomFactor(&w->tabs.find(id)->zoom);
            return S_OK;
        }).Get(),&t));
    auto c2=query<ICoreWebView2Controller2>(controller.Get());
    if(c2)c2->put_DefaultBackgroundColor({255,255,255,255});
#undef CHECK
    return S_OK;
}
void Window::stopFind(){
    auto v=current();
    if(v && v->find){v->find->Stop();v->find.Reset();}
    findText.clear();
}
void Window::onFind(bool reverse){
    auto v=current(); if(!v || !web())return;
    Str input=filter.text();
    if(input.empty()){stopFind();return;}
    if(v->find && input==findText) {
        if(reverse)v->find->FindPrevious();else v->find->FindNext();
        return;
    }
    stopFind();
    auto env=query<ICoreWebView2Environment15>(profile->environment.Get());
    auto extended=query<ICoreWebView2_28>(web());
    ComPtr<ICoreWebView2FindOptions> opts;
    if(!env || !extended || FAILED(env->CreateFindOptions(&opts)) || FAILED(extended->get_Find(&v->find))){
        toast(L"Поиск недоступен. Обновите WebView2 Runtime.");return;
    }
    findText=input;
    opts->put_FindTerm(input.c_str());opts->put_IsCaseSensitive(FALSE);
    opts->put_ShouldHighlightAllMatches(TRUE);opts->put_SuppressDefaultFindDialog(TRUE);
    auto id=tabs.active()->id;
    auto hr=v->find->Start(opts.Get(),Callback<ICoreWebView2FindStartCompletedHandler>(
        [weak=weak_from_this(),id,g=v->generation,input](HRESULT result){
            if(auto w=weak.lock();w && w->validPage(id,g) && w->isActive(id) &&
                    w->findText==input && w->current()->find && w->layer==Panel::find){
                INT32 n{};w->current()->find->get_MatchCount(&n);
                w->sheet.title=FAILED(result)?L"Не удалось найти":n?L"Совпадений · "+std::to_wstring(n):L"Совпадений нет";
                w->panel.invalidate();w->repaint();w->report(n?"found":"no-matches",id);
            }
            return S_OK;
        }).Get());
    if(FAILED(hr))toast(L"Поиск не запустился.");
}
void Window::expand(){
    holdExpandedUntil=GetTickCount64()+480;
    if(condensed){condensed=false;repaint();}
    if(!animation)physics.compact.reset(0.f);
}
void Window::observeScroll(){
    auto* v=current();
    if(!v || !v->page.web || tabs.active()->loading || tabs.active()->failed)return;
    auto id=tabs.active()->id,generation=v->generation,epoch=tabs.active()->epoch;
    observing=true;
    // Read one numeric viewport position, never a DOM, message or page image.
    auto hr=v->page.web->CallDevToolsProtocolMethod(L"Page.getLayoutMetrics",L"{}",
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
            [weak=weak_from_this(),id,generation,epoch](HRESULT rc,LPCWSTR json){
                auto w=weak.lock();
                if(!w || !w->validPage(id,generation) || !w->isActive(id) || w->tabs.active()->epoch!=epoch)return S_OK;
                w->observing=false;
                if(FAILED(rc) || !json || w->editing || w->layer!=Panel::none || w->pageFullscreen)return S_OK;
                auto* key=wcsstr(json,L"\"cssVisualViewport\"");
                if(!key)return S_OK;
                auto* y=wcsstr(key,L"\"pageY\"");
                auto* value=y?wcschr(y,L':'):nullptr;
                if(!value)return S_OK;
                double position=wcstod(value+1,nullptr);
                double delta=position-w->scrollY;
                if(position<=8 || delta < -8){if(w->condensed){w->condensed=false;w->repaint();}w->scrollY=position;}
                else if(delta>32 && position>64 && GetTickCount64()>w->holdExpandedUntil && !w->dock.focus &&
                        !w->dock.pressed){
                    w->scrollY=position;if(!w->condensed){w->condensed=true;w->repaint();}
                }
                return S_OK;
            }).Get());
    if(FAILED(hr))observing=false;
}
} // namespace glass
