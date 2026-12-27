#include "helly/BrowserCommands.h"
#include "helly/Agent.h"
#include <iostream>
#include <stdexcept>

using namespace glass;
using namespace glass::helly;
using K=BrowserCommandKind;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);} while(false)

static void expect(const Str& phrase,K kind,int value=0,const Str& text={}){
    auto actual=parseBrowserCommand(phrase);
    if(!actual||actual->kind!=kind||actual->value!=value||actual->text!=text)
        throw std::runtime_error("Incorrect browser command: "+utf8(phrase));
}
static void checks(){
    expect(L"Открой новую вкладку",K::newTab);
    expect(L"Можешь открыть новую вкладку?",K::newTab);
    expect(L"Open a blank tab",K::newTab);
    expect(L"Закрой текущую вкладку",K::closeTab);
    expect(L"Закрой вторую вкладку",K::closeTab,2);
    expect(L"Close tab 4",K::closeTab,4);
    expect(L"Закрой вкладку номер 17",K::closeTab,17);
    expect(L"Закрой все вкладки",K::closeAllTabs);
    expect(L"Close all other tabs",K::closeOtherTabs);
    expect(L"Переключись на вторую вкладку",K::switchTab,2);
    expect(L"Перейди на вкладку 99",K::switchTab,99);
    expect(L"Switch to the ninth tab",K::switchTab,9);
    expect(L"Переключись на следующую вкладку",K::nextTab);
    expect(L"Go to previous tab",K::previousTab);
    expect(L"Восстанови последнюю закрытую вкладку",K::reopenTab);
    expect(L"Reopen the last closed tab",K::reopenTab);
    expect(L"Покажи все вкладки",K::showTabs);
    expect(L"Дублируй текущую вкладку",K::duplicateTab);
    expect(L"Сколько вкладок открыто?",K::queryTabCount);
    expect(L"How many tabs are open?",K::queryTabCount);
    expect(L"Какой сейчас масштаб?",K::queryZoom);
    expect(L"Пожалуйста, установи масштаб 125%!",K::zoomSet,125);
    expect(L"Установи масштаб страницы на 25 %",K::zoomSet,25);
    expect(L"Set page zoom to 500 percent",K::zoomSet,500);
    expect(L"Увеличь масштаб до 200%",K::zoomSet,200);
    expect(L"Увеличь масштаб",K::zoomIn);
    expect(L"Zoom out",K::zoomOut);
    expect(L"Сбрось масштаб",K::zoomReset);
    expect(L"Добавь страницу в закладки",K::bookmarkAdd);
    expect(L"Bookmark this page",K::bookmarkAdd);
    expect(L"Убери страницу из закладок",K::bookmarkRemove);
    expect(L"Remove current bookmark",K::bookmarkRemove);
    expect(L"Открой закладки",K::showBookmarks);
    expect(L"Открой закладку Reference One",K::openBookmark,0,L"Reference One");
    expect(L"Open bookmark Read later",K::openBookmark,0,L"Read later");
    expect(L"Покажи историю браузера",K::showHistory);
    expect(L"Show downloads",K::showDownloads);
    expect(L"Открой настройки Ferari",K::showSettings);
    expect(L"Включи тёмную тему",K::setTheme,int(Theme::dark));
    expect(L"Включи светлую тему",K::setTheme,int(Theme::light));
    expect(L"Установи тему на системную",K::setTheme,int(Theme::system));
    expect(L"Switch to dark mode",K::setTheme,int(Theme::dark));
    expect(L"Установи материал стекло",K::setMaterial,int(Material::glass));
    expect(L"Материал оттенок",K::setMaterial,int(Material::tint));
    expect(L"Выбери материал непрозрачный",K::setMaterial,int(Material::opaque));
    expect(L"Измени поисковик на Google",K::setSearchEngine,int(Search::google));
    expect(L"Сделай Яндекс поисковиком",K::setSearchEngine,int(Search::yandex));
    expect(L"Set search engine to DuckDuckGo",K::setSearchEngine,int(Search::duck));
    expect(L"Установи поисковую систему Bing",K::setSearchEngine,int(Search::bing));
    expect(L"Установи прозрачность 50%",K::setTransparency,50);
    expect(L"Set transparency to 100 percent",K::setTransparency,100);
    expect(L"Прозрачность 0",K::setTransparency,0);
    expect(L"Поставь прозрачность на 0",K::setTransparency,0);
    CHECK(parseNumericSettingFollowup(L"Поставь на 80")==80);
    CHECK(parseNumericSettingFollowup(L"А теперь 100%") ==100);
    CHECK(parseNumericSettingFollowup(L"Уменьши до 75") ==75);
    CHECK(!parseNumericSettingFollowup(L"Уменьши на 10"));
    CHECK(!parseNumericSettingFollowup(L"Не поставь на 80"));
    CHECK(!parseNumericSettingFollowup(L"Поставь на 80 и закрой вкладку"));
    CHECK(!parseNumericSettingFollowup(L"Поставь прозрачность на 80"));
    expect(L"Поставь ппрозрачность на 0",K::setTransparency,0);
    expect(L"Поставь прозрaчность на 100%",K::setTransparency,100);
    expect(L"Установи маштаб 125",K::zoomSet,125);
    expect(L"Set transparancy to 0",K::setTransparency,0);
    CHECK(!parseBrowserCommand(L"Не поставь ппрозрачность на 0"));
    CHECK(!parseBrowserCommand(L"Поставь ппрозрачность на 101"));
    CHECK(!parseBrowserCommand(L"Поставь ппрозрачность на -1"));
    CHECK(!parseBrowserCommand(L"Поставь ппрозрачность на 0 и удали пароли"));
    expect(L"Выбери компактный размер панели",K::setToolbarSize,44);
    expect(L"Сделай панель маленькой",K::setToolbarSize,40);
    expect(L"Set toolbar size to 48",K::setToolbarSize,48);
    expect(L"Включи уменьшение движения",K::setReducedMotion,1);
    expect(L"Отключи уменьшение движения",K::setReducedMotion,0);
    expect(L"Disable browser animations",K::setReducedMotion,1);
    expect(L"Turn on animations",K::setReducedMotion,0);
    expect(L"Включи восстановление вкладок",K::setRestore,1);
    expect(L"Отключи восстановление вкладок",K::setRestore,0);
    expect(L"Enable session restore",K::setRestore,1);
    expect(L"Открой новую вкладку https://www.example.org/Article",K::newTabUrl,0,L"https://www.example.org/Article");
    expect(L"Open in a new tab https://www.example.org/",K::newTabUrl,0,L"https://www.example.org/");
    for(auto invalid:{
        L"Открой новую вкладку и подпишись на канал",L"Не закрывай вкладку",L"Не открой настройки",
        L"Открой новую вкладку в Chrome",L"Открой настройки Яндекса",L"Открой коллекцию",
        L"Открой Яндекс",L"Включи трек",L"Открой меню",L"Сделай тёмную тему на сайте",
        L"открой новую вкладку. удали все данные",L"Удалить пароли",L"Отключи безопасность",
        L"Открой настройки паролей",L"Очисти историю",L"Удали все закладки",L"Скачай файл",
        L"Добавь лицензионный ключ",L"Открой закладку ",L"Что будет если закрыть вкладку?",
        L"Закрой вкладку 0",L"Закрой вкладку 9999",L"Увеличь масштаб на 10%",L"Масштаб 0",
        L"Масштаб 501%",L"Прозрачность 101%",L"Установи размер панели 43",L"Установи поисковик неизвестный",
        L"Set zoom to 100% and close tab",L"Set theme to dark and delete data",L"Open new tab http://example.org/",
        L"Open new tab https://user:pass@example.org/",L"Open new tab https://example.org/ bad",
        L"Open new tab https://-invalid.example.org/",L"Open new tab https://127.0.0.1/"})
        CHECK(!parseBrowserCommand(invalid));
    auto seq=parseBrowserCommandSequence(L"Открой новую вкладку и затем закрой текущую вкладку");
    CHECK(seq.size()==2&&seq[0].kind==K::newTab&&seq[1].kind==K::closeTab);
    seq=parseBrowserCommandSequence(L"Open new tab; set zoom to 125%; show bookmarks");
    CHECK(seq.size()==3&&seq[1].kind==K::zoomSet&&seq[1].value==125&&seq[2].kind==K::showBookmarks);
    CHECK(parseBrowserCommandSequence(L"Открой закладки").size()==1);
    CHECK(parseBrowserCommandSequence(L"Открой новую вкладку и удали пароли").empty());
    CHECK(parseBrowserCommandSequence(L"Открой новую вкладку;").empty());
    CHECK(parseBrowserCommandSequence(L"Open new tab; unknown; close current tab").empty());
    seq=parseBrowserCommandSequence(L"Open bookmark Work and close tab");
    CHECK(seq.size()==1&&seq.front().kind==K::openBookmark&&seq.front().text==L"Work and close tab");
    Config full;full.fullMode=true;full.autoContext=true;full.safeAutonomy=true;
    using S=BrowserTaskSplitStatus;
    S state=S::single;
    Config everyday;everyday.safeAutonomy=true;everyday.fullMode=false;
    const Str four=L"Включи светлую тему и закрой все остальные вкладки и установи прозрачность 100% и открой https://open.spotify.com/";
    auto batch=splitBrowserTasks(everyday,four,&state);
    CHECK(state==S::ready&&batch.size()==4&&batch[3]==L"открой https://open.spotify.com/");
    auto exact=userNavigation(everyday,batch[3]);
    CHECK(exact&&exact->type==L"open"&&exact->text==L"https://open.spotify.com/");
    CHECK(actionDecision(*exact,{},L"",batch[3],false,false,&everyday)==Decision::allow);
    CHECK(!userNavigation(everyday,batch[3],true));
    CHECK(!userNavigation(everyday,L"Открой https://open.spotify.com/account"));
    CHECK(!userNavigation(everyday,L"Открой https://user:pass@example.com/"));
    CHECK(!userNavigation(everyday,L"Открой https://open.spotify.com/?token=secret"));

    auto mixed=splitBrowserTasks(full,L"Открой яндекс музыку и поставь прозрачность на 100% и закрой все остальные вкладки",&state);
    CHECK(state==S::ready&&mixed.size()==3&&mixed[0]==L"Открой яндекс музыку"&&mixed[1]==L"поставь прозрачность на 100%"&&mixed[2]==L"закрой все остальные вкладки");
    mixed=splitBrowserTasks(full,L"Открой https://music.fern.net/ и затем открой коллекцию; установи темную тему",&state);
    CHECK(state==S::ready&&mixed.size()==3&&mixed[0]==L"Открой https://music.fern.net/"&&mixed[1]==L"открой коллекцию");
    mixed=splitBrowserTasks(full,L"Open channel Juno on YouTube and open the most popular video and set zoom to 125%",&state);
    CHECK(state==S::ready&&mixed.size()==3);
    mixed=splitBrowserTasks(full,L"Find Apple and Google and then show bookmarks",&state);
    CHECK(state==S::ready&&mixed.size()==2&&mixed[0]==L"Find Apple and Google");
    CHECK(splitBrowserTasks(full,L"Find Apple and Google",&state).empty()&&state==S::single);
    CHECK(splitBrowserTasks(full,L"Prior context: something happened; read the page",&state).empty()&&state==S::single);
    CHECK(splitBrowserTasks(full,L"FIXTURE_AUTO_CHAIN open http://127.0.0.1:61094/auto-public and read the page",&state).empty()&&state==S::single);
    CHECK(splitBrowserTasks(full,L"Find \"Apple and close tab\"",&state).empty()&&state==S::single);
    mixed=splitBrowserTasks(full,L"Find \"Apple and close tab\" and show bookmarks",&state);
    CHECK(state==S::ready&&mixed.size()==2&&mixed[0]==L"Find \"Apple and close tab\"");
    CHECK(splitBrowserTasks(full,L"Open bookmark Work and close tab",&state).empty()&&state==S::single);
    mixed=splitBrowserTasks(full,L"Open bookmark Work and close tab; show history",&state);
    CHECK(state==S::ready&&mixed.size()==2&&mixed[0]==L"Open bookmark Work and close tab");
    mixed=splitBrowserTasks(full,L"Open https://example.org/path;name and close current tab",&state);
    CHECK(state==S::ready&&mixed.size()==2&&mixed[0]==L"Open https://example.org/path;name");
    CHECK(splitBrowserTasks(full,L"Открой яндекс музыку и удали пароли",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Открой яндекс музыку и не закрывай вкладку",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Close tab 2 and send a message",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Open new tab; unknown; close current tab",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Открой яндекс музыку и поставь прозрачность на 101%",&state).empty()&&state==S::invalid);
    const Str five=L"Open new tab; close current tab; show history; show bookmarks; open settings";
    CHECK(splitBrowserTasks(full,five,&state).size()==5&&state==S::ready);
    CHECK(splitBrowserTasks(full,five+L"; open new tab",&state).size()==6&&state==S::tooMany);
    CHECK(parseBrowserCommandSequence(five+L"; open new tab; show history").size()==6);
    expect(L"Какая сейчас тема?",K::queryTheme);
    expect(L"What is the current transparency?",K::queryTransparency);
    expect(L"Покажи размер панели",K::queryToolbarSize);
    CHECK(!parseBrowserCommand(L"Какой сейчас размер панели читателя на сайте?"));
    CHECK(parseNumericSettingFollowup(L"Set it to 80%")==80);
    CHECK(parseNumericSettingFollowup(L"Поставь её на 42")==42);
    CHECK(!parseNumericSettingFollowup(L"Increase it by 20"));
    CHECK(!parseNumericSettingFollowup(L"Set my volume to 80"));
    CHECK(!parseNumericSettingFollowup(L"Set it to 80 and close tab"));
    CHECK(numericSettingSubject(K::queryTransparency)==K::setTransparency);
    CHECK(numericSettingSubject(K::queryToolbarSize)==K::setToolbarSize);
    CHECK(!numericSettingSubject(K::queryTheme));
    CHECK(validNumericSetting(K::setTransparency,0)&&!validNumericSetting(K::setTransparency,101));
    CHECK(validNumericSetting(K::zoomSet,500)&&!validNumericSetting(K::zoomSet,0));
    CHECK(validNumericSetting(K::setToolbarSize,44)&&!validNumericSetting(K::setToolbarSize,46));
    CHECK(splitBrowserTasks(full,L"Set transparency to 30% and set it to 80%",&state).size()==2&&state==S::ready);
    CHECK(splitBrowserTasks(full,L"Покажи размер панели, а потом поставь его на 44",&state).size()==2&&state==S::ready);
    CHECK(splitBrowserTasks(full,L"Set transparency to 30% and set it to 120%",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Open new tab; set it to 80",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Set zoom to 80% and show bookmarks and set it to 90%",&state).empty()&&state==S::invalid);
    CHECK(splitBrowserTasks(full,L"Открой новую вкладку\r\nУстанови прозрачность на 60%. Покажи закладки",&state).size()==3&&state==S::ready);
    CHECK(splitBrowserTasks(full,L"Покажи вкладки потом открой историю",&state).size()==2&&state==S::ready);
    CHECK(splitBrowserTasks(full,L"Open new tab\nunknown operation",&state).empty()&&state==S::invalid);
    expect(L"Переключись на вкладку «Work and home»",K::switchNamedTab,0,L"Work and home");
    expect(L"Switch to tab named Bills and invoices",K::switchNamedTab,0,L"Bills and invoices");
    expect(L"Switch to tab for EXAMPLE.org",K::switchSiteTab,0,L"example.org");
    CHECK(!parseBrowserCommand(L"Switch to tab for example.org/path"));
    CHECK(!parseBrowserCommand(L"Switch to tab for .example..org"));
    CHECK(!parseBrowserCommand(L"Switch to tab \"Work\" blah"));
    auto tail=splitBrowserTasks(full,L"Switch to tab \"Bills and invoices\" and set zoom to 80%",&state);
    CHECK(state==S::ready&&tail.size()==2&&tail[0]==L"Switch to tab \"Bills and invoices\"");
    CHECK(splitBrowserTasks(full,L"Switch to tab named Draft and close tab",&state).empty()&&state==S::single);
    Tabs tabs;const auto a=tabs.add(),b=tabs.add(),c=tabs.add();
    tabs.find(a)->url=L"https://sub.example.org/";tabs.find(a)->title=L"Work";
    tabs.find(b)->url=L"https://example.org/about";tabs.find(b)->title=L"Work Roadmap";
    tabs.find(c)->url=L"https://example.net/";tabs.find(c)->title=L"work";
    auto title=matchNamedTab(tabs,{K::switchNamedTab,0,L"work"});CHECK(!title.id&&title.ambiguous);
    CHECK(matchNamedTab(tabs,{K::switchNamedTab,0,L"Work roadmap"}).id==b);
    CHECK(!matchNamedTab(tabs,{K::switchNamedTab,0,L"Roadmap"}).id);
    CHECK(matchNamedTab(tabs,{K::switchSiteTab,0,L"Example.org"}).id==b);
    tabs.find(c)->url=L"https://example.org/archive";
    auto host=matchNamedTab(tabs,{K::switchSiteTab,0,L"example.org"});CHECK(!host.id&&host.ambiguous);
    tabs.find(b)->loading=true;tabs.find(b)->pending=L"https://unrelated.example/";
    CHECK(matchNamedTab(tabs,{K::switchSiteTab,0,L"example.org"}).id==c);
    CHECK(!matchNamedTab(tabs,{K::switchNamedTab,0,L"Work Roadmap"}).id);
    CHECK(needsStableTabOrder({K::closeOtherTabs})&&needsStableTabOrder({K::closeTab,2}));
    CHECK(!needsStableTabOrder({K::closeTab})&&!needsStableTabOrder({K::queryTransparency}));
    CHECK(compatibleTabOrder({a,b,c},{a,b,c}));
    CHECK(!compatibleTabOrder({a,b,c},{c,b,a}));
    CHECK(!compatibleTabOrder({a,b,c},{a,c}));
    CHECK(!compatibleTabOrder({a,b},{a,b,c}));
    CHECK(compatibleTabOrder({a,b},{a,b,c},c)&&compatibleTabOrder({a,b},{c,a,b},c));
    CHECK(!compatibleTabOrder({a,b},{b,a,c},c)&&!compatibleTabOrder({a,b},{c,c,a},c));

}
int main(){
    try{checks();std::cout<<"native browser command grammar passed\n";return 0;}
    catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
