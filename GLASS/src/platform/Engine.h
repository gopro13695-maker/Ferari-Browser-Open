#pragma once
#include <windows.h>
#include <wrl.h>
#include <WebView2.h>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace glass::wv {
using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;
using View = ICoreWebView2_18;
using Environment = ICoreWebView2Environment10;
struct Text {
    LPWSTR p{};
    Text() = default;
    Text(const Text&) = delete;
    ~Text() { CoTaskMemFree(p); }
    std::wstring str() const { return p ? p : L""; }
};
template<class T, class U> ComPtr<T> query(U* u) {
    ComPtr<T> p;
    if (u) u->QueryInterface(IID_PPV_ARGS(&p));
    return p;
}
struct Page {
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<View> web;
    RECT region{};
    bool visible{},saving{};
    void constrain(bool low);
    void close();
    void show(bool visible, RECT bounds);
    void focus();
};
struct Hooks {
    bool passwords{},autofill{};
    std::function<void()> badCertificate;
    std::function<void(ICoreWebView2PermissionRequestedEventArgs*)> permission;
    std::function<void(ICoreWebView2NewWindowRequestedEventArgs*)> popup;
    std::function<void(ICoreWebView2DownloadStartingEventArgs*)> download;
};
using OnReady = std::function<void(HRESULT, ComPtr<Environment>)>;
using OnPage = std::function<void(HRESULT, Page)>;
inline constexpr auto minimum = L"132.0.2957.0";
bool supported(const std::wstring& version);
HRESULT create(const std::filesystem::path& root, OnReady done);
HRESULT makePage(Environment* env, HWND parent, bool inPrivate, Hooks hooks, OnPage done);
bool lockedDown(View* web);
bool setFormPolicy(View* web,bool passwords,bool autofill);
std::vector<std::pair<DWORD, int>> processes(Environment* env);
} // namespace glass::wv
