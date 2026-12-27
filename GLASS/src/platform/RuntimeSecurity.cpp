#include "RuntimeSecurity.h"
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <shellapi.h>
#include <json.hpp>
#include <atomic>
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <fstream>
#include <limits>
#include <mutex>

namespace glass::runtimeSecurity {
namespace {
using nlohmann::json;
std::atomic<int> floorMajor{};
std::atomic<std::uint64_t> referenceCheckedAt{};
std::atomic_bool updateNotice{},expiryNotified{},strictReference{},knownProblem{};
constexpr auto sourceHost=L"chromiumdash.appspot.com";
constexpr auto sourcePath=L"/fetch_releases?channel=Stable&platform=Windows&num=10";
constexpr auto officialInstall=L"https://developer.microsoft.com/en-us/microsoft-edge/webview2/";
constexpr auto cacheName=L"WebView2SecurityReference.dat";
constexpr auto cachePrefix="Ferari WebView2 security reference v1\n";
constexpr size_t maxResponse=64*1024;
std::uint64_t nowMs(){
    FILETIME ft{};GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER raw{};raw.LowPart=ft.dwLowDateTime;raw.HighPart=ft.dwHighDateTime;
    constexpr std::uint64_t epoch=116444736000000000ull;
    return raw.QuadPart>epoch?(raw.QuadPart-epoch)/10000:0;
}
struct InternetHandle{
    HINTERNET h{};
    explicit InternetHandle(HINTERNET h):h(h){}
    ~InternetHandle(){if(h)WinHttpCloseHandle(h);}
    InternetHandle(const InternetHandle&)=delete;
    InternetHandle& operator=(const InternetHandle&)=delete;
};
struct ProtectedData{
    DATA_BLOB data{};
    ~ProtectedData(){if(data.pbData){SecureZeroMemory(data.pbData,data.cbData);LocalFree(data.pbData);}}
};
std::optional<std::uint64_t> parseUint(std::string_view s){
    if(s.empty()||s.size()>20)return {};
    std::uint64_t value{};auto parsed=std::from_chars(s.data(),s.data()+s.size(),value);
    return parsed.ec==std::errc{}&&parsed.ptr==s.data()+s.size()?std::optional(value):std::nullopt;
}
std::optional<Reference> readCache(const std::filesystem::path& file){
    // Reject symlinks/reparse points, oversized or malformed cache files.
    const HANDLE f=CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return {};
    BY_HANDLE_FILE_INFORMATION info{};std::array<BYTE,4096> encrypted{};DWORD n{};
    bool ok=GetFileInformationByHandle(f,&info)&&!(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))&&
        info.nFileSizeHigh==0&&info.nFileSizeLow>0&&info.nFileSizeLow<=encrypted.size()&&
        ReadFile(f,encrypted.data(),info.nFileSizeLow,&n,nullptr)&&n==info.nFileSizeLow;
    CloseHandle(f);if(!ok)return {};
    DATA_BLOB input{n,encrypted.data()};ProtectedData output;
    if(!CryptUnprotectData(&input,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&output.data))return {};
    auto s=std::string_view(reinterpret_cast<char*>(output.data.pbData),output.data.cbData);
    if(!s.starts_with(cachePrefix))return {};
    s.remove_prefix(std::char_traits<char>::length(cachePrefix));auto line=s.find('\n');if(line==s.npos)return {};
    auto major=parseUint(s.substr(0,line)),when=parseUint(s.substr(line+1));
    if(!major||*major==0||*major>9999||!when)return {};
    return Reference{int(*major),*when};
}
bool saveCache(const std::filesystem::path& file,Reference ref){
    const std::string raw=std::string(cachePrefix)+std::to_string(ref.chromiumMajor)+'\n'+std::to_string(ref.checkedAtMs);
    DATA_BLOB in{DWORD(raw.size()),reinterpret_cast<BYTE*>(const_cast<char*>(raw.data()))};ProtectedData out;
    if(!CryptProtectData(&in,L"Ferari public Chromium security reference",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.data))return false;
    // A per-process name and CREATE_NEW prevent clobbering other files.
    auto tmp=file;tmp+=L"."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(GetTickCount64())+L".tmp";
    const HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    DWORD wrote{};const bool ok=WriteFile(f,out.data.pbData,out.data.cbData,&wrote,nullptr)&&wrote==out.data.cbData&&FlushFileBuffers(f);
    CloseHandle(f);
    if(ok&&MoveFileExW(tmp.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
    DeleteFileW(tmp.c_str());return false;
}
std::optional<int> fetchCurrentMajor(std::uint64_t now){
    // The only request is a fixed HTTPS GET for public Windows Stable release
    // metadata. Never attach user agent version details, account data, page
    // data, cookies, credentials, local identifiers or request-body content.
    InternetHandle session(WinHttpOpen(L"",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    if(!session.h||!WinHttpSetTimeouts(session.h,3000,3000,3000,4000))return {};
    InternetHandle conn(WinHttpConnect(session.h,sourceHost,INTERNET_DEFAULT_HTTPS_PORT,0));
    if(!conn.h)return {};
    const wchar_t* accepted[]={L"application/json",nullptr};
    InternetHandle request(WinHttpOpenRequest(conn.h,L"GET",sourcePath,nullptr,WINHTTP_NO_REFERER,accepted,WINHTTP_FLAG_SECURE));
    if(!request.h)return {};
    DWORD disable=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_AUTHENTICATION;
    DWORD autologon=WINHTTP_AUTOLOGON_SECURITY_LEVEL_HIGH;
    if(!WinHttpSetOption(request.h,WINHTTP_OPTION_DISABLE_FEATURE,&disable,sizeof(disable))||
       !WinHttpSetOption(request.h,WINHTTP_OPTION_AUTOLOGON_POLICY,&autologon,sizeof(autologon)))return {};
    if(!WinHttpSendRequest(request.h,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0)||
       !WinHttpReceiveResponse(request.h,nullptr))return {};
    DWORD status{},size=sizeof(status);
    if(!WinHttpQueryHeaders(request.h,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&size,WINHTTP_NO_HEADER_INDEX)||status!=200)return {};
    std::string body;std::array<char,4096> chunk{};
    const auto began=GetTickCount64();
    while(true){
        if(GetTickCount64()-began>8000)return {};
        DWORD n{};
        if(!WinHttpReadData(request.h,chunk.data(),DWORD(chunk.size()),&n))return {};
        if(!n)break;
        if(body.size()+n>maxResponse)return {};
        body.append(chunk.data(),n);
    }
    return currentWindowsStableMajor(body,now);
}
void installNotice(std::wstring_view installed,std::optional<int> required){
    std::wstring text=L"Ferari не может безопасно открыть страницы: требуется актуальная стабильная среда Microsoft Edge WebView2 Evergreen.\n";
    if(!installed.empty())text+=L"Установленная версия: "+std::wstring(installed)+L".\n";
    if(required)text+=L"Требуемая основная версия: не ниже "+std::to_wstring(*required)+L".\n";
    text+=L"Обновите или установите среду с официального сайта Microsoft (developer.microsoft.com/en-us/microsoft-edge/webview2/), затем снова запустите Ferari. Если обновление уже установлено, достаточно перезапуска. Открыть страницу загрузки?";
    if(MessageBoxW(nullptr,text.c_str(),L"Ferari — безопасность браузера",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES)
        ShellExecuteW(nullptr,L"open",officialInstall,nullptr,nullptr,SW_SHOWNORMAL);
}
}
std::optional<int> stableMajor(std::wstring_view version){
    // WebView2 reports a channel suffix for preview browsers; exact four-part
    // numeric version is required for installed stable Evergreen Runtime.
    if(version.empty()||version.size()>32)return {};
    int major{},components=0;size_t begin=0;
    while(begin<=version.size()){
        auto end=version.find(L'.',begin);if(end==version.npos)end=version.size();
        if(end==begin||end-begin>7)return {};
        int value=0;for(size_t i=begin;i<end;++i){
            const auto c=version[i];if(c<L'0'||c>L'9')return {};
            value=value*10+int(c-L'0');
        }
        if(!components)major=value;++components;
        if(end==version.size())break;
        begin=end+1;
    }
    if(components!=4||major<=0||major>9999)return {};return major;
}
bool sdkBuildCompatible(std::wstring_view runtime,std::wstring_view sdk){
    if(!stableMajor(runtime)||!stableMajor(sdk))return false;
    const auto build=[](std::wstring_view version){
        const auto first=version.find(L'.'),second=version.find(L'.',first+1),third=version.find(L'.',second+1);
        int result=0;for(size_t i=second+1;i<third;++i)result=result*10+int(version[i]-L'0');
        return result;
    };
    // A release SDK's API availability is guaranteed by an equal-or-newer
    // runtime build component (Microsoft WebView2 versioning documentation).
    return build(runtime)>=build(sdk)&&build(sdk)>0;
}
std::optional<int> currentWindowsStableMajor(std::string_view releaseJson,std::uint64_t now){
    if(releaseJson.empty()||releaseJson.size()>maxResponse||now==0)return {};
    try{
        const auto root=json::parse(releaseJson);
        if(!root.is_array()||root.empty()||root.size()>100)return {};
        int highest=0;
        for(const auto& r:root){
            if(!r.is_object()||r.value("channel",std::string{})!="Stable"||r.value("platform",std::string{})!="Windows")continue;
            if(!r.contains("milestone")||!r["milestone"].is_number_integer()||!r.contains("time")||!r["time"].is_number_integer()||
               !r.contains("version")||!r["version"].is_string())continue;
            const auto major=r["milestone"].get<std::int64_t>(),published=r["time"].get<std::int64_t>();
            if(major<=0||major>9999||published<=0)continue;
            // Stale/future data cannot certify the current release window.
            const auto ts=std::uint64_t(published);
            if(ts>now+dayMs||(ts<=now&&now-ts>45*dayMs))continue;
            const auto s=r["version"].get<std::string>();
            if(s.empty()||s.size()>32)continue;
            std::wstring wide(s.begin(),s.end());const auto actual=stableMajor(wide);
            if(!actual||*actual!=major)continue;
            highest=std::max(highest,int(major));
        }
        if(highest)return highest;
    }catch(...){}
    return {};
}
bool referenceFresh(Reference r,std::uint64_t now){
    return r.chromiumMajor>0&&r.chromiumMajor<=9999&&r.checkedAtMs>0&&now>=r.checkedAtMs&&now-r.checkedAtMs<=maxReferenceAgeMs;
}
bool withinStoreEngineWindow(std::wstring_view installed,Reference ref,std::uint64_t now){
    const auto major=stableMajor(installed);
    return major&&referenceFresh(ref,now)&&*major>=std::max(1,ref.chromiumMajor-2);
}
std::optional<int> fetchCurrentWindowsStableMajor(){return fetchCurrentMajor(nowMs());}
void offerOfficialRuntimeInstall(std::wstring_view installed){installNotice(installed,{});}
bool verifyBeforeBrowsing(const std::filesystem::path& profile,std::wstring_view installed){
    if(!stableMajor(installed)){installNotice(installed,{});return false;}
    auto cache=profile/cacheName;auto now=nowMs();auto ref=readCache(cache);
    if(!ref||!referenceFresh(*ref,now)){
        // Consent is not presumed. A user may refuse the network check. No
        // web pages can run under an unverifiable release baseline in that case.
        if(MessageBoxW(nullptr,L"Для проверки безопасности Ferari нужно узнать актуальную стабильную версию Chromium. "
          L"Будет выполнен один HTTPS-запрос к chromiumdash.appspot.com за публичными сведениями о релизах Windows. "
          L"Запрос не включает ваши вкладки, сообщения, учётные данные или версию устройства; сервер увидит обычное сетевое подключение. "
          L"Результат сохранится на этом устройстве на срок до 7 дней.\n\nПроверить сейчас? "
          L"Без актуальной проверки страницы не будут открыты.",L"Ferari — проверка движка",MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2)!=IDYES)return false;
        auto major=fetchCurrentMajor(now);
        if(!major){
            MessageBoxW(nullptr,L"Не удалось получить свежие данные о стабильном Chromium. Страницы не открывались. "
              L"Проверьте подключение или параметры сети и повторите запуск Ferari.",L"Ferari — проверка недоступна",MB_OK|MB_ICONWARNING);
            return false;
        }
        now=nowMs();ref=Reference{std::max(*major,ref?ref->chromiumMajor:0),now};
        // A successful network check may be used for this process if saving the
        // public-only reference is unavailable; it never becomes silent consent.
        saveCache(cache,*ref);
    }
    if(!withinStoreEngineWindow(installed,*ref,now)){installNotice(installed,std::max(1,ref->chromiumMajor-2));return false;}
    floorMajor.store(std::max(1,ref->chromiumMajor-2));referenceCheckedAt.store(ref->checkedAtMs);strictReference.store(true);return true;
}
bool enforceKnownReference(const std::filesystem::path& profile,std::wstring_view installed){
    const auto prev=readCache(profile/cacheName);
    if(!prev)return true;
    floorMajor.store(std::max(1,prev->chromiumMajor-2));
    if(verifiedRuntimeAllowed(installed))return true;
    knownProblem.store(true);installNotice(installed,floorMajor.load());return false;
}
void checkOnUserRequest(const std::filesystem::path& profile,std::wstring_view runningRuntime){
    if(MessageBoxW(nullptr,L"Проверить стабильный Chromium сейчас? Будет выполнен один HTTPS-запрос к публичному каталогу Chromium Dash. "
      L"Запрос не включает вкладки, сообщения, учётные данные или параметры устройства; сервер видит обычное сетевое подключение.",
      L"Ferari — безопасность браузера",MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2)!=IDYES)return;
    const auto major=fetchCurrentWindowsStableMajor();
    if(!major){MessageBoxW(nullptr,L"Свежие сведения недоступны. Актуальность движка не подтверждена; повторите проверку позже.",
       L"Ferari — проверка недоступна",MB_OK|MB_ICONWARNING);return;}
    const auto cache=profile/cacheName;const auto prev=readCache(cache);
    const Reference ref{std::max(*major,prev?prev->chromiumMajor:0),nowMs()};
    const bool saved=saveCache(cache,ref);
    const int floor=std::max(1,ref.chromiumMajor-2);
    floorMajor.store(floor);referenceCheckedAt.store(ref.checkedAtMs);
    const bool compatible=withinStoreEngineWindow(runningRuntime,ref,ref.checkedAtMs);
    knownProblem.store(!compatible);
    if(!compatible){installNotice(runningRuntime,floor);return;}
    const auto text=L"Версия WebView2: "+std::wstring(runningRuntime)+
      L".\nАктуальный стабильный Chromium: "+std::to_wstring(*major)+
      L".\nОсновная версия находится в допустимом диапазоне. Исправления безопасности поступают с обновлениями Microsoft Evergreen. "+
      (saved?std::wstring(L""):std::wstring(L"Не удалось сохранить результат локально."));
    MessageBoxW(nullptr,text.c_str(),L"Ferari — результат проверки",MB_OK|MB_ICONINFORMATION);
}
bool knownRuntimeProblem(){return knownProblem.load();}
bool verifiedRuntimeAllowed(std::wstring_view installed){
    const int floor=floorMajor.load();if(!floor)return true;
    const auto major=stableMajor(installed);return major&&*major>=floor;
}
void markRuntimeUpdateAvailable(){updateNotice.store(true);}
bool consumeRuntimeUpdateNotice(){return updateNotice.exchange(false);}
bool consumeReferenceExpiryNotice(){
    const auto stamp=referenceCheckedAt.load();if(!strictReference.load()||!stamp||expiryNotified.load())return false;
    const auto now=nowMs();
    return (now<stamp||now-stamp>maxReferenceAgeMs)&&!expiryNotified.exchange(true);
}
}
