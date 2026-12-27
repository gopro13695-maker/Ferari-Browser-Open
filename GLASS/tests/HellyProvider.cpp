#include "helly/Json.h"
#include <iostream>
#include <stdexcept>

// Synthetic provider envelopes only: no keys, profile, or network.
using namespace glass;
using namespace glass::helly;
namespace {
int cases=0;
void expect(bool ok,const char* label){
    ++cases;
    if(!ok)throw std::runtime_error(label);
}
Json chat(const Json& message,const Json& reason="stop"){
    return {{"choices",Json::array({Json{{"finish_reason",reason},{"message",message}}})}};
}
Json text(const std::string& s){return {{"role","assistant"},{"content",s}};}
const std::string plan=R"({"actions":[{"type":"reload"}]})";
const Json parts=Json::array({Json{{"type","text"},{"text",plan}}});
Json nativeCall(){
    return chat(Json{{"role","assistant"},{"content",nullptr},{"tool_calls",Json::array({
        Json{{"id","call_A"},{"type","function"},{"function",{{"name","helly_browser_step"},{"arguments",R"({"type":"inspect"})"}}}}
    })}},"tool_calls");
}
bool stopped(const Result& r){
    return !r.error.empty()&&r.actions.empty()&&r.toolCallId.empty()&&r.toolError.empty()&&r.reply.empty();
}
void envelopes(){
    Config router;router.openRouterPreset();router.model=L"openrouter/free";
    auto run=[&](const Json& d){return parseApi(router,d.dump(),{});};
    expect(run(chat(text("Working"))).reply==L"Working","ordinary provider reply");
    expect(run(chat(text(plan))).actions.size()==1,"complete plan");
    expect(run(chat(text(plan),nullptr)).actions.empty(),"null stop cannot approve action");
    expect(run(chat(text("Plain compatibility"),nullptr)).reply==L"Plain compatibility","plain compatibility without stop");
    expect(stopped(run(chat(text(plan),"length"))),"explicit token limit");
    auto malformed=chat(text(plan));malformed["choices"][0]["message"]["role"]="user";
    expect(stopped(run(malformed)),"wrong chat role");
    malformed=chat(text(plan));malformed["choices"].push_back(malformed["choices"][0]);
    expect(stopped(run(malformed)),"ambiguous choices");
    malformed=chat(text(plan));malformed["choices"][0]["message"]["function_call"]={{"name","something"},{"arguments","{}"}};
    expect(stopped(run(malformed)),"legacy tool mixed with text plan");
    malformed=chat(text(""));malformed["choices"][0]["message"]["reasoning"]="internal intermediate text";
    expect(stopped(run(malformed)),"hidden reasoning is not final answer");
    auto native=nativeCall();expect(run(native).toolCallId==L"call_A","known native function");
    native["choices"][0]["message"]["content"]=Json::array({Json{{"type","refusal"},{"refusal","declined"}}});
    expect(stopped(run(native)),"mixed refusal and tool");
    expect(stopped(run(chat(text(plan),"content_filter"))),"filtered plan");
    Config generic;
    const Json altered={{"choices",Json::array({Json{{"message",text(plan)},{"finish_reason","stop"}}})}};
    auto dup=altered.dump();
    dup.insert(1,R"("choices":[],)");
    expect(stopped(parseApi(generic,dup,{})),"duplicate envelope keys in nonnative protocol");
    expect(stopped(parseApi(generic,"{",{})),"truncated outer response");
    expect(stopped(run(chat(text("   ")))),"empty model response");
}
void alternateProtocols(){
    Config cfg;cfg.protocol=Protocol::responses;
    auto run=[&](const Json& d){return parseApi(cfg,d.dump(),{});};
    Json message={{"type","message"},{"role","assistant"},{"status","completed"},{"content",parts}};
    Json responses={{"status","completed"},{"output",Json::array({message})}};
    expect(run(responses).actions.size()==1,"complete Responses plan");
    responses["output"][0]["status"]="in_progress";
    expect(stopped(run(responses)),"partial Responses item");
    responses["output"][0]=message;responses["output"][0]["role"]="user";
    expect(stopped(run(responses)),"untrusted Responses role");
    responses["output"][0]=message;responses.erase("status");
    expect(stopped(run(responses)),"missing Responses status does not yield action");
    responses["status"]="completed";responses["output"].push_back({{"type","function_call"},{"name","third_party"}});
    expect(stopped(run(responses)),"provider function plus text plan");
    auto commentary=message;commentary["phase"]="commentary";
    commentary["content"]=Json::array({Json{{"type","output_text"},{"text","Working..."}}});
    auto final=message;final["phase"]="final_answer";
    final["content"]=Json::array({Json{{"type","output_text"},{"text","Here is the answer"}}});
    responses["output"]=Json::array({Json{{"type","reasoning"},{"summary","hidden"}},commentary,final});
    expect(run(responses).reply==L"Here is the answer","only Responses final answer");
    cfg.protocol=Protocol::messages;
    Json messages={{"role","assistant"},{"stop_reason","end_turn"},{"content",parts}};
    expect(run(messages).actions.size()==1,"complete Anthropic plan");
    messages.erase("stop_reason");
    expect(stopped(run(messages)),"missing Anthropic stop does not yield action");
    messages["stop_reason"]="refusal";
    expect(stopped(run(messages)),"Anthropic refusal");
    messages["stop_reason"]="end_turn";messages["content"].push_back({{"type","tool_use"},{"id","tool_X"}});
    expect(stopped(run(messages)),"Anthropic unhandled tool plus action");
    cfg.protocol=Protocol::gemini;
    Json candidate={{"finishReason","STOP"},{"content",{{"role","model"},{"parts",Json::array({Json{{"text",plan}}})}}}};
    Json gem={{"candidates",Json::array({candidate})}};
    expect(run(gem).actions.size()==1,"complete Gemini plan");
    gem["candidates"][0].erase("finishReason");
    expect(stopped(run(gem)),"missing Gemini stop does not yield action");
    gem["candidates"][0]=candidate;gem["candidates"][0]["content"]["role"]="user";
    expect(stopped(run(gem)),"untrusted Gemini role");
    gem["candidates"][0]=candidate;gem["candidates"][0]["content"]["parts"].push_back({{"functionCall",{{"name","unknown"}}}});
    expect(stopped(run(gem)),"Gemini function mixed with plan");
    gem["candidates"][0]=candidate;gem["candidates"][0]["content"]["parts"]=Json::array({
        Json{{"thought",true},{"text","Never show this"}},Json{{"text","Visible answer"}}});
    expect(run(gem).reply==L"Visible answer","no model thoughts in visible response");
}
void failures(){
    Config cfg;
    Json err={{"error",{{"code",429},{"message","rate_limit"}}}};
    auto result=parseApi(cfg,err.dump(),{},false,11);
    expect(stopped(result)&&result.httpStatus==429&&result.retryable&&result.retryAfterSeconds==11&&!result.fallbackEligible,"embedded 429 honors wait");
    const Json over={{"code",503},{"metadata",{{"provider_code","overloaded_error"}}}};
    auto top=Json{{"error",over}};
    result=parseApi(cfg,top.dump(),{});
    expect(result.temporaryCapacity&&result.fallbackEligible&&result.httpStatus==503,"typed 503 body");
    top["error"]["message"]="content safety screening unavailable";
    result=parseApi(cfg,top.dump(),{});
    expect(stopped(result)&&!result.temporaryCapacity&&!result.retryable&&!result.fallbackEligible,"safety precedes embedded overload");
    top["error"]["message"]="synthetic-credential-never-display";
    auto partial=chat(text(plan));partial["choices"][0]["error"]=over;
    result=parseApi(cfg,partial.dump(),{});
    expect(stopped(result)&&result.httpStatus==503&&!result.retryable&&!result.fallbackEligible,"choice error wins over complete-looking output");
    top["choices"]=partial["choices"];
    result=parseApi(cfg,top.dump(),{});
    expect(!result.retryable&&!result.fallbackEligible&&result.error.find(L"synthetic-credential")==Str::npos,"no duplicate generation or error echo");
    result=classifyApiError(404,R"({"error":{"message":"No endpoints found that support tool use"}})");
    expect(stopped(result)&&result.error.find(L"инструмент")!=Str::npos&&!result.retryable&&!result.fallbackEligible,"capability mismatch is distinct");
    result=classifyApiError(503,R"({"error":{"message":"No endpoints match data policy or support tool calling"}})");
    expect(stopped(result)&&result.error.find(L"безопасности")!=Str::npos&&!result.retryable,"policy before capability mismatch");
}
Request research(){
    Request r;r.config.openRouterPreset();r.config.model=L"openrouter/free";
    r.config.level=Level::think;r.config.autoContext=r.config.safeAutonomy=true;
    r.messages={{true,L"Compare A and B"},
        {false,L"Proposal",L"call_A",LR"({"type":"inspect"})"},
        {false,L"Observed on two public pages",L"call_A",{},true},
        {true,L"[Public research synthesis] Summarize evidence",{},{},false,true}};
    return r;
}
void history(){
    auto r=research();
    for(auto p:{Protocol::chat,Protocol::responses,Protocol::messages,Protocol::gemini}){
        r.config.protocol=p;
        auto body=decode(apiBody(r));
        expect(!body.contains("tools")&&!body.contains("tool_choice"),"no unnecessary tools on final request");
        auto wire=body.dump();
        expect(wire.find("Observed on two public pages")!=wire.npos&&wire.find("call_A")==wire.npos,"verified observation preserved as text");
        expect(wire.find("Do not ask for or propose any browser action")!=wire.npos,"answer-only across all protocols");
        const auto& list=body.at(p==Protocol::responses?"input":p==Protocol::gemini?"contents":"messages");
        expect(list[list.size()-2]["role"]==(p==Protocol::gemini?"model":"assistant"),"observation is not presented as new user instruction");
    }
    r.config.protocol=Protocol::chat;
    auto result=parseApi(r,nativeCall().dump());
    expect(result.actions.empty()&&result.toolCallId.empty()&&result.toolArguments.empty()&&!result.toolError.empty(),"no accepted tools during final synthesis");
    result=parseApi(r,chat(text(plan)).dump());
    expect(result.actions.empty()&&!result.toolError.empty(),"no text-mode action in final synthesis");
    result=parseApi(r,chat(text("| A | B |\n|---|---|\n| 1 | 2 |")).dump());
    expect(result.reply.find(L"| A | B |")!=Str::npos&&result.error.empty(),"final Markdown is display data");
    r.messages.back().taskInternal=false;
    auto normal=decode(apiBody(r));
    expect(normal.contains("tools")&&normal["tool_choice"]=="auto","user cannot spoof protected synthesis marker");
    expect(normal["messages"][2]["tool_calls"].size()==1&&normal["messages"][3]["role"]=="tool","paired observations remain native on action turn");
    r.messages[2].toolCallId=L"mismatch";
    normal=decode(apiBody(r));
    expect(normal.dump().find("Observed on two public pages")==std::string::npos,"unmatched result omitted");
}
void boundedFormatRepair(){
    Config c;c.openRouterPreset();c.model=L"openrouter/free";
    auto onlySignal=[](const Result& r){return r.error.empty()&&r.reply.empty()&&r.actions.empty()&&r.toolCallId.empty()&&r.toolArguments.empty()&&
        decode(utf8(r.toolError)).value("code",std::string{})=="invalid_step_encoding";};
    auto run=[&](const Json& j){return parseApi(c,j.dump(),{});};
    auto obj=Json{{"type","inspect"}};
    auto frame=nativeCall();auto& args=frame["choices"][0]["message"]["tool_calls"][0]["function"]["arguments"];
    args=obj;
    expect(onlySignal(run(frame)),"object instead of function argument string: feedback, no action");
    args={{"type","open"},{"text","https://public.example.net/notes"}};
    auto r=run(frame);expect(onlySignal(r)&&r.toolError.find(L"public.example")==Str::npos,"syntax feedback does not echo destination");
    frame["choices"][0]["message"]["refusal"]="declined";
    expect(stopped(run(frame)),"no format repair on explicit refusal");
    frame["choices"][0]["message"].erase("refusal");
    frame["choices"][0]["finish_reason"]="length";
    expect(stopped(run(frame)),"no repair after length limit");
    frame["choices"][0]["finish_reason"]="tool_calls";
    args={{"type","close_tab"}};
    expect(stopped(run(frame)),"never repair mutating step encoding");
    args={{"type","open"},{"text","https://public.example.net/account"}};
    expect(stopped(run(frame)),"never repair private destination");
    args={{"type","inspect"},{"unexpected","extra"}};
    expect(stopped(run(frame)),"unknown fields do not get a repair");
    for(const char* key:{"action","actions"}){
        Json wrong={{key,obj},{"reply","Look at the page"}};
        expect(onlySignal(run(chat(text(wrong.dump())))),"singular safe plan gets format guidance");
        wrong["reply"]="I cannot do that";
        expect(stopped(run(chat(text(wrong.dump())))),"no repair after natural language refusal");
    }
    auto mixed=Json{{"action",obj},{"actions",obj}};
    expect(stopped(run(chat(text(mixed.dump())))),"ambiguous duplicate proposal");
    expect(stopped(run(chat(text(R"({"actions":{"type":"inspect")")))),"unclosed plan not repaired");
    Config custom;auto wrong=Json{{"actions",obj}};
    expect(stopped(parseApi(custom,chat(text(wrong.dump())).dump(),{})),"no incompatible function-format repair on non-native transports");
}
void profileEdits(){
    for(auto p:{Protocol::chat,Protocol::responses,Protocol::messages,Protocol::gemini}){
        Config c;c.preset(p);c.key=L"synthetic-old-key";
        const auto url=c.endpoint;c.editApiConnection(L" "+url+L" ",L" refreshed-model ",L"");
        expect(c.endpoint==url&&c.protocol==p&&c.model==L"refreshed-model"&&c.key==L"synthetic-old-key","settings save preserves native wire protocol/key for unchanged URL");
        c.endpoint=L"https://old.example.com/v1/other";c.protocol=Protocol::chat;
        c.editApiConnection(url,L"model",L"");
        expect(c.protocol==p&&c.endpoint==url&&c.key.empty(),"only exact preset gets native protocol; no inherited key");
    }
    Config custom;custom.endpoint=L"https://public.example.net/custom/messages";custom.protocol=Protocol::messages;custom.key=L"synthetic";
    custom.editApiConnection(custom.endpoint,L"new-model",L"");
    expect(custom.protocol==Protocol::messages&&custom.key==L"synthetic","existing custom protocol persists");
    const Str other=L"https://provider.example.net/api.openai.com/v1/responses";custom.fallbackModel=L"synthetic:free";
    custom.editApiConnection(other,L"changed",L"");
    expect(custom.endpoint==other&&custom.protocol==Protocol::chat&&custom.key.empty()&&custom.fallbackModel.empty(),"non-official URL does not inherit provider protocol, credential or fallback");
    custom.editApiConnection(other,L"changed",L" new-synthetic ");
    expect(custom.key==L"new-synthetic","explicitly entered replacement key");
}
}
int main(){
    try{envelopes();alternateProtocols();failures();history();boundedFormatRepair();profileEdits();std::cout<<"PASS "<<cases<<" provider checks\n";return 0;}
    catch(const std::exception& e){std::cerr<<"FAIL after "<<cases<<" checks: "<<e.what()<<'\n';return 1;}
}
