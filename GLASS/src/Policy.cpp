#include "Browser.h"
#include <utility>
namespace glass {
using namespace wv;
bool Deferred::settle(std::function<void()> approve) {
    if(std::exchange(done,true))return false;
    auto d=std::move(hold);
    auto deny=std::move(denied);
    if(approve)approve();else if(deny)deny();
    if(d)d->Complete();
    return true;
}
std::shared_ptr<Deferred> Window::defer(Id id,ComPtr<ICoreWebView2Deferral> hold,std::function<void()> deny){
    auto d=std::make_shared<Deferred>();
    d->hold=std::move(hold);d->source=id;d->serial=++sequence;
    d->epoch=tabs.find(id)?tabs.find(id)->epoch:0;
    d->deadline=GetTickCount64()+30000;
    d->denied=std::move(deny);
    deferred.push_back(d);
    return d;
}
bool Window::valid(const std::shared_ptr<Deferred>& d){
    auto t=d?tabs.find(d->source):nullptr;
    return alive && d && !d->done && t && t->epoch==d->epoch && GetTickCount64()<=d->deadline;
}
void Window::cancel(Id id){
    auto list=deferred;
    for(auto& d:list)if(d->source==id)d->settle();
    if(permissionRequest && permissionRequest->source==id)answer(false);
    if(offered && offered->tab==id && offered->request && offered->request->done){
        offered.reset();downloadArgs.Reset();
        if(prompt==Prompt::download && layer==Panel::confirm)hide(false);
    }
}
void Window::popup(Id id,ICoreWebView2NewWindowRequestedEventArgs* args){
    Text raw;BOOL gesture{};
    args->get_Uri(&raw.p);args->get_IsUserInitiated(&gesture);
    auto uri=raw.str();
    if(!tabs.find(id) || !isActive(id) || (!gesture && !(app.probe && app.probe->permitSynthetic())) ||
       !networkAllowed(uri) || deferred.size()>32){
        report("popup-denied",id);return;
    }
    ComPtr<ICoreWebView2Deferral> hold;
    if(FAILED(args->GetDeferral(&hold)))return;
    ComPtr<ICoreWebView2NewWindowRequestedEventArgs> request=args;
    Id child=tabs.next++;
    auto lease=defer(id,hold,[request,weak=weak_from_this(),child,id]{
        request->put_Handled(TRUE);
        if(auto w=weak.lock();w && w->alive){
            w->report("popup-cancelled",id);
            w->later([child](Window& self){
                if(!self.tabs.find(child) && self.view(child)){
                    self.views[child].close();self.views.erase(child);
                }
            });
        }
    });
    lease->deadline=GetTickCount64()+12000;
    report("popup-pending",id);
    later([id,lease,request,uri,child](Window& self){
        if(!self.valid(lease)){lease->settle();return;}
        self.ensure(child,[weak=self.weak_from_this(),id,lease,request,uri,child](bool ok){
            auto w=weak.lock();
            if(!ok || !w || !w->valid(lease) || !w->view(child)){lease->settle();return;}
            auto& target=w->views[child];
            if(FAILED(request->put_NewWindow(target.page.web.Get()))){lease->settle();return;}
            auto& t=w->tabs.items.emplace_back();t.id=child;t.pending=uri;t.loading=true;t.ready=true;
            target.popup=true;target.progressTime=GetTickCount64();
            lease->settle([request]{request->put_Handled(TRUE);});
            if(w->isActive(id))w->select(child);
            else {w->repaint();if(!w->privateMode)w->app.mark();}
            w->report("popup-opened",child);
        });
    });
}
void Window::ask(Id id,ICoreWebView2PermissionRequestedEventArgs* args){
    auto* t=tabs.find(id);
    Text value;BOOL user{};COREWEBVIEW2_PERMISSION_KIND type{};
    args->get_Uri(&value.p);args->get_IsUserInitiated(&user);args->get_PermissionKind(&type);
    auto origin=parse(value.str());
    auto top=t?parse(t->url):std::nullopt;
    const bool test=app.probe && app.probe->canPrompt();
    const bool safe=top && (top->scheme==L"https" || top->host==L"localhost" || top->host==L"127.0.0.1");
    Str kind=type==COREWEBVIEW2_PERMISSION_KIND_GEOLOCATION?L"местоположение":
        type==COREWEBVIEW2_PERMISSION_KIND_CAMERA?L"камеру":
        type==COREWEBVIEW2_PERMISSION_KIND_MICROPHONE?L"микрофон":L"";
    if(!app.data.settings.ask || !isActive(id) || !origin || !top || top->origin()!=origin->origin() ||
       !safe || kind.empty() || !t || permissionRequest || layer==Panel::confirm ||
       (!test && (!owns(GetForegroundWindow()) || !user)) || IsIconic(h)){
        report("permission-denied",id);return;
    }
    ComPtr<ICoreWebView2Deferral> hold;
    if(FAILED(args->GetDeferral(&hold)))return;
    permissionOrigin=origin->origin();permissionKind=kind;
    permissionArgs=args;
    permissionRequest=defer(id,hold,[a=permissionArgs,weak=weak_from_this(),id]{
        a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
        if(auto w=weak.lock();w && w->alive){
            w->report("permission-cancelled",id);
            w->later([](auto& self){
                if(self.permissionRequest && self.permissionRequest->done){
                    self.permissionRequest.reset();self.permissionArgs.Reset();
                    if(self.layer==Panel::permission)self.hide();
                }
            });
        }
    });
    report("permission-pending",id);
    later([id](Window& w){
        if(!w.valid(w.permissionRequest) || !w.isActive(id)){w.answer(false);return;}
        w.leavePageFull();
        if(w.winFullscreen)w.setFull(false,false);
        w.show(Panel::permission,ui::PageButton,true);
    });
}
void Window::answer(bool yes){
    auto lease=std::exchange(permissionRequest,{});
    auto a=std::move(permissionArgs);
    if(!lease)return;
    auto active=tabs.active();
    auto origin=active?parse(active->url):std::nullopt;
    if(yes && a && valid(lease) && isActive(lease->source) && origin && origin->origin()==permissionOrigin &&
       (owns(GetForegroundWindow()) || (app.probe && app.probe->canPrompt()))){
        lease->settle([&]{
            COREWEBVIEW2_PERMISSION_KIND kind{};
            a->get_PermissionKind(&kind);
            if(SUCCEEDED(a->put_State(COREWEBVIEW2_PERMISSION_STATE_ALLOW))){
                grants.insert({permissionOrigin,(int)kind});
                if(auto v=current())v->granted=true;
                report("permission-approved",lease->source);
            }
        });
    }else lease->settle();
    if(layer==Panel::permission)hide();
}
void Window::revoke(){
    for(auto& w:app.windows)if(w->profile==profile){
        w->grants.clear();
        if(w->permissionRequest)w->answer(false);
        for(auto& t:w->tabs.items){
            auto v=w->view(t.id);
            if(!v || !v->granted)continue;
            w->cancel(t.id);v->close();v->granted=false;
            w->pageError(t.id,L"Доступ отозван. Заново откройте страницу.",true);
        }
    }
    toast(L"Разрешения отозваны. Вкладки с активным доступом остановлены.");
}
void Window::deleteSite(){
    if(!isActive(confirmationTab) || tabs.active()->url!=confirmationURL || !web())return;
    auto where=parse(confirmationURL);
    if(!where)return;
    auto origin=where->origin(),host=where->host;
    if(origin.find_first_of(L"\"\\\r\n")!=Str::npos)return;
    // Chromium clears persistent storage for one origin. Never use profile-wide
    // ClearBrowsingData to approximate individual-site removal.
    Str params=LR"({"origin":")"+origin+LR"(","storageTypes":"local_storage,indexeddb,cache_storage,service_workers,file_systems,websql"})";
    auto id=confirmationTab;auto gen=current()->generation;
    ComPtr<ICoreWebView2CookieManager> cookies;
    if(FAILED(web()->get_CookieManager(&cookies))){toast(L"Cookies недоступны.");return;}
    auto hr=web()->CallDevToolsProtocolMethod(L"Storage.clearDataForOrigin",params.c_str(),
        Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
        [weak=weak_from_this(),id,gen,cookies,host,origin](HRESULT rc,LPCWSTR){
            auto w=weak.lock();
            if(!w || !w->validPage(id,gen))return S_OK;
            if(FAILED(rc)){w->toast(L"Очистить локальные данные не удалось.");w->report("clear-failed",id);return S_OK;}
            auto op=cookies->GetCookies(nullptr,Callback<ICoreWebView2GetCookiesCompletedHandler>(
                [weak,id,gen,cookies,host,origin](HRESULT err,ICoreWebView2CookieList* list){
                    auto w=weak.lock();
                    if(!w || !w->validPage(id,gen))return S_OK;
                    UINT count{};
                    bool success=SUCCEEDED(err) && list && SUCCEEDED(list->get_Count(&count));
                    for(UINT i=0;i<count;++i) {
                        ComPtr<ICoreWebView2Cookie> cookie;
                        Text domain;
                        if(FAILED(list->GetValueAtIndex(i,&cookie)) || FAILED(cookie->get_Domain(&domain.p))){
                            success=false;continue;
                        }
                        auto d=lower(domain.str());
                        if((d==host || d==L"."+host) && FAILED(cookies->DeleteCookie(cookie.Get())))success=false;
                    }
                    if(w->isActive(id))w->toast(success?L"Данные сайта удалены.":L"Часть данных осталась.");
                    w->report(success?"cleared":"clear-failed",id);
                    return S_OK;
                }).Get());
            if(FAILED(op))w->toast(L"Не удалось удалить cookies.");
            return S_OK;
        }).Get());
    if(FAILED(hr))toast(L"Для этой страницы очистка недоступна.");
}
void Window::contextMenu(Id id,ICoreWebView2ContextMenuRequestedEventArgs* args){
    if(!isActive(id))return;
    ComPtr<ICoreWebView2ContextMenuTarget> target;
    if(FAILED(args->get_ContextMenuTarget(&target)))return;
    Text link,selected;BOOL has{};
    if(SUCCEEDED(target->get_HasLinkUri(&has)) && has)target->get_LinkUri(&link.p);
    if(SUCCEEDED(target->get_HasSelection(&has)) && has)target->get_SelectionText(&selected.p);
    contextLink=networkAllowed(link.str())?link.str():Str{};
    contextSelected=selected.str().substr(0,200000);
    args->get_Location(&contextPoint);contextPoint.y+=content.top;
    ClientToScreen(h,&contextPoint);
    later([id,epoch=tabs.active()->epoch](auto& w){
        if(w.isActive(id) && w.tabs.active()->epoch==epoch)w.show(Panel::context,ui::PageButton);
    });
}
} // namespace glass
