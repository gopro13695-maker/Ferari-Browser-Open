#include "GmailMcp.h"
#include "Json.h"
#include <windows.h>
#include <wincrypt.h>
#include <curl/curl.h>
#include <chrono>
#include <thread>
#include <sstream>
#include <set>
#include <functional>
#include <cstring>

namespace glass::helly {
namespace {
using String=std::string;
using namespace std::chrono;
using Choice=Job::GoogleApprovalDecision;
constexpr char endpoint[]="https://gmailmcp.googleapis.com/mcp/v1";
constexpr wchar_t recipient[]=L"helly@example.invalid";
constexpr char protocol[]="2026-07-28";
constexpr size_t maxRpc=2*1024*1024, maxMime=512*1024;
constexpr int maxRounds=3;
using Clock=steady_clock;

String stripped(String s){
    auto pos=s.find_first_not_of(" \t\r\n");
    return pos==s.npos?String{}:s.substr(pos,s.find_last_not_of(" \t\r\n")-pos+1);
}
String asciiLower(String s){for(auto& c:s)if(c>='A'&&c<='Z')c=char(c+32);return s;}
String value(const Json& j,const char* key){
    if(!j.is_object())return {};
    auto it=j.find(key);return it!=j.end()&&it->is_string()?it->get<String>():String{};
}
bool boundedPrintable(const String& s,size_t bound){
    return !s.empty()&&s.size()<=bound&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>=33&&c<=126;});
}
bool mailbox(const String& s){
    if(s.empty()||s.size()>254||s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._+-@")!=s.npos)return false;
    const auto at=s.find('@');
    return at>0&&at<=64&&at<s.size()-1&&s.find('@',at+1)==s.npos&&s.find('.',at+1)!=s.npos&&s.find("..")==s.npos;
}
bool nonceValid(const String& s){
    if(s.size()!=36)return false;
    for(size_t i=0;i<s.size();++i){
        if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}
        else if(String("0123456789abcdef").find(s[i])==s.npos)return false;
    }
    return true;
}
bool gmailId(const String& s){return !s.empty()&&s.size()<=128&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==s.npos;}
bool msgId(const String& s){
    if(s.size()<5||s.size()>512||s.front()!='<'||s.back()!='>')return false;
    auto body=s.substr(1,s.size()-2);
    const auto at=body.find('@');
    return at>0&&at<body.size()-1&&body.find('@',at+1)==body.npos&&
        body.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.!#$%&'*+-/=?^_`{|}~@")==body.npos;
}
bool exactMail(String s,const String& expected){
    s=asciiLower(stripped(std::move(s)));
    auto start=s.find('<');
    if(start!=s.npos){
        if(!s.ends_with('>')||s.find_first_of(",;<>")!=start||
           s.find_first_of("<>",start+1)!=s.size()-1)return false;
        s=s.substr(start+1,s.size()-start-2);
    }
    return s==expected;
}
bool exactSubject(String s,const String& subject,bool reply){
    s=asciiLower(stripped(std::move(s)));
    if(reply)for(int i=0;i<3&&s.starts_with("re:");++i)s=stripped(s.substr(3));
    return s==asciiLower(subject);
}
bool emptyArray(const Json& j,const char* key){
    auto it=j.find(key);return it==j.end()||(it->is_array()&&it->empty());
}
bool onlyRecipient(const Json& j,const String& expected){
    auto it=j.find("toRecipients");
    return it!=j.end()&&it->is_array()&&it->size()==1&&(*it)[0].is_string()&&
        exactMail((*it)[0].get<String>(),expected)&&emptyArray(j,"ccRecipients")&&emptyArray(j,"bccRecipients");
}
bool inbox(const Json& j){
    auto it=j.find("labelIds");if(it==j.end()||!it->is_array()||it->size()>128)return false;
    bool found=false;
    for(const auto& x:*it){
        if(!x.is_string())return false;
        auto s=x.get<String>();if(s=="INBOX")found=true;
        if(s=="SENT"||s=="TRASH"||s=="SPAM"||s=="DRAFT")return false;
    }
    return found;
}
// Structural duplicates or excessive depth are never silently accepted.
Json strictJson(std::string_view data){
    if(data.empty()||data.size()>maxRpc)return {};
    bool malformed=false;std::vector<std::set<String>> objects;
    try{
        auto parsed=Json::parse(data,[&](int depth,Json::parse_event_t e,Json& value){
            if(depth>32){malformed=true;return false;}
            if(e==Json::parse_event_t::object_start)objects.emplace_back();
            else if(e==Json::parse_event_t::object_end){if(objects.empty())malformed=true;else objects.pop_back();}
            else if(e==Json::parse_event_t::key){
                if(objects.empty()||!objects.back().insert(value.get<String>()).second)malformed=true;
            }
            return !malformed;
        },false);
        if(!malformed&&!parsed.is_discarded()&&parsed.is_object())return parsed;
    }catch(...){}
    return {};
}
struct HttpResponse{long status{};String type,body;int curlCode{};};
using Rpc=std::function<HttpResponse(const String&,long)>;
// A stateless HTTP response is either JSON or SSE. Do not scrape JSON from
// arbitrary text, consume a second RPC response, or accept a different id.
Json rpcFrame(const HttpResponse& http,int id){
    if(http.body.size()>maxRpc)return {};
    auto type=asciiLower(http.type);auto semicolon=type.find(';');
    if(semicolon!=type.npos)type.resize(semicolon);type=stripped(std::move(type));
    Json frame;
    if(type=="application/json")frame=strictJson(http.body);
    else if(type=="text/event-stream"){
        std::istringstream input(http.body);String line,data;bool error=false;
        auto dispatch=[&](){
            if(data.empty())return;
            if(!frame.is_null()){error=true;return;}
            frame=strictJson(data);if(frame.is_null())error=true;
            data.clear();
        };
        while(std::getline(input,line)){
            if(!line.empty()&&line.back()=='\r')line.pop_back();
            if(line.empty()){dispatch();continue;}
            if(line.front()==':')continue;
            if(line.starts_with("data:")){
                auto text=line.substr(5);if(!text.empty()&&text.front()==' ')text.erase(0,1);
                if(!data.empty())data+='\n';data+=text;
                if(data.size()>maxRpc){error=true;break;}
            }else if(line=="event: error"||line=="event:error")error=true;
            else if(!line.starts_with("event:")&&!line.starts_with("id:")&&!line.starts_with("retry:"))error=true;
        }
        dispatch();if(error)return {};
    }else return {};
    if(!frame.is_object()||value(frame,"jsonrpc")!="2.0"||!frame.contains("id")||
       !frame["id"].is_number_integer()||frame["id"]!=id )return {};
    return frame;
}
Json rpcResult(const HttpResponse& http,int id){
    if(http.status!=200)return {};
    auto frame=rpcFrame(http,id);
    if(!frame.is_object()||frame.contains("error")||!frame.contains("result")||!frame["result"].is_object())return {};
    return frame["result"];
}
Str diagnostic(const HttpResponse& response,int id){
    if(response.curlCode)return L"Gmail MCP: ошибка соединения (curl "+std::to_wstring(response.curlCode)+L").";
    if(!response.status)return L"Gmail MCP: соединение не завершилось.";
    Str detail=L"Gmail MCP: HTTP "+std::to_wstring(response.status);
    auto frame=rpcFrame(response,id);
    if(frame.is_object()&&frame.contains("error")&&frame["error"].is_object()){
        const auto& e=frame["error"];auto c=e.find("code");
        if(c!=e.end()&&c->is_number_integer()&&*c>=-100000&&*c<=100000){
            int code=c->get<int>();detail+=L", RPC "+std::to_wstring(code);
            if(code==-32020&&value(e,"message")=="Header mismatch")
                return detail+L". Несовпадение заголовков MCP и запроса (Header mismatch).";
        }
    }
    if(response.status==401) return detail+L". Google отклонил токен. Подключите Google заново.";
    if(response.status==403) return detail+L". Google ограничил доступ. Проверьте разрешения приложения и политики Google.";
    return detail+L".";
}
// Discovery checks only the three fixed tool contracts. A listing is never
// authority to call additional tools, skip approvals, or trust descriptions.
bool supportedSchema(const Json& schema,unsigned depth=0){
    if(depth>32)return false;
    if(schema.is_object()){
        if(schema.contains("x-mcp-header"))return false;
        // Do not fetch remote schema references. Local references in unused
        // optional fields are permitted; all $defs are recursively scanned.
        if(schema.contains("$ref")&&!value(schema,"$ref").starts_with("#/"))return false;
        for(auto it=schema.begin();it!=schema.end();++it)if(!supportedSchema(*it,depth+1))return false;
    }else if(schema.is_array())for(const auto& v:schema)if(!supportedSchema(v,depth+1))return false;
    return true;
}
bool enumContains(const Json& prop,const char* value){
    auto e=prop.find("enum");
    return e!=prop.end()&&e->is_array()&&std::find(e->begin(),e->end(),value)!=e->end();
}
bool requiredTools(const Json& result){
    if(!result.is_object()||value(result,"resultType")!="complete"||result.contains("nextCursor"))return false;
    auto t=result.find("tools");if(t==result.end()||!t->is_array()||t->size()>256)return false;
    std::set<String> found;
    for(const auto& tool:*t){
        auto name=value(tool,"name");if(name!="send_message"&&name!="get_message"&&name!="search_threads")continue;
        if(!found.insert(name).second)return false;
        auto schema=tool.find("inputSchema");if(schema==tool.end()||!schema->is_object()||value(*schema,"type")!="object")return false;
        auto props=schema->find("properties");if(props==schema->end()||!props->is_object())return false;
        if(!supportedSchema(*schema))return false;
        const std::map<String,String> need=name=="send_message"?std::map<String,String>{{"to","array"},{"subject","string"},{"body","string"},{"includeSignature","boolean"}}:
            name=="get_message"?std::map<String,String>{{"messageId","string"},{"messageFormat","string"}}:
            std::map<String,String>{{"query","string"},{"pageSize","integer"},{"includeTrash","boolean"},{"view","string"}};
        for(const auto& [key,type]:need){
            if(!props->contains(key)||value((*props)[key],"type")!=type||(*props)[key].contains("$ref"))return false;
        }
        if(auto required=schema->find("required");required!=schema->end()){
            if(!required->is_array())return false;
            for(const auto& key:*required)if(!key.is_string()||!need.contains(key.get<String>()))return false;
        }
        if(name=="send_message"&&(!(*props)["to"].contains("items")||value((*props)["to"]["items"],"type")!="string"))return false;
        if(name=="get_message"&&!enumContains((*props)["messageFormat"],"RAW"))return false;
        if(name=="search_threads"&&!enumContains((*props)["view"],"THREAD_VIEW_MINIMAL"))return false;
    }
    return found.size()==3;
}
Json payload(const Json& result){
    if(value(result,"resultType")!="complete")return {};
    auto e=result.find("isError");
    if(e!=result.end()&&(!e->is_boolean()||e->get<bool>()))return {};
    auto structured=result.find("structuredContent");
    if(structured!=result.end())return structured->is_object()?*structured:Json{};
    auto content=result.find("content");
    if(content==result.end()||!content->is_array()||content->size()!=1)return {};
    auto& item=(*content)[0];
    if(value(item,"type")!="text")return {};
    return strictJson(value(item,"text"));
}
Json rpcParams(const String& name,const Json& args){
    return {{"name",name},{"arguments",args},{"_meta",{
        {"io.modelcontextprotocol/protocolVersion",protocol},
        {"io.modelcontextprotocol/clientInfo",{{"name","Ferari / Helly"},{"version","0.3.0"}}},
        {"io.modelcontextprotocol/clientCapabilities",{{"elicitation",{{"form",Json::object()}}}}}
    }}};
}
bool displayable(const Str& s,size_t maximum){
    if(s.empty()||s.size()>maximum)return false;
    for(auto ch:s){
        if((ch<32&&ch!=L'\r'&&ch!=L'\n'&&ch!=L'\t')||ch==127||
           (ch>=0x202a&&ch<=0x202e)||(ch>=0x2066&&ch<=0x2069))return false;
    }
    return true;
}
// The modern stateless MCP HTTP spec requires method/name headers to
// match the exact JSON-RPC routing fields. Never derive names from message
// content or accept arbitrary model-directed tool names.
std::vector<String> routeHeaders(const String& data){
    auto request=strictJson(data);auto method=value(request,"method");
    if(!request.is_object()||!request.contains("params")||!request["params"].is_object()||!request["params"].contains("_meta")||
       value(request["params"]["_meta"],"io.modelcontextprotocol/protocolVersion")!=protocol)return {};
    if(method=="server/discover"||method=="tools/list"){
        if(request["params"].size()!=1)return {};
        return {"Mcp-Method: "+method};
    }
    if(method!="tools/call"||!request.contains("params"))return {};
    auto name=value(request["params"],"name");
    if(name!="send_message"&&name!="get_message"&&name!="search_threads")return {};
    return {"Mcp-Method: "+method,"Mcp-Name: "+name};
}
bool approvedVersion(const Json& result){
    if(!result.is_object()||value(result,"resultType")!="complete")return false;
    auto versions=result.find("supportedVersions");
    if(versions==result.end()||!versions->is_array()||versions->size()>32)return false;
    bool version=false;for(const auto& v:*versions)if(v.is_string()&&v==protocol)version=true;
    if(!version||!result.contains("capabilities")||!result["capabilities"].is_object()||
       !result["capabilities"].contains("tools")||!result["capabilities"]["tools"].is_object())return false;
    auto meta=result.find("_meta");if(meta==result.end()||!meta->is_object())return false;
    auto info=meta->find("io.modelcontextprotocol/serverInfo");
    return info!=meta->end()&&value(*info,"name")=="gmailmcp";
}
struct Approval{
    Str message,question,allow,deny;
    String state,requestKey,fieldKey;
};
bool approvalKey(const String& key){
    return !key.empty()&&key.size()<=128&&key.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:-")==String::npos;
}
// Only exact once-only choices are submitted, with unchanged request keys/state.
std::optional<Approval> form(const Json& result,Str& reason){
    auto reject=[&](const wchar_t* stage)->std::optional<Approval>{reason=stage;return {};};
    if(value(result,"resultType")!="input_required")return reject(L"FORM_TYPE");
    auto state=value(result,"requestState");
    if(state.empty()||state.size()>65536||state.find('\0')!=state.npos)return reject(L"FORM_STATE");
    const auto requests=result.find("inputRequests");
    if(requests==result.end()||!requests->is_object()||requests->size()!=1)return reject(L"FORM_REQUEST");
    auto requestIt=requests->begin();auto requestKey=requestIt.key();const auto& request=requestIt.value();
    if(!approvalKey(requestKey)||value(request,"method")!="elicitation/create"||!request.contains("params")||!request["params"].is_object())return reject(L"FORM_REQUEST");
    const auto& params=request["params"];
    if(params.contains("mode")&&value(params,"mode")!="form")return reject(L"FORM_MODE");
    if(!params.contains("requestedSchema")||!params["requestedSchema"].is_object())return reject(L"FORM_SCHEMA");
    const auto& schema=params["requestedSchema"];
    if(value(schema,"type")!="object"||!schema.contains("properties")||!schema["properties"].is_object()||
        schema["properties"].size()!=1||!supportedSchema(schema))return reject(L"FORM_SCHEMA");
    auto fieldIt=schema["properties"].begin();auto fieldKey=fieldIt.key();const auto& field=fieldIt.value();
    if(!approvalKey(fieldKey)||!field.is_object()||field.contains("$ref"))return reject(L"FORM_FIELD");
    if(schema.contains("required")&&schema["required"]!=Json::array({fieldKey}))return reject(L"FORM_REQUIRED");
    bool useEnum=field.contains("enum"),useOneOf=field.contains("oneOf");
    if(useEnum==useOneOf||(field.contains("type")&&value(field,"type")!="string")||
       (useEnum&&value(field,"type")!="string"))return reject(L"FORM_CHOICES");
    const auto& options=field[useEnum?"enum":"oneOf"];
    if(!options.is_array()||options.size()<2||options.size()>8)return reject(L"FORM_CHOICES");
    const auto labels=field.find("enumNames");
    if(labels!=field.end()&&(!useEnum||!labels->is_array()||labels->size()>options.size()))return reject(L"FORM_LABELS");
    Approval a;a.message=wide(value(params,"message"));a.question=wide(value(field,"title"));a.state=std::move(state);
    a.requestKey=std::move(requestKey);a.fieldKey=std::move(fieldKey);
    if(!displayable(a.message,65536))return reject(L"FORM_MESSAGE");
    if(a.question.empty()&&!field.contains("title"))a.question=L"Подтвердить действие Gmail?";
    if(!displayable(a.question,300))return reject(L"FORM_TITLE");
    std::set<String> seen;
    for(size_t i=0;i<options.size();++i){
        String option;Str label;
        if(useEnum){
            if(!options[i].is_string())return reject(L"FORM_CHOICES");
            option=options[i].get<String>();
            if(labels!=field.end()&&i<labels->size()){
                if(!(*labels)[i].is_null()&&!(*labels)[i].is_string())return reject(L"FORM_LABELS");
                if((*labels)[i].is_string())label=wide((*labels)[i].get<String>());
            }
        }else{
            if(!options[i].is_object()||!options[i].contains("const")||!options[i]["const"].is_string())return reject(L"FORM_CHOICES");
            for(auto k=options[i].begin();k!=options[i].end();++k)
                if(k.key()!="const"&&k.key()!="title"&&k.key()!="type")return reject(L"FORM_CHOICES");
            if(options[i].contains("type")&&value(options[i],"type")!="string")return reject(L"FORM_CHOICES");
            option=value(options[i],"const");
            if(options[i].contains("title")){
                if(!options[i]["title"].is_string())return reject(L"FORM_LABELS");
                label=wide(value(options[i],"title"));
            }
        }
        if(!seen.insert(option).second)return reject(L"FORM_CHOICES");
        if(option=="ALLOW_ONCE"){
            if(label.empty())label=L"Разрешить один раз";
            if(!displayable(label,100))return reject(L"FORM_LABELS");
            a.allow=std::move(label);
        }else if(option=="DENY_ONCE"){
            if(label.empty())label=L"Не разрешать";
            if(!displayable(label,100))return reject(L"FORM_LABELS");
            a.deny=std::move(label);
        }else if(option!="ALLOW_AUDIENCE_ALWAYS"&&option!="ALLOW_TOOL_ALWAYS"&&option!="ALLOW_SESSION"&&option!="ALWAYS_ALLOW"&&option!="ALLOW_ALWAYS")return reject(L"FORM_OPTIONS");
    }
    if(a.allow.empty()||a.deny.empty()||a.allow==a.deny)return reject(L"FORM_ONCE");
    return a;
}
struct ApprovalCleanup{
    Job& job;
    ~ApprovalCleanup(){
        job.googleDecision.store(Choice::none);
        std::lock_guard lock(job.googleApprovalMutex);
        job.googleApprovalMessage.clear();job.googleApprovalQuestion.clear();
        job.googleAllowLabel.clear();job.googleDenyLabel.clear();job.googleTool.clear();
    }
};
Choice awaitApproval(Job& job,const Approval& a,const String& tool,Clock::time_point until){
    ApprovalCleanup guard{job};
    if(job.cancelled||Clock::now()>=until)return Choice::cancel;
    {
        std::lock_guard lock(job.googleApprovalMutex);
        job.googleApprovalMessage=a.message;job.googleApprovalQuestion=a.question;
        job.googleAllowLabel=a.allow;job.googleDenyLabel=a.deny;job.googleTool=wide(tool);
        job.googleDecision.store(Choice::pending);
    }
    job.stage.store(Job::Stage::waiting);
    while(!job.cancelled&&Clock::now()<until){
        const auto answer=job.googleDecision.load();
        if(answer==Choice::allowOnce||answer==Choice::denyOnce||answer==Choice::cancel)return answer;
        std::this_thread::sleep_for(milliseconds(40));
    }
    return Choice::cancel;
}
struct Session{
    Rpc rpc;Job& job;Clock::time_point deadline;int serial{};
    Str problem;
    bool sendPaused=false,readOnly=false;
    long remaining()const{
        return long(std::clamp(duration_cast<milliseconds>(deadline-Clock::now()).count(),int64_t(0),int64_t(150000)));
    }
    bool preflight(){
        // Use the same modern approval-capable protocol for public metadata
        // discovery and the three tools. No mailbox data or user text leaves.
        for(const String method:{"server/discover","tools/list"}){
            auto left=remaining();if(job.cancelled||!left){problem=L"Проверка Gmail MCP остановлена.";return false;}
            const auto id=++serial;
            auto meta=rpcParams("",Json::object())["_meta"];
            auto request=Json{{"jsonrpc","2.0"},{"id",id},{"method",method},{"params",{{"_meta",meta}}}}.dump();
            auto response=rpc(request,std::min(left,15000L));
            if(job.cancelled){problem=L"Проверка Gmail MCP остановлена.";return false;}
            auto result=rpcResult(response,id);
            if(result.is_null()){
                problem=diagnostic(response,id)+L" Проверка подключения не пройдена.";
                return false;
            }
            if(method=="server/discover"?!approvedVersion(result):!requiredTools(result)){
                problem=L"Gmail MCP: сервер не подтвердил совместимый протокол и инструменты. Проверка подключения не пройдена.";
                return false;
            }
        }
        return true;
    }
    Json call(const String& name,const Json& args){
        // Fixed internal call sites only; neither model nor email can pick tools.
        if((name!="send_message"&&name!="get_message"&&name!="search_threads")||(readOnly&&name=="send_message"))return {};
        Json params=rpcParams(name,args),inputs=Json::object();
        for(int round=0;round<=maxRounds;++round){
            auto left=remaining();if(job.cancelled||!left){problem=L"Запрос Gmail остановлен или истёк.";return {};}
            const auto id=++serial;
            auto request=Json{{"jsonrpc","2.0"},{"id",id},{"method","tools/call"},{"params",params}}.dump();
            struct Clear{String& value;~Clear(){SecureZeroMemory(value.data(),value.size());}} clear{request};
            auto response=rpc(request,std::min(left,30000L));
            if(job.cancelled){problem=L"Запрос Gmail остановлен.";return {};}
            if(response.status!=200){problem=diagnostic(response,id);return {};}
            auto result=rpcResult(response,id);
            if(result.is_null()){problem=diagnostic(response,id)+L" Некорректный ответ.";return {};}
            if(value(result,"resultType")=="complete"){
                auto obj=payload(result);
                if(obj.is_null())problem=L"Google отклонил запрос или вернул неподдерживаемый результат.";
                return obj;
            }
            if(name=="send_message"&&round==0&&value(result,"resultType")=="input_required")sendPaused=true;
            if(round==maxRounds){problem=L"Превышено число подтверждений Google.";return {};}
            Str reason;auto challenge=form(result,reason);
            if(!challenge){problem=L"Google запросил неподдерживаемое подтверждение ("+reason+L"). Операция остановлена.";return {};}
            auto answer=awaitApproval(job,*challenge,name,deadline);
            if(job.cancelled||!remaining()){problem=L"Подтверждение Google отменено или истекло.";return {};}
            Json decision;
            if(answer==Choice::allowOnce||answer==Choice::denyOnce){
                decision={{"action","accept"},{"content",{{challenge->fieldKey,answer==Choice::allowOnce?"ALLOW_ONCE":"DENY_ONCE"}}}};
            }else decision={{"action","cancel"}};
            inputs[challenge->requestKey]=std::move(decision);
            params["requestState"]=challenge->state;params["inputResponses"]=inputs;
            if(answer!=Choice::allowOnce){
                // Notify Google of the explicit negative choice exactly once.
                // Regardless of response, never proceed to another tool.
                const auto denyId=++serial;
                auto data=Json{{"jsonrpc","2.0"},{"id",denyId},{"method","tools/call"},{"params",params}}.dump();
                Clear wipe{data};rpc(data,std::min(remaining(),30000L));
                problem=L"Подтверждение Google отклонено.";return {};
            }
            if(name=="send_message")sendPaused=false;
            job.stage.store(name=="send_message"?Job::Stage::sending:Job::Stage::receiving);
        }
        return {};
    }
};

using Headers=std::map<String,String>;
bool splitMime(const String& raw,Headers& headers,String& body){
    if(raw.empty()||raw.size()>maxMime||raw.find('\0')!=raw.npos)return false;
    auto p=raw.find("\r\n\r\n");size_t sep=4;
    if(p==raw.npos){p=raw.find("\n\n");sep=2;}
    if(p==raw.npos||p>32768)return false;
    std::istringstream in(raw.substr(0,p));String line,key;
    while(std::getline(in,line)){
        if(!line.empty()&&line.back()=='\r')line.pop_back();
        if(line.empty()||line.find('\r')!=line.npos)return false;
        if(line.front()==' '||line.front()=='\t'){
            if(key.empty())return false;headers[key]+=" "+stripped(line);continue;
        }
        auto colon=line.find(':');if(!colon||colon==line.npos)return false;
        key=asciiLower(line.substr(0,colon));
        if(key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=key.npos)return false;
        // Received and other trace headers can repeat. Correlation and MIME
        // interpretation fields may not.
        if(headers.contains(key)){
            if(key=="from"||key=="to"||key=="cc"||key=="bcc"||key=="reply-to"||
               key=="subject"||key=="message-id"||key=="in-reply-to"||
               key=="content-type"||key=="content-transfer-encoding"||key=="content-disposition")return false;
            continue;
        }
        headers[key]=stripped(line.substr(colon+1));
    }
    body=raw.substr(p+sep);return !headers.empty();
}
String header(const Headers& h,const char* key){auto i=h.find(key);return i==h.end()?String{}:i->second;}
int hexValue(char c){
    if(c>='0'&&c<='9')return c-'0';
    if(c>='a'&&c<='f')return c-'a'+10;
    if(c>='A'&&c<='F')return c-'A'+10;return -1;
}
String base64decode(String in,bool url){
    if(in.empty()||in.size()>maxRpc)return {};
    if(url){
        if(in.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_=+/")!=in.npos)return {};
        if(in.find_first_of("-_")!=in.npos&&in.find_first_of("+/")!=in.npos)return {};
        // Gmail API normally uses base64url; standard base64 is accepted only
        // for a documented literal raw MIME field, after strict decoding.
        for(auto& c:in){if(c=='-')c='+';else if(c=='_')c='/';}
        auto pad=in.find('=');
        if(pad!=in.npos&&(in.size()-pad>2||in.find_first_not_of('=',pad)!=in.npos))return {};
        if(pad!=in.npos&&in.size()%4)return {};
        if(pad==in.npos){if(in.size()%4==1)return {};while(in.size()%4)in+='=';}
    }
    DWORD size=DWORD(in.size());String out(size,0);
    if(!CryptStringToBinaryA(in.c_str(),DWORD(in.size()),CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,
                            reinterpret_cast<BYTE*>(out.data()),&size,nullptr,nullptr)||size>maxMime)return {};
    out.resize(size);return out;
}
String rawMime(const Json& message){
    auto raw=value(message,"raw");
    Headers h;String body;
    if(splitMime(raw,h,body))return raw;
    raw=base64decode(std::move(raw),true);
    h.clear();body.clear();return splitMime(raw,h,body)?raw:String{};
}
String boundaryValue(const String& headerValue){
    auto tag=asciiLower(headerValue);auto at=tag.find("boundary=");
    if(at==String::npos)return {};
    at+=9;auto tail=headerValue.substr(at);String b;
    if(tail.starts_with('"')){auto end=tail.find('"',1);if(end==String::npos)return {};b=tail.substr(1,end-1);}
    else b=stripped(tail.substr(0,tail.find(';')));
    if(b.empty()||b.size()>70||b.find_first_of("\r\n")!=b.npos)return {};
    return b;
}
String plainSent(const Headers& h,const String& body,int depth=0){
    if(depth>3||!header(h,"content-disposition").empty())return {};
    auto type=asciiLower(header(h,"content-type"));auto enc=asciiLower(header(h,"content-transfer-encoding"));
    if(type.starts_with("multipart/alternative")){
        auto boundary=boundaryValue(header(h,"content-type"));if(boundary.empty())return {};
        if(!enc.empty()&&enc!="7bit"&&enc!="8bit"&&enc!="binary")return {};
        const String delimiter="--"+boundary;
        String found;size_t count=0;bool closed=false;
        size_t cursor=0;
        while(cursor<body.size()&&count<8){
            auto end=body.find('\n',cursor);auto line=body.substr(cursor,end==body.npos?body.npos:end-cursor);
            if(line.ends_with('\r'))line.pop_back();
            if(line==delimiter+"--"){closed=true;break;}
            if(line!=delimiter){if(end==body.npos)break;cursor=end+1;continue;}
            if(end==body.npos)break;
            auto start=end+1;auto next=body.find("\n"+delimiter,start);
            if(next==body.npos)break;
            ++count;Headers sub;String payload;
            if(!splitMime(body.substr(start,next-start),sub,payload))return {};
            auto piece=plainSent(sub,payload,depth+1);
            if(!piece.empty()){if(!found.empty())return {};found=std::move(piece);}
            cursor=next+1;
        }
        return closed?found:String{};
    }
    if(!type.empty()&&!type.starts_with("text/plain"))return {};
    if(enc.empty()||enc=="7bit"||enc=="8bit"||enc=="binary")return body;
    if(enc=="base64")return base64decode(body,false);
    if(enc!="quoted-printable")return {};
    String out;
    for(size_t i=0;i<body.size();++i){
        if(body[i]!='='){out+=body[i];continue;}
        if(i+1<body.size()&&body[i+1]=='\n'){++i;continue;}
        if(i+2<body.size()&&body[i+1]=='\r'&&body[i+2]=='\n'){i+=2;continue;}
        if(i+2>=body.size())return {};
        auto hi=hexValue(body[i+1]),lo=hexValue(body[i+2]);if(hi<0||lo<0)return {};
        out+=char(hi*16+lo);i+=2;
    }
    return out;
}
bool hasLabel(const Json& message,const char* required){
    auto labels=message.find("labelIds");if(labels==message.end()||!labels->is_array()||labels->size()>128)return false;
    bool found=false;for(const auto& label:*labels){
        if(!label.is_string())return false;
        if(label==required)found=true;
        if(label=="TRASH"||label=="SPAM"||label=="DRAFT")return false;
    }
    return found;
}
bool completeRawIdentity(Json& item,Session& session,const String& id,const String& thread,
                         const String& from,const String& to,const char* label,Str& reason){
    if(item.is_null()){reason=L"RAW_RPC: "+session.problem;return false;}
    if(!item.is_object()){reason=L"RAW_OBJECT";return false;}
    if(item.contains("id")&&value(item,"id")!=id){reason=L"RAW_ID";return false;}
    if(item.contains("threadId")&&value(item,"threadId")!=thread){reason=L"RAW_THREAD";return false;}
    if(!item.contains("raw")||value(item,"raw").empty()){reason=L"RAW_CONTENT";return false;}
    if(item.contains("id")&&item.contains("threadId"))return true;
    // RAW may omit envelope identifiers. Obtain only metadata of this exact
    // already-known message; never broaden searches or read a substitute body.
    const auto metadata=session.call("get_message",{{"messageId",id},{"messageFormat","METADATA_ONLY"}});
    if(metadata.is_null()){reason=L"RAW_METADATA_RPC: "+session.problem;return false;}
    if(value(metadata,"id")!=id||value(metadata,"threadId")!=thread||
       !exactMail(value(metadata,"sender"),from)||!onlyRecipient(metadata,to)||!hasLabel(metadata,label)){
        reason=L"RAW_METADATA_IDENTITY";return false;
    }
    item["id"]=id;item["threadId"]=thread;return true;
}
String sentMessageId(const Json& item,const String& id,const String& thread,const String& owner,
                     const String& target,const String& subject,Str& reason){
    if(value(item,"id")!=id){reason=L"SENT_ID";return {};}
    if(value(item,"threadId")!=thread){reason=L"SENT_THREAD";return {};}
    auto raw=rawMime(item);Headers h;String body;
    if(!splitMime(raw,h,body)){reason=L"SENT_MIME";return {};}
    if(!exactMail(header(h,"from"),owner)){reason=L"SENT_FROM";return {};}
    if(!exactMail(header(h,"to"),target)||!header(h,"cc").empty()||!header(h,"bcc").empty()){reason=L"SENT_TO";return {};}
    if(!exactSubject(header(h,"subject"),subject,false)||!header(h,"in-reply-to").empty()){reason=L"SENT_SUBJECT";return {};}
    // Random subject and first-line marker must both match the exact own mail.
    auto sent=plainSent(h,body);auto first=sent.find_first_of("\r\n");
    if(first==sent.npos||sent.substr(0,first)!=subject){reason=L"SENT_MARKER";return {};}
    auto tag=header(h,"message-id");if(!msgId(tag)){reason=L"SENT_MESSAGE_ID";return {};}
    return tag;
}
bool sameCandidate(const Json& m,const String& sent,const String& owner,
                   const String& target,const String& subject){
    auto id=value(m,"id");
    return gmailId(id)&&id!=sent&&exactMail(value(m,"sender"),target)&&onlyRecipient(m,owner)&&
        exactSubject(value(m,"subject"),subject,true)&&inbox(m);
}
Str replyBody(const Json& item,const String& id,const String& thread,const String& owner,
              const String& target,const String& subject,const String& tag,const String& uuid,Str& reason,bool& html){
    if(value(item,"id")!=id||value(item,"threadId")!=thread){reason=L"REPLY_IDENTITY";return {};}
    auto raw=rawMime(item);Headers h;String body;
    if(!splitMime(raw,h,body)){reason=L"REPLY_MIME";return {};}
    if(!exactMail(header(h,"from"),target)){reason=L"REPLY_FROM";return {};}
    if(!exactMail(header(h,"to"),owner)||!header(h,"cc").empty()||!header(h,"bcc").empty()){reason=L"REPLY_TO";return {};}
    if(!exactSubject(header(h,"subject"),subject,true)){reason=L"REPLY_SUBJECT";return {};}
    if(header(h,"in-reply-to")!=tag){reason=L"REPLY_CORRELATION";return {};}
    auto answer=readEmailOAuth(raw,tag,wide(target),uuid,html);
    if(answer.empty())reason=html?L"REPLY_HTML_BODY":L"REPLY_BODY";
    return answer;
}
// Exact known terminal Dot service footers. Never scrape an arbitrary JSON
// object out of a longer message, and never follow a link in a footer.
bool dotFooter(const Str& value){
    // Allow hard/soft line wrapping in the known footer only. JSON text and
    // proposed URL are never normalized or reconstructed.
    auto footer=trim(value);
    // The real Dot email plain-text alternative inserts a standalone --- before its footer.
    auto delimiter=footer.find(L'\n');
    if(delimiter!=Str::npos&&trim(footer.substr(0,delimiter))==L"---")footer=trim(footer.substr(delimiter+1));
    Str line;bool space=false;
    for(auto c:footer){
        if(c==L' '||c==L'\t'||c==L'\r'||c==L'\n'){space=!line.empty();continue;}
        if(space){line+=L' ';space=false;}line+=c;
    }
    return line==L"Enviado por un dot, un asistente personal en ChatGPT."||
           line==L"Enviado por un dot (https://chatgpt.com/dots), un asistente personal en ChatGPT."||
           line==L"Enviado por un [dot](https://chatgpt.com/dots), un asistente personal en ChatGPT."||
           line==L"Enviado por un dot <https://chatgpt.com/dots>, un asistente personal en ChatGPT.";
}
Str withoutFooter(const Str& text){
    // Check the bounded final footer region, without cutting arbitrary tail.
    auto start=text.rfind(L"Enviado por un ");
    if(start!=Str::npos&&start>0&&text[start-1]==L'\n'&&dotFooter(text.substr(start)))return trim(text.substr(0,start));
    return text;
}
std::optional<size_t> jsonEnd(const Str& text){
    if(text.empty()||text.front()!=L'{'||text.size()>49152)return {};
    std::vector<wchar_t> stack;bool string=false,escaped=false;
    for(size_t i=0;i<text.size();++i){
        auto c=text[i];
        if(string){
            if(escaped){escaped=false;continue;}
            if(c==L'\\'){escaped=true;continue;}
            if(c==L'"')string=false;
            else if(c<32)return {};
            continue;
        }
        if(c==L'"'){string=true;continue;}
        if(c==L'{'||c==L'['){if(stack.size()>=32)return {};stack.push_back(c);continue;}
        if(c==L'}'||c==L']'){
            if(stack.empty()||(c==L'}'?stack.back()!=L'{':stack.back()!=L'['))return {};
            stack.pop_back();if(stack.empty())return i+1;
        }
    }
    return {};
}
Result parseOAuthReply(Str answer,bool html,bool recovering,const Context& context,const String& uuid){
    auto invalid=[&](const wchar_t* code){
        Result r;r.fromMail=true;r.resumeUuid=wide(uuid);
        // This is inert display-only text, never a candidate action or logged.
        for(auto c:answer){
            if(r.reply.size()>=4096){r.reply+=L"…";break;}
            if((c<32&&c!=L'\n'&&c!=L'\r'&&c!=L'\t')||c==127||
               (c>=0x202a&&c<=0x202e)||(c>=0x2066&&c<=0x2069))continue;
            r.reply+=c;
        }
        r.error=L"Ответ Gmail не удалось безопасно разобрать ("+Str(html?L"HTML_":L"PLAIN_")+code+L").";
        return r;
    };
    if(!answer.empty()&&answer.front()==0xfeff)answer.erase(0,1);
    answer=trim(answer);
    if(answer.empty())return invalid(L"EMPTY");
    if(answer.front()!=L'{'){
        // Ordinary prose may be shown, but HTML or a plaintext marker can
        // never smuggle a plan through this path.
        auto visible=withoutFooter(answer);
        auto result=parseReply(visible,context);
        if(!result.error.empty()||!result.actions.empty())return invalid(L"PREFIX");
        result.fromMail=true;return result;
    }
    auto end=jsonEnd(answer);
    if(!end)return invalid(L"JSON_SHAPE");
    auto tail=answer.substr(*end);
    if(!trim(tail).empty()){
        // A footer must be separated from the complete object by a line break.
        auto first=tail.find_first_not_of(L" \t\r\n");
        if(first==Str::npos||tail.substr(0,first).find(L'\n')==Str::npos||!dotFooter(trim(tail)))return invalid(L"TRAILER");
    }
    auto object=answer.substr(0,*end);
    auto result=parseReply(object,context);
    if(!result.error.empty())return invalid(L"JSON_SCHEMA");
    // The text obtained from HTML is not markup, but remains lower-trust.
    // Only one ordinary public HTTPS navigation may be proposed for explicit
    // local approval. No search, DOM actions, autofill, or side effects.
    if((html||recovering)&&!result.actions.empty()&&(result.actions.size()!=1||!mailHtmlNavigation(result.actions.front())))
        return invalid(L"ACTION_POLICY");
    result.fromMail=true;return result;
}
Result failureText(Str s,Str resume={}){Result result{};result.error=std::move(s);result.fromMail=true;result.resumeUuid=std::move(resume);return result;}
Result run(const Request& req,Job& job,const Str& verified,Rpc rpc,String uuid,unsigned timeoutMs,unsigned pollMs){
    if(job.cancelled)return failureText(L"Запрос Gmail остановлен.");
    const auto owner=asciiLower(utf8(verified)),target=asciiLower(utf8(recipient));
    const bool recovering=!req.resumeNonce.empty();
    if(req.config.mode!=Mode::mail||!req.config.useOAuth||!mailbox(owner)||
       asciiLower(utf8(req.config.sender))!=owner||asciiLower(utf8(req.config.recipient))!=target||owner==target||
       !nonceValid(uuid)||(recovering&&utf8(req.resumeNonce)!=uuid)||
       (!recovering&&(req.messages.empty()||!req.messages.back().user||trim(req.messages.back().text).empty()||
       req.messages.back().text.size()>16000)))return failureText(L"Не подтверждён источник Gmail или запрос Helly.");
    Request outbound;
    String body;
    if(!recovering){
        outbound.messages.push_back(req.messages.back());
        if(!req.context.autoAttached)outbound.context=req.context;
        body=oauthMailBody(outbound,uuid);
        if(body.empty()||body.size()>65536)return failureText(L"Запрос слишком велик для почтового режима.");
    }
    const auto subject="GLASS / Helly "+uuid;
    Session session{std::move(rpc),job,Clock::now()+milliseconds(timeoutMs),0,{}};
    session.readOnly=recovering;
    job.stage.store(Job::Stage::connecting);
    if(!session.preflight()){
        SecureZeroMemory(body.data(),body.size());
        return failureText(session.problem+L" Письмо не отправлялось.");
    }
    String sent,thread;
    if(!recovering){
        job.stage.store(Job::Stage::sending);
        auto send=session.call("send_message",{{"to",Json::array({target})},{"subject",subject},{"body",body},{"includeSignature",false}});
        SecureZeroMemory(body.data(),body.size());
        if(send.is_null())return failureText(session.problem+(session.sendPaused?L" Google остановил отправку до подтверждения. Письмо не отправлялось.":L" Отправка не подтверждена; письмо могло быть отправлено. Не повторяю автоматически."),session.sendPaused?Str{}:wide(uuid));
        sent=value(send,"id");thread=value(send,"threadId");
        if(!gmailId(sent)||!gmailId(thread))return failureText(L"Gmail не подтвердил идентификаторы отправки. Повторной отправки не будет.",wide(uuid));
    }else{
        // Explicit recovery never constructs or invokes send_message.
        job.stage.store(Job::Stage::receiving);
        const String query="in:sent from:"+owner+" to:"+target+" subject:\""+uuid+"\"";
        auto found=session.call("search_threads",{{"query",query},{"pageSize",5},{"includeTrash",false},{"view","THREAD_VIEW_MINIMAL"}});
        if(found.is_null())return failureText(L"Восстановление: "+session.problem+L" Ничего не отправлялось.");
        if(found.contains("omittedContent")||(found.contains("nextPageToken")&&
            (!found["nextPageToken"].is_string()||!value(found,"nextPageToken").empty())))
            return failureText(L"Восстановление: неполная выдача Gmail. Ничего не отправлялось.");
        auto threads=found.find("threads");
        if(threads==found.end()||!threads->is_array()||threads->size()>5)
            return failureText(L"Восстановление: исходное письмо не найдено. Ничего не отправлялось.");
        std::set<String> seenThreads;
        for(const auto& t:*threads){
            auto tid=value(t,"id");auto count=t.find("messageCount");
            if(!gmailId(tid)||!seenThreads.insert(tid).second||count==t.end()||!count->is_number_integer()||*count<1||*count>5||
               !t.contains("messages")||!t["messages"].is_array()||t["messages"].size()!=count->get<size_t>())
                return failureText(L"Восстановление: неполная цепочка Gmail. Ничего не отправлялось.");
            for(const auto& m:t["messages"]){
                auto mid=value(m,"id");
                if(!gmailId(mid)||!exactMail(value(m,"sender"),owner)||!onlyRecipient(m,target)||
                   !exactSubject(value(m,"subject"),subject,false)||!hasLabel(m,"SENT"))continue;
                if(m.contains("threadId")&&value(m,"threadId")!=tid)
                    return failureText(L"Восстановление: неправильная цепочка Gmail.");
                if(!sent.empty())return failureText(L"Восстановление: несколько подходящих исходных писем. Ничего не отправлялось.");
                sent=mid;thread=tid;
            }
        }
        if(sent.empty())return failureText(L"Восстановление: исходное письмо не найдено. Ничего не отправлялось.");
    }
    auto recoveryFailure=[&](Str info){return failureText(std::move(info),wide(uuid));};
    job.stage.store(Job::Stage::receiving);
    auto own=session.call("get_message",{{"messageId",sent},{"messageFormat","RAW"}});
    Str reason;
    if(!completeRawIdentity(own,session,sent,thread,owner,target,"SENT",reason))
        return recoveryFailure(L"Не удалось прочитать исходное письмо ("+reason+L"). Повторной отправки не будет.");
    const auto tag=sentMessageId(own,sent,thread,owner,target,subject,reason);
    if(tag.empty())return recoveryFailure(L"Не удалось проверить точный Message-ID ("+reason+L"). Повторной отправки не будет.");
    // Exact random subject, fixed verified recipient and sender. No mailbox
    // listing, no unrelated data fetch, no pagination/broadening after DLP.
    const String query="in:inbox from:"+target+" to:"+owner+" subject:\""+uuid+"\"";
    const Json searchArgs={{"query",query},{"pageSize",5},{"includeTrash",false},{"view","THREAD_VIEW_MINIMAL"}};
    job.stage.store(Job::Stage::waiting);
    while(!job.cancelled&&session.remaining()){
        auto found=session.call("search_threads",searchArgs);
        if(found.is_null())return recoveryFailure(session.problem+L" Письмо уже отправлено; повторной отправки не будет.");
        if(found.contains("omittedContent")||(found.contains("nextPageToken")&&
           (!found["nextPageToken"].is_string()||!value(found,"nextPageToken").empty())))
            return recoveryFailure(L"Google ограничил или разбил результаты поиска. Чтение остановлено без обхода ограничений.");
        String candidate;
        auto threads=found.find("threads");
        if(threads!=found.end()){
            if(!threads->is_array()||threads->size()>5)return recoveryFailure(L"Некорректный список цепочек Gmail.");
            bool sameThread=false;
            for(const auto& t:*threads){
                if(value(t,"id")!=thread)continue; // never inspect unrelated thread messages
                if(sameThread)return recoveryFailure(L"Неоднозначная цепочка ответа Gmail.");
                sameThread=true;
                auto count=t.find("messageCount");
                if(count==t.end()||!count->is_number_integer()||*count<1||*count>5||
                   !t.contains("messages")||!t["messages"].is_array()||t["messages"].size()>5||
                   t["messages"].size()!=count->get<size_t>())
                    return recoveryFailure(L"Цепочка Gmail неполная; чтение остановлено.");
                for(const auto& m:t["messages"]){
                    if(!sameCandidate(m,sent,owner,target,subject))continue;
                    auto mid=value(m,"threadId");
                    if(!mid.empty()&&mid!=thread)return recoveryFailure(L"Несовпадение цепочки ответа Gmail.");
                    if(!candidate.empty())return recoveryFailure(L"Несколько подходящих ответов Gmail. Чтение остановлено.");
                    candidate=value(m,"id");
                }
            }
        }else if(!found.empty()&&!(found.size()==1&&value(found,"resultCountEstimate")=="0"))return recoveryFailure(L"Неподдерживаемый результат поиска Gmail.");
        if(!candidate.empty()){
            job.stage.store(Job::Stage::receiving);
            auto item=session.call("get_message",{{"messageId",candidate},{"messageFormat","RAW"}});
            if(!completeRawIdentity(item,session,candidate,thread,target,owner,"INBOX",reason))
                return recoveryFailure(L"Не удалось прочитать ответ Gmail ("+reason+L").");
            bool html=false;auto answer=replyBody(item,candidate,thread,owner,target,subject,tag,uuid,reason,html);
            if(answer.empty()||job.cancelled||!session.remaining())
                return recoveryFailure(L"Ответ Gmail не прошёл проверку ("+reason+L").");
            return parseOAuthReply(std::move(answer),html,recovering,outbound.context,uuid);
        }
        job.stage.store(Job::Stage::waiting);
        // Normal bounded polling of the one known correlation; failed HTTP,
        // policy or malformed responses stop immediately and never auto-retry.
        auto pause=Clock::now()+milliseconds(pollMs);
        while(!job.cancelled&&session.remaining()&&Clock::now()<pause)
            std::this_thread::sleep_for(milliseconds(40));
    }
    return recoveryFailure(job.cancelled?L"Запрос остановлен. Уже отправленное письмо может прийти позже.":
        L"Ответ не получен вовремя. Письмо уже отправлено; автоматического повтора не будет.");
}

struct CurlRequest{
    Job& job;CURL* curl{};curl_slist* headers{};String body;
    explicit CurlRequest(Job& j):job(j),curl(curl_easy_init()){}
    ~CurlRequest(){
        if(curl)curl_easy_cleanup(curl);
        for(auto p=headers;p;p=p->next)if(p->data)SecureZeroMemory(p->data,std::strlen(p->data));
        curl_slist_free_all(headers);SecureZeroMemory(body.data(),body.size());
    }
    bool add(const String& line){auto p=curl_slist_append(headers,line.c_str());if(!p)return false;headers=p;return true;}
    static int progress(void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t){return static_cast<CurlRequest*>(p)->job.cancelled?1:0;}
    static size_t receive(char* bytes,size_t size,size_t n,void* p){
        auto& t=*static_cast<CurlRequest*>(p);
        if(t.job.cancelled||(size&&n>maxRpc/size))return 0;
        auto count=size*n;if(count>maxRpc-t.body.size())return 0;
        try{t.body.append(bytes,count);}catch(...){return 0;}return count;
    }
    HttpResponse perform(const String& data,const String& token,long ms){
        if(!curl||job.cancelled||ms<=0)return {};
        String authorization="Authorization: Bearer "+token;
        bool ok=add(authorization)&&add("Content-Type: application/json")&&add("Accept: application/json, text/event-stream")&&
           add("MCP-Protocol-Version: 2026-07-28")&&add("Accept-Language: ru-RU, ru;q=0.9, en;q=0.8");
        SecureZeroMemory(authorization.data(),authorization.size());if(!ok)return {};
        auto routing=routeHeaders(data);if(routing.empty())return {};
        for(const auto& line:routing)if(!add(line))return {};
        auto set=[&](CURLoption key,auto v){if(ok&&curl_easy_setopt(curl,key,v)!=CURLE_OK)ok=false;};
        set(CURLOPT_URL,endpoint);set(CURLOPT_PROTOCOLS_STR,"https");set(CURLOPT_FOLLOWLOCATION,0L);set(CURLOPT_PROXY,"");
        set(CURLOPT_SSL_VERIFYPEER,1L);set(CURLOPT_SSL_VERIFYHOST,2L);set(CURLOPT_SSLVERSION,long(CURL_SSLVERSION_TLSv1_2));
        set(CURLOPT_NOSIGNAL,1L);set(CURLOPT_TIMEOUT_MS,ms);set(CURLOPT_CONNECTTIMEOUT_MS,std::min(ms,12000L));
        set(CURLOPT_XFERINFOFUNCTION,&progress);set(CURLOPT_XFERINFODATA,this);set(CURLOPT_NOPROGRESS,0L);
        set(CURLOPT_WRITEFUNCTION,&receive);set(CURLOPT_WRITEDATA,this);set(CURLOPT_HTTPHEADER,headers);
        set(CURLOPT_POST,1L);set(CURLOPT_POSTFIELDS,data.c_str());set(CURLOPT_POSTFIELDSIZE_LARGE,curl_off_t(data.size()));
        if(!ok)return {};
        const auto code=curl_easy_perform(curl);
        if(code!=CURLE_OK||job.cancelled)return {0,{},{},int(code)};
        long status{};char* type{};
        curl_easy_getinfo(curl,CURLINFO_RESPONSE_CODE,&status);curl_easy_getinfo(curl,CURLINFO_CONTENT_TYPE,&type);
        return {status,type?type:"",std::move(body)};
    }
};
}
Result exchangeGmailMcp(const Request& req,Job& job,const Str& accessToken,const Str& verifiedSender){
    if(!req.oauth.connected()||lower(req.oauth.owner)!=lower(verifiedSender))return failureText(L"Владелец Google не подтверждён.");
    String token=utf8(accessToken);
    struct Wipe{String& token;~Wipe(){SecureZeroMemory(token.data(),token.size());}} wipe{token};
    if(!boundedPrintable(token,8192))return failureText(L"Недействительный токен Google.");
    try{
        return run(req,job,verifiedSender,[&](const String& data,long ms){
            CurlRequest transaction(job);return transaction.perform(data,token,ms);
        },req.resumeNonce.empty()?utf8(newId()):utf8(req.resumeNonce),150000,5000);
    }catch(...){return failureText(L"Почтовый запрос остановлен. Отправка не подтверждена; автоматического повтора не будет.");}
}
#ifdef GLASS_GMAIL_MCP_TEST
std::vector<std::string> gmailMcpFixtureHeaders(const std::string& data){return routeHeaders(data);}
Result exchangeGmailMcpFixture(const Request& req,Job& job,const Str& verified,
                               GmailMcpFixtureRpc fixture,String uuid,unsigned timeoutMs){
    try{
        return run(req,job,verified,[&](const String& data,long){
            auto r=fixture(data);return HttpResponse{r.status,std::move(r.contentType),std::move(r.body)};
        },std::move(uuid),timeoutMs,40);
    }catch(...){return failureText(L"Fixture stopped.");}
}
#endif
} // namespace glass::helly
