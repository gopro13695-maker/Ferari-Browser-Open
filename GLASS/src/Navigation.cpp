#include "Browser.h"
#include "platform/RuntimeSecurity.h"
#include <algorithm>
#include <cmath>

namespace glass {
using namespace wv;
PageState* Window::view(Id id){
    auto it=views.find(id);
    return it==views.end()?nullptr:&it->second;
}
PageState* Window::current(){return tabs.active()?view(tabs.active()->id):nullptr;}
View* Window::web(){auto c=current();return c?c->page.web.Get():nullptr;}
bool Window::validPage(Id id,Id gen) const{
    auto it=views.find(id);
    return alive && it!=views.end() && it->second.generation==gen;
}
bool Window::networkAllowed(const Str& target)const{
#ifdef FERARI_PUBLIC_RELEASE_POLICY
    // A confirmed too-old running engine cannot begin new external navigation.
    // Do not close existing user windows or overwrite their saved state.
    if(!app.probe&&runtimeSecurity::knownRuntimeProblem())return false;
#endif
    auto u=parse(target);
    if(!u)return false;
    if(app.probe){const auto developer=app.probe->developerOrigin();if(!developer.empty())return u->origin()==developer||(app.probe->developerWeb()&&helly::developerPublicWebUrl(target));}
    return !app.probe || !app.probe->localOnly() || u->host==L"127.0.0.1" ||
        u->host==L"localhost" || u->host==L"one.glass.test" || u->host==L"two.glass.test";
}
Id Window::add(Str url,bool foreground){
    if(!url.empty() && !networkAllowed(url))return 0;
    Id id=tabs.add(std::move(url),false);
    if(foreground)select(id);
    else {loadPending(id);app.mark();repaint();}
    return id;
}
void Window::select(Id id,bool keyboard) {
    if(!tabs.find(id))return;
    helly.observeSelection(id);
    scrollY=0;expand();observing=false;
    if(pageFullscreen)leavePageFull();
    if(layer!=Panel::none)hide(false);
    dismissEdit(false);
    if(tabs.active() && !isActive(id)){
        tabPreview(tabs.active()->id);
        if(auto prev=current())prev->page.show(false,{});
        typedQuery.clear();notice.clear();
    }
    tabs.select(id);
    if(auto selected=current())selected->idleSince=0;
    auto* t=tabs.active();
    if(!t->pending.empty() && !t->loading && !t->failed)loadPending(id);
    layout();
    if(t->pending.empty() && t->url.empty() && keyboard)focusAddress();
    else if(!t->loading)focusPage();
    if(!privateMode)app.mark();
    report("selected",id);
}
void Window::shift(int d){
    if(tabs.items.size()<2)return;
    auto n=(int)tabs.items.size();
    select(tabs.items[(int(tabs.selected)+n+d)%n].id);
}
void Window::idleMemory(ULONGLONG now){
    // Keep sessions, scripts, form contents and network connections alive.
    // Do not request paging for private, audible or actively transferring tabs.
    if(privateMode || now<memoryAt)return;
    memoryAt=now+1000;
    for(auto& t:tabs.items){
        auto v=view(t.id);
        if(!v || !v->page.web)continue;
        bool use=isActive(t.id) || v->page.visible || t.loading || t.failed || t.sound || v->granted ||
            std::any_of(downloads.begin(),downloads.end(),[&](auto& d){return d->tab==t.id && d->active();});
        if(use){v->idleSince=0;v->page.constrain(false);continue;}
        if(!v->idleSince)v->idleSince=now;
        if(now-v->idleSince>15000)v->page.constrain(true);
    }
}
void Window::closeTab(Id id,bool force){
    if(!tabs.find(id))return;
    bool active=isActive(id);
    if(!force && std::any_of(downloads.begin(),downloads.end(),[&](auto& i){return i->tab==id && i->active();})){
        contextTab=id;promptUser(Prompt::closeDownloads);return;
    }
    if(active && pageFullscreen)leavePageFull();
    if(active)dismissEdit(false);
    cancel(id);
    for(auto& d:downloads)if(d->tab==id && d->active())stopDownload(d);
    if(auto v=view(id))v->close();
    views.erase(id);
    tabs.close(id,!privateMode);
    if(active)select(tabs.active()->id);
    else {
        if(!privateMode)app.mark();
        if(layer==Panel::list || layer==Panel::tabs || layer==Panel::groups || layer==Panel::tabActions)
            updatePanel();
        repaint();
    }
    report("closed",id);
}
void Window::setZoom(double factor) {
    if(!web())return;
    auto v=current();
    factor=std::clamp(factor,.25,5.0);
    if(SUCCEEDED(v->page.controller->put_ZoomFactor(factor))) {
        tabs.active()->zoom=factor;zoomPct=(int)std::lround(100*factor);
        if(layer!=Panel::none)updatePanel();
        else toast(L"Масштаб "+std::to_wstring(zoomPct)+L" %",1150);
    }
}
void Window::navigate(Id id,const Str& target){
    helly.observeNavigateRequest(id);
    auto t=tabs.find(id);
    if(!t)return;
    if(!networkAllowed(target)){
        if(isActive(id))toast(L"Этот адрес нельзя открыть в Ferari.");
        return;
    }
    if(isActive(id) && pageFullscreen)leavePageFull();
    cancel(id);
    if(isActive(id))notice.clear();
    if(t->crashed){if(auto v=view(id))v->close();views.erase(id);}
    t->pending=target;
    t->message.clear();t->failed=t->crashed=false;
    loadPending(id);
}
void Window::stopNavigation(){
    auto t=tabs.active();
    if(!t || !t->loading)return;
    if(auto v=current();v && v->page.web) {
        if(!v->issued.empty()){
            // Navigate is asynchronous. Stop before NavigationStarting must
            // cancel the queued request, not the document being displayed.
            v->stopBeforeStart=std::move(v->issued);v->issued.clear();
            t->loading=false;t->pending.clear();t->url=v->lastDocument;
            typedQuery.clear();layout();report("stopped",t->id);return;
        }
        v->stopping=true;
        if(SUCCEEDED(v->page.web->Stop()))return;
        v->stopping=false;
    }
    t->loading=false;t->pending.clear();typedQuery.clear();layout();report("stopped",t->id);
}
void Window::loadPending(Id id){
    auto t=tabs.find(id);
    if(!t || t->pending.empty())return;
    bool constructing=views[id].constructing;
    t->loading=true;
    views[id].progressTime=GetTickCount64();
    if(isActive(id))layout();
    if(constructing)return;
    ensure(id,[weak=weak_from_this(),id](bool ok){
        auto w=weak.lock();
        if(!w || !w->alive || !w->tabs.find(id) || !ok)return;
        auto& pending=w->tabs.find(id)->pending;
        auto v=w->view(id);
        if(!pending.empty() && v && v->page.web){
            v->issued=pending;v->stopping=false;
            if(v->stopBeforeStart==pending)v->stopBeforeStart.clear();
            auto hr=v->page.web->Navigate(pending.c_str());
            if(FAILED(hr)){
                v->issued.clear();w->pageError(id,L"Проверьте адрес и повторите попытку.");
            }
        }
    });
}
void Window::ensure(Id id,std::function<void(bool)> done) {
    auto& host=views[id];
    if(host.page.web){if(done)done(true);return;}
    if(host.constructing){if(done)done(false);return;}
    host.constructing=true;
    Id gen=host.generation=++nextGeneration;
    auto resolveWindow=[weak=weak_from_this(),id,gen](){
        auto self=weak.lock();
        return self && self->validPage(id,gen)?self:std::shared_ptr<Window>{};
    };
    auto result=[resolveWindow,id,done](HRESULT status,Page page)mutable{
        auto w=resolveWindow();
        if(!w){page.close();if(done)done(false);return;}
        auto& view=w->views[id];
        view.constructing=false;
        if(SUCCEEDED(status)){
            view.page=std::move(page);
            status=w->attach(id);
            if(SUCCEEDED(status))w->app.syncPreferences();
        }
        if(FAILED(status)){
            view.close();
            wchar_t message[150]{};
            swprintf_s(message,L"WebView2 недоступен (0x%08X). Проверьте Evergreen Runtime и профиль.",(unsigned)status);
            w->pageError(id,message,true);
            w->report("controller-failed",id);
        }else{
            if(w->app.probe)w->app.probe->configure(view.page.web.Get());
            if(auto tab=w->tabs.find(id))tab->ready=true;
            view.page.show(w->isActive(id) && !IsIconic(w->h),w->content);
            w->report("controller",id);
        }
        if(done)done(SUCCEEDED(status));
    };
    app.profiles.ensure(profile,[resolveWindow,id,result](HRESULT hr) mutable {
        auto w=resolveWindow();
        if(!w || FAILED(hr)){result(FAILED(hr)?hr:E_ABORT,{});return;}
        Hooks hooks;
        hooks.passwords=!w->privateMode && w->app.data.settings.passwords;
        hooks.autofill=!w->privateMode && w->app.data.settings.autofill;
        hooks.badCertificate=[resolveWindow,id]{
            if(auto w=resolveWindow()){
                w->views[id].tlsError=true;w->report("blocked-certificate",id);
            }
        };
        hooks.permission=[resolveWindow,id](auto* a){if(auto w=resolveWindow())w->ask(id,a);};
        hooks.popup=[resolveWindow,id](auto* a){if(auto w=resolveWindow())w->popup(id,a);};
        hooks.download=[resolveWindow,id](auto* a){if(auto w=resolveWindow())w->offer(id,a);else a->put_Cancel(TRUE);};
        auto rc=makePage(w->profile->environment.Get(),w->h,w->privateMode,std::move(hooks),result);
        if(FAILED(rc))result(rc,{});
    });
}
void Window::onStarted(Id id,ICoreWebView2NavigationStartingEventArgs* args){
    auto t=tabs.find(id);auto v=view(id);
    if(!t || !v){args->put_Cancel(TRUE);return;}
    Text raw;
    args->get_Uri(&raw.p);
    auto uri=raw.str();
    if(!networkAllowed(uri)){
        args->put_Cancel(TRUE);report("rejected-url",id);
        if(isActive(id))later([id](auto& w){if(w.isActive(id))w.toast(L"Неподдерживаемая схема. Внешнее приложение не открыто.");});
        return;
    }
    // Developer-Web can leave the fixture only through a native address
    // navigation. A synthetic page event must not open a public site.
    if(app.probe&&app.probe->developerWeb()){
        const auto developer=app.probe->developerOrigin();auto from=parse(t->url),to=parse(uri),issued=parse(v->issued);
        const bool boundary=from&&to&&((from->origin()==developer)!=(to->origin()==developer));
        const bool nativeExact=issued&&to&&issued->origin()==to->origin()&&(issued->tail==to->tail||(issued->tail.empty()&&to->tail==L"/"));
        if(boundary&&!nativeExact){
            args->put_Cancel(TRUE);report("developer-fixture-external-blocked",id);return;
        }
    }
    UINT64 nav{};args->get_NavigationId(&nav);
    BOOL initiated=FALSE,redirected=FALSE;args->get_IsUserInitiated(&initiated);args->get_IsRedirected(&redirected);
    if(!helly.observeNavigation(id,uri,nav,initiated!=FALSE,v->issued,redirected!=FALSE)){args->put_Cancel(TRUE);return;}
    if(!v->stopBeforeStart.empty()){
        auto stopped=parse(v->stopBeforeStart),next=parse(uri);
        if(uri==v->stopBeforeStart || (stopped && next && stopped->origin()==next->origin() &&
            (stopped->tail==next->tail || (stopped->tail.empty() && next->tail==L"/")))){
            v->stopBeforeStart.clear();args->put_Cancel(TRUE);return;
        }
        v->stopBeforeStart.clear();
    }
    v->issued.clear();
    if(nav!=t->navigation){
        if(isActive(id)){scrollY=0;expand();observing=false;}
        ++t->epoch;
        t->navigation=nav;
        cancel(id);
        v->tlsError=false;v->granted=false;v->stopping=false;v->icon={};v->preview={};
        v->capturedAt=0;v->capturing=false;
        if(isActive(id)){
            if(layer==Panel::find || layer==Panel::connection || layer==Panel::context)hide(false);
            if(pageFullscreen)later([](auto& w){w.leavePageFull();});
        }
    }
    t->pending=uri;t->loading=true;t->failed=false;
    v->progressTime=GetTickCount64();
    if(isActive(id)){layout();report("started",id);}
}
void Window::source(Id id){
    auto t=tabs.find(id);auto v=view(id);
    if(!t || !v || !v->page.web)return;
    Text raw;v->page.web->get_Source(&raw.p);
    auto url=raw.str();
    if(!networkAllowed(url))return;
    t->url=url;
    if(!t->loading && !t->failed)v->lastDocument=url;
    if(!t->loading && !privateMode)app.mark();
    if(isActive(id)){updateTitle();repaint();}
}
void Window::history(Id id){
    if(auto t=tabs.find(id);t && view(id) && view(id)->page.web){
        auto w=view(id)->page.web;
        BOOL b{},f{}; w->get_CanGoBack(&b);w->get_CanGoForward(&f);
        t->canBack=b!=0;t->canForward=f!=0;
        if(isActive(id))repaint();
    }
}
void Window::pageError(Id id,const Str& message,bool crash){
    if(auto t=tabs.find(id)){
        t->message=message;t->failed=true;t->loading=false;t->crashed=crash;
        if(!t->pending.empty())t->url=t->pending;
        t->pending.clear();
        t->title=crash?L"Вкладка остановлена":L"Не удалось открыть страницу";
        if(auto p=view(id)){p->page.show(false,{});p->icon={};p->preview={};}
        if(isActive(id)){
            if(pageFullscreen)setFull(winFullscreen,false);
            layout();
        }
    }
}
void Window::onComplete(Id id,ICoreWebView2NavigationCompletedEventArgs* args){
    auto t=tabs.find(id);auto v=view(id);
    UINT64 nav{};args->get_NavigationId(&nav);
    if(!t || !v || nav!=t->navigation || t->crashed || !v->issued.empty())return;
    BOOL ok{};args->get_IsSuccess(&ok);
    COREWEBVIEW2_WEB_ERROR_STATUS error{};args->get_WebErrorStatus(&error);
    t->loading=false;
    if(isActive(id))typedQuery.clear();
    if(!ok){
        if(app.probe)report(("navigation-status-"+std::to_string(int(error))).c_str(),id);
        if((v->stopping || (v->downloadNavigation && v->downloadNavigation==nav) ||
             error==COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED) && !v->tlsError){
            v->stopping=false;
            t->pending.clear();t->url=v->lastDocument;t->failed=false;source(id);history(id);
            if(isActive(id))layout();
            report("stopped",id);return;
        }
        bool tls=v->tlsError || (error>=COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_COMMON_NAME_IS_INCORRECT &&
            error<=COREWEBVIEW2_WEB_ERROR_STATUS_CERTIFICATE_IS_INVALID);
        pageError(id,tls?L"Сертификат сайта не прошёл проверку. Соединение заблокировано.":
            L"Проверьте подключение к интернету или адрес сайта.");
        report(tls?"tls-failed":"load-failed",id);
    }else{
        source(id);
        if(!networkAllowed(t->url)){pageError(id,L"Недопустимый адрес.");return;}
        t->pending.clear();t->failed=false;t->message.clear();
        v->lastDocument=t->url;v->stopping=false;
        Text title;v->page.web->get_DocumentTitle(&title.p);t->title=cleanLabel(title.str());
        if(!privateMode){app.data.visited(t->url,t->label());app.mark();}
        if(isActive(id)){
            layout();
            if(!editing && layer==Panel::none && owns(GetForegroundWindow()))focusPage();
        }
        report("completed",id);
    }
    history(id);
}
void Window::retry(){
    if(!tabs.active())return;
    auto& t=*tabs.active();
    auto url=t.url;
    if(!url.empty())navigate(t.id,url);
    else focusAddress();
}
void Window::favicon(Id id){
    auto v=view(id);auto t=tabs.find(id);
    if(!v || !t || !v->page.web)return;
    v->page.web->GetFavicon(COREWEBVIEW2_FAVICON_IMAGE_FORMAT_PNG,
        Callback<ICoreWebView2GetFaviconCompletedHandler>(
            [weak=weak_from_this(),id,gen=v->generation,epoch=t->epoch](HRESULT hr,IStream* result){
                if(auto w=weak.lock();w && w->validPage(id,gen) && w->tabs.find(id) &&
                   w->tabs.find(id)->epoch==epoch && SUCCEEDED(hr) && w->views[id].icon.load(result)){
                    if(w->layer==Panel::list)w->updatePanel();
                }
                return S_OK;
            }).Get());
}
void Window::tabPreview(Id id){
    // This cache belongs to the normal window alone. It never feeds the
    // material, goes to disk or gets populated for an InPrivate controller.
    auto v=view(id);auto t=tabs.find(id);
    if(privateMode || !isActive(id) || !v || !t || !v->page.web || t->failed || t->loading ||
       t->url.empty() || v->capturing || (v->capturedAt && GetTickCount64()-v->capturedAt<700))return;
    ComPtr<IStream> bytes;
    if(FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&bytes)))return;
    v->capturing=true;
    auto hr=v->page.web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_JPEG,bytes.Get(),
        Callback<ICoreWebView2CapturePreviewCompletedHandler>(
            [weak=weak_from_this(),id,gen=v->generation,epoch=t->epoch,bytes](HRESULT result){
                auto w=weak.lock();
                if(!w || !w->validPage(id,gen) || !w->tabs.find(id) || w->tabs.find(id)->epoch!=epoch)return S_OK;
                auto& item=w->views[id];item.capturing=false;
                if(SUCCEEDED(result) && item.preview.load(bytes.Get(),true)){
                    item.capturedAt=GetTickCount64();
                    int count=0;PageState* oldest=nullptr;
                    for(auto& [key,view]:w->views)if(view.capturedAt){
                        ++count;
                        if(!oldest || view.capturedAt<oldest->capturedAt)oldest=&view;
                    }
                    if(count>8 && oldest){oldest->preview={};oldest->capturedAt=0;}
                    if(w->layer==Panel::list)w->updatePanel();
                }
                return S_OK;
            }).Get());
    if(FAILED(hr))v->capturing=false;
}
void Window::failed(Id id,COREWEBVIEW2_PROCESS_FAILED_KIND kind){
    if(kind==COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_EXITED ||
       kind==COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED){
        cancel(id);
        bool host=kind==COREWEBVIEW2_PROCESS_FAILED_KIND_BROWSER_PROCESS_EXITED;
        pageError(id,host?L"Среда браузера остановилась. Нажмите «Повторить».":L"Страница остановилась. Нажмите «Повторить».",true);
        if(host)profile->environment.Reset();
        report(host?"runtime-crash":"renderer-crash",id);
    }else if(kind==COREWEBVIEW2_PROCESS_FAILED_KIND_RENDER_PROCESS_UNRESPONSIVE && isActive(id))
        toast(L"Страница не отвечает. Можно подождать или закрыть вкладку.");
    else report("process-interruption",id);
}
} // namespace glass
