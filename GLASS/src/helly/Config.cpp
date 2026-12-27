#include "Json.h"
#include <windows.h>
#include <wincrypt.h>
#include <objbase.h>
#include <fstream>

namespace glass::helly {
namespace {
constexpr std::pair<Protocol,const wchar_t*> officialEndpoints[]{
    {Protocol::chat,L"https://api.openai.com/v1/chat/completions"},
    {Protocol::responses,L"https://api.openai.com/v1/responses"},
    {Protocol::messages,L"https://api.anthropic.com/v1/messages"},
    {Protocol::gemini,L"https://generativelanguage.googleapis.com/v1beta/models/{model}:generateContent"}
};
#ifdef GLASS_MAIL_FIXTURE
bool fixtureServer(const Str& s){
    auto u=parse(L"https://"+s);
    return u && u->host==L"127.0.0.1" && !u->port.empty() && u->tail.empty() && std::stoul(u->port.substr(1))>=1024;
}
#endif
bool mailbox(const Str& s){
    auto at=s.find(L'@');
    if(s.size()>254 || !at || at==Str::npos || at>64 || s.front()==L'.' || s[at-1]==L'.' ||
       s.find(L"..")!=Str::npos || s.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_+.-",0)<at)return false;
    auto domain=s.substr(at+1);
    return !domain.empty() && domain.front()!=L'.' && domain.back()!=L'.' &&
           domain.find(L'.')!=Str::npos && lower(domain).find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789.-")==Str::npos;
}
struct LocalData {
    DATA_BLOB b{};
    ~LocalData(){if(b.pbData){SecureZeroMemory(b.pbData,b.cbData);LocalFree(b.pbData);}}
};
}
ApiProfile::~ApiProfile(){SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));}
ApiProfile Config::profile(int slot)const{
    if(slot<0||slot>=profileCount)return {};
    if(slot==activeProfile)return {protocol,endpoint,model,key,fallbackModel};
    return saved[slot];
}
void Config::clearInactive(){
    for(auto& p:saved){SecureZeroMemory(p.key.data(),p.key.size()*sizeof(wchar_t));p={};}
}
bool Config::selectProfile(int slot){
    if(slot<0||slot>=profileCount||activeProfile<0||activeProfile>=profileCount)return false;
    if(slot==activeProfile)return true;
    auto next=saved[slot];
    auto previous=profile(activeProfile);
    auto address=parse(previous.endpoint);
    if(!previous.key.empty()||(!previous.model.empty()&&address&&(address->host==L"127.0.0.1"||address->host==L"[::1]")))
        saved[activeProfile]=previous;
    SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
    key=next.key;endpoint=next.endpoint;model=next.model;protocol=next.protocol;fallbackModel=next.fallbackModel;
    SecureZeroMemory(saved[slot].key.data(),saved[slot].key.size()*sizeof(wchar_t));
    saved[slot]={};activeProfile=slot;
    revokeTransfers();safeAutonomy=false;
    return true;
}
bool Config::eraseProfile(int slot){
    if(slot<0||slot>=profileCount)return false;
    if(slot==activeProfile){
        SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));key.clear();
        endpoint.clear();model.clear();fallbackModel.clear();protocol=Protocol::chat;
        revokeTransfers();safeAutonomy=false;
    }else{
        auto& p=saved[slot];SecureZeroMemory(p.key.data(),p.key.size()*sizeof(wchar_t));p={};
    }
    return true;
}
Config::~Config(){
    SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
    SecureZeroMemory(secret.data(),secret.size()*sizeof(wchar_t));
}
Str newId(){
    GUID g{};wchar_t id[39]{};
    if(FAILED(CoCreateGuid(&g)) || !StringFromGUID2(g,id,39))return {};
    return lower(Str(id+1,36));
}
Str wide(std::string_view s){
    if(s.empty() || s.size()>4*1024*1024 || s.find('\0')!=s.npos)return {};
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    Str out(n,L' ');
    if(!n || MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),out.data(),n)!=n)return {};
    return out;
}
void Config::preset(Protocol p){
    protocol=p;
    fallbackModel.clear();
    for(const auto& [kind,url]:officialEndpoints)if(kind==p){endpoint=url;break;}
}
void Config::editApiConnection(Str endpointText,Str modelText,Str enteredKey){
    mode=Mode::api;useOAuth=false;
    const auto edited=trim(endpointText);
    const bool moved=endpoint!=edited;
    if(moved){
        // A genuinely new custom endpoint defaults to Chat Completions.
        // Never infer a vendor from a substring or change the actual URL.
        protocol=Protocol::chat;
        for(const auto& [kind,url]:officialEndpoints)if(edited==url){protocol=kind;break;}
        fallbackModel.clear();
    }
    if(moved||model!=trim(modelText)){providerConsentScope.clear();contextConsentScope.clear();}
    endpoint=edited;model=trim(modelText);
    auto supplied=trim(enteredKey);
    SecureZeroMemory(enteredKey.data(),enteredKey.size()*sizeof(wchar_t));
    if(moved||!supplied.empty()||key.empty()){
        SecureZeroMemory(key.data(),key.size()*sizeof(wchar_t));
        key=std::move(supplied);
    }
}
void Config::openRouterPreset(){
    mode=Mode::api; protocol=Protocol::chat;
    endpoint=L"https://openrouter.ai/api/v1/chat/completions";
    fallbackModel.clear();
}
void Config::mailPreset(const Str& owner){
    mode=Mode::mail;fullMode=false;sender=trim(owner);recipient=L"helly@example.invalid";
    smtp=L"smtp.gmail.com:465";imap=L"imap.gmail.com:993";
}
Str normalizeMailPassword(const Str& secret){
    Str normalized;
    if(secret.size()>32)return {};
    for(auto c:secret){
        if(c==L' ')continue;
        if(!((c>=L'a'&&c<=L'z')||(c>=L'A'&&c<=L'Z')||(c>=L'0'&&c<=L'9')))return {};
        normalized+=c;
    }
    if(normalized.size()!=16)return {};
    return normalized;
}
Str Config::transferScope()const{
    if(mode!=Mode::api||endpoint.empty()||model.empty())return {};
    // Length prefixes prevent delimiter collisions even for custom model names.
    const auto part=[](const Str& x){return std::to_wstring(x.size())+L":"+x;};
    return std::to_wstring(int(protocol))+L":"+part(endpoint)+part(model)+part(fallbackModel);
}
bool Config::providerDisclosureAccepted()const{
    const auto scope=transferScope();return !scope.empty()&&providerConsentScope==scope;
}
bool Config::contextDisclosureAccepted()const{
    const auto scope=transferScope();return !scope.empty()&&contextConsentScope==scope;
}
void Config::revokeTransfers(){
    providerConsentScope.clear();contextConsentScope.clear();autoContext=fullMode=false;
}
bool Config::isOpenRouter()const{
    return mode==Mode::api && protocol==Protocol::chat && endpoint==L"https://openrouter.ai/api/v1/chat/completions";
}
bool Config::rememberShortcut(Str name,Str url){
    NavigationShortcut next{trim(name),trim(url)};
    if(!validNavigationShortcut(next))return false;
    for(auto& current:shortcuts)if(lower(current.name)==lower(next.name)){current=std::move(next);return true;}
    if(shortcuts.size()>=32)return false;
    shortcuts.push_back(std::move(next));return true;
}
Str Config::destination()const{
    if(mode==Mode::mail)return recipient;
    auto u=parse(endpoint);return u?u->host+u->port:Str{};
}
Str Config::validate()const{
    if(shortcuts.size()>32)return L"Слишком много сохранённых ссылок.";
    for(const auto& shortcut:shortcuts)if(!validNavigationShortcut(shortcut))return L"Проверьте сохранённую ссылку на канал.";
    if(mode==Mode::mail){
#ifndef GLASS_MAIL_FIXTURE
        // Public release: the mail bridge is disabled before initialization or transport.
        return L"Mail transport is disabled in this public build. Use an API provider instead.";
#else
        if(!mailbox(sender) || !lower(sender).ends_with(L"@gmail.com"))return L"Укажите подтверждённый адрес Gmail.";
        if(lower(recipient)!=L"helly@example.invalid")return L"Для этого подключения доступен только адрес Хелли helly@example.invalid.";
        if(useOAuth)return {};
        auto normalized=normalizeMailPassword(secret);
        bool passwordOk=!normalized.empty();SecureZeroMemory(normalized.data(),normalized.size()*sizeof(wchar_t));
        if(!passwordOk)return L"Укажите 16-символьный пароль приложения Gmail, не обычный пароль.";
        bool service=smtp==L"smtp.gmail.com:465" && imap==L"imap.gmail.com:993";
#ifdef GLASS_MAIL_FIXTURE
        // Test executable only, never linked into Ferari; local TLS fixture.
        service=service || (lower(sender)==L"fixture@gmail.com" && fixtureServer(smtp) && fixtureServer(imap));
#endif
        if(!service)return L"Почтовый режим использует только защищённые серверы Gmail.";
        return {};
#endif
    }
    auto u=parse(endpoint);
    bool local=u && (u->host==L"127.0.0.1" || u->host==L"[::1]");
    if(!u || endpoint.size()>1536 || endpoint.find_first_of(L"?# \t")!=Str::npos ||
       (u->scheme!=L"https" && !local) ||
       (u->host!=L"[::1]" && u->host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789.-")!=Str::npos))
        return L"Нужен полный HTTPS-адрес API без параметров и ключа.";
    if(model.empty() || model.size()>180 || model.find_first_not_of(
            L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789/_.:-@")!=Str::npos ||
       model.find(L"..")!=Str::npos || (protocol==Protocol::gemini && model.find(L'/')!=Str::npos))
        return L"Введите идентификатор модели.";
    if(!fallbackModel.empty() && (!isOpenRouter() || fallbackModel==model || fallbackModel.size()>180 ||
          fallbackModel.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789/_.:-@")!=Str::npos ||
          fallbackModel.find(L"..")!=Str::npos || !fallbackModel.ends_with(L":free")))
        return L"Резервная модель должна быть другой бесплатной моделью OpenRouter (:free).";
    if((!local && key.empty()) || key.size()>4096 || std::any_of(key.begin(),key.end(),[](auto c){return c<33 || c>126;}))
        return L"Проверьте ключ API.";
    return {};
}
bool Config::save(const std::filesystem::path& dir)const{
    try {
        Json obj={{"version",1},{"mode",int(mode)},{"protocol",int(protocol)},{"endpoint",utf8(endpoint)},
            {"model",utf8(model)},{"fallbackModel",utf8(fallbackModel)},{"useOAuth",useOAuth},{"autoContext",autoContext},{"safeAutonomy",safeAutonomy},{"fullMode",fullMode},{"key",utf8(key)},{"sender",utf8(sender)},{"recipient",utf8(recipient)},
            {"smtp",utf8(smtp)},{"imap",utf8(imap)},{"secret",utf8(secret)}};
        if(activeProfile<0||activeProfile>=profileCount)return false;
        obj["providerConsentScope"]=providerDisclosureAccepted()?utf8(providerConsentScope):std::string{};
        obj["contextConsentScope"]=contextDisclosureAccepted()?utf8(contextConsentScope):std::string{};
        obj["level"]=int(level);
        obj["activeProfile"]=activeProfile;
        obj["profiles"]=Json::array();
        for(int i=0;i<profileCount;++i){
            const auto& p=saved[i];
            if(i==activeProfile||p.endpoint.empty())continue;
            Config check;
            check.protocol=p.protocol;check.endpoint=p.endpoint;check.model=p.model;check.key=p.key;check.fallbackModel=p.fallbackModel;
            if(!check.validate().empty())return false;
            obj["profiles"].push_back({{"slot",i},{"protocol",int(p.protocol)},{"endpoint",utf8(p.endpoint)},
                {"model",utf8(p.model)},{"key",utf8(p.key)},{"fallbackModel",utf8(p.fallbackModel)}});
        }
        obj["shortcuts"]=Json::array();
        for(const auto& shortcut:shortcuts){
            if(!validNavigationShortcut(shortcut) || obj["shortcuts"].size()>=32)return false;
            obj["shortcuts"].push_back({{"name",utf8(shortcut.name)},{"url",utf8(shortcut.url)}});
        }
        auto raw=obj.dump();
        DATA_BLOB in{DWORD(raw.size()),reinterpret_cast<BYTE*>(raw.data())};
        LocalData out;
        auto ok=CryptProtectData(&in,L"GLASS Helly 1",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.b);
        SecureZeroMemory(raw.data(),raw.size());
        if(!ok)return false;
        if(out.b.cbData>65536)return false;
        auto tag=newId();
        if(tag.empty())return false;
        auto tmp=dir/(L"Helly."+tag+L".tmp"),dst=dir/L"Helly.dat";
        auto f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return false;
        DWORD n{};
        ok=WriteFile(f,out.b.pbData,out.b.cbData,&n,nullptr) && n==out.b.cbData && FlushFileBuffers(f);
        CloseHandle(f);
        if(ok && MoveFileExW(tmp.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(tmp.c_str());
    }catch(...) {}
    return false;
}
bool Config::load(const std::filesystem::path& dir){
    try {
        auto path=dir/L"Helly.dat";
        auto flags=GetFileAttributesW(path.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES || (flags&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
        std::ifstream input(path,std::ios::binary|std::ios::ate);
        auto n=input.tellg();
        if(!input || n<=0 || n>65536)return false;
        std::vector<BYTE> bytes(static_cast<size_t>(n));
        if(!input.seekg(0).read(reinterpret_cast<char*>(bytes.data()),n))return false;
        DATA_BLOB in{DWORD(bytes.size()),bytes.data()};LocalData out;
        if(!CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.b))return false;
        auto obj=decode({reinterpret_cast<char*>(out.b.pbData),out.b.cbData});
        if(number(obj,"version")!=1)return false;
        level=Level(std::clamp(number(obj,"level",int(Level::multitask)),0,2));
        activeProfile=number(obj,"activeProfile",0);
        if(activeProfile<0||activeProfile>=profileCount)return false;
        clearInactive();
        if(obj.contains("profiles")){
            if(!obj["profiles"].is_array()||obj["profiles"].size()>=profileCount)return false;
            for(const auto& item:obj["profiles"]){
                auto i=number(item,"slot",-1),proto=number(item,"protocol",-1);
                if(i<0||i>=profileCount||i==activeProfile||!saved[i].endpoint.empty()||proto<0||proto>3)return false;
                Config check;
                check.protocol=Protocol(proto);check.endpoint=field(item,"endpoint");check.model=field(item,"model");
                check.key=field(item,"key");check.fallbackModel=field(item,"fallbackModel");
                if(!check.validate().empty())return false;
                saved[i]=check.profile(0);
            }
        }
        mode=Mode(std::clamp(number(obj,"mode"),0,1));
        protocol=Protocol(std::clamp(number(obj,"protocol"),0,3));
        endpoint=field(obj,"endpoint");model=field(obj,"model");key=field(obj,"key");fallbackModel=field(obj,"fallbackModel");
        providerConsentScope=field(obj,"providerConsentScope");contextConsentScope=field(obj,"contextConsentScope");
        if(!providerDisclosureAccepted())providerConsentScope.clear();
        if(!contextDisclosureAccepted())contextConsentScope.clear();
        useOAuth=obj.contains("useOAuth") && obj["useOAuth"].is_boolean() && obj["useOAuth"].get<bool>();
        autoContext=obj.contains("autoContext") && obj["autoContext"].is_boolean() && obj["autoContext"].get<bool>();
        safeAutonomy=obj.contains("safeAutonomy") && obj["safeAutonomy"].is_boolean() && obj["safeAutonomy"].get<bool>();
        fullMode=mode==Mode::api&&level==Level::multitask&&autoContext&&safeAutonomy&&obj.contains("fullMode")&&obj["fullMode"].is_boolean()&&obj["fullMode"].get<bool>();
        shortcuts.clear();
        if(obj.contains("shortcuts") && obj["shortcuts"].is_array() && obj["shortcuts"].size()<=32){
            for(const auto& item:obj["shortcuts"]){
                if(!item.is_object())continue;
                NavigationShortcut s{field(item,"name"),field(item,"url")};
                if(!validNavigationShortcut(s))continue;
                // Ambiguous corrupt/duplicate entries never grant authority.
                if(std::any_of(shortcuts.begin(),shortcuts.end(),[&](const auto& existing){return lower(existing.name)==lower(s.name);})){
                    shortcuts.clear();break;
                }
                shortcuts.push_back(std::move(s));
            }
        }
        sender=field(obj,"sender");recipient=field(obj,"recipient");secret=field(obj,"secret");
        smtp=field(obj,"smtp");imap=field(obj,"imap");
        return true;
    }catch(...){return false;}
}
}
