#include "Agent.h"
#include "GmailMcp.h"
#include <windows.h>
#include <wincrypt.h>
#include <curl/curl.h>
#include <chrono>
#include <thread>
#include <sstream>
#include <ctime>
#include <cstring>


namespace glass::helly {
#ifdef GLASS_MAIL_FIXTURE
extern std::string fixtureCa;
#endif
namespace {
using String=std::string;
using namespace std::chrono;
struct Runtime {
    bool ready=curl_global_init(CURL_GLOBAL_DEFAULT)==CURLE_OK;
    ~Runtime(){if(ready)curl_global_cleanup();}
};
struct List {
    curl_slist* first{};
    void add(const String& s){
        auto item=curl_slist_append(first,s.c_str());
        if(!item)throw std::bad_alloc();
        first=item;
    }
    ~List(){
        for(auto p=first;p;p=p->next)if(p->data)SecureZeroMemory(p->data,std::strlen(p->data));
        curl_slist_free_all(first);
    }
};
Result fail(Str why){return {{},std::move(why),{}};}
struct Transfer {
    Job& job;
    CURL* easy{};
    List list;
    String in,out;
    size_t readPos{},limit=2*1024*1024;
    long status{};
    CURLcode code=CURLE_OK;
    explicit Transfer(Job& j):job(j){
        easy=curl_easy_init();
        if(!easy)throw std::bad_alloc();
        set(CURLOPT_CONNECTTIMEOUT_MS,12000L);set(CURLOPT_TIMEOUT_MS,90000L);
        set(CURLOPT_NOSIGNAL,1L);
        set(CURLOPT_FOLLOWLOCATION,0L);
        set(CURLOPT_PROXY,"");
        set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);
        set(CURLOPT_SSLVERSION,long(CURL_SSLVERSION_TLSv1_2));
        set(CURLOPT_XFERINFOFUNCTION,&progress);set(CURLOPT_XFERINFODATA,this);
        set(CURLOPT_NOPROGRESS,0L);
        set(CURLOPT_WRITEFUNCTION,&receive);set(CURLOPT_WRITEDATA,this);
#ifdef GLASS_MAIL_FIXTURE
        // Linked only in the loopback protocol test executable, never in Glass.
        if(!fixtureCa.empty()){
            curl_blob ca{fixtureCa.data(),fixtureCa.size(),CURL_BLOB_COPY};
            set(CURLOPT_CAINFO_BLOB,&ca);
        }
#endif
    }
    ~Transfer(){
        curl_easy_cleanup(easy);
        SecureZeroMemory(in.data(),in.size());
        SecureZeroMemory(out.data(),out.size());
    }
    template<class T> void set(CURLoption option,T value){
        if(code==CURLE_OK)code=curl_easy_setopt(easy,option,value);
    }
    static int progress(void* self,curl_off_t,curl_off_t,curl_off_t,curl_off_t){
        return static_cast<Transfer*>(self)->job.cancelled.load()?1:0;
    }
    static size_t receive(char* data,size_t size,size_t n,void* context){
        auto& self=*static_cast<Transfer*>(context);size_t bytes=size*n;
        if(self.job.cancelled || bytes>self.limit-self.out.size())return 0;
        try{self.out.append(data,bytes);}catch(...){return 0;}
        return bytes;
    }
    static size_t read(char* data,size_t size,size_t n,void* context){
        auto& self=*static_cast<Transfer*>(context);
        if(self.job.cancelled)return CURL_READFUNC_ABORT;
        size_t bytes=std::min(self.in.size()-self.readPos,size*n);
        if(bytes){std::memcpy(data,self.in.data()+self.readPos,bytes);self.readPos+=bytes;}
        return bytes;
    }
    void credentials(const Config& cfg){
        set(CURLOPT_USERNAME,utf8(cfg.sender).c_str());
        auto normalized=normalizeMailPassword(cfg.secret);
        auto password=utf8(normalized);
        SecureZeroMemory(normalized.data(),normalized.size()*sizeof(wchar_t));
        set(CURLOPT_PASSWORD,password.c_str());
        SecureZeroMemory(password.data(),password.size());
        set(CURLOPT_USE_SSL,long(CURLUSESSL_ALL));
        set(CURLOPT_TIMEOUT_MS,30000L);
    }
    bool perform(const String& url){
        if(job.cancelled)return false;
        out.clear();
        set(CURLOPT_URL,url.c_str());
        if(code==CURLE_OK)code=curl_easy_perform(easy);
        curl_easy_getinfo(easy,CURLINFO_RESPONSE_CODE,&status);
        return code==CURLE_OK && !job.cancelled;
    }
    Str problem()const{
        if(job.cancelled)return L"Запрос остановлен.";
        switch(code){
        case CURLE_LOGIN_DENIED:return L"Сервер отклонил вход. Проверьте ящик и пароль приложения.";
        case CURLE_PEER_FAILED_VERIFICATION:case CURLE_SSL_CONNECT_ERROR:case CURLE_USE_SSL_FAILED:
            return L"Не удалось подтвердить защищённое соединение с сервером.";
        case CURLE_OPERATION_TIMEDOUT:return L"Сервер не ответил вовремя.";
        case CURLE_WRITE_ERROR:return L"Слишком большой ответ.";
        case CURLE_COULDNT_RESOLVE_HOST:case CURLE_COULDNT_CONNECT:return L"Не удалось подключиться к серверу. Проверьте адрес и порт.";
        default:return L"Ошибка соединения · "+std::to_wstring(int(code));
        }
    }
};
Result api(const Request& req,Job& job){
    Transfer t(job);
    auto& c=req.config;
    auto url=utf8(c.endpoint);
    auto model=url.find("{model}");
    if(model!=String::npos)url.replace(model,7,utf8(c.model));
    t.set(CURLOPT_PROTOCOLS_STR,url.starts_with("http://")?"http":"https");
    t.list.add("Content-Type: application/json");
    t.list.add("Accept: application/json");
    if(c.protocol==Protocol::messages){
        t.list.add("anthropic-version: 2023-06-01");t.list.add("x-api-key: "+utf8(c.key));
    }else if(c.protocol==Protocol::gemini)t.list.add("x-goog-api-key: "+utf8(c.key));
    else if(!c.key.empty())t.list.add("Authorization: Bearer "+utf8(c.key));
    t.set(CURLOPT_HTTPHEADER,t.list.first);
    t.in=apiBody(req);
    t.set(CURLOPT_POSTFIELDSIZE_LARGE,curl_off_t(t.in.size()));
    t.set(CURLOPT_POSTFIELDS,t.in.c_str());
    job.stage=Job::Stage::sending;
    if(!t.perform(url))return fail(t.problem());
    job.stage=Job::Stage::receiving;
    curl_off_t delay{};
    curl_easy_getinfo(t.easy,CURLINFO_RETRY_AFTER,&delay);
    const auto retryAfter=long(std::clamp(delay,curl_off_t(0),curl_off_t(86400)));
    Result result=t.status<200 || t.status>=300 ?
        classifyApiError(t.status,t.out,retryAfter) : parseApi(req,t.out,retryAfter);
    if(job.cancelled)return fail(L"Запрос остановлен.");
    if(!result.toolCallId.empty()&&std::any_of(req.messages.begin(),req.messages.end(),[&](const Turn& turn){return turn.toolCallId==result.toolCallId;}))
        return fail(L"Модель повторно использовала идентификатор действия; ничего не выполнено.");
    result.usedModel=c.model;
    return result;
}
String encode64(const String& s){
    DWORD size{};
    if(!CryptBinaryToStringA(reinterpret_cast<const BYTE*>(s.data()),DWORD(s.size()),CRYPT_STRING_BASE64,nullptr,&size))return {};
    String out(size,0);
    if(!CryptBinaryToStringA(reinterpret_cast<const BYTE*>(s.data()),DWORD(s.size()),CRYPT_STRING_BASE64,out.data(),&size))return {};
    out.resize(size);if(!out.empty() && out.back()=='\0')out.pop_back();return out;
}
String date(){
    constexpr const char* months[]{"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
    SYSTEMTIME t{};GetSystemTime(&t);
    char out[64]{};
    sprintf_s(out,"%02u %s %04u %02u:%02u:%02u +0000",t.wDay,months[t.wMonth-1],t.wYear,t.wHour,t.wMinute,t.wSecond);
    return out;
}
String submit(const Request& req,Job& job,const String& tag,const String& nonce,Str& error,long timeoutMs){
    auto& c=req.config;
    auto encoded=encode64(mailBody(req,nonce));
    if(encoded.empty()){error=L"Не удалось подготовить письмо.";return {};}
    if(timeoutMs<=0 || job.cancelled){error=L"Запрос остановлен до отправки.";return {};}
    Transfer t(job);t.credentials(c);
    t.set(CURLOPT_TIMEOUT_MS,std::min(timeoutMs,30000L));
    t.set(CURLOPT_CONNECTTIMEOUT_MS,std::min(timeoutMs,12000L));
    auto to="<"+utf8(c.recipient)+">",from="<"+utf8(c.sender)+">";
    t.in="From: "+from+"\r\nTo: "+to+"\r\nDate: "+date()+"\r\nMessage-ID: "+tag+
         "\r\nSubject: GLASS / Helly "+nonce+"\r\nMIME-Version: 1.0\r\nContent-Type: text/plain; charset=UTF-8\r\n"
         "Content-Transfer-Encoding: base64\r\n\r\n"+encoded;
    t.set(CURLOPT_MAIL_FROM,from.c_str());
    t.list.add(to);t.set(CURLOPT_MAIL_RCPT,t.list.first);
    t.set(CURLOPT_READFUNCTION,&Transfer::read);t.set(CURLOPT_READDATA,&t);
    t.set(CURLOPT_UPLOAD,1L);t.set(CURLOPT_INFILESIZE_LARGE,curl_off_t(t.in.size()));
    t.set(CURLOPT_PROTOCOLS_STR,"smtps");
    job.stage=Job::Stage::sending;
    if(!t.perform("smtps://"+utf8(c.smtp))){
        error=L"SMTP · "+t.problem()+L" Отправка не подтверждена; письмо могло уйти. Автоповтора нет.";
        return {};
    }
    return tag;
}
std::vector<String> ids(const String& raw){
    std::istringstream input(raw);String line;
    std::vector<String> result;
    while(std::getline(input,line)){
        if(!line.starts_with("* SEARCH "))continue;
        std::istringstream parts(line.substr(9));String id;
        while(parts>>id)if(id.size()<=10 && id.find_first_not_of("0123456789")==String::npos && id!="0"){
            if(std::find(result.begin(),result.end(),id)==result.end())result.push_back(id);
            if(result.size()>=12)return result;
        }
    }
    return result;
}
// libcurl custom UID FETCH returns the untagged FETCH header followed by
// its literal. Extract exactly that bounded literal, not other IMAP lines.
String imapLiteral(const String& raw,const String& uid,const String& section,size_t limit){
    for(size_t start=0;start<raw.size();){
        auto lineEnd=raw.find("\r\n",start);
        if(lineEnd==String::npos)return {};
        auto line=raw.substr(start,lineEnd-start);auto low=line;
        for(auto& c:low)if(c>='A'&&c<='Z')c+=32;
        auto marker="uid "+uid; auto id=low.find(marker);
        const bool exact=id!=String::npos && id>0 && (low[id-1]==' ' || low[id-1]=='(') &&
            id+marker.size()<low.size() && (low[id+marker.size()]==' ' || low[id+marker.size()]==')');
        if(low.starts_with("* ") && low.find(" fetch (")!=String::npos && exact && low.find(section)!=String::npos){
            auto brace=line.rfind('{');if(brace==String::npos || !line.ends_with("}"))return {};
            auto digits=line.substr(brace+1,line.size()-brace-2);
            if(digits.empty() || digits.size()>9 || digits.find_first_not_of("0123456789")!=String::npos)return {};
            auto bytes=std::stoul(digits);auto bodyStart=lineEnd+2;
            if(!bytes || bytes>limit || bytes>raw.size()-bodyStart)return {};
            return raw.substr(bodyStart,bytes);
        }
        start=lineEnd+2;
    }
    return {};
}
Result email(const Request& req,Job& job){
    auto& c=req.config;
    auto nonce=utf8(newId());
    if(nonce.empty())return fail(L"Не удалось создать номер запроса.");
    auto tag="<glass."+nonce+utf8(c.sender.substr(c.sender.find(L'@')))+">";
    auto mailbox="imaps://"+utf8(c.imap)+"/INBOX";
    auto query="UID SEARCH FROM \""+utf8(c.recipient)+"\" HEADER In-Reply-To \""+tag+
        "\" HEADER Subject \"GLASS / Helly "+nonce+"\"";
    auto until=steady_clock::now()+seconds(150);
    auto remaining=[&]()->long{
        auto ms=duration_cast<milliseconds>(until-steady_clock::now()).count();
        return long(std::clamp(ms,int64_t(0),int64_t(150000)));
    };
    auto cap=[&](Transfer& transfer){
        auto ms=remaining();
        if(!ms || job.cancelled)return false;
        transfer.set(CURLOPT_TIMEOUT_MS,std::min(ms,30000L));
        transfer.set(CURLOPT_CONNECTTIMEOUT_MS,std::min(ms,12000L));
        return true;
    };
    auto poll=[&](Transfer& search){
        search.credentials(c);
        search.set(CURLOPT_PROTOCOLS_STR,"imaps");
        search.set(CURLOPT_CUSTOMREQUEST,query.c_str());
        search.limit=8192;
        return cap(search) && search.perform(mailbox);
    };
    // Check authenticated mailbox access using only this random correlation
    // before the single outbound delivery. No list-all or other-message reads.
    Transfer preflight(job);
    if(!poll(preflight))return fail(L"IMAP · "+preflight.problem());
    Str error;
    if(submit(req,job,tag,nonce,error,remaining()).empty())return fail(error);
    job.stage=Job::Stage::waiting;
    int retries=0;
    while(!job.cancelled && remaining()){
        Transfer search(job);
        if(!poll(search)){
            if(++retries>=3 || search.code==CURLE_LOGIN_DENIED || search.code==CURLE_PEER_FAILED_VERIFICATION)
                return fail(L"Письмо отправлено. IMAP · "+search.problem()+L" Автоповтора нет.");
        }else{
            retries=0;
            auto list=ids(search.out);
            for(auto& uid:list){
                if(job.cancelled || !remaining())break;
                Transfer fetch(job);fetch.credentials(c);
                fetch.set(CURLOPT_PROTOCOLS_STR,"imaps");
                // UID SEARCH matches substrings. Fetch ONLY the correlation
                // headers first, without marking the message read. A different
                // From, exact In-Reply-To, or subject never triggers body fetch.
                const auto headerQuery="UID FETCH "+uid+" (UID BODY.PEEK[HEADER.FIELDS (FROM IN-REPLY-TO SUBJECT REPLY-TO)])";
                fetch.set(CURLOPT_CUSTOMREQUEST,headerQuery.c_str());fetch.limit=32768+1024;
                if(!cap(fetch) || !fetch.perform(mailbox)){
                    if(job.cancelled || !remaining())break;
                    return fail(L"Письмо отправлено. IMAP · "+fetch.problem()+L" Автоповтора нет.");
                }
                auto headers=imapLiteral(fetch.out,uid,"body[header.fields",32768);
                if(!matchesEmailHeaders(headers,tag,c.recipient))continue;
                if(job.cancelled || !remaining())break;
                // Reuse the authenticated connection; PEEK avoids changing
                // mailbox flags. Full MIME is revalidated before any answer.
                const auto bodyQuery="UID FETCH "+uid+" (UID BODY.PEEK[])";
                fetch.set(CURLOPT_CUSTOMREQUEST,bodyQuery.c_str());fetch.limit=512*1024+1024;
                job.stage=Job::Stage::receiving;
                if(!cap(fetch) || !fetch.perform(mailbox)){
                    if(job.cancelled || !remaining())break;
                    return fail(L"Письмо отправлено. IMAP · "+fetch.problem()+L" Автоповтора нет.");
                }
                auto raw=imapLiteral(fetch.out,uid,"body[]",512*1024);
                auto text=readEmail(raw,tag,c.recipient);
                if(!text.empty() && !job.cancelled && remaining()){
                    auto response=parseReply(text,req.context);
                    response.fromMail=true;
                    if(job.cancelled)return fail(L"Ожидание остановлено.");
                    return response;
                }
                job.stage=Job::Stage::waiting;
            }
        }
        // No detached worker, duplicate send or automatic alternative model.
        for(int i=0;i<60 && !job.cancelled && remaining();i++)std::this_thread::sleep_for(milliseconds(100));
    }
    return fail(job.cancelled?L"Ожидание остановлено. Уже отправленное письмо может прийти позже.":L"Ответ не пришёл за отведённые 150 секунд. Письмо уже отправлено; автоповтора нет.");
}
}
Result exchange(const Request& req,Job& job){
    if(job.cancelled)return fail(L"Запрос остановлен.");
    auto error=req.config.validate();
    if(!error.empty())return fail(error);
    if(!req.resumeNonce.empty()&&(req.config.mode!=Mode::mail||!req.config.useOAuth))
        return fail(L"Восстановление доступно только в Google OAuth.");
    if(req.resumeNonce.empty()&&(req.messages.empty()||!req.messages.back().user||trim(req.messages.back().text).empty()))
        return fail(L"Пустое сообщение.");
    static Runtime runtime;
    if(!runtime.ready)return fail(L"Сетевой модуль недоступен.");
    try{
        if(req.config.mode==Mode::mail){
            if(req.config.useOAuth){
                // OAuth and app-password mail are separate, explicit modes.
                // Any token, owner or Google policy failure stops here.
                if(!req.oauth.connected()||lower(req.oauth.owner)!=lower(req.config.sender)||
                   lower(req.config.recipient)!=L"helly@example.invalid")
                    return fail(L"Google не подключён к выбранному владельцу Gmail.");
                Str access;
                struct TokenWipe{Str& value;~TokenWipe(){SecureZeroMemory(value.data(),value.size()*sizeof(wchar_t));}} wipe{access};
                job.stage=Job::Stage::connecting;
                auto oauthError=refreshGoogleOAuth(req.oauth,job,access);
                if(job.cancelled)return fail(L"Запрос Google остановлен.");
                if(!oauthError.empty()||access.empty())
                    return fail(oauthError.empty()?L"Не получен токен Google.":oauthError);
                return exchangeGmailMcp(req,job,access,req.oauth.owner);
            }
            return email(req,job);
        }
        auto result=api(req,job);
        if(!job.cancelled && result.fallbackEligible && req.config.isOpenRouter() && !req.config.fallbackModel.empty()){
            // Same explicitly approved endpoint/key; no extra provider secrets
            // and no fallback outside the specified free model. One attempt.
            auto backup=req;
            backup.config.model=backup.config.fallbackModel;
            backup.config.fallbackModel.clear();
            job.stage=Job::Stage::connecting;
            auto retry=api(backup,job);
            if(!retry.error.empty())retry.error=L"Резервная модель: "+retry.error;
            return retry;
        }
        return result;
    }
    catch(...){return fail(L"Не удалось обработать запрос. Проверьте параметры Хелли.");}
}
}
