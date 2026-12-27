// Separate executable. No testing switches, script execution or probes in Ferari Browser.exe.
#include "Browser.h"
#include <fstream>
#include <shellapi.h>
#include <psapi.h>
#include <commctrl.h>
#include "Trace.inl"
#include <utility>
#include <sstream>
#include <cmath>

using namespace glass;
using namespace glass::wv;
using namespace glass::ui;

namespace {
using State=Transfer::State;
using Check=std::function<bool()>;
using Task=std::function<void()>;
struct Step { std::string label; Check condition; Task then; DWORD limit; };
struct Lab final:Probe {
    Str mode,style,scenario,http,tls,other,answer,marker;
    int count=1,webMessages=0;
    fs::path home,destination;
    std::ofstream log;
    std::shared_ptr<Window> w,priv,second;
    ComPtr<IStream> photo;
    bool hasPhoto{};
    std::deque<Step> steps;
    std::map<std::string,int> events;
    App* host{};
    Id original{},side{};
    ULONGLONG since{},lastMap{},stamp{},start{};
    bool done{},scriptDone{},synthetic{},checkAsk{},mapped{},started{},offered{};
    std::shared_ptr<Deferred> lastLease;
    std::string last;
    int raceAction{};
    void races();
    void gestureTests();
    void lensTests();
    int filmFrame=-1;
    struct Reel {
        Canvas page,frame;
        bool sliderMoved{},switchMoved{};
        unsigned childFrame{};
    };
    std::unique_ptr<Reel> reel;
    void recordGesture();
    bool recordFrame();
    float animationStep(float elapsed)const override{return filmFrame<0?elapsed:1/60.f;}
    ULONGLONG contactTime()const override{return filmFrame<0?GetTickCount64():50000+filmFrame*1000/60;}
    void tapLink(Window&,int row,bool middle,bool ctrl);
    void finish(int code=0){
        if(done)return;
        done=true;
        if(code){
            log<<"FAIL "<<(steps.empty()?"startup":steps.front().label);
            if(w && w->alive){
                auto t=w->tabs.active();
                log<<" layer="<<int(w->layer)<<" loading="<<t->loading<<" failed="<<t->failed
                   <<" tabs="<<w->tabs.items.size()<<" last="<<last;
                if(localOnly() && mode!=L"privacy" && mode!=L"crash" && mode!=L"restart")
                    log<<" title="<<utf8(t->title)<<" problem="<<utf8(t->message);
            }
            log<<std::endl;
        }else log<<"PASS "<<utf8(mode)<<" total_ms="<<GetTickCount64()-start<<std::endl;
        host->post([this,code]{host->exit(code);});
    }
    void next(std::string label,Check condition,Task then={},DWORD limit=16000){
        steps.push_back({std::move(label),std::move(condition),std::move(then),limit});
    }
    void delay(DWORD ms,Task then){next("settled",[this,ms]{return elapsed()>=ms;},std::move(then),ms+3000);}
    ULONGLONG elapsed()const{return GetTickCount64()-since;}
    Tab* tab(){return w->tabs.active();}
    bool loaded(Window& win,const Str& target){
        auto t=win.tabs.active();
        return win.web() && t && !t->loading && !t->failed && t->url==target && t->pending.empty();
    }
    bool at(const Str& path){return loaded(*w,http+path);}
    void go(const Str& path){w->navigate(tab()->id,http+path);}
    bool contextTurnFixture()const{
        wchar_t flag[4]{};
        return mode==L"helly"&&GetEnvironmentVariableW(L"FERARI_HELLY_CONTEXT_TEST_ONLY",flag,4)==1&&flag[0]==L'1';
    }
    bool chromeFixture()const{
        wchar_t flag[4]{};
        return mode==L"helly"&&GetEnvironmentVariableW(L"FERARI_HELLY_CHROME_TEST_ONLY",flag,4)==1&&flag[0]==L'1';
    }
    bool semanticFixture()const{
        wchar_t flag[4]{};
        return mode==L"helly"&&GetEnvironmentVariableW(L"FERARI_HELLY_SEMANTIC_TEST_ONLY",flag,4)==1&&flag[0]==L'1';
    }
    bool semanticTestPage(const Str& u)const{
        return semanticFixture()&&(u==L"https://aster-audio.org/"||u==L"https://aster-audio.org/library"||
            u==L"https://leafplayer.net/"||u==L"https://leafplayer.net/ambiguous"||u==L"https://leafplayer.net/protected");
    }
    void configureContextFixture(View*,ComPtr<ICoreWebView2Environment>);
    bool localOnly()const override{return !contextTurnFixture()&&!semanticFixture()&&!chromeFixture()&&mode!=L"public" && mode!=L"render" && mode!=L"yandex";}
    Str developerOrigin()const override{return mode==L"developer"||mode==L"developer-web"?http:Str{};}
    bool developerWeb()const override{return mode==L"developer-web";}
    bool keepBackground()const override{return mode!=L"developer"&&mode!=L"developer-web";}
    std::optional<Str> mapSearchTarget(const Str& target)const override{
        if(mode!=L"helly"||!localOnly())return {};
        if(target!=L"https://www.youtube.com/results?search_query=%D0%AD%D0%BA%D1%81%D0%B0%D0%B9%D0%BB%D0%B0%20%D0%BA%D0%B0%D0%BD%D0%B0%D0%BB")return {};
        auto origin=parse(http);
        if(!origin||origin->host!=L"127.0.0.1")return {};
        return http+L"/auto-search";
    }
    bool permitSynthetic()const override{return synthetic;}
    bool canPrompt()const override{return checkAsk;}
    std::optional<fs::path> downloadTo(const Str&) override {
        if(destination.empty())return {};
        return destination;
    }
    void configure(View* web) override {
        if(!lockedDown(web)){finish(10);return;}
        if(contextTurnFixture()||semanticFixture()||chromeFixture()){
            auto filter=query<ICoreWebView2_22>(web);ComPtr<ICoreWebView2Environment> env;
            if(!filter||FAILED(web->get_Environment(&env))||!env||
                FAILED(filter->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,
                       COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL))){finish(10);return;}
            configureContextFixture(web,env);return;
        }
        if(!developerOrigin().empty()){
            auto filter=query<ICoreWebView2_22>(web);ComPtr<ICoreWebView2Environment> env;
            if(!filter||FAILED(web->get_Environment(&env))||!env||
               FAILED(filter->AddWebResourceRequestedFilterWithRequestSourceKinds(L"*",COREWEBVIEW2_WEB_RESOURCE_CONTEXT_ALL,COREWEBVIEW2_WEB_RESOURCE_REQUEST_SOURCE_KINDS_ALL))){finish(10);return;}
            EventRegistrationToken token{};
            // Track only a non-cancelled top-level navigation target. During
            // transition, permit that document request, not arbitrary
            // off-origin subresources from the previous fixture.
            auto pending=std::make_shared<Str>();
            if(developerWeb()){
                if(FAILED(web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                    [pending](auto*,auto* args){BOOL cancel=FALSE;args->get_Cancel(&cancel);Text uri;args->get_Uri(&uri.p);*pending=cancel?Str{}:uri.str();return S_OK;}).Get(),&token))||
                   FAILED(web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                    [pending](auto*,auto*){pending->clear();return S_OK;}).Get(),&token))){finish(10);return;}
            }
            if(FAILED(web->add_WebResourceRequested(Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                [this,env,pending](auto* sender,auto* args){ComPtr<ICoreWebView2WebResourceRequest> request;Text uri;
                    if(SUCCEEDED(args->get_Request(&request))&&request)request->get_Uri(&uri.p);
                    auto target=parse(uri.str());
                    bool allow=target&&target->origin()==http;
                    if(developerWeb()){
                        Text source;sender->get_Source(&source.p);auto actual=parse(source.str()),next=parse(*pending);
                        COREWEBVIEW2_WEB_RESOURCE_CONTEXT kind{};args->get_ResourceContext(&kind);
                        const bool isDocument=kind==COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT;
                        const bool fixtureSource=actual&&actual->origin()==http;
                        const bool publicSource=actual&&helly::developerPublicWebUrl(source.str());
                        const bool pendingExact=isDocument&&next&&target&&next->origin()==target->origin()&&
                            (next->tail==target->tail||(next->tail.empty()&&target->tail==L"/"));
                        if(target&&target->origin()==http){
                            // Browser pages never call mock API; only native
                            // curl does. External pages cannot load fixture
                            // data as resources, even if they know the port.
                            allow=target->tail==L"/developer"&&(fixtureSource||pendingExact);
                        }else{
                            allow=target&&helly::developerPublicWebUrl(uri.str())&&(publicSource||pendingExact);
                        }
                    }
                    if(!allow){
                        ComPtr<ICoreWebView2WebResourceResponse> response;
                        if(FAILED(env->CreateWebResourceResponse(nullptr,403,L"Developer sandbox blocked external resource",L"Content-Length: 0\r\n",&response))||!response||FAILED(args->put_Response(response.Get())))finish(10);
                    }
                    return S_OK;
                }).Get(),&token))){finish(10);return;}
        }
        if(mode==L"measure" || mode==L"clip"){
            for(auto domain:{L"one.glass.test",L"two.glass.test"})
                if(FAILED(web->SetVirtualHostNameToFolderMapping(domain,(home/L"site").c_str(),
                     COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY)))finish(11);
        } else if(mode==L"local"){
            EventRegistrationToken t{};
            if(FAILED(web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                [this](auto*,auto*){++webMessages;return S_OK;}).Get(),&t)))finish(12);
        }
    }
    void event(const char* label,Window& win,Id id) override {
        last=label;++events[last];
        // Record real NavigationCompleted timing, before Helly resumes later
        // clauses. This is stronger than checking only the final URL.
        if(chromeFixture()&&last=="completed"){
            auto t=win.tabs.find(id);
            if(t&&t->url==L"https://leafplayer.net/chrome-target"){
                ++events["chrome-mixed-completed"];
                events["chrome-mixed-tabs-at-load"]=int(win.tabs.items.size());
                events["chrome-mixed-alpha-at-load"]=host->data.settings.transparency;
                log<<"mixed destination loaded with "<<win.tabs.items.size()<<" tabs and "<<host->data.settings.transparency<<"% transparency"<<std::endl;
            }
        }
        if(last.starts_with("navigation-status-"))log<<"engine "<<last<<std::endl;
        if(mode==L"yandex" && last=="started" && win.tabs.active()->pending.starts_with(
             L"https://yandex.ru/search/?text=%D0%BF%D0%BB%D0%B0%D0%BD%D0%B5%D1%82%D0%B0%20%D0%B7%D0%B5%D0%BC%D0%BB%D1%8F"))
             ++events["correct-yandex-request"];
        if(last=="controller-failed" || last=="clear-failed" || last=="permission-approved")finish(8);
        if(last=="permission-pending")lastLease=win.permissionRequest;
        if(last=="popup-pending")lastLease=win.deferred.back();
        if(mode==L"races" && last=="popup-pending" && raceAction){
            int what=std::exchange(raceAction,0);
            if(what==1)win.later([this](auto&){go(L"/fresh");});
            if(what==2)win.later([id](auto& self){self.closeTab(id);});
            if(what==3)lastLease->deadline=GetTickCount64()-1;
            if(what==4)win.later([this](auto&){w->add(http+L"/ordinary");});
        }
    }
    void script(Window& frame,const wchar_t* code){
        // Only the isolated local fixtures may receive these fixed scripts.
        auto target=parse(frame.tabs.active()->url);
        if(!target || (!semanticTestPage(frame.tabs.active()->url) &&
            (!localOnly() || (target->origin()!=http && target->origin()!=other)))){finish(15);return;}
        scriptDone=false;answer.clear();
        if(FAILED(frame.web()->ExecuteScript(code,Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
            [this](HRESULT result,LPCWSTR json){
                if(SUCCEEDED(result) && json)answer=json;
                scriptDone=true;return S_OK;
            }).Get())))finish(16);
    }
    void mapPids(){
        auto infos=processes(w->profile->environment.Get());
        if(infos.size()<2)return;
        auto path=home/L"pids.tsv",tmp=home/L"pids.tmp";
        std::ofstream f(tmp);f<<GetCurrentProcessId()<<"\t-1\n";
        for(auto& [pid,kind]:infos)f<<pid<<'\t'<<kind<<'\n';
        f.close();
        if(f && MoveFileEx(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))mapped=true;
        lastMap=GetTickCount64();
    }
    void measure(){
        fs::create_directory(home/L"site");
        std::ofstream doc(home/L"site"/L"page.html");
        doc<<"<!doctype html><meta charset=utf-8><title>Blank</title>";
        if(scenario!=L"blank")
            doc<<"<style>body{margin:8vh auto;width:68%;font:18px/1.5 system-ui}</style>"
                 "<h1>Local page</h1><p>WebView2 measurement. Controlled static document.</p>";
        if(scenario==L"frames")
            doc<<"<iframe src='https://two.glass.test/frame.html'></iframe>";
        doc.close();
        std::ofstream(home/L"site"/L"frame.html")<<"<!doctype html><title>Child</title><p>Other origin</p>";
        host->data.settings.material=style==L"glass"?Material::glass:style==L"tint"?Material::tint:Material::opaque;
        w->refreshTheme();
        for(int i=0;i<count;++i){
            Str url=i%2 && scenario==L"cross"?L"https://two.glass.test/page.html":L"https://one.glass.test/page.html";
            if(!i)w->navigate(original,url);else w->add(url,false);
        }
        next("all target controllers visible/hidden and loaded",[this]{
            if(events["completed"]!=count || w->tabs.items.size()!=size_t(count))return false;
            for(auto& t:w->tabs.items){
                auto v=w->view(t.id);
                BOOL yes{};
                if(t.loading || t.failed || !t.ready || !v || !v->page.controller ||
                   FAILED(v->page.controller->get_IsVisible(&yes)) || !!yes!=w->isActive(t.id))return false;
            }
            return true;
        },[this]{
            started=true;mapPids();
            log<<"requested="<<utf8(style)<<" effective="<<int(w->colors.mode)<<" dpi="<<w->dpi
               <<" size="<<w->client.right<<"x"<<w->client.bottom<<std::endl;
        },45000);
        next("observation",[this]{return elapsed()>230000 || fs::exists(home/L"stop");},{},240000);
    }
    void local();
    void publicWeb();
    void features();
    void transfers();
    void privateTests();
    void dragBench();
    void interfaceTests();
    void hellyTests();
    void frameBench();
    void render();
    void sizeView(int cx,int cy,float factor,bool dark,float text=1.f,bool contrast=false);
    void fetchPhoto();
    void snapshot(const Str& name,bool includePage=false);
    void inspect(Window& win,Str value,bool write=false){
        Str code=write?L"document.cookie='test="+value+L"; path=/; max-age=86400; SameSite=Lax';localStorage.setItem('test','"+value+L"');":L"";
        code+=L"(localStorage.getItem('test')||'')+'|'+document.cookie";
        script(win,code.c_str());
    }
    bool matches(Str value={}) {
        return scriptDone && answer==L"\""+value+L"|"+(value.empty()?L"":L"test="+value)+L"\"";
    }
    void ready(App& app) override {
        host=&app;start=since=GetTickCount64();
        w=app.windows.front();original=tab()->id;
        if(!developerOrigin().empty()){
            app.data.settings.ask=false;app.data.settings.passwords=false;app.data.settings.autofill=false;
            SetWindowTextW(w->h,developerWeb()?L"Ferari — DEVELOPER WEB (public browsing, local mock only)":L"Ferari — DEVELOPER SANDBOX (local mock only)");
            go(L"/developer");
            next("Developer fixture ready",[this]{return at(L"/developer")&&w->helly.h;},[this]{
                auto& h=w->helly;h.config.mode=helly::Mode::api;h.config.protocol=helly::Protocol::chat;
                h.config.endpoint=http+L"/v1/chat/completions";h.config.model=L"developer-fixture";h.config.key=L"developer-local-only";
                h.config.fallbackModel.clear();h.config.autoContext=h.config.safeAutonomy=h.config.fullMode=true;h.configured=true;h.setup=false;
                h.toggle();h.append(false,developerWeb()?L"DEVELOPER WEB — публичные сайты можно открывать вручную. Хелли работает только на локальной странице "+http+L"/developer, mock-модель не читает внешние страницы.":L"DEVELOPER SANDBOX — только локальная тестовая страница и mock-модель. Реальные аккаунты/API не подключены.",true);
                h.refresh();
            });
            wchar_t verify[4]{};
            if(GetEnvironmentVariableW(L"FERARI_DEVELOPER_VERIFY",verify,4)==1&&verify[0]==L'1'){
                next("Developer manual navigation policy",[this]{return w->networkAllowed(L"https://example.com/")==developerWeb()&&!w->networkAllowed(L"http://127.0.0.1:1/")&&!w->networkAllowed(L"http://192.168.0.1/");});
                next("Developer starts native form task",[this]{return w->helly.open&&!w->helly.busy();},[this]{
                    SetWindowTextW(w->helly.composer,L"Заполни тестовое поле и нажми кнопку");w->helly.send();
                });
                next("Developer native multi-step complete",[this]{return !w->helly.busy()&&w->helly.proposed.empty();},[this]{
                    script(*w,L"document.querySelector('#fixture-input').value+'|'+document.querySelector('#fixture-result').textContent");
                });
                next("Developer actual DOM mutation verified",[this]{return scriptDone&&answer==L"\"developer sample|submitted\"";},[this]{finish();});
            }
        }
        else if(mode==L"measure")measure();
        else if(mode==L"local")local();
        else if(mode==L"public")publicWeb();
        else if(mode==L"yandex"){
            next("Yandex default",[this]{return host->data.settings.search==Search::yandex;},[this]{
                w->focusAddress();SetWindowText(w->address.field,L"планета земля");w->submit();
            });
            next("UTF-8 Yandex search from native address editor",[this]{return events["correct-yandex-request"]>0;});
            next("HTTPS reached Yandex",[this]{
                auto site=parse(tab()->url);
                return !tab()->failed && !tab()->loading && site && site->scheme==L"https" &&
                    (site->host==L"yandex.ru" || site->host.ends_with(L".yandex.ru") || site->host==L"ya.ru");
            },[this]{
                auto u=parse(tab()->url);
                log<<"search response "<<(u && u->tail.starts_with(L"/search/")?"search path":"redirect or challenge")
                   <<" title="<<utf8(cleanLabel(tab()->title,90))<<std::endl;
            },32000);
        }
        else if(mode==L"features")features();
        else if(mode==L"transfers")transfers();
        else if(mode==L"render")render();
        else if(mode==L"drag")dragBench();
        else if(mode==L"interface")interfaceTests();
        else if(mode==L"helly")hellyTests();
        else if(mode==L"frames")frameBench();
        else if(mode==L"races")races();
        else if(mode==L"gesture")gestureTests();
        else if(mode==L"lenses")lensTests();
        else if(mode==L"clip")recordGesture();
        else if(mode==L"privacy" || mode==L"crash" || mode==L"restart")privateTests();
        else finish(17);
    }
    void tick(App&) override {
        if(done || !host)return;
        auto now=GetTickCount64();
        if(started && now-lastMap>350)mapPids();
        if(steps.empty()){if(developerOrigin().empty())finish();return;}
        if(elapsed()>steps.front().limit){finish(18);return;}
        if(steps.front().condition()){
            auto step=std::move(steps.front());steps.pop_front();
            if(step.label!="settled")log<<"ok "<<step.label<<' '<<elapsed()<<"ms"<<std::endl;
            since=now;
            if(step.then)step.then();
            // File encoding in one step is not waiting time for the next.
            since=GetTickCount64();
        }
    }
};
#include "Suites.inl"
#include "Snapshot.inl"
#include "Drag.inl"
#include "Interface.inl"
#include "HellyLab.inl"
#include "Frames.inl"
#include "Races.inl"
#include "Mouse.inl"
#include "LensTests.inl"
#include "Reel.inl"
}

int APIENTRY wWinMain(HINSTANCE module,HINSTANCE,LPWSTR,int){
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
    if(FAILED(OleInitialize(nullptr)))return 1;
    int n{};auto args=CommandLineToArgvW(GetCommandLine(),&n);
    if(!args || n!=5 || !std::wstring_view(args[1]).starts_with(L"--"))return 2;
    int result=2;
    {
        Lab lab;
        lab.mode=args[1]+2;
        if(lab.mode==L"measure"){
            lab.style=args[2];lab.scenario=args[3];lab.count=std::clamp(_wtoi(args[4]),1,10);
            lab.home=fs::temp_directory_path()/(L"GLASS-Lab-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
        }else{
            Str key=args[4];
            if(key.size()!=32 || key.find_first_not_of(L"0123456789abcdef")!=Str::npos)return 3;
            lab.home=fs::temp_directory_path()/(L"GLASS-Suite-"+key);
            lab.marker=L"violet"+key.substr(0,20);
            if((lab.mode==L"developer"||lab.mode==L"developer-web")&&(_wtoi(args[2])<1||_wtoi(args[2])>65535||fs::exists(lab.home)))return 3;
            lab.http=L"http://127.0.0.1:"+std::to_wstring(_wtoi(args[2]));
            lab.other=L"http://localhost:"+std::to_wstring(_wtoi(args[2]));
            lab.tls=L"https://127.0.0.1:"+std::to_wstring(_wtoi(args[3]));
        }
        LocalFree(args);
        fs::create_directories(lab.home);
        lab.log.open(lab.home/(lab.mode==L"measure"?L"poc.log":lab.mode+L".log"));
        wv::Text ver;GetAvailableCoreWebView2BrowserVersionString(nullptr,&ver.p);
        lab.log<<"runtime="<<utf8(ver.str())<<" sdk="<<utf8(WV_SDK)<<" mode="<<utf8(lab.mode)<<std::endl;
        if((lab.home/L"fault.txt").wstring().size()<std::size(errorFile)){
            wcscpy_s(errorFile,(lab.home/L"fault.txt").c_str());
            SetUnhandledExceptionFilter(traceError);
        }
        App app;
        testPhaseName="running";
        result=app.run(module,lab.home/L"Profile",&lab);
        testPhaseName="destroying app";
    }
    testPhaseName="uninitializing OLE";
    OleUninitialize();
    testPhaseName="CRT teardown";
    return result;
}
