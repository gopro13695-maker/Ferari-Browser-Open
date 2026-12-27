#include "helly/Agent.h"
#include "helly/RichText.h"
#include "helly/ResearchEvidence.h"
#include "helly/Json.h"
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <tuple>
#include <thread>
using namespace glass;
using namespace glass::helly;

#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); }while(false)

static void checks(){
    {
        Config cfg;cfg.level=Level::think;cfg.autoContext=cfg.safeAutonomy=true;
        const Str request=L"Что лучше Айфон дуо или самсунг фолд 8";
        auto candidates=comparisonResearchQueries(request);
        CHECK(candidates.size()==3&&candidates[0]==request&&candidates[1]==L"Айфон дуо"&&candidates[2]==L"самсунг фолд 8");
        auto initial=userNavigation(cfg,request);
        CHECK(initial&&initial->type==L"search"&&initial->text==request);
        CHECK(actionDecision(*initial,{},L"",request,false,false,&cfg)==Decision::allow);
        CHECK(actionDecision({L"search",L"iPhone Duo review",0},{},L"",request,false,false,&cfg)==Decision::allow);
        CHECK(actionDecision({L"search",L"Samsung Fold 8 specs",0},{},L"",request,false,false,&cfg)==Decision::allow);
        CHECK(actionDecision({L"search",L"iPhone Duo unrelated secret=abc",0},{},L"",request,false,false,&cfg)!=Decision::allow);
        CHECK(actionDecision({L"search",L"unrelated subject",0},{},L"",request,false,false,&cfg)!=Decision::allow);
        CHECK(!userNavigation(cfg,L"Что лучше мой аккаунт или другой аккаунт"));
        CHECK(comparisonResearchQueries(L"Что лучше Айфон или Самсунг, не ищи").empty());
        CHECK(comparisonResearchQueries(L"Что лучше").empty());
        CHECK(!userNavigation(cfg,request,true));
        Context result;result.site=L"https://yandex.ru";result.pageUrl=L"https://yandex.ru/search?text=iphone";result.autoAttached=true;
        result.publicLinks={{L"iPhone Duo review",L"https://phones.example.org/iphone-duo",L"12345678"}};
        CHECK(actionDecision({L"open",L"https://phones.example.org/iphone-duo",0},result,result.pageUrl,request,false,false,&cfg)==Decision::allow);
        CHECK(actionDecision({L"open",L"https://phones.example.org/account",0},result,result.pageUrl,request,false,false,&cfg)!=Decision::allow);
        CHECK(pageScript(nullptr,nullptr,L"https://yandex.ru").find(LR"(|email|address|\bphone\b|)")!=Str::npos);
        result.pageUrl=L"https://yandex.ru/search?text=iPhone+Duo+Samsung+Fold+8";
        result.publicLinks.insert(result.publicLinks.begin(),{L"Купить iPhone Duo и Samsung Fold8",L"https://phones.example.org/shop",L"23456789"});
        result.publicLinks.push_back({L"Сравнение iPhone Duo и Samsung Galaxy Z Fold8",L"https://phones.example.org/compare-iphone-duo-samsung-fold8",L"34567890"});
        auto review=matchingComparisonResult(cfg,result,result.pageUrl,request);
        CHECK(review&&review->text==L"https://phones.example.org/compare-iphone-duo-samsung-fold8");
        {
            Context actualYandex=result;
            actualYandex.pageUrl=L"https://yandex.ru/search/?text=%D0%A7%D1%82%D0%BE+%D0%BB%D1%83%D1%87%D1%88%D0%B5+%D0%90%D0%B9%D1%84%D0%BE%D0%BD+%D0%B4%D1%83%D0%BE+%D0%B8%D0%BB%D0%B8+%D1%81%D0%B0%D0%BC%D1%81%D1%83%D0%BD%D0%B3+%D1%84%D0%BE%D0%BB%D0%B4+8&lr=21641";
            actualYandex.publicLinks={{L"Сравнение Samsung Galaxy Z Fold 8 и Apple iPhone Duo...",L"https://nanoreview.net/ru/phone-compare/samsung-galaxy-z-fold-8-vs-apple-iphone-duo",L"98765432"}};
            auto actualReview=matchingComparisonResult(cfg,actualYandex,actualYandex.pageUrl,request);
            CHECK(actualReview&&actualReview->text==actualYandex.publicLinks.front().target);
        }
        CHECK(!matchingComparisonResult(cfg,result,result.pageUrl+L"x",request));
        result.autoAttached=false;CHECK(!matchingComparisonResult(cfg,result,result.pageUrl,request));
        Context actual;actual.autoAttached=true;actual.site=L"https://phones.example.org";actual.pageUrl=actual.site+L"/compare";actual.excerpt=L"Verified public article excerpt with technical details from a comparative review.";
        CHECK(verifiedResearchSource(actual));CHECK(deliberationEvidence(actual).find(L"Non-search public source read")!=Str::npos);
        {
            Config router=cfg;router.openRouterPreset();router.level=Level::think;router.autoContext=router.safeAutonomy=true;router.model=L"openrouter/free";
            Request ordinary{router,{{true,request}},actual};
            CHECK(decode(apiBody(ordinary))["tool_choice"]=="auto");
            ordinary.messages.push_back({true,L"[Public research synthesis] Final comparison with source URL",{},{},false,true});
            auto finalBody=decode(apiBody(ordinary));
            CHECK(!finalBody.contains("tools")&&!finalBody.contains("tool_choice"));
            CHECK(finalBody.dump().find("Do not ask for or propose any browser action")!=std::string::npos);
            ordinary.messages.back().taskInternal=false;
            CHECK(decode(apiBody(ordinary))["tool_choice"]=="auto");
            CHECK(pageScript(nullptr,nullptr,actual.site,false,false,true,actual.pageUrl).find(L"researchConsentChanged")!=Str::npos);
        }

        {
            const Str paragraph=L"SHORT_RESEARCH_GAUGE: both devices were weighed on the same calibrated fixture.";
            Json scoped={{"site",utf8(actual.site)},{"autoScope",true},{"sensitivePage",false},{"unfamiliarPublicScope",true},{"unfamiliarPublicRead",true},
                {"publicLinksEligible",true},{"elements",Json::array()},{"publicLinks",Json::array()},{"text",""},{"autoText",""},{"publicExcerpt",""},{"researchExcerpt",utf8(paragraph)}};
            auto read=decodeAutoPage(wide(scoped.dump()),actual.site,L"iPhone Duo comparison",actual.pageUrl,request,false,false,true,true,true);
            CHECK(read&&read->excerpt==paragraph&&read->publicLinks.empty()&&read->elements.empty());
            CHECK(!newResearchEvidence(*read,{})); // a short observation is not a complete independent article
            auto noGrant=decodeAutoPage(wide(scoped.dump()),actual.site,L"iPhone Duo comparison",actual.pageUrl,request,false,false,true,true,false);
            CHECK(!noGrant||noGrant->excerpt.empty());
            scoped["sensitivePage"]=true;
            CHECK(!decodeAutoPage(wide(scoped.dump()),actual.site,L"iPhone Duo comparison",actual.pageUrl,request,false,false,true,true,true));
        }
        result.autoAttached=true;result.excerpt=actual.excerpt;
        CHECK(!verifiedResearchSource(result));CHECK(deliberationEvidence(result).find(L"Search results only")!=Str::npos);
        auto fallback=matchingComparisonResult(cfg,result,result.pageUrl,request,false,{L"open|https://phones.example.org/compare-iphone-duo-samsung-fold8|0|prior"});
        CHECK(fallback&&fallback->text==L"https://phones.example.org/iphone-duo");
        actual.excerpt.append(500,L'x');
        Context mirror=actual;mirror.site=L"https://amp.www.phones.example.org";mirror.pageUrl=mirror.site+L"/other";mirror.excerpt.append(50,L'y');
        CHECK(!newResearchEvidence(mirror,{actual}));
        const auto noCites=checkedResearchAnswer(L"\x0422\x0435\x0441\x0442",{actual},true);CHECK(noCites&&noCites->find(actual.pageUrl)!=Str::npos);
        CHECK(checkedResearchAnswer(L"Validated: [study]("+actual.pageUrl+L").",{actual},false));
        CHECK(!checkedResearchAnswer(L"Read https://other.example.net/spurious",{actual},false));
        CHECK(!checkedResearchAnswer(actual.pageUrl+L".fake.example",{actual},false));
        CHECK(!checkedResearchAnswer(actual.pageUrl+L"?unverified=true",{actual},false));
        auto punct=actual;punct.pageUrl=punct.site+L"/wiki/Polar_(probe)";
        CHECK(checkedResearchAnswer(L"[survey]("+punct.pageUrl+L").",{punct},false));
        CHECK(researchEvidenceFallback({actual},false).find(actual.pageUrl)!=Str::npos);
        mirror.site=L"https://news.example.net";mirror.pageUrl=mirror.site+L"/reprint";mirror.excerpt=actual.excerpt;
        CHECK(!newResearchEvidence(mirror,{actual}));mirror.excerpt.append(50,L'z');CHECK(newResearchEvidence(mirror,{actual}));
        result.publicLinks={{L"Samsung Fold7 review",L"https://devices.example.net/reviews/samsung-fold7",L"13579ace"}};
        CHECK(!matchingComparisonResult(cfg,result,result.pageUrl,request));
        const Str general=L"Research lunar ice deposits";
        auto generalSearch=userNavigation(cfg,general);CHECK(generalSearch&&generalSearch->type==L"search"&&generalSearch->text==L"lunar ice deposits");
        Context serp=result;serp.pageUrl=L"https://yandex.ru/search?text=lunar+ice+deposits";
        serp.publicLinks={{L"General space news",L"https://news.example.org/space",L"23456789"},
            {L"Lunar ice deposits in polar craters",L"https://science.example.org/polar-ice",L"34567890"}};
        auto generalRead=matchingComparisonResult(cfg,serp,serp.pageUrl,general);
        CHECK(generalRead&&generalRead->text==L"https://science.example.org/polar-ice");
        CHECK(!matchingComparisonResult(cfg,serp,serp.pageUrl,L"Open lunar ice deposits"));
        CHECK(publicResearchQueries(L"Research my account email").empty());
        CHECK(publicResearchQueries(L"Research lunar ice; open an account").empty());
        CHECK(publicResearchQueries(L"Исследуй глубины океана")==std::vector<Str>{L"глубины океана"});
    }
    {
        auto doc=formatMessage(L"## Заголовок\n**Жирный**, *курсив*\n- пункт\n\x60" L"code" L"\x60\n[Сайт](https://example.org/)\n\x60\x60\x60" L"cpp\nint x = 3; // _literal_\n\x60\x60\x60");
        CHECK(doc.text==L"Заголовок\nЖирный, курсив\n• пункт\ncode\nСайт (https://example.org/)\nint x = 3; // _literal_\n");
        CHECK(std::any_of(doc.spans.begin(),doc.spans.end(),[](const auto& r){return r.heading==2&&r.bold;}));
        CHECK(std::any_of(doc.spans.begin(),doc.spans.end(),[](const auto& r){return r.italic&&!r.bold;}));
        CHECK(std::any_of(doc.spans.begin(),doc.spans.end(),[](const auto& r){return r.code;}));
        CHECK(formatMessage(L"file_name.cpp; 2 * 3; unmatched ** literal; <script>hello</script>").text==L"file_name.cpp; 2 * 3; unmatched ** literal; <script>hello</script>");
        CHECK(formatMessage(L"[unsafe](javascript:alert(1))").text==L"[unsafe](javascript:alert(1))");
        auto table=formatMessage(L"| Criterion | Vega | Orion |\n| --- | :---: | ---: |\n| **Weight** | 180 g | 223 g |\n| Battery | 14 h | 11 h |\nAfter");
        CHECK(table.text==L"Weight\n  Vega: 180 g\n  Orion: 223 g\n\nBattery\n  Vega: 14 h\n  Orion: 11 h\nAfter");
        CHECK(std::any_of(table.spans.begin(),table.spans.end(),[](const auto& r){return r.bold&&r.start==0&&r.length==6;}));
        CHECK(formatMessage(L"a | b\nnot a table").text==L"a | b\nnot a table");
        CHECK(formatMessage(L"| A | B |\n| :- | -: |\n| x | y |").text==L"x\n  B: y\n");
        auto incomplete=formatMessage(L"| A | B | C |\r\n| --- | --- | --- |\r\n| a | b |\r\n| x | y | z | w |");
        CHECK(incomplete.text==L"a\n  B: b\n  C: —\n\nx\n  B: y\n  C: z\n  #4: w\n");
        auto escapedTable=formatMessage(L"| A | B |\n| --- | --- |\n| code | `a|b` |");
        CHECK(escapedTable.text==L"code\n  B: a|b\n");
        auto styles=formatMessage(L"## Header ##\n~~old~~ **new**\n<https://example.org/article>");
        CHECK(styles.text==L"Header\nold new\nhttps://example.org/article");
        CHECK(std::any_of(styles.spans.begin(),styles.spans.end(),[](const auto& r){return r.strike&&r.length==3;}));
        CHECK(formatMessage(L"<script>safe literal</script>").text==L"<script>safe literal</script>");
        CHECK(formatMessage(L"\\~~literal").text==L"~~literal");
        Str giant=L"| A | "+Str(3000,L'H')+L" |\n| --- | --- |\n";
        for(int i=0;i<100;++i)giant+=L"| row | b |\n";
        CHECK(formatMessage(giant).text==giant);
        for(const auto& r:doc.spans)CHECK(r.length&&r.start+r.length<=doc.text.size());
    }
    {
        using Op=LocalSemanticAction;
        for(const auto& [request,expected,name]:std::vector<std::tuple<Str,Op,Str>>{
            {L"Перейди по ссылке «Руководство пользователя»",Op::link,L"руководство пользователя"},
            {L"Please open the link Quick start",Op::link,L"quick start"},
            {L"Разверни раздел «Характеристики»",Op::expand,L"характеристики"},
            {L"Прокрути до раздела «Доставка»",Op::heading,L"доставка"},
            {L"Collapse the section Release notes",Op::collapse,L"release notes"}}){
            auto cmd=localSemanticCommand(request);CHECK(cmd&&cmd->operation==expected&&cmd->label==name);
        }
        CHECK(!localSemanticCommand(L"Расскажи как раскрыть раздел FAQ"));
        CHECK(!localSemanticCommand(L"Не сворачивай раздел FAQ"));
        CHECK(!localSemanticCommand(L"Открой ссылку FAQ затем отправь сообщение"));
        CHECK(!localSemanticCommand(L"Follow link Checkout")&&!localSemanticCommand(L"Open link https://fake.invalid"));
        auto collection=localSemanticCommand(L"Можешь открыть мою коллекцию?");
        CHECK(collection&&collection->operation==Op::section&&collection->label==L"collection"&&collection->qualifier.empty());
        auto qualified=localSemanticCommand(L"Коллекцию на Яндекс музыке");
        CHECK(qualified&&qualified->operation==Op::section&&qualified->label==L"collection"&&qualified->qualifier==L"яндекс музыке");
        CHECK(localSemanticSiteMatches(*qualified,L"https://music.yandex.ru/",L"Яндекс Музыка"));
        CHECK(!localSemanticSiteMatches(*qualified,L"https://lookalike.biz/",L"Яндекс Музыка"));
        CHECK(!localSemanticSiteMatches(*qualified,L"https://yandex.ru/",L"Поиск Яндекса"));
        CHECK(!localSemanticSiteMatches(*qualified,L"https://maps.yandex.ru/",L"Яндекс Музыка"));
        CHECK(!localSemanticSiteMatches(*qualified,L"https://music.yandex.ru/account",L"Яндекс Музыка"));
        auto external=localSemanticCommand(L"Open my collection");
        CHECK(external&&external->label==L"collection");
        auto section=localSemanticCommand(L"Открой раздел Рекомендации");
        CHECK(section&&section->operation==Op::section&&section->label==L"рекомендации");
        CHECK(!localSemanticCommand(L"Открой мой колледж")&&!localSemanticCommand(L"Open Fern Audio"));
        CHECK(localSemanticCommand(L"Открой меню")->label==L"menu");
        CHECK(localSemanticCommand(L"Открой каталог")->label==L"catalog");
        CHECK(localSemanticCommand(L"Открой корзину")->label==L"cart");
        CHECK(localSemanticCommand(L"Перейди на главную страницу")->label==L"home");
        CHECK(localSemanticCommand(L"Open sections")->label==L"sections");
        CHECK(!localSemanticCommand(L"Добавь товар в корзину")&&!localSemanticCommand(L"Открой корзину и купи пиццу"));
        CHECK(!localSemanticCommand(L"Открой коллекцию и поставь лайк"));
        CHECK(!localSemanticCommand(L"Если я попрошу поставить лайк"));
        CHECK(!localSemanticCommand(L"Не включай трек")&&!localSemanticCommand(L"Включи звук"));
        CHECK(!localSemanticCommand(L"Поставь лайки всем видео")&&!localSemanticCommand(L"Поставь лайк конкретному ролику")&&!localSemanticCommand(L"Лайкни все"));
        CHECK(!localSemanticCommand(L"Лайкни это видео. Потом подпишись")&&!localSemanticCommand(L"Скажи как поставить лайк"));
        CHECK(!localSemanticCommand(L"Play a track")&&!localSemanticCommand(L"Play Track named A"));
        auto play=localSemanticCommand(L"Включи трек"),pause=localSemanticCommand(L"Поставь на паузу"),
            like=localSemanticCommand(L"Поставь лайк"),unlike=localSemanticCommand(L"Убери лайк");
        CHECK(play&&play->operation==Op::play&&pause&&pause->operation==Op::pause);
        CHECK(like&&like->operation==Op::like&&unlike&&unlike->operation==Op::unlike);
        CHECK(localSemanticCommand(L"Like this track")->operation==Op::like);
        CHECK(localSemanticCommand(L"Play the track")->operation==Op::play);
        CHECK(localSemanticCommand(L"Pause the track")->operation==Op::pause);
        auto musicLike=localSemanticCommand(L"Поставь лайк на Яндекс Музыке");
        CHECK(musicLike&&musicLike->operation==Op::like&&localSemanticSiteMatches(*musicLike,L"https://music.yandex.ru/",L"Музыка"));
        CHECK(!localSemanticSiteMatches(*musicLike,L"https://yandex.ru/",L"Яндекс Музыка"));
        const Str url=L"https://music.example.org/player";
        CHECK(!autoContextEligible(L"Можешь открыть мою коллекцию",url,L"Music",false,false,false,true));
        Config cfg;cfg.fullMode=true;cfg.autoContext=true;cfg.safeAutonomy=true;
        CHECK(!userNavigation(cfg,L"Открой коллекцию"));
        CHECK(actionDecision({L"play",{},0},{},url,L"Включи трек",false,false,&cfg)==Decision::block);
        CHECK(actionDecision({L"play",{},0},{},url,L"Включи видео и отправь сообщение",false,false,&cfg)==Decision::block);
        auto body=Json{{"url",utf8(url)},{"state","available"},{"signature","12345678"},{"identity","98765432"},{"target","https://music.example.org/collection"}};
        auto nav=decodeLocalSemantic(wide(body.dump()),url,Op::section);
        CHECK(decodeLocalSemantic(wide(body.dump()),url,Op::link));
        CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::expand));
        CHECK(nav&&nav->target==L"https://music.example.org/collection"&&nav->identity==L"98765432");
        CHECK(!decodeLocalSemantic(wide(body.dump()),url+L"/different",Op::section));
        body["target"]="https://music.example.org/help/manual.html";CHECK(decodeLocalSemantic(wide(body.dump()),url,Op::link));
        for(const auto* bad:{"delete.html","api/action.htm","help/start.html.zip", "help/.html","help/../docs.html","help/%2e%2e/docs.html","help//docs.html","help/doc.htm?x=1","help/doc.htm#account"}){
            body["target"]=std::string("https://music.example.org/")+bad;CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::link));
        }
        body["target"]="https://evil.org/collection";CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::section));
        body["target"]="https://music.example.org/checkout";CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::section));
        body["target"]="https://music.example.org/collection?token=secret";CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::section));
        body["target"]="";CHECK(decodeLocalSemantic(wide(body.dump()),url,Op::like).has_value());
        body["state"]="desired";CHECK(decodeLocalSemantic(wide(body.dump()),url,Op::play).has_value());
        body["identity"]="bad";CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::play));
        body["state"]="unavailable";CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::play));
        body["identity"]="";body["signature"]="";CHECK(decodeLocalSemantic(wide(body.dump()),url,Op::play).has_value());
        body["private"]={"no-export"};CHECK(!decodeLocalSemantic(wide(body.dump()),url,Op::play));
    }

    {
        Config full;full.fullMode=true;full.safeAutonomy=true;full.autoContext=true;
        const Str request=L"Открой Яндекс Музыку",home=L"https://music.yandex.ru/";
        CHECK(namedNavigationQuery(request)==L"яндекс музыку");
        CHECK(namedNavigationQuery(request+L"!")==L"яндекс музыку"&&namedNavigationQuery(request+L".")==L"яндекс музыку");
        CHECK(!namedNavigationQuery(request+L"?")&&!namedNavigationQuery(request+L". Затем прочитай"));
        CHECK(namedNavigationQuery(L"Пожалуйста, открой Яндекс Музыку!")==L"яндекс музыку");
        CHECK(!namedNavigationQuery(request+L" расскажи новости"));
        auto action=userNavigation(full,request);
        CHECK(action&&action->type==L"search"&&action->text==L"яндекс музыку");
        CHECK(!userNavigation(full,request,true));
        auto russian=userNavigation(full,L"Открой Спотифай");
        CHECK(russian&&russian->type==L"search"&&russian->text==L"спотифай официальный сайт");
        auto english=userNavigation(full,L"Open Bandcamp");
        CHECK(english&&english->type==L"search"&&english->text==L"bandcamp official site");
        CHECK(!namedNavigationQuery(L"Open https://example.com/"));
        CHECK(!namedNavigationQuery(L"Открой Яндекс Музыку и прочитай страницу"));
        CHECK(!namedNavigationQuery(L"Open the first link on this page"));
        CHECK(!namedNavigationQuery(L"Open private messages"));
        CHECK(!namedNavigationQuery(L"Open the inbox")&&!namedNavigationQuery(L"Open account profile"));
        CHECK(!namedNavigationQuery(L"Открой входящие")&&!namedNavigationQuery(L"Открой личный кабинет"));
        CHECK(!namedNavigationQuery(L"Открой вкладку"));
        CHECK(pageRelativeIntent(L"Открой его канал")&&!namedNavigationQuery(L"Открой его канал"));
        const Str url=L"https://yandex.ru/search?text=яндекс+музыка",origin=L"https://yandex.ru";
        Context c;c.autoAttached=true;c.site=origin;c.pageUrl=url;
        c.publicLinks={{L"Яндекс",L"https://yandex.ru/",L"12345678"},
            {L"Яндекс Погода",L"https://weather.yandex.ru/",L"12345670"},
            {L"Яндекс Музыка",home,L"22345678"},
            {L"Яндекс Музыка",L"https://lookalike.biz/",L"12345671"}};
        auto found=matchingNavigationResult(full,c,url,request);
        CHECK(found&&found->type==L"open"&&found->text==home);
        CHECK(actionDecision({L"open",L"https://weather.yandex.ru/",0},c,url,request,false,false,&full)!=Decision::allow);
        CHECK(actionDecision({L"open",L"https://lookalike.biz/",0},c,url,request,false,false,&full)!=Decision::allow);
        c.publicLinks.push_back({L"Яндекс Музыка",L"https://other.yandex.ru/",L"32345678"});
        CHECK(!matchingNavigationResult(full,c,url,request));
        const auto choices=ambiguousNamedDestinations(full,c,url,request);
        CHECK(choices.size()==2&&std::find(choices.begin(),choices.end(),home)!=choices.end()&&
              std::find(choices.begin(),choices.end(),L"https://other.yandex.ru/")!=choices.end());
        CHECK(ambiguousNamedDestinations(full,c,url,L"Что такое Яндекс Музыка?").empty());
        c.publicLinks.pop_back();c.pageUrl=L"https://yandex.ru/search?text=яндекс+погода";
        CHECK(!matchingNavigationResult(full,c,c.pageUrl,request));
        CHECK(ambiguousNamedDestinations(full,c,c.pageUrl,request).empty());
        CHECK(!autoContextEligible(request,c.pageUrl,L"Яндекс: результаты",false,false,true,true));
        CHECK(!autoContextEligible(request,c.pageUrl,L"Яндекс: результаты",false,false,false,true));
        const Str player=L"https://open.spotify.com/connect/", localizedRequest=L"Открой Спотифай";
        c.pageUrl=L"https://yandex.ru/search?text=спотифай+официальный+сайт";
        c.publicLinks={{L"Spotify – Web Player",player,L"12345678"},
                       {L"Spotify – Web Player",L"https://play-spotify.com/connect/",L"12345679"},
                       {L"Spotify – Web Player",L"https://spotify.other.com/connect/",L"12345670"},
                       {L"Spotify – Web Player",L"https://accounts.spotify.com/login",L"12345671"},
                       {L"Spotify – Web Player",L"https://open.spotify.com/checkout",L"12345672"},
                       {L"Spotify – Web Player",L"https://open.spotify.com/track/abc",L"12345673"}};
        found=matchingNavigationResult(full,c,c.pageUrl,localizedRequest);
        CHECK(found&&found->text==player);
        CHECK(actionDecision({L"open",player,0},c,c.pageUrl,localizedRequest,false,false,&full)==Decision::allow);
        for(size_t i=1;i<c.publicLinks.size();++i)CHECK(actionDecision({L"open",c.publicLinks[i].target,0},c,c.pageUrl,localizedRequest,false,false,&full)!=Decision::allow);
        c.publicLinks.push_back({L"Spotify – Web Player",L"https://player.spotify.com/launch",L"22345678"});
        CHECK(!matchingNavigationResult(full,c,c.pageUrl,localizedRequest));

        c.pageUrl=L"https://www.google.com/search?q=канал+димы+масленникова";c.site=L"https://www.google.com";
        auto command=L"Открой канал Димы Масленникова";const Str channel=L"https://www.youtube.com/@publicchannel";
        c.publicLinks={{L"Дима Масленников — YouTube",channel,L"12345678"},
                       {L"Дима другой автор",L"https://www.youtube.com/@other",L"12345679"},
                       {L"Интервью: Дима Масленников",L"https://www.youtube.com/watch?v=12345678901",L"12345670"}};
        found=matchingNavigationResult(full,c,c.pageUrl,command);CHECK(found&&found->text==channel);
        CHECK(actionDecision({L"open",L"https://www.youtube.com/@other",0},c,c.pageUrl,command,false,false,&full)!=Decision::allow);
        CHECK(!matchingNavigationResult(full,c,url,command));
        c.pageUrl=L"https://www.google.com/search?q=channel+Juno+on+Twitch";
        c.publicLinks={{L"Juno Twitch",L"https://www.youtube.com/@juno",L"12345678"},
                       {L"Juno Twitch",L"https://www.twitch.tv/juno",L"22345678"}};
        found=matchingNavigationResult(full,c,c.pageUrl,L"Open channel Juno on Twitch");
        CHECK(found&&found->text==L"https://www.twitch.tv/juno");
        // Reproduce a public video collection in a Cyrillic query, with
        // English result titles, fan playlist first, and unrelated clips.
        const Str show=L"Открой шоу гостбастерс";
        const Str first=L"https://www.youtube.com/playlist?list=PLNku8ZNADjkSl5tT3qVgSYomQi3nn-wJy";
        const Str second=L"https://www.youtube.com/playlist?list=PLRI3ViOcRl-MM_UaGLPSZ24GlZ8cHEZgm";
        c.pageUrl=L"https://www.google.com/search?q=шоу+гостбастерс";
        c.publicLinks={{L"Ghostbusters, Episode 1",L"https://www.youtube.com/watch?v=IuJQoNysM3s",L"12345678"},
          {L"Все выпуски проекта GhostBuster по порядку!",first,L"12345679"},
          {L"GhostBuster | Охотник за привидениями",second,L"12345670"},
          {L"GhostBuster",L"https://www.youtube.com/playlist?list=WL",L"12345671"}};
        const auto previousLevel=full.level;full.level=Level::fast;const bool previousFullMode=full.fullMode;full.fullMode=false;
        CHECK(!full.publicResearch()&&publicCollectionRequest(full,show));
        const auto searchShow=userNavigation(full,show,false);CHECK(searchShow&&searchShow->type==L"search");
        found=matchingNavigationResult(full,c,c.pageUrl,show);
        CHECK(found&&found->text==first);
        CHECK(actionDecision({L"open",first,0},c,c.pageUrl,show,false,false,&full)==Decision::allow);
        CHECK(actionDecision({L"open",second,0},c,c.pageUrl,show,false,false,&full)!=Decision::allow);
        CHECK(actionDecision({L"open",first+L"&index=1",0},c,c.pageUrl,show,false,false,&full)!=Decision::allow);
        CHECK(!matchingNavigationResult(full,c,c.pageUrl,L"Открой шоу другое"));
        CHECK(!matchingNavigationResult(full,c,L"https://www.google.com/search?q=other",show));
        Json resultPage={{"site","https://www.google.com"},{"autoScope",true},{"sensitivePage",false},
          {"text",""},{"autoText","Search results"},{"elements",Json::array()},{"publicLinksEligible",true},
          {"publicLinks",Json::array({Json{{"label","GhostBuster"},{"target",utf8(first)},{"signature","12345678"}},
            Json{{"label","GhostBuster private"},{"target","https://www.youtube.com/playlist?list=WL"},{"signature","12345679"}},
            Json{{"label","GhostBuster query"},{"target",utf8(first+L"&index=1")},{"signature","12345670"}}})}};
        auto decodedShow=decodeAutoPage(wide(resultPage.dump()),c.site,L"Search",c.pageUrl,show,false,false,true,true);
        CHECK(decodedShow&&decodedShow->publicLinks.size()==1&&decodedShow->publicLinks[0].target==first);
        // Another title is not a special case; order and exact collection type matter.
        c.pageUrl=L"https://www.google.com/search?q=show+Northstar";
        c.publicLinks={{L"Northstar episode 1",L"https://www.youtube.com/watch?v=ABCDEFGHIJK",L"12345678"},
                       {L"Northstar full series",second,L"12345679"}};
        found=matchingNavigationResult(full,c,c.pageUrl,L"Open show Northstar");
        CHECK(found&&found->text==second);
        full.level=previousLevel;full.fullMode=previousFullMode;
        // After a fresh request, the old page's trusted-looking title cannot
        // attach the previous task's context, even if both involve a brand.
        CHECK(!autoContextEligible(request,channel,L"Яндекс и музыка в новом клипе",false,false,false,true));
        const Str rel=L"Открой его канал",watch=L"https://www.youtube.com/watch?v=ABCDEFGHIJK",yt=L"https://www.youtube.com";
        Json shell={{"site","https://www.youtube.com"},{"sensitivePage",true},{"autoScope",true},{"publicLinksEligible",true},
            {"publicMediaLinksOnly",true},{"autoText","PRIVATE_SENTINEL"},{"text","PRIVATE_SENTINEL"},
            {"publicLinks",Json::array({Json{{"label","Public creator"},{"target",utf8(channel)},{"signature","12345678"}},
                                        Json{{"label","Private"},{"target","https://mail.google.com/"},{"signature","12345679"}}})}};
        auto narrow=decodeAutoPage(wide(shell.dump()),yt,L"Private title sentinel",watch,rel,false,false,false,true);
        CHECK(narrow&&narrow->site==yt&&narrow->title==L"Public video links"&&narrow->excerpt.empty()&&narrow->elements.empty()&&narrow->tabs.empty()&&narrow->publicLinks.size()==1);
        shell["publicMediaLinksOnly"]=false;CHECK(!decodeAutoPage(wide(shell.dump()),yt,L"Video",watch,rel,false,false,false,true));
        Json loading={{"site",utf8(origin)},{"sensitivePage",false},{"publicScopePending",true},{"pendingSearchUrl",utf8(url)}};
        CHECK(pendingSearchScope(wide(loading.dump()),origin,url));
        CHECK(!pendingSearchScope(wide(loading.dump()),origin,url+L"x"));
        loading["sensitivePage"]=true;CHECK(!pendingSearchScope(wide(loading.dump()),origin,url));
    }

    {
        const Str channel=L"https://www.youtube.com/@ExampleChannel",videos=channel+L"/videos";
        auto target=youtubePopularVideosTarget(L"Открой самое популярное видео",channel);
        CHECK(target&&*target==videos&&youtubeVideosUrl(videos));
        CHECK(youtubePopularVideosTarget(L"Открой самое популярное видео этого канала",channel+L"/featured")==videos);
        CHECK(youtubePopularVideosTarget(L"Open the most popular video on this channel",videos)==videos);
        CHECK(!youtubePopularVideosTarget(L"А если попросить открыть самое популярное видео?",channel));
        CHECK(!youtubePopularVideosTarget(L"Открой не самое популярное видео",channel));
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное видео не этого канала",channel));
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное приложение этого канала",channel));
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное видео другого автора",channel));
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное видео",L"https://www.youtube.com/watch?v=ABCDEFGHIJK"));
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное видео",L"https://evil.test/@ExampleChannel"));
        CHECK(!youtubeVideosUrl(videos+L"?sort=p"));
        CHECK(!youtubeVideosUrl(L"http://127.0.0.1:12345/@fixture/videos"));
        const Str fixture=L"http://127.0.0.1:12345/@fixture";
        CHECK(youtubePopularVideosTarget(L"Открой самое популярное видео "+fixture,fixture,true)==fixture+L"/videos");
        CHECK(!youtubePopularVideosTarget(L"Открой самое популярное видео",fixture,true));
        CHECK(youtubePopularScript(videos).find(L"ytChipShapeButtonReset")!=Str::npos);
        CHECK(youtubePopularScript(videos,true,L"wrong")==L"false");
        CHECK(youtubePopularScript(videos,true,L"12345678").find(L"chip.click")!=Str::npos);
        CHECK(youtubePopularScript(L"https://evil.test/@ExampleChannel/videos")==L"false");
        auto snapshot=Json{{"url",utf8(videos)},{"selected",false},{"pending",false},{"signature","12345678"},
            {"gridSignature","87654321"},{"firstVideo","https://www.youtube.com/watch?v=ABCDEFGHIJK"},{"firstTitle","Top test video"}};
        auto first=decodeYoutubePopular(wide(snapshot.dump()),videos);
        CHECK(first&&!first->selected&&!first->pending&&first->gridSignature==L"87654321");
        snapshot["selected"]=true;
        auto sorted=decodeYoutubePopular(wide(snapshot.dump()),videos);
        CHECK(sorted&&sorted->selected&&sorted->firstVideo==L"https://www.youtube.com/watch?v=ABCDEFGHIJK");
        snapshot["firstVideo"]="https://www.youtube.com/watch?v=ABCDEFGHIJK&other=secret";
        CHECK(!decodeYoutubePopular(wide(snapshot.dump()),videos));
        snapshot["firstVideo"]="https://evil.test/watch?v=ABCDEFGHIJK";
        CHECK(!decodeYoutubePopular(wide(snapshot.dump()),videos));
        snapshot["firstVideo"]="https://www.youtube.com/shorts/ABCDEFGHIJK";
        CHECK(!decodeYoutubePopular(wide(snapshot.dump()),videos));
        snapshot["firstVideo"]="https://www.youtube.com/watch?v=ABCDEFGHIJK";
        snapshot["url"]="https://www.youtube.com/@Other/videos";
        CHECK(!decodeYoutubePopular(wide(snapshot.dump()),videos));
        snapshot["url"]=utf8(videos);snapshot["signature"]="bad";
        CHECK(!decodeYoutubePopular(wide(snapshot.dump()),videos));
    }

    {
        const Str request=L"Открой канал Эксайла на YouTube по результатам поиска на текущей странице.";
        Config cfg;cfg.openRouterPreset();cfg.model=L"openrouter/free";
        CHECK(cfg.rememberShortcut(L"Эксайл",L"https://www.youtube.com/@ExileShow"));
        CHECK(pageRelativeIntent(request)&&!userNavigation(cfg,request)&&!youtubeSearchQuery(request));
        CHECK(!pageRelativeIntent(L"Открой канал Эксайла на YouTube"));
        CHECK(pageRelativeIntent(L"Открой первый результат")&&pageRelativeIntent(L"Open the first link on this page"));
        const Str url=L"https://yandex.ru/search/?text=exail+youtube&lr=100",origin=L"https://yandex.ru";
        // Synthetic visible organic title; unrelated sensitive inputs/text are
        // not exposed even if a blank hidden shell triggered sensitivePage.
        auto snapshot=decode(R"({"site":"https://yandex.ru","text":"PRIVATE_WHOLE_PAGE_SENTINEL","autoText":"PRIVATE_EXCERPT_SENTINEL","elements":[{"number":1,"role":"button","label":"PRIVATE_CONTROL_SENTINEL","signature":"12345678","destination":"","autoScope":true}],"autoScope":true,"sensitivePage":true,"publicLinksEligible":true,"publicLinks":[{"label":"ExileShow - YouTube","target":"https://www.youtube.com/@ExileShow","signature":"12345678"},{"label":"Private credentials","target":"https://mail.google.com/","signature":"11223344"},{"label":"Local network","target":"https://192.168.1.1/","signature":"11223344"}]})");
        CHECK(autoContextEligible(request,url,L"Search results"));
        auto result=decodeAutoPage(wide(snapshot.dump()),origin,L"Search results",url,request);
        CHECK(result&&result->excerpt.empty()&&result->elements.empty()&&result->tabs.empty()&&result->title==L"Public search results"&&result->publicLinks.size()==1);
        if(result){
            CHECK(actionDecision({L"search",L"site:youtube.com Эксайла",0},*result,url,request,false,false,&cfg)==Decision::block);
            CHECK(actionDecision({L"open",L"https://www.youtube.com/@ExileShow",0},*result,url,request,false,false,&cfg)==Decision::allow);
            CHECK(actionDecision({L"open",L"https://www.youtube.com/@Unrelated",0},*result,url,request,false,false,&cfg)!=Decision::allow);
            Request req;req.config=cfg;req.messages={{true,request}};req.context=*result;
            auto wire=apiBody(req);CHECK(wire.find("PRIVATE_WHOLE_PAGE_SENTINEL")==wire.npos&&wire.find("PRIVATE_EXCERPT_SENTINEL")==wire.npos&&wire.find("PRIVATE_CONTROL_SENTINEL")==wire.npos&&wire.find("https://www.youtube.com/@ExileShow")!=wire.npos);
        }
        snapshot["publicLinksEligible"]=false;
        CHECK(!decodeAutoPage(wide(snapshot.dump()),origin,L"Search results",url,request));
        snapshot["publicLinksEligible"]=true;
        CHECK(!decodeAutoPage(wide(snapshot.dump()),origin,L"Search results",url,request,true));
        CHECK(!decodeAutoPage(wide(snapshot.dump()),origin,L"Search results",url,L"Open mailbox",false,false,true));
        // Hidden-shell continuation requires a query derived from original user task.
        auto youtube=snapshot;youtube["site"]="https://www.youtube.com";
        const Str yreq=L"Найди канал Эксайла на YouTube";
        CHECK(decodeAutoPage(wide(youtube.dump()),L"https://www.youtube.com",L"YouTube results",
            L"https://www.youtube.com/results?search_query=%D0%AD%D0%BA%D1%81%D0%B0%D0%B9%D0%BB%D0%B0+%D0%BA%D0%B0%D0%BD%D0%B0%D0%BB",yreq,false,false,true).has_value());
        CHECK(!decodeAutoPage(wide(youtube.dump()),L"https://www.youtube.com",L"YouTube results",
            L"https://www.youtube.com/results?search_query=unrelated",yreq,false,false,true));
        CHECK(!decodeAutoPage(wide(youtube.dump()),L"https://www.youtube.com",L"YouTube results",
            L"https://www.youtube.com/results?search_query=unrelated",yreq,false,false,false));
    }

    {Config nativeConfig;nativeConfig.openRouterPreset();nativeConfig.model=L"openrouter/free";
    CHECK(usesNativeTools(nativeConfig));
    Request nativeReq;nativeReq.config=nativeConfig;nativeReq.messages={{true,L"Open YouTube"}};
    auto nativeBody=decode(apiBody(nativeReq));
    CHECK(nativeBody["model"]=="openrouter/free"&&nativeBody["tool_choice"]=="auto"&&nativeBody["tools"].size()==1);
    CHECK(nativeBody["tools"][0]["function"]["name"]=="helly_browser_step");
    CHECK(!nativeBody.contains("models"));
    auto nativeEnvelope=[](std::string args,std::string name="helly_browser_step",std::string finish="tool_calls"){
        return Json{{"choices",Json::array({Json{{"finish_reason",finish},{"message",{{"content",nullptr},{"tool_calls",Json::array({Json{{"id","call_test"},{"type","function"},{"function",{{"name",name},{"arguments",args}}}}})}}}}})}};
    };
    auto response=nativeEnvelope(R"({"type":"open","text":"https://www.youtube.com/"})");
    auto nativeResult=parseApi(nativeConfig,response.dump(),{});
    CHECK(nativeResult.error.empty()&&nativeResult.actions.size()==1&&nativeResult.toolCallId==L"call_test"&&nativeResult.actions[0].text==L"https://www.youtube.com/");
    nativeReq.messages.push_back({false,nativeResult.reply,nativeResult.toolCallId,nativeResult.toolArguments,false});
    nativeReq.messages.push_back({false,L"Verified: YouTube opened",nativeResult.toolCallId,{},true});
    nativeReq.messages.push_back({true,L"Continue original request"});
    nativeBody=decode(apiBody(nativeReq));
    CHECK(nativeBody["messages"].size()==5&&nativeBody["messages"][2]["role"]=="assistant"&&nativeBody["messages"][2]["tool_calls"][0]["id"]=="call_test");
    CHECK(nativeBody["messages"][2]["tool_calls"][0]["function"]["name"]=="helly_browser_step");
    CHECK(decode(nativeBody["messages"][2]["tool_calls"][0]["function"]["arguments"].get<std::string>())["type"]=="open");
    CHECK(nativeBody["messages"][3]["role"]=="tool"&&nativeBody["messages"][3]["tool_call_id"]=="call_test"&&nativeBody["messages"][3]["content"]=="Verified: YouTube opened");
    auto incomplete=nativeReq;incomplete.messages.erase(incomplete.messages.begin()+2);
    CHECK(decode(apiBody(incomplete))["messages"].size()==3);
    Config custom;custom.model=L"generic";CHECK(!usesNativeTools(custom));
    CHECK(parseApi(custom,response.dump(),{}).actions.empty());
    CHECK(parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"https://www.youtube.com/"})","arbitrary_function").dump(),{}).actions.empty());
    CHECK(parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"https://www.youtube.com/"})","helly_browser_step","length").dump(),{}).actions.empty());
    CHECK(parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"https://example.com/?password=secret"})").dump(),{}).actions.empty());
    CHECK(parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","type":"search","text":"test"})").dump(),{}).actions.empty());
    CHECK(parseApi(nativeConfig,nativeEnvelope(R"({"type":"click","number":1})").dump(),{}).actions.empty());
    auto multi=response;multi["choices"][0]["message"]["tool_calls"].push_back(multi["choices"][0]["message"]["tool_calls"][0]);
    CHECK(parseApi(nativeConfig,multi.dump(),{}).actions.empty());
    auto refused=response;refused["choices"][0]["message"]["refusal"]="policy";
    CHECK(parseApi(nativeConfig,refused.dump(),{}).actions.empty());
    auto mixed=response;mixed["choices"][0]["message"]["content"]=R"({"actions":[{"type":"open","text":"https://example.com/"}]})";
    CHECK(parseApi(nativeConfig,mixed.dump(),{}).actions.empty());
    // Recoverable native validation is paired with the exact original tool
    // call, not displayed as raw JSON and never executed.
    auto recovery=parseApi(nativeConfig,nativeEnvelope(R"({"type":"sort","text":"popular"})").dump(),{});
    CHECK(recovery.error.empty()&&recovery.actions.empty()&&recovery.toolCallId==L"call_test");
    CHECK(decode(utf8(recovery.toolError))["code"]=="unsupported_action");
    CHECK(decode(utf8(recovery.toolError))["executed"]==false);
    CHECK(decode(utf8(recovery.toolArguments))["type"]=="sort");
    auto missing=parseApi(nativeConfig,nativeEnvelope(R"({"type":"open"})").dump(),{});
    CHECK(missing.error.empty()&&missing.actions.empty()&&decode(utf8(missing.toolError))["code"]=="invalid_arguments");
    auto absent=parseApi(nativeConfig,nativeEnvelope(R"({"type":"click","number":7})").dump(),{});
    CHECK(absent.error.empty()&&absent.actions.empty()&&decode(utf8(absent.toolError))["code"]=="unavailable_target");
    auto inspect=parseApi(nativeConfig,nativeEnvelope(R"({"type":"inspect"})").dump(),{});
    CHECK(inspect.error.empty()&&inspect.toolError.empty()&&inspect.actions.size()==1&&inspect.actions[0].type==L"inspect");
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"inspect","text":"secret=123"})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"JSON({"type":"open","text":"javascript:alert(1)"})JSON").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"https://example.com/?password=secret"})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"unknown","params":{"text":"x"}})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,multi.dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,refused.dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"inspect"})","other_function").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"send_message","text":"Hi"})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"purchase"})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"https://mail.google.com/","number":1})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,nativeEnvelope(R"({"type":"open","text":"http://127.0.0.1:123/","number":1})").dump(),{}).error.empty());
    auto mixedRefusal=response;mixedRefusal["choices"][0]["message"]["content"]="I cannot do that due to safety policy";
    CHECK(!parseApi(nativeConfig,mixedRefusal.dump(),{}).error.empty());
    auto legacy=[](const char* text){return Json{{"choices",Json::array({Json{{"finish_reason","stop"},{"message",{{"content",text}}}}})}};};
    auto legacyRepair=parseApi(nativeConfig,legacy(R"({"reply":"Try this","actions":[{"type":"sort","text":"popular"}]})").dump(),{});
    CHECK(legacyRepair.error.empty()&&legacyRepair.actions.empty()&&legacyRepair.toolCallId.empty()&&legacyRepair.toolArguments.empty()&&decode(utf8(legacyRepair.toolError))["code"]=="unsupported_action");
    CHECK(!parseApi(nativeConfig,legacy(R"({"reply":"Safety refusal","actions":[{"type":"sort"}]})").dump(),{}).error.empty());
    CHECK(!parseApi(nativeConfig,legacy(R"({"actions":[{"type":"open","text":"https://example.com/?password=secret"}]})").dump(),{}).error.empty());
    Request repair;repair.config=nativeConfig;repair.messages={{true,L"Inspect current page"}};
    repair.messages.push_back({false,L"",recovery.toolCallId,recovery.toolArguments,false});
    repair.messages.push_back({false,recovery.toolError,recovery.toolCallId,{},true});
    auto repairBody=decode(apiBody(repair));
    CHECK(repairBody["messages"].size()==4&&repairBody["messages"][3]["role"]=="tool");
    CHECK(decode(repairBody["messages"][3]["content"].get<std::string>())["executed"]==false);
    const Str watch=L"https://www.youtube.com/watch?v=ABCDEFGHIJK";
    const Str rel=L"Открой самое непопулярное видео";
    CHECK(!pageRelativeIntent(L"Open most popular video of Creator"));
    CHECK(actionDecision({L"mute",{},0},{},watch,L"Выключи звук")==Decision::allow);
    CHECK(actionDecision({L"unmute",{},0},{},watch,L"Включи звук")==Decision::allow);
    CHECK(actionDecision({L"pause",{},0},{},watch,L"Поставь на паузу")==Decision::block);
    CHECK(actionDecision({L"play",{},0},{},watch,L"Продолжи воспроизведение")==Decision::block);
    CHECK(actionDecision({L"mute",{},0},{},watch,L"Не выключи звук")!=Decision::allow);
    CHECK(actionDecision({L"mute",{},0},{},watch,L"Unmute tab")!=Decision::allow);
    CHECK(actionDecision({L"mute",{},0},{},watch,L"Открой другое видео")!=Decision::allow);
    CHECK(pageRelativeIntent(rel)&&autoContextEligible(rel,watch,L"Video"));
    CHECK(actionDecision({L"inspect",{},0},{},watch,rel,false,false,&nativeConfig)==Decision::block);
    nativeConfig.autoContext=true;
    CHECK(actionDecision({L"inspect",{},0},{},watch,rel,false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"inspect",{},0},{},L"https://mail.google.com/",rel,false,false,&nativeConfig)==Decision::block);
    CHECK(actionDecision({L"inspect",{},0},{},watch,rel,true,false,&nativeConfig)==Decision::block);
    CHECK(actionDecision({L"scroll",{},500},{},watch,L"Прокрути текущую страницу вниз на 500 пикселей",false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://example.com/docs",0},{},watch,L"Open https://example.com/docs",false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://example.com/docs",0},{},watch,L"Read the current page",false,false,&nativeConfig)!=Decision::allow);
    CHECK(actionDecision({L"next_tab",{},0},{},watch,L"next tab",false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"reload",{},0},{},watch,L"reload page",false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"close_tab",{},0},{},watch,L"close current tab",false,false,&nativeConfig)==Decision::allow);
    CHECK(actionDecision({L"close_tab",{},0},{},watch,L"close tab 2 and read the page",false,false,&nativeConfig)!=Decision::allow);
    CHECK(actionDecision({L"close_tab",{},0},{},watch,L"close tab 2",false,false,&nativeConfig)!=Decision::allow);
    CHECK(actionDecision({L"zoom",{},200},{},watch,L"set zoom to 125%",false,false,&nativeConfig)!=Decision::allow);
    CHECK(actionDecision({L"close_tab",{},0},{},watch,L"read current page",false,false,&nativeConfig)!=Decision::allow);
    CHECK(actionDecision({L"history",{},0},{},watch,L"show history",false,false,&nativeConfig)==Decision::allow);
    auto watched=wide(R"({"site":"https://www.youtube.com","text":"","elements":[],"autoScope":true,"sensitivePage":false,"autoText":"Video title","publicLinksEligible":true,"publicLinks":[{"label":"Creator channel","target":"https://www.youtube.com/@Creator","signature":"12345678"},{"label":"Creator videos","target":"https://www.youtube.com/@Creator/videos","signature":"23456789"},{"label":"Another site","target":"https://www.apple.com/","signature":"23456789"},{"label":"Other query","target":"https://www.youtube.com/watch?v=ABCDEFGHIJK&v=01234567890","signature":"34567890"}]})");
    auto watchedCtx=decodeAutoPage(watched,L"https://www.youtube.com",L"Video",watch,rel);
    CHECK(watchedCtx&&watchedCtx->publicLinks.size()==1);
    if(watchedCtx){
        CHECK(actionDecision({L"open",L"https://www.youtube.com/@Creator",0},*watchedCtx,watch,L"Открой канал Creator на этой странице")==Decision::allow);
        CHECK(actionDecision({L"open",L"https://www.youtube.com/@Creator",0},*watchedCtx,watch,L"Open least popular video")==Decision::allow);
        auto ambiguousOwner=*watchedCtx;ambiguousOwner.publicLinks.push_back({L"Other channel",L"https://www.youtube.com/@Other",L"abcdef12"});
        CHECK(actionDecision({L"open",L"https://www.youtube.com/@Creator",0},ambiguousOwner,watch,L"Open least popular video")!=Decision::allow);
        CHECK(actionDecision({L"open",L"https://www.youtube.com/@Creator",0},*watchedCtx,watch+L"X",L"Открой канал Creator на этой странице")!=Decision::allow);
    }
    const Str channel=L"https://www.youtube.com/@Creator",videos=channel+L"/videos";
    Context channelCtx;channelCtx.autoAttached=true;channelCtx.pageUrl=channel;channelCtx.site=L"https://www.youtube.com";
    channelCtx.elements.push_back({1,L"link",L"Видео",L"12345678",channelCtx.site,videos});
    channelCtx.publicLinks.push_back({L"Видео",videos,L"12345678"});
    auto directTab=youtubeChannelTabNavigation({L"click",{},1},channelCtx,channel,L"Открой самое популярное видео");
    CHECK(directTab&&directTab->type==L"open"&&directTab->text==videos);
    CHECK(actionDecision({L"open",videos,0},channelCtx,channel,L"Открой самое популярное видео")==Decision::allow);
    CHECK(!youtubeChannelTabNavigation({L"click",{},1},channelCtx,channel+L"/featured",L"Открой самое популярное видео"));
    CHECK(!youtubeChannelTabNavigation({L"open",L"https://www.youtube.com/@Another/videos",0},channelCtx,channel,L"Открой самое популярное видео"));
    CHECK(!youtubeChannelTabNavigation({L"click",{},1},channelCtx,channel,L"Не открывай видео"));
    auto wrongChannel=channelCtx;wrongChannel.publicLinks.push_back({L"Videos",L"https://www.youtube.com/@Another/videos",L"87654321"});
    CHECK(actionDecision({L"open",L"https://www.youtube.com/@Another/videos",0},wrongChannel,channel,L"Open videos on this page")==Decision::confirm);
    Context sortCtx;sortCtx.autoAttached=true;sortCtx.pageUrl=videos;sortCtx.site=channelCtx.site;
    sortCtx.elements.push_back({1,L"button",L"Популярные",L"12345678",{}, {},L"popular"});
    sortCtx.elements.push_back({2,L"button",L"Старые",L"23456789",{}, {},L"oldest"});
    sortCtx.elements.push_back({3,L"button",L"Новые",L"34567890",{}, {},L"latest"});
    sortCtx.elements.push_back({4,L"button",L"Популярные",L"45678901"});
    CHECK(youtubeVideoSortAction({L"click",{},1},sortCtx,videos,L"Открой самое популярное видео")==YoutubeVideoSort::popular);
    CHECK(youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Отсортируй сначала старые")==YoutubeVideoSort::oldest);
    CHECK(youtubeVideoSortAction({L"click",{},3},sortCtx,videos,L"Открой новое видео")==YoutubeVideoSort::latest);
    CHECK(!youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Открой самое непопулярное видео"));
    CHECK(!youtubeVideoSortAction({L"click",{},4},sortCtx,videos,L"Открой самое популярное видео"));
    CHECK(!youtubeVideoSortAction({L"click",{},1},sortCtx,channel,L"Открой самое популярное видео"));
    CHECK(actionDecision({L"click",{},1},sortCtx,videos,L"Открой самое популярное видео")==Decision::allow);
    CHECK(actionDecision({L"click",{},4},sortCtx,videos,L"Открой самое популярное видео")==Decision::confirm);
    CHECK(youtubeVideoSortScript(videos,YoutubeVideoSort::oldest).find(L"\"sort\":\"oldest\"")!=Str::npos);
    auto firstRank=youtubeRankVideosTarget(L"Открой самое первое видео",channel);
    CHECK(firstRank&&firstRank->videosUrl==videos&&firstRank->sort==YoutubeVideoSort::oldest);
    auto firstFromVideos=youtubeRankVideosTarget(L"Открой первый ролик этого канала",videos);
    CHECK(firstFromVideos&&firstFromVideos->sort==YoutubeVideoSort::oldest);
    auto lastRank=youtubeRankVideosTarget(L"Открой последнее видео",channel);
    CHECK(lastRank&&lastRank->sort==YoutubeVideoSort::latest);
    auto latestRank=youtubeRankVideosTarget(L"Open newest video",channel);
    CHECK(latestRank&&latestRank->sort==YoutubeVideoSort::latest);
    auto earliestRank=youtubeRankVideosTarget(L"Open earliest video",channel);
    CHECK(earliestRank&&earliestRank->sort==YoutubeVideoSort::oldest);
    CHECK(!youtubeRankVideosTarget(L"Открой самое непопулярное видео",channel));
    CHECK(!youtubeRankVideosTarget(L"Открой самое первое видео другого автора",channel));
    CHECK(!youtubeRankVideosTarget(L"Open first video of X",channel));
    CHECK(!youtubeRankVideosTarget(L"Открой первый ролик 7",channel));
    CHECK(!youtubeRankVideosTarget(L"Открой первое видео с наименьшим количеством просмотров",channel));
    CHECK(!youtubeRankVideosTarget(L"Open first video with fewest views",channel));
    CHECK(!pageRelativeIntent(L"Open first video of X"));
    CHECK(!pageRelativeIntent(L"Open first visible link for X"));
    CHECK(!youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Sort Alice videos by oldest"));
    CHECK(!youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Sort X videos by oldest"));
    CHECK(!youtubeRankVideosTarget(L"Open first video of Alice",channel));
    CHECK(!youtubeRankVideosTarget(L"Открой НЕ самое первое видео",channel));
    CHECK(!youtubeRankVideosTarget(L"А если попросить открыть самое первое видео",channel));
    CHECK(!youtubeRankVideosTarget(L"Открой первое видео в списке",channel));
    CHECK(!youtubePopularVideosTarget(L"Открой самое первое видео",channel));
    CHECK(pageRelativeIntent(L"Открой самое первое видео"));
    CHECK(pageRelativeIntent(L"Открой последнее видео"));
    CHECK(!pageRelativeIntent(L"Открой первое видео Алисы"));
    CHECK(!pageRelativeIntent(L"Open first video of Alice"));
    CHECK(autoContextEligible(L"Открой самое первое видео",watch,L"Video"));
    CHECK(youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Открой самое первое видео")==YoutubeVideoSort::oldest);
    CHECK(!youtubeVideoSortAction({L"click",{},1},sortCtx,videos,L"Открой самое первое видео"));
    CHECK(!youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Open earliest video of Alice"));
    CHECK(!youtubeVideoSortAction({L"click",{},3},sortCtx,videos,L"Открой самое новое видео Алисы"));
    CHECK(youtubeVideoSortAction({L"click",{},3},sortCtx,videos,L"Открой последнее видео")==YoutubeVideoSort::latest);
    CHECK(!youtubeVideoSortAction({L"click",{},2},sortCtx,videos,L"Открой последнее видео"));
    Context rankedResults;rankedResults.autoAttached=true;rankedResults.site=L"https://www.google.com";rankedResults.pageUrl=L"https://www.google.com/search?q=apple";
    rankedResults.publicLinks={{L"Apple",L"https://www.apple.com/",L"12345678"},{L"Wikipedia",L"https://en.wikipedia.org/wiki/Apple",L"23456789"}};
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl,L"Открой первую видимую ссылку")==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl,L"Открой первый результат")!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl,L"Open first visible link for X")!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl,L"What if I open first visible link")!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://en.wikipedia.org/wiki/Apple",0},rankedResults,rankedResults.pageUrl,L"Open second visible link")==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl,L"Open second visible link")!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/",0},rankedResults,rankedResults.pageUrl+L"x",L"Open first visible link")!=Decision::allow);
    CHECK(youtubeSubscribeCommand(L"Подпишись на канал"));
    CHECK(youtubeSubscribeCommand(L"Subscribe to this channel!"));
    CHECK(youtubeSubscribeIntent(L"Подпишись на канал",watch));
    CHECK(youtubeSubscribeIntent(L"Подпишись на этот канал",channel));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал Алисы",watch));
    CHECK(!youtubeSubscribeIntent(L"Не подпишись на канал",watch));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал и поставь лайк",watch));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал",L"https://mail.google.com/"));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал",watch+L"&t=3"));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал",L"http://127.0.0.1:9876/@fixture",true));
    CHECK(youtubeSubscribeIntent(L"Подпишись на канал http://127.0.0.1:9876/@fixture",L"http://127.0.0.1:9876/@fixture",true));
    CHECK(!youtubeSubscribeIntent(L"Подпишись на канал http://127.0.0.1:9876/@fixture",L"http://127.0.0.1:9876/@fixture",false));
    auto subscriptionAnswer=[&](const char* state,const char* signature){return wide(Json{{"url",utf8(watch)},{"state",state},{"signature",signature}}.dump());};
    auto signedOut=decodeYoutubeSubscription(subscriptionAnswer("sign_in_required",""),watch);
    CHECK(signedOut&&signedOut->state==YoutubeSubscriptionState::signInRequired);
    auto available=decodeYoutubeSubscription(subscriptionAnswer("available","12345678"),watch);
    CHECK(available&&available->state==YoutubeSubscriptionState::available);
    auto subscribed=decodeYoutubeSubscription(subscriptionAnswer("subscribed",""),watch);
    CHECK(subscribed&&subscribed->state==YoutubeSubscriptionState::subscribed);
    CHECK(!decodeYoutubeSubscription(subscriptionAnswer("available",""),watch));
    CHECK(!decodeYoutubeSubscription(subscriptionAnswer("sign_in_required","12345678"),watch));
    CHECK(!decodeYoutubeSubscription(subscriptionAnswer("available","12345678"),watch+L"X"));
    CHECK(youtubeSubscriptionScript(watch,true,L"bad")==L"false");
    CHECK(youtubeSubscriptionScript(L"https://mail.google.com/",false)==L"false");
    CHECK(actionDecision({L"click",{},1},sortCtx,videos,L"Подпишись на канал")==Decision::block);
    CHECK(youtubeInteractionCommand(L"Поставь лайк")==YoutubeInteraction::like);
    CHECK(youtubeInteractionCommand(L"Пожалуйста, добавь лайк этому ролику!")==YoutubeInteraction::like);
    CHECK(youtubeInteractionCommand(L"Please like this video.")==YoutubeInteraction::like);
    CHECK(youtubeInteractionCommand(L"Сними лайк с текущего видео")==YoutubeInteraction::unlike);
    CHECK(youtubeInteractionCommand(L"Поставь дизлайк")==YoutubeInteraction::dislike);
    CHECK(youtubeInteractionCommand(L"Undo dislike on this video")==YoutubeInteraction::undislike);
    CHECK(!youtubeInteractionCommand(L"Поставь лайк всем видео"));
    CHECK(!youtubeInteractionCommand(L"Поставь лайк и подпишись"));
    CHECK(!youtubeInteractionCommand(L"Не ставь лайк"));
    CHECK(!youtubeInteractionCommand(L"Поставь лайк?"));
    CHECK(!youtubeInteractionCommand(L"Toggle like"));
    CHECK(!youtubeInteractionCommand(L"Like Alice video"));
    CHECK(youtubeInteractionIntent(L"Поставь лайк",watch)==YoutubeInteraction::like);
    CHECK(!youtubeInteractionIntent(L"Поставь лайк",channel));
    CHECK(!youtubeInteractionIntent(L"Поставь лайк",watch+L"&t=3"));
    CHECK(!youtubeInteractionIntent(L"Поставь лайк",L"http://127.0.0.1:9876/watch?v=ABCDEFGHIJK",true));
    CHECK(youtubeInteractionIntent(L"Поставь лайк http://127.0.0.1:9876/watch?v=ABCDEFGHIJK",L"http://127.0.0.1:9876/watch?v=ABCDEFGHIJK",true)==YoutubeInteraction::like);
    auto reacted=decodeYoutubeInteraction(subscriptionAnswer("desired",""),watch,YoutubeInteraction::like);
    CHECK(reacted&&reacted->state==YoutubeInteractionState::desired);
    CHECK(!decodeYoutubeInteraction(subscriptionAnswer("subscribed",""),watch,YoutubeInteraction::like));
    CHECK(!decodeYoutubeInteraction(subscriptionAnswer("desired","12345678"),watch,YoutubeInteraction::like));
    CHECK(youtubeInteractionScript(channel,YoutubeInteraction::like)==L"false");
    CHECK(youtubeInteractionScript(watch,YoutubeInteraction::like,true,L"bad")==L"false");
    CHECK(actionDecision({L"click",{},1},sortCtx,videos,L"Поставь лайк")==Decision::block);
    CHECK(youtubeInteractionFollowupCommand(L"Убери")==YoutubeInteractionFollowup::remove);
    CHECK(youtubeInteractionFollowupCommand(L"Убери, пожалуйста!")==YoutubeInteractionFollowup::remove);
    CHECK(youtubeInteractionFollowupCommand(L"Верни")==YoutubeInteractionFollowup::restore);
    CHECK(youtubeInteractionFollowupCommand(L"Undo last action")==YoutubeInteractionFollowup::undo);
    CHECK(!youtubeInteractionFollowupCommand(L"Убери видео"));
    CHECK(!youtubeInteractionFollowupCommand(L"Убери и верни"));
    CHECK(!youtubeInteractionFollowupCommand(L"Не убирай"));
    CHECK(!youtubeInteractionFollowupCommand(L"Убери?"));
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::remove,YoutubeInteraction::like)==YoutubeInteraction::unlike);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::remove,YoutubeInteraction::unlike)==YoutubeInteraction::unlike);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::restore,YoutubeInteraction::unlike)==YoutubeInteraction::like);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::undo,YoutubeInteraction::like)==YoutubeInteraction::unlike);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::undo,YoutubeInteraction::unlike)==YoutubeInteraction::like);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::remove,YoutubeInteraction::dislike)==YoutubeInteraction::undislike);
    CHECK(resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::restore,YoutubeInteraction::undislike)==YoutubeInteraction::dislike);
    CHECK(!resolveYoutubeInteractionFollowup(YoutubeInteractionFollowup::undo,YoutubeInteraction::subscribe));
    CHECK(actionDecision({L"click",{},1},sortCtx,videos,L"Убери")==Decision::block);
    // Manual developer-web navigation is distinct from the mock agent's
    // exact loopback-only authority.
    CHECK(developerPublicWebUrl(L"https://example.com/"));
    CHECK(developerPublicWebUrl(L"http://www.apple.com/"));
    CHECK(!developerPublicWebUrl(L"http://127.0.0.1:1234/"));
    CHECK(!developerPublicWebUrl(L"http://192.168.0.1/"));
    CHECK(!developerPublicWebUrl(L"http://anything.local/"));
    const Str devOrigin=L"http://127.0.0.1:9876",devPage=devOrigin+L"/developer";
    Context devCtx;devCtx.autoAttached=true;devCtx.site=devOrigin;devCtx.pageUrl=devPage;
    devCtx.elements.push_back({1,L"button",L"Submit synthetic",L"12345678"});
    CHECK(developerActionDecision({L"click",{},1},devCtx,devPage,devOrigin)==Decision::allow);
    CHECK(developerActionDecision({L"open",L"https://example.com/",0},devCtx,devPage,devOrigin)==Decision::block);
    CHECK(developerActionDecision({L"click",{},1},devCtx,L"https://example.com/",devOrigin)==Decision::block);
    CHECK(!decodeDeveloperPage(wide(R"({"site":"https://example.com","elements":[]})"),L"https://example.com",L"External",L"https://example.com/"));
    // Full Mode: public verified navigation is not a domain allowlist.
    Config broadConfig;broadConfig.fullMode=true;broadConfig.autoContext=broadConfig.safeAutonomy=true;
    const Str unknownOrigin=L"https://example.com",unknownPage=unknownOrigin+L"/docs";
    CHECK(!autoContextEligible(L"Read this page",unknownPage,L"Documentation"));
    CHECK(autoContextEligible(L"Read this page",unknownPage,L"Documentation",false,false,false,true));
    CHECK(!autoContextEligible(L"Tell me a joke",unknownPage,L"Documentation",false,false,false,true));
    CHECK(!autoContextEligible(L"Read this page",unknownOrigin+L"/account",L"Account",false,false,false,true));
    CHECK(!autoContextEligible(L"Read this page",unknownPage+L"?token=secret",L"Documentation",false,false,false,true));
    CHECK(!autoContextEligible(L"Read this page",unknownPage,L"Documentation",true,false,false,true));
    auto exactPublic=userNavigation(broadConfig,L"Open https://example.com/docs");
    CHECK(exactPublic&&exactPublic->text==unknownPage);
    auto unfamiliar=wide(R"({"site":"https://example.com","text":"PRIVATE RAW","elements":[],"autoScope":true,"sensitivePage":false,"autoText":"UNSCOPED","unfamiliarPublicScope":true,"unfamiliarPublicRead":true,"publicExcerpt":"Visible documentation","publicLinksEligible":true,"publicLinks":[{"label":"Installation guide","target":"https://example.com/install","signature":"12345678"},{"label":"External reference","target":"https://example.org/reference","signature":"23456789"},{"label":"Secret link","target":"https://example.org/?token=secret","signature":"34567890"}]})");
    auto unknown=decodeAutoPage(unfamiliar,unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true);
    CHECK(unknown&&unknown->excerpt==L"Visible documentation"&&unknown->publicLinks.size()==2&&unknown->elements.empty()&&unknown->title==L"Scoped public webpage");
    {
        auto raw=decode(utf8(unfamiliar));
        std::string article;
        for(int i=0;i<50;++i)article+="Public technical comparison paragraph "+std::to_string(i)+": relevant performance observations and measurements.\n";
        raw["researchExcerpt"]=article;
        auto ordinary=decodeAutoPage(wide(raw.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true);
        CHECK(ordinary&&ordinary->excerpt==L"Visible documentation");
        auto research=decodeAutoPage(wide(raw.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true,true);
        CHECK(research&&research->excerpt.size()>2200&&research->excerpt.size()<=8000);
        raw["sensitivePage"]=true;
        CHECK(!decodeAutoPage(wide(raw.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true,true));
    }

    if(unknown){
        CHECK(actionDecision({L"open",L"https://example.com/install",0},*unknown,unknownPage,L"Open installation guide on this page",false,false,&broadConfig)==Decision::allow);
        CHECK(actionDecision({L"open",L"https://example.org/reference",0},*unknown,unknownPage,L"Open external reference on this page",false,false,&broadConfig)==Decision::allow);
        Config think=broadConfig;think.fullMode=false;think.level=Level::think;
        CHECK(actionDecision({L"open",L"https://example.org/reference",0},*unknown,unknownPage,L"Open external reference on this page",false,false,&think)==Decision::allow);
        CHECK(actionDecision({L"open",L"https://example.org/account",0},*unknown,unknownPage,L"Open external reference on this page",false,false,&think)!=Decision::allow);
        think.safeAutonomy=false;
        CHECK(actionDecision({L"open",L"https://example.org/reference",0},*unknown,unknownPage,L"Open external reference on this page",false,false,&think)!=Decision::allow);

        CHECK(actionDecision({L"open",L"https://example.org/reference",0},*unknown,unknownPage,L"Open something unrelated",false,false,&broadConfig)!=Decision::allow);
        CHECK(actionDecision({L"open",L"https://example.org/unknown",0},*unknown,unknownPage,L"Open external reference on this page",false,false,&broadConfig)!=Decision::allow);
        CHECK(actionDecision({L"open",L"https://example.org/reference",0},*unknown,unknownPage+L"x",L"Open external reference on this page",false,false,&broadConfig)!=Decision::allow);
    }
    auto linksOnly=decode(utf8(unfamiliar));linksOnly["unfamiliarPublicRead"]=false;
    auto scopedOnly=decodeAutoPage(wide(linksOnly.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true);
    CHECK(scopedOnly&&scopedOnly->excerpt.empty()&&scopedOnly->publicLinks.size()==2);
    linksOnly["unfamiliarPublicScope"]=false;
    CHECK(!decodeAutoPage(wide(linksOnly.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true));
    linksOnly["unfamiliarPublicScope"]=true;linksOnly["sensitivePage"]=true;
    CHECK(!decodeAutoPage(wide(linksOnly.dump()),unknownOrigin,L"Documentation",unknownPage,L"Read this page",false,false,false,true));
    // Exact decoded search query survives legitimate provider metadata;
    // arbitrary tracking/secret/duplicate keys and changed destinations do not.
    const Str yandexWanted=L"https://yandex.ru/search/?text=%D1%8F%D0%BD%D0%B4%D0%B5%D0%BA%D1%81%20%D0%BC%D1%83%D0%B7%D1%8B%D0%BA%D0%B0";
    const Str yandexActual=L"https://yandex.ru/search/?lr=213&text=%D1%8F%D0%BD%D0%B4%D0%B5%D0%BA%D1%81+%D0%BC%D1%83%D0%B7%D1%8B%D0%BA%D0%B0";
    CHECK(equivalentSearchUrl(yandexWanted,yandexActual));
    CHECK(equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://yandex.ru/search/?text=music&lr=213&lang=ru"));
    CHECK(equivalentSearchUrl(L"https://www.google.com/search?q=apple+music",L"https://google.com/search/?hl=en-US&q=apple%20music"));
    CHECK(equivalentSearchUrl(L"https://www.youtube.com/results?search_query=apple",L"https://m.youtube.com/results?cbrd=1&search_query=apple"));
    CHECK(equivalentSearchUrl(L"https://duckduckgo.com/?q=earth%20mars",L"https://duckduckgo.com/?q=earth+mars&ia=web"));
    CHECK(!equivalentSearchUrl(L"https://duckduckgo.com/?q=earth%20mars",L"https://duckduckgo.com/?q=earth+mars&ia=images"));
    CHECK(!equivalentSearchUrl(L"https://duckduckgo.com/?q=earth%20mars",L"https://duckduckgo.com/?q=earth+mars&ia=web&token=secret"));
    CHECK(!equivalentSearchUrl(L"https://duckduckgo.com/?q=earth%20mars",L"https://duckduckgo.com/?q=earth+venus&ia=web"));
    CHECK(!equivalentSearchUrl(yandexWanted,yandexActual+L"&token=secret"));
    CHECK(!equivalentSearchUrl(yandexWanted,yandexActual+L"&lr=2"));
    CHECK(!equivalentSearchUrl(yandexWanted,yandexActual+L"&text=other"));
    CHECK(!equivalentSearchUrl(yandexWanted,yandexActual+L"&tracking=x"));
    CHECK(!equivalentSearchUrl(yandexWanted,yandexActual+L"#extra"));
    CHECK(!equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://yandex.ru/search?text=movie&lr=213"));
    CHECK(!equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://yandex.ru/search?text=music&lr=abc"));
    CHECK(!equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://yandex.ru/search?text=music&lang=secret-value"));
    CHECK(!equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://example.com/search?text=music&lr=213"));
    CHECK(!equivalentSearchUrl(L"https://yandex.ru/search?text=music",L"https://yandex.ru/search/private?text=music"));
    const Str fixtureSearch=L"http://127.0.0.1:9876/canonical-search?text=music";
    CHECK(equivalentSearchUrl(fixtureSearch,L"http://127.0.0.1:9876/canonical-search/?text=music&lr=213",true));
    CHECK(!equivalentSearchUrl(fixtureSearch,L"http://127.0.0.1:9876/canonical-search/?text=music&lr=213"));
    CHECK(!equivalentSearchUrl(fixtureSearch,L"http://127.0.0.1:9877/canonical-search/?text=music&lr=213",true));
    const Str fixtureReq=L"FIXTURE_CANONICAL_SEARCH Open "+fixtureSearch+L" and read the music result";
    const Str fixtureActual=L"http://127.0.0.1:9876/canonical-search/?text=music&lr=213";
    CHECK(actionDecision({L"open",fixtureSearch,0},{},L"",fixtureReq,false,true)==Decision::allow);
    CHECK(actionDecision({L"open",fixtureSearch,0},{},L"",fixtureReq,false,false)!=Decision::allow);
    CHECK(actionDecision({L"open",fixtureSearch+L"&token=secret",0},{},L"",fixtureReq,false,true)!=Decision::allow);
    auto fixtureSnapshot=wide(R"({"site":"http://127.0.0.1:9876","text":"PUBLIC_CANONICAL_SEARCH","elements":[{"number":1,"role":"link","label":"Music result","signature":"12345678","destination":"http://127.0.0.1:9876","autoScope":true,"target":"http://127.0.0.1:9876/canonical-music"}],"autoScope":true,"sensitivePage":false,"autoText":"PUBLIC_CANONICAL_SEARCH","publicLinksEligible":true,"publicLinks":[]})");
    auto fixtureDecoded=decodeAutoPage(fixtureSnapshot,L"http://127.0.0.1:9876",L"Fixture canonical public search results",fixtureActual,fixtureReq,false,true,true,true);
    CHECK(fixtureDecoded&&fixtureDecoded->elements.size()==1&&fixtureDecoded->elements[0].publicTarget==L"http://127.0.0.1:9876/canonical-music");
    if(fixtureDecoded)CHECK(actionDecision({L"open",L"http://127.0.0.1:9876/canonical-music",0},*fixtureDecoded,fixtureActual,fixtureReq,false,true)==Decision::allow);
    Context musicResults;musicResults.autoAttached=true;musicResults.site=L"https://yandex.ru";musicResults.pageUrl=yandexActual;
    musicResults.publicLinks={{L"Яндекс Музыка",L"https://music.yandex.ru/",L"12345678"}};
    Config musicFull;musicFull.autoContext=musicFull.safeAutonomy=true;musicFull.fullMode=true;
    CHECK(actionDecision({L"open",L"https://music.yandex.ru/",0},musicResults,yandexActual,L"Открой яндекс музыку",false,false,&musicFull)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://music.yandex.ru/",0},musicResults,yandexActual+L"x",L"Открой яндекс музыку",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://yandex.ru/",0},{},L"",L"Открой Яндекс",false,false,&musicFull)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://yandex.ru/",0},{},L"",L"Открой Яндекс Музыку",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://music.yandex.ru/",0},{},L"",L"Открой Яндекс",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.google.com/",0},{},L"",L"Open Google",false,false,&musicFull)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.google.com/",0},{},L"",L"Open Google Maps",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://maps.google.com/",0},{},L"",L"Open Google Maps",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://ru.wikipedia.org/",0},{},L"",L"Открой Википедию",false,false,&musicFull)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://ru.wikipedia.org/",0},{},L"",L"Открой статью Википедии об Apple",false,false,&musicFull)!=Decision::allow);
    CHECK(actionDecision({L"open",L"https://unknown.wikipedia.org/",0},{},L"",L"Open Wikipedia",false,false,&musicFull)!=Decision::allow);
    // Named home resolution is local, so an authorized batch can verify the
    // exact destination without asking the provider to inspect the homepage.
    auto home=userNavigation(musicFull,L"Open Wikipedia");
    CHECK(home&&home->type==L"open"&&home->text==L"https://www.wikipedia.org/");
    CHECK(actionDecision(*home,{},L"",L"Open Wikipedia",false,false,&musicFull)==Decision::allow);
    CHECK(!userNavigation(musicFull,L"Open Wikipedia",true));
    auto googleHome=userNavigation(musicFull,L"Open Google");
    CHECK(googleHome&&googleHome->text==L"https://www.google.com/");
    auto maps=userNavigation(musicFull,L"Open Google Maps");
    CHECK(!maps||maps->type!=L"open");
    // Generic visible SERP links: known public relevant links may be allowed,
    // unknown destination only confirmation, credential/private result absent.
    const Str searchUrl=L"https://yandex.ru/search?text=apple";
    const Str source=L"https://yandex.ru";
    auto page=wide(R"({"site":"https://yandex.ru","text":"","elements":[],"autoScope":true,"sensitivePage":false,"autoText":"Apple search results","publicLinks":[{"label":"Apple official website","target":"https://www.apple.com/","signature":"12345678"},{"label":"Apple news independent","target":"https://independent-news.com/apple","signature":"11223344"},{"label":"Apple private result","target":"https://mail.google.com/","signature":"12345678"},{"label":"Apple token","target":"https://example.com/?token=secret","signature":"12345678"}]})");
    auto serp=decodeAutoPage(page,source,L"Apple results",searchUrl,L"Find Apple official website",false,false,true);
    CHECK(serp&&serp->publicLinks.size()==2);
    if(serp){
        CHECK(actionDecision({L"open",L"https://www.apple.com/",0},*serp,searchUrl,L"Find Apple official website")==Decision::allow);
        CHECK(actionDecision({L"open",L"https://independent-news.com/apple",0},*serp,searchUrl,L"Find Apple official website")==Decision::confirm);
        CHECK(actionDecision({L"open",L"https://mail.google.com/",0},*serp,searchUrl,L"Find Apple official website")!=Decision::allow);
    }

    // RFC 7636 Appendix B vector; Google desktop export import, exact scope,
    // no plaintext token storage, wrong client type and offline cancellation.
    CHECK(googlePkceChallenge("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk")=="E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM");
    CHECK(googlePkceChallenge("short").empty());
    auto callbackValid=[](std::string_view req){return googleOAuthCallbackValid(req,"nonce","127.0.0.1:12345");};
    CHECK(callbackValid("GET /?code=synthetic&state=nonce HTTP/1.1\r\nHost: 127.0.0.1:12345\r\n\r\n"));
    CHECK(callbackValid("GET /?error=access_denied&state=nonce HTTP/1.1\r\nHost: 127.0.0.1:12345\r\n\r\n"));
    CHECK(!callbackValid("GET /?code=synthetic&state=other HTTP/1.1\r\nHost: 127.0.0.1:12345\r\n\r\n"));
    CHECK(!callbackValid("GET /?code=synthetic&state=nonce&state=nonce HTTP/1.1\r\nHost: 127.0.0.1:12345\r\n\r\n"));
    CHECK(!callbackValid("GET /?code=synthetic&state=nonce HTTP/1.1\r\nHost: attacker.test:12345\r\n\r\n"));
    CHECK(!callbackValid("GET /?code=synthetic&state=nonce HTTP/1.1\r\nHost: 127.0.0.1:12345\r\nHost: attacker.test\r\n\r\n"));
    CHECK(!callbackValid("GET /other?code=synthetic&state=nonce HTTP/1.1\r\nHost: 127.0.0.1:12345\r\n\r\n"));
    CHECK(googleOAuthScopes(L"https://www.googleapis.com/auth/gmail.send https://www.googleapis.com/auth/gmail.readonly"));
    CHECK(!googleOAuthScopes(L"https://www.googleapis.com/auth/gmail.send"));
    CHECK(!googleOAuthScopes(L"https://www.googleapis.com/auth/gmail.send https://www.googleapis.com/auth/gmail.readonly https://mail.google.com/"));
    CHECK(!googleOAuthScopes(L"https://www.googleapis.com/auth/gmail.send https://www.googleapis.com/auth/gmail.readonly https://www.googleapis.com/auth/gmail.send"));
    auto oDir=std::filesystem::temp_directory_path()/(L"glass-oauth-test-"+newId());
    std::filesystem::create_directory(oDir);
    auto oPath=oDir/L"desktop_fixture.json";
    {std::ofstream f(oPath);f<<R"({"installed":{"client_id":"fixture.apps.googleusercontent.com","client_secret":"synthetic-secret","auth_uri":"https://accounts.google.com/o/oauth2/auth","token_uri":"https://oauth2.googleapis.com/token","redirect_uris":["http://localhost"]}})";}
    GoogleOAuth oauth;CHECK(importGoogleDesktopClient(oPath,oauth).empty()&&!oauth.connected());
    CHECK(oauth.clientId==L"fixture.apps.googleusercontent.com");
    Job oCancelled;oCancelled.cancelled=true;
    CHECK(!connectGoogleOAuth(oauth,L"fixture@gmail.com",oCancelled).empty());
    oauth.owner=L"fixture@gmail.com";oauth.refreshToken=L"synthetic-refresh";
    CHECK(oauth.connected()&&oauth.save(oDir));
    {std::ifstream f(oDir/L"GoogleOAuth.dat",std::ios::binary);std::string raw((std::istreambuf_iterator<char>(f)),{});CHECK(raw.find("synthetic-refresh")==raw.npos&&raw.find("synthetic-secret")==raw.npos);}
    GoogleOAuth readOauth;CHECK(readOauth.load(oDir)&&readOauth.connected()&&readOauth.owner==L"fixture@gmail.com"&&readOauth.refreshToken==L"synthetic-refresh");
    Str oAccess=L"old-access";CHECK(!refreshGoogleOAuth(readOauth,oCancelled,oAccess).empty()&&oAccess.empty());
    CHECK(!disconnectGoogleOAuth(readOauth,oCancelled).empty()&&readOauth.connected());
    CHECK(!importGoogleDesktopClient(oPath,readOauth).empty());
    readOauth.refreshToken.clear();readOauth.owner.clear();CHECK(readOauth.save(oDir));
    GoogleOAuth disconnected;CHECK(disconnected.load(oDir)&&!disconnected.connected());
    {std::ofstream f(oPath);f<<R"({"web":{"client_id":"fixture.apps.googleusercontent.com"}})";}
    CHECK(!importGoogleDesktopClient(oPath,disconnected).empty());
    std::filesystem::remove(oDir/L"GoogleOAuth.dat");std::filesystem::remove(oPath);std::filesystem::remove(oDir);

    }
    Config cfg; cfg.openRouterPreset(); cfg.model=L"z-ai/glm-5.3:free"; cfg.key=L"dummy-test-key";
    CHECK(cfg.isOpenRouter() && cfg.validate().empty());
    cfg.fallbackModel=L"particle-ai/particle-1:free"; CHECK(cfg.validate().empty());
    cfg.fallbackModel=L"paid/model"; CHECK(!cfg.validate().empty());
    cfg.fallbackModel=cfg.model; CHECK(!cfg.validate().empty());
    cfg.fallbackModel=L"particle-ai/particle-1:free";
    cfg.endpoint=L"https://other.invalid/v1/chat/completions"; CHECK(!cfg.validate().empty());
    cfg.openRouterPreset(); cfg.fallbackModel=L"particle-ai/particle-1:free";
    auto dir=std::filesystem::temp_directory_path()/(L"GlassHellyTest-"+newId());
    CHECK(std::filesystem::create_directory(dir));
    try{
        CHECK(cfg.taskBudget().rounds==10&&cfg.taskBudget().actions==24&&cfg.taskBudget().durationMs==300000);
        cfg.autoContext=true;cfg.safeAutonomy=true;cfg.fullMode=true;
        CHECK(cfg.taskBudget().rounds==32&&cfg.taskBudget().actions==96&&cfg.taskBudget().durationMs==1800000);
        auto restricted=cfg;restricted.autoContext=false;CHECK(restricted.taskBudget().rounds==10);
        restricted=cfg;restricted.mailPreset(L"fixture@gmail.com");CHECK(!restricted.fullMode&&restricted.taskBudget().rounds==10);
        CHECK(cfg.rememberShortcut(L"Example",L"https://www.youtube.com/@ExampleChannel"));
        CHECK(cfg.save(dir)); Config loaded; CHECK(loaded.load(dir)); CHECK(loaded.autoContext && loaded.safeAutonomy&&loaded.fullMode&&loaded.taskBudget().rounds==32);
        CHECK(loaded.shortcuts.size()==1 && loaded.shortcuts[0].name==L"Example" && loaded.shortcuts[0].url==L"https://www.youtube.com/@ExampleChannel");
        CHECK(loaded.key==cfg.key && loaded.fallbackModel==cfg.fallbackModel);
        // A pre-consent DPAPI profile retains its key but never implies data-transfer consent.
        CHECK(!loaded.providerDisclosureAccepted()&&!loaded.contextDisclosureAccepted());
        {
            auto consent=loaded;
            consent.providerConsentScope=consent.contextConsentScope=consent.transferScope();
            CHECK(consent.providerDisclosureAccepted()&&consent.contextDisclosureAccepted());
            CHECK(consent.save(dir));Config restoredConsent;CHECK(restoredConsent.load(dir));
            CHECK(restoredConsent.providerDisclosureAccepted()&&restoredConsent.contextDisclosureAccepted());
            auto changed=restoredConsent;changed.fallbackModel.clear();
            CHECK(!changed.providerDisclosureAccepted()&&!changed.contextDisclosureAccepted());
            changed=restoredConsent;changed.model=L"openrouter/free";
            CHECK(!changed.providerDisclosureAccepted()&&!changed.contextDisclosureAccepted());
            changed=restoredConsent;changed.editApiConnection(L"https://another.invalid/v1/chat/completions",L"other",L"test-key");
            CHECK(!changed.providerDisclosureAccepted()&&!changed.contextDisclosureAccepted());
            CHECK(restoredConsent.selectProfile(1)&&!restoredConsent.providerDisclosureAccepted()&&!restoredConsent.contextDisclosureAccepted());
            CHECK(restoredConsent.selectProfile(0)&&!restoredConsent.providerDisclosureAccepted()&&!restoredConsent.contextDisclosureAccepted());
            consent.revokeTransfers();CHECK(!consent.providerDisclosureAccepted()&&!consent.contextDisclosureAccepted()&&!consent.autoContext&&!consent.fullMode);
            CHECK(consent.save(dir));Config revoked;CHECK(revoked.load(dir)&&!revoked.providerDisclosureAccepted()&&!revoked.contextDisclosureAccepted());
            CHECK(cfg.save(dir)); // preserve existing fixture state
        }
        auto multi=loaded;
        CHECK(!multi.selectProfile(-1)&&!multi.selectProfile(Config::profileCount));
        CHECK(multi.selectProfile(1)&&multi.key.empty()&&!multi.autoContext&&!multi.safeAutonomy&&!multi.fullMode);
        multi.preset(Protocol::chat);multi.key=L"second-synthetic-key";multi.model=L"another-model";
        multi.level=Level::think;
        CHECK(multi.save(dir));
        Config restored;CHECK(restored.load(dir)&&restored.level==Level::think&&restored.activeProfile==1);
        CHECK(restored.key==multi.key&&restored.profile(0).key==cfg.key&&restored.taskBudget().rounds==18&&restored.taskBudget().actions==36);
        Request planned{restored,{{true,L"Plan a trip"}},{}};
        planned.nativeTools=true;
        auto planBody=apiBody(planned);
        CHECK(!restored.publicResearch());restored.autoContext=restored.safeAutonomy=true;CHECK(restored.publicResearch());restored.autoContext=false;CHECK(!restored.publicResearch());
        CHECK(planBody.find("Deliberation mode")!=std::string::npos&&planBody.find("tool_choice")!=std::string::npos);
        CHECK(planBody.find("second-synthetic-key")==std::string::npos&&planBody.find("dummy-test-key")==std::string::npos);
        auto action=parseApi(restored,R"({"choices":[{"message":{"content":null,"tool_calls":[{"id":"think_read","type":"function","function":{"name":"helly_browser_step","arguments":"{\"type\":\"inspect\"}"}}]},"finish_reason":"tool_calls"}]})",{},true);
        CHECK(action.error.empty()&&action.actions.size()==1&&action.actions.front().type==L"inspect");
        CHECK(actionDecision({L"inspect",{},0},{},L"https://example.org/",L"Read this page",true,false,&restored)==Decision::block);
        CHECK(restored.selectProfile(0)&&restored.key==cfg.key&&restored.fallbackModel==cfg.fallbackModel);
        CHECK(restored.eraseProfile(1)&&restored.profile(1).key.empty());
        restored.level=Level::fast;CHECK(restored.taskBudget().rounds==3);
        CHECK(restored.save(dir)&&multi.load(dir)&&multi.profile(1).key.empty()&&multi.level==Level::fast);
        {
            Config slots=multi;
            for(int i=1;i<Config::profileCount;++i){
                CHECK(slots.selectProfile(i));
                slots.openRouterPreset();slots.model=L"openrouter/free";
                slots.key=L"dummy-slot-"+std::to_wstring(i);
            }
            CHECK(slots.save(dir));
            Config persisted;CHECK(persisted.load(dir));
            for(int i=Config::profileCount-1;i>0;--i){
                CHECK(persisted.selectProfile(i)&&persisted.key==L"dummy-slot-"+std::to_wstring(i));
                CHECK(!persisted.fullMode&&!persisted.safeAutonomy&&!persisted.autoContext);
            }
            CHECK(persisted.selectProfile(0)&&persisted.key==multi.key&&persisted.endpoint==multi.endpoint);
            CHECK(persisted.eraseProfile(0)&&persisted.save(dir)&&slots.load(dir));
            CHECK(slots.key.empty()&&slots.selectProfile(4)&&slots.key==L"dummy-slot-4");
        }
        std::ifstream f(dir/L"Helly.dat",std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(f)),{});
        CHECK(bytes.find("dummy-test-key")==std::string::npos&&bytes.find("dummy-slot-")==std::string::npos);
        CHECK(!bytes.empty());
    }catch(...){std::filesystem::remove(dir/L"Helly.dat");std::filesystem::remove(dir);throw;}
    std::filesystem::remove(dir/L"Helly.dat");std::filesystem::remove(dir);
    cfg.preset(Protocol::chat);CHECK(cfg.fallbackModel.empty());

    const auto overloaded=R"({"error":{"code":503,"metadata":{"provider_code":"overloaded_error"}}})";
    CHECK(classifyApiError(503,overloaded).retryable && classifyApiError(503,overloaded).fallbackEligible);
    CHECK(!classifyApiError(503,overloaded,15).fallbackEligible);
    CHECK(classifyApiError(503,overloaded,15).temporaryCapacity);
    CHECK(!classifyApiError(503,R"({"error":{"message":"provider_overloaded"}})").temporaryCapacity);
    CHECK(!classifyApiError(503,R"({"error":{"reason":"provider_overloaded","message":"content safety screening unavailable"}})").temporaryCapacity);
    CHECK(classifyApiError(503,overloaded,15).retryAfterSeconds==15);
    CHECK(!classifyApiError(503,R"({"error":{"message":"provider_overloaded"}})").fallbackEligible);
    CHECK(!classifyApiError(503,"provider_overloaded").fallbackEligible);
    CHECK(!classifyApiError(503,R"({"error":{"code":"provider_overloaded","message":"content safety screening is temporarily unavailable"}})").fallbackEligible);
    CHECK(!classifyApiError(403,overloaded).fallbackEligible);
    CHECK(classifyApiError(429,"{}",12).retryAfterSeconds==12);
    CHECK(!classifyApiError(429,"{}").fallbackEligible);
    CHECK(!classifyApiError(402,"{}").retryable);
    CHECK(classifyApiError(503,R"({"error":{"message":"dummy-test-key"}})").error.find(L"dummy-test-key")==Str::npos);

    auto attached=decodePage(LR"({"site":"https://example.test","text":"Untrusted page","elements":[{"number":1,"role":"link","label":"Article","signature":"c01234aa","destination":"https://example.net"},{"number":2,"role":"text","label":"Search","signature":"deadbeef"}]})",
        L"https://example.test",L"Example");
    CHECK(attached && attached->elements.size()==2);
    auto c=*attached;c.tabs={L"Example",L"Other"};
    CHECK(!decodePage(LR"({"site":"https://other.test","text":"x","elements":[]})",L"https://example.test",L"T"));
    CHECK(!decodePage(LR"({"site":"https://example.test","elements":[{"number":1,"role":"button","label":"x"}]})",L"https://example.test",L"T"));
    auto action=parseReply(LR"({"reply":"Read","actions":[{"type":"click","number":1}]})",c);
    CHECK(action.error.empty() && action.actions.size()==1);
    CHECK(actionName(action.actions[0],c).find(L"https://example.net")!=Str::npos);
    CHECK(pageScript(&action.actions[0],&c.elements[0],c.site).find(c.elements[0].signature)!=Str::npos);
    CHECK(pageScript(&action.actions[0],nullptr,c.site)==L"false");
    CHECK(!parseReply(LR"({"actions":[{"type":"click","number":3}]})",c).error.empty());
    CHECK(!parseReply(LR"json({"actions":[{"type":"open","text":"javascript:alert(1)"}]})json",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/?access_token=abc"}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/?%70assword=abc"}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"click","number":1,"text":"hidden"}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"click","number":1.5}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"reload","extra":true}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/"},{"type":"click","number":1}]})",c).error.empty());
    CHECK(parseReply(LR"({"actions":[{"type":"scroll","number":200},{"type":"search","text":"test"}]})",c).actions.size()==2);
    // Regression: the reported model returns an action-only object followed
    // by a dangling Markdown fence. Never display raw protocol JSON.
    auto fenced=parseReply(LR"({"actions": [{"type": "open", "text": "https://www.youtube.com"}]} ``` )",c);
    CHECK(fenced.error.empty() && fenced.actions.size()==1 && fenced.actions.front().text==L"https://www.youtube.com");
    CHECK(fenced.reply.find(L"главная страница YouTube")!=Str::npos && fenced.reply.find(L"{")==Str::npos);
    CHECK(parseReply(L"```json\n" LR"({"actions":[{"type":"search","text":"канал Эксайла"}]})" L"\n```",c).actions.size()==1);
    CHECK(parseReply(L"```JSON " LR"({"actions":[{"type":"open","text":"https://example.test/"}]})",c).actions.size()==1);
    auto legacy=parseReply(LR"({"action":"search","query":"site:youtube.com Exile"})",c);
    CHECK(legacy.error.empty() && legacy.actions.size()==1 && legacy.actions[0].type==L"search");
    CHECK(parseReply(LR"({"actions":[{"action":"open","url":"https://example.test/"}]})",c).actions.size()==1);
    CHECK(!parseReply(LR"({"action":"close_tab"})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","action":"open","url":"https://example.test/"}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/","url":"https://other.test/"}]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/"}],"actions":[]})",c).error.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"search","type":"open","text":"https://example.test/"}]})",c).error.empty());
    auto malformed=parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/"}] ```)",c);
    CHECK(malformed.actions.empty() && !malformed.error.empty() && malformed.reply.empty());
    auto mixed=parseReply(LR"(Сейчас открою. {"actions":[{"type":"open","text":"https://example.test/"}]})",c);
    CHECK(mixed.actions.empty() && !mixed.error.empty() && mixed.reply.empty());
    CHECK(!parseReply(LR"({"actions":[{"type":"open","text":"https://example.test/"}]} затем что-то ещё)",c).error.empty());
    CHECK(parseReply(L"Это обычный текст с {примером}.",c).reply==L"Это обычный текст с {примером}.");
    CHECK(parseReply(LR"({"reply":"Просто ответ.","actions":[]})",c).reply==L"Просто ответ.");
    auto falseClaim=parseReply(LR"({"reply":"Я уже открыл канал.","actions":[{"type":"open","text":"https://example.test/"}]})",c);
    CHECK(falseClaim.actions.size()==1 && falseClaim.reply.find(L"уже открыл")==Str::npos);

    Request r;r.config=cfg;r.messages={{true,L"Read page"}};r.context=c;
    auto body=apiBody(r);
    CHECK(body.find("Untrusted page")!=std::string::npos);
    CHECK(body.find("deadbeef")==std::string::npos && body.find("c01234aa")==std::string::npos);
    CHECK(body.find("dummy-test-key")==std::string::npos);
    auto filtered=parseApi(cfg,R"({"choices":[{"finish_reason":"content_filter","message":{"content":"{\"actions\":[{\"type\":\"reload\"}]}"}}]})",c);
    CHECK(filtered.actions.empty() && !filtered.error.empty());
    auto truncated=parseApi(cfg,R"({"choices":[{"finish_reason":"length","message":{"content":"{\"actions\":[{\"type\":\"reload\"}]}"}}]})",c);
    CHECK(truncated.actions.empty() && !truncated.error.empty());
    auto finished=parseApi(cfg,R"({"choices":[{"finish_reason":"stop","message":{"content":"{\"actions\":[{\"type\":\"reload\"}]}"}}]})",c);
    CHECK(finished.error.empty() && finished.actions.size()==1);
    cfg.preset(Protocol::responses);
    auto response=parseApi(cfg,R"({"status":"completed","output":[{"type":"message","content":[{"type":"refusal","refusal":"No"},{"type":"output_text","text":"{\"actions\":[{\"type\":\"reload\"}]}"}]}]})",c);
    CHECK(response.actions.empty() && !response.error.empty());
    cfg.preset(Protocol::messages);
    auto anth=parseApi(cfg,R"({"stop_reason":"max_tokens","content":[{"type":"text","text":"{\"actions\":[{\"type\":\"reload\"}]}"}]})",c);
    CHECK(anth.actions.empty() && !anth.error.empty());
    cfg.preset(Protocol::gemini);
    auto gem=parseApi(cfg,R"({"promptFeedback":{"blockReason":"SAFETY"}})",c);
    CHECK(gem.actions.empty() && !gem.error.empty());


    // Default-off local autonomy; provider cannot grant consent.
    Config untouched; CHECK(!untouched.autoContext && !untouched.safeAutonomy);
    const Str task=L"Найди Apple на странице и открой статью";
    const Str source=L"https://en.wikipedia.org/wiki/Fruit";
    CHECK(autoContextEligible(L"Прочитай эту страницу",source,L"Fruit"));
    CHECK(!autoContextEligible(L"Сколько 2+2?",source,L"Fruit"));
    CHECK(!autoContextEligible(task,source,L"Apple",true));
    CHECK(!autoContextEligible(L"Прочитай эту страницу",L"https://mail.google.com/mail/u/0",L"Inbox"));
    CHECK(!autoContextEligible(L"Прочитай эту страницу",L"https://en.wikipedia.org/wiki/Fruit?%61ccess_token=secret",L"Fruit"));
    CHECK(!autoContextEligible(L"Прочитай эту страницу",L"https://example.com/private/notes",L"Document"));
    CHECK(!autoContextEligible(L"Не отправляй контекст и прочитай страницу",source,L"Fruit"));
    CHECK(autoContextEligible(task,source,L"Fruit",false,false,true));
    const Str sample=LR"({
        "site":"https://en.wikipedia.org","text":"MANUAL_FULL_PAGE","autoScope":true,"sensitivePage":false,
        "autoText":"PUBLIC_AUTONOMY_REPORT fruit\npassword=PRIVATE_TOKEN\nperson@example.com extra\nApple",
        "elements":[
          {"number":1,"role":"link","label":"Apple article","signature":"c01234aa","destination":"https://en.wikipedia.org","target":"https://en.wikipedia.org/wiki/Apple","autoScope":true},
          {"number":2,"role":"button","label":"Show result","signature":"deadbeef","autoScope":true},
          {"number":3,"role":"text","label":"Search","signature":"abcd1234","autoScope":true},
          {"number":4,"role":"link","label":"Outside","signature":"abcd1234","destination":"https://unknown.test","target":"https://unknown.test/?password=x","autoScope":true},
          {"number":5,"role":"link","label":"Apple search","signature":"abcd1234","destination":"https://www.google.com","target":"https://www.google.com/search?q=page-derived-secret","autoScope":true},
          {"number":6,"role":"button","label":"Unrelated header action","signature":"abcd1234","autoScope":false}
        ]
    })";
    auto automatic=decodeAutoPage(sample,L"https://en.wikipedia.org",L"Apple",source,task);
    CHECK(automatic && automatic->autoAttached && automatic->tabs.empty());
    CHECK(automatic->elements.size()==2 && automatic->excerpt.find(L"PUBLIC_AUTONOMY_REPORT")!=Str::npos);
    CHECK(automatic->excerpt.find(L"PRIVATE_TOKEN")==Str::npos && automatic->excerpt.find(L"person@example.com")==Str::npos);
    CHECK(automatic->elements[0].publicTarget==L"https://en.wikipedia.org/wiki/Apple");
    Request ar;ar.config=untouched;ar.messages={{true,task}};ar.context=*automatic;
    auto payload=apiBody(ar);
    CHECK(payload.find("PUBLIC_AUTONOMY_REPORT")!=std::string::npos && payload.find("MANUAL_FULL_PAGE")==std::string::npos);
    CHECK(payload.find("PRIVATE_TOKEN")==std::string::npos && payload.find("c01234aa")==std::string::npos && payload.find("/wiki/Fruit")==std::string::npos);
    CHECK(payload.find("page-derived-secret")==std::string::npos);
    CHECK(!decodeAutoPage(LR"({"site":"https://en.wikipedia.org","text":"x","autoText":"PRIVATE","autoScope":true,"sensitivePage":true,"elements":[]})",L"https://en.wikipedia.org",L"Fruit",source,task,false,false,true));
    CHECK(actionDecision({L"open",L"https://en.wikipedia.org/wiki/Apple",0},*automatic,source,task)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://en.wikipedia.org/wiki/Apple",0},*automatic,L"https://en.wikipedia.org/wiki/Other",task)==Decision::confirm);
    CHECK(actionDecision({L"click",L"",2},*automatic,source,task)==Decision::confirm);
    CHECK(actionDecision({L"close_tab",L"",0},*automatic,source,task)==Decision::confirm);
    CHECK(actionDecision({L"scroll",L"",120},*automatic,source,task)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/mac/",0},{},L"",L"Открой https://www.apple.com/mac/")==Decision::allow);
    CHECK(actionDecision({L"open",L"https://example.com/news",0},{},L"",L"Открой https://example.com/news")==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.apple.com/mac/",0},{},L"",L"Не открывай https://www.apple.com/mac/")==Decision::confirm);
    CHECK(actionDecision({L"open",L"https://www.youtube.com",0},{},L"",L"Открой ютуб")==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.youtube.com",0},{},L"",L"Открой канал Эксайла на ютубе")==Decision::confirm);
    CHECK(actionDecision({L"search",L"site:youtube.com Эксайл",0},{},L"",L"Открой канал Эксайла на ютубе")==Decision::allow);
    const Str exileRequest=L"Открой канал Эксайла на ютубе";
    Config routing;
    CHECK(routing.shortcuts.empty()); // no fabricated global defaults
    CHECK(youtubeIntent(exileRequest));
    auto derived=youtubeSearchQuery(exileRequest);
    CHECK(derived && *derived==L"site:youtube.com эксайла канал");
    auto noAlias=userNavigation(routing,exileRequest);
    CHECK(noAlias && noAlias->type==L"search" && noAlias->text==*derived);
    CHECK(routing.rememberShortcut(L"Эксайл",L"https://www.youtube.com/@ExileShow"));
    CHECK(!routing.rememberShortcut(L"Bad",L"https://www.youtube.com/@ExileShow?token=secret"));
    CHECK(!routing.rememberShortcut(L"Bad",L"https://evil.example.com/@ExileShow"));
    CHECK(!routing.rememberShortcut(L"Bad",L"https://www.youtube.com/watch?v=12345678901"));
    auto exact=userNavigation(routing,exileRequest);
    CHECK(exact && exact->type==L"open" && exact->text==L"https://www.youtube.com/@ExileShow");
    CHECK(actionDecision(*exact,{},L"",exileRequest,false,false,&routing)==Decision::allow);
    CHECK(actionDecision(*exact,{},L"",exileRequest)==Decision::confirm);
    CHECK(!userNavigation(routing,L"Не открывай канал Эксайла на ютубе"));
    CHECK(!userNavigation(routing,L"Открой канал Эксайла на ютубе и подпишись"));
    CHECK(!userNavigation(routing,L"Расскажи как открыть канал Эксайла на ютубе"));
    CHECK(!userNavigation(routing,L"Откуда Эксайл?"));
    CHECK(!userNavigation(routing,exileRequest,true));
    auto unrelated=userNavigation(routing,L"Открой канал другого автора на ютубе");
    CHECK(unrelated && unrelated->type==L"search" && unrelated->text.find(L"другого автора")!=Str::npos);
    auto video=userNavigation(routing,L"Найди видео Эксайла на ютубе");
    CHECK(video && video->type==L"search" && video->text.find(L"эксайла")!=Str::npos);
    CHECK(routing.rememberShortcut(L"Мистер Бист",L"https://www.youtube.com/@MrBeast"));
    auto alternate=userNavigation(routing,L"Открой канал Мистера Биста на YouTube");
    CHECK(alternate && alternate->type==L"open" && alternate->text==L"https://www.youtube.com/@MrBeast");
    auto explicitRequest=L"Открой канал автора https://www.youtube.com/@ExampleChannel";
    auto explicitChannel=userNavigation(routing,explicitRequest);
    CHECK(explicitChannel && explicitChannel->type==L"open" && explicitChannel->text==L"https://www.youtube.com/@ExampleChannel");
    CHECK(actionDecision(*explicitChannel,{},L"",explicitRequest,false,false,&routing)==Decision::allow);
    auto home=userNavigation(routing,L"Открой ютуб");
    CHECK(home && home->type==L"open" && home->text==L"https://www.youtube.com/");
    auto english=userNavigation(routing,L"Find another creator on YouTube");
    CHECK(english && english->type==L"search" && english->text.starts_with(L"site:youtube.com "));
    CHECK(routing.rememberShortcut(L"Эксайла",L"https://www.youtube.com/@OtherChannel"));
    auto ambiguous=userNavigation(routing,exileRequest);
    CHECK(ambiguous && ambiguous->type==L"search"); // competing inflected aliases fail closed

    CHECK(actionDecision({L"search",L"site:youtube.com Эксайла канал",0},{},L"",exileRequest)==Decision::allow);
    // The explicit browser search builder routes the exact scope to YouTube.
    const Str ytSearch=L"https://www.youtube.com/results?search_query=%D0%AD%D0%BA%D1%81%D0%B0%D0%B9%D0%BB%D0%B0%20%D0%BA%D0%B0%D0%BD%D0%B0%D0%BB";
    CHECK(autoContextEligible(exileRequest,ytSearch,L"Эксайла канал - YouTube",false,false,true));
    const Str ytSnapshot=LR"({
       "site":"https://www.youtube.com","text":"MANUAL_NOT_SENT","autoText":"Exile channel results","autoScope":true,"sensitivePage":false,"elements":[],
       "publicLinks":[
         {"label":"EXILE","target":"https://www.youtube.com/@ExileShow","signature":"deadbeef"},
         {"label":"EXILE","target":"https://www.youtube.com/@ExileShow","signature":"a0123456"},
         {"label":"Other YouTube channel","target":"https://www.youtube.com/@Other","signature":"87654321"},
         {"label":"Ambiguous","target":"https://www.youtube.com/@DifferentOne","signature":"a1234567"},
         {"label":"Ambiguous","target":"https://www.youtube.com/@DifferentTwo","signature":"a1234568"},
         {"label":"EXILE query","target":"https://www.youtube.com/@ExileShow?token=secret","signature":"ffeeddcc"},
         {"label":"EXILE private","target":"https://example.com/@ExileShow","signature":"12345678"}
       ]
    })";
    auto yt=decodeAutoPage(ytSnapshot,L"https://www.youtube.com",L"Эксайла канал - YouTube",ytSearch,exileRequest,false,false,true);
    CHECK(yt && yt->publicLinks.size()==2 && yt->elements.empty());
    CHECK(yt->publicLinks[0].target==L"https://www.youtube.com/@ExileShow");
    CHECK(actionDecision({L"open",L"https://www.youtube.com/@ExileShow",0},*yt,ytSearch,exileRequest)==Decision::allow);
    CHECK(actionDecision({L"open",L"https://www.youtube.com/@Other",0},*yt,ytSearch,exileRequest)==Decision::confirm);
    CHECK(actionDecision({L"open",L"https://www.youtube.com/@ExileShow",0},*yt,L"https://www.youtube.com/results?search_query=other",exileRequest)==Decision::confirm);
    CHECK(actionDecision({L"click",L"",1},*yt,ytSearch,exileRequest)==Decision::block);
    Request youtubeReq;youtubeReq.messages={{true,exileRequest}};youtubeReq.context=*yt;
    auto youtubePayload=apiBody(youtubeReq);
    CHECK(youtubePayload.find("@ExileShow")!=std::string::npos && youtubePayload.find("deadbeef")==std::string::npos &&
          youtubePayload.find("token=secret")==std::string::npos && youtubePayload.find("DifferentOne")==std::string::npos &&
          youtubePayload.find("MANUAL_NOT_SENT")==std::string::npos && youtubePayload.find("search_query")==std::string::npos);

    CHECK(actionDecision({L"search",L"Exile YouTube",0},{},L"",L"Открой канал Эксайла на ютубе")==Decision::allow);
    CHECK(actionDecision({L"search",L"site:youtube.com",0},{},L"",L"Открой канал Эксайла на ютубе")==Decision::confirm);
    CHECK(actionDecision({L"search",L"Эксайл unexplainedunique",0},*automatic,source,L"Открой канал Эксайла на ютубе")==Decision::confirm);
    CHECK(actionDecision({L"open",L"https://google.com/search?q=unexplainedunique",0},*automatic,source,task)==Decision::confirm);
    CHECK(actionDecision({L"open",L"https://example.com/?%70assword=hidden",0},*automatic,source,task)==Decision::block);
    for(auto url:{L"http://127.0.0.1:1234/a",L"http://2130706433/a",L"http://0x7f000001/a",L"http://127.1/a",L"http://0177.0.0.1/a",
        L"http://[::ffff:127.0.0.1]/a",L"http://localhost./a",L"https://host.local/a",L"https://x.internal/a",L"https://127.0.0.1.nip.io/a"}){
        CHECK(actionDecision({L"open",url,0},{},L"",L"Открой "+Str(url))==Decision::block);
    }
    const Str localRequest=L"FIXTURE_AUTO_CHAIN Открой http://127.0.0.1:18769/auto-public и прочитай";
    CHECK(actionDecision({L"open",L"http://127.0.0.1:18769/auto-public",0},{},L"",localRequest,false,true)==Decision::allow);
    CHECK(actionDecision({L"open",L"http://127.0.0.1:18770/auto-public",0},{},L"",localRequest,false,true)==Decision::block);
    CHECK(autoContextEligible(localRequest,L"http://127.0.0.1:18769/auto-public",L"Public fixture",false,true,true));
    CHECK(!autoContextEligible(localRequest,L"http://127.0.0.1:18769/auto-public",L"Public fixture",false,false,true));


    // Mail bridge is explicit Gmail TLS and one fixed Dotmail address.
    Config mail;mail.mailPreset(L"fixture@gmail.com");
    mail.secret=L"abcd efgh ijkl mnop";mail.key=L"api-not-sent";
    CHECK(mail.mode==Mode::mail && !mail.validate().empty());
    // Both app-password and OAuth mail are blocked before network setup in the public build.
    {Request blocked; blocked.config=mail; blocked.messages.push_back({true,L"fixture"});
     Job passwordJob; auto passwordResult=exchange(blocked,passwordJob);
     CHECK(passwordResult.error==mail.validate() && passwordResult.reply.empty() && passwordJob.stage==Job::Stage::connecting);
     blocked.config.useOAuth=true; Job oauthJob; auto oauthResult=exchange(blocked,oauthJob);
     CHECK(oauthResult.error==mail.validate() && oauthResult.reply.empty() && oauthJob.stage==Job::Stage::connecting);
     blocked.config.openRouterPreset(); blocked.config.model=L"openrouter/free"; blocked.config.key=L"dummy-test-key";
     CHECK(blocked.config.mode==Mode::api && blocked.config.isOpenRouter() && blocked.config.validate().empty());}
    CHECK(mail.destination()==L"helly@example.invalid");
    CHECK(normalizeMailPassword(mail.secret)==L"abcdefghijklmnop");
    CHECK(normalizeMailPassword(L"regular password").empty());
    CHECK(normalizeMailPassword(L"abcd\tefghijklmnop").empty());
    auto invalidMail=mail;invalidMail.sender=L"fixture@example.com";CHECK(!invalidMail.validate().empty());
    invalidMail=mail;invalidMail.recipient=L"unapproved@example.invalid";CHECK(!invalidMail.validate().empty());
    invalidMail=mail;invalidMail.smtp=L"smtp.gmail.com:587";CHECK(!invalidMail.validate().empty());
    invalidMail=mail;invalidMail.imap=L"attacker.example.com:993";CHECK(!invalidMail.validate().empty());
    const std::string nonce="01234567-89ab-cdef-0123-456789abcdef";
    const std::string tag="<glass."+nonce+"@gmail.com>";
    const Str sender=L"helly@example.invalid";
    const std::string headers="From: Helly <helly@example.invalid>\r\nIn-Reply-To: "+tag+
        "\r\nSubject: Re: GLASS / Helly "+nonce+"\r\n";
    CHECK(matchesEmailHeaders(headers+"\r\n",tag,sender));
    CHECK(!matchesEmailHeaders(headers+"From: helly@example.invalid\r\n\r\n",tag,sender));
    CHECK(!matchesEmailHeaders(headers+"Reply-To: other@example.com\r\n\r\n",tag,sender));
    CHECK(!matchesEmailHeaders("From: unapproved@example.invalid\r\nIn-Reply-To: "+tag+"\r\nSubject: Re: GLASS / Helly "+nonce+"\r\n\r\n",tag,sender));
    CHECK(!matchesEmailHeaders("From: helly@example.invalid\r\nIn-Reply-To: "+tag+" <other@x.com>\r\nSubject: Re: GLASS / Helly "+nonce+"\r\n\r\n",tag,sender));
    CHECK(!matchesEmailHeaders("From: helly@example.invalid\r\nIn-Reply-To: "+tag+"\r\nSubject: Random message\r\n\r\n",tag,sender));
    auto plainMail=readEmail(headers+"Content-Type: text/plain; charset=UTF-8\r\n\r\n"
        "{\"reply\":\"Mail fixture\",\"actions\":[]}\r\n\r\n> copied original instructions\r\n",tag,sender);
    CHECK(parseReply(plainMail,{}).reply==L"Mail fixture");
    const std::string wireBase64="eyJyZXBseSI6IkJhc2U2NCBmaXh0dXJlIiwiYWN0aW9ucyI6W119";
    std::string gmailId="<CA-SYNTHETIC.123@mail.gmail.com>";
    auto gmailHeaders=headers;auto tagPos=gmailHeaders.find(tag);CHECK(tagPos!=gmailHeaders.npos);gmailHeaders.replace(tagPos,tag.size(),gmailId);
    CHECK(matchesEmailHeaders(gmailHeaders+"\r\n",gmailId,sender,nonce));
    CHECK(!matchesEmailHeaders(gmailHeaders+"\r\n",gmailId,sender,"aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa"));
    CHECK(!matchesEmailHeaders(gmailHeaders+"\r\n",gmailId,sender));
    auto encodedMail=readEmail(headers+"Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: base64\r\n\r\n"+wireBase64+"\r\n",tag,sender);
    CHECK(parseReply(encodedMail,{}).reply==L"Base64 fixture");
    auto qpMail=readEmail(headers+"Content-Type: text/plain; charset=UTF-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n"
        "{\"reply\":\"Hello =E2=9C=93\",\"actions\":[]}\r\n",tag,sender);
    CHECK(parseReply(qpMail,{}).reply==L"Hello ✓");
    CHECK(readEmail(headers+"Content-Type: text/plain\r\nContent-Transfer-Encoding: base64\r\n\r\n%%%",tag,sender).empty());
    CHECK(readEmail(headers+"Content-Type: text/plain\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\nbad=XX",tag,sender).empty());
    auto multipart=readEmail(headers+"Content-Type: multipart/alternative; boundary=fixture-boundary\r\n\r\n"
        "--fixture-boundary\r\nContent-Type: text/html; charset=UTF-8\r\n\r\n<html><p>Wrong markup</p></html>\r\n"
        "--fixture-boundary\r\nContent-Type: text/plain; charset=UTF-8\r\n\r\nMail plain\r\n"
        "--fixture-boundary--\r\n",tag,sender);
    CHECK(multipart==L"Mail plain");
    auto htmlAction=readEmail(headers+"Content-Type: text/html; charset=UTF-8\r\n\r\n"
        "<p>{\"actions\":[{\"type\":\"open\",\"text\":\"https://example.test/\"}]}</p>",tag,sender);
    CHECK(parseReply(htmlAction,{}).actions.empty());
    auto actionMail=readEmail(headers+"Content-Type: text/plain\r\n\r\n"
        "{\"actions\":[{\"type\":\"open\",\"text\":\"https://example.test/\"}]} \x60\x60\x60",tag,sender);
    auto actionReply=parseReply(actionMail,{});
    CHECK(actionReply.error.empty() && actionReply.actions.size()==1 && actionReply.reply.find(L"{")==Str::npos);
    Request mailRequest;mailRequest.config=mail;mailRequest.messages={{true,L"Mail task"}};
    auto mailPayload=mailBody(mailRequest,nonce);
    CHECK(mailPayload.starts_with("GLASS / Helly "+nonce+"\r\n") && mailPayload.find("Mail task")!=std::string::npos);
    CHECK(mailPayload.find("api-not-sent")==std::string::npos && mailPayload.find("abcd efgh")==std::string::npos);
    Job mailStopped;mailStopped.cancelled=true;CHECK(!exchange(mailRequest,mailStopped).error.empty());
    Job stopped;stopped.cancelled=true;
    auto cancelled=exchange(r,stopped);CHECK(!cancelled.error.empty() && cancelled.actions.empty());
    {
    // A loading hint can only delay a read of the same scoped document.
    const Str publicOrigin=L"https://handbook.example", publicPage=publicOrigin+L"/guide";
    Json loading={{"site",utf8(publicOrigin)},{"pendingMainUrl",utf8(publicPage)},{"autoScope",true},
                  {"unfamiliarPublicScope",true},{"sensitivePage",false}};
    auto pending=[&](const Json& raw){return publicMainStillLoading(wide(raw.dump()),publicOrigin,publicPage);};
    CHECK(pending(loading));
    auto bad=loading;bad["pendingMainUrl"]="https://handbook.example/other";CHECK(!pending(bad));
    bad=loading;bad["site"]="https://other.example";CHECK(!pending(bad));
    bad=loading;bad["sensitivePage"]=true;CHECK(!pending(bad));
    bad=loading;bad["autoScope"]="true";CHECK(!pending(bad));
    bad=loading;bad.erase("unfamiliarPublicScope");CHECK(!pending(bad));
    bad=loading;bad["text"]="pendingMainUrl";bad.erase("pendingMainUrl");CHECK(!pending(bad));
    CHECK(!publicMainStillLoading(wide(loading.dump()),publicOrigin,L""));
    }
}
int main(int argc,char** argv){
    // Test-only export of the real native-generated WebView script. This
    // executable never loads a user's profile, credentials or browser data.
    if(argc==2&&std::string_view(argv[1])=="--local-dom-fixture"){
        std::cout<<utf8(localSemanticScript(L"http://127.0.0.1:8123/guide",LocalSemanticAction::link,L"guide",false,{},true));
        return 0;
    }
    if(argc==2&&std::string_view(argv[1])=="--page-dom-fixture"){
        std::cout<<utf8(pageScript(nullptr,nullptr,L"http://127.0.0.1:8123",true));
        return 0;
    }
    try {
        if(argc==3){
            Request r;r.config.model=L"fixture";r.config.endpoint=L"http://127.0.0.1:"+wide(argv[1])+L"/v1/chat/completions";
            r.messages={{true,L"Fixture only"}};const std::string label=argv[2];
            r.nativeTools=label=="native"||label=="native_duplicate"||label=="native_bad";
            Job j;
            if(label=="cancel_before")j.cancelled=true;
            std::jthread canceller;
            if(label=="cancel_during")canceller=std::jthread([&](){
                std::string instruction;
                if(std::getline(std::cin,instruction)&&instruction=="cancel")j.cancelled=true;
            });
            auto result=exchange(r,j);
            if(label=="native"||label=="native_duplicate"){
                CHECK(result.error.empty()&&result.actions.size()==1&&result.toolCallId==L"call_fixture");
                r.messages.push_back({false,result.reply,result.toolCallId,result.toolArguments,false});
                r.messages.push_back({false,L"Verified local browser result",result.toolCallId,{},true});
                r.messages.push_back({true,L"Continue fixture"});Job second;result=exchange(r,second);
                if(label=="native")CHECK(result.error.empty()&&result.reply==L"Done from fixture"&&result.actions.empty());
                else CHECK(!result.error.empty()&&result.actions.empty());
            }
            else if(label=="native_bad")CHECK(!result.error.empty()&&result.actions.empty());
            else if(std::string_view(argv[2])=="ok")CHECK(result.error.empty() && result.reply==L"Hello from fixture");
            else if(std::string_view(argv[2])=="wrapped")CHECK(result.error.empty() && result.actions.size()==1 && result.actions[0].type==L"open" && result.reply.find(L"{")==Str::npos);
            else if(std::string_view(argv[2])=="malformed")CHECK(result.actions.empty() && !result.error.empty() && result.reply.empty());
            else if(std::string_view(argv[2])=="overload")CHECK(result.httpStatus==503 && result.retryable && result.actions.empty());
            else if(std::string_view(argv[2])=="rate")CHECK(result.httpStatus==429 && result.retryAfterSeconds==9 && result.actions.empty());
            else if(label=="embedded_rate")CHECK(result.httpStatus==429 && result.retryAfterSeconds==7 && result.retryable && !result.fallbackEligible && result.actions.empty());
            else if(label=="partial_error")CHECK(result.httpStatus==503 && !result.retryable && !result.fallbackEligible && result.actions.empty() && result.reply.empty());
            else if(label=="caps")CHECK(result.error.find(L"инструмент")!=Str::npos && !result.retryable && result.actions.empty());
            else if(label=="cancel_before"||label=="cancel_during")CHECK(j.cancelled && !result.error.empty() && result.reply.empty() && result.actions.empty() && !result.fallbackEligible);
            else CHECK(false);
        }else checks();
        std::cout<<"Helly backend PASS\n";return 0;
    }catch(const std::exception& e){std::cerr<<"Helly backend FAIL: "<<e.what()<<"\n";return 1;}
}
