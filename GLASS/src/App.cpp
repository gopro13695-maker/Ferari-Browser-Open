#include "Browser.h"
#include "platform/RuntimeSecurity.h"
#include <commctrl.h>
#include <shellapi.h>
#include <roapi.h>
#include <windowsx.h>
#include <utility>
#include <chrono>
namespace glass {
namespace {
constexpr UINT taskMessage=WM_APP+47;
HWND accountWindow(const Str& key){
    auto property=L"GLASS.Local."+key;
    HWND after=nullptr;
    while((after=FindWindowEx(nullptr,after,L"Glass.Browser",nullptr)))
        if(GetProp(after,property.c_str()))return after;
    return nullptr;
}
bool accountDirectory(const fs::path& path){
    if(path.empty() || !path.is_absolute())return false;
    std::error_code ec;
    fs::create_directories(path,ec);
    auto attr=GetFileAttributes(path.c_str());
    return !ec && attr!=INVALID_FILE_ATTRIBUTES && (attr&FILE_ATTRIBUTE_DIRECTORY) && !(attr&FILE_ATTRIBUTE_REPARSE_POINT);
}
}
void App::post(std::function<void()> job){
    std::lock_guard lock(guard);
    work.push_back(std::move(job));
    PostMessage(queue,taskMessage,0,0);
}
void App::onDisk(std::function<void()> task) {
    fileJobs.emplace_back(std::async(std::launch::async,std::move(task)));
}
void App::dispatch() {
    std::deque<std::function<void()>> batch;
    {std::lock_guard lock(guard);batch.swap(work);}
    for(auto& step:batch)step();
}
void App::error(const Str& message){
    if(!probe)MessageBox(nullptr,message.c_str(),L"Ferari",MB_OK|MB_ICONERROR);
    else OutputDebugString(message.c_str());
}
void App::mark(){
    if(!finishing && !writeError){
        if(!changed)lastChange=GetTickCount64();
        changed=true;
        saveAt=std::min(lastChange+1200,GetTickCount64()+240);
    }
}
void App::save(bool final) {
    if(writeError || writerDone)return;
    data.clean=final;
    if(recovery.empty()){
        std::vector<Session> sessions;
        for(auto& w:windows)if(w->alive && !w->privateMode)sessions.push_back(w->tabs.snapshot());
        if(!sessions.empty())data.windows=std::move(sessions);
    }else{
        data.clean=false;
        data.windows=recovery;
    }
    changed=false;
    writer.submit(data,final);
}
bool App::openAccount(const Str& key){
    if(!Accounts::valid(key) || key==accounts.active || temporary || probe)return false;
    auto entries=accounts.list();
    if(std::none_of(entries.begin(),entries.end(),[&](auto& it){return it.first==key;}))return false;
    if(auto existing=accountWindow(key)){
        if(IsIconic(existing))ShowWindow(existing,SW_RESTORE);
        SetForegroundWindow(existing);accounts.remember(key);return true;
    }
    wchar_t file[32768]{};
    auto length=GetModuleFileName(nullptr,file,(DWORD)std::size(file));
    if(!length || length>=std::size(file))return false;
    Str command=L"\""+Str(file)+L"\" --profile "+key;
    STARTUPINFO si{sizeof(si)};
    PROCESS_INFORMATION pi{};
    if(!CreateProcess(file,command.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi))return false;
    CloseHandle(pi.hThread);CloseHandle(pi.hProcess);return true;
}
void App::syncPreferences(){
    auto& config=data.settings;
    auto scheme=config.theme==Theme::system?COREWEBVIEW2_PREFERRED_COLOR_SCHEME_AUTO:
        config.theme==Theme::light?COREWEBVIEW2_PREFERRED_COLOR_SCHEME_LIGHT:COREWEBVIEW2_PREFERRED_COLOR_SCHEME_DARK;
    // Both flags and the color scheme are shared by all views in a WebView2 profile.
    bool normal=false,priv=false;
    for(auto& w:windows){
        auto& synced=w->privateMode?priv:normal;
        if(synced || !w->alive)continue;
        for(auto& [key,v]:w->views)if(v.page.web){
            wv::ComPtr<ICoreWebView2Profile> p;
            if(SUCCEEDED(v.page.web->get_Profile(&p)))p->put_PreferredColorScheme(scheme);
            if(!wv::setFormPolicy(v.page.web.Get(),!w->privateMode && config.passwords,!w->privateMode && config.autofill))
                w->toast(L"Не удалось изменить настройки автозаполнения.");
            synced=true;break;
        }
    }
}
void App::settings(){
    for(auto& w:windows)if(w->alive)w->refreshTheme();
    mark();
}
void App::startup(Data profile) {
    data=std::move(profile);
    if(!data.clean && !data.windows.empty()){
        recovery=data.windows;
        if(auto w=open())w->show(Panel::recover,ui::ShowTabs,true);
    }else if(!data.windows.empty() && data.settings.restore) {
        auto sessions=data.windows;
        for(auto& s:sessions)open(false,std::move(s));
    }else open();
    if(probe)probe->ready(*this);
}
void App::restore(bool accept){
    auto old=std::exchange(recovery,{});
    if(accept && !old.empty()) {
        auto first=windows.empty()?std::shared_ptr<Window>{}:windows.front();
        if(first && first->alive && !first->privateMode && first->tabs.items.size()==1 &&
           first->tabs.active()->url.empty() && first->tabs.active()->pending.empty()){
            auto& w=*first;
            auto& s=old.front();
            auto id=w.tabs.active()->id;
            for(size_t i=0;i<s.urls.size();++i){
                auto key=w.tabs.add(s.urls[i],false);
                if(s.groups.contains(i))w.tabs.find(key)->group=s.groups.at(i);
            }
            w.tabs.close(id,false);
            w.tabs.selected=std::min(s.selected,w.tabs.items.size()-1);
            w.select(w.tabs.active()->id);
            old.erase(old.begin());
        }
        for(auto& s:old)open(false,std::move(s));
    }
    mark();
}
std::shared_ptr<Window> App::open(bool priv,Session session) {
    if(finishing || (priv && !privateVerified))return {};
    auto profile=profiles.get(priv);
    if(!profile){error(L"Не удалось открыть отдельное хранилище.");return {};}
    auto w=std::make_shared<Window>(*this,profile);
    windows.push_back(w);
    if(!w->create(std::move(session))){
        w->destroy();std::erase(windows,w);
        error(L"Не удалось создать окно Ferari.");
        if(windows.empty())exit(3);
        return {};
    }
    if(!priv)mark();
    return w;
}
void App::close(Window& w) {
    if(!w.alive || finishing)return;
    if(windows.size()==1){exit();return;}
    bool lastNormal=!w.privateMode && std::none_of(windows.begin(),windows.end(),
        [&w](auto& i){return i.get()!=&w && !i->privateMode;});
    if(lastNormal)save(false);
    w.destroy();
    std::erase_if(windows,[&w](auto& i){return i.get()==&w;});
    if(w.privateMode && std::none_of(windows.begin(),windows.end(),[](auto& i){return i->privateMode;}))
        profiles.retire();
    if(!lastNormal && !w.privateMode)mark();
}
void App::exit(int code) {
    if(finishing)return;
    result=code;finishing=true;
    if(!writerDone && !writeError){
        if(!windows.empty() && std::none_of(windows.begin(),windows.end(),[](auto& w){return !w->privateMode;})){
            data.clean=recovery.empty();
            writer.submit(data,true);
        } else save(true);
    }
    for(auto& w:windows)w->destroy();
    windows.clear();
    profiles.retire();
    if(profiles.normal)profiles.normal->environment.Reset();
    tick();
}
void App::tick(){

    // Native dialogs and COM calls can pump the STA. A second tick must not
    // mutate a collection being visited by the first one.
    if(ticking)return;
    ticking=true;
#ifdef FERARI_PUBLIC_RELEASE_POLICY
    if(!probe&&!windows.empty()){
        const bool update=runtimeSecurity::consumeRuntimeUpdateNotice();
        const bool expiry=runtimeSecurity::consumeReferenceExpiryNotice();
        if(update||expiry){
            for(auto& window:windows)if(window->alive)
                window->toast(update?L"Обновление WebView2 установлено. Перезапустите Ferari, чтобы использовать его."
                   :L"Сведения о безопасности Chromium устарели. Перезапустите Ferari для проверки.");
        }
    }
#endif
    struct Guard { bool& active; ~Guard(){active=false;} } guardTick{ticking};
    lastTick=GetTickCount64();
    std::erase_if(fileJobs,[](auto& job){return job.wait_for(std::chrono::seconds(0))==std::future_status::ready;});
    if(finishing) {
        if(writerDone && profiles.idle() && fileJobs.empty())PostQuitMessage(result);
        return;
    }
    auto now=GetTickCount64();
    if(changed && now>=saveAt)save();
    auto copy=windows;
    for(auto& w:copy)if(w->alive)w->tick(now);
    if(probe && !finishing && !windows.empty())probe->tick(*this);
}
LRESULT CALLBACK App::dispatcher(HWND hwnd,UINT m,WPARAM wp,LPARAM lp) {
    if(m==WM_NCCREATE)SetWindowLongPtr(hwnd,GWLP_USERDATA,(LONG_PTR)((CREATESTRUCT*)lp)->lpCreateParams);
    auto app=(App*)GetWindowLongPtr(hwnd,GWLP_USERDATA);
    if(app){
        if(m==taskMessage){app->dispatch();return 0;}
        if(m==WM_TIMER){
            // Modal Win32 loops (resize, save dialog) still service deferrals.
            if(GetTickCount64()-app->lastTick>80)app->tick();
            return 0;
        }
    }
    return DefWindowProc(hwnd,m,wp,lp);
}
int App::run(HINSTANCE inst,const fs::path& root,Probe* tests) {
    instance=inst;probe=tests;
    privateVerified=tests!=nullptr;
#ifdef GLASS_PRIVATE_VERIFIED
    privateVerified=true;
#endif
    INITCOMMONCONTROLSEX init{sizeof(init),ICC_STANDARD_CLASSES|ICC_WIN95_CLASSES};
    InitCommonControlsEx(&init);
    wv::Text version;
    if(FAILED(GetAvailableCoreWebView2BrowserVersionString(nullptr,&version.p)) || !wv::supported(version.str())){
#ifdef FERARI_PUBLIC_RELEASE_POLICY
        if(!probe){runtimeSecurity::offerOfficialRuntimeInstall(version.str());return 2;}
#endif
        error(L"Требуется Microsoft Edge WebView2 Runtime Evergreen 132 или новее. Обновите среду с сайта Microsoft.");
        return 2;
    }
    if(!accountDirectory(root) || !accounts.open(root,requestedAccount) ||
       (accounts.active!=L"main" && !accountDirectory(root/L"Profiles"))){
        error(L"Не удалось открыть список профилей Ferari.");
        return 4;
    }
    auto path=accounts.directory();
    if(!profiles.acquire(path)){
        if(!probe && !temporary){
            auto existing=accountWindow(accounts.active);
            if(existing){if(IsIconic(existing))ShowWindow(existing,SW_RESTORE);SetForegroundWindow(existing);return 0;}
        }
        error(L"Профиль занят или недоступен. Закройте другие окна Ferari и проверьте доступ к локальным данным.");
        return 4;
    }
#ifdef FERARI_PUBLIC_RELEASE_POLICY
    // The profile lock is acquired first. Explicit security metadata checks
    // apply to all ordinary and temporary public launches, not hermetic probes.
#ifdef FERARI_STRICT_STORE_RUNTIME
    if(!probe&&!runtimeSecurity::verifyBeforeBrowsing(root,version.str()))return 2;
#else
    // General direct downloads perform no startup metadata network request.
    // The local SDK minimum and any previously verified upstream floor still apply.
    if(!probe&&!runtimeSecurity::enforceKnownReference(root,version.str()))return 2;
#endif
#endif
    if(!requestedAccount.empty())accounts.remember(accounts.active);
    WNDCLASSEX wc{sizeof(wc)};
    wc.hInstance=instance;wc.lpfnWndProc=dispatcher;wc.lpszClassName=L"Glass.Dispatch";
    RegisterClassEx(&wc);
    queue=CreateWindow(wc.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,instance,this);
    if(!queue)return 5;
    SetTimer(queue,1,125,nullptr);
    writer.start(path/L"Glass.sqlite",
        [this](Data d){post([this,d=std::move(d)]()mutable{startup(std::move(d));});},
        [this](bool initial){post([this,initial]{
            writeError=true;
            error(initial?L"Хранилище недоступно, повреждено или создано более новой версией. Файл сохранён без сброса.":
                 L"Не удалось сохранить изменения. Проверьте свободное место и доступ к профилю.");
            if(initial)exit(6);
        });},[this]{post([this]{writerDone=true;});});
    using namespace std::chrono;
    using Clock=steady_clock;
    // A 16 ms WM_TIMER often steps a spring only every other display refresh.
    // Use a single one-shot waitable timer per STA, never a global timer change.
    HANDLE timer=CreateWaitableTimerEx(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,
        TIMER_MODIFY_STATE|SYNCHRONIZE);
    auto next=Clock::now();
    auto old=next;
    auto period=nanoseconds(16666667);
    auto refreshAt=old;
    bool fast=false;
    MSG msg{};
    for(;;) {
        auto now=Clock::now();
        if(now>=refreshAt){
            DEVMODE mode{};mode.dmSize=sizeof(mode);
            if(EnumDisplaySettings(nullptr,ENUM_CURRENT_SETTINGS,&mode) && mode.dmDisplayFrequency>=48){
                auto rate=std::min<DWORD>(120,mode.dmDisplayFrequency);
                period=nanoseconds(1000000000/rate);
            }
            refreshAt=now+seconds(10);
        }
        bool need=GetTickCount64()<busyUntil;
        if(need && !fast){next=std::max(now,std::min(next,old+period));fast=true;}
        if(now>=next){
            old=now;
            tick();
            fast=GetTickCount64()<busyUntil;
            next=fast?next+period:now+milliseconds(65);
            if(fast && next<=now)next=now+period;
        }
        if(!PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
            auto left=duration_cast<nanoseconds>(next-Clock::now()).count();
            if(left<=0)continue;
            LARGE_INTEGER due{};due.QuadPart=-std::max<long long>(1,left/100);
            bool armed=timer && SetWaitableTimerEx(timer,&due,0,nullptr,nullptr,nullptr,0);
            MsgWaitForMultipleObjectsEx(armed?1:0,armed?&timer:nullptr,
                 armed?INFINITE:(DWORD)((left+999999)/1000000),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            continue;
        }
        if(msg.message==WM_QUIT)break;
        bool handled=false;
        if(msg.message==WM_KEYDOWN || msg.message==WM_SYSKEYDOWN) {
            for(auto& w:windows)if(w->alive && w->owns(msg.hwnd)) {
                handled=w->key((UINT)msg.wParam,GetKeyState(VK_CONTROL)<0,GetKeyState(VK_SHIFT)<0,
                               GetKeyState(VK_MENU)<0,msg.hwnd,true);
                break;
            }
        }
        if(!handled){TranslateMessage(&msg);DispatchMessage(&msg);}
    }
    if(timer)CloseHandle(timer);
    KillTimer(queue,1);DestroyWindow(queue);queue=nullptr;
    return (int)msg.wParam;
}
} // namespace glass
