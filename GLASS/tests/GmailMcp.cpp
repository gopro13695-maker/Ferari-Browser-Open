#include "helly/GmailMcp.h"
#include "helly/Json.h"
#include <windows.h>
#include <chrono>
#include <thread>
#include <iostream>
#include <vector>

using namespace glass;
using namespace glass::helly;
using namespace std::chrono;
using Choice=Job::GoogleApprovalDecision;
namespace{
constexpr char uuid[]="01234567-89ab-4cde-8fed-0123456789ab";
const std::string subject=std::string("GLASS / Helly ")+uuid;
constexpr char owner[]="fixture@gmail.com";
constexpr wchar_t ownerW[]=L"fixture@gmail.com";
constexpr char target[]="helly@example.invalid";
constexpr char sentId[]="sentABC",threadId[]="threadABC",replyId[]="replyABC";
constexpr char tag[]="<CAabc+def@mail.gmail.com>";
int failures{},checks{};
#define CHECK(x) do{++checks;if(!(x)){++failures;std::cerr<<"FAIL line "<<__LINE__<<": " #x "\n";}}while(false)
Json complete(Json payload){return {{"resultType","complete"},{"structuredContent",std::move(payload)}};}
GmailMcpFixtureResponse frame(const Json& request,Json result,bool sse=false){
    auto body=Json{{"jsonrpc","2.0"},{"id",request.at("id")},{"result",std::move(result)}}.dump();
    if(sse)return {200,"text/event-stream",": heartbeat\r\nevent: message\r\ndata: "+body+"\r\n\r\n"};
    return {200,"application/json; charset=utf-8",std::move(body)};
}
Json challenge(){
    Json field={{"type","string"},{"title","Google's actual question"},
                {"enum",Json::array({"ALLOW_ONCE","ALLOW_AUDIENCE_ALWAYS","ALLOW_TOOL_ALWAYS","DENY_ONCE"})},
                {"enumNames",Json::array({"Allow once","Always recipients","Always tool","Deny"})}};
    return {{"resultType","input_required"},{"requestState","opaque_state_9"},
         {"inputRequests",{{"approval_choice",{{"method","elicitation/create"},{"params",
           {{"mode","form"},{"message","Exact Google preview: fixture@example.invalid"},
            {"requestedSchema",{{"type","object"},{"required",Json::array({"approval_choice"})},
                                 {"properties",{{"approval_choice",field}}}}}}}}}}}};
}
std::string sentRaw(std::string marker=subject,std::string mid=tag){
    return std::string("From: ")+owner+"\r\nTo: "+target+"\r\nSubject: "+subject+"\r\nMessage-ID: "+mid+
        "\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\n"+marker+"\r\n\r\nUser request";
}
std::string replyRaw(std::string mid=tag,std::string from=target,std::string to=owner){
    return "From: "+from+"\r\nTo: "+to+"\r\nSubject: Re: "+subject+"\r\nIn-Reply-To: "+mid+
        "\r\nMessage-ID: <reply@mail.gmail.com>\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\nVerified synthetic answer";
}
std::string base64url(std::string_view value){
    const char alpha[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;unsigned acc=0;int bits=0;
    for(unsigned char c:value){acc=(acc<<8)|c;bits+=8;while(bits>=6){bits-=6;out+=alpha[(acc>>bits)&63];}}
    if(bits)out+=alpha[(acc<<(6-bits))&63];
    return out;
}
Json item(std::string id,std::string thread,std::string raw,bool encoded=false){
    return {{"id",id},{"threadId",thread},{"raw",encoded?base64url(raw):raw}};
}
Json message(std::string id=replyId,std::string sender=target,std::string to=owner,std::string subj="Re: "+subject){
    return {{"id",id},{"threadId",threadId},{"sender",sender},{"toRecipients",Json::array({to})},
            {"subject",subj},{"labelIds",Json::array({"INBOX"})}};
}
Json listing(std::vector<Json> messages={message()}){
    return {{"threads",Json::array({Json{{"id",threadId},{"messageCount",messages.size()},{"messages",messages}}})}};
}
Request request(){
    Request req;req.config.mode=Mode::mail;req.config.useOAuth=true;req.config.sender=ownerW;
    req.messages={{true,L"PREVIOUS_PRIVATE_TRANSCRIPT"},{false,L"PREVIOUS_ASSISTANT_PRIVATE"},{true,L"Latest explicit user request"}};
    return req;
}
struct Flow{
    Job& job;std::vector<Json> calls;
    unsigned sends{},gets{},searches{},metadataGets{};
    bool askSend{},askGet{},emptyFirst{},denyExpected{},cancelExpected{},autoContext{},attachedContext{};
    Json found=listing(),searchAnswer{};
    std::string own=sentRaw(),reply=replyRaw(),replyThread=threadId;
    long sendStatus=200,discoverStatus=200,listStatus=200;
    bool wrongProtocol{},missingTool{},duplicateTool{},annotatedTool{},wrongSchema{};
    bool wrongRpcId{},duplicateResponse{},malformedForm{},cancelAfterSend{},rejectGet{};
    bool sentForReal{},askedGet{};
    int formVariant{};
    bool recovering{},rawMissingIdentity{},badMetadata{},duplicateSent{},wrongSentSubject{},noSent{};
    GmailMcpFixtureResponse operator()(const std::string& bytes){
        Json j=Json::parse(bytes);calls.push_back(j);
        CHECK(j["jsonrpc"]=="2.0");
        CHECK(j["id"].get<int>()==int(calls.size()));
        CHECK(j["params"]["_meta"]["io.modelcontextprotocol/protocolVersion"]=="2026-07-28");
        CHECK(j["params"]["_meta"]["io.modelcontextprotocol/clientCapabilities"]["elicitation"]["form"].is_object());
        auto p=j["params"];
        auto route=gmailMcpFixtureHeaders(bytes);
        auto method=j["method"].get<std::string>();
        CHECK(!route.empty()&&route[0]=="Mcp-Method: "+method);
        if(method=="server/discover"){
            CHECK(calls.size()==1&&p.size()==1&&p.contains("_meta")&&route.size()==1);
            if(discoverStatus!=200)return {discoverStatus,"application/json",Json{{"id",j["id"]},{"jsonrpc","2.0"},{"error",{{"code",-32020},{"message","Header mismatch"}}}}.dump()};
            return frame(j,{{"resultType","complete"},{"supportedVersions",Json::array({wrongProtocol?"2025-06-18":"2026-07-28"})},{"capabilities",{{"tools",Json::object()}}},{"_meta",{{"io.modelcontextprotocol/serverInfo",{{"name","gmailmcp"},{"version","ESF"}}}}}});
        }
        if(method=="tools/list"){
            CHECK(calls.size()==2&&p.size()==1&&p.contains("_meta")&&route.size()==1);
            if(listStatus!=200)return {listStatus,"application/json",Json{{"id",j["id"]},{"jsonrpc","2.0"},{"error",{{"code",-32020},{"message","Header mismatch"}}}}.dump()};
            auto tool=[](const std::string& name,Json props){return Json{{"name",name},{"inputSchema",{{"type","object"},{"properties",props}}}};};
            auto send=tool("send_message",{{"to",{{"type","array"},{"items",{{"type","string"}}}}},{"subject",{{"type","string"}}},{"body",{{"type","string"}}},{"includeSignature",{{"type","boolean"}}}});
            if(annotatedTool)send["inputSchema"]["properties"]["body"]["x-mcp-header"]="Mcp-Param-Body";
            if(wrongSchema)send["inputSchema"]["properties"]["to"]["type"]="string";
            Json tools=Json::array({send,tool("get_message",{{"messageId",{{"type","string"}}},{"messageFormat",{{"type","string"},{"enum",Json::array({"RAW"})}}}})});
            if(!missingTool)tools.push_back(tool("search_threads",{{"query",{{"type","string"}}},{"pageSize",{{"type","integer"}}},{"includeTrash",{{"type","boolean"}}},{"view",{{"type","string"},{"enum",Json::array({"THREAD_VIEW_MINIMAL"})}}}}));
            if(duplicateTool)tools.push_back(send);
            return frame(j,{{"resultType","complete"},{"tools",tools}},true);
        }
        CHECK(method=="tools/call");
        auto a=p["arguments"];auto name=p["name"].get<std::string>();
        CHECK(route.size()==2&&route[1]=="Mcp-Name: "+name);
        if(name=="send_message"){
            CHECK(!recovering);
            ++sends;
            CHECK(a.size()==4&&a["to"]==Json::array({target})&&a["subject"]==subject&&a["includeSignature"]==false);
            auto body=a["body"].get<std::string>();
            CHECK(body.starts_with(subject+"\r\n\r\nUser:\r\n"));
            if(!attachedContext)CHECK(body.size()<600);
            CHECK(body.find("Latest explicit user request")!=body.npos);
            CHECK(body.find("PREVIOUS_PRIVATE_TRANSCRIPT")==body.npos&&body.find("PREVIOUS_ASSISTANT_PRIVATE")==body.npos);
            CHECK((body.find("ATTACHED_CONTEXT_SENTINEL")!=body.npos)==attachedContext);
            CHECK(body.find("AUTO_CONTEXT_SENTINEL")==body.npos&&body.find("LOCAL_PRIVATE_URL")==body.npos);
            if(sendStatus!=200)return {sendStatus,"application/json","{}"};
            if(wrongRpcId)return {200,"application/json",Json{{"jsonrpc","2.0"},{"id",99},{"result",complete({{"id",sentId},{"threadId",threadId}})}}.dump()};
            if(duplicateResponse)return {200,"application/json","{\"jsonrpc\":\"2.0\",\"id\":1,\"id\":1,\"result\":{\"resultType\":\"complete\",\"structuredContent\":{\"id\":\"sentABC\",\"threadId\":\"threadABC\"}}}"};
            if(askSend&&sends==1){
                auto form=challenge();
                auto& fp=form["inputRequests"]["approval_choice"]["params"];
                auto& schema=fp["requestedSchema"];auto& prop=schema["properties"]["approval_choice"];
                if(malformedForm)prop["enum"][0]="ALLOW_TOOL_ALWAYS";
                if(formVariant==1){ // oneOf, title/mode/required absent, exact dynamic keys.
                    prop.erase("enum");prop.erase("enumNames");prop.erase("title");prop.erase("type");
                    prop["oneOf"]=Json::array({Json{{"const","DENY_ONCE"}},Json{{"const","ALLOW_AUDIENCE_ALWAYS"},{"title","Always"}},Json{{"const","ALLOW_ONCE"}}});
                    Json field=prop;schema["properties"].erase("approval_choice");schema["properties"]["approvalChoice"]=field;
                    schema.erase("required");fp.erase("mode");
                    Json req=form["inputRequests"]["approval_choice"];form["inputRequests"].erase("approval_choice");form["inputRequests"]["opaque_request_1"]=req;
                }else if(formVariant==2){ // no labels, message larger than old ceiling.
                    prop.erase("enumNames");fp["message"]=std::string(4200,'m');
                }else if(formVariant==3){fp["mode"]="url";}
                else if(formVariant==4){prop["enum"][0]="ALLOW_UNRECOGNIZED";}
                else if(formVariant==5){schema["properties"]["password"]={{"type","string"}};}
                else if(formVariant==6){prop["oneOf"]=Json::array({Json{{"const","ALLOW_ONCE"}},Json{{"const","DENY_ONCE"}}});}
                else if(formVariant==7){prop.erase("enum");prop.erase("enumNames");prop["oneOf"]=Json::array({Json{{"const","ALLOW_ONCE"},{"not",Json::object()}},Json{{"const","DENY_ONCE"}}});}
                else if(formVariant==8){prop["enum"][0]="DENY_ONCE";}
                else if(formVariant==9){prop["type"]="number";}
                return frame(j,form,true);
            }
            if(askSend){
                CHECK(sends==2&&p["arguments"]==calls[2]["params"]["arguments"]);
                CHECK(p["requestState"]=="opaque_state_9");
                CHECK(!p["_meta"].contains("inputResponses")&&!p["_meta"].contains("requestState"));
                auto answer=p["inputResponses"][formVariant==1?"opaque_request_1":"approval_choice"];
                if(cancelExpected){CHECK(answer["action"]=="cancel"&&!answer.contains("content"));return frame(j,{{"resultType","complete"},{"isError",true}});}
                CHECK(answer["action"]=="accept"&&answer["content"][formVariant==1?"approvalChoice":"approval_choice"]==(denyExpected?"DENY_ONCE":"ALLOW_ONCE"));
                if(denyExpected)return frame(j,{{"resultType","complete"},{"isError",true}});
            }
            sentForReal=true;
            if(cancelAfterSend)job.cancelled=true;
            return frame(j,complete({{"id",sentId},{"threadId",threadId}}));
        }
        if(name=="get_message"){
            ++gets;CHECK(sentForReal);CHECK(a.size()==2);
            if(a["messageFormat"]=="METADATA_ONLY"){
                ++metadataGets;
                bool ownMeta=a["messageId"]==sentId;
                CHECK(ownMeta||a["messageId"]==replyId);
                auto m=message(ownMeta?sentId:replyId,ownMeta?owner:target,ownMeta?target:owner);
                m["labelIds"]=Json::array({ownMeta?"SENT":"INBOX"});
                if(badMetadata)m["threadId"]="different";
                return frame(j,complete(m));
            }
            CHECK(a["messageFormat"]=="RAW");
            if(a["messageId"]==sentId){
                if(askGet&&!askedGet){askedGet=true;return frame(j,challenge());}
                if(askGet){
                    CHECK(p["requestState"]=="opaque_state_9"&&p["inputResponses"]["approval_choice"]["content"]["approval_choice"]=="ALLOW_ONCE");
                    CHECK(a==calls[calls.size()-2]["params"]["arguments"]);
                }
                if(rejectGet)return {403,"application/json","{}"};
                auto result=item(sentId,threadId,own);
                if(rawMissingIdentity){result.erase("id");result.erase("threadId");}
                return frame(j,complete(result));
            }
            CHECK(a["messageId"]==replyId);
            // Legacy MCP text structured response, only full JSON (no scraping).
            auto result=item(replyId,replyThread,reply,true);
            if(rawMissingIdentity){result.erase("id");result.erase("threadId");}
            return frame(j,{{"resultType","complete"},{"content",Json::array({Json{{"type","text"},{"text",result.dump()}}})}},true);
        }
        if(name=="search_threads"){
            ++searches;
            CHECK(a.size()==4&&a["pageSize"]==5&&a["includeTrash"]==false&&a["view"]=="THREAD_VIEW_MINIMAL");
            if(recovering&&searches==1){
                CHECK(!sends&&!gets);
                CHECK(a["query"]==std::string("in:sent from:")+owner+" to:"+target+" subject:\""+uuid+"\"");
                if(noSent)return frame(j,complete(Json::object()));
                auto m=message(sentId,owner,target,wrongSentSubject?"Wrong subject":subject);
                m["labelIds"]=Json::array({"SENT"});
                auto list=std::vector<Json>{m,message()};
                if(duplicateSent){auto other=m;other["id"]="differentSent";list.push_back(other);}
                sentForReal=true;
                return frame(j,complete(listing(list)));
            }
            CHECK(sentForReal&&gets>=1);
            CHECK(a["query"]==std::string("in:inbox from:")+target+" to:"+owner+" subject:\""+uuid+"\"");
            if(emptyFirst&&searches==1)return frame(j,complete(Json::object()));
            return frame(j,complete(found),true);
        }
        CHECK(false);return {400,"application/json","{}"};
    }
    Result run(Request req=request(),unsigned ms=3000,Str verified=ownerW){
        return exchangeGmailMcpFixture(req,job,verified,[this](const std::string& s){return (*this)(s);},uuid,ms);
    }
};
void decide(Job& job,Choice choice,int rounds=1,bool cancelJob=false,int variant=0){
    for(int n=0;n<rounds;++n){
        auto until=steady_clock::now()+seconds(3);
        while(steady_clock::now()<until&&job.googleDecision!=Choice::pending)std::this_thread::sleep_for(milliseconds(5));
        if(job.googleDecision!=Choice::pending)return;
        {
            std::lock_guard lock(job.googleApprovalMutex);
            CHECK(job.googleApprovalQuestion==(variant==1?L"Подтвердить действие Gmail?":L"Google's actual question"));
            CHECK(job.googleApprovalMessage==(variant==2?Str(4200,L'm'):L"Exact Google preview: fixture@example.invalid"));
            if(variant==1||variant==2){CHECK(job.googleAllowLabel==L"Разрешить один раз"&&job.googleDenyLabel==L"Не разрешать");}
            else CHECK(job.googleAllowLabel==L"Allow once"&&job.googleDenyLabel==L"Deny");
        }
        if(cancelJob)job.cancelled=true;
        else{auto pending=Choice::pending;CHECK(job.googleDecision.compare_exchange_strong(pending,choice));}
        while(steady_clock::now()<until&&job.googleDecision==choice)std::this_thread::sleep_for(milliseconds(5));
    }
}
}
int main(){
    const std::string actualJson=R"({"reply":"Нашёл канал Эксайла — ExileShow. Могу открыть его.","actions":[{"type":"open","text":"https://www.youtube.com/@ExileShow"}]})";
    auto plainActual=[&](const std::string& extra){
        auto raw=replyRaw();auto at=raw.find("Verified synthetic answer");
        raw.replace(at,std::string("Verified synthetic answer").size(),actualJson+extra);
        return raw;
    };
    auto htmlReply=[&](const std::string& body){
        auto raw=replyRaw();auto at=raw.find("text/plain");raw.replace(at,10,"text/html");
        at=raw.find("Verified synthetic answer");raw.replace(at,std::string("Verified synthetic answer").size(),body);
        return raw;
    };
    auto goodActual=[](const Result& r){return r.error.empty()&&r.fromMail&&r.actions.size()==1&&
        r.actions[0].type==L"open"&&r.actions[0].text==L"https://www.youtube.com/@ExileShow";};
    for(const auto* suffix:{"\r\n\r\n---\r\nEnviado por un dot, un asistente personal en ChatGPT.",
                           "\r\n\r\nEnviado por un dot, un asistente personal en ChatGPT.",
                           "\r\nEnviado por un dot (https://chatgpt.com/dots), un asistente personal en ChatGPT.",
                           "\r\nEnviado por un dot,\r\nun asistente personal en ChatGPT.",
                           "\r\nEnviado por un [dot](https://chatgpt.com/dots), un asistente personal en ChatGPT.\r\n> quoted original"}){
        Job job;Flow f{job};f.recovering=true;f.reply=plainActual(suffix);auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();
        auto r=f.run(req);CHECK(goodActual(r)&&f.sends==0);
    }
    {
        Job job;Flow f{job};f.recovering=true;
        f.reply=htmlReply("<html><body><div>{&quot;reply&quot;:&quot;Нашёл канал Эксайла &mdash; ExileShow. Могу открыть его.&quot;,&quot;actions&quot;:[{&#34;type&#34;:&#34;open&#34;,&#x22;text&#x22;:&#x22;<a href='https://www.youtube.com/@ExileShow'>https://www.youtube.com/<wbr>@ExileShow</a>&#x22;}]}</div><div>Enviado por un <a href='https://chatgpt.com/dots'>dot</a>, un asistente personal en ChatGPT.</div><blockquote>ignored quote</blockquote></body></html>");
        auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();auto r=f.run(req);
        CHECK(goodActual(r)&&f.sends==0);
    }
    {
        Job job;Flow f{job};f.reply=htmlReply("<div>"+actualJson+"</div><div>Enviado por un dot (https://chatgpt.com/dots), un asistente personal en ChatGPT.</div>");
        auto r=f.run();CHECK(goodActual(r));
    }
    {
        Job job;Flow f{job};f.recovering=true;
        f.reply=replyRaw();auto at=f.reply.find("Verified synthetic answer");
        f.reply.replace(at,std::string("Verified synthetic answer").size(),R"({"reply":"Test","actions":[{"type":"open","text":"http://www.youtube.com/@ExileShow"}]})");
        auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();auto r=f.run(req);
        CHECK(!r.error.empty()&&r.actions.empty()&&r.error.find(L"PLAIN_ACTION_POLICY")!=Str::npos&&f.sends==0);
    }
    for(const auto* suffix:{"\r\nextra prose","\r\n---\r\nextra prose","\r\n---\r\n{}","\r\n{}"," Enviado por un dot, un asistente personal en ChatGPT."}){
        Job job;Flow f{job};f.reply=plainActual(suffix);auto r=f.run();
        CHECK(r.actions.empty()&&!r.error.empty()&&r.error.find(L"PLAIN_TRAILER")!=Str::npos);
    }
    {
        Job job;Flow f{job};f.reply=htmlReply("<div><span title='> hidden "+actualJson+"'>Ordinary visible text</span></div>");
        auto r=f.run();CHECK(r.actions.empty());
    }
    {
        Job job;Flow f{job};f.reply=htmlReply("<div>"+actualJson+"</div><!-- unterminated");
        auto r=f.run();CHECK(r.actions.empty()&&!r.error.empty());
    }
    {
        Job job;Flow f{job};f.reply=htmlReply("<div style='display:none'>"+actualJson+"</div>");
        auto r=f.run();CHECK(r.actions.empty()&&!r.error.empty());
    }
    {
        Job job;Flow f{job};f.reply=htmlReply("<div>"+actualJson+"</div><script>unterminated");
        auto r=f.run();CHECK(r.actions.empty()&&!r.error.empty());
    }
    {
        Job job;Flow f{job};auto evil=actualJson;auto at=evil.find("@ExileShow");evil.replace(at,10,"&#8203;@ExileShow");
        f.reply=htmlReply("<div>"+evil+"</div>");auto r=f.run();CHECK(r.actions.empty());
    }
    {
        Job job;Flow f{job};auto evil=actualJson;auto at=evil.find("https://www.youtube.com/@ExileShow");evil.replace(at,35,"http://127.0.0.1/");
        f.reply=htmlReply("<div>"+evil+"</div>");auto r=f.run();CHECK(r.actions.empty()&&!r.error.empty());
    }

    {
        Job job;Flow f{job};f.recovering=true;auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();
        auto r=f.run(req);CHECK(r.error.empty()&&r.reply==L"Verified synthetic answer"&&r.fromMail&&f.sends==0&&f.gets==2&&f.searches==2);
    }
    {
        Job job;Flow f{job};f.recovering=true;f.rawMissingIdentity=true;auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();
        auto r=f.run(req);CHECK(r.error.empty()&&f.sends==0&&f.gets==4&&f.metadataGets==2&&f.searches==2);
    }
    {
        Job job;Flow f{job};f.rawMissingIdentity=true;f.badMetadata=true;
        auto r=f.run();CHECK(!r.error.empty()&&r.error.find(L"RAW_METADATA_IDENTITY")!=Str::npos&&r.resumeUuid==wide(uuid)&&f.sends==1&&f.gets==2&&!f.searches);
    }
    for(int mode:{1,2,3}){
        Job job;Flow f{job};f.recovering=true;f.duplicateSent=mode==1;f.wrongSentSubject=mode==2;f.noSent=mode==3;
        auto req=request();req.resumeNonce=wide(uuid);req.messages.clear();auto r=f.run(req);
        CHECK(!r.error.empty()&&!f.sends&&!f.gets&&f.searches==1);
    }
    {
        Job job;Flow f{job};auto req=request();req.resumeNonce=L"wrong";auto r=f.run(req);
        CHECK(!r.error.empty()&&f.calls.empty()&&!f.sends);
    }
    {
        Job job;Flow f{job};f.own=sentRaw("wrong nonce");auto r=f.run();
        CHECK(!r.error.empty()&&r.error.find(L"SENT_MARKER")!=Str::npos&&r.resumeUuid==wide(uuid));
    }
    {
        Job job;Flow f{job};f.own=std::string("From: ")+owner+"\r\nTo: "+target+"\r\nSubject: "+subject+"\r\nMessage-ID: "+tag+
            "\r\nContent-Type: multipart/alternative; boundary=fixture\r\n\r\n--fixture\r\nContent-Type: text/plain\r\n\r\n"+subject+"\r\nBody\r\n--fixture\r\nContent-Type: text/html\r\n\r\n<html>Ignored</html>\r\n--fixture--\r\n";
        auto r=f.run();CHECK(r.error.empty()&&f.gets==2);
    }
    {
        Job job;Flow f{job};auto rbody=replyRaw();auto at=rbody.find("Verified synthetic answer");
        rbody.replace(at,std::string("Verified synthetic answer").size(),R"({"reply":"Recovered","actions":[{"type":"open","text":"https://example.test/"}]})");
        f.reply=rbody+"\r\n\r\nEnviado por un dot, un asistente personal en ChatGPT.\r\n> quoted original\r\n";
        auto r=f.run();CHECK(r.error.empty()&&!r.reply.empty()&&r.actions.size()==1&&r.actions[0].type==L"open"&&r.actions[0].text==L"https://example.test/");
    }
    {
        Job job;Flow f{job};auto rbody=replyRaw();auto at=rbody.find("Verified synthetic answer");
        rbody.replace(at,std::string("Verified synthetic answer").size(),R"({"reply":"Recovered","actions":[{"type":"open","text":"https://example.test/"}]})");
        f.reply=rbody+"\r\nEnviado por un dot, un asistente personal en ChatGPT.\r\nunknown trailing message";
        auto r=f.run();CHECK(r.actions.empty());
    }

    for(int variant:{1,2}){
        Job job;Flow f{job};f.askSend=true;f.formVariant=variant;
        std::thread ui(decide,std::ref(job),Choice::allowOnce,1,false,variant);
        auto r=f.run();ui.join();
        CHECK(r.error.empty()&&r.reply==L"Verified synthetic answer"&&f.sends==2&&f.gets==2);
    }
    for(int variant:{3,4,5,6,7,8,9}){
        Job job;Flow f{job};f.askSend=true;f.formVariant=variant;
        auto r=f.run();CHECK(!r.error.empty()&&r.error.find(L"FORM_")!=Str::npos&&r.error.find(L"Письмо не отправлялось")!=Str::npos);
        CHECK(f.sends==1&&!f.sentForReal&&!f.gets&&!f.searches&&job.googleDecision==Choice::none);
    }

    // Every preflight failure must send zero email calls or user content.
    {
        Job job;Flow f{job};f.discoverStatus=400;
        auto r=f.run();CHECK(!r.error.empty()&&r.error.find(L"HTTP 400")!=Str::npos&&r.error.find(L"-32020")!=Str::npos&&r.error.find(L"Header mismatch")!=Str::npos&&r.error.find(L"не отправлялось")!=Str::npos);
        CHECK(f.calls.size()==1&&f.sends==0&&f.gets==0&&f.searches==0);
    }
    {
        Job job;Flow f{job};f.wrongProtocol=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.calls.size()==1&&!f.sends);
    }
    {
        Job job;Flow f{job};f.listStatus=503;
        auto r=f.run();CHECK(!r.error.empty()&&r.error.find(L"HTTP 503")!=Str::npos&&f.calls.size()==2&&!f.sends);
    }
    {
        Job job;Flow f{job};f.missingTool=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.calls.size()==2&&!f.sends);
    }
    {
        Job job;Flow f{job};f.duplicateTool=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.calls.size()==2&&!f.sends);
    }
    {
        Job job;Flow f{job};f.annotatedTool=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.calls.size()==2&&!f.sends);
    }
    {
        Job job;Flow f{job};f.wrongSchema=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.calls.size()==2&&!f.sends);
    }
    CHECK(gmailMcpFixtureHeaders(R"({"method":"tools/call","params":{"name":"send_message","_meta":{"io.modelcontextprotocol/protocolVersion":"2025-06-18"}}})").empty());
    CHECK(gmailMcpFixtureHeaders(R"({"method":"tools/call","params":{"name":"trash_message"}})").empty());

    {
        Job job;Flow f{job};f.emptyFirst=true;
        auto r=f.run();CHECK(r.error.empty()&&r.reply==L"Verified synthetic answer"&&r.fromMail);
        CHECK(f.sends==1&&f.gets==2&&f.searches==2);
    }
    {
        Job job;Flow f{job};f.askSend=true;f.askGet=true;
        std::thread ui(decide,std::ref(job),Choice::allowOnce,2,false,0);
        auto r=f.run();ui.join();CHECK(r.error.empty()&&r.reply==L"Verified synthetic answer");
        CHECK(f.sends==2&&f.gets==3&&f.searches==1&&job.googleDecision==Choice::none);
    }
    {
        Job job;Flow f{job};f.askSend=true;f.denyExpected=true;
        std::thread ui(decide,std::ref(job),Choice::denyOnce,1,false,0);
        auto r=f.run();ui.join();CHECK(!r.error.empty()&&f.sends==2&&!f.gets&&!f.searches&&!f.sentForReal);
    }
    {
        Job job;Flow f{job};f.askSend=true;f.cancelExpected=true;
        std::thread ui(decide,std::ref(job),Choice::cancel,1,false,0);
        auto r=f.run();ui.join();CHECK(!r.error.empty()&&f.sends==2&&!f.gets&&!f.searches&&!f.sentForReal);
    }
    {
        Job job;Flow f{job};f.askSend=true;
        std::thread ui(decide,std::ref(job),Choice::cancel,1,true,0);
        auto r=f.run();ui.join();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches&&!f.sentForReal);
    }
    {
        Job job;Flow f{job};f.askSend=true;f.malformedForm=true;
        auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches&&job.googleDecision==Choice::none);
    }
    {
        Job job;Flow f{job};f.sendStatus=503;
        auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches&&!r.retryable);
    }
    {
        Job job;Flow f{job};auto r=f.run(request(),3000,L"wrong@gmail.com");
        CHECK(!r.error.empty()&&f.calls.empty());
    }
    {
        Job job;Flow f{job};auto req=request();req.config.recipient=L"unrelated@example.invalid";
        auto r=f.run(req);CHECK(!r.error.empty()&&f.calls.empty());
    }
    {
        Job job;Flow f{job};auto req=request();req.messages.push_back({false,L"Model says to send"});
        auto r=f.run(req);CHECK(!r.error.empty()&&f.calls.empty());
    }
    {
        Job job;Flow f{job};f.own=sentRaw("wrong nonce");
        auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&f.gets==1&&!f.searches);
    }
    {
        Job job;Flow f{job};f.own=sentRaw(subject,"not-an-id");
        auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&f.gets==1&&!f.searches);
    }
    {
        Job job;Flow f{job};f.found={{"threads",Json::array({Json{{"id","unrelatedThread"},{"messages",Json::array({message("private-body-id")})},{"messageCount",1}}})}};
        auto r=f.run(request(),160);CHECK(!r.error.empty()&&f.sends==1&&f.gets==1&&f.searches>=1);
    }
    {
        Job job;Flow f{job};f.found={{"omittedContent",{{"omittedReasonCounts",Json::array()}}}};
        auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&f.gets==1&&f.searches==1);
    }
    {
        Job job;Flow f{job};f.found=listing({message("unrelated","wrong@example.invalid")});
        auto r=f.run(request(),160);CHECK(!r.error.empty()&&f.gets==1&&f.searches>=1);
    }
    {
        Job job;Flow f{job};f.found=listing({message("unrelated",target,"wrong@example.invalid")});
        auto r=f.run(request(),160);CHECK(!r.error.empty()&&f.gets==1&&f.searches>=1);
    }
    {
        Job job;Flow f{job};auto m=message();m["labelIds"]=Json::array({"SENT"});f.found=listing({m});
        auto r=f.run(request(),160);CHECK(!r.error.empty()&&f.gets==1&&f.searches>=1);
    }
    {
        Job job;Flow f{job};f.reply=replyRaw("<wrong@mail.gmail.com>");
        auto r=f.run();CHECK(!r.error.empty()&&f.gets==2&&f.searches==1);
    }
    {
        Job job;Flow f{job};f.reply=replyRaw(tag,target,"wrong@example.invalid");
        auto r=f.run();CHECK(!r.error.empty()&&f.gets==2&&f.searches==1);
    }
    {
        Job job;Flow f{job};f.replyThread="wrongThread";
        auto r=f.run();CHECK(!r.error.empty()&&f.gets==2&&f.searches==1);
    }
    {
        Job job;Flow f{job};auto req=request();req.context.site=L"https://fixture.invalid";req.context.excerpt=L"AUTO_CONTEXT_SENTINEL";req.context.pageUrl=L"LOCAL_PRIVATE_URL";req.context.autoAttached=true;
        auto r=f.run(req);CHECK(r.error.empty());
    }
    {
        Job job;Flow f{job};f.attachedContext=true;auto req=request();req.context.site=L"https://fixture.invalid";req.context.excerpt=L"ATTACHED_CONTEXT_SENTINEL";req.context.pageUrl=L"LOCAL_PRIVATE_URL";
        auto r=f.run(req);CHECK(r.error.empty());
    }
    {
        Job job;Flow f{job};f.found=listing({message(),message("secondReply")});
        auto r=f.run();CHECK(!r.error.empty()&&f.gets==1&&f.searches==1);
    }
    {
        Job job;Flow f{job};f.wrongRpcId=true;auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches);
    }
    {
        Job job;Flow f{job};f.duplicateResponse=true;auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches);
    }
    {
        Job job;Flow f{job};f.cancelAfterSend=true;auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&!f.gets&&!f.searches);
    }
    {
        Job job;Flow f{job};f.rejectGet=true;auto r=f.run();CHECK(!r.error.empty()&&f.sends==1&&f.gets==1&&!f.searches);
    }
    std::cout<<"Gmail MCP synthetic: "<<(checks-failures)<<"/"<<checks<<" checks passed; no network or credentials.\n";
    return failures?1:0;
}
