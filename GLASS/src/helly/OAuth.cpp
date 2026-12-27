#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <bcrypt.h>
#include <wincrypt.h>
#include <curl/curl.h>
#include "Json.h"
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <chrono>

namespace glass::helly {
namespace {
constexpr auto scopeSend=L"https://www.googleapis.com/auth/gmail.send";
constexpr auto scopeRead=L"https://www.googleapis.com/auth/gmail.readonly";
constexpr auto authUrl="https://accounts.google.com/o/oauth2/v2/auth";
constexpr auto tokenUrl="https://oauth2.googleapis.com/token";
constexpr auto revokeUrl="https://oauth2.googleapis.com/revoke";
constexpr auto profileUrl="https://gmail.googleapis.com/gmail/v1/users/me/profile?fields=emailAddress";
using Clock=std::chrono::steady_clock;
template<class S> void wipe(S& s){if(!s.empty())SecureZeroMemory(s.data(),s.size()*sizeof(typename S::value_type));s.clear();}
struct Secret {std::string value;~Secret(){wipe(value);}};
struct WideSecret {Str value;~WideSecret(){wipe(value);}};
struct Blob {DATA_BLOB b{};~Blob(){if(b.pbData){SecureZeroMemory(b.pbData,b.cbData);LocalFree(b.pbData);}}};
bool asciiToken(std::wstring_view s,size_t limit=4096){return !s.empty()&&s.size()<=limit&&std::all_of(s.begin(),s.end(),[](wchar_t c){return c>=33&&c<=126;});}
bool clientValid(const GoogleOAuth& c){
    return asciiToken(c.clientId,256)&&c.clientId.ends_with(L".apps.googleusercontent.com")&&c.clientId.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_")==Str::npos&&asciiToken(c.clientSecret,256);
}
bool ownerValid(std::wstring_view s){
    if(s.size()<11||s.size()>254||!s.ends_with(L"@gmail.com"))return false;
    auto at=s.find(L'@');
    return at>0&&at<=64&&s.substr(0,at).find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789._+-")==Str::npos;
}
std::string base64url(std::string_view bytes){
    static constexpr char chars[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;unsigned x=0;int bits=0;
    for(unsigned char c:bytes){x=(x<<8)|c;bits+=8;while(bits>=6){bits-=6;out+=chars[(x>>bits)&63];}}
    if(bits)out+=chars[(x<<(6-bits))&63];return out;
}
std::string randomToken(){
    unsigned char b[32]{};
    if(BCryptGenRandom(nullptr,b,sizeof b,BCRYPT_USE_SYSTEM_PREFERRED_RNG)<0)return {};
    auto out=base64url({reinterpret_cast<char*>(b),sizeof b});SecureZeroMemory(b,sizeof b);return out;
}
std::string urlEncode(std::string_view s){
    static constexpr char h[]="0123456789ABCDEF";std::string o;
    for(unsigned char c:s)if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')o+=char(c);else{o+='%';o+=h[c>>4];o+=h[c&15];}
    return o;
}
std::string form(std::initializer_list<std::pair<std::string_view,std::string_view>> p){
    std::string o;for(auto [k,v]:p){if(!o.empty())o+='&';o+=k;o+='=';o+=urlEncode(v);}return o;
}
std::optional<std::string> decodeUrl(std::string_view s){
    std::string x;auto hex=[](char c)->int{if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;};
    for(size_t i=0;i<s.size();++i){unsigned char c=s[i];if(c=='%'){if(i+2>=s.size())return {};int a=hex(s[++i]),b=hex(s[++i]);if(a<0||b<0)return {};c=static_cast<unsigned char>(a*16+b);}else if(c=='+')c=' ';if(c<32||c==127)return {};x+=char(c);}return x;
}
std::optional<std::map<std::string,std::string>> params(std::string_view query){
    std::map<std::string,std::string> p;
    while(!query.empty()){auto end=query.find('&');auto segment=query.substr(0,end);auto split=segment.find('=');if(split==segment.npos)return {};
        auto k=decodeUrl(segment.substr(0,split)),v=decodeUrl(segment.substr(split+1));
        if(!k||!v||k->empty()||!p.emplace(*k,*v).second)return {};
        if(end==query.npos)break;query.remove_prefix(end+1);
    }return p;
}
struct Http {long status{};Secret body;bool success=false;};
size_t append(char* b,size_t s,size_t n,void* p){auto& out=*static_cast<std::string*>(p);size_t count=s*n;if(count>262144||out.size()>262144-count)return 0;out.append(b,count);return count;}
int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<Job*>(p)->cancelled?1:0;}
Http http(const char* url,Job& job,const std::string* post=nullptr,const Str* access=nullptr){
    Http r;if(job.cancelled)return r;
    static const bool ready=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;if(!ready)return r;
    auto* c=curl_easy_init();if(!c)return r;
    curl_slist* headers=nullptr;Secret auth;headers=curl_slist_append(headers,"Accept: application/json");
    if(post)headers=curl_slist_append(headers,"Content-Type: application/x-www-form-urlencoded");
    if(access){auth.value="Authorization: Bearer "+utf8(*access);headers=curl_slist_append(headers,auth.value.c_str());}
    curl_easy_setopt(c,CURLOPT_URL,url);curl_easy_setopt(c,CURLOPT_HTTPHEADER,headers);
    curl_easy_setopt(c,CURLOPT_PROTOCOLS_STR,"https");curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,0L);
    curl_easy_setopt(c,CURLOPT_PROXY,"");curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(c,CURLOPT_SSL_VERIFYHOST,2L);
    curl_easy_setopt(c,CURLOPT_TIMEOUT_MS,20000L);curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT_MS,10000L);
    curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,append);curl_easy_setopt(c,CURLOPT_WRITEDATA,&r.body.value);
    curl_easy_setopt(c,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(c,CURLOPT_XFERINFOFUNCTION,progress);curl_easy_setopt(c,CURLOPT_XFERINFODATA,&job);
    if(post){curl_easy_setopt(c,CURLOPT_POST,1L);curl_easy_setopt(c,CURLOPT_POSTFIELDS,post->data());curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,static_cast<long>(post->size()));}
    auto code=curl_easy_perform(c);curl_easy_getinfo(c,CURLINFO_RESPONSE_CODE,&r.status);
    r.success=code==CURLE_OK&&!job.cancelled&&r.status>=200&&r.status<300;
    curl_slist_free_all(headers);curl_easy_cleanup(c);return r;
}
Str statusError(const Http& r,Job& job){
    if(job.cancelled)return L"Подключение Google остановлено.";
    if(r.status==400||r.status==401||r.status==403)return L"Google отклонил разрешение. Проверьте аккаунт и доступ приложения, затем подключитесь заново.";
    return L"Не удалось подключиться к Google. Проверьте соединение и повторите попытку.";
}
bool tokenResult(const Http& r,bool initial,WideSecret& access,WideSecret& refresh){
    auto j=decode(r.body.value);if(!j.is_object()||lower(field(j,"token_type"))!=L"bearer")return false;
    auto scopes=field(j,"scope");
    if((initial||j.contains("scope"))&&!googleOAuthScopes(scopes))return false;
    access.value=field(j,"access_token");refresh.value=field(j,"refresh_token");
    return asciiToken(access.value)&&(!initial||asciiToken(refresh.value))&&(refresh.value.empty()||asciiToken(refresh.value));
}
struct Socket {SOCKET s=INVALID_SOCKET;~Socket(){if(s!=INVALID_SOCKET)closesocket(s);}};
struct Winsock {bool ok=false;Winsock(){WSADATA d;ok=WSAStartup(MAKEWORD(2,2),&d)==0;}~Winsock(){if(ok)WSACleanup();}};
bool readable(SOCKET s,unsigned ms){fd_set set;FD_ZERO(&set);FD_SET(s,&set);timeval tv{long(ms/1000),long(ms%1000)*1000};return select(0,&set,nullptr,nullptr,&tv)>0;}
void reply(SOCKET s,bool ok){
    const auto b=ok?"OAuth response received. Return to Ferari to finish connecting.":"Invalid OAuth callback. Return to Ferari.";
    std::string h="HTTP/1.1 "+std::string(ok?"200 OK":"400 Bad Request")+"\r\nContent-Type: text/plain; charset=utf-8\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\nContent-Length: "+std::to_string(strlen(b))+"\r\n\r\n"+b;
    send(s,h.data(),static_cast<int>(h.size()),0);
}
std::optional<std::map<std::string,std::string>> checkedCallback(std::string_view raw,std::string_view state,std::string_view host){
        auto lineEnd=raw.find("\r\n");
        std::string_view req(raw);auto line=req.substr(0,lineEnd);
        auto prefix=std::string("GET /?");auto suffix=line.rfind(" HTTP/1.");
        bool valid=raw.size()<=8192&&!state.empty()&&!host.empty()&&lineEnd!=std::string::npos&&raw.find("\r\n\r\n")!=std::string::npos&&line.starts_with(prefix)&&suffix!=line.npos&&suffix>prefix.size()&&line.size()==suffix+9&&(line.back()=='0'||line.back()=='1');
        // Browser-to-loopback requests must target the exact bound authority.
        unsigned hosts=0;bool rightHost=false;
        if(valid){auto h=req.substr(lineEnd+2);while(!h.empty()){auto e=h.find("\r\n");auto l=h.substr(0,e);if(l.empty())break;if(l.size()>=5&&_strnicmp(l.data(),"Host:",5)==0){++hosts;auto v=l.substr(5);while(!v.empty()&&v.front()==' ')v.remove_prefix(1);rightHost=v==host;}if(e==h.npos)break;h.remove_prefix(e+2);}}
        auto p=valid&&hosts==1&&rightHost?params(line.substr(prefix.size(),suffix-prefix.size())):std::nullopt;
        bool ok=p&&p->contains("state")&&p->at("state")==state&&((p->contains("code")&&!p->at("code").empty()&&!p->contains("error"))||(!p->contains("code")&&p->contains("error")));
    return ok?p:std::nullopt;
}
std::optional<std::map<std::string,std::string>> callback(SOCKET listener,std::string_view state,std::string_view host,Job& job){
    const auto end=Clock::now()+std::chrono::minutes(5);
    while(!job.cancelled&&Clock::now()<end){
        if(!readable(listener,200))continue;
        sockaddr_in peer{};int len=sizeof peer;Socket s{accept(listener,reinterpret_cast<sockaddr*>(&peer),&len)};
        if(s.s==INVALID_SOCKET||peer.sin_addr.s_addr!=htonl(INADDR_LOOPBACK))continue;
        Secret raw;char buf[1024];auto one=Clock::now()+std::chrono::seconds(2);
        while(!job.cancelled&&Clock::now()<one&&raw.value.size()<8192&&raw.value.find("\r\n\r\n")==std::string::npos){
            if(!readable(s.s,100))continue;int n=recv(s.s,buf,sizeof buf,0);if(n<=0)break;raw.value.append(buf,n);
        }
        SecureZeroMemory(buf,sizeof buf);
        auto p=checkedCallback(raw.value,state,host);
        bool ok=p.has_value();
        reply(s.s,ok);if(ok)return p;
    }return {};
}
}
bool googleOAuthCallbackValid(std::string_view raw,std::string_view state,std::string_view host){return checkedCallback(raw,state,host).has_value();}
GoogleOAuth::~GoogleOAuth(){wipe(clientSecret);wipe(refreshToken);}
bool GoogleOAuth::connected()const{return clientValid(*this)&&ownerValid(owner)&&asciiToken(refreshToken);}
bool googleOAuthScopes(std::wstring_view scopes){
    std::wistringstream in{std::wstring(scopes)};std::set<Str> s;Str v;
    while(in>>v){if(!s.insert(v).second)return false;}
    return s.size()==2&&s.contains(scopeSend)&&s.contains(scopeRead);
}
std::string googlePkceChallenge(std::string_view verifier){
    if(verifier.size()<43||verifier.size()>128||verifier.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~")!=verifier.npos)return {};
    BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE hash{};DWORD objectSize{},n{};unsigned char digest[32]{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return {};
    bool ok=BCryptGetProperty(alg,BCRYPT_OBJECT_LENGTH,reinterpret_cast<BYTE*>(&objectSize),sizeof objectSize,&n,0)>=0&&objectSize>0&&objectSize<1024*1024;
    std::vector<BYTE> obj(ok?objectSize:0);
    if(ok)ok=BCryptCreateHash(alg,&hash,obj.data(),objectSize,nullptr,0,0)>=0&&BCryptHashData(hash,reinterpret_cast<BYTE*>(const_cast<char*>(verifier.data())),static_cast<ULONG>(verifier.size()),0)>=0&&BCryptFinishHash(hash,digest,sizeof digest,0)>=0;
    if(hash)BCryptDestroyHash(hash);BCryptCloseAlgorithmProvider(alg,0);
    auto out=ok?base64url({reinterpret_cast<char*>(digest),sizeof digest}):std::string{};SecureZeroMemory(digest,sizeof digest);return out;
}
Str importGoogleDesktopClient(const std::filesystem::path& path,GoogleOAuth& client){
    if(client.connected())return L"Сначала отключите текущий аккаунт Google.";
    try{
        std::ifstream f(path,std::ios::binary|std::ios::ate);auto n=f.tellg();if(!f||n<=0||n>32768)return L"Выберите JSON клиента Google Desktop.";
        Secret raw;raw.value.resize(static_cast<size_t>(n));if(!f.seekg(0).read(raw.value.data(),n))return L"Не удалось прочитать JSON.";
        auto d=decode(raw.value);if(!d.is_object()||d.contains("web")||!d.contains("installed")||!d["installed"].is_object())return L"Нужен OAuth client типа Desktop app.";
        auto i=d["installed"];GoogleOAuth next;next.clientId=field(i,"client_id");next.clientSecret=field(i,"client_secret");
        if(!clientValid(next)||(field(i,"auth_uri")!=wide(authUrl)&&field(i,"auth_uri")!=L"https://accounts.google.com/o/oauth2/auth")||field(i,"token_uri")!=wide(tokenUrl))return L"JSON клиента Google Desktop недействителен.";
        if(!i.contains("redirect_uris")||!i["redirect_uris"].is_array())return L"В клиенте Google нет loopback redirect.";
        bool local=false;for(const auto& v:i["redirect_uris"]){if(!v.is_string())continue;auto redirect=v.get<std::string>();if(redirect=="http://localhost"||redirect=="http://127.0.0.1"||redirect=="http://[::1]")local=true;}
        if(!local)return L"Клиент не разрешает локальный OAuth redirect.";
        client=next;return {};
    }catch(...){return L"Не удалось импортировать JSON клиента Google.";}
}
bool GoogleOAuth::save(const std::filesystem::path& dir)const{
    if(!clientValid(*this)||(!refreshToken.empty()&&!connected())||(refreshToken.empty()&&!owner.empty()))return false;
    try{
        Secret raw;raw.value=Json{{"version",1},{"clientId",utf8(clientId)},{"clientSecret",utf8(clientSecret)},{"refreshToken",utf8(refreshToken)},{"owner",utf8(owner)}}.dump();
        DATA_BLOB in{DWORD(raw.value.size()),reinterpret_cast<BYTE*>(raw.value.data())};Blob out;
        if(!CryptProtectData(&in,L"Ferari Google OAuth",nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.b))return false;
        auto id=newId();if(id.empty())return false;auto tmp=dir/(L"GoogleOAuth."+id+L".tmp"),dst=dir/L"GoogleOAuth.dat";
        HANDLE f=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;
        DWORD n{};bool ok=WriteFile(f,out.b.pbData,out.b.cbData,&n,nullptr)&&n==out.b.cbData&&FlushFileBuffers(f);CloseHandle(f);
        if(ok&&MoveFileExW(tmp.c_str(),dst.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return true;
        DeleteFileW(tmp.c_str());
    }catch(...){}return false;
}
bool GoogleOAuth::load(const std::filesystem::path& dir){
    try{
        auto p=dir/L"GoogleOAuth.dat";auto a=GetFileAttributesW(p.c_str());if(a==INVALID_FILE_ATTRIBUTES||(a&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
        std::ifstream f(p,std::ios::binary|std::ios::ate);auto n=f.tellg();if(!f||n<=0||n>65536)return false;
        std::vector<BYTE> b(static_cast<size_t>(n));if(!f.seekg(0).read(reinterpret_cast<char*>(b.data()),n))return false;
        DATA_BLOB in{DWORD(b.size()),b.data()};Blob out;
        if(!CryptUnprotectData(&in,nullptr,nullptr,nullptr,nullptr,CRYPTPROTECT_UI_FORBIDDEN,&out.b))return false;
        auto j=decode({reinterpret_cast<char*>(out.b.pbData),out.b.cbData});if(number(j,"version")!=1)return false;
        GoogleOAuth next;next.clientId=field(j,"clientId");next.clientSecret=field(j,"clientSecret");next.refreshToken=field(j,"refreshToken");next.owner=field(j,"owner");
        if(!clientValid(next)||(!next.refreshToken.empty()&&!next.connected())||(next.refreshToken.empty()&&!next.owner.empty()))return false;
        *this=next;return true;
    }catch(...){return false;}
}
Str connectGoogleOAuth(GoogleOAuth& client,const Str& expectedOwner,Job& job){
    if(!clientValid(client)||!ownerValid(lower(expectedOwner))||client.connected())return L"Импортируйте клиент Google и укажите Gmail.";
    if(job.cancelled)return L"Подключение Google остановлено.";
    Winsock ws;Socket listener;if(!ws.ok)return L"Не удалось открыть локальное подключение.";
    listener.s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);if(listener.s==INVALID_SOCKET)return L"Не удалось открыть локальное подключение.";
    BOOL exclusive=TRUE;if(setsockopt(listener.s,SOL_SOCKET,SO_EXCLUSIVEADDRUSE,reinterpret_cast<const char*>(&exclusive),sizeof exclusive)!=0)return L"Не удалось защитить локальное подключение.";
    sockaddr_in addr{};addr.sin_family=AF_INET;addr.sin_addr.s_addr=htonl(INADDR_LOOPBACK);addr.sin_port=0;
    int size=sizeof addr;if(bind(listener.s,reinterpret_cast<const sockaddr*>(&addr),size)!=0||listen(listener.s,4)!=0||getsockname(listener.s,reinterpret_cast<sockaddr*>(&addr),&size)!=0)return L"Не удалось открыть локальное подключение.";
    Secret verifier{randomToken()},state{randomToken()};auto challenge=googlePkceChallenge(verifier.value);
    if(challenge.empty()||state.value.empty())return L"Не удалось создать защищённый запрос.";
    const auto host="127.0.0.1:"+std::to_string(ntohs(addr.sin_port)),redirect="http://"+host;
    auto scope=utf8(Str(scopeSend)+L" "+scopeRead),id=utf8(client.clientId),owner=utf8(lower(expectedOwner));
    Secret url;url.value=std::string(authUrl)+"?"+form({{"client_id",id},{"redirect_uri",redirect},{"response_type","code"},{"scope",scope},{"code_challenge",challenge},{"code_challenge_method","S256"},{"state",state.value},{"access_type","offline"},{"prompt","consent select_account"},{"login_hint",owner}});
    job.stage=Job::Stage::waiting;
    if(job.cancelled||reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",wide(url.value).c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)return L"Не удалось открыть вход Google в браузере.";
    auto p=callback(listener.s,state.value,host,job);
    if(!p||job.cancelled)return job.cancelled?L"Подключение Google остановлено.":L"Время ожидания входа Google истекло.";
    if(p->contains("error"))return L"Google не получил разрешение на подключение.";
    Secret code{std::move(p->at("code"))},secret{utf8(client.clientSecret)};
    Secret body{form({{"client_id",id},{"client_secret",secret.value},{"code",code.value},{"code_verifier",verifier.value},{"grant_type","authorization_code"},{"redirect_uri",redirect}})};
    job.stage=Job::Stage::receiving;auto response=http(tokenUrl,job,&body.value);
    if(!response.success)return statusError(response,job);
    WideSecret access,refresh;if(!tokenResult(response,true,access,refresh))return L"Google не предоставил точные разрешения Gmail.";
    auto profile=http(profileUrl,job,nullptr,&access.value);
    if(!profile.success)return statusError(profile,job);
    auto verified=lower(field(decode(profile.body.value),"emailAddress"));
    if(!ownerValid(verified)||verified!=lower(expectedOwner))return L"Выбран другой аккаунт Google. Подключите указанный Gmail.";
    if(job.cancelled)return L"Подключение Google остановлено.";
    client.owner=verified;client.refreshToken=refresh.value;return {};
}
Str refreshGoogleOAuth(const GoogleOAuth& c,Job& job,Str& accessToken){
    wipe(accessToken);if(!c.connected())return L"Сначала подключите аккаунт Google.";
    Secret secret{utf8(c.clientSecret)},refresh{utf8(c.refreshToken)},id{utf8(c.clientId)};
    Secret body{form({{"client_id",id.value},{"client_secret",secret.value},{"refresh_token",refresh.value},{"grant_type","refresh_token"}})};
    auto r=http(tokenUrl,job,&body.value);if(!r.success)return statusError(r,job);
    WideSecret access,newRefresh;if(!tokenResult(r,false,access,newRefresh)||!newRefresh.value.empty())return L"Google вернул неподдерживаемые параметры доступа. Подключите аккаунт заново.";
    if(job.cancelled)return L"Подключение Google остановлено.";accessToken=access.value;return {};
}
Str disconnectGoogleOAuth(GoogleOAuth& c,Job& job){
    if(!c.connected())return L"Аккаунт Google не подключён.";
    Secret token{utf8(c.refreshToken)},body{form({{"token",token.value}})};auto r=http(revokeUrl,job,&body.value);
    if(!r.success)return statusError(r,job);wipe(c.refreshToken);wipe(c.owner);return {};
}
}
