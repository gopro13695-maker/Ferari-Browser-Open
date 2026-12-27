#include "helly/BrowserCommands.h"
#include "helly/Agent.h"
#include <initializer_list>
#include <utility>
#include <string_view>

namespace glass::helly {
namespace {
using K=BrowserCommandKind;
using SV=std::wstring_view;
using Tokens=std::vector<Str>;

bool oneOf(SV word,std::initializer_list<SV> names){
    return std::find(names.begin(),names.end(),word)!=names.end();
}
bool phrase(SV text,std::initializer_list<SV> names){return oneOf(text,names);}
// One obvious keyboard edit (extra/missing key, replacement or adjacent
// transposition), only used for reversible numeric appearance setting names.
// It never repairs verbs, tab selectors, URLs, account actions or credentials.
bool singleTypo(SV typed,SV known){
    if(typed==known)return false;
    if(typed.size()+1==known.size()||known.size()+1==typed.size()){
        if(typed.size()>known.size())std::swap(typed,known);
        size_t i=0;while(i<typed.size()&&typed[i]==known[i])++i;
        return typed.substr(i)==known.substr(i+1);
    }
    if(typed.size()!=known.size())return false;
    size_t first=0;while(first<typed.size()&&typed[first]==known[first])++first;
    if(first==typed.size())return false;
    if(typed.substr(first+1)==known.substr(first+1))return true;
    return first+1<typed.size()&&typed[first]==known[first+1]&&typed[first+1]==known[first]&&typed.substr(first+2)==known.substr(first+2);
}
void correctNumericSettingName(Tokens& spec){
    if(spec.size()<2)return;
    static constexpr SV safeNames[]={L"прозрачность",L"масштаб",L"transparency"};
    for(auto exact:safeNames)if(spec.front()==exact)return;
    SV match;for(auto known:safeNames)if(singleTypo(spec.front(),known)){if(!match.empty())return;match=known;}
    if(!match.empty())spec.front()=match;
}

bool wordChar(wchar_t c){return (c>=L'a'&&c<=L'z')||(c>=L'а'&&c<=L'я')||(c>=L'0'&&c<=L'9');}
Str join(const Tokens& t,size_t at=0,size_t end=Str::npos){
    Str s;
    for(size_t i=at;i<std::min(end,t.size());++i){if(!s.empty())s+=L' ';s+=t[i];}
    return s;
}
bool starts(const Tokens& t,std::initializer_list<SV> words){
    if(words.size()>t.size())return false;
    size_t i=0;for(auto w:words)if(t[i++]!=w)return false;
    return true;
}
std::optional<Tokens> normalize(const Str& request){
    if(request.empty()||request.size()>160)return {};
    auto s=lower(trim(request));std::replace(s.begin(),s.end(),L'ё',L'е');
    // Trailing questions are only courtesy questions. A normal query or
    // quoted/hypothetical clause must not accidentally invoke browser chrome.
    if(s.ends_with(L"?")&&(s.starts_with(L"можешь ")||s.starts_with(L"можете ")||s.starts_with(L"can you ")||s.starts_with(L"could you ")))s.pop_back();
    while(!s.empty()&&(s.back()==L'.'||s.back()==L'!'))s.pop_back();
    for(const Str polite:{L"пожалуйста",L"please"}){
        if(s.starts_with(polite+L", ")||s.starts_with(polite+L" "))s=trim(s.substr(polite.size()+(s[polite.size()]==L','?1:0)));
        if(s.ends_with(L", "+polite))s=trim(s.substr(0,s.size()-polite.size()-2));
    }
    // No punctuation to delimit other operations, links, quotes or code.
    // Percentages are tokenized explicitly instead of dropping symbols.
    Tokens t;Str w;
    for(auto c:s){
        if(wordChar(c))w+=c;
        else if(c==L' '||c==L'%'){
            if(!w.empty()){t.push_back(std::move(w));w.clear();}
            if(c==L'%')t.push_back(L"%");
        }else return {};
    }
    if(!w.empty())t.push_back(std::move(w));
    if(t.empty()||t.size()>12)return {};
    if(oneOf(t[0],{L"можешь",L"можете"}))t.erase(t.begin());
    else if(starts(t,{L"can",L"you"})||starts(t,{L"could",L"you"}))t.erase(t.begin(),t.begin()+2);
    if(!t.empty()&&oneOf(t.back(),{L"пожалуйста",L"please"}))t.pop_back();
    if(t.empty())return {};
    return t;
}
std::optional<int> integer(SV text,int lo,int hi){
    if(text.empty()||text.size()>4)return {};
    int n=0;for(wchar_t c:text){if(c<L'0'||c>L'9')return {};n=n*10+int(c-L'0');}
    if(n<lo||n>hi)return {};
    return n;
}
std::optional<int> tabIndex(SV word){
    if(auto n=integer(word,1,1024))return n;
    if(oneOf(word,{L"первую",L"первая",L"первой",L"первый",L"first"}))return 1;
    if(oneOf(word,{L"вторую",L"вторая",L"второй",L"вторый",L"second"}))return 2;
    if(oneOf(word,{L"третью",L"третья",L"третьей",L"third"}))return 3;
    if(oneOf(word,{L"четвертую",L"четвертая",L"четвертой",L"fourth"}))return 4;
    if(oneOf(word,{L"пятую",L"пятая",L"пятой",L"fifth"}))return 5;
    if(oneOf(word,{L"шестую",L"шестая",L"шестой",L"sixth"}))return 6;
    if(oneOf(word,{L"седьмую",L"седьмая",L"седьмой",L"seventh"}))return 7;
    if(oneOf(word,{L"восьмую",L"восьмая",L"восьмой",L"eighth"}))return 8;
    if(oneOf(word,{L"девятую",L"девятая",L"девятой",L"ninth"}))return 9;
    if(oneOf(word,{L"десятую",L"десятая",L"десятой",L"tenth"}))return 10;
    return {};
}
bool tabNoun(SV w){return oneOf(w,{L"вкладку",L"вкладка",L"вкладке",L"tab"});}
std::optional<int> indexedTab(Tokens t){
    if(!t.empty()&&oneOf(t[0],{L"на",L"к",L"to"}))t.erase(t.begin());
    if(!t.empty()&&oneOf(t[0],{L"the"}))t.erase(t.begin());
    if(t.size()==3&&tabNoun(t[0])&&t[1]==L"номер")t.erase(t.begin()+1);
    if(t.size()!=2)return {};
    if(tabNoun(t[0]))return tabIndex(t[1]);
    if(tabNoun(t[1]))return tabIndex(t[0]);
    return {};
}
std::optional<int> numberAtEnd(Tokens t,int lo,int hi,bool percentages){
    if(percentages&&!t.empty()&&oneOf(t.back(),{L"%",L"percent",L"процент",L"процента",L"процентов"}))t.pop_back();
    if(t.size()!=1)return {};
    return integer(t[0],lo,hi);
}
std::optional<int> themeValue(SV text){
    if(oneOf(text,{L"светлая",L"светлую",L"светлый",L"light"}))return int(Theme::light);
    if(oneOf(text,{L"темная",L"темную",L"темный",L"dark"}))return int(Theme::dark);
    if(oneOf(text,{L"системная",L"системную",L"системный",L"система",L"system",L"system default",L"automatic"}))return int(Theme::system);
    return {};
}
std::optional<int> materialValue(SV text){
    if(oneOf(text,{L"стекло",L"жидкое стекло",L"glass",L"liquid glass"}))return int(Material::glass);
    if(oneOf(text,{L"оттенок",L"тонированный",L"тонированное стекло",L"tint",L"tinted"}))return int(Material::tint);
    if(oneOf(text,{L"плотный",L"плотное",L"непрозрачный",L"непрозрачное",L"opaque"}))return int(Material::opaque);
    return {};
}
std::optional<int> searchValue(SV text){
    if(oneOf(text,{L"яндекс",L"yandex"}))return int(Search::yandex);
    if(oneOf(text,{L"гугл",L"google"}))return int(Search::google);
    if(oneOf(text,{L"bing",L"бинг"}))return int(Search::bing);
    if(oneOf(text,{L"duckduckgo",L"duck duck go",L"дакдакго"}))return int(Search::duck);
    return {};
}
std::optional<int> toolbarValue(SV text){
    if(oneOf(text,{L"маленький",L"маленькую",L"маленькой",L"малый",L"small",L"40",L"40 пт",L"40 pt"}))return 40;
    if(oneOf(text,{L"компактный",L"компактную",L"компактной",L"compact",L"44",L"44 пт",L"44 pt"}))return 44;
    if(oneOf(text,{L"стандартный",L"стандартную",L"стандартной",L"standard",L"default",L"48",L"48 пт",L"48 pt"}))return 48;
    return {};
}
bool setVerb(SV w){return oneOf(w,{L"установи",L"установить",L"установите",L"поставь",L"поставьте",L"задай",L"сделай",L"выбери",L"выберите",L"измени",L"изменить",L"поменяй",L"переключи",L"включи",L"set",L"change",L"select",L"choose",L"use",L"enable",L"switch"});}
bool toggleOn(SV w){return oneOf(w,{L"включи",L"включить",L"включите",L"активируй",L"enable",L"turn on"});}
bool toggleOff(SV w){return oneOf(w,{L"выключи",L"выключить",L"выключите",L"отключи",L"отключить",L"отключите",L"деактивируй",L"disable",L"turn off"});}
}
namespace {
bool validLiteralHost(SV host){
    if(host.size()<3||host.size()>253||host.find(L'.')==SV::npos||host.back()==L'.')return false;
    for(size_t at=0;at<host.size();){
        const auto end=host.find(L'.',at);const auto part=host.substr(at,end==SV::npos?SV::npos:end-at);
        if(part.empty()||part.size()>63||part.front()==L'-'||part.back()==L'-'||
           part.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789-")!=SV::npos)return false;
        if(end==SV::npos)break;
        at=end+1;
    }
    return true;
}
std::optional<Str> userTitle(const Str& raw,bool requireQuotes){
    if(raw.empty()||raw.size()>258||raw.find_first_of(L";\r\n")!=Str::npos)return {};
    const wchar_t open=raw.front();
    wchar_t close=open==L'«'?L'»':open==L'“'?L'”':open==L'"'?L'"':0;
    if(!close&&requireQuotes)return {};
    if(close&&(raw.size()<3||raw.back()!=close||raw.find(close,1)!=raw.size()-1))return {};
    auto title=trim(close?raw.substr(1,raw.size()-2):raw);
    if(title.empty()||title.size()>256||cleanLabel(title,256)!=title)return {};
    return title;
}
bool readCommand(K k){return k==K::queryZoom||k==K::queryTabCount||k==K::queryTheme||k==K::queryTransparency||k==K::queryToolbarSize;}
}
TabMatch matchNamedTab(const Tabs& tabs,const BrowserCommand& cmd){
    if(cmd.kind!=K::switchNamedTab&&cmd.kind!=K::switchSiteTab)return {};
    const auto term=lower(trim(cmd.text));if(term.empty())return {};
    TabMatch result;
    for(const auto& tab:tabs.items){
        // The tab object can still contain the previous page's title/URL
        // after a new navigation started. Do not switch on that stale match.
        if(tab.loading||tab.failed||tab.crashed||!tab.pending.empty())continue;
        bool matches=false;
        if(cmd.kind==K::switchNamedTab)matches=!tab.title.empty()&&lower(trim(tab.title))==term;
        else if(auto u=parse(tab.url))matches=(u->scheme==L"https"||u->scheme==L"http")&&u->host==term;
        if(!matches)continue;
        if(result.id)return {0,true};
        result.id=tab.id;
    }
    return result;
}
bool needsStableTabOrder(const BrowserCommand& c){
    switch(c.kind){
    case K::closeAllTabs:case K::closeOtherTabs:case K::switchTab:case K::switchNamedTab:
    case K::switchSiteTab:case K::nextTab:case K::previousTab:return true;
    case K::closeTab:return c.value!=0;
    default:return false;
    }
}
std::vector<Id> browserTabOrder(const Tabs& tabs){
    std::vector<Id> order;order.reserve(tabs.items.size());
    for(const auto& t:tabs.items)order.push_back(t.id);
    return order;
}
bool compatibleTabOrder(const std::vector<Id>& before,const std::vector<Id>& after,Id added){
    if(before==after)return true;
    if(!added||after.size()!=before.size()+1||std::find(before.begin(),before.end(),added)!=before.end())return false;
    size_t i=0;bool seen=false;
    for(auto id:after){if(id==added){if(seen)return false;seen=true;}else if(i>=before.size()||id!=before[i++])return false;}
    return seen&&i==before.size();
}
std::optional<BrowserCommand> parseBrowserCommand(const Str& request){
    // Literal payloads are allowed only for explicitly named native operations;
    // preserve case and exact title/URL instead of splitting on words.
    const auto literal=trim(request),small=lower(literal);
    if(literal.size()<=2048){
        for(const Str prefix:{L"переключись на вкладку с названием ",L"выбери вкладку с названием ",L"switch to the tab named ",L"switch to tab named ",L"select tab named "})
            if(small.starts_with(prefix)){auto title=userTitle(trim(literal.substr(prefix.size())),false);if(title)return BrowserCommand{K::switchNamedTab,0,*title};return {};}
        for(const Str prefix:{L"переключись на вкладку ",L"выбери вкладку ",L"switch to tab ",L"select tab "})
            if(small.starts_with(prefix)){auto title=userTitle(trim(literal.substr(prefix.size())),true);if(title)return BrowserCommand{K::switchNamedTab,0,*title};}
        for(const Str prefix:{L"переключись на вкладку сайта ",L"выбери вкладку сайта ",L"switch to the tab for ",L"switch to tab for "})
            if(small.starts_with(prefix)){auto host=trim(small.substr(prefix.size()));if(validLiteralHost(host))return BrowserCommand{K::switchSiteTab,0,std::move(host)};return {};}
        for(const Str prefix:{L"открой закладку ",L"открыть закладку ",L"open bookmark "})if(small.starts_with(prefix)){
            auto name=trim(literal.substr(prefix.size()));
            // A title may itself contain a conjunction. Treat the entire
            // literal as the name, not as authority for another operation.
            if(!name.empty()&&name.size()<=256&&cleanLabel(name,256)==name&&
                name.find_first_of(L";\r\n") == Str::npos)
                return BrowserCommand{K::openBookmark,0,std::move(name)};
            return {};
        }
        for(const Str prefix:{L"открой новую вкладку ",L"открой в новой вкладке ",L"open in a new tab ",L"open new tab ",L"open a new tab "})if(small.starts_with(prefix)){
            auto address=trim(literal.substr(prefix.size()));
            if(lower(address).starts_with(L"на "))address=trim(address.substr(3));
            if(!lower(address).starts_with(L"https://"))continue;
            if(address.empty()||address.find_first_of(L" \t\r\n\"'<>")!=Str::npos||cleanLabel(address,2048)!=address)return {};
            auto u=parse(address);
            if(!u||u->scheme!=L"https"||!u->port.empty()||u->host.size()>253||u->host.find(L'.')==Str::npos||
                u->host.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz0123456789.-")!=Str::npos||u->host.ends_with(L"."))return {};
            const auto last=u->host.substr(u->host.rfind(L'.')+1);
            if(last.size()<2||last.find_first_not_of(L"abcdefghijklmnopqrstuvwxyz")!=Str::npos)return {};
            for(size_t at=0;at<u->host.size();){
                auto end=u->host.find(L'.',at);if(end==Str::npos)end=u->host.size();
                const auto domainLabel=u->host.substr(at,end-at);
                if(domainLabel.empty()||domainLabel.size()>63||domainLabel.front()==L'-'||domainLabel.back()==L'-')return {};
                at=end+1;
            }
            // Actual network/policy authorization is checked by native
            // executor; parser itself has no permission or browser access.
            return BrowserCommand{K::newTabUrl,0,std::move(address)};
        }
    }
    auto input=normalize(request);
    if(!input&&literal.size()<=160&&literal.ends_with(L"?")&&literal.find(L'?')==literal.size()-1){
        auto plain=literal.substr(0,literal.size()-1);
        auto candidate=parseBrowserCommand(plain);
        if(candidate&&readCommand(candidate->kind))return candidate;
    }
    if(!input)return {};
    auto t=*input;
    auto all=join(t);
    auto result=[](K kind,int n=0){return std::optional<BrowserCommand>{BrowserCommand{kind,n,{}}};};
    if(phrase(all,{L"какая тема",L"какая сейчас тема",L"какая тема включена",L"покажи текущую тему",L"текущая тема",L"current theme",L"show current theme",L"what is the current theme"}))return result(K::queryTheme);
    if(phrase(all,{L"какая прозрачность",L"какая сейчас прозрачность",L"какая прозрачность сейчас",L"покажи прозрачность",L"текущая прозрачность",L"current transparency",L"show current transparency",L"what is the current transparency"}))return result(K::queryTransparency);
    if(phrase(all,{L"какой размер панели",L"какой сейчас размер панели",L"покажи размер панели",L"текущий размер панели",L"current toolbar size",L"show current toolbar size",L"what is the current toolbar size"}))return result(K::queryToolbarSize);
    // Direct browser operations are finite and do not interpret URL/text.
    if(phrase(all,{L"новая вкладка",L"открой новую вкладку",L"откройте новую вкладку",L"открыть новую вкладку",L"создай новую вкладку",L"создать новую вкладку",L"создай вкладку",L"создай пустую вкладку",L"открой пустую вкладку",
                   L"new tab",L"open new tab",L"open a new tab",L"create a new tab",L"create new tab",L"open blank tab",L"open a blank tab"}))return result(K::newTab);
    if(phrase(all,{L"покажи вкладки",L"покажи все вкладки",L"открой список вкладок",L"открой обзор вкладок",L"покажи открытые вкладки",L"show tabs",L"show all tabs",L"open tab overview",L"show open tabs",L"list tabs"}))return result(K::showTabs);
    if(phrase(all,{L"дублируй вкладку",L"дублируй текущую вкладку",L"дублируй эту вкладку",L"создай копию вкладки",L"duplicate tab",L"duplicate current tab",L"duplicate this tab",L"duplicate the current tab"}))return result(K::duplicateTab);
    if(phrase(all,{L"какой сейчас масштаб",L"какой масштаб",L"текущий масштаб",L"покажи текущий масштаб",L"скажи текущий масштаб",L"current zoom",L"what is the current zoom",L"show current zoom",L"show zoom"}))return result(K::queryZoom);
    if(phrase(all,{L"сколько вкладок",L"сколько вкладок открыто",L"сколько открыто вкладок",L"посчитай вкладки",L"количество вкладок",L"how many tabs",L"how many tabs are open",L"count tabs",L"tab count"}))return result(K::queryTabCount);
    if(phrase(all,{L"закрой все вкладки",L"закройте все вкладки",L"close all tabs"}))return result(K::closeAllTabs);
    if(phrase(all,{L"закрой остальные вкладки",L"закрой все остальные вкладки",L"закрой другие вкладки",L"close other tabs",L"close all other tabs"}))return result(K::closeOtherTabs);
    if(phrase(all,{L"закрой вкладку",L"закрой текущую вкладку",L"закрой эту вкладку",L"закройте вкладку",L"закрыть вкладку",L"close tab",L"close this tab",L"close current tab",L"close the current tab"}))return result(K::closeTab);
    if(phrase(all,{L"восстанови вкладку",L"восстанови закрытую вкладку",L"восстанови последнюю закрытую вкладку",L"верни закрытую вкладку",L"верни последнюю закрытую вкладку",L"открой закрытую вкладку",L"открой последнюю закрытую вкладку",
                   L"reopen tab",L"reopen closed tab",L"reopen last closed tab",L"reopen the last closed tab",L"restore last closed tab",L"restore closed tab"}))return result(K::reopenTab);
    if(phrase(all,{L"следующая вкладка",L"следующую вкладку",L"перейди на следующую вкладку",L"переключись на следующую вкладку",L"переключи на следующую вкладку",L"next tab",L"go to next tab",L"switch to next tab",L"switch to the next tab"}))return result(K::nextTab);
    if(phrase(all,{L"предыдущая вкладка",L"предыдущую вкладку",L"перейди на предыдущую вкладку",L"переключись на предыдущую вкладку",L"переключи на предыдущую вкладку",L"previous tab",L"go to previous tab",L"switch to previous tab",L"switch to the previous tab"}))return result(K::previousTab);
    if(oneOf(t[0],{L"закрой",L"закройте",L"закрыть",L"close"})){
        auto rest=t;rest.erase(rest.begin());if(auto n=indexedTab(std::move(rest)))return result(K::closeTab,*n);
    }
    if(oneOf(t[0],{L"перейди",L"перейдите",L"переключись",L"переключитесь",L"переключи",L"выбери",L"switch",L"go",L"select"})){
        auto rest=t;rest.erase(rest.begin());if(auto n=indexedTab(std::move(rest)))return result(K::switchTab,*n);
    }
    if(phrase(all,{L"добавь в закладки",L"добавь страницу в закладки",L"добавь текущую страницу в закладки",L"добавь эту страницу в закладки",L"сохрани страницу в закладки",L"сохрани текущую страницу в закладки",L"сохрани в закладки",
                   L"bookmark this page",L"bookmark current page",L"bookmark the current page",L"add bookmark",L"add current page to bookmarks",L"add this page to bookmarks"}))return result(K::bookmarkAdd);
    if(phrase(all,{L"убери из закладок",L"убери страницу из закладок",L"убери текущую страницу из закладок",L"удали текущую закладку",L"удали страницу из закладок",L"удали эту страницу из закладок",
                   L"remove bookmark",L"remove current bookmark",L"remove this bookmark",L"remove this page from bookmarks",L"remove current page from bookmarks",L"unbookmark this page"}))return result(K::bookmarkRemove);
    // Browser panel targets must match exactly, not "settings of site X".
    auto panel=t;
    if(oneOf(panel[0],{L"открой",L"откройте",L"открыть",L"покажи",L"покажите",L"показать",L"open",L"show"}))panel.erase(panel.begin());
    if(!panel.empty()&&panel[0]==L"the")panel.erase(panel.begin());
    auto p=join(panel);
    if(phrase(p,{L"закладки",L"закладки браузера",L"bookmarks",L"browser bookmarks"}))return result(K::showBookmarks);
    if(phrase(p,{L"история",L"историю",L"история браузера",L"историю браузера",L"историю посещений",L"history",L"browser history",L"browsing history"}))return result(K::showHistory);
    if(phrase(p,{L"загрузки",L"загрузки браузера",L"downloads",L"browser downloads"}))return result(K::showDownloads);
    if(phrase(p,{L"настройки",L"настройки браузера",L"настройки ferari",L"settings",L"browser settings",L"ferari settings"}))return result(K::showSettings);
    if(phrase(all,{L"увеличь масштаб",L"увеличить масштаб",L"приблизь страницу",L"zoom in",L"zoom page in"}))return result(K::zoomIn);
    if(phrase(all,{L"уменьши масштаб",L"уменьшить масштаб",L"отдали страницу",L"zoom out",L"zoom page out"}))return result(K::zoomOut);
    if(phrase(all,{L"сбрось масштаб",L"сбросить масштаб",L"верни масштаб",L"верни обычный масштаб",L"обычный масштаб",L"reset zoom",L"reset page zoom",L"restore default zoom"}))return result(K::zoomReset);
    // Normalize explicit setters to [parameter, value]. Optional syntax
    // markers may be removed only at their grammar position, never globally.
    auto spec=t;
    if(setVerb(spec[0])||oneOf(spec[0],{L"увеличь",L"уменьши",L"increase",L"decrease"}))spec.erase(spec.begin());
    if(!spec.empty()&&spec[0]==L"to"&&t[0]==L"switch")spec.erase(spec.begin());
    if(!spec.empty()&&spec[0]==L"the")spec.erase(spec.begin());
    if(setVerb(t[0]))correctNumericSettingName(spec);
    if(!spec.empty()&&spec[0]==L"страницы")return {};
    auto valueAfter=[&](const Tokens& tokens,std::initializer_list<SV> prefix)->std::optional<Tokens>{
        if(!starts(tokens,prefix))return {};
        Tokens value(tokens.begin()+prefix.size(),tokens.end());
        if(!value.empty()&&oneOf(value[0],{L"на",L"до",L"to"}))value.erase(value.begin());
        return value.empty()?std::nullopt:std::optional<Tokens>{value};
    };
    // Numeric zoom/transparency apply only to exact in-range values.
    for(const auto& prefix:{Tokens{L"масштаб",L"страницы"},Tokens{L"масштаб"},Tokens{L"page",L"zoom"},Tokens{L"zoom"}}){
        if(spec.size()<=prefix.size()||!std::equal(prefix.begin(),prefix.end(),spec.begin()))continue;
        Tokens val(spec.begin()+prefix.size(),spec.end());
        // "Увеличь масштаб на 10%" is a relative delta, not an exact target.
        if(!val.empty()&&val[0]==L"на"&&oneOf(t[0],{L"увеличь",L"уменьши",L"increase",L"decrease"}))return {};
        if(!val.empty()&&oneOf(val[0],{L"на",L"до",L"to"}))val.erase(val.begin());
        if(auto n=numberAtEnd(std::move(val),25,500,true))return result(K::zoomSet,*n);
        return {};
    }
    if(auto val=valueAfter(spec,{L"прозрачность"})){if(auto n=numberAtEnd(*val,0,100,true))return result(K::setTransparency,*n);return {};}
    if(auto val=valueAfter(spec,{L"transparency"})){if(auto n=numberAtEnd(*val,0,100,true))return result(K::setTransparency,*n);return {};}
    auto suffixValue=[&](const Tokens& tokens,std::initializer_list<SV> suffix)->std::optional<Str>{
        if(tokens.size()<=suffix.size())return {};
        if(!std::equal(suffix.begin(),suffix.end(),tokens.end()-suffix.size()))return {};
        return join(tokens,0,tokens.size()-suffix.size());
    };
    for(auto prefix:{L"тема",L"тему",L"theme",L"appearance"}){
        if(auto val=valueAfter(spec,{prefix})){if(auto n=themeValue(join(*val)))return result(K::setTheme,*n);return {};}
    }
    for(auto suffix:{L"тема",L"тему",L"theme",L"mode",L"режим"}){
        if(auto val=suffixValue(spec,{suffix})){if(auto n=themeValue(*val))return result(K::setTheme,*n);}
    }
    for(auto prefix:{L"материал",L"material"}){
        if(auto val=valueAfter(spec,{prefix})){if(auto n=materialValue(join(*val)))return result(K::setMaterial,*n);return {};}
    }
    if(auto val=suffixValue(spec,{L"material"})){if(auto n=materialValue(*val))return result(K::setMaterial,*n);}
    for(const auto& prefix:{Tokens{L"поисковая",L"система"},Tokens{L"поисковую",L"систему"},Tokens{L"поисковик"},Tokens{L"поиск"},Tokens{L"search",L"engine"},Tokens{L"default",L"search",L"engine"}}){
        if(spec.size()<=prefix.size()||!std::equal(prefix.begin(),prefix.end(),spec.begin()))continue;
        Tokens val(spec.begin()+prefix.size(),spec.end());
        if(!val.empty()&&oneOf(val[0],{L"на",L"to"}))val.erase(val.begin());
        if(auto n=searchValue(join(val)))return result(K::setSearchEngine,*n);
        return {};
    }
    for(auto suffix:{L"поисковиком",L"поиском"}){
        if(auto val=suffixValue(spec,{suffix})){if(auto n=searchValue(*val))return result(K::setSearchEngine,*n);}
    }
    for(const auto& prefix:{Tokens{L"размер",L"панели"},Tokens{L"панель"},Tokens{L"toolbar",L"size"},Tokens{L"toolbar"}}){
        if(spec.size()<=prefix.size()||!std::equal(prefix.begin(),prefix.end(),spec.begin()))continue;
        Tokens val(spec.begin()+prefix.size(),spec.end());
        if(!val.empty()&&oneOf(val[0],{L"на",L"до",L"to"}))val.erase(val.begin());
        if(auto n=toolbarValue(join(val)))return result(K::setToolbarSize,*n);
        return {};
    }
    if(auto val=suffixValue(spec,{L"размер",L"панели"})){if(auto n=toolbarValue(*val))return result(K::setToolbarSize,*n);}
    if(auto val=suffixValue(spec,{L"toolbar"})){if(auto n=toolbarValue(*val))return result(K::setToolbarSize,*n);}
    // Native desired-state settings, never toggle based on previous wording.
    auto toggles=t;
    SV verb=t[0];
    if(starts(t,{L"turn",L"on"})||starts(t,{L"turn",L"off"})){
        verb=t[1]==L"on"?L"turn on":L"turn off";toggles.erase(toggles.begin(),toggles.begin()+2);
    }else toggles.erase(toggles.begin());
    const bool on=toggleOn(verb),off=toggleOff(verb);
    if(on||off){
        auto target=join(toggles);
        if(phrase(target,{L"уменьшение движения",L"снижение движения",L"режим снижения движения",L"reduce motion",L"reduced motion"}))return result(K::setReducedMotion,on?1:0);
        if(phrase(target,{L"анимации",L"анимации браузера",L"animations",L"browser animations"}))return result(K::setReducedMotion,on?0:1);
        if(phrase(target,{L"восстановление вкладок",L"возврат вкладок",L"восстановление вкладок при запуске",L"restore tabs",L"tab restoration",L"session restore"}))return result(K::setRestore,on?1:0);
    }
    return {};
}

std::optional<int> parseNumericSettingFollowup(const Str& request){
    auto normalized=normalize(request);if(!normalized)return {};
    auto t=std::move(*normalized);
    bool explicitFollowup=false;
    if(starts(t,{L"а",L"теперь"})){t.erase(t.begin(),t.begin()+2);explicitFollowup=true;}
    else if(!t.empty()&&oneOf(t[0],{L"теперь",L"now"})){t.erase(t.begin());explicitFollowup=true;}
    if(!t.empty()&&(setVerb(t[0])||oneOf(t[0],{L"увеличь",L"уменьши",L"increase",L"decrease"}))){
        const bool relative=oneOf(t[0],{L"увеличь",L"уменьши",L"increase",L"decrease"});
        t.erase(t.begin());explicitFollowup=true;
        if(!t.empty()&&oneOf(t.front(),{L"it",L"его",L"ее"}))t.erase(t.begin());
        // A relative amount is not an absolute target; never guess it.
        if(relative&&(t.empty()||!oneOf(t.front(),{L"до",L"to"})))return {};
    }
    if(!t.empty()&&oneOf(t[0],{L"на",L"до",L"to"})){t.erase(t.begin());explicitFollowup=true;}
    if(!explicitFollowup)return {};
    return numberAtEnd(std::move(t),0,9999,true);
}
std::optional<BrowserCommandKind> numericSettingSubject(K k){
    if(k==K::queryToolbarSize||k==K::setToolbarSize)return K::setToolbarSize;
    if(k==K::queryTransparency||k==K::setTransparency)return K::setTransparency;
    if(k==K::zoomSet||k==K::zoomIn||k==K::zoomOut||k==K::zoomReset||k==K::queryZoom)return K::zoomSet;
    return {};
}
bool validNumericSetting(K k,int value){
    if(k==K::setTransparency)return value>=0&&value<=100;
    if(k==K::zoomSet)return value>=25&&value<=500;
    return k==K::setToolbarSize&&(value==40||value==44||value==48);
}

namespace {
// A conjunction is a task boundary only if the following clause begins
// with a direct operation. Preserve ordinary names and search terms.
bool imperativeStart(Str text){
    text=lower(trim(text));std::replace(text.begin(),text.end(),L'ё',L'е');
    for(auto prefix:{L"пожалуйста, ",L"пожалуйста ",L"можешь ",L"можете ",L"please, ",L"please ",L"can you ",L"could you "})
        if(text.starts_with(prefix)){text=trim(text.substr(std::wstring_view(prefix).size()));break;}
    auto end=text.find_first_of(L" \t\r\n");auto verb=text.substr(0,end);
    return oneOf(verb,{
        L"открой",L"открыть",L"откройте",L"перейди",L"перейдите",L"перейти",
        L"найди",L"найти",L"найдите",L"поищи",L"покажи",L"покажите",L"прочитай",L"прочитать",L"расскажи",L"объясни",L"изучи",L"проверь",L"сравни",L"посмотри",
        L"создай",L"создать",L"закрой",L"закрыть",L"закройте",L"переключись",L"переключи",L"выбери",L"восстанови",L"верни",L"дублируй",L"посчитай",L"скажи",
        L"установи",L"установить",L"установите",L"поставь",L"поставьте",L"задай",L"сделай",L"измени",L"поменяй",L"включи",L"выключи",L"отключи",L"сбрось",L"увеличь",L"уменьши",
        L"добавь",L"сохрани",L"убери",L"удали",L"очисти",L"сними",L"отмени",L"подпишись",L"лайкни",L"дизлайкни",L"приостанови",L"продолжи",L"воспроизведи",L"запусти",
        L"напиши",L"отправь",L"опубликуй",L"купи",L"оплати",L"скачай",L"зарегистрируй",L"подтверди",L"не",
        L"open",L"visit",L"go",L"find",L"search",L"show",L"read",L"summarize",L"explain",L"compare",L"inspect",
        L"create",L"close",L"switch",L"select",L"choose",L"reopen",L"restore",L"duplicate",L"list",L"count",L"set",L"change",L"use",L"enable",L"disable",L"turn",L"reset",L"zoom",L"increase",L"decrease",
        L"bookmark",L"add",L"remove",L"save",L"delete",L"clear",L"undo",L"subscribe",L"unsubscribe",L"like",L"unlike",L"dislike",L"play",L"pause",L"resume",L"write",L"send",L"publish",L"buy",L"pay",L"download",L"upload",L"register",L"confirm",L"don't",L"never"});
}
struct TaskScan {std::vector<Str> clauses;bool compound=false,invalid=false;};
TaskScan scanTasks(const Str& request){
    TaskScan r;
    if(request.empty()||request.size()>4096)return r;
    const auto low=lower(request);
    size_t at=0;wchar_t quote=0;int nesting=0;
    for(size_t i=0;i<request.size();){
        const auto ch=request[i];
        if(quote){
            if(ch==quote&&(i==0||request[i-1]!=L'\\'))quote=0;
            ++i;continue;
        }
        if(ch==L'"'||ch==L'«'||ch==L'“'||ch==L'‘'||ch==L'`'||(ch==L'\''&&(i==0||!wordChar(low[i-1])))){
            quote=ch==L'«'?L'»':ch==L'“'?L'”':ch==L'‘'?L'’':ch;
            ++i;continue;
        }
        if(ch==L'('||ch==L'['||ch==L'{'){++nesting;++i;continue;}
        if(ch==L')'||ch==L']'||ch==L'}'){if(nesting>0)--nesting;++i;continue;}
        if(nesting){++i;continue;}
        // Web addresses can contain semicolon and other punctuation.
        // Consume the complete no-whitespace literal, never split inside it.
        if((i==0||!wordChar(low[i-1]))&&(low.compare(i,8,L"https://")==0||low.compare(i,7,L"http://")==0)){
            while(i<request.size()&&request[i]!=L' '&&request[i]!=L'\t'&&request[i]!=L'\r'&&request[i]!=L'\n')++i;
            continue;
        }
        size_t boundary=0;
        for(SV delim:{L", и затем ",L", а затем ",L", а потом ",L", после этого ",L", and then ",L" и затем ",L" а затем ",L" и потом ",L" а потом ",L" после этого ",L" and then ",L", затем ",L", потом ",L", then ",L", and ",L", и ",L" затем ",L" потом ",L" then ",L";",L"\r\n",L"\n",L" и ",L" and ",L", ",L". "}){
            if(delim.size()<=boundary||!SV(low).substr(i).starts_with(delim))continue;
            if(delim==L";"||delim==L"\r\n"||delim==L"\n"||imperativeStart(request.substr(i+delim.size())))boundary=delim.size();
        }
        if(!boundary){++i;continue;}
        auto clause=trim(request.substr(at,i-at));
        // A saved title is a literal, even when it contains the name of a
        // command. Only a semicolon may separate bookmark title and task.
        if(auto literal=parseBrowserCommand(clause);literal&&
            (literal->kind==K::openBookmark||(literal->kind==K::switchNamedTab&&clause.find_first_of(L"\"«“")==Str::npos))&&
            ch!=L';'&&ch!=L'\r'&&ch!=L'\n'){++i;continue;}
        r.compound=true;
        if(clause.empty()){r.invalid=true;return r;}
        r.clauses.push_back(std::move(clause));i+=boundary;at=i;
    }
    if(!r.compound)return r;
    auto last=trim(request.substr(at));
    if(last.empty()||quote||nesting){r.invalid=true;return r;}
    r.clauses.push_back(std::move(last));
    return r;
}
bool recognizedClause(const Config& config,const Str& text){
    if(auto command=parseBrowserCommand(text)){
        if(command->kind!=K::newTabUrl)return true;
        return actionDecision({L"new_tab",command->text,0},{},L"",text,false,false,&config)==Decision::allow;
    }
    if(localSemanticCommand(text)||youtubeInteractionCommand(text)||youtubeInteractionFollowupCommand(text))return true;
    if(!imperativeStart(text))return false;
    if(auto query=namedNavigationQuery(text))return true;
    // Native exact user URL or a known owner alias, never a guessed URL.
    if(auto native=userNavigation(config,text);native&&native->type==L"open"){
        return actionDecision(*native,{},L"",text,false,false,&config)==Decision::allow;
    }
    auto words=normalize(text);
    // Read-only explicit search. The query is entirely owner-supplied; the
    // same local action policy rejects credentials and unrelated subjects.
    const auto low=lower(trim(text));
    for(SV verb:{L"найди ",L"найти ",L"поищи ",L"search for ",L"search ",L"find "})if(low.starts_with(verb)){
        auto query=trim(text.substr(verb.size()));
        if(!query.empty()&&actionDecision({L"search",query,0},{},L"",text,false,false,&config)==Decision::allow)return true;
        return false;
    }
    if(!words||words->empty())return false;
    const auto& t=*words;
    static const std::vector<Str> forbidden={
        L"не",L"not",L"never",L"если",L"if",L"и",L"and",L"или",L"or",L"потом",L"then",L"затем",
        L"отправь",L"send",L"опубликуй",L"publish",L"удали",L"delete",L"введи",L"enter",L"пароль",L"password",
        L"оплати",L"pay",L"купи",L"buy",L"скачай",L"download",L"подпишись",L"subscribe",L"like",L"лайкни"};
    for(size_t i=1;i<t.size();++i)if(std::find(forbidden.begin(),forbidden.end(),t[i])!=forbidden.end())return false;
    // Explicit context-relative navigation/read. Actual tab and page
    // eligibility are re-evaluated on execution, after prior tasks complete.
    const bool readOnly=oneOf(t[0],{L"открой",L"открыть",L"перейди",L"покажи",L"прочитай",L"прочитать",L"расскажи",L"объясни",L"изучи",
        L"open",L"go",L"show",L"read",L"summarize",L"explain",L"inspect"});
    if(readOnly&&pageRelativeIntent(text))return true;
    return false;
}
}
std::vector<BrowserCommand> parseBrowserCommandSequence(const Str& request){
    if(auto single=parseBrowserCommand(request))return {*single};
    auto scanned=scanTasks(request);if(!scanned.compound||scanned.invalid)return {};
    std::vector<BrowserCommand> commands;
    for(const auto& clause:scanned.clauses){
        auto parsed=parseBrowserCommand(clause);if(!parsed)return {};
        if(commands.size()<6)commands.push_back(std::move(*parsed));
    }
    return commands;
}
bool includesLocalBrowserClause(const Str& request){
    auto local=[](const Str& t){return parseBrowserCommand(t).has_value()||parseNumericSettingFollowup(t).has_value()||
        localSemanticCommand(t).has_value()||youtubeInteractionCommand(t).has_value()||youtubeInteractionFollowupCommand(t).has_value();};
    if(local(request))return true;
    auto scanned=scanTasks(request);
    return std::any_of(scanned.clauses.begin(),scanned.clauses.end(),local);
}
std::vector<Str> splitBrowserTasks(const Config& config,const Str& request,BrowserTaskSplitStatus* status){
    auto report=[&](BrowserTaskSplitStatus value){if(status)*status=value;};
    report(BrowserTaskSplitStatus::single);
    if(parseBrowserCommand(request))return {};
    auto scanned=scanTasks(request);
    if(!scanned.compound)return {};
    // An ordinary conversational message can have conjunctions or semicolons.
    // Only start a batch when its first clause is an explicit owner command.
    if(!scanned.clauses.empty()&&!imperativeStart(scanned.clauses.front())&&!parseBrowserCommand(scanned.clauses.front()))return {};
    if(scanned.invalid||scanned.clauses.size()<2){report(BrowserTaskSplitStatus::invalid);return {};}
    std::optional<K> recentNumeric;
    for(const auto& clause:scanned.clauses){
        if(auto value=parseNumericSettingFollowup(clause)){
            // This is only preflight. At execution, the selected tab and
            // read-back value must still match the completed preceding step.
            if(recentNumeric&&validNumericSetting(*recentNumeric,*value))continue;
            report(BrowserTaskSplitStatus::invalid);return {};
        }
        if(!recognizedClause(config,clause)){report(BrowserTaskSplitStatus::invalid);return {};}
        auto native=parseBrowserCommand(clause);
        recentNumeric=native?numericSettingSubject(native->kind):std::nullopt;
    }
    if(scanned.clauses.size()>5){
        report(BrowserTaskSplitStatus::tooMany);scanned.clauses.resize(6);
    }else report(BrowserTaskSplitStatus::ready);
    return scanned.clauses;
}

} // namespace glass::helly
