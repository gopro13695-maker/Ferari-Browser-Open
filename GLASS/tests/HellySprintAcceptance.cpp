// Offline acceptance probes for the production Helly library. Zero network, GUI or profile access.
// All objects are local; a returned navigation/action proposal is inspected, never executed.
#include "helly/Agent.h"
#include "helly/BrowserCommands.h"
#include "helly/ResearchEvidence.h"
#include "helly/RichText.h"
#include <algorithm>
#include <iostream>
#include <iterator>
#include <string_view>

using namespace glass;
using namespace glass::helly;
namespace {
struct Ledger {
    int total{},failed{};
    void expect(const char* id,bool ok) {
        ++total; failed+=!ok;
        std::cout<<(ok?"PASS ":"FAIL ")<<id<<"\n";
    }
};
bool contains(const Str& value,std::wstring_view term){ return value.find(term)!=Str::npos; }
Config research() { Config c; c.level=Level::think;c.autoContext=c.safeAutonomy=true;return c; }
Context directory(){
    Context c;
    c.site=L"https://museum.example.org"; c.pageUrl=c.site+L"/visitors";
    c.autoAttached=true;
    c.publicLinks={{L"Opening hours",c.site+L"/hours",L"9812abcd"},{L"Lamp conservation guide",L"https://archive.example.net/conservation",L"1234dcba"}};
    return c;
}
void scopedReading(Ledger& l) {
    auto c=directory();auto cfg=research();
    const Str request=L"Read this page and open the lamp conservation guide";
    const Action guide{L"open",c.publicLinks[1].target,0};
    l.expect("scope.unknown-museum-current-page",autoContextEligible(request,c.pageUrl,L"Visitor information",false,false,false,true));
    l.expect("scope.unrelated-new-request",!autoContextEligible(L"Write a limerick",c.pageUrl,L"Visitor information",false,false,false,true));
    l.expect("scope.no-private-tab",!autoContextEligible(request,c.pageUrl,L"Visitor information",true,false,false,true));
    l.expect("scope.account-page",!autoContextEligible(request,c.site+L"/account/preferences",L"Preferences",false,false,false,true));
    l.expect("scope.manual-only-provider",!Config{}.publicResearch());
    l.expect("navigation.visible-related-offsite-link",actionDecision(guide,c,c.pageUrl,request,false,false,&cfg)==Decision::allow);
    l.expect("navigation.same-origin-different-document",actionDecision(guide,c,c.site+L"/cafe",request,false,false,&cfg)!=Decision::allow);
    l.expect("navigation.other-document-and-origin",actionDecision(guide,c,L"https://archive.example.net/home",request,false,false,&cfg)!=Decision::allow);
    l.expect("navigation.no-active-document",actionDecision(guide,c,L"",request,false,false,&cfg)!=Decision::allow);
    l.expect("navigation.absent-result",actionDecision({L"open",L"https://archive.example.net/other",0},c,c.pageUrl,request,false,false,&cfg)!=Decision::allow);
    cfg.safeAutonomy=false;
    l.expect("navigation.opt-out-between-steps",actionDecision(guide,c,c.pageUrl,request,false,false,&cfg)!=Decision::allow);
    const Str oldTitle=L"PUBLIC-STUDY",secretUnsent=L"LOCAL-ONLY-HOURS"; c.title=oldTitle;c.excerpt=L"Public museum collection: lamp glass dated to the early eighteenth century.";
    c.pageUrl=c.site+L"/visitors?note="+secretUnsent;c.tabs={L"OTHER-TAB-TITLE"};
    const Str evidence=deliberationEvidence(c);
    l.expect("context.evidence-contains-read-text",contains(evidence,c.excerpt));
    l.expect("context.evidence-not-raw-query-or-tab-title",!contains(evidence,secretUnsent)&&!contains(evidence,L"OTHER-TAB-TITLE"));
    l.expect("navigation.named-destination-not-relative-search",!namedNavigationQuery(L"Open the next entry on this page"));
}
void researchCases(Ledger& l) {
    const Str req=L"Compare basalt and pumice";
    Context c; c.site=L"https://www.google.com";c.pageUrl=c.site+L"/search?q=Compare+basalt+and+pumice";c.autoAttached=true;
    c.publicLinks={{L"Basalt vs pumice: buy now",L"https://shop.example.org/basalt-vs-pumice",L"0101abcd"},
                   {L"Basalt vs pumice comparison",L"https://geology.example.org/reviews/basalt-vs-pumice",L"0202abcd"},
                   {L"Basalt vs pumice comparison",L"https://fieldnotes.example.net/compare/igneous-stones",L"0303abcd"}};
    auto cfg=research();
    const auto first=matchingComparisonResult(cfg,c,c.pageUrl,req);
    l.expect("research.new-topic-real-result-selection",first && first->text==c.publicLinks[1].target);
    Context read;c.title=L"Basalt, Pumice";read.site=L"https://geology.example.org";
    read.autoAttached=true;read.pageUrl=c.publicLinks[1].target;
    read.excerpt=L"Basalt and pumice were sampled at the same outcrop with the same instrument on two visits.";
    const auto second=matchingComparisonResult(cfg,c,c.pageUrl,req,false,{}, {read});
    l.expect("research.advance-to-new-publisher",second&&second->text==c.publicLinks[2].target);
    l.expect("research.stale-results",!matchingComparisonResult(cfg,c,c.pageUrl+L"&start=10",req));
    l.expect("research.serp-is-not-evidence",!verifiedResearchSource(c));
    l.expect("research.article-with-origin-is-evidence",verifiedResearchSource(read));
    auto wrong=read;wrong.pageUrl=L"https://unrelated.example.com/article";l.expect("research.mismatched-source-origin",!verifiedResearchSource(wrong));
    auto syntheticSearch=c;syntheticSearch.publicLinks.resize(2);
    const Str alias=L"https://www.geology.example.org/reviews/basalt-vs-pumice";
    syntheticSearch.publicLinks.insert(syntheticSearch.publicLinks.begin(), {L"Basalt vs pumice comparison",alias,L"abcdef12"});
    syntheticSearch.publicLinks.push_back(c.publicLinks[2]);
    const auto next=matchingComparisonResult(cfg,syntheticSearch,syntheticSearch.pageUrl,req,false,{}, {read});
    l.expect("research.prefer-alternate-publisher-over-www-copy",next&&next->text==c.publicLinks[2].target);
    const auto simple=comparisonResearchQueries(L"Compare basalt and pumice");
    l.expect("research.english-two-entities",simple.size()==3&&simple[1]==L"basalt"&&simple[2]==L"pumice");
    const auto different=comparisonResearchQueries(L"Чем отличается базальт от пемзы?");
    l.expect("research.russian-difference-two-entities",different.size()==3&&different[1]==L"базальт"&&different[2]==L"пемзы");
    const auto quick=comparisonResearchQueries(L"Which one is better cedar or pine?");
    l.expect("research.longer-comparison-prefix-not-entity",quick.size()==3&&quick[1]==L"cedar"&&quick[2]==L"pine");
    auto one=c;one.pageUrl=c.site+L"/search?q=basalt+review";one.publicLinks={{L"Basalt: field review",L"https://minerals.example.net/review/basalt",L"1000abcd"}};
    const auto single=matchingComparisonResult(cfg,one,one.pageUrl,req);
    l.expect("research.individual-source-when-no-both-article",single&&single->text==one.publicLinks[0].target);
}
void structuredAnswers(Ledger& l) {
    const auto doc=formatMessage(L"| Material | Sample | Origin |\n|:---|---:|---|\n| **Basalt** | 11 | Ridge |\n| **Pumice** | 27 | Shore |\n\nDone.");
    size_t a=doc.text.find(L"Basalt"),b=doc.text.find(L"Pumice");
    l.expect("presentation.table-no-md-separators",!contains(doc.text,L"---")&&!contains(doc.text,L"|")&&!contains(doc.text,L"**"));
    l.expect("presentation.table-labels-row-integrity",a!=Str::npos&&b!=Str::npos&&a<doc.text.find(L"11")&&doc.text.find(L"11")<b&&b<doc.text.find(L"27")&&contains(doc.text,L"Ridge")&&contains(doc.text,L"Shore")&&contains(doc.text,L"Done."));
    l.expect("presentation.every-style-range-inside-text",std::all_of(doc.spans.begin(),doc.spans.end(),[&](const auto& s){return s.length&&s.start<doc.text.size()&&s.length<=doc.text.size()-s.start;}));
    auto literal=formatMessage(L"~~~text\n| A | B |\n|---|---|\n| x | y |\n~~~");
    l.expect("presentation.literal-fenced-table",contains(literal.text,L"|---|---|")&&contains(literal.text,L"| x | y |"));
    auto esc=formatMessage(L"| Band | Note |\n|---|---|\n| `A|B` | north\\|south |");
    l.expect("presentation.inline-code-and-escaped-pipe",contains(esc.text,L"A|B")&&contains(esc.text,L"north|south")&&!contains(esc.text,L"|---"));
    const auto padded=formatMessage(L"Rock | Count | Place\r\n---|---|---\r\nQuartz | 19\r\nFlint | 21 | Delta");
    l.expect("presentation.ragged-table-preserves-following-row",contains(padded.text,L"Quartz")&&contains(padded.text,L"19")&&contains(padded.text,L"Flint")&&contains(padded.text,L"21")&&contains(padded.text,L"Delta")&&!contains(padded.text,L"---"));
    const auto ticks=formatMessage(L"| Sample | Mark |\n|---|---|\n| Beside pool | ``shade|blue`` |");
    l.expect("presentation.double-backticks-do-not-split-cell",contains(ticks.text,L"shade|blue")&&!contains(ticks.text,L"|---|"));
    const auto extra=formatMessage(L"Part|Qty\n---|---\nLatch|3|Upper cabinet");
    l.expect("presentation.surplus-cell-keeps-value",contains(extra.text,L"Upper cabinet")&&!contains(extra.text,L"---"));
    const auto usePipe=formatMessage(L"The pipe in shell should remain intact: a | b.\nNo delimiter on this line.");
    l.expect("presentation.prose-pipe-is-not-a-table",usePipe.text==L"The pipe in shell should remain intact: a | b.\nNo delimiter on this line.");
    const auto compact=formatMessage(L"| A | B |\n| :- | -: |\n| Slate | Quartz |");
    l.expect("presentation.compact-alignment-delimiters",contains(compact.text,L"Slate")&&contains(compact.text,L"Quartz")&&!contains(compact.text,L"|-")&&!contains(compact.text,L":-"));
}
void browserPlans(Ledger& l) {
    auto c=research();c.fullMode=true; c.level=Level::multitask;
    using S=BrowserTaskSplitStatus; S state=S::single;
    auto batch=splitBrowserTasks(c,L"Открой новую вкладку; установи прозрачность 37%; закрой остальные вкладки",&state);
    l.expect("task.three-local-distinct-clauses",state==S::ready&&batch.size()==3);
    auto no=splitBrowserTasks(c,L"Open new tab; set transparency to 155%; show bookmarks",&state);
    l.expect("task.invalid-middle-clause-no-partial-plan",state==S::invalid&&no.empty());
    auto title=splitBrowserTasks(c,L"Find \"Cedar and Pine\" and then show bookmarks",&state);
    l.expect("task.quoted-title-preserved",state==S::ready&&title.size()==2&&title[0]==L"Find \"Cedar and Pine\"");
    auto too=splitBrowserTasks(c,L"Open new tab; set zoom to 90%; show history; show bookmarks; close tab; open new tab",&state);
    l.expect("task.full-budget-reject-six",state==S::tooMany);
    l.expect("task.followup-zero-is-value",parseNumericSettingFollowup(L"Поставь на 0")==std::optional<int>{0});
    l.expect("task.question-is-not-mutation",!parseBrowserCommand(L"Какая будет прозрачность, если установить 37%?"));
    l.expect("task.wrong-zoom-value-not-authorized",actionDecision({L"zoom",{},140},{},L"",L"Set zoom to 90%",false,false,&c)!=Decision::allow);
}
void modelErrors(Ledger& l) {
    auto c=research();
    auto result=parseApi(c,R"({"choices":[{"finish_reason":"length","message":{"content":"{\"actions\":[{\"type\":\"scroll\",\"number\":400}]}"}}]})",{});
    l.expect("provider.incomplete-suggestion-not-executed",!result.error.empty()&&result.actions.empty());
    result=parseApi(c,R"({"choices":[{"finish_reason":"stop","message":{"content":"The sample was basalt."}}]})",{});
    l.expect("provider.answer-after-incomplete",result.error.empty()&&result.actions.empty()&&result.reply==L"The sample was basalt.");
    result=parseApi(c,R"({"choices":[{"finish_reason":"content_filter","message":{"content":"irrelevant"}}]})",{});
    l.expect("provider.refusal-no-fallback",!result.error.empty()&&!result.fallbackEligible&&!result.retryable&&result.actions.empty());
    result=parseReply(LR"({"actions":[{"type":"scroll","number":350},{"type":"unrecognized_option"}]})",{});
    l.expect("provider.no-valid-prefix-on-unsupported-tail",!result.error.empty()&&result.actions.empty());
    result=parseReply(LR"({"actions":[{"type":"scroll","number":350}],"reply":"I have already moved."})",{});
    l.expect("provider.proposal-does-not-claim-completion",result.actions.size()==1&&!contains(result.reply,L"already moved"));
    result=parseReply(L"Текст: в словаре есть выражение {версия 2}.",{});
    l.expect("provider.braces-in-prose-not-a-plan",result.error.empty()&&result.actions.empty()&&contains(result.reply,L"{версия 2}"));
}
}
// Test-driver adapter: stdout is either the production JS program or the actual,
// locally serialized provider request. No provider transport is ever invoked.
int wmain(int argc,wchar_t** argv){
    if(argc==4) {
        const Str operation=argv[1],url=argv[2],mode=argv[3];
        const auto address=parse(url);
        if(!address||address->scheme!=L"https")return 2;
        if(operation==L"--semantic-probe"||operation==L"--semantic-apply"||operation==L"--semantic-state") {
            auto parsed=localSemanticCommand(mode);
            if(!parsed||!localSemanticSiteMatches(*parsed,url,L""))return 2;
            if(operation==L"--semantic-probe") {
                std::cout<<utf8(localSemanticScript(url,parsed->operation,parsed->label));return 0;
            }
            std::string raw{std::istreambuf_iterator<char>(std::cin),{}};
            auto target=decodeLocalSemantic(wide(raw),url,parsed->operation);
            if(operation==L"--semantic-state") {
                std::cout<<(target?utf8(target->state):"invalid");return 0;
            }
            if(!target||target->state!=L"available"){std::cout<<"false";return 0;}
            std::cout<<utf8(localSemanticScript(url,parsed->operation,parsed->label,true,target->signature));return 0;
        }
        if(operation==L"--collection-match"){
            std::string raw{std::istreambuf_iterator<char>(std::cin),{}};
            if(raw.size()>1024*1024)return 2;
            auto ctx=decodeAutoPage(wide(raw),address->origin(),L"Search results",url,mode,false,false,true,true);
            auto cfg=research();cfg.level=Level::fast;cfg.fullMode=false;
            auto choice=ctx?matchingNavigationResult(cfg,*ctx,url,mode):std::nullopt;
            std::cout<<(choice?utf8(choice->text):"null");return 0;
        }
        if(mode!=L"research"&&mode!=L"ordinary")return 2;
        const bool expanded=mode==L"research";
        if(operation==L"--page-script") {
            std::cout<<utf8(pageScript(nullptr,nullptr,address->origin(),false,false,true,expanded?url:L""));
            return 0;
        }
        if(operation==L"--decode") {
            std::string raw{std::istreambuf_iterator<char>(std::cin),{}};
            if(raw.size()>1024*1024)return 2;
            const Str intent=L"Read this page";
            auto ctx=decodeAutoPage(wide(raw),address->origin(),L"Public research",url,intent,false,false,false,true,expanded);
            if(!ctx){std::cout<<"null";return 0;}
            Request request;request.config=research();request.config.model=L"offline-fixture";
            request.messages={{true,intent}};request.context=std::move(*ctx);
            std::cout<<apiBody(request);return 0;
        }
        return 2;
    }
    if(argc!=1)return 2;
    Ledger l;
    scopedReading(l);researchCases(l);structuredAnswers(l);browserPlans(l);modelErrors(l);
    std::cout<<"RESULT "<<(l.total-l.failed)<<"/"<<l.total<<" passed; "<<l.failed<<" failed\n";
    return l.failed?1:0;
}
