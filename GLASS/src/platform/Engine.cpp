#include "Engine.h"
#include "RuntimeSecurity.h"
#include <WebView2EnvironmentOptions.h>
#include <utility>
namespace glass::wv {
#define CHECK_HR(stmt) do { HRESULT _hr = (stmt); if (FAILED(_hr)) return _hr; } while (0)

void Page::constrain(bool low){
    if(!web || saving==low)return;
    auto v=query<ICoreWebView2_19>(web.Get());
    if(v && SUCCEEDED(v->put_MemoryUsageTargetLevel(low?COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW:
        COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_NORMAL)))saving=low;
}
void Page::show(bool active, RECT bounds) {
    if (!controller) return;
    if(active) {
        constrain(false);
        if(!EqualRect(&region,&bounds) && SUCCEEDED(controller->put_Bounds(bounds)))region=bounds;
    }
    if(visible!=active && SUCCEEDED(controller->put_IsVisible(active)))visible=active;
}
void Page::focus() {
    if (controller) controller->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
}
void Page::close() {
    if (controller) controller->Close();
    web.Reset();
    controller.Reset();
    region={};visible=saving=false;
}
bool supported(const std::wstring& version) {
    int diff = -1;
    #ifdef FERARI_PUBLIC_RELEASE_POLICY
    if(!runtimeSecurity::stableMajor(version)||!runtimeSecurity::sdkBuildCompatible(version,WV_SDK)||!runtimeSecurity::verifiedRuntimeAllowed(version))return false;
    #endif
    return !version.empty() && SUCCEEDED(CompareBrowserVersions(version.c_str(), minimum, &diff)) && diff >= 0;
}
HRESULT create(const std::filesystem::path& root, OnReady done) {
    // Refuse environmental overrides of the executable, flags or profile directory.
    for (auto v : {L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"WEBVIEW2_USER_DATA_FOLDER",
                   L"WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", L"WEBVIEW2_PIPE_FOR_SCRIPT_DEBUGGER",
                   L"WEBVIEW2_RELEASE_CHANNEL_PREFERENCE", L"WEBVIEW2_RELEASE_CHANNELS"})
        if (GetEnvironmentVariableW(v, nullptr, 0)) return E_ACCESSDENIED;
    Text version;
    CHECK_HR(GetAvailableCoreWebView2BrowserVersionString(nullptr, &version.p));
    if (!supported(version.str())) return HRESULT_FROM_WIN32(ERROR_OLD_WIN_VERSION);
    auto opt = Microsoft::WRL::Make<CoreWebView2EnvironmentOptions>();
    if (!opt) return E_OUTOFMEMORY;
    CHECK_HR(opt->put_AllowSingleSignOnUsingOSPrimaryAccount(FALSE));
    CHECK_HR(opt->put_ExclusiveUserDataFolderAccess(TRUE));
    CHECK_HR(opt->put_AreBrowserExtensionsEnabled(FALSE));
    CHECK_HR(opt->put_IsCustomCrashReportingEnabled(TRUE));
    CHECK_HR(opt->put_ReleaseChannels(COREWEBVIEW2_RELEASE_CHANNELS_STABLE));
    return CreateCoreWebView2EnvironmentWithOptions(nullptr, root.c_str(), opt.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
        [done=std::move(done),root](HRESULT hr, ICoreWebView2Environment* value) {
            auto env = query<Environment>(value);
            auto info = query<ICoreWebView2Environment7>(value);
            Text actual, ver;
            std::error_code ec;
            if (SUCCEEDED(hr) && (!env || !info || FAILED(info->get_UserDataFolder(&actual.p))
                    || FAILED(env->get_BrowserVersionString(&ver.p)) || !supported(ver.str())
                    || !std::filesystem::equivalent(root,actual.str(),ec))) hr = E_ACCESSDENIED;
            #ifdef FERARI_PUBLIC_RELEASE_POLICY
            if(SUCCEEDED(hr)&&env){
                // Never show a modal in a WebView2 event callback. The app's
                // normal tick consumes this notification after the event.
                EventRegistrationToken update{};
                auto callback=Callback<ICoreWebView2NewBrowserVersionAvailableEventHandler>(
                    [](ICoreWebView2Environment*,IUnknown*){runtimeSecurity::markRuntimeUpdateAvailable();return S_OK;});
                if(callback)env->add_NewBrowserVersionAvailable(callback.Get(),&update);
            }
            #endif
            done(hr, SUCCEEDED(hr) ? env : ComPtr<Environment>{});
            return S_OK;
        }).Get());
}

bool lockedDown(View* web) {
    ComPtr<ICoreWebView2Settings> settings;
    BOOL messages=TRUE, hosts=TRUE, tools=TRUE;
    return web && SUCCEEDED(web->get_Settings(&settings))
        && SUCCEEDED(settings->get_AreHostObjectsAllowed(&hosts)) && !hosts
        && SUCCEEDED(settings->get_IsWebMessageEnabled(&messages)) && !messages
        && SUCCEEDED(settings->get_AreDevToolsEnabled(&tools)) && !tools;
}

bool setFormPolicy(View* web,bool passwords,bool autofill){
    ComPtr<ICoreWebView2Settings> base;
    ComPtr<ICoreWebView2Profile> profile;
    BOOL priv=TRUE;
    if(!web || FAILED(web->get_Profile(&profile)) || FAILED(profile->get_IsInPrivateModeEnabled(&priv)) ||
       FAILED(web->get_Settings(&base)))return false;
    auto settings=query<ICoreWebView2Settings4>(base.Get());
    BOOL save=!priv && passwords,fill=!priv && autofill;
    BOOL actualSave{},actualFill{};
    return settings && SUCCEEDED(settings->put_IsPasswordAutosaveEnabled(save)) &&
        SUCCEEDED(settings->put_IsGeneralAutofillEnabled(fill)) &&
        SUCCEEDED(settings->get_IsPasswordAutosaveEnabled(&actualSave)) && save==actualSave &&
        SUCCEEDED(settings->get_IsGeneralAutofillEnabled(&actualFill)) && fill==actualFill;
}
static HRESULT secure(Page& p, Hooks hooks) {
    ComPtr<ICoreWebView2> base;
    CHECK_HR(p.controller->put_IsVisible(FALSE));
    CHECK_HR(p.controller->get_CoreWebView2(&base));
    CHECK_HR(base.As(&p.web));
    auto drop = query<ICoreWebView2Controller4>(p.controller.Get());
    if (!drop) return E_NOINTERFACE;
    CHECK_HR(drop->put_AllowExternalDrop(FALSE));
    ComPtr<ICoreWebView2Settings> settings;
    CHECK_HR(p.web->get_Settings(&settings));
    ComPtr<ICoreWebView2Settings4> s;
    CHECK_HR(settings.As(&s));
    CHECK_HR(s->put_AreHostObjectsAllowed(FALSE));
    CHECK_HR(s->put_IsWebMessageEnabled(FALSE));
    CHECK_HR(s->put_AreDevToolsEnabled(FALSE));
    if(!setFormPolicy(p.web.Get(),hooks.passwords,hooks.autofill))return E_ACCESSDENIED;
    CHECK_HR(s->put_IsBuiltInErrorPageEnabled(FALSE));
    CHECK_HR(s->put_IsStatusBarEnabled(FALSE));
    CHECK_HR(s->put_AreBrowserAcceleratorKeysEnabled(FALSE));
    CHECK_HR(s->put_AreDefaultContextMenusEnabled(FALSE));
    auto reputation=query<ICoreWebView2Settings8>(settings.Get());
    if (!reputation) return E_NOINTERFACE;
    CHECK_HR(reputation->put_IsReputationCheckingRequired(TRUE));
    if (!lockedDown(p.web.Get())) return E_ACCESSDENIED;
    EventRegistrationToken t{};
    CHECK_HR(p.web->add_FrameCreated(Callback<ICoreWebView2FrameCreatedEventHandler>(
        [](auto*,ICoreWebView2FrameCreatedEventArgs* args) {
            ComPtr<ICoreWebView2Frame> frame;
            args->get_Frame(&frame);
            auto f=query<ICoreWebView2Frame3>(frame.Get());
            if (!f) return E_NOINTERFACE;
            EventRegistrationToken token{};
            return f->add_PermissionRequested(Callback<ICoreWebView2FramePermissionRequestedEventHandler>(
                [](auto*,auto* event) {
                    event->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
                    auto info=query<ICoreWebView2PermissionRequestedEventArgs3>(event);
                    if (info) info->put_SavesInProfile(FALSE);
                    return event->put_Handled(TRUE);
                }).Get(),&token);
        }).Get(),&t));
    CHECK_HR(p.web->add_ServerCertificateErrorDetected(
        Callback<ICoreWebView2ServerCertificateErrorDetectedEventHandler>(
        [cb=std::move(hooks.badCertificate)](auto*, auto* a) {
            a->put_Action(COREWEBVIEW2_SERVER_CERTIFICATE_ERROR_ACTION_CANCEL);
            if (cb) cb();
            return S_OK;
        }).Get(),&t));
    CHECK_HR(p.web->add_LaunchingExternalUriScheme(
        Callback<ICoreWebView2LaunchingExternalUriSchemeEventHandler>(
        [](auto*,auto* a) { return a->put_Cancel(TRUE); }).Get(),&t));
    CHECK_HR(p.web->add_PermissionRequested(
        Callback<ICoreWebView2PermissionRequestedEventHandler>(
        [cb=std::move(hooks.permission)](auto*,auto* a) {
            a->put_State(COREWEBVIEW2_PERMISSION_STATE_DENY);
            auto v3 = query<ICoreWebView2PermissionRequestedEventArgs3>(a);
            if (v3 && SUCCEEDED(v3->put_SavesInProfile(FALSE)) && cb) cb(a);
            return S_OK;
        }).Get(),&t));
    CHECK_HR(p.web->add_NewWindowRequested(
        Callback<ICoreWebView2NewWindowRequestedEventHandler>(
        [cb=std::move(hooks.popup)](auto*, auto* a) {
            a->put_Handled(TRUE);
            if (cb) cb(a);
            return S_OK;
        }).Get(),&t));
    CHECK_HR(p.web->add_DownloadStarting(
        Callback<ICoreWebView2DownloadStartingEventHandler>(
        [cb=std::move(hooks.download)](auto*,auto* a) {
            a->put_Handled(TRUE);
            if (cb) cb(a); else a->put_Cancel(TRUE);
            return S_OK;
        }).Get(),&t));
    return S_OK;
}

HRESULT makePage(Environment* env, HWND parent, bool inPrivate, Hooks hooks, OnPage done) {
    if (!env || !IsWindow(parent)) return E_INVALIDARG;
    ComPtr<ICoreWebView2ControllerOptions> opts;
    CHECK_HR(env->CreateCoreWebView2ControllerOptions(&opts));
    CHECK_HR(opts->put_IsInPrivateModeEnabled(inPrivate));
    CHECK_HR(opts->put_ProfileName(inPrivate ? L"Transient" : L"Default"));
    return env->CreateCoreWebView2ControllerWithOptions(parent,opts.Get(),
        Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
        [done=std::move(done),hooks=std::move(hooks),inPrivate](HRESULT hr, ICoreWebView2Controller* ctrl) {
            Page p{ctrl,{}};
            if (SUCCEEDED(hr)) hr = ctrl ? secure(p,hooks) : E_FAIL;
            ComPtr<ICoreWebView2Profile> profile;
            BOOL actual{};
            if (SUCCEEDED(hr) && (FAILED(p.web->get_Profile(&profile)) ||
                    FAILED(profile->get_IsInPrivateModeEnabled(&actual)) || !!actual!=inPrivate)) hr=E_ACCESSDENIED;
            if (FAILED(hr)) p.close();
            done(hr,std::move(p));
            return S_OK;
        }).Get());
}
std::vector<std::pair<DWORD,int>> processes(Environment* env) {
    std::vector<std::pair<DWORD,int>> result;
    ComPtr<ICoreWebView2ProcessInfoCollection> c;
    UINT32 count{};
    if (!env || FAILED(env->GetProcessInfos(&c)) || FAILED(c->get_Count(&count))) return result;
    for (UINT32 i=0; i<count; ++i) {
        ComPtr<ICoreWebView2ProcessInfo> item;
        INT32 pid{};
        COREWEBVIEW2_PROCESS_KIND kind{};
        if (SUCCEEDED(c->GetValueAtIndex(i,&item)) && SUCCEEDED(item->get_ProcessId(&pid))
            && SUCCEEDED(item->get_Kind(&kind))) result.emplace_back(pid,static_cast<int>(kind));
    }
    return result;
}
} // namespace glass::wv
