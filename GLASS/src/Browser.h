#pragma once
#include "core/Store.h"
#include "platform/Profile.h"
#include "platform/Floating.h"
#include <deque>
#include <set>
#include <unordered_map>
#include <memory>
#include <atomic>
#include "platform/Motion.h"
#include <future>
#include "HellyPanel.h"

namespace glass {
bool startVoiceTyping(HWND editor,HWND field);
struct Window;
struct App;
struct Probe {
    virtual ~Probe()=default;
    virtual void ready(App&) {}
    virtual void tick(App&) {}
    // Fixed sampling is available only in the separately linked visual lab.
    virtual float animationStep(float elapsed)const{return elapsed;}
    virtual ULONGLONG contactTime()const{return GetTickCount64();}
    virtual void event(const char*,Window&,Id) {}
    virtual void configure(wv::View*) {}
    virtual bool localOnly()const{return true;}
    // Nonempty only in the separate fresh-profile interactive developer Lab.
    virtual Str developerOrigin()const{return {};}
    virtual bool developerWeb()const{return false;}
    // Test-only remap in the separately linked local lab; normal Glass has no Probe.
    virtual std::optional<Str> mapSearchTarget(const Str&)const{return {};}
    virtual bool permitSynthetic()const{return false;}
    virtual bool keepBackground()const{return true;}
    virtual bool canPrompt()const{return false;}
    virtual std::optional<fs::path> downloadTo(const Str&){return {};}
};
struct App {
    HINSTANCE instance{};
    HWND queue{};
    Data data;
    Accounts accounts;
    bool temporary{},hellyPreview{},hellyPreviewSeeded{};
    Str requestedAccount;
    bool openAccount(const Str& key);
    void syncPreferences();
    Profiles profiles;
    Writer writer;
    std::vector<std::shared_ptr<Window>> windows;
    std::mutex guard;
    std::vector<std::future<void>> fileJobs;
    std::deque<std::function<void()>> work;
    std::vector<Session> recovery;
    Probe* probe{};
    bool ticking{},changed{},finishing{},writerDone{},writeError{},requestedExit{};
    bool privateVerified{};
    int result=0;
    ULONGLONG saveAt{},lastChange{},busyUntil{},lastTick{};
    void wake(){busyUntil=GetTickCount64()+140;}
    std::shared_ptr<Window> open(bool priv=false,Session session={});
    void startup(Data profile);
    void mark();
    void save(bool final=false);
    void close(Window& w);
    void exit(int code=0);
    void restore(bool accept);
    void post(std::function<void()> action);
    void onDisk(std::function<void()> task);
    void dispatch();
    void tick();
    void settings();
    void error(const Str& text);
    bool background() const{return probe && probe->keepBackground();}
    int run(HINSTANCE inst,const fs::path& path,Probe* tests=nullptr);
    static LRESULT CALLBACK dispatcher(HWND,UINT,WPARAM,LPARAM);
};
struct PageState {
    wv::Page page;
    ui::Bitmap icon,preview;
    bool capturing{};
    ULONGLONG capturedAt{},idleSince{};
    Id generation{};
    bool constructing{},tlsError{},granted{},popup{},newDoc{},stopping{};
    Str lastDocument,issued,stopBeforeStart;
    Id downloadNavigation{};
    ULONGLONG progressTime{};
    wv::ComPtr<ICoreWebView2Find> find;
    void close(){++generation;constructing=false;find.Reset();page.close();}
};
struct Deferred {
    wv::ComPtr<ICoreWebView2Deferral> hold;
    Id source{},epoch{},serial{};
    ULONGLONG deadline{};
    std::function<void()> denied;
    bool done{};
    bool settle(std::function<void()> approved={});
    ~Deferred(){settle();}
};
enum class Panel {none,page,tabs,list,history,bookmarks,downloads,settings,find,folder,confirm,
                  recover,context,permission,connection,tabActions,selection,groups,start,
                  choice,accounts,accountName,privacy,extra,groupName};
enum class Prompt {none,history,removeSite,closeAll,closeDownloads,closeWindow,revoke,download,discard,passwords,autofill};
struct ParentMenu {
    Panel layer{};
    int focused{},origin{},choice{};
    float scroll{},x{},y{},anchorX{},anchorY{};
    Str input,folder;
    ui::Sheet sheet;
    std::vector<float> clip;
    ui::Floating surface;
    ~ParentMenu(){surface.destroy();}
};
struct Transfer {
    enum class State {offered,running,paused,ready,cancelled,interrupted,failed};
    Id serial{},tab{};
    Str name,source,message;
    fs::path path,partial;
    State state=State::offered;
    wv::ComPtr<ICoreWebView2DownloadOperation> operation;
    std::shared_ptr<Deferred> request;
    std::int64_t received{},total{};
    bool active()const{return state==State::running || state==State::offered || state==State::paused;}
};
struct Window:std::enable_shared_from_this<Window> {
    App& app;
    HWND h{},homeAction{},homeSettings{},status{};
    ui::Floating dock,panel;
    HellyPanel helly;
    ui::Editor address,filter;
    ui::Sheet sheet;
    ui::Palette dockPalette{},sheetPalette{};
    ui::DockState restDock{};
    float restScroll=-1;
    int restFocus{},restPress{};
    bool restHome{};
    ui::Palette colors{};
    ui::Canvas homeCanvas;
    struct Tile { Str label,target;ui::FRect place;int mark;bool recent;HWND control{}; };
    std::vector<Tile> tiles;
    bool onStart{};
    float startX{},startY{},startContentX{},recentY{},tileScale=1,editTop{};
    void layoutStart(bool visible);
    void drawStart(ui::Canvas& c);
    void startBackground(ui::Canvas& c,HWND child=nullptr);
    bool drawShortcut(const DRAWITEMSTRUCT& item);
    bool startCommand(int id);
    bool startKey(HWND from,bool reverse);
    void startChoices();
    Tabs tabs;
    std::map<Id,PageState> views;
    std::shared_ptr<Profile> profile;
    std::vector<std::shared_ptr<Deferred>> deferred;
    std::vector<std::shared_ptr<Transfer>> downloads;
    std::set<std::pair<Str,int>> grants;
    std::shared_ptr<Deferred> permissionRequest;
    wv::ComPtr<ICoreWebView2PermissionRequestedEventArgs> permissionArgs;
    wv::ComPtr<ICoreWebView2DownloadStartingEventArgs> downloadArgs;
    std::shared_ptr<Transfer> offered;
    std::map<int,std::function<void()>> actions;
    std::vector<std::unique_ptr<ParentMenu>> parents;
    int choice{},lastCommand{},slideTo=-1;
    bool returning{},changingName{},popping{};
    struct Tracking {
        int initial{},target{};
        POINT start{},last{};
        ULONGLONG since{},rowSince{};
        bool held{},active{},entered{},waiting{},panning{};
    } contact;
    bool beginContact(int id,POINT point,bool fromDock=false);
    void moveContact(POINT point);
    void endContact(POINT point,bool cancel);
    void drawContact(ui::Canvas& c);
    void dwellContact(ULONGLONG now,float dt);
    void holdDock(int id,POINT point);
    float panStart{},panLast{},panVelocity{};
    std::chrono::steady_clock::time_point panAt{};
    std::map<int,controls::Control> lenses;
    int activeLens{};
    void syncLenses(bool reset);
    void animateLenses(float dt);
    bool grabLens(int id,POINT point);
    void moveLens(POINT point);
    void releaseLens(POINT point,bool cancel);
    void retainMenu(Panel child);
    void placeParents();
    void popMenu();
    void restoreParent();
    void fillPreferences();
    void setTransparency(int value);
    void preference(int cmd);
    void clearSaved(bool passwords);
    Panel layer=Panel::none,prior=Panel::none;
    Prompt prompt=Prompt::none;
    int returnControl{},lastPanelFocus{},zoomPct{100},lastScrollDir{};
    Id nextGeneration{},sequence{},contextTab{},editingTab{},confirmationTab{};
    Str confirmationURL,permissionOrigin,permissionKind,notice,findText,folder,contextLink,typedQuery;
    Str contextSelected,activeSearch,downloadDefault;
    ULONGLONG notifyUntil{},animStart{},nextPaint{},lastPulse{};
    float dpi=1,textFactor=1,dockFactor=1,panelFactor=1;
    RECT client{},content{},dockScreen{},panelScreen{};
    POINT contextPoint{};
    bool alive=true,shown{},animation{},invalidate{},painting{},editing{},sheetEdit{},inCommand{},
         privateMode{},winFullscreen{},pageFullscreen{},addressError{},consuming{},focusAfterLoad{},
         panelKeyboard{},dirtyPanel{},closing{},refreshing{},inSize{},testTexture{},composing{};
    float testPhase=-1;
    ui::Motion physics;
    ui::SheetMotion fluid;
    ui::Morph form;
    Panel lastSheet=Panel::none;
    void preparePanel();
    ULONGLONG observeAt{},holdExpandedUntil{};
    ULONGLONG memoryAt{};
    void idleMemory(ULONGLONG now);
    std::chrono::steady_clock::time_point frameAt{};
    double scrollY{};
    bool condensed{},observing{};
    void observeScroll();
    void expand();
    WINDOWPLACEMENT saved{sizeof(saved)};
    LONG_PTR savedStyle{};
    explicit Window(App& application,std::shared_ptr<Profile> prof):app(application),profile(std::move(prof)),privateMode(profile->transient){}
    bool create(Session session);
    void destroy();
    void requestClose();
    bool owns(HWND child)const;
    void refreshTheme();
    void layout(bool fullRedraw=true);
    void paint(HDC target);
    bool barDirty{},overlayDirty{};
    void draw(bool bar=true,bool overlay=true);
    void drawBar();
    void drawPanel();
    void updateTitle();
    void repaint(bool all=false);
    void tick(ULONGLONG now);
    void setFull(bool window,bool page);
    void leavePageFull();
    void focusPage();
    void focusAddress(bool selectAll=true);
    void submit();
    void dismissEdit(bool focus);
    void toast(Str value,int duration=3400);
    void promptUser(Prompt kind);
    void show(Panel which,int from=0,bool keyboard=false);
    void hide(bool restoreFocus=true);
    void updatePanel(bool reset=false);
    void sheetFocus(int direction);
    void click(int cmd,bool held=false);
    void action(int cmd,bool held=false);
    bool key(UINT vk,bool ctrl,bool shift,bool alt,HWND from,bool dispatch);
    void later(std::function<void(Window&)> job);
    void report(const char* test,Id id=0);
    Id add(Str url={},bool foreground=true);
    void select(Id id,bool keyboard=false);
    void shift(int direction);
    void closeTab(Id id,bool force=false);
    void setZoom(double value);
    void navigate(Id id,const Str& target);
    void stopNavigation();
    void ensure(Id id,std::function<void(bool)> done={});
    HRESULT attach(Id id);
    void cancel(Id id);
    void pageError(Id id,const Str& error,bool crash=false);
    void loadPending(Id id);
    void onStarted(Id id,ICoreWebView2NavigationStartingEventArgs* args);
    void onComplete(Id id,ICoreWebView2NavigationCompletedEventArgs* args);
    void source(Id id);
    void history(Id id);
    void favicon(Id id);
    void tabPreview(Id id);
    void failed(Id id,COREWEBVIEW2_PROCESS_FAILED_KIND kind);
    void retry();
    void popup(Id id,ICoreWebView2NewWindowRequestedEventArgs* args);
    void contextMenu(Id id,ICoreWebView2ContextMenuRequestedEventArgs* args);
    void ask(Id id,ICoreWebView2PermissionRequestedEventArgs* args);
    void answer(bool yes);
    void revoke();
    void deleteSite();
    void offer(Id id,ICoreWebView2DownloadStartingEventArgs* args);
    void chooseFile(std::shared_ptr<Transfer> item);
    void startDownload(std::shared_ptr<Transfer> item,const fs::path& destination);
    void downloadStatus(std::shared_ptr<Transfer> item);
    void stopDownload(const std::shared_ptr<Transfer>& item);
    void onFind(bool reverse=false);
    void stopFind();
    std::shared_ptr<Deferred> defer(Id id,wv::ComPtr<ICoreWebView2Deferral> hold,std::function<void()> deny);
    bool valid(const std::shared_ptr<Deferred>& item);
    bool validPage(Id id,Id gen) const;
    bool isActive(Id id) {return alive && tabs.active() && tabs.active()->id==id;}
    bool networkAllowed(const Str& url)const;
    PageState* view(Id id);
    PageState* current();
    wv::View* web();
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
};
} // namespace glass
