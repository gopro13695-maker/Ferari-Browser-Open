#include "platform/Engine.h"
#include <fstream>
#include <array>
#include <sstream>
#include <shellapi.h>
using namespace glass::wv;
namespace fs = std::filesystem;
namespace {
constexpr UINT tick = WM_APP + 1;
constexpr auto host = L"poc.glass.test";
constexpr auto first = L"https://poc.glass.test/a.html";
constexpr auto second = L"https://poc.glass.test/b.html";
struct Poc {
    HWND h{};
    bool test{}, measure{};
    int active{}, stage{}, count{}, num{3};
    fs::path dir;
    std::array<Page,3> pages;
    ComPtr<Environment> env;
    std::ofstream log;
    void finish(int code, HRESULT reason = S_OK) {
        log << (code ? "FAIL " : "PASS ") << "code=" << code << " stage=" << stage
            << " hr=0x" << std::hex << (DWORD)reason << std::dec << std::endl;
        PostMessage(h,WM_APP+2,code,0);
    }
    void position() {
        RECT r{};
        GetClientRect(h,&r);
        r.top=46;
        for(int i=0;i<num;i++) pages[i].show(active==i,r);
        if (!pages[active].web) return;
        BOOL b{},f{};
        pages[active].web->get_CanGoBack(&b);
        pages[active].web->get_CanGoForward(&f);
        EnableWindow(GetDlgItem(h,10),b);
        EnableWindow(GetDlgItem(h,11),f);
    }
    void step() {
        position();
        if (!test || count<num) return;
        auto& page=pages[0];
        BOOL b{},f{};
        Text src,title;
        page.web->get_Source(&src.p);
        page.web->get_DocumentTitle(&title.p);
        page.web->get_CanGoBack(&b);
        page.web->get_CanGoForward(&f);
        bool a=src.str()==first && title.str()==L"GLASS A";
        bool z=src.str()==second && title.str()==L"GLASS B";
        log << "stage=" << stage << " A=" << a << " B=" << z << " back=" << b << " forward=" << f << std::endl;
        switch(stage++) {
            case 0:
                for(int i=0;i<num;i++){
                    active=i; position();
                    Text s; BOOL vis{};
                    pages[i].web->get_Source(&s.p);
                    pages[i].controller->get_IsVisible(&vis);
                    if(!vis || s.str()!=(i==1?second:first) || !lockedDown(pages[i].web.Get())) return finish(10+i);
                }
                active=0; position();
                if (a && SUCCEEDED(page.web->Navigate(second))) break;
                return finish(13);
            case 1: if(z && b && SUCCEEDED(page.web->GoBack())) break; return finish(14);
            case 2: if(a && f && SUCCEEDED(page.web->GoForward())) break; return finish(15);
            case 3: return finish(z && b ? 0 : 16);
        }
    }
    void create(int i) {
        HRESULT hr=makePage(env.Get(),h,false,{},[this,i](HRESULT res,Page p){
            if (FAILED(res)) return finish(3,res);
            auto& target=pages[i];
            target=std::move(p);
            auto& w=target.web;
            if (FAILED(w->SetVirtualHostNameToFolderMapping(host,(dir/L"site").c_str(),
                     COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY))) return finish(4);
            EventRegistrationToken t{};
            w->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
                [](auto*,auto* a){
                    Text src; a->get_Uri(&src.p);
                    if(src.str()!=first && src.str()!=second && src.str()!=L"https://poc.glass.test/blank.html")
                        a->put_Cancel(TRUE);
                    return S_OK;
                }).Get(),&t);
            w->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>(
                [this](auto*,auto* a) {
                    BOOL ok{}; a->get_IsSuccess(&ok);
                    if(!ok) finish(5);
                    else if (++count>=num) PostMessage(h,tick,0,0);
                    return S_OK;
                }).Get(),&t);
            position();
            if(FAILED(w->Navigate(measure?L"https://poc.glass.test/blank.html":(i==1?second:first)))) finish(6);
        });
        if (FAILED(hr)) finish(2,hr);
    }
    void start() {
        fs::create_directories(dir/L"site");
        fs::create_directories(dir/L"engine");
        log.open(dir/L"poc.log");
        std::ofstream(dir/L"site/a.html")<<"<!doctype html><meta charset=utf-8><title>GLASS A</title>"
            "<style>body{font:24px Segoe UI;background:#e7eef3;color:#16202a;margin:12%}</style>"
            "<h1>GLASS &middot; A</h1><a href=b.html>Page B &rarr;</a>";
        std::ofstream(dir/L"site/b.html")<<"<!doctype html><meta charset=utf-8><title>GLASS B</title>"
            "<style>body{font:24px Segoe UI;background:#152531;color:white;margin:12%}a{color:#7ad7ea}</style>"
            "<h1>GLASS &middot; B</h1><a href=a.html>&larr; Page A</a>";
        std::ofstream(dir/L"site/blank.html")<<"<!doctype html><title>Blank</title>";
        for (int i=0;i<num+2;i++) {
            auto text=i==0?L"Назад":i==1?L"Вперёд":i==2?L"1":i==3?L"2":L"3";
            CreateWindow(L"BUTTON",text,WS_CHILD|WS_VISIBLE|WS_TABSTOP,
                8+i*98,5,92,36,h,(HMENU)(INT_PTR)(10+i),nullptr,nullptr);
        }
        auto hr=glass::wv::create(dir/L"engine",[this](HRESULT res,ComPtr<Environment> e){
            if (FAILED(res)) return finish(1,res);
            env=e;
            Text v; e->get_BrowserVersionString(&v.p);
            auto s=v.str();
            log<<"runtime=";
            for(auto ch:s) log<<static_cast<char>(ch);
            log<<" count="<<num<<std::endl;
            for(int i=0;i<num;i++) create(i);
        });
        if (FAILED(hr)) finish(1,hr);
    }
} app;
LRESULT CALLBACK procedure(HWND h,UINT m,WPARAM wp,LPARAM lp) {
    switch(m) {
        case WM_COMMAND:
            if(LOWORD(wp)>=12 && LOWORD(wp)<=14) app.active=LOWORD(wp)-12;
            if (auto* p=app.pages[app.active].web.Get()) {
                if (LOWORD(wp)==10) p->GoBack();
                if (LOWORD(wp)==11) p->GoForward();
            }
            app.position(); return 0;
        case WM_SIZE: if(app.h) app.position(); return 0;
        case WM_TIMER:
            if(wp==3) PostMessage(h,WM_CLOSE,0,0);
            if(wp==1) app.finish(20);
            if(wp==2 && app.env && app.count) {
                std::ofstream ids(app.dir/L"pids.tsv");
                ids<<GetCurrentProcessId()<<"\t-1\n";
                for(auto [pid,kind]: processes(app.env.Get())) ids<<pid<<"\t"<<kind<<"\n";
            }
            return 0;
        case tick: app.step(); return 0;
        case WM_CLOSE: case WM_APP+2:
            for(auto& p:app.pages) p.close();
            app.env.Reset();
            DestroyWindow(h); PostQuitMessage(m==WM_CLOSE?0:(int)wp); return 0;
    }
    return DefWindowProc(h,m,wp,lp);
}
}
int APIENTRY wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR args,int) {
    if (FAILED(OleInitialize(nullptr))) return 100;
    app.test=std::wstring(args)==L"--self-test";
    app.measure=std::wstring(args)==L"--measure";
    if(app.measure) app.num=1;
    app.dir=fs::temp_directory_path()/(L"GLASS-PoC-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    WNDCLASS wc{}; wc.lpfnWndProc=procedure; wc.hInstance=instance;
    wc.lpszClassName=L"GlassPoc"; wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.hbrBackground=(HBRUSH)(COLOR_WINDOW+1);
    RegisterClass(&wc);
    app.h=CreateWindow(wc.lpszClassName,L"GLASS · A · контролируемая страница",
        WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,0,1170,780,nullptr,nullptr,instance,nullptr);
    if (!app.h) return 101;
    if (app.test) SetTimer(app.h,1,30000,nullptr);
    if (app.measure) SetTimer(app.h,2,1000,nullptr);
    if (app.measure) {
        RECT area{0,0,1440,900};
        AdjustWindowRectExForDpi(&area,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForWindow(app.h));
        SetWindowPos(app.h,HWND_BOTTOM,20,20,area.right-area.left,area.bottom-area.top,
                     SWP_SHOWWINDOW|SWP_NOACTIVATE);
        SetTimer(app.h,3,210000,nullptr);
    } else if (!app.test) ShowWindow(app.h,SW_SHOWNOACTIVATE);
    app.start();
    MSG msg{};
    while(GetMessage(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessage(&msg); }
    OleUninitialize();
    return (int)msg.wParam;
}
