#include "Browser.h"
#include "helly/BrowserCommands.h"
#include "helly/ResearchEvidence.h"
#include "helly/BrowserSettings.h"
#include "helly/PageScroll.h"
#include <commctrl.h>
#include <imm.h>
#include <oleacc.h>
#include <shobjidl.h>
#include <windowsx.h>
#include <cmath>
#include <utility>
namespace glass {
using namespace ui;
namespace {
enum HCommand { Launch=870,Dismiss,SettingsButton,ProviderRouter,ProviderOther,Reveal,SaveConfig,AttachPage,Send,Approve,Decline,Reset,ContinueTask,OpenChatGPT,CopyFailed,Advanced,AutoContext,AutoActions,ModeAPI,ModeMail,ModeGoogle,ImportGoogle,ConnectGoogle,FullMode,Dictate,LevelPicker,EraseKey,ReturnChat,KeyFirst,KeyLast=KeyFirst+helly::Config::profileCount-1,ReportResponse,PrivacyData };
constexpr int Endpoint=910,ModelField=911,Fallback=912,Secret=913,Composer=914,GoogleOwner=915;
constexpr int Idle=0,Thinking=1,Navigating=2,Success=3,Error=4;
#ifdef FERARI_PUBLIC_RELEASE_POLICY
constexpr bool publicReleasePolicy=true;
#else
constexpr bool publicReleasePolicy=false;
#endif
// Test probes are loopback-only and already enforce no external API traffic.
// The ordinary/temporary application cannot bypass consent using environment flags.
bool dataPolicy(const HellyPanel& p){return publicReleasePolicy&&!p.fixture();}
Str providerOrigin(const helly::Config& config){
 const auto url=parse(config.endpoint);
 return url?url->origin():L"неизвестный провайдер";
}
bool confirmDisclosure(HWND parent,const Str& message){
 return MessageBoxW(parent,message.c_str(),L"Хелли — доступ к данным",
  MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2|MB_SETFOREGROUND)==IDYES;
}
bool storedPermissionsCurrent(HellyPanel& p){
 if(!dataPolicy(p))return true;
 helly::Config stored;
 if(!stored.load(p.owner->app.profiles.base)||stored.transferScope()!=p.config.transferScope()||stored.activeProfile!=p.config.activeProfile||stored.key!=p.config.key)return false;
 const bool providerRevoked=p.config.providerDisclosureAccepted()&&!stored.providerDisclosureAccepted();
 const bool contextRevoked=p.config.contextDisclosureAccepted()&&!stored.contextDisclosureAccepted();
 if(providerRevoked||contextRevoked){
  if(providerRevoked)p.config.providerConsentScope.clear();
  if(contextRevoked){p.config.contextConsentScope.clear();p.config.autoContext=p.config.fullMode=false;}
  p.conversation.clear();p.context={};p.contextTabs.clear();p.contextTabEpochs.clear();p.manualConsentSerial=0;
  return false;
 }
 return true;
}
bool approveProvider(HellyPanel& p){
 if(!dataPolicy(p)||p.config.providerDisclosureAccepted())return true;
 if(p.config.mode!=helly::Mode::api)return false;
 const Str message=L"Провайдер: "+providerOrigin(p.config)+L".\n\n"
  L"При отправке Хелли передаст провайдеру ваш запрос и необходимые сообщения текущего чата. "
  L"API-ключ используется для авторизации у этого провайдера. Контекст страницы требует отдельного разрешения. "
  L"Провайдер обрабатывает данные по собственным правилам. Разрешение можно отозвать в разделе «Данные ИИ».\n\n"
  L"Разрешить передачу запросов этому провайдеру и выбранным моделям?";
 if(!confirmDisclosure(p.h,message)||!storedPermissionsCurrent(p))return false;
 auto next=p.config;next.providerConsentScope=next.transferScope();
 if(!next.providerDisclosureAccepted()||!next.save(p.owner->app.profiles.base))return false;
 p.config=std::move(next);return true;
}
bool approveContext(HellyPanel& p,bool automatic){
 if(!dataPolicy(p))return true;
 if(p.config.mode!=helly::Mode::api||!storedPermissionsCurrent(p))return false;
 if(automatic&&p.config.contextDisclosureAccepted())return true;
 const Str kind=automatic?L"Автоматический контекст для подходящих публичных страниц":L"Контекст только этой вкладки для следующего запроса";
 return confirmDisclosure(p.h,kind+L".\n\n"
  L"Провайдер "+providerOrigin(p.config)+L" может получить адрес источника, заголовок, отобранный текст, ссылки и названия доступных элементов страницы. "
  L"Не прикрепляйте конфиденциальные сведения. Закрытые страницы и поля с учётными данными не предназначены для передачи. "
  L"В настройках можно отключить автоконтекст и отозвать разрешение.\n\nРазрешить передачу контекста?")&&storedPermissionsCurrent(p);
}

#include "HellyControls.inl"
Color incoming(const Palette& p){return p.contrast?p.paper:p.dark?0x303034:0xf2f2f7;}
Color composerFace(const Palette& p){return p.contrast?p.paper:p.dark?0x28282a:0xfdfdfd;}
Color rim(const Palette& p){return p.contrast?p.ink:p.dark?0x434346:0xe0e0e4;}
Color pageFace(const Palette& p){return p.paper;}
// White small text requires a high contrast on both themes.
Color accentFill(const Palette& p){return p.contrast?p.accentFill():p.dark?0xd83b38:0xd63c38;}
Color keyFocusInk(const Palette& p){return p.focus;}
Color onPrimary(const Palette& p){return p.contrast?p.onAccent():0xffffffu;}
Color sendFill(const Palette& p,bool on){return on?accentFill(p):p.contrast?p.paper:p.dark?0x5e5e63:0xe5e5ea;}
SymbolPaint symbolInk(const Palette& p,bool enabled){
 return enabled?p.glassIcon():SymbolPaint{p.contrast?p.muted:p.dark?0xa2a2a7:0xbdbdc3};
}
void drawProvider(Canvas& c,FRect r,const Palette& p,const Str& provider,const Str& model,bool expanded,bool enabled){
 const float x=r.left+Compact::fieldPadding,y=midY(r),room=width(r)-Compact::fieldPadding-height(r);
 c.text(provider,box(x,y-17,room,18),14,enabled?p.glassInk():p.muted,550);
 c.text(model,box(x,y+1,room,16),11.8f,p.contrast||!p.dark?p.muted:0xdadadd,400);
 c.symbol(expanded?Icon::up:Icon::down,r.right-height(r)*.5f,y,symbolInk(p,enabled),15);
}
COLORREF native(Color c){return RGB((c>>16)&255,(c>>8)&255,c&255);}
Str readEdit(HWND h){int n=GetWindowTextLengthW(h);Str s(size_t(n)+1,L'\0');GetWindowTextW(h,s.data(),n+1);s.resize(n);return s;}
void setEdit(HWND h,const Str& s){SetWindowTextW(h,s.c_str());}
void cue(HWND h,const wchar_t*){SendMessageW(h,EM_SETCUEBANNER,FALSE,reinterpret_cast<LPARAM>(L""));}
bool ime(HWND h){auto i=ImmGetContext(h);if(!i)return false;bool v=ImmGetCompositionString(i,GCS_COMPSTR,nullptr,0)>0;ImmReleaseContext(h,i);return v;}
struct SelectGuard{bool& flag;explicit SelectGuard(bool& f):flag(f){flag=true;}~SelectGuard(){flag=false;}};
std::optional<int> verifiedNumericValue(Window& w,helly::BrowserCommandKind kind){
 using K=helly::BrowserCommandKind;
 if(kind==K::setTransparency){if(w.colors.transparency!=w.app.data.settings.transparency)return {};return w.app.data.settings.transparency;}
 if(kind==K::setToolbarSize)return w.app.data.settings.toolbar;
 if(kind==K::zoomSet){
  auto t=w.tabs.active();auto v=w.current();double z{};
  wv::Text source;
  if(!t||t->loading||t->failed||t->crashed||!t->pending.empty()||t->url.empty()||!v||!v->page.controller||
     !w.web()||FAILED(w.web()->get_Source(&source.p))||source.str()!=t->url||
     FAILED(v->page.controller->get_ZoomFactor(&z))||std::abs(z-t->zoom)>.001)return {};
  return int(std::lround(z*100));
 }
 return {};
}
// Only a typed command parsed directly from the owner's message reaches this
// path. No page-derived instruction or model response can invoke these methods.
std::pair<bool,Str> runBrowserCommand(Window& w,const helly::BrowserCommand& cmd){
 using K=helly::BrowserCommandKind;
 auto ok=[](Str text){return std::pair<bool,Str>{true,std::move(text)};};
 auto fail=[](Str text){return std::pair<bool,Str>{false,std::move(text)};};
 if(!w.alive||w.privateMode||w.app.finishing)return fail(L"Команда недоступна в этом окне.");
 // Do not dismiss a pending download, permission or recovery dialog as a
 // side effect of changing tabs or opening a different browser panel.
 if(w.layer==Panel::permission||w.layer==Panel::recover||w.layer==Panel::confirm||
    (w.permissionRequest&&!w.permissionRequest->done)||(w.offered&&w.offered->active())||
    std::any_of(w.deferred.begin(),w.deferred.end(),[](const auto& d){return d&&!d->done;}))
  return fail(L"Сначала завершите открытый диалог браузера.");
 if(auto pref=helly::applyBrowserSetting(w,cmd))return {pref->success,pref->message};
 auto t=w.tabs.active(); if(!t)return fail(L"Нет активной вкладки.");
 const Id active=t->id;
 auto loadedPage=[&]{
  if(t->loading||t->failed||t->url.empty()||!w.web())return false;
  wv::Text live;return SUCCEEDED(w.web()->get_Source(&live.p))&&live.str()==t->url;
 };
 auto indexId=[&](int n)->Id{return n==0?active:n>0&&size_t(n)<=w.tabs.items.size()?w.tabs.items[size_t(n)-1].id:0;};
 auto tabCount=[&]{return std::to_wstring(w.tabs.items.size());};
 auto show=[&](Panel which,int from,Str label){
  w.show(which,from);return w.layer==which?ok(std::move(label)):fail(L"Не удалось открыть раздел браузера.");
 };
 switch(cmd.kind){
 case K::newTab:{
  const auto id=w.add();return id&&w.tabs.active()&&w.tabs.active()->id==id?ok(L"Открыта новая вкладка. Всего: "+tabCount()+L"."):fail(L"Не удалось открыть вкладку.");}
 case K::newTabUrl:case K::duplicateTab:{
  const auto url=cmd.kind==K::duplicateTab?t->url:cmd.text;
  if(cmd.kind==K::duplicateTab&&url.empty()){
   if(t->loading)return fail(L"Дождитесь загрузки вкладки.");
   const auto id=w.add();return id&&w.tabs.active()&&w.tabs.active()->id==id?ok(L"Создана копия пустой вкладки."):fail(L"Не удалось создать копию.");
  }
  if(cmd.kind==K::duplicateTab&&!loadedPage())return fail(L"Дождитесь загрузки вкладки.");
  const auto parsed=parse(url);
  if(!parsed||!w.networkAllowed(url)||(cmd.kind==K::newTabUrl&&parsed->scheme!=L"https"))return fail(L"Не удалось открыть указанный адрес.");
  const auto id=w.add(url);return id&&w.tabs.active()&&w.tabs.active()->id==id?ok(L"Новая вкладка открыта. Загружается страница."):fail(L"Не удалось открыть вкладку.");}
 case K::queryTabCount:return ok(L"Открыто вкладок: "+tabCount()+L".");
 case K::queryTheme:{
  const auto theme=w.app.data.settings.theme;
  return ok(theme==Theme::system?L"Тема браузера: системная.":theme==Theme::dark?L"Тема браузера: тёмная.":L"Тема браузера: светлая.");}
 case K::queryTransparency:{
  auto text=L"Настройка прозрачности: "+std::to_wstring(w.app.data.settings.transparency)+L"%.";
  if(w.colors.contrast||w.colors.mode==Material::opaque||(w.colors.mode==Material::glass&&!w.dock.glass))
   text+=L" Сейчас панели отображаются без прозрачности.";
  return ok(std::move(text));}
 case K::queryToolbarSize:return ok(L"Размер панели: "+std::to_wstring(w.app.data.settings.toolbar)+L" пт.");
 case K::showTabs:return show(Panel::list,ShowTabs,L"Открыт обзор вкладок.");
 case K::closeTab:case K::closeAllTabs:case K::closeOtherTabs:{
  std::vector<Id> ids;
  if(cmd.kind==K::closeTab){auto id=indexId(cmd.value);if(!id)return fail(L"Такой вкладки нет.");ids.push_back(id);}
  else for(const auto& item:w.tabs.items)if(cmd.kind==K::closeAllTabs||item.id!=active)ids.push_back(item.id);
  if(ids.empty())return ok(L"Других вкладок нет.");
  for(const auto& d:w.downloads)if(d->active()&&std::find(ids.begin(),ids.end(),d->tab)!=ids.end())
   return fail(L"В одной из вкладок идёт загрузка. Закрытие не выполнено.");
  size_t closed=0;for(auto id:ids){w.closeTab(id);if(!w.tabs.find(id))++closed;else break;}
  if(closed!=ids.size())return fail(L"Закрыто вкладок: "+std::to_wstring(closed)+L". Остальные не закрыты.");
  return ok(L"Закрыто вкладок: "+std::to_wstring(closed)+L". Осталось: "+tabCount()+L".");}
 case K::switchTab:case K::switchNamedTab:case K::switchSiteTab:case K::nextTab:case K::previousTab:{
  Id id=0;const auto n=w.tabs.items.size();
  if(cmd.kind==K::switchTab)id=indexId(cmd.value);
  else if(cmd.kind==K::switchNamedTab||cmd.kind==K::switchSiteTab){
   const auto match=helly::matchNamedTab(w.tabs,cmd);
   if(match.ambiguous)return fail(L"Подходит несколько вкладок. Укажите номер нужной вкладки.");
   if(!match.id)return fail(L"Среди загруженных вкладок нет точного совпадения. Укажите название, домен или номер вкладки.");
   id=match.id;
  }
  else if(n>0)id=w.tabs.items[(w.tabs.selected+n+(cmd.kind==K::nextTab?1:n-1))%n].id;
  if(!id)return fail(L"Такой вкладки нет.");
  if(id!=active)w.select(id);
  return w.tabs.active()&&w.tabs.active()->id==id?ok(L"Выбрана вкладка "+std::to_wstring(w.tabs.selected+1)+L" из "+tabCount()+L"."):fail(L"Не удалось переключить вкладку.");}
 case K::reopenTab:{
  if(w.tabs.closed.empty())return fail(L"Нет недавно закрытых вкладок.");
  const auto before=w.tabs.items.size();const auto url=w.tabs.closed.back();
  if(!w.networkAllowed(url))return fail(L"Не удалось восстановить вкладку.");
  w.action(Reopen);return w.tabs.items.size()==before+1?ok(L"Вкладка восстановлена."):fail(L"Не удалось восстановить вкладку.");}
 case K::queryZoom:{
  auto value=verifiedNumericValue(w,K::zoomSet);
  if(!value)return fail(L"Откройте загруженную страницу, чтобы проверить её масштаб.");
  return ok(L"Текущий масштаб: "+std::to_wstring(*value)+L"%.");}
 case K::zoomSet:case K::zoomReset:case K::zoomIn:case K::zoomOut:{
  if(!w.web()||!w.current()||!w.current()->page.controller)return fail(L"Откройте страницу, чтобы изменить масштаб.");
  double z=cmd.kind==K::zoomSet?cmd.value/100.:cmd.kind==K::zoomReset?1.:std::round(t->zoom*10+(cmd.kind==K::zoomIn?1:-1))/10.;
  if(cmd.kind==K::zoomSet&&(cmd.value<25||cmd.value>500))return fail(L"Масштаб должен быть от 25% до 500%.");
  z=std::clamp(z,.25,5.);w.setZoom(z);double actual=0.;
  if(FAILED(w.current()->page.controller->get_ZoomFactor(&actual))||std::abs(actual-z)>.001||std::abs(t->zoom-z)>.001)return fail(L"Не удалось установить масштаб.");
  return ok(L"Масштаб: "+std::to_wstring(int(std::lround(actual*100)))+L"%.");}
 case K::bookmarkAdd:case K::bookmarkRemove:{
  if(!parse(t->url)||!loadedPage()||w.app.writeError)return fail(L"Откройте загруженную страницу, чтобы изменить закладку.");
  const bool desired=cmd.kind==K::bookmarkAdd, prior=w.app.data.bookmarked(t->url);
  if(desired!=prior){w.app.data.toggleBookmark(t->url,t->label());w.app.mark();w.app.wake();if(w.layer==Panel::bookmarks)w.updatePanel();w.repaint();}
  if(w.app.data.bookmarked(t->url)!=desired)return fail(L"Не удалось изменить закладку.");
  if(prior==desired)return ok(desired?L"Страница уже в закладках.":L"Страницы нет в закладках.");
  return ok(desired?L"Страница добавлена в закладки.":L"Закладка удалена.");}
 case K::openBookmark:{
  const auto term=lower(trim(cmd.text));const Entry* match=nullptr;
  if(term.empty())return fail(L"Укажите точное название закладки.");
  for(const auto& entry:w.app.data.bookmarks)if(lower(trim(entry.title))==term){if(match)return fail(L"Есть несколько закладок с этим названием. Уточните, какую открыть.");match=&entry;}
  if(!match)return fail(L"Закладка с таким названием не найдена.");
  const auto url=match->url;if(!parse(url)||!w.networkAllowed(url))return fail(L"Не удалось открыть адрес закладки.");
  w.navigate(active,url);return ok(L"Открываю закладку.");}
 case K::showBookmarks:w.folder.clear();return show(Panel::bookmarks,PageButton,L"Закладки открыты.");
 case K::showHistory:return show(Panel::history,PageButton,L"История открыта.");
 case K::showDownloads:return show(Panel::downloads,PageButton,L"Загрузки открыты.");
 case K::showSettings:return show(Panel::settings,PageButton,L"Настройки браузера открыты.");
 default:return fail(L"Эта команда браузера недоступна.");
 }
}
bool wantsContinuation(const Str& request,const Str& action){
 if(action==L"search")return true;
 const auto text=lower(request);
 for(auto marker:{L"прочитай",L"почитай",L"расскажи",L"найди",L"поищи",L"поиск",L"выясни",L"сравни",L"проверь",L"потом",L"затем",L"после",L" и ",L"read",L"find",L"search",L"compare",L"summar",L"explain",L"then",L" and "})
  if(text.find(marker)!=Str::npos)return true;
 return false;
}
bool nativeAutoType(const Str& type,bool developer=false){
 if(developer&&(type==L"click"||type==L"fill"))return true;
 return type==L"open"||type==L"new_tab"||type==L"search"||type==L"scroll"||type==L"zoom"||type==L"find"||type==L"mute"||type==L"unmute"||type==L"inspect"||type==L"play"||type==L"pause"||type==L"back"||type==L"forward"||type==L"reload"||type==L"next_tab"||type==L"previous_tab"||type==L"switch_tab"||type==L"close_tab"||type==L"reopen_tab"||type==L"bookmark"||type==L"bookmarks"||type==L"history"||type==L"downloads";
}
// Evidence of a single literal user destination; never an execution grant.
// Comparing the whole remainder prevents e.g. "open URL and read it" from
// silently dropping the second part. Validate/observe the navigation normally.
bool exactOpenGoal(const Str& request,const Str& target){
 const auto text=trim(request),folded=lower(text);if(target.empty())return false;
 for(const wchar_t* prefix:{L"открой ",L"open ",L"visit ",L"перейди на "})
  if(folded.starts_with(prefix)&&trim(text.substr(std::char_traits<wchar_t>::length(prefix)))==target)return true;
 return false;
}
Str semanticSectionLabel(const Str& label){
 if(label==L"collection")return L"Коллекция";
 if(label==L"library")return L"Медиатека";
 if(label==L"playlists")return L"Плейлисты";
 if(label==L"favorites")return L"Избранное";
 return label;
}
bool youtubeHost(const Url& u){return u.scheme==L"https"&&u.port.empty()&&(u.host==L"youtube.com"||u.host==L"www.youtube.com"||u.host==L"m.youtube.com");}
int unhex(wchar_t c){if(c>=L'0'&&c<=L'9')return c-L'0';if(c>=L'a'&&c<=L'f')return c-L'a'+10;if(c>=L'A'&&c<=L'F')return c-L'A'+10;return -1;}
bool equivalentSearchDocument(const Str& lhs,const Str& rhs,bool fixture=false){
 if(lhs==rhs)return true;
 auto a=parse(lhs),b=parse(rhs);if(!a||!b||a->origin()!=b->origin())return false;
 return helly::equivalentSearchUrl(lhs,rhs,fixture);
}
Str canonicalYoutubeTail(Str tail){
 if(tail.empty())return L"/";
 // Only ordinary unreserved characters and the handle's @ have equivalent
 // escaped forms. No path separators, credentials, fragments or new params.
 Str normalized;const wchar_t* hex=L"0123456789ABCDEF";
 bool query=false;
 for(size_t i=0;i<tail.size();++i){
  auto c=tail[i];if(c==L'?')query=true;
  if(query&&c==L'+'){normalized+=L"%20";continue;}
  if(c==L'%'&&i+2<tail.size()){
   int a=unhex(tail[i+1]),b=unhex(tail[i+2]);if(a<0||b<0)return {};
   wchar_t x=wchar_t(a*16+b);bool easy=(x>=L'a'&&x<=L'z')||(x>=L'A'&&x<=L'Z')||(x>=L'0'&&x<=L'9')||x==L'-'||x==L'_'||x==L'.'||x==L'~'||(!query&&x==L'@');
   if(easy)normalized+=x;else {normalized+=L'%';normalized+=hex[a];normalized+=hex[b];}i+=2;continue;
  }
  normalized+=c;
 }
 auto pos=normalized.find(L'?');Str path=normalized.substr(0,pos),parameters;
 if(pos!=Str::npos){
  auto q=normalized.substr(pos+1);bool cbrd=false;
  for(size_t from=0;from<q.size();){size_t to=q.find(L'&',from);if(to==Str::npos)to=q.size();
   auto pair=q.substr(from,to-from);if(pair==L"cbrd=1"){if(cbrd)return {};cbrd=true;}
   else{if(!parameters.empty())parameters+=L'&';parameters+=pair;}from=to+1;}
 }
 if(path.starts_with(L"/@")&&path.size()>2){if(path.back()==L'/'&&path.find(L'/',2)==path.size()-1)path.pop_back();if(path.find(L'/',2)==Str::npos)path=lower(path);}
 return path+(parameters.empty()?Str{}:L"?"+parameters);
}
bool sameTarget(const Str& lhs,const Str& rhs,bool fixture=false){
 if(lhs==rhs)return true;auto a=parse(lhs),b=parse(rhs);if(!a||!b)return false;
 if(a->origin()==b->origin()&&((a->tail.empty()?L"/":a->tail)==(b->tail.empty()?L"/":b->tail)))return true;
 if(helly::equivalentSearchUrl(lhs,rhs,fixture))return true;
 if(youtubeHost(*a)&&youtubeHost(*b)){
  if(a->tail.starts_with(L"/results")||b->tail.starts_with(L"/results"))return false;
  auto x=canonicalYoutubeTail(a->tail),y=canonicalYoutubeTail(b->tail);
  return !x.empty()&&x==y;
 }
 return false;
}
bool youtubeConsentTarget(const Str& expected,const Str& candidate){
 auto wanted=parse(expected),u=parse(candidate);if(!wanted||!youtubeHost(*wanted)||!u||u->scheme!=L"https"||u->host!=L"consent.youtube.com"||!u->port.empty()||!u->tail.starts_with(L"/ml?")||u->tail.size()>4096||u->tail.find(L'#')!=Str::npos)return false;
 Str continuation;auto q=u->tail.substr(4);
 for(size_t from=0;from<q.size();){size_t to=q.find(L'&',from);if(to==Str::npos)to=q.size();auto pair=q.substr(from,to-from);auto eq=pair.find(L'=');if(eq==Str::npos)return false;
  auto key=pair.substr(0,eq),value=pair.substr(eq+1);
  if(key==L"continue"){
   if(!continuation.empty()||value.empty()||value.size()>2048)return false;
   for(size_t j=0;j<value.size();++j){wchar_t c=value[j];if(c==L'%'){if(j+2>=value.size())return false;int a=unhex(value[j+1]),b=unhex(value[j+2]);if(a<0||b<0)return false;c=wchar_t(a*16+b);j+=2;}if(c<32||c>=127)return false;continuation+=c;}
  }else{
   const bool known=key==L"gl"||key==L"m"||key==L"pc"||key==L"cm"||key==L"hl"||key==L"src"||key==L"ucbcb"||key==L"bl"||key==L"app"||key==L"uxe";
   if(!known||value.size()>80||value.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-")!=Str::npos)return false;
  }
  from=to+1;
 }
 return !continuation.empty()&&sameTarget(expected,continuation);
}
bool validResumeNonce(const Str& value){
 if(value.size()!=36)return false;
 for(size_t i=0;i<value.size();++i){
  const bool hyphen=i==8||i==13||i==18||i==23;
  if(hyphen?value[i]!=L'-':(value[i]<L'0'||value[i]>L'9')&&(value[i]<L'a'||value[i]>L'f'))return false;
 }
 return true;
}
std::optional<Str> resumeCommand(const Str& input,bool allowBare){
 const auto text=lower(trim(input));
 for(auto prefix:{L"восстановить ответ glass / helly ",L"resume reply glass / helly ",L"glass / helly "}){
  if(text.starts_with(prefix)){auto nonce=trim(text.substr(std::char_traits<wchar_t>::length(prefix)));return validResumeNonce(nonce)?nonce:Str{};}
 }
 if(text.starts_with(L"восстановить ответ")||text.starts_with(L"resume reply")||text.starts_with(L"glass / helly"))return Str{};
 if(allowBare&&validResumeNonce(text))return text;
 return {};
}
bool router(const Str& s){return s==L"https://openrouter.ai/api/v1/chat/completions";}
bool copyPrompt(HWND owner,const Str& s){if(s.empty())return false;auto bytes=(s.size()+1)*sizeof(wchar_t);auto block=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!block)return false;auto ptr=GlobalLock(block);if(!ptr){GlobalFree(block);return false;}memcpy(ptr,s.c_str(),bytes);GlobalUnlock(block);if(!OpenClipboard(owner)){GlobalFree(block);return false;}bool ok=EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,block);CloseClipboard();if(!ok)GlobalFree(block);return ok;}
constexpr float paneRadius=26.f;
float paneInset(const RECT& r,float d){return Compact::inset(r.bottom/d);}
float panelWidth(const RECT& r,float d){float w=r.right/d;return std::min(w-144.f,std::clamp(w*.285f,332.f,460.f));}
constexpr float headerHeight=84.f;
float unit(const HellyPanel& p){return p.owner?std::clamp(p.owner->dockFactor,40.f/48.f,1.06f):1.f;}
float diameter(const HellyPanel& p){
 // Short windows can still be wide enough for a full-size browser dock.
 // Size the settings stack by available vertical space independently.
 if(p.setup&&p.owner&&p.formHeight>0&&p.formHeight/p.owner->dpi<420.f)return 34.f;
 if(p.setup&&p.owner&&p.owner->client.bottom/p.owner->dpi<600.f)return 40.f;
 return Compact::diameter*unit(p);
}
float margin(const HellyPanel& p){return p.owner?paneInset(p.owner->client,p.owner->dpi):16.f;}
void drawPane(Canvas& c,const Palette& p,float w,float ht){
 c.rt->Clear(D2D1::ColorF(pageFace(p)));
 const auto pane=pad(box(0,0,w,ht),.7f);
 if(!p.contrast){
  c.gradient(pane,paneRadius,{0,0},{w,ht},{{0,D2D1::ColorF(0xffffffu,p.dark?.075f:.35f)},
    {.36f,D2D1::ColorF(0xffffffu,0.f)},{1,D2D1::ColorF(0x90909au,.055f)}});
  c.outline(pane,0xffffff,paneRadius,1.1f,p.dark?.26f:.95f);
 }else c.outline(pane,p.ink,paneRadius,1.5f);
}
struct HeaderGeometry {FRect identity,close,settings,reset;};
HeaderGeometry headerGeometry(const HellyPanel& panel,float w,bool){
 const float d=diameter(panel),m=margin(panel),g=Compact::gap,y=m;
 HeaderGeometry h;
 h.close=box(w-m-d,y,d,d);h.reset=box(m,y,d,d);
 const float room=std::max(44.f,w-2*(m+d+g));
 const float wide=std::min(panel.setup&&panel.advanced?142.f:panel.setup?116.f:118.f,room);
 h.identity=box((w-wide)*.5f,y,wide,d);
 h.settings=h.identity;
 return h;
}
LRESULT CALLBACK glassTouch(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
 auto p=reinterpret_cast<HellyPanel*>(data);
 // Owner-drawn buttons already paint their whole rectangle through a DIB.
 // Never let the standard BUTTON erase it with the white system brush.
 if(msg==WM_ERASEBKGND&&id!=Composer)return TRUE;
 if(id==LevelPicker&&p){
  if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
   RECT r{};GetClientRect(hwnd,&r);const int x=GET_X_LPARAM(lp),y=GET_Y_LPARAM(lp);
   if(!expandedLevel(*p)){p->levelCollapseAt=0;p->levelExpanded=true;p->refresh();SetFocus(hwnd);return 0;}
   const float scale=GetDpiForWindow(hwnd)/96.f;
   if(y<r.bottom/2){
    // Only the explicit gear opens settings; tapping the mode name or
    // description is not a navigation command.
    p->levelCollapseAt=0;
    if(x>=r.right-52.f*scale&&y<=52.f*scale)p->beginSetup(true);
    else SetFocus(hwnd);
    return 0;
   }
   p->levelCollapseAt=0;p->levelPointer=levelPositionAt(hwnd,x);
   p->levelPreview=int(std::lround(p->levelPointer));SetFocus(hwnd);SetCapture(hwnd);
   if(p->owner)p->owner->app.wake();InvalidateRect(hwnd,nullptr,FALSE);return 0;
  }
  if(msg==WM_MOUSEMOVE&&GetCapture()==hwnd&&p->levelPreview>=0){
   p->levelPointer=levelPositionAt(hwnd,GET_X_LPARAM(lp));p->levelPreview=int(std::lround(p->levelPointer));
   if(p->owner)p->owner->app.wake();InvalidateRect(hwnd,nullptr,FALSE);return 0;
  }
  if(msg==WM_LBUTTONUP&&GetCapture()==hwnd&&p->levelPreview>=0){
   const auto chosen=levelAt(hwnd,GET_X_LPARAM(lp));p->levelPreview=-1;ReleaseCapture();p->chooseLevel(chosen);return 0;
  }
  if(msg==WM_LBUTTONUP)return 0;
  if(msg==WM_CANCELMODE||msg==WM_CAPTURECHANGED){p->levelPreview=-1;if(p->owner)p->owner->app.wake();InvalidateRect(hwnd,nullptr,FALSE);}
  if(msg==WM_KEYDOWN&&(wp==VK_LEFT||wp==VK_RIGHT||wp==VK_HOME||wp==VK_END)){
   p->chooseLevel(wp==VK_HOME?0:wp==VK_END?2:std::clamp(int(p->config.level)+(wp==VK_LEFT?-1:1),0,2));return 0;
  }
 }
 if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){p->keyboardFocus=false;p->touchId=int(id);p->touchAt=GetTickCount64();GetCursorPos(&p->touchStart);if(p->owner)p->owner->app.wake();}
 if((msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE||msg==WM_NCDESTROY)&&p->touchId==int(id))p->touchId=0;
 if(msg==WM_NCDESTROY)RemoveWindowSubclass(hwnd,glassTouch,id);
 return DefSubclassProc(hwnd,msg,wp,lp);
}
struct SetupGeometry {
 FRect slots{},avatar{},title{},subtitle{},keyLabel{},keyField{},provider{},segmentLeft{},segmentRight{},modelLabel{},modelField{},otherLabel{},otherField{},note{},cta{},modeAPI{},modeMail{},modeGoogle{},ownerLabel{},ownerField{},accessTitle{},autoContext{},autoActions{},fullMode{};
 bool advanced{},isRouter{};
};
bool showSlots(const HellyPanel& p){
 return p.setup&&!p.setupMail&&!p.advanced;
}
bool accessSettings(const HellyPanel& p){return p.setup&&p.configured&&!p.advanced&&!p.setupMail&&p.config.mode==helly::Mode::api;}
bool accessSettingsEnabled(const HellyPanel& p){return accessSettings(p)&&p.draftProfile==p.config.activeProfile&&!p.busy()&&p.proposed.empty()&&trim(readEdit(p.endpoint))==p.config.endpoint;}
SetupGeometry setupGeometry(const HellyPanel& p,float w,float h,bool advanced,bool isRouter){
 SetupGeometry g;g.advanced=advanced;g.isRouter=isRouter;
 const bool tight=h<420.f,compact=h<560.f,choices=!advanced&&p.googleAvailable();
 const float x=margin(p),ww=w-2*x,d=diameter(p),space=tight?4.f:Compact::gap;
 const float section=tight?6.f:compact?space:2*space,labelGap=tight?3.f:4.f;
 const float textX=x+Compact::fieldPadding,textW=ww-2*Compact::fieldPadding;
 const float segmentH=tight?26.f:compact?32.f:36.f;
 g.cta=box(x,h-x-d,ww,d);
 // Header, fields, selectors, switches and the last action share two edges.
 // Labels start on the same vertical as the native EDIT text and provider.
 float y=x+d+section;
 auto row=[&](float height,float after){
  const auto r=box(x,y,ww,height);
  y=r.bottom+after;return r;
 };
 auto label=[&]{
  const auto r=box(textX,y,textW,16);
  y=r.bottom+labelGap;return r;
 };
 auto note=[&](float height){
  return box(textX,y,textW,std::max(0.f,std::min(height,g.cta.top-y-space)));
 };
 if(choices){
  const float n=p.mailEnabled?3.f:2.f,cell=(ww-(n-1)*space)/n;
  g.modeAPI=box(x,y,cell,segmentH);
  if(p.mailEnabled)g.modeMail=box(x+cell+space,y,cell,segmentH);
  g.modeGoogle=box(x+(n-1)*(cell+space),y,cell,segmentH);
  y+=segmentH+section;
 }
 if(advanced){
  g.keyLabel=label();g.keyField=row(d,space);
  g.provider=row(d,space);
  g.segmentLeft=box(x,y,(ww-space)*.5f,segmentH);
  g.segmentRight=box(g.segmentLeft.right+space,y,(ww-space)*.5f,segmentH);
  y+=segmentH+section;
  g.otherLabel=label();g.otherField=row(d,section);
  g.modelLabel=label();g.modelField=row(d,section);
  if(isRouter){std::swap(g.modelLabel,g.otherLabel);std::swap(g.modelField,g.otherField);}
  g.note=note(54);
 }else if(accessSettings(p)){
  g.slots=row(segmentH,section);
  g.keyLabel=label();g.keyField=row(d,space);
  g.provider=row(d,section);
  // The extra transport selector consumes one row. Keep the individual
  // switch labels and a full line for the status text at minimum height.
  if(!choices||h>=510.f)g.accessTitle=label();
  const float rowGap=tight?3.f:compact?4.f:space;
  const float rowH=std::clamp((g.cta.top-y-2*rowGap-space-(tight?16.f:36.f))/3.f,tight?28.f:32.f,50.f);
  g.autoContext=row(rowH,rowGap);
  g.autoActions=row(rowH,rowGap);
  g.fullMode=row(rowH,space);
  g.note=note(54);
 }else{
  const bool slots=showSlots(p);
  const float noteH=p.setupMail?60.f:48.f;
  const float subtitleH=p.setupMail?36.f:22.f;
  const float fields=(slots?segmentH+section:0)+16+labelGap+2*(d+space)+(p.setupOAuth?d+space:0);
  const float fixed=30+labelGap+subtitleH+section+fields+noteH+space;
  const float available=g.cta.top-y-fixed;
  const float avatar=available>=44?std::min(76.f,available-space):0.f;
  y+=std::max(0.f,(available-(avatar>0?avatar+space:0))*.5f);
  if(avatar>0){g.avatar=box((w-avatar)*.5f,y,avatar,avatar);y+=avatar+space;}
  g.title=row(30,labelGap);
  g.subtitle=row(subtitleH,section);
  if(slots)g.slots=row(segmentH,section);
  if(p.setupOAuth){
   g.ownerLabel=label();g.ownerField=row(d,space);
  }else g.keyLabel=label();
  g.keyField=row(d,space);
  g.provider=row(d,space);
  g.note=note(noteH);
 }
 return g;
}
void drawWaitingText(Canvas& c,const Str& text,FRect r,const Palette& palette,ULONGLONG elapsed,bool motion,float alpha){
 if(text.empty()||width(r)<1||height(r)<1||alpha<=.001f)return;
 const Color base=palette.contrast?palette.ink:palette.dark?0xb0b0b0:0x6b6b6b;
 const Color highlight=palette.dark?0xf5f5f5:0x292929;
 const auto fallback=[&]{auto opacity=c.inkOpacity;c.inkOpacity=opacity*alpha;c.text(text,r,14.f,base,500);c.inkOpacity=opacity;};
 if(!motion||palette.contrast){fallback();return;}
 static ComPtr<IDWriteFactory> factory;
 static ComPtr<IDWriteTextFormat> format;
 if(!factory&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(factory.GetAddressOf())))){fallback();return;}
 if(!format&&FAILED(factory->CreateTextFormat(typeface(),nullptr,DWRITE_FONT_WEIGHT_MEDIUM,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,14.f,L"ru-RU",&format))){fallback();return;}
 // Cache the small immutable glyph layout; only the gradient position
 // changes while waiting. No body text reflow or glyph measurement per frame.
 static ComPtr<IDWriteTextLayout> layout;static Str cachedText;static float cachedW{},cachedH{},cachedSpan{};
 if(!layout||cachedText!=text||cachedW!=width(r)||cachedH!=height(r)){
  ComPtr<IDWriteTextLayout> next;
  if(FAILED(factory->CreateTextLayout(text.data(),UINT32(text.size()),format.Get(),width(r),height(r),&next))){fallback();return;}
  next->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);next->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  DWRITE_TEXT_METRICS metrics{};if(FAILED(next->GetMetrics(&metrics))){fallback();return;}
  cachedSpan=std::clamp(metrics.widthIncludingTrailingWhitespace,1.f,width(r));cachedText=text;cachedW=width(r);cachedH=height(r);layout=std::move(next);
 }
 const float span=cachedSpan,band=46.f;
 const float phase=float(elapsed%1680)/1680.f;
 const float from=r.left-band+phase*(span+2*band);
 const auto rgba=[&](Color value){return D2D1::ColorF(value,alpha*c.inkOpacity);};
 D2D1_GRADIENT_STOP stops[]={{0,rgba(base)},{.22f,rgba(base)},{.5f,rgba(highlight)},{.78f,rgba(base)},{1,rgba(base)}};
 ComPtr<ID2D1GradientStopCollection> collection;ComPtr<ID2D1LinearGradientBrush> brush;
 if(FAILED(c.rt->CreateGradientStopCollection(stops,5,&collection))||
    FAILED(c.rt->CreateLinearGradientBrush({{from,midY(r)},{from+band,midY(r)}},collection.Get(),&brush))){fallback();return;}
 c.rt->DrawTextLayout({r.left,r.top},layout.Get(),brush.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
struct FooterGeometry {
 FRect level{},mic{},composer{},attachButton{},sendButton{},edit{},attachInfo{},continueButton{},copyButton{},chatGPTButton{},approval{},approveButton{},declineButton{},reportButton{},privacyButton{};
 float chatBottom{};
};
LRESULT CALLBACK composerHint(HWND edit,UINT m,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR data){
 auto self=reinterpret_cast<HellyPanel*>(data);
 auto result=DefSubclassProc(edit,m,wp,lp);
 if(m==WM_NCDESTROY){RemoveWindowSubclass(edit,composerHint,id);return result;}
 if(m==WM_SETFOCUS||m==WM_KILLFOCUS)InvalidateRect(edit,nullptr,TRUE);
 if((m==WM_PAINT||m==WM_PRINTCLIENT)&&self&&self->owner){
  const bool empty=GetWindowTextLengthW(edit)==0;
  const bool endpoint=edit==self->endpoint;
  // Fit long, inactive URLs and model names without cutting a character
  // in half. The focused EDIT keeps its selection, scrolling and full value.
  if(!empty&&(GetFocus()==edit||(!endpoint&&edit!=self->model&&edit!=self->fallback)))return result;
  const bool borrowed=m==WM_PRINTCLIENT;HDC dc=borrowed?(HDC)wp:GetDC(edit);
  if(!dc)return result;
  RECT b{};GetClientRect(edit,&b);
  int saved=SaveDC(dc);if(self->font)SelectObject(dc,self->font);SetBkMode(dc,TRANSPARENT);
  const auto p=self->owner->colors;
  if(empty){
   const wchar_t* hint=edit==self->googleOwner?L"example@gmail.com":edit==self->secret?
       (self->setupMail?(self->config.secret.empty()?L"Пароль приложения Google":L"Оставить текущий пароль"):
       (!self->config.profile(self->draftProfile).key.empty()&&readEdit(self->endpoint)==self->config.profile(self->draftProfile).endpoint?L"Оставить текущий ключ":L"Вставьте API-ключ")):
       edit==self->model?(router(readEdit(self->endpoint))?L"openrouter/free":L"Идентификатор модели"):
       endpoint?L"https://…/v1/chat/completions":L"Необязательно";
   SetTextColor(dc,native(mix(p.editFace(),p.glassInk(),.64f)));
   DrawTextW(dc,hint,-1,&b,DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS|DT_VCENTER);
  }else{
   const auto value=readEdit(edit);
   SIZE size{};
   if(self->fieldBrush&&GetTextExtentPoint32W(dc,value.c_str(),int(value.size()),&size)&&size.cx>b.right){
    FillRect(dc,&b,self->fieldBrush);
    SetTextColor(dc,native(p.glassInk()));
    DrawTextW(dc,value.c_str(),-1,&b,DT_NOPREFIX|DT_SINGLELINE|DT_END_ELLIPSIS|DT_VCENTER);
   }
  }
  if(saved)RestoreDC(dc,saved);if(!borrowed)ReleaseDC(edit,dc);
 }
 return result;
}
ComPtr<IDWriteTextLayout> richLayout(const helly::RichText& rich,float w,float size,bool wrap){
 static ComPtr<IDWriteFactory> f;
 if(!f&&FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(f.GetAddressOf()))))return {};
 ComPtr<IDWriteTextFormat> fmt;ComPtr<IDWriteTextLayout> layout;
 if(rich.text.empty()||FAILED(f->CreateTextFormat(typeface(),nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"ru-RU",&fmt))||
    FAILED(f->CreateTextLayout(rich.text.data(),UINT32(rich.text.size()),fmt.Get(),std::max(1.f,w),100000.f,&layout)))return {};
 layout->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
 for(const auto& span:rich.spans){
  DWRITE_TEXT_RANGE range{UINT32(span.start),UINT32(span.length)};
  if(span.bold)layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,range);
  if(span.italic)layout->SetFontStyle(DWRITE_FONT_STYLE_ITALIC,range);
  if(span.strike)layout->SetStrikethrough(TRUE,range);
  if(span.code){layout->SetFontFamilyName(L"Consolas",range);layout->SetFontSize(size*.94f,range);}
  if(span.heading)layout->SetFontSize(size*(span.heading==1?1.30f:span.heading==2?1.16f:1.06f),range);
 }
 return layout;
}
float textH(const Str& s,float width,float size){
 static ComPtr<IDWriteFactory> f;
 if(!f && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),reinterpret_cast<IUnknown**>(f.GetAddressOf()))))return 18;
 ComPtr<IDWriteTextFormat> fmt;ComPtr<IDWriteTextLayout> layout;
 if(FAILED(f->CreateTextFormat(typeface(),nullptr,DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"ru-RU",&fmt)) ||
 FAILED(f->CreateTextLayout(s.data(),UINT32(s.size()),fmt.Get(),std::max(1.f,width),100000.f,&layout)))return 18;
 DWRITE_TEXT_METRICS m{};layout->GetMetrics(&m);return std::max(18.f,std::ceil(m.height));
}
}
Str approvalDetail(const HellyPanel& p){if(p.proposed.empty())return {};auto& a=p.proposed.front();auto detail=helly::actionName(a,p.context);if((a.type==L"click"||a.type==L"fill")&&!p.context.site.empty())detail+=L"\n"+p.context.site;return detail;}
float approvalHeight(const HellyPanel& p,float w){return !p.awaitingApproval()?0:std::clamp(92.f+textH(approvalDetail(p),w-58,13.f),128.f,174.f);}
Color cardFace(const Palette& p){return p.contrast?p.paper:p.dark?0x252527:0xf7f7f8;}
FooterGeometry footerGeometry(const HellyPanel& p,float w,float h){
 FooterGeometry g;const float d=diameter(p),m=margin(p),sp=Compact::gap;const float height=d+20.f*unit(p)*float(std::clamp(p.composerLines,1,3)-1);
 const float bottom=h-m,top=bottom-height;
 g.attachButton=box(m,bottom-d,d,d);g.composer=box(g.attachButton.right+sp,top,w-m-g.attachButton.right-sp,height);
 g.sendButton=box(g.composer.right-d,bottom-d,d,d);
 g.mic=box(g.sendButton.left-d*.72f,bottom-d,d*.72f,d);
 const float editX=g.composer.left+Compact::fieldPadding,editY=8.f*unit(p);
 g.edit=box(editX,top+editY,g.mic.left-editX,height-2*editY);
 float cursor=top-sp;
 if(p.awaitingApproval()){
  const float ah=approvalHeight(p,w),y=cursor-52,inner=w-2*(m+sp)-sp;
  g.approval=box(m,cursor-ah,w-2*m,ah);
  g.declineButton=box(m+sp,y,inner*.40f,44);g.approveButton=box(g.declineButton.right+sp,y,inner*.60f,44);cursor-=ah+sp;
 }else if(p.attach){
  g.attachInfo=box(m,cursor-42,w-2*m,42);cursor-=42+sp;
 }else{
  if(p.lastProviderError&&!p.busy()){
   const float cell=(w-2*m-sp)*.5f;
   g.copyButton=box(m,cursor-36,cell,36);g.chatGPTButton=box(g.copyButton.right+sp,cursor-36,cell,36);cursor-=36+sp;
  }
  if(!p.busy()&&(p.offerContinue||p.lastRequestFailed||!p.pendingResumeNonce.empty())){const float width=p.pendingResumeNonce.empty()?131.f:184.f;g.continueButton=box(w-m-width,cursor-34,width,34);cursor-=34+sp;}
 }
 if(!p.awaitingApproval()&&!p.busy()&&!p.attach&&!p.lastProviderError&&!p.offerContinue&&
    !p.lastRequestFailed&&p.pendingResumeNonce.empty()&&p.config.mode==helly::Mode::api&&p.developerOrigin().empty()){
  const float tall=expandedLevel(p)?120.f:36.f;
  g.level=box(m,cursor-tall,w-2*m,tall);cursor-=tall+sp;
 }
 if(dataPolicy(p)&&!p.awaitingApproval()&&!p.busy()&&!p.attach){
   const bool report=std::any_of(p.transcript.begin(),p.transcript.end(),[](const auto& b){return b.reportable&&!b.hidden;});
   const float rowH=29.f,available=w-2*m;
   if(report){const float cell=(available-sp)*.5f;g.reportButton=box(m,cursor-rowH,cell,rowH);g.privacyButton=box(g.reportButton.right+sp,cursor-rowH,cell,rowH);}
   else g.privacyButton=box(m,cursor-rowH,available,rowH);
   cursor-=rowH+sp;
 }
 g.chatBottom=std::max(headerHeight+12,cursor);return g;
}
bool approvalNeedsDetails(const HellyPanel& p,float w,float h){if(!p.awaitingApproval())return false;auto g=footerGeometry(p,w,h);const float room=g.declineButton.top-g.approval.top-41.f;return textH(approvalDetail(p),width(g.approval)-30,13)>room;}
bool HellyPanel::create(Window& w){
 owner=&w;if(w.privateMode)return true;
 const bool loaded=config.load(w.app.profiles.base);configured=loaded&&config.validate().empty();
 if(!configured){config.mode=helly::Mode::api;config.openRouterPreset();config.model=L"openrouter/free";if(!loaded){if(!w.app.probe)config.level=helly::Level::fast;config.autoContext=true;config.safeAutonomy=true;}}
 // User-approved import/alias is restricted to the isolated preview process.
 wchar_t preview[4]{};
 if(w.app.temporary&&!w.app.hellyPreviewSeeded&&GetEnvironmentVariableW(L"FERARI_AUTONOMY_PREVIEW",preview,4)==1&&preview[0]==L'1'){
  w.app.hellyPreviewSeeded=true;
  auto candidate=config;candidate.autoContext=candidate.mode==helly::Mode::api;candidate.safeAutonomy=candidate.mode==helly::Mode::api;
  wchar_t full[4]{};if(candidate.mode==helly::Mode::api&&GetEnvironmentVariableW(L"FERARI_FULL_MODE_PREVIEW",full,4)==1&&full[0]==L'1')candidate.fullMode=true;
  wchar_t name[128]{},url[1024]{};
  DWORD n=GetEnvironmentVariableW(L"FERARI_PREVIEW_SHORTCUT_NAME",name,128),u=GetEnvironmentVariableW(L"FERARI_PREVIEW_SHORTCUT_URL",url,1024);
  if(n&&n<128&&u&&u<1024){
   candidate.rememberShortcut(trim(Str(name)),trim(Str(url)));
  }
  if(configured){if(candidate.validate().empty()&&candidate.save(w.app.profiles.base))config=std::move(candidate);}
  else config=std::move(candidate); // validated when user saves setup
 }

 // The owner-authorized address pair is not embedded in a public binary.
 googleEnabled=false; // Public-source candidate: private mail bridge disabled; API remains available.
 if(false && w.app.temporary){
  wchar_t sender[256]{},recipient[256]{};
  DWORD a=GetEnvironmentVariableW(L"FERARI_PREVIEW_MAIL_SENDER",sender,256),b=GetEnvironmentVariableW(L"FERARI_PREVIEW_MAIL_RECIPIENT",recipient,256);
  if(a&&a<256&&b&&b<256&&lower(sender).ends_with(L"@gmail.com")&&lower(recipient)==L"helly@example.invalid"){
   auto requestedSender=trim(Str(sender));if(lower(config.sender)!=lower(requestedSender)){SecureZeroMemory(config.secret.data(),config.secret.size()*sizeof(wchar_t));config.secret.clear();}
   config.sender=requestedSender;config.recipient=trim(Str(recipient));config.smtp=L"smtp.gmail.com:465";config.imap=L"imap.gmail.com:993";mailEnabled=true;
  }else if(!config.secret.empty()&&lower(config.sender).ends_with(L"@gmail.com")&&lower(config.recipient)==L"helly@example.invalid"&&config.smtp==L"smtp.gmail.com:465"&&config.imap==L"imap.gmail.com:993")mailEnabled=true;
 }
 if(config.mode==helly::Mode::mail&&!(config.useOAuth?googleAvailable():mailEnabled)){configured=false;config.mode=helly::Mode::api;}
 if(googleAvailable())oauth.load(w.app.profiles.base);
 if(config.mode==helly::Mode::mail&&(config.useOAuth?googleAvailable():mailEnabled)){configured=config.validate().empty()&&(!config.useOAuth||oauthReady());if(config.autoContext||config.safeAutonomy){config.autoContext=config.safeAutonomy=false;if(configured)config.save(w.app.profiles.base);}}
 // Old configurations predate disclosed data permissions. Do not infer consent
 // from their historical defaults or from developer-preview environment flags.
 if(dataPolicy(*this)&&!config.contextDisclosureAccepted())config.autoContext=config.fullMode=false;
 WNDCLASSEXW wc{sizeof(wc)};wc.hInstance=w.app.instance;wc.lpfnWndProc=proc;wc.lpszClassName=L"Glass.Helly";wc.hCursor=LoadCursor(nullptr,IDC_ARROW);RegisterClassExW(&wc);
 if(!frame.create(w.h,true))return false;
 frame.passThrough=true;
 h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,wc.lpszClassName,L"Хелли — помощник Ferari",WS_POPUP|WS_CLIPCHILDREN,0,0,1,1,w.h,nullptr,w.app.instance,this);
 if(!h||!launcher.create(w.h,false)||!glassHeader.create(h,false)||!glassFooter.create(h,false)||!inputGlass.create(glassFooter.h,Composer,true))return false;
 glassHeader.passThrough=true;glassFooter.passThrough=true;inputGlass.placeholder=L"Спросить Хелли";inputGlass.onChange=[this]{composerChanged();};
 mascot=std::make_unique<HellyMotion>();
 launcher.invoke=[this](int,bool held){if(!held&&owner)owner->later([](Window& w){w.helly.toggle();});};
 launcher.changed=[this]{if(owner){owner->app.wake();drawLauncher();}};
 auto edit=[&](int id,DWORD style,const wchar_t* hint){
  auto c=CreateWindowExW(0,L"EDIT",L"",WS_CHILD|WS_TABSTOP|ES_LEFT|style,0,0,1,1,h,(HMENU)(INT_PTR)id,w.app.instance,nullptr);
  if(c){cue(c,hint);SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);}return c;
 };
 endpoint=edit(Endpoint,ES_AUTOHSCROLL,L"https://…/v1/chat/completions");
 model=edit(ModelField,ES_AUTOHSCROLL,L"openrouter/free");
 fallback=edit(Fallback,ES_AUTOHSCROLL,L"Необязательно");
 secret=edit(Secret,ES_PASSWORD|ES_AUTOHSCROLL,L"Вставьте API-ключ");
 googleOwner=edit(GoogleOwner,ES_AUTOHSCROLL,L"example@gmail.com");
 composer=inputGlass.field;{ComPtr<IAccPropServices> prop;if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&prop))))prop->SetHwndPropStr(composer,DWORD(OBJID_CLIENT),CHILDID_SELF,PROPID_ACC_NAME,L"Сообщение Хелли");}
 {ComPtr<IAccPropServices> prop;if(SUCCEEDED(CoCreateInstance(CLSID_AccPropServices,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&prop))))prop->SetHwndPropStr(googleOwner,DWORD(OBJID_CLIENT),CHILDID_SELF,PROPID_ACC_NAME,L"Адрес Gmail для проверки аккаунта");}
 if(!endpoint||!model||!fallback||!secret||!composer||!googleOwner)return false;for(auto field:{endpoint,model,fallback,secret,googleOwner})SetWindowSubclass(field,composerHint,1,reinterpret_cast<DWORD_PTR>(this));
 SendMessageW(endpoint,EM_SETLIMITTEXT,1536,0);SendMessageW(model,EM_SETLIMITTEXT,180,0);
 SendMessageW(fallback,EM_SETLIMITTEXT,180,0);SendMessageW(secret,EM_SETLIMITTEXT,4096,0);SendMessageW(googleOwner,EM_SETLIMITTEXT,254,0);SendMessageW(composer,EM_SETLIMITTEXT,8192,0);
 const std::pair<int,const wchar_t*> names[]={{ReportResponse,L"Сообщить о неприемлемом ответе ИИ"},{PrivacyData,L"Данные ИИ — отозвать разрешения"},{Dictate,L"Надиктовать сообщение · голосовой ввод Windows"},{LevelPicker,L"Режим Хелли"},{EraseKey,L"Удалить выбранный ключ"},{ReturnChat,L"Назад в чат"},{KeyFirst,L"Ключ 1"},{KeyFirst+1,L"Ключ 2"},{KeyFirst+2,L"Ключ 3"},{KeyFirst+3,L"Ключ 4"},{KeyLast,L"Ключ 5"},{Dismiss,L"Закрыть Хелли"},{SettingsButton,L"Хелли — настройки подключения API"},{ProviderRouter,L"OpenRouter"},{ProviderOther,L"Другой API"},{Reveal,L"Показать API-ключ"},{SaveConfig,L"Сохранить и открыть чат"},{AttachPage,L"Приложить страницу и вкладки"},{Send,L"Отправить сообщение"},{Approve,L"Выполнить действие"},{Decline,L"Отклонить действие"},{Reset,L"Новый диалог"},{ContinueTask,L"Продолжить задачу"},{OpenChatGPT,L"Открыть ChatGPT вручную"},{CopyFailed,L"Скопировать только запрос"},{Advanced,L"Параметры модели и провайдера"},{AutoContext,L"Автоматический контекст"},{AutoActions,L"Безопасные действия автоматически"},{ModeAPI,L"Подключение через API"},{ModeMail,L"Подключение через почту"},{ModeGoogle,L"Вход через Google OAuth"},{ImportGoogle,L"Выбрать JSON настольного приложения Google"},{ConnectGoogle,L"Войти в Google"},{FullMode,L"Full Mode — длинные задачи, до 30 минут"}};
 for(auto [id,name]:names){auto c=CreateWindowExW(0,L"BUTTON",name,WS_CHILD|WS_TABSTOP|BS_OWNERDRAW,0,0,1,1,h,(HMENU)(INT_PTR)id,w.app.instance,nullptr);if(!c)return false;buttons[id]=c;SetWindowSubclass(c,glassTouch,UINT_PTR(id),reinterpret_cast<DWORD_PTR>(this));}
 SetWindowSubclass(composer,glassTouch,Composer,reinterpret_cast<DWORD_PTR>(this));
 levelPosition.reset(float(config.level));levelMotionReady=true;
 stateSince=GetTickCount64();return true;
}
void HellyPanel::destroy(){
 batchTasks.clear();batchActive=batchDispatch=false;batchOriginal.clear();batchTabOrder.clear();batchStepVerified=false;
 if(job)job->cancelled=true;++sequence;job.reset();snapshot=false;runningAction=false;autoQueued=waitNavigation=continueQueued=autoExecuting=false;
 semanticStage=0;semanticIssued=false;semanticIdentity.clear();semanticCommand={};lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();
 inputGlass.destroy();composer=nullptr;glassFooter.destroy();glassHeader.destroy();if(h){if(secret)SetWindowTextW(secret,L"");DestroyWindow(h);h=nullptr;}
 frame.destroy();launcher.destroy();buttons.clear();
 if(font)DeleteObject(font);font=nullptr;if(baseBrush)DeleteObject(baseBrush);baseBrush=nullptr;if(fieldBrush)DeleteObject(fieldBrush);fieldBrush=nullptr;if(composerBrush)DeleteObject(composerBrush);composerBrush=nullptr;
 mascot.reset();owner=nullptr;
}
bool HellyPanel::owns(HWND t)const{return t&&((h&&(h==t||IsChild(h,t)))||(launcher.h&&(launcher.h==t||IsChild(launcher.h,t)))||(inputGlass.window&&(t==inputGlass.window||IsChild(inputGlass.window,t)))||t==glassHeader.h||t==glassFooter.h||t==frame.h);}
int HellyPanel::reserve(const RECT& r)const{return !h||!owner||owner->pageFullscreen?0:std::lround(std::max(0.f,panelWidth(r,owner->dpi)+2*paneInset(r,owner->dpi))*owner->dpi*slide);}
void HellyPanel::close(){if(!open)return;if(oauthOperation)cancelOAuth();if((config.safeAutonomy||config.autoContext||config.mode==helly::Mode::mail)&&busy())cancel();open=false;hideGlass();if(setup&&secret){setEdit(secret,L"");revealed=false;SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);}if(!owner->animation){slide=0;opening.reset(0);}owner->app.wake();owner->layout();owner->focusPage();}
void HellyPanel::toggle(){
 if(!h||!owner||owner->privateMode||owner->pageFullscreen)return;
 if(open){close();return;}if(owner->layer!=Panel::none)owner->hide(false);owner->dismissEdit(false);
 if(!configured)beginSetup(false);else if(setup)beginSetup(true);open=true;if(!owner->animation){slide=1;opening.reset(1);}owner->layout();owner->app.wake();
 if(slide>0)SetFocus(setup?secret:composer);
}
void HellyPanel::beginSetup(bool change){
 if(!developerOrigin().empty())return; // Lab endpoint is fixed, never request real credentials.
 lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();
 if(busy()||(change&&!proposed.empty()))return;
 setup=true;chooseMode(config.mode==helly::Mode::mail&&(config.useOAuth?googleAvailable():mailEnabled),config.useOAuth&&googleAvailable());
}
void HellyPanel::chooseMode(bool mail,bool google){
 if(!setup||busy()||(mail&&!(google?googleAvailable():mailEnabled)))return;
 draftProfile=config.activeProfile;confirmErase=-1;setupMail=mail;setupOAuth=mail&&google;advanced=false;setupError.clear();revealed=false;
 if(setupOAuth)setEdit(googleOwner,oauth.connected()?oauth.owner:config.sender);
 setEdit(endpoint,config.endpoint);setEdit(model,config.model);setEdit(fallback,config.fallbackModel);
 if(!mail&&readEdit(model).empty()){helly::Config defaults;defaults.openRouterPreset();setEdit(endpoint,defaults.endpoint);setEdit(model,L"openrouter/free");}
 setEdit(secret,L"");SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);
 SetWindowTextW(buttons[Reveal],mail?L"Показать пароль приложения":L"Показать API-ключ");
 refresh();if(open){if(setupOAuth)SetFocus(googleOwner);else if(IsWindowVisible(secret))SetFocus(secret);}
}
Str HellyPanel::oauthOwnerDraft()const{return setup&&setupOAuth&&googleOwner?trim(readEdit(googleOwner)):config.sender;}
bool HellyPanel::oauthDraftValid()const{helly::Config candidate;candidate.mailPreset(oauthOwnerDraft());candidate.useOAuth=true;return candidate.validate().empty();}
bool HellyPanel::oauthReady()const{auto expected=oauthOwnerDraft();return oauth.connected()&&!expected.empty()&&lower(oauth.owner)==lower(expected);}
void HellyPanel::importOAuth(){
 if(!setup||!setupOAuth||!googleAvailable()||busy()||oauth.connected())return;
 // File path is chosen by the user, never supplied by website/model content.
 ComPtr<IFileOpenDialog> dialog;
 if(FAILED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)))){setupError=L"Не удалось открыть выбор файла.";refresh();return;}
 COMDLG_FILTERSPEC filter{L"Google Desktop OAuth JSON",L"*.json"};
 dialog->SetFileTypes(1,&filter);dialog->SetTitle(L"Выберите JSON клиента OAuth для настольного приложения");
 DWORD options{};if(SUCCEEDED(dialog->GetOptions(&options)))dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_PATHMUSTEXIST);
 if(FAILED(dialog->Show(h)))return;
 ComPtr<IShellItem> item;if(FAILED(dialog->GetResult(&item)))return;PWSTR path=nullptr;
 if(FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))||!path)return;
 auto candidate=oauth;auto error=helly::importGoogleDesktopClient(fs::path(path),candidate);CoTaskMemFree(path);
 if(error.empty()&&!candidate.save(owner->app.profiles.base))error=L"Не удалось сохранить клиент OAuth на этом ПК.";
 if(error.empty())oauth=std::move(candidate);setupError=std::move(error);refresh();
}
void HellyPanel::cancelOAuth(){
 if(!oauthOperation)return;
 if(job)job->cancelled=true;job.reset();oauthOperation=0;++sequence;
 setupError=L"Операция Google отменена.";setMood(Idle);refresh();
}
void HellyPanel::connectOAuth(){
 if(!setup||!setupOAuth||!googleAvailable())return;
 if(oauthOperation){cancelOAuth();return;}
 if(busy()||fixture())return;
 const bool revoke=oauth.connected();if(!revoke&&oauth.clientId.empty())return;
 if(!revoke){if(!oauthDraftValid()){setupError=L"Введите действительный адрес Gmail вашего аккаунта.";refresh();SetFocus(googleOwner);return;}}
 setupError.clear();oauthOperation=revoke?2:1;job=std::make_shared<helly::Job>();auto active=job;
 auto weak=owner->weak_from_this();auto app=&owner->app;auto candidate=oauth;auto expected=oauthOwnerDraft();
 setMood(Thinking);refresh();auto serial=++sequence;
 app->onDisk([app,weak,active,candidate=std::move(candidate),expected=std::move(expected),serial,revoke]()mutable{
  auto error=revoke?helly::disconnectGoogleOAuth(candidate,*active):helly::connectGoogleOAuth(candidate,expected,*active);
  app->post([weak,active,candidate=std::move(candidate),error=std::move(error),serial,revoke]()mutable{
   if(auto w=weak.lock();w&&w->alive&&w->helly.sequence==serial&&w->helly.job==active&&!active->cancelled){
    auto& p=w->helly;p.job.reset();p.oauthOperation=0;
    if(error.empty()){
     const bool stored=candidate.save(w->app.profiles.base);
     if(revoke||stored)p.oauth=std::move(candidate);
     if(stored){p.setupError=revoke?L"Доступ Google отключён.":L"Аккаунт Google подтверждён.";p.setMood(Success);}
     else{p.setupError=revoke?L"Доступ Google отозван, но локальное сохранение не удалось.":L"Вход выполнен, но сохранить подключение не удалось.";p.setMood(Error);}
    }else {p.setupError=std::move(error);p.setMood(Error);}
    // A revoked active OAuth configuration cannot continue sending mail.
    if(revoke&&p.config.mode==helly::Mode::mail&&p.config.useOAuth&&!p.oauthReady()){
     p.configured=false;p.conversation.clear();p.transcript.clear();p.bubbleSizes.clear();p.context={};p.contextTabs.clear();p.contextTabEpochs.clear();p.attach=false;p.lastUser.clear();p.pendingResumeNonce.clear();p.resumingMail=p.recoveredPlan=false;p.lastRequestFailed=p.lastProviderError=p.offerContinue=false;
    }
    p.refresh();
   }
  });
 });
}
void HellyPanel::applySetup(){
 lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();
 if(busy())return;helly::Config c=config;auto entered=readEdit(secret);
 if(setupMail){
  if(setupOAuth?!googleAvailable():!mailEnabled)return;
  auto chosenOwner=setupOAuth?oauthOwnerDraft():config.sender;
  if(setupOAuth){SecureZeroMemory(c.secret.data(),c.secret.size()*sizeof(wchar_t));c.secret.clear();}
  c.mailPreset(chosenOwner);c.useOAuth=setupOAuth;
  if(setupOAuth&&!oauthReady()){setupError=L"Сначала подтвердите нужный аккаунт Google.";refresh();return;}
  // Google displays app passwords in groups. The shared validator rejects
  // controls, malformed passwords and every whitespace except ASCII spaces.
  if(!setupOAuth&&!entered.empty()){
   auto normalized=helly::normalizeMailPassword(entered);SecureZeroMemory(entered.data(),entered.size()*sizeof(wchar_t));
   if(normalized.empty()){setupError=L"Нужен 16-символьный пароль приложения Gmail, не пароль аккаунта.";refresh();return;}
   SecureZeroMemory(c.secret.data(),c.secret.size()*sizeof(wchar_t));c.secret=std::move(normalized);
  }
 }else{
  if(!c.selectProfile(draftProfile))return;
  c.editApiConnection(readEdit(endpoint),readEdit(model),std::move(entered));
  c.fallbackModel=router(c.endpoint)?trim(readEdit(fallback)):Str{};
 }
 const bool priorConversation=configured||!conversation.empty()||!transcript.empty();
 const bool changedDestination=priorConversation&&(c.activeProfile!=config.activeProfile||c.key!=config.key||c.mode!=config.mode||c.useOAuth!=config.useOAuth||c.endpoint!=config.endpoint||c.sender!=config.sender||c.recipient!=config.recipient);
 if(changedDestination||c.mode==helly::Mode::mail){c.revokeTransfers();c.safeAutonomy=false;}
 if(dataPolicy(*this)&&!c.contextDisclosureAccepted())c.autoContext=c.fullMode=false;
 if(priorConversation&&c.model!=config.model)c.fullMode=false;
 setupError=c.validate();if(setupError.empty()&&!c.save(owner->app.profiles.base))setupError=L"Не удалось сохранить настройки на этом ПК.";
 if(!setupError.empty()){refresh();return;}
 // Switching destination does not disclose previous conversation to a new provider.
 if(changedDestination||(priorConversation&&c.model!=config.model)){
  if(changedDestination)setEdit(composer,L"");
  conversation.clear();transcript.clear();bubbleSizes.clear();context={};contextTabs.clear();contextTabEpochs.clear();attach=false;lastRequestFailed=false;lastProviderError=false;offerContinue=false;lastUser.clear();pendingResumeNonce.clear();resumingMail=recoveredPlan=false;
 }
 if(setupOAuth&&c.secret.empty())mailEnabled=false;
 config=c;configured=true;setup=false;revealed=false;setEdit(secret,L"");
 if(!transcript.empty())trace(L"Подключение сохранено.");
 refresh();SetFocus(composer);
}
void HellyPanel::hideGlass(){inputGlass.hide();bool had=glassHeader.visible||glassFooter.visible;if(glassHeader.visible)glassHeader.hide();if(glassFooter.visible)glassFooter.hide();if(h&&had){InvalidateRect(h,nullptr,FALSE);for(auto [id,b]:buttons)InvalidateRect(b,nullptr,FALSE);}}
void HellyPanel::hideNative(){if(setup&&revealed&&secret){revealed=false;SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);if(buttons.contains(Reveal))SetWindowTextW(buttons[Reveal],setupMail?L"Показать пароль приложения":L"Показать API-ключ");InvalidateRect(secret,nullptr,TRUE);}hideGlass();if(launcher.visible)launcher.hide();if(frame.visible)frame.hide();if(h)ShowWindow(h,SW_HIDE);}
void HellyPanel::place(const RECT& r){
 if(!h)return;if(owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h)){hideNative();return;}
 const auto d=owner->dpi;
 const int inset=std::lround(paneInset(r,d)*d);
 const int widthPx=std::max(1,int(std::lround(panelWidth(r,d)*d)));
 if(reserve(r)>0){
  POINT origin{};ClientToScreen(owner->h,&origin);
  const int x=origin.x+r.right-inset-widthPx;
  const int y=origin.y+inset;
  // Preserve the dock center even on a narrow window. Only when its
  // interactive silhouette would intersect the pane, keep the pane above it.
  const int dockPad=std::lround(Compact::margin*owner->dockFactor*d);
  const int gap=std::lround(Compact::gap*d);
  int paneBottom=origin.y+r.bottom-inset;
  if(owner->dockScreen.right-dockPad+gap>x)
   paneBottom=std::min(paneBottom,int(owner->dockScreen.top)+dockPad-gap);
  const int heightPx=std::max(1,paneBottom-y);
  const bool resized=formWidth!=widthPx||formHeight!=heightPx||fontDpi!=d;
  if(resized){
   const auto corner=std::lround(2*paneRadius*d);
   auto region=CreateRoundRectRgn(0,0,widthPx+1,heightPx+1,corner,corner);
   if(region&&!SetWindowRgn(h,region,FALSE))DeleteObject(region);
  }
  // Keep the entire window within the host during the reveal. Its own
  // background samples the live DWM backdrop, never the browser's pixels.
  RECT outer{x-inset,y-inset,x+widthPx+inset,y+heightPx+inset};
  const FRect body=box(inset/d,inset/d,widthPx/d,heightPx/d);
  const auto p=owner->colors;auto mode=p.mode;
  const bool ready=frame.begin(outer,d,mode,{{body,paneRadius}});
  if(ready){
   auto& layer=frame.canvas;
   layer.shadows.push_back({body,paneRadius,inset/d,true});
   layer.rect(body,p.paper,paneRadius,p.contrast?1.f:.15f);
   layer.outline(pad(body,-.65f),p.ink,paneRadius+.65f,.9f,p.contrast?1.f:.12f);
   if(!frame.present({},BYTE(std::lround(slide*255)))){frame.hide();mode=Material::opaque;}
  }else{frame.hide();mode=Material::opaque;}
  const float transparency=std::clamp(p.transparency*.01f,0.f,1.f);
  const float alpha=p.contrast||mode==Material::opaque?1.f:1.f-transparency*(mode==Material::glass?.30f:.16f);
  paneAlpha=BYTE(std::lround(255*alpha*slide));
  SetLayeredWindowAttributes(h,0,paneAlpha,LWA_ALPHA);
  SetWindowPos(h,nullptr,x,y,widthPx,heightPx,SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_NOZORDER);
  if(frame.visible&&GetWindow(h,GW_HWNDNEXT)!=frame.h)
   SetWindowPos(frame.h,h,0,0,0,0,SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER);
  if(resized||formScale!=unit(*this))refresh();
 }else{
  ShowWindow(h,SW_HIDE);if(frame.visible)frame.hide();
 }
 if(open||slide>.001f){if(launcher.visible)launcher.hide();if(open&&slide>=.999f)drawGlass();else hideGlass();}else {hideGlass();drawLauncher();}
}
void HellyPanel::drawLauncher(){
 if(!h||!owner||!owner->alive||open||slide>.001f||owner->pageFullscreen||owner->layer!=Panel::none||IsIconic(owner->h)||!IsWindowVisible(owner->h)){if(launcher.visible)launcher.hide();return;}
 POINT pos{};ClientToScreen(owner->h,&pos);
 const float u=unit(*this),s=owner->dpi*u;
 const float x=owner->client.right/owner->dpi-2*margin(*this)-(Compact::diameter+Compact::margin)*u;
 const float y=owner->client.bottom/owner->dpi-2*margin(*this)-(Compact::diameter+Compact::margin)*u;
 RECT r=pixel(box(x,y,Compact::high*u,Compact::high*u),owner->dpi);OffsetRect(&r,pos.x,pos.y);
 auto p=owner->colors;FRect base=box(Compact::margin,Compact::margin,Compact::diameter,Compact::diameter);DockState state;
 state.pulled=launcherMotion.piece;state.lift=launcherMotion.touch.x;state.pullX=launcherMotion.x.x;state.pullY=launcherMotion.y.x;
 state.grabX=(launcher.dragStart.x-r.left)/s;state.grabY=(launcher.dragStart.y-r.top)/s;
 auto shape=stretchControl(base,state);float radius=height(shape)*.5f;
 if(!launcher.begin(r,s,p.mode,{{pad(shape,.35f),radius-.35f}}))return;
 launcher.optics=[state,shape,base,mode=p.mode](Canvas& c){refractCapsule(c,shape,base,state,mode);};
 auto& c=launcher.canvas;c.rt->Clear(D2D1::ColorF(0x000000,0.f));auto tab=owner->tabs.active();bool home=p.dark&&tab&&!parse(tab->url)&&!tab->loading&&!tab->failed;c.surface(shape,p,false,home,1.f);
 drawHellyMascot(c,pad(shape,4.5f+pressAmount),*this,p);
 if(launcher.focus==Launch&&launcher.keyboard)c.outline(pad(shape,2),keyFocusInk(p),radius-2,p.contrast?2.f:1.2f,.75f);

 launcher.present({{Launch,base,L"Хелли — открыть чат"}});
}
bool HellyPanel::glassOwns(int id)const{
 if(id==Dismiss||id==SettingsButton||id==Reset||id==ReturnChat)return glassHeader.visible;
 return glassFooter.visible&&(id==AttachPage||id==Dictate||id==Send||id==Approve||id==Decline||id==ContinueTask||id==CopyFailed||
    id==OpenChatGPT||id==ModeAPI||id==ModeMail||id==ModeGoogle||id==ImportGoogle||id==ConnectGoogle||id==Advanced||id==ProviderRouter||id==ProviderOther||id==SaveConfig);
}
void HellyPanel::drawGlass(){
 if(!h||!owner||!open||slide<.999f||owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h)){
  hideGlass();return;
 }
 const auto d=owner->dpi;RECT px{};GetClientRect(h,&px);
 const float w=float(px.right)/d,ht=float(px.bottom)/d;if(w<100||ht<100)return;
 const auto palette=owner->colors;auto tab=owner->tabs.active();
 const bool home=palette.dark&&tab&&!parse(tab->url)&&!tab->loading&&!tab->failed;
 const bool wasHeader=glassHeader.visible,wasFooter=glassFooter.visible;
 struct Piece{int id;FRect r;};
 auto nativeEnabled=[&](int id){auto it=buttons.find(id);return it!=buttons.end()&&IsWindowEnabled(it->second);};
 auto motionState=[&](int id){DockState state;state.pulled=controlMotion.piece==id?id:0;state.lift=state.pulled?controlMotion.touch.x:0;state.pullX=state.pulled?controlMotion.x.x:0;state.pullY=state.pulled?controlMotion.y.x:0;return state;};
 auto shape=[&](int id,FRect r,float){return stretchControl(r,motionState(id));};
 auto live=[&](Floating& plate,std::vector<Piece>& parts,float y,float htLocal,auto render){
  if(parts.empty()){plate.hide();return;}
  POINT screen{};ClientToScreen(h,&screen);auto rect=pixel(box(0,y,w,htLocal),d);OffsetRect(&rect,screen.x,screen.y);
  auto p=palette;std::vector<std::pair<FRect,float>> masks;
  for(auto& piece:parts){
   piece.r.top-=y;piece.r.bottom-=y;const float radius=height(piece.r)*.5f;
   masks.emplace_back(pad(piece.r,.35f),radius-.35f);
  }
  if(!plate.begin(rect,d,p.mode,masks)){plate.hide();return;}
  auto& c=plate.canvas;c.rt->Clear(D2D1::ColorF(0u,0.f));
  for(auto& piece:parts){
   // The exact original Ferari material, sharing transparency, tint, opaque
   // fallback, specular arcs and layered shadows with Window::drawBar.
   c.surface(piece.r,p,false,home,1.f);
   render(c,p,piece,y);
  }
  std::vector<std::pair<DockState,FRect>> lenses;
  for(auto& piece:parts){auto st=motionState(piece.id==Composer&&controlMotion.piece==Send?Send:piece.id);if(st.pulled){st.grabX=(touchStart.x-rect.left)/d;st.grabY=(touchStart.y-rect.top)/d;lenses.push_back({st,piece.r});}}
  plate.optics=[lenses,mode=p.mode](Canvas& c){for(auto& [st,face]:lenses)refractCapsule(c,face,face,st,mode);};
  if(!plate.present({}))plate.hide();
 };
 const auto status=(setup||waitingInline()||waitingVisibility>.001f)?Str{}:statusText();
 const auto head=headerGeometry(*this,w,!status.empty());
 std::vector<Piece> header{{setup?0:SettingsButton,head.identity},{Dismiss,shape(Dismiss,head.close,0)}};
 if(!setup){header.push_back({Reset,shape(Reset,head.reset,0)});}
 else if(configured)header.push_back({ReturnChat,shape(ReturnChat,head.reset,0)});
 live(glassHeader,header,0,headerHeight,[&](Canvas& c,const Palette& p,const Piece& part,float){
  auto r=part.r;auto fg=p.glassInk();
  if(part.id==0||part.id==SettingsButton){
   if(part.id==SettingsButton){
    drawIdentity(c,r,*this,p);
    if((keyboardFocus||p.contrast)&&GetFocus()==buttons[SettingsButton])c.outline(pad(r,2),keyFocusInk(p),height(r)*.5f-2,p.contrast?2.f:1.2f,.75f);
   }else c.text(advanced?L"Подключение":configured?L"Настройки":L"Хелли",r,15.5f,fg,550,1);
  }else{
   auto icon=part.id==ReturnChat?Icon::chevronBack:part.id==Dismiss?Icon::close:Icon::compose;
   c.symbol(icon,midX(r),midY(r),symbolInk(p,nativeEnabled(part.id)),(part.id==Dismiss?20.f:22.f)*unit(*this));
   if((keyboardFocus||p.contrast)&&GetFocus()==buttons[part.id])c.outline(pad(r,2),keyFocusInk(p),height(r)*.5f-2,p.contrast?2.f:1.2f,.75f);
  }
 });
 std::vector<Piece> footer;
 const auto g=footerGeometry(*this,w,ht);
 const auto setupLayout=setupGeometry(*this,w,ht,advanced,router(readEdit(endpoint)));
 if(setup){
  if(googleAvailable()&&!advanced){footer.push_back({ModeAPI,shape(ModeAPI,setupLayout.modeAPI,0)});if(mailEnabled)footer.push_back({ModeMail,shape(ModeMail,setupLayout.modeMail,0)});footer.push_back({ModeGoogle,shape(ModeGoogle,setupLayout.modeGoogle,0)});}
  if(setupOAuth){footer.push_back({ImportGoogle,setupLayout.keyField});footer.push_back({ConnectGoogle,setupLayout.provider});}
  if(!setupMail)footer.push_back({Advanced,shape(Advanced,setupLayout.provider,1.5f)});
  if(advanced){footer.push_back({ProviderRouter,shape(ProviderRouter,setupLayout.segmentLeft,1.f)});footer.push_back({ProviderOther,shape(ProviderOther,setupLayout.segmentRight,1.f)});}
  footer.push_back({SaveConfig,shape(SaveConfig,setupLayout.cta,1.5f)});
 }else{
  footer.push_back({AttachPage,shape(AttachPage,g.attachButton,2)});
  footer.push_back({Composer,shape(controlMotion.piece==Send?Send:Composer,g.composer,0)});
  auto add=[&](int id,FRect r){if(width(r)>0&&height(r)>0)footer.push_back({id,shape(id,r,1.5f)});};
  if(awaitingApproval()){add(Approve,g.approveButton);add(Decline,g.declineButton);}
  else{add(ContinueTask,g.continueButton);add(CopyFailed,g.copyButton);add(OpenChatGPT,g.chatGPTButton);}
 }
 float top=ht,lower=0;for(auto& part:footer){top=std::min(top,part.r.top);lower=std::max(lower,part.r.bottom);}
 top=std::max(0.f,top-10.f);lower=std::min(ht,lower+10.f);
 live(glassFooter,footer,top,std::max(1.f,lower-top),[&](Canvas& c,const Palette& p,const Piece& part,float y){
  const auto r=part.r;Color fg=p.glassInk();
  const bool enabled=part.id==Composer||nativeEnabled(part.id);
  if(!enabled&&part.id!=Composer)fg=p.contrast?p.muted:mix(fg,0x808080,.56f);
  const float radius=height(r)*.5f;
  if(part.id==Composer){
   // Only the text layer sits above the capsule. There is no inset plate.
   auto send=g.sendButton;send.top-=y;send.bottom-=y;
   auto mic=g.mic;mic.top-=y;mic.bottom-=y;
   c.symbol(Icon::microphone,midX(mic),midY(mic),symbolInk(p,nativeEnabled(Dictate)),21*unit(*this));
   if((keyboardFocus||p.contrast)&&GetFocus()==buttons[Dictate])c.circle(midX(mic),midY(mic),15,p.focus,1.5f);
   const bool on=nativeEnabled(Send);const Color fill=sendFill(p,on);
   c.circle(midX(send),midY(send),diameter(*this)*.34375f,fill);
   c.symbol(busy()?Icon::stop:Icon::send,midX(send),midY(send),on||!p.contrast?onPrimary(p):p.muted,22.f*unit(*this));
   if((keyboardFocus||p.contrast)&&(GetFocus()==composer||GetFocus()==buttons[Send]))c.outline(pad(r,2),keyFocusInk(p),radius-2,p.contrast?2.f:1.2f,.75f);
  }else if(part.id==AttachPage){
   c.symbol(attach?Icon::check:Icon::add,midX(r),midY(r),symbolInk(p,enabled),22.f*unit(*this));
  }else if(part.id==Advanced){
   auto u=parse(trim(readEdit(endpoint)));bool isRouter=router(readEdit(endpoint));Str provider=isRouter?L"OpenRouter":u?u->host+u->port:L"Другой API";
   Str name=trim(readEdit(model));if(name.empty())name=L"Выберите модель";
   drawProvider(c,r,p,provider,name,advanced,enabled);
  }else{
   bool primary=part.id==SaveConfig||part.id==Approve||(part.id==ConnectGoogle&&!oauth.connected()&&!oauthOperation);
   bool selected=(part.id==ModeAPI&&!setupMail)||(part.id==ModeMail&&setupMail&&!setupOAuth)||(part.id==ModeGoogle&&setupOAuth)||(part.id==ProviderRouter&&router(readEdit(endpoint)))||(part.id==ProviderOther&&!router(readEdit(endpoint)));
   if(enabled&&(primary||selected)){auto inner=pad(r,3.f);c.rect(inner,accentFill(p),height(inner)*.5f);fg=onPrimary(p);}
   Str label=part.id==ModeAPI?L"API":part.id==ModeMail?L"Пароль":part.id==ModeGoogle?L"Google":part.id==ImportGoogle?(oauth.clientId.empty()?L"Выбрать JSON":L"JSON выбран"):part.id==ConnectGoogle?(oauthOperation?L"Отменить":oauth.connected()?L"Отключить Google":L"Войти в Google"):part.id==SaveConfig?(configured?L"Сохранить":L"Подключить"):part.id==Approve?(approvalNeedsDetails(*this,w,ht)?L"Подробнее":L"Разрешить"):
      part.id==Decline?L"Отмена":part.id==ProviderRouter?L"OpenRouter":part.id==ProviderOther?L"Другой API":
      part.id==CopyFailed?L"Копировать запрос":part.id==OpenChatGPT?L"Открыть ChatGPT":!pendingResumeNonce.empty()?L"Восстановить ответ":lastRequestFailed?L"Повторить":L"Продолжить";
   if(part.id==ContinueTask){
    c.symbol(!pendingResumeNonce.empty()?Icon::search:lastRequestFailed?Icon::reload:Icon::forward,r.left+20,midY(r),symbolInk(p,enabled),14);
    c.text(label,box(r.left+35,r.top,width(r)-43,height(r)),12.5f,fg,550);
   }else c.text(label,r,primary?14.f:part.id==CopyFailed||part.id==OpenChatGPT?12.f:13.f,fg,550,1);
  }
  if((keyboardFocus||p.contrast)&&part.id!=Composer&&buttons.contains(part.id)&&GetFocus()==buttons[part.id])c.outline(pad(r,2),keyFocusInk(p),radius-2,p.contrast?2.f:1.2f,.75f);
 });
 positionEditor();
 if(wasHeader!=glassHeader.visible||wasFooter!=glassFooter.visible){
  InvalidateRect(h,nullptr,FALSE);for(auto [id,b]:buttons)InvalidateRect(b,nullptr,FALSE);
 }
}
namespace {
constexpr int GoogleReviewText=9011,GoogleReviewAllow=9012,GoogleReviewMeta=9013,GoogleReviewScope=9014;
struct GoogleReviewDialog {
 std::shared_ptr<helly::Job> active;HWND parent{},text{},allow{},deny{},meta{},scope{};HFONT font{};
 Str review,allowLabel,denyLabel,metadata;UINT dpi=96;
 int logical(int v)const{return MulDiv(v,int(dpi),96);}
 void layout(HWND dialog){
  RECT r{};GetClientRect(dialog,&r);int w=r.right,h=r.bottom;
  const int m=logical(18),gap=logical(10),header=logical(46),footer=logical(30),buttons=logical(58);
  int bottom=h-m-buttons,scopeTop=bottom-gap-footer,bodyTop=m+header+gap;
  int usable=std::max(1,w-2*m),half=std::max(1,(usable-gap)/2);
  MoveWindow(meta,m,m,usable,header,TRUE);
  MoveWindow(text,m,bodyTop,usable,std::max(1,scopeTop-gap-bodyTop),TRUE);
  MoveWindow(scope,m,scopeTop,usable,footer,TRUE);
  MoveWindow(deny,m,bottom,half,buttons,TRUE);
  MoveWindow(allow,m+half+gap,bottom,usable-half-gap,buttons,TRUE);
 }
};
Str plainReviewText(const Str& question,const Str& message){
 Str result;result.reserve(question.size()+message.size()+16);
 auto append=[&](const Str& value){for(size_t i=0;i<value.size();++i){auto ch=value[i];if(ch==L'\r'){result+=L"\r\n";if(i+1<value.size()&&value[i+1]==L'\n')++i;}else if(ch==L'\n')result+=L"\r\n";else result+=ch;}};
 append(question);result+=L"\r\n\r\n";append(message);return result;
}
INT_PTR CALLBACK googleReviewProc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp){
 auto state=reinterpret_cast<GoogleReviewDialog*>(GetWindowLongPtrW(dialog,DWLP_USER));
 using D=helly::Job::GoogleApprovalDecision;
 if(msg==WM_INITDIALOG){
  state=reinterpret_cast<GoogleReviewDialog*>(lp);SetWindowLongPtrW(dialog,DWLP_USER,reinterpret_cast<LONG_PTR>(state));
  SetWindowTextW(dialog,L"Подтверждение Google");
  state->dpi=GetDpiForWindow(dialog);if(!state->dpi)state->dpi=96;
  state->font=CreateFontW(-state->logical(15),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,typeface());
  auto child=[&](DWORD ex,const wchar_t* cls,const Str& value,DWORD style,int id){
   HWND c=CreateWindowExW(ex,cls,value.c_str(),WS_CHILD|WS_VISIBLE|style,0,0,1,1,dialog,(HMENU)(INT_PTR)id,GetModuleHandleW(nullptr),nullptr);
   if(c)SendMessageW(c,WM_SETFONT,(WPARAM)(state->font?state->font:GetStockObject(DEFAULT_GUI_FONT)),FALSE);
   return c;
  };
  state->meta=child(0,L"STATIC",state->metadata,SS_LEFT,GoogleReviewMeta);
  state->text=child(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_TABSTOP|WS_VSCROLL|ES_MULTILINE|ES_AUTOVSCROLL|ES_READONLY|ES_NOHIDESEL,GoogleReviewText);
  state->scope=child(0,L"STATIC",L"Разрешение действует только на эту операцию. Для чтения всего запроса прокрутите текст.",SS_LEFT,GoogleReviewScope);
  state->deny=child(0,L"BUTTON",state->denyLabel,WS_TABSTOP|BS_DEFPUSHBUTTON|BS_MULTILINE,IDNO);
  state->allow=child(0,L"BUTTON",state->allowLabel,WS_TABSTOP|BS_PUSHBUTTON|BS_MULTILINE,GoogleReviewAllow);
  if(!state->meta||!state->text||!state->scope||!state->allow||!state->deny){EndDialog(dialog,IDCANCEL);return TRUE;}
  SendMessageW(state->text,EM_SETLIMITTEXT,140000,0);
  if(!SetWindowTextW(state->text,state->review.c_str())||size_t(GetWindowTextLengthW(state->text))!=state->review.size()){
   EndDialog(dialog,IDCANCEL);return TRUE;
  }
  SendMessageW(state->text,EM_SETSEL,0,0);SendMessageW(state->text,EM_SCROLLCARET,0,0);
  MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(state->parent,MONITOR_DEFAULTTONEAREST),&monitor);
  auto work=monitor.rcWork;int width=std::min(state->logical(720),std::max(1,int(work.right-work.left)-state->logical(16)));
  int height=std::min(state->logical(570),std::max(1,int(work.bottom-work.top)-state->logical(16)));
  SetWindowPos(dialog,HWND_TOP,work.left+(work.right-work.left-width)/2,work.top+(work.bottom-work.top-height)/2,width,height,SWP_NOACTIVATE);
  state->layout(dialog);SendMessageW(dialog,DM_SETDEFID,IDNO,0);SetFocus(state->deny);
  SetTimer(dialog,1,100,nullptr);return FALSE;
 }
 if(!state)return FALSE;
 switch(msg){
 case WM_SIZE:if(state->text)state->layout(dialog);return TRUE;
 case WM_GETMINMAXINFO:{auto limits=reinterpret_cast<MINMAXINFO*>(lp);limits->ptMinTrackSize={state->logical(390),state->logical(320)};return TRUE;}
 case WM_TIMER:
  if(state->active->cancelled||state->active->googleDecision.load()!=D::pending||!IsWindow(state->parent)||IsIconic(state->parent)||!IsWindowVisible(state->parent))EndDialog(dialog,IDCANCEL);
  return TRUE;
 case WM_COMMAND:
  if(LOWORD(wp)==IDCANCEL){EndDialog(dialog,IDCANCEL);return TRUE;}
  if(HIWORD(wp)==BN_CLICKED&&((LOWORD(wp)==GoogleReviewAllow&&reinterpret_cast<HWND>(lp)==state->allow)||(LOWORD(wp)==IDNO&&reinterpret_cast<HWND>(lp)==state->deny))){
   const bool pending=!state->active->cancelled&&state->active->googleDecision.load()==D::pending;
   EndDialog(dialog,pending?LOWORD(wp):IDCANCEL);return TRUE;
  }
  break;
 case WM_CLOSE:EndDialog(dialog,IDCANCEL);return TRUE;
 case WM_NCDESTROY:KillTimer(dialog,1);if(state->font){DeleteObject(state->font);state->font=nullptr;}break;
 }
 return FALSE;
}
INT_PTR googleReviewModal(HINSTANCE module,GoogleReviewDialog& state){
 // Empty, DWORD-aligned standard DLGTEMPLATE; native controls are created
 // during WM_INITDIALOG so text length never changes window/button geometry.
 constexpr DWORD style=WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_THICKFRAME|DS_MODALFRAME|DS_CENTER;
 alignas(DWORD) WORD form[]={WORD(style&0xffff),WORD(style>>16),0,0,0,0,0,400,300,0,0,0};
 return DialogBoxIndirectParamW(module,reinterpret_cast<const DLGTEMPLATE*>(form),state.parent,googleReviewProc,reinterpret_cast<LPARAM>(&state));
}
}
void HellyPanel::showGoogleApproval(){
 using Decision=helly::Job::GoogleApprovalDecision;
 auto active=job;if(!active||oauthOperation||googleApprovalShowing||active->googleDecision.load()!=Decision::pending)return;
 Str message,question,yes,no,tool;
 {std::lock_guard lock(active->googleApprovalMutex);message=active->googleApprovalMessage;question=active->googleApprovalQuestion;
  yes=active->googleAllowLabel;no=active->googleDenyLabel;tool=active->googleTool;}
 // Backend bounds: complete 65,536 UTF-16 code-unit message plus 300-unit
 // question, never truncated. Plain native read-only control, not HTML.
 auto hasNul=[](const Str& s){return s.find(L'\0')!=Str::npos;};
 Decision expected=Decision::pending;
 if(message.size()>65536||question.empty()||question.size()>300||tool.empty()||tool.size()>120||yes.empty()||no.empty()||yes.size()>100||no.size()>100||
    hasNul(message)||hasNul(question)||hasNul(tool)||hasNul(yes)||hasNul(no)){
  active->googleDecision.compare_exchange_strong(expected,Decision::cancel);return;
 }
 if(!open||owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h)){
  active->googleDecision.compare_exchange_strong(expected,Decision::cancel);return;
 }
 GoogleReviewDialog state;state.active=active;state.parent=owner->h;
 state.review=plainReviewText(question,message);
 // Keep source labels readable as data, but do not let an external label
 // redefine the meaning of the user's actual approval controls.
 state.review+=plainReviewText(L"\r\n\r\nМетки вариантов Google:",L"ALLOW_ONCE: "+yes+L"\r\nDENY_ONCE: "+no);
 state.allowLabel=L"Разрешить один раз";state.denyLabel=L"Не разрешать";
 state.metadata=L"Операция Google: "+tool+L"\r\nМост: helly@example.invalid";
 googleApprovalShowing=true;
 const auto button=googleReviewModal(owner->app.instance,state);
 googleApprovalShowing=false;
 if(job==active&&!active->cancelled){expected=Decision::pending;
  const auto answer=button==GoogleReviewAllow?Decision::allowOnce:button==IDNO?Decision::denyOnce:Decision::cancel;
  active->googleDecision.compare_exchange_strong(expected,answer);
 }
}

void HellyPanel::tick(ULONGLONG now){
 if(!h||!owner)return;advanceTask(now);advanceBatch(now);showGoogleApproval();if(IsIconic(owner->h)||!IsWindowVisible(owner->h))return;
 float target=open&&!owner->pageFullscreen?1.f:0.f;
 float dt=motionAt?std::clamp(float(now-motionAt)/1000.f,.001f,.05f):.016f;motionAt=now;
 if(std::abs(slide-target)>.0001f){if(owner->animation){opening.step(target, target?5.25f:4.05f,target?.805f:.93f,dt);slide=std::clamp(opening.x,0.f,1.f);if(std::abs(slide-target)<.008f){slide=target;opening.reset(target);}}else{opening.reset(target);slide=target;}
 owner->layout(false);owner->app.wake();if(slide==1.f&&open&&(!owns(GetFocus())||!IsWindowVisible(GetFocus())))SetFocus(setup?secret:composer);}
 if(!busy()&&proposed.empty()&&(mood==Success||mood==Error)&&now-stateSince>3400)setMood(Idle);
 const float levelTarget=levelPreview>=0?levelPointer:float(config.level);
 const float liftTarget=levelPreview>=0?1.f:0.f;
 bool levelMoving=false;
 if(!owner->animation||!levelMotionReady){levelPosition.reset(levelTarget);levelLift.reset(liftTarget);levelMotionReady=true;}
 else { levelMoving=levelPosition.step(levelTarget,levelPreview>=0?12.f:4.8f,.88f,dt);
        levelMoving=levelLift.step(liftTarget,8.5f,.79f,dt)||levelMoving; }
 auto picker=buttons.find(LevelPicker);
 if(picker!=buttons.end()&&IsWindowVisible(picker->second)&&open&&!setup){
  const bool particles=owner->animation&&!owner->colors.contrast&&expandedLevel(*this);
  if(particles){levelParticleTime+=dt;if(levelParticleTime>3600.f)levelParticleTime=0.f;}
  if(!owner->animation)levelParticleTime=0.f;
  if(levelMoving||(particles&&now>=levelParticleFrame)){
   InvalidateRect(picker->second,nullptr,FALSE);levelParticleFrame=now+33;
  }
  if(levelMoving)owner->app.wake();
 }
 if(levelCollapseAt&&now>=levelCollapseAt){levelCollapseAt=0;levelExpanded=false;if(open&&!setup)refresh();}
 const float scale=owner->dpi*unit(*this);
 launcherMotion.step(launcher.pressed,launcher.pressedAt,(launcher.pointer.x-launcher.dragStart.x)/scale,(launcher.pointer.y-launcher.dragStart.y)/scale,false,false,dt,!owner->animation);
 POINT pointer{};GetCursorPos(&pointer);controlMotion.step(touchId,touchAt,(pointer.x-touchStart.x)/scale,(pointer.y-touchStart.y)/scale,false,false,dt,!owner->animation);
 pressAmount=std::clamp(launcherMotion.touch.x,0.f,1.f);
 if(now>=nextFrame){nextFrame=now+33;if(open&&slide>=.999f)drawGlass();if(owner->animation&&(open||launcher.visible))owner->app.wake();if(owner->animation&&slide>.001f&&IsWindowVisible(h))InvalidateRect(h,nullptr,FALSE);else if(launcher.visible&&owner->animation)drawLauncher();else if(busy()&&open)InvalidateRect(h,nullptr,FALSE);}
}
void HellyPanel::setMood(int n){if(mood!=n){mood=n;stateSince=GetTickCount64();}if(h)InvalidateRect(h,nullptr,FALSE);if(owner)owner->app.wake();}
bool HellyPanel::waitingInline()const{
 return !setup&&busy()&&!oauthOperation&&!googleApprovalShowing&&
  (!job||(!job->cancelled&&job->googleDecision.load()!=helly::Job::GoogleApprovalDecision::pending));
}
Str HellyPanel::waitingLabel()const{
 if(!waitingInline())return {};
 if(batchActive)return L"Выполняю "+std::to_wstring(std::min(batchDone+1,batchTotal))+L" из "+std::to_wstring(batchTotal)+L"…";
 // Inline status is a live state, not an additional chat message. Only
 // show completed readings that are backed by actual public-source evidence.
 if(retryQueued)return L"Жду доступности API…";
 if(job&&!conversation.empty()&&conversation.back().taskInternal&&
    conversation.back().text.starts_with(L"[Public research synthesis]"))
  return L"Сравниваю источники…";
 if(!job){
  if(snapshot)return L"Читаю страницу…";
  if(waitNavigation)return researchSources.empty()?L"Открываю страницу…":
    L"Прочитано: "+std::to_wstring(researchSources.size())+L" · ищу ещё…";
  if(interactionStage||semanticStage||popularStage==2)return L"Проверяю результат…";
  if(autoQueued||runningAction)return L"Выполняю действие…";
  if(!researchSources.empty())return L"Прочитано: "+std::to_wstring(researchSources.size())+L" · ищу ещё…";
  return L"Работаю…";
 }
 switch(job->stage.load()){
 case helly::Job::Stage::connecting:return L"Подключаюсь…";
 case helly::Job::Stage::sending:return config.mode==helly::Mode::mail?L"Отправляю письмо…":L"Думаю…";
 case helly::Job::Stage::receiving:return L"Получаю ответ…";
 case helly::Job::Stage::waiting:return config.mode==helly::Mode::mail?L"Жду ответ…":L"Думаю…";
 default:return L"Думаю…";
 }
}
Str HellyPanel::statusText()const{
 if(job&&(job->googleDecision.load()==helly::Job::GoogleApprovalDecision::pending||googleApprovalShowing))return L"На подтверждении";
 if(waitNavigation)return L"Загружаю страницу…";if(popularStage==2)return L"Проверяю популярные видео…";if(interactionStage||semanticStage)return L"Проверяю состояние действия…";if(retryQueued)return L"Жду доступность API…";if(autoQueued||continueQueued)return L"Продолжаю задачу…";
 if(setup)return L"Подключение API";if(snapshot)return L"Читаю страницу…";if(runningAction)return L"Выполняю действие…";
 if(job){switch(job->stage.load()){case helly::Job::Stage::connecting:return L"Подключаюсь…";case helly::Job::Stage::sending:return L"Отправляю запрос…";case helly::Job::Stage::waiting:return config.mode==helly::Mode::mail?L"Жду ответ по почте…":L"Обдумываю…";case helly::Job::Stage::receiving:return L"Получаю ответ…";default:return L"Резервная модель…";}}
 if(awaitingApproval())return L"На подтверждении";return L"";
}
void HellyPanel::refresh(){
 if(!h||!owner)return;
 RECT r{};GetClientRect(h,&r);formWidth=r.right;formHeight=r.bottom;formScale=unit(*this);
 const float d=owner->dpi,w=float(r.right)/d,ht=float(r.bottom)/d;
 if(w<100||ht<100)return;
 const auto p=owner->colors;
 const bool colorsChanged=!nativePalette||*nativePalette!=p;nativePalette=p;
 if(baseBrush)DeleteObject(baseBrush);baseBrush=CreateSolidBrush(native(pageFace(p)));
 if(fieldBrush)DeleteObject(fieldBrush);fieldBrush=CreateSolidBrush(native(p.editFace()));
 if(composerBrush)DeleteObject(composerBrush);composerBrush=CreateSolidBrush(native(composerFace(p)));
 if(fontDpi!=d||!font){
  if(font)DeleteObject(font);font=CreateFontW(-std::lround(15.5f*d),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH|FF_DONTCARE,typeface());
  fontDpi=d;for(auto c:{endpoint,model,fallback,secret,googleOwner}){
   SendMessageW(c,WM_SETFONT,(WPARAM)font,TRUE);
   SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
  }
 }
 HWND old=GetFocus();
 // Reconcile desired controls against the previous layout. In particular a
 // mode change must not hide/show the unchanged header and footer buttons:
 // that exposes the native HWND's erased background for a compositor frame.
 std::vector<HWND> desired;
 auto shown=[](HWND child){return child&&(GetWindowLongPtrW(child,GWL_STYLE)&WS_VISIBLE)!=0;};
 if(setup)inputGlass.hide();
 auto put=[&](HWND c,FRect b,bool enabled=true){
  if(!c||width(b)<=0||height(b)<=0)return;
  desired.push_back(c);
  auto px=pixel(b,d);RECT previous{};GetWindowRect(c,&previous);
  MapWindowPoints(HWND_DESKTOP,h,reinterpret_cast<POINT*>(&previous),2);
  const bool visible=shown(c);
  if(!visible||!EqualRect(&previous,&px)){
   SetWindowPos(c,nullptr,px.left,px.top,px.right-px.left,px.bottom-px.top,
       SWP_NOACTIVATE|SWP_NOZORDER|(visible?0:SWP_SHOWWINDOW));
   InvalidateRect(c,nullptr,FALSE);
  }
  if((IsWindowEnabled(c)!=FALSE)!=enabled)EnableWindow(c,enabled);
 };
 auto setLabel=[](HWND child,const wchar_t* label){if(child&&readEdit(child)!=label)SetWindowTextW(child,label);};
 auto btn=[&](int id,FRect b,bool enabled=true){put(buttons[id],b,enabled);};
 auto head=headerGeometry(*this,w,false);btn(Dismiss,head.close);
 if(setup){
  const auto g=setupGeometry(*this,w,ht,advanced,router(readEdit(endpoint)));
  if(configured)btn(ReturnChat,head.reset,!busy()&&!oauthOperation);
  if(showSlots(*this)){
   std::vector<int> slots;int available=-1;
   for(int i=0;i<helly::Config::profileCount;++i){
    if(i==draftProfile||!config.profile(i).key.empty())slots.push_back(i);
    else if(available<0)available=i;
   }
   if(available>=0)slots.push_back(available);
   const float removeWidth=height(g.slots),space=Compact::gap;
   const float step=(width(g.slots)-removeWidth)/float(slots.size());
   for(size_t n=0;n<slots.size();++n){
    const int i=slots[n];const auto profile=config.profile(i);
    auto label=L"Ключ "+std::to_wstring(i+1)+(profile.key.empty()?L" · добавить":L" · "+profile.model);
    if(i==draftProfile)label+=L" · выбран";
    setLabel(buttons[KeyFirst+i],label.c_str());
    btn(KeyFirst+i,box(g.slots.left+step*n,g.slots.top,step-space,height(g.slots)));
   }
   btn(EraseKey,box(g.slots.right-removeWidth,g.slots.top,removeWidth,height(g.slots)),!config.profile(draftProfile).key.empty());
   setLabel(buttons[EraseKey],confirmErase==draftProfile?L"Подтвердить удаление":L"Удалить выбранный ключ");
  }
  const float lineH=std::max(16.f,editLineHeight(font)/d);
  auto editIn=[&](HWND c,FRect f,float right=Compact::fieldPadding,bool enabled=true){
   const float left=f.left+Compact::fieldPadding;
   put(c,box(left,midY(f)-lineH*.5f,f.right-right-left,lineH),enabled);
  };
  const auto k=g.keyField;
  if(!setupOAuth){
   editIn(secret,k,height(k));
   btn(Reveal,box(k.right-height(k),k.top,height(k),height(k)));
  }
  if(googleAvailable()&&!advanced){btn(ModeAPI,g.modeAPI,!busy());if(mailEnabled)btn(ModeMail,g.modeMail,!busy());btn(ModeGoogle,g.modeGoogle,!busy());}
  if(setupOAuth){editIn(googleOwner,g.ownerField,Compact::fieldPadding,!busy());SendMessageW(googleOwner,EM_SETREADONLY,oauth.connected(),0);btn(ImportGoogle,g.keyField,!busy()&&!oauth.connected());btn(ConnectGoogle,g.provider,oauthOperation||(!busy()&&!oauth.clientId.empty()&&(oauth.connected()||oauthDraftValid())));}
  if(!setupMail)btn(Advanced,g.provider);
  if(advanced&&!setupMail){
   btn(ProviderRouter,g.segmentLeft);btn(ProviderOther,g.segmentRight);
   editIn(model,g.modelField);if(g.isRouter)editIn(fallback,g.otherField);else editIn(endpoint,g.otherField);
  }
  if(accessSettings(*this)){
   const bool enabled=accessSettingsEnabled(*this);
   btn(AutoContext,g.autoContext,enabled);btn(AutoActions,g.autoActions,enabled);btn(FullMode,g.fullMode,enabled);
   setLabel(buttons[AutoContext],config.autoContext?L"Контекст страниц включён; нажмите, чтобы выключить":L"Контекст страниц выключен; нажмите, чтобы включить");
   setLabel(buttons[AutoActions],config.safeAutonomy?L"Автодействия включены; нажмите для ручного режима":L"Автодействия выключены; нажмите для автоматического режима");
   setLabel(buttons[FullMode],config.fullMode?L"Full Mode включён. До 30 минут, больше шагов; защита сохраняется. Нажмите, чтобы выключить":L"Full Mode выключен. Нажмите для длинных задач до 30 минут; также включатся контекст и безопасные автодействия");
  }
  btn(SaveConfig,g.cta,!busy()&&(!setupOAuth||oauthReady()));
  setLabel(buttons[Advanced],advanced?L"Скрыть дополнительные параметры":L"Параметры модели и провайдера");
 }else{
  btn(SettingsButton,head.settings,!busy()&&proposed.empty());setLabel(buttons[SettingsButton],L"Хелли — настройки подключения и доступа к браузеру");
  btn(Reset,head.reset,!busy()&&proposed.empty()&&!transcript.empty());
  auto g=footerGeometry(*this,w,ht);
  if((IsWindowEnabled(composer)!=FALSE)!=(!busy()&&proposed.empty()))EnableWindow(composer,!busy()&&proposed.empty());
  btn(AttachPage,g.attachButton,!busy()&&proposed.empty());
  btn(Dictate,g.mic,!busy()&&proposed.empty());
  btn(LevelPicker,g.level,!busy()&&proposed.empty());
  Str levelLabel=Str(L"Режим: ")+levelNames[int(config.level)]+L". Стрелки влево и вправо для выбора.";
  setLabel(buttons[LevelPicker],levelLabel.c_str());
  btn(Send,g.sendButton,(busy())||(proposed.empty()&&!busy()&&!trim(readEdit(composer)).empty()));
  if(awaitingApproval()){
   btn(Approve,g.approveButton,!busy());btn(Decline,g.declineButton,!busy());
  }else{
   btn(ContinueTask,g.continueButton,!busy());
   btn(CopyFailed,g.copyButton,!busy());btn(OpenChatGPT,g.chatGPTButton,!busy());
   btn(ReportResponse,g.reportButton,!busy());btn(PrivacyData,g.privacyButton,!busy());
  }
  setLabel(buttons[ContinueTask],pendingResumeNonce.empty()?L"Продолжить задачу":L"Восстановить ответ без отправки нового письма");
  setLabel(buttons[AttachPage],attach?L"Убрать контекст вкладок":L"Приложить страницу и вкладки");
  setLabel(buttons[Send],busy()?L"Остановить":L"Отправить сообщение");
 }
 auto hideUnused=[&](HWND c){if(shown(c)&&std::find(desired.begin(),desired.end(),c)==desired.end())ShowWindow(c,SW_HIDE);};
 for(auto [id,c]:buttons)hideUnused(c);
 for(auto c:{endpoint,model,fallback,secret,googleOwner})hideUnused(c);
 if(old&&old!=GetFocus()&&owns(old)&&IsWindowVisible(old)&&IsWindowEnabled(old))SetFocus(old);
 // Stable child rectangles still need a new backing bitmap after a theme or
 // material change. Repaint the native layers before presenting the glass.
 if(colorsChanged){
  for(auto child:desired)InvalidateRect(child,nullptr,FALSE);
  RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW|RDW_NOERASE);
 }
 if(open&&slide>=.999f)drawGlass();
 InvalidateRect(h,nullptr,FALSE);
}
void HellyPanel::composerChanged(){
 if(!owner||setup||!composer)return;
 keyboardFocus=false;const auto value=readEdit(composer);
 const bool nonempty=!trim(value).empty();
 const int explicitLines=1+static_cast<int>(std::count(value.begin(),value.end(),L'\n'));
 const int wrappedLines=(int)SendMessageW(composer,EM_GETLINECOUNT,0,0);
 int lines=nonempty?std::clamp(std::max(explicitLines,wrappedLines),1,3):1;
 if(lines!=composerLines){composerLines=lines;refresh();}
 auto b=buttons.find(Send);if(b!=buttons.end()){EnableWindow(b->second,(busy())||(!busy()&&proposed.empty()&&nonempty));InvalidateRect(b->second,nullptr,FALSE);}
}
ui::FRect HellyPanel::composerBounds()const{return owner?footerGeometry(*this,formWidth/owner->dpi,formHeight/owner->dpi).composer:ui::FRect{};}
void HellyPanel::positionEditor(){
 if(!owner||setup||!open||slide<.999f){inputGlass.hide();return;}
 auto d=owner->dpi;auto g=footerGeometry(*this,float(formWidth)/d,float(formHeight)/d);
 auto r=pixel(g.edit,d);POINT origin{};ClientToScreen(h,&origin);OffsetRect(&r,origin.x,origin.y);
 const auto p=owner->colors;const Color surface=p.editFace(),ink=p.glassInk();
 inputGlass.reposition(r,15.65f*d*unit(*this),surface,ink,std::clamp(composerLines,1,3));
 if(!inputGlass.visible())ShowWindow(inputGlass.window,SW_SHOWNOACTIVATE);
 if(!IsWindowVisible(composer))ShowWindow(composer,SW_SHOWNOACTIVATE);const bool enabled=!busy()&&proposed.empty();if((IsWindowEnabled(composer)!=FALSE)!=enabled)EnableWindow(composer,enabled);
}
void HellyPanel::append(bool user,Str s,bool notice,bool hidden,bool reportable){
 s=trim(s);if(s.empty())return;if(s.size()>16000)s.resize(16000);auto rich=(!user&&!notice&&!hidden)?helly::formatMessage(s):helly::RichText{};if(rich.spans.empty()&&rich.text==s)rich={};transcript.push_back({user,notice,std::move(s),hidden,std::move(rich),reportable&&!user&&!notice&&!hidden});
 // Internal diagnostics must not push conversation out of visible history.
 const auto count=std::count_if(transcript.begin(),transcript.end(),[&](const Bubble& b){return b.hidden==hidden;});
 if(count>100){int remove=20;std::erase_if(transcript,[&](const Bubble& b){if(b.hidden!=hidden||!remove)return false;--remove;return true;});}
 bubbleSizes.clear();
 if(!hidden)bottom=true;InvalidateRect(h,nullptr,FALSE);
}
void HellyPanel::paint(HDC dc){
 if(!h||!owner)return;
 RECT r{};GetClientRect(h,&r);const float d=owner->dpi,w=float(r.right)/d,ht=float(r.bottom)/d;
 if(!canvas.begin(r.right,r.bottom,d))return;
 auto& c=canvas;const auto p=owner->colors;const auto face=pageFace(p),accent=accentFill(p);
 const auto waitingNow=GetTickCount64();const bool isWaiting=waitingInline();
 const auto previous=waitingVisibility;
 if(isWaiting){if(waitingVisibility<=.001f){waitingSince=waitingNow;waitingFrameAt=waitingNow;}waitingAfter=transcript.size();waitingLastLabel=waitingLabel();}
 const float dt=waitingFrameAt?std::min(80.f,float(waitingNow-waitingFrameAt)):16.f;waitingFrameAt=waitingNow;
 if(!owner->animation)waitingVisibility=isWaiting?1.f:0.f;
 else waitingVisibility=std::clamp(waitingVisibility+(isWaiting?std::max(1.f,dt)/160.f:-dt/130.f),0.f,1.f);
 const float waitingAlpha=waitingVisibility*waitingVisibility*(3.f-2.f*waitingVisibility);
 const float waitingSlot=32.f*waitingAlpha;waitingBounds={};
 if(owner->animation&&waitingVisibility!=previous&&waitingVisibility>0&&waitingVisibility<1)owner->app.wake();
 drawPane(c,p,w,ht);
 const auto tab=owner->tabs.active();const bool home=p.dark&&tab&&!parse(tab->url)&&!tab->loading&&!tab->failed;
 auto status=(setup||waitingInline()||waitingVisibility>.001f)?Str{}:statusText();
 // During the reveal, draw directly until the glass layers are ready.
 if(!glassHeader.visible&&setup){
  const auto titleBox=headerGeometry(*this,w,!status.empty()).identity;
  c.surface(titleBox,p,false,home,1.f);
  c.text(advanced?L"Подключение":configured?L"Настройки":L"Хелли",titleBox,15.5f,p.glassInk(),550,1);
 }
 if(!status.empty())c.text(status,box((w-150.f)*.5f,headerHeight-20,150,17),11.5f,p.muted,450,1);
 if(setup){
  const auto g=setupGeometry(*this,w,ht,advanced,router(readEdit(endpoint)));
  if(!advanced&&!accessSettings(*this)){
   if(mascot&&width(g.avatar)>0)mascot->draw(c,g.avatar,HellyState::idle,GetTickCount64()-stateSince,owner->animation);
   c.text(setupOAuth?L"Вход через Google":setupMail?L"Хелли по почте":L"Подключите Хелли",g.title,23,p.ink,600,1);
   c.text(setupOAuth?L"Адрес нужен только для проверки вашего аккаунта Google.":setupMail?L"Пароль приложения даёт доступ к почте Gmail; хранится на ПК.":L"Введите API-ключ, чтобы начать.",g.subtitle,14,p.muted,400,1,true);
  }
  auto fieldBox=[&](FRect f,bool=false){drawSetupInput(c,f,p);};
  if(setupOAuth){c.text(L"Ваш Gmail",g.ownerLabel,12.5f,p.muted,550);fieldBox(g.ownerField);}else{c.text(setupMail?L"Пароль приложения Google":L"Ключ API · "+std::to_wstring(draftProfile+1),g.keyLabel,12.5f,p.muted,550);fieldBox(g.keyField,true);}
  if(setupMail&&!setupOAuth){c.text(L"От: "+config.sender,box(g.provider.left+3,g.provider.top+2,width(g.provider)-6,22),11.5f,p.ink,450);c.text(L"Кому: "+config.recipient,box(g.provider.left+3,g.provider.top+24,width(g.provider)-6,22),11.5f,p.ink,450);}
  if(advanced){

   c.text(g.isRouter?L"Модель":L"Адрес API (HTTPS)",g.isRouter?g.modelLabel:g.otherLabel,12.5f,p.muted,550);
   fieldBox(g.isRouter?g.modelField:g.otherField);
   c.text(g.isRouter?L"Резервная модель (необязательно)":L"Модель",g.isRouter?g.otherLabel:g.modelLabel,12.5f,p.muted,550);
   fieldBox(g.isRouter?g.otherField:g.modelField);
  }
  if(height(g.accessTitle)>0)c.text(L"Доступ к браузеру",g.accessTitle,12.5f,p.muted,550);
  const Str note=setupError.empty()?(setupOAuth?L"В helly@example.invalid: текущий запрос и прикреплённый вручную контекст. Письма в Gmail, без сквозного шифрования.":setupMail?
      L"Запрос, недавний чат и разрешённый контекст — в Gmail (Входящие/Отправленные). Без сквозного шифрования.":
      accessSettings(*this)?(!accessSettingsEnabled(*this)?L"Сохраните подключение, чтобы изменить доступ.":L"Личное исключено. Действуют лимиты API."):
      config.autoContext&&config.safeAutonomy?L"Запросы и публичный текст получит выбранный API. Рискованные действия выполняются вручную.":
      L"Запросы в выбранный API. Ключ на ПК. Доступ к браузеру можно изменить в настройках."):setupError;
  c.text(note,g.note,12,setupError.empty()?p.muted:p.danger,450,0,true);
 }else{
  auto g=footerGeometry(*this,w,ht);
  const float gutter=margin(*this),top=headerHeight,bottomY=g.chatBottom,maxWidth=(w-2*gutter)*.83f;
  float total=12;
  if(bubbleWidth!=maxWidth||bubbleSizes.size()!=transcript.size()){
   bubbleSizes.clear();bubbleWidth=maxWidth;
   for(const auto& msg:transcript){
    if(msg.hidden){bubbleSizes.emplace_back(0.f,0.f);}
    else{
     const float fs=15.f;
     const bool rich=!msg.rich.text.empty();
     float wanted=0;
     if(rich){if(auto layout=richLayout(msg.rich,maxWidth-24,fs,false)){DWRITE_TEXT_METRICS m{};layout->GetMetrics(&m);wanted=m.widthIncludingTrailingWhitespace;}}
     else wanted=c.text(msg.text,box(0,0,maxWidth-24,1000),fs,p.ink,400,0,false,0,true);
     float ww=std::min(maxWidth,std::max(42.f,std::ceil(wanted)+24));
     float bh=textH(rich?msg.rich.text:msg.text,ww-24,fs)+18;
     if(rich){if(auto layout=richLayout(msg.rich,ww-24,fs,true)){DWRITE_TEXT_METRICS m{};layout->GetMetrics(&m);bh=std::max(18.f,std::ceil(m.height))+18;}}
     bubbleSizes.emplace_back(ww,bh);
    }
   }
  }
  auto gap=[&](size_t i){if(transcript[i].hidden)return 0.f;size_t next=i+1;while(next<transcript.size()&&transcript[next].hidden)++next;return next<transcript.size()&&transcript[i].user==transcript[next].user?4.f:13.f;};
  for(size_t i=0;i<bubbleSizes.size();++i)total+=bubbleSizes[i].second+gap(i);
  total+=waitingSlot;

  maxScroll=std::max(0.f,total-(bottomY-top));scroll=bottom?maxScroll:std::clamp(scroll,0.f,maxScroll);
  const bool liveControls=glassHeader.visible||glassFooter.visible;float clipTop=top,clipBottom=bottomY;c.rt->PushAxisAlignedClip(box(1,clipTop,w-2,std::max(1.f,clipBottom-clipTop)),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
  if(std::none_of(transcript.begin(),transcript.end(),[](const Bubble& b){return !b.hidden;})&&waitingSlot<.01f){
   float y=top+std::max(0.f,(bottomY-top-146.f)*.5f);
   drawHellyMascot(c,box((w-76)/2,y,76,76),*this,p);
   c.text(L"Чем могу помочь?",box(gutter,y+84,w-2*gutter,30),22.5f,p.ink,600,1);
   c.text(L"Задайте вопрос или надиктуйте сообщение.",box(gutter,y+118,w-2*gutter,24),14,p.muted,400,1);
  }else{
   float y=top+9-scroll;
   const auto rowAt=std::min(waitingAfter,transcript.size());
   auto drawWaiting=[&]{
    if(waitingSlot<.01f)return;
    const auto row=box(gutter,y,w-2*gutter,waitingSlot);
    waitingBounds=row;
    const float visibleTop=std::max(row.top,clipTop),visibleBottom=std::min(row.bottom,bottomY);
    if(visibleBottom>visibleTop&&waitingAlpha>.005f){
     const auto clip=FRect{row.left,visibleTop,row.right,visibleBottom};
     c.rt->PushAxisAlignedClip(clip,D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
     const auto avatar=box(gutter,y+2,24,24);
     const auto text=box(gutter+32,y, std::max(1.f,w-2*gutter-32),28);
     const auto previousOpacity=c.inkOpacity;c.inkOpacity=previousOpacity*waitingAlpha;
     drawHellyMascot(c,avatar,*this,p,true);
     c.inkOpacity=previousOpacity;
     drawWaitingText(c,waitingLastLabel,text,p,waitingNow-waitingSince,owner->animation,waitingAlpha);
     c.rt->PopAxisAlignedClip();
    }
    y+=waitingSlot;
   };
   for(size_t i=0;i<transcript.size();++i){
    if(i==rowAt)drawWaiting();
    auto& msg=transcript[i];if(msg.hidden)continue;auto [bw,bh]=bubbleSizes[i];float x=msg.user?w-gutter-bw:gutter;
    if(y+bh>=clipTop&&y<=clipBottom){
     {
      const auto bubble=box(x,y,bw,bh);float radius=std::min(19.f,bh*.5f);
      if(msg.user||msg.notice)c.rect(bubble,msg.user?accent:incoming(p),radius);
      if(!msg.rich.text.empty()){
       if(auto layout=richLayout(msg.rich,bw-24,15.f,true)){
        c.rt->PushAxisAlignedClip(box(x+12,y+8,std::max(1.f,bw-24),std::max(1.f,bh-16)),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        c.rt->DrawTextLayout({x+12,y+8},layout.Get(),c.ink(p.ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        c.rt->PopAxisAlignedClip();
       }else c.text(msg.rich.text,box(x+12,y+8,bw-24,bh-16),15,p.ink,400,0,true);
      }else c.text(msg.text,box(x+12,y+8,bw-24,bh-16),15,msg.user?onPrimary(p):p.ink,400,0,true);
     }
    }
    y+=bh+gap(i);
   }
   if(rowAt==transcript.size())drawWaiting();
  }
  c.rt->PopAxisAlignedClip();
  if(liveControls&&scroll>0)c.gradient(box(0,top,w,16),0,{0,top},{0,top+16},{{0,D2D1::ColorF(face,.94f)},{1,D2D1::ColorF(face,0.f)}});
  if(liveControls&&scroll<maxScroll)c.gradient(box(0,g.chatBottom,w,ht-g.chatBottom),0,{0,g.chatBottom},{0,ht},{{0,D2D1::ColorF(face,0.f)},{.7f,D2D1::ColorF(face,.8f)},{1,D2D1::ColorF(face,.96f)}});
  if(maxScroll>0){float area=bottomY-top,thumb=std::max(18.f,area*area/(area+maxScroll));c.rect(box(w-4,top+(area-thumb)*scroll/maxScroll,2.5f,thumb),p.muted,1.25f,.30f);}
  // The single Messages-style composer; the send button paints the same shape
  // in its local clipped device context, so the edge is genuinely uninterrupted.
  if(!glassFooter.visible){c.surface(g.composer,p,false,home,1.f);auto value=readEdit(composer);c.text(value.empty()?L"Сообщение":value,g.edit,15,value.empty()?p.muted:p.glassInk(),400,0,true);}
  if(awaitingApproval()){
   c.rect(g.approval,cardFace(p),21);c.outline(g.approval,rim(p),21,.85f);
   const float x=g.approval.left+15,y=g.approval.top+11,ww=width(g.approval)-30;
   c.circle(x+9,y+10,12,accent);c.symbol(Icon::permission,x+9,y+10,onPrimary(p),17);
   c.text(L"Разрешить действие?",box(x+25,y,ww-25,22),14,p.ink,600);
   auto detail=approvalDetail(*this);float room=g.declineButton.top-y-30;
   if(approvalNeedsDetails(*this,w,ht))detail=detail.substr(0,90)+L"…\nПолный текст выше";
   c.text(detail,box(x,y+28,ww,room),13,p.ink,400,0,true);
  }
  if(attach){
   c.rect(g.attachInfo,cardFace(p),14);c.circle(g.attachInfo.left+20,midY(g.attachInfo),12,accent);c.symbol(Icon::panel,g.attachInfo.left+20,midY(g.attachInfo),onPrimary(p),17);
   c.text(L"Текст, элементы и вкладки",box(g.attachInfo.left+37,g.attachInfo.top+3,width(g.attachInfo)-47,18),12.5f,p.ink,600);
   c.text(attachOrigin+L" → "+config.destination(),box(g.attachInfo.left+37,g.attachInfo.top+21,width(g.attachInfo)-47,16),11,p.muted,400);
  }
 }
 if(c.end())c.blit(dc,0,0,r.right,r.bottom,0,0);
}
void HellyPanel::send(){
 if(!configured||setup||(batchDispatch?taskBusy():busy())||!proposed.empty())return;
 auto text=trim(readEdit(composer));if(text.empty())return;
 levelCollapseAt=0;levelExpanded=false;
 const bool thinking=config.mode==helly::Mode::api&&config.level==helly::Level::think;
 if(!batchDispatch&&developerOrigin().empty()){
  helly::BrowserTaskSplitStatus status=helly::BrowserTaskSplitStatus::single;
  auto plan=helly::splitBrowserTasks(config,text,&status);
  if(status==helly::BrowserTaskSplitStatus::tooMany||plan.size()>5){
   lastVerifiedNumeric.reset();setEdit(composer,L"");append(true,text);lastUser=text;
   append(false,L"За один запрос можно выполнить не больше пяти задач.",true);setMood(Idle);refresh();return;
  }
  if(status==helly::BrowserTaskSplitStatus::invalid&&(!thinking||helly::includesLocalBrowserClause(text))){
   lastVerifiedNumeric.reset();setEdit(composer,L"");append(true,text);lastUser=text;
   append(false,L"Не удалось однозначно разделить задачи. Уточните команды или разделите их точкой с запятой.",true);setMood(Idle);refresh();return;
  }
  if(status==helly::BrowserTaskSplitStatus::ready&&plan.size()>=2&&(!thinking||helly::includesLocalBrowserClause(text))){
   if(config.mode==helly::Mode::api&&config.level!=helly::Level::multitask){
    append(false,L"Для нескольких задач выберите «Многозадачный». Запрос оставлен в поле ввода.",true);refresh();return;
   }
   setEdit(composer,L"");append(true,text);lastUser=text;
   if(!config.safeAutonomy||config.mode!=helly::Mode::api||owner->privateMode){append(false,L"Мультитаск требует автоматических действий в режиме API.",true);setMood(Idle);refresh();return;}
   attach=false;batchOriginal=text;batchTasks.assign(plan.begin(),plan.end());batchTotal=plan.size();batchDone=0;
   batchActive=true;batchDeadline=GetTickCount64()+config.taskBudget().durationMs;
   dispatchBatch();return;
  }
 }

 // Developer-Web permits manual public browsing, not mock-model access to
 // those pages or their account state. Do not even queue the user command.
 if(const auto dev=developerOrigin();!dev.empty()){
  auto t=owner?owner->tabs.active():nullptr;auto page=t?parse(t->url):std::nullopt;
  // A direct exact URL from the user is native navigation, not an agent
  // proposal. No external page or account context goes to the mock model.
  if(t&&owner->app.probe->developerWeb()&&!owner->privateMode){
   const auto folded=lower(text);Str target;
   if(folded.starts_with(L"открой "))target=trim(text.substr(7));
   else if(folded.starts_with(L"open "))target=trim(text.substr(5));
   if(!target.empty()&&(helly::developerPublicWebUrl(target)||target==dev+L"/developer")&&owner->networkAllowed(target)){
    lastVerifiedInteraction.reset();attach=false;setEdit(composer,L"");append(true,text);
    lastUser.clear();context={};contextTabs.clear();contextTabEpochs.clear();++sequence;bindDocument();
    taskDeadline=GetTickCount64()+config.taskBudget().durationMs;developerDirectNavigation=true;
    beginNavigationWait(t->id,t->epoch,target,true);{SelectGuard guard(agentSelecting);owner->navigate(t->id,target);}return;
   }
  }
  if(!page||page->origin()!=dev){lastVerifiedInteraction.reset();attach=false;setEdit(composer,L"");append(false,L"На внешнем сайте Хелли в тестовой сборке не действует и не отправляет контекст. Вернитесь вручную: "+dev+L"/developer",true);refresh();return;}
 }
 auto chromeCommands=helly::parseBrowserCommandSequence(text);
 if(config.mode==helly::Mode::api&&config.level!=helly::Level::multitask&&chromeCommands.size()>1){
  append(false,L"Для нескольких команд выберите «Многозадачный».",true);refresh();return;
 }
 const auto previousNumeric=std::exchange(lastVerifiedNumeric,std::nullopt);
 const auto numericFollowup=helly::parseNumericSettingFollowup(text);
 bool missingNumericContext=false;
 if(chromeCommands.empty()&&numericFollowup){
  bool bound=false;
  auto tab=owner->tabs.active();auto view=owner->current();
  if(previousNumeric&&previousNumeric->serial==sequence&&tab&&
     (!previousNumeric->tab||(view&&tab->id==previousNumeric->tab&&tab->epoch==previousNumeric->epoch&&
      view->generation==previousNumeric->generation&&tab->url==previousNumeric->url))){
   const auto current=verifiedNumericValue(*owner,previousNumeric->kind);
   if(current&&*current==previousNumeric->value){chromeCommands.push_back({previousNumeric->kind,*numericFollowup,{}});bound=true;}
  }
  if(!bound)missingNumericContext=true;
 }
 const auto followup=helly::youtubeInteractionFollowupCommand(text);
 const auto previous=lastVerifiedInteraction;
 const auto previousSemantic=lastVerifiedSemantic;
 lastVerifiedInteraction.reset();
 lastVerifiedSemantic.reset();
 // The short command is authorized only by the immediately preceding local
 // verified interaction and the exact same still-current document.
 std::optional<helly::YoutubeInteraction> resolvedFollowup;
 if(followup&&previous&&previous->serial==sequence&&previous->tab==requestTab&&previous->epoch==requestEpoch&&
    previous->generation==requestGeneration&&previous->url==requestURL&&currentDocument()&&
    owner->tabs.active()&&owner->tabs.active()->url==previous->url)
  resolvedFollowup=helly::resolveYoutubeInteractionFollowup(*followup,previous->operation);
 auto semantic=helly::localSemanticCommand(text);Str followupIdentity;
 if(followup&&previousSemantic&&previousSemantic->serial==sequence&&previousSemantic->tab==requestTab&&
    previousSemantic->epoch==requestEpoch&&previousSemantic->generation==requestGeneration&&
    previousSemantic->url==requestURL&&currentDocument()&&owner->tabs.active()&&owner->tabs.active()->url==previousSemantic->url){
  using Op=helly::LocalSemanticAction;
  const auto op=previousSemantic->operation;
  if(op==Op::like||op==Op::unlike){
   const bool desired=*followup==helly::YoutubeInteractionFollowup::restore||
       (*followup==helly::YoutubeInteractionFollowup::undo&&op==Op::unlike);
   semantic=helly::LocalSemanticCommand{desired?Op::like:Op::unlike,{},{}};
   followupIdentity=previousSemantic->identity;
  }
 }
 const bool googleMail=config.mode==helly::Mode::mail&&config.useOAuth;
 if(auto nonce=resumeCommand(text,googleMail)){
  if(nonce->empty()){append(false,L"Укажите точную тему письма: Восстановить ответ GLASS / Helly <UUID>.",true);refresh();return;}
  if(!googleMail||!oauthReady()){append(false,L"Для восстановления почтового ответа подключите подтверждённый Google OAuth.",true);refresh();return;}
  if(pendingResumeNonce!=*nonce)lastUser=text;
  setEdit(composer,L"");append(true,text);resumeMail(*nonce);return;
 }
 pendingResumeNonce.clear();resumingMail=recoveredPlan=false;
 if(!chromeCommands.empty()||missingNumericContext)attach=false; // Local chrome commands never need page attachment.
 auto activeTab=owner->tabs.active();if(attach&&(!activeTab||activeTab->id!=attachTab||activeTab->epoch!=attachEpoch||activeTab->url!=attachURL)){attach=false;append(false,L"Вкладка изменилась. Приложите страницу снова, чтобы отправить контекст.",true);refresh();return;}lastUser=text;lastRequestFailed=false;lastProviderError=false;offerContinue=false;
 // Task observations, tool IDs and internal "continue" instructions only belong
 // to the task that created them. The local visible transcript remains intact.
 // Ordinary chat keeps its conversational turns; relative commands get fresh
 // authority from the current document, never from a prior tool exchange.
 const bool relative=helly::pageRelativeIntent(text);
 const bool namedGoal=helly::namedNavigationQuery(text).has_value();
 const auto directRequest=helly::userNavigation(config,text,owner->privateMode);
 const bool samePageFollowup=relative&&currentDocument();
 if((browserTurn&&!samePageFollowup)||(!relative&&(namedGoal||(directRequest&&directRequest->type==L"open"))))conversation.clear();
 else std::erase_if(conversation,[](const helly::Turn& t){return t.taskInternal||t.toolObservation||!t.toolCallId.empty();});
 browserTurn=namedGoal||relative||directRequest.has_value()||attach||followup.has_value()||semantic.has_value()||!chromeCommands.empty()||missingNumericContext;
 setEdit(composer,L"");if(!batchDispatch)append(true,text);conversation.push_back({true,std::move(text)});
 while(conversation.size()>32)conversation.erase(conversation.begin());while(conversation.size()>1 && !conversation.front().user)conversation.erase(conversation.begin());size_t units=0;for(auto& turn:conversation)units+=turn.text.size();while(units>64000 && conversation.size()>1){units-=conversation.front().text.size();conversation.erase(conversation.begin());}while(conversation.size()>1&&!conversation.front().user)conversation.erase(conversation.begin());
 context={};contextTabs.clear();contextTabEpochs.clear();
 pendingToolCall.clear();approvedContinuation=false;captureRetries=toolRepairs=providerRetries=0;retryQueued=false;taskRounds=taskActions=0;taskDeadline=GetTickCount64()+config.taskBudget().durationMs;actionKeys.clear();researchSources.clear();researchReturning=false;autoQueued=autoExecuting=waitNavigation=continueQueued=localPlan=false;
 bindDocument();auto serial=++sequence;bool include=std::exchange(attach,false);manualConsentSerial=include?serial:0;
 if(missingNumericContext&&developerOrigin().empty()){
  if(!conversation.empty()&&conversation.back().user)conversation.pop_back();
  append(false,L"Какой параметр установить: прозрачность, масштаб или размер панели?");setMood(Idle);refresh();return;
 }
 if(!chromeCommands.empty()&&developerOrigin().empty()){
  // Explicit local browser commands are not sent to the provider, even with
  // a pending attachment or an unavailable API connection.
  if(!conversation.empty()&&conversation.back().user)conversation.pop_back();
  if(!config.safeAutonomy||owner->privateMode){append(false,L"Включите автоматические действия в настройках Хелли.",true);setMood(Idle);refresh();return;}
  bool success=true;Str response;size_t attempted=0;
  {SelectGuard guard(agentSelecting);for(const auto& cmd:chromeCommands){
   auto result=runBrowserCommand(*owner,cmd);++attempted;
   if(!response.empty())response+=L"\n";response+=result.second;
   lastVerifiedNumeric.reset();
   if(!result.first){success=false;break;}
   if(auto kind=helly::numericSettingSubject(cmd.kind))if(auto value=verifiedNumericValue(*owner,*kind)){
    const auto active=owner->tabs.active();
    const Id id=*kind==helly::BrowserCommandKind::zoomSet&&active?active->id:0;
    const auto view=owner->current();
    lastVerifiedNumeric=VerifiedNumericSetting{*kind,*value,id,id?active->epoch:0,
      id&&view?view->generation:0,id?active->url:Str{},sequence};
   }
  }}
  if(attempted<chromeCommands.size())response+=L"\nОставшиеся команды не выполнены.";
  bindDocument();append(false,std::move(response),!success);setMood(success?Success:Idle);refresh();return;
 }
 // Explicit semantic operations are local only, not a fallthrough to the
 // provider if unavailable. Known YouTube public video controls keep their
 // narrowly specialized adapter.
 if(semantic&&developerOrigin().empty()&&!resolvedFollowup&&!helly::youtubeInteractionIntent(lastUser,requestURL,fixture())){
  if(!conversation.empty()&&conversation.back().user)conversation.pop_back();
  if(include)append(false,L"Команда выполняется локально. Контекст не отправлен.",true);
  if(!config.safeAutonomy||config.mode!=helly::Mode::api||owner->privateMode){finishSemantic(L"В текущем режиме это действие недоступно.",false);return;}
  auto active=owner->tabs.active();
  if(!active||!helly::localSemanticSiteMatches(*semantic,requestURL,active->label(),fixture())){
   finishSemantic(L"Сначала откройте нужный сайт и повторите команду.",false);return;
  }
  if(!startSemantic(std::move(*semantic),std::move(followupIdentity)))finishSemantic(L"Нет готовой текущей страницы. Действие не выполнено.",false);
  return;
 }
 // Account-state mutation is a dedicated explicit local command, not an
 // LLM plan. Never send the command, sign-in state or attachment to an API.
 if(developerOrigin().empty()&&(followup||helly::youtubeInteractionCommand(lastUser)||helly::youtubeInteractionIntent(lastUser,requestURL,fixture()))){
  if(!conversation.empty()&&conversation.back().user)conversation.pop_back();
  if(followup&&!resolvedFollowup){finishInteraction(*followup==helly::YoutubeInteractionFollowup::restore?L"Что именно вернуть?":*followup==helly::YoutubeInteractionFollowup::undo?L"Что именно отменить?":L"Что именно убрать?",false);return;}
  if(!config.safeAutonomy||config.mode==helly::Mode::mail){finishInteraction(L"Для прямого действия включите безопасные автодействия в режиме API или выполните его самостоятельно.",false);return;}
  if(!startInteraction(resolvedFollowup))finishInteraction(L"Откройте нужное публичное видео или канал YouTube, затем повторите команду. Действие не выполнено.",false);
  return;
 }
 if(developerOrigin().empty()&&config.safeAutonomy&&config.mode!=helly::Mode::mail&&!include&&startPopular())return;
 if(config.safeAutonomy&&config.mode!=helly::Mode::mail&&!include&&developerOrigin().empty()&&!relative&&
    (!fixture()||(namedGoal&&directRequest&&directRequest->type==L"search"))){
  if(auto action=directRequest){
   if(helly::actionDecision(*action,{},requestURL,lastUser,owner->privateMode,false,&config)==helly::Decision::allow){
    localPlan=true;proposed.push_back(std::move(*action));nextAction();return;
   }
  }
 }
 captureContext(serial,include,false);
}
void HellyPanel::dispatchBatch(){
 if(!batchActive||batchTasks.empty()||taskBusy())return;
 auto clause=std::move(batchTasks.front());batchTasks.pop_front();
 batchStepVerified=false;batchTabOrder=helly::browserTabOrder(owner->tabs);
 batchWaitTab=batchPriorEpoch=batchNavId=0;batchWaitNeedsEpoch=false;batchWaitTarget.clear();batchWaitUntil=0;batchGoalVerified=false;
 const auto native=helly::parseBrowserCommand(clause);
 const auto direct=helly::userNavigation(config,clause,owner->privateMode);
 const auto semantic=helly::localSemanticCommand(clause);const auto folded=lower(trim(clause));
 const bool relativeOpen=helly::pageRelativeIntent(clause)&&
     (folded.starts_with(L"открой ")||folded.starts_with(L"перейди ")||folded.starts_with(L"open ")||folded.starts_with(L"go to "));
 batchSearchGoal=!native&&!semantic&&(folded.starts_with(L"найди ")||folded.starts_with(L"поищи ")||folded.starts_with(L"ищи ")||folded.starts_with(L"search ")||folded.starts_with(L"find "));
 batchNeedsGoal=!native&&(batchSearchGoal||(semantic&&helly::localSemanticNavigation(semantic->operation))||relativeOpen||
     (!semantic&&(helly::namedNavigationQuery(clause).has_value()||(direct&&direct->type==L"open"))));
 const auto before=owner->tabs.active();const auto priorId=before?before->id:0,priorEpoch=before?before->epoch:0;
 Str expectedNative;
 if(native){using K=helly::BrowserCommandKind;
  if(native->kind==K::newTabUrl)expectedNative=native->text;
  else if(native->kind==K::duplicateTab&&before)expectedNative=before->url;
  else if(native->kind==K::reopenTab&&!owner->tabs.closed.empty())expectedNative=owner->tabs.closed.back();
  else if(native->kind==K::openBookmark){for(const auto& e:owner->app.data.bookmarks)if(lower(trim(e.title))==lower(trim(native->text))){expectedNative=e.url;break;}}
 }
 // The existing send entry point owns every step's document, action policy,
 // cancellation and provider state. Only the clause, not adjacent requests,
 // is passed to a model. No model may add work to the queue.
 setMood(Idle);batchDispatch=true;setEdit(composer,clause);send();batchDispatch=false;
 if(!batchActive)return;
 if(taskDeadline>batchDeadline)taskDeadline=batchDeadline;
 // Native browser operations may begin an asynchronous page load. A later
 // task may not act on it until the exact selected document arrives.
 if(native&&mood==Success){
  // Direct native mutations ran synchronously on this window thread. Future
  // positions are relative to that result, not to the pre-command stack.
  batchTabOrder=helly::browserTabOrder(owner->tabs);
  using K=helly::BrowserCommandKind;
  const auto nav=native->kind==K::newTabUrl||native->kind==K::duplicateTab||native->kind==K::reopenTab||
      native->kind==K::openBookmark||native->kind==K::switchTab||native->kind==K::switchNamedTab||native->kind==K::switchSiteTab||native->kind==K::nextTab||native->kind==K::previousTab;
  if(nav)if(auto t=owner->tabs.active();t&&(!expectedNative.empty()||t->loading||!t->pending.empty()||t->failed)){
   batchWaitTab=t->id;batchWaitTarget=!expectedNative.empty()?expectedNative:t->pending.empty()?t->url:t->pending;
   batchPriorEpoch=priorEpoch;batchWaitNeedsEpoch=native->kind==K::openBookmark&&t->id==priorId;
   batchWaitUntil=GetTickCount64()+25000;
  }
 }
 if(mood==Success&&!taskBusy()&&!batchWaitTab&&
    (native.has_value()||helly::parseNumericSettingFollowup(clause).has_value()))batchStepVerified=true;
 refresh();owner->app.wake();
}
void HellyPanel::finishBatch(bool success){
 if(!batchActive)return;
 const auto original=std::move(batchOriginal);const auto total=batchTotal;
 const auto done=std::min(total,batchDone+size_t(batchStepVerified));
 const auto unstarted=batchTasks.size();
 batchTasks.clear();batchActive=false;batchTotal=batchDone=0;batchDeadline=batchWaitUntil=0;
 batchTabOrder.clear();batchStepVerified=false;
 batchWaitTab=batchPriorEpoch=batchNavId=0;batchWaitNeedsEpoch=false;batchWaitTarget.clear();batchNeedsGoal=batchSearchGoal=batchGoalVerified=false;
 lastUser=original;offerContinue=lastRequestFailed=lastProviderError=false;
 // A stopped compound task cannot be repeated wholesale by the provider
 // retry button. Subsequent user tasks start with fresh evidence.
 conversation.clear();context={};contextTabs.clear();contextTabEpochs.clear();
 Str summary=L"Выполнено задач: "+std::to_wstring(done)+L" из "+std::to_wstring(total)+L".";
 if(!success){
  lastVerifiedNumeric.reset();
  if(done+unstarted<total)summary+=L" Результат задачи №"+std::to_wstring(done+1)+L" не подтверждён.";
  if(unstarted)summary+=L" Не запускалось: "+std::to_wstring(unstarted)+L".";
 }
 append(false,std::move(summary),!success);setMood(success?Success:Idle);refresh();
}
void HellyPanel::advanceBatch(ULONGLONG now){
 if(!batchActive||batchDispatch||!owner)return;
 if(!open||owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h)||now>batchDeadline){
  haltTask(L"Мультитаск остановлен: окно недоступно или истекло время.",false);return;
 }
 if(taskBusy()){owner->app.wake();return;}
 if(!proposed.empty()||offerContinue){proposed.clear();offerContinue=false;append(false,L"Текущая задача требует отдельного действия. Мультитаск остановлен.",true);finishBatch(false);return;}
 if(mood!=Success||lastRequestFailed||lastProviderError){finishBatch(false);return;}
 if(batchNeedsGoal&&!batchGoalVerified){append(false,L"Не удалось подтвердить открытие запрошенного сайта. Следующие задачи не запущены.",true);finishBatch(false);return;}
 if(batchWaitTab){
  const auto t=owner->tabs.active();
  if(!t||t->id!=batchWaitTab||t->failed||now>batchWaitUntil){append(false,L"Не удалось подтвердить загрузку вкладки.",true);finishBatch(false);return;}
  if(t->loading||!t->pending.empty()||(batchWaitNeedsEpoch&&t->epoch==batchPriorEpoch)){owner->app.wake();return;}
  if(!batchWaitTarget.empty()&&!sameTarget(batchWaitTarget,t->url,fixture())){append(false,L"Загрузилась другая страница. Следующие задачи не запущены.",true);finishBatch(false);return;}
  bindDocument();if(!batchWaitTarget.empty()&&!currentDocument()){owner->app.wake();return;}
  batchWaitTab=batchNavId=0;batchWaitNeedsEpoch=false;batchWaitTarget.clear();
 }
 // Before a new clause inherits the browser, require the last verified
 // selection/document. A user click or SPA redirect cannot redirect a batch.
 if(auto t=owner->tabs.active();!t||t->id!=requestTab||t->epoch!=requestEpoch||
    (!requestURL.empty()&&!t->failed&&!t->loading&&!currentDocument())){append(false,L"Вкладка или страница изменилась. Мультитаск остановлен.",true);finishBatch(false);return;}
 batchStepVerified=true;
 if(!batchTasks.empty()&&std::any_of(batchTasks.begin(),batchTasks.end(),[](const Str& clause){
    auto c=helly::parseBrowserCommand(clause);return c&&helly::needsStableTabOrder(*c);
 })){
  const auto after=helly::browserTabOrder(owner->tabs);
  // A verified navigation may legitimately introduce its current foreground
  // tab. No unexplained added/reordered/removed tab may change the target of
  // a later ordinal, named selector or close-all/close-others operation.
  const Id foreground=batchGoalVerified&&owner->tabs.active()?owner->tabs.active()->id:0;
  if(!helly::compatibleTabOrder(batchTabOrder,after,foreground)){
   append(false,L"Список вкладок изменился. Чтобы не выбрать или не закрыть другую вкладку, я остановился.",true);
   finishBatch(false);return;
  }
 }
 ++batchDone;batchStepVerified=false;if(batchTasks.empty()){finishBatch(true);return;}
 dispatchBatch();
}
bool HellyPanel::fixture()const{return owner&&owner->app.probe&&owner->app.probe->localOnly();}
Str HellyPanel::developerOrigin()const{return fixture()?owner->app.probe->developerOrigin():Str{};}
helly::Decision HellyPanel::decisionFor(const helly::Action& a)const{
 const auto developer=developerOrigin();
 if(!developer.empty())return owner->privateMode?helly::Decision::block:helly::developerActionDecision(a,context,requestURL,developer);
 return helly::actionDecision(a,context,requestURL,lastUser,owner->privateMode,fixture(),&config);
}
bool HellyPanel::startInteraction(std::optional<helly::YoutubeInteraction> followup){
 if(!owner||owner->privateMode||!currentDocument())return false;
 auto operation=followup?followup:helly::youtubeInteractionIntent(lastUser,requestURL,fixture());
 if(!operation||!helly::youtubeInteractionUrl(requestURL,*operation,fixture()))return false;
 interactionFollowupAuthorized=followup.has_value();interactionOperation=*operation;interactionStage=1;interactionIssued=false;interactionDeadline=GetTickCount64()+15000;
 nextStepAt=GetTickCount64()+150;setMood(Thinking);refresh();owner->app.wake();return true;
}
void HellyPanel::finishInteraction(Str message,bool success){
 lastVerifiedInteraction.reset();
 if(success&&interactionStage&&interactionOperation!=helly::YoutubeInteraction::subscribe&&currentDocument())
  lastVerifiedInteraction=VerifiedInteraction{interactionOperation,requestTab,requestEpoch,requestGeneration,requestURL,sequence};
 interactionStage=0;interactionIssued=false;interactionFollowupAuthorized=false;snapshot=false;append(false,std::move(message),true);
 setMood(success?Success:Idle);refresh();
}
void HellyPanel::pollInteraction(ULONGLONG now){
 if(now>interactionDeadline){finishInteraction(interactionIssued?
  L"Не удалось подтвердить результат действия. Проверьте состояние кнопки вручную; повторного нажатия не было.":
  L"Не удалось найти однозначную кнопку действия. Ничего не нажато.",false);return;}
 if(snapshot)return;
 if(!currentDocument()||(interactionFollowupAuthorized?!helly::youtubeInteractionUrl(requestURL,interactionOperation,fixture()):helly::youtubeInteractionIntent(lastUser,requestURL,fixture())!=interactionOperation)){
  finishInteraction(interactionIssued?L"Страница изменилась; результат действия не подтверждён.":L"Страница изменилась. Действие отменено.",false);return;}
 auto script=helly::youtubeInteractionScript(requestURL,interactionOperation,false,{},fixture());
 snapshot=true;auto serial=sequence;auto weak=owner->weak_from_this();
 auto hr=owner->web()->ExecuteScript(script.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
 [weak,serial](HRESULT status,LPCWSTR result){
  auto w=weak.lock();if(!w||!w->alive)return S_OK;auto& p=w->helly;
  if(p.sequence!=serial||!p.interactionStage)return S_OK;p.snapshot=false;
  if(!p.currentDocument()){p.finishInteraction(p.interactionIssued?L"Страница изменилась; результат действия не подтверждён.":L"Страница изменилась. Действие отменено.",false);return S_OK;}
  auto page=SUCCEEDED(status)&&result?helly::decodeYoutubeInteraction(result,p.requestURL,p.interactionOperation,p.fixture()):std::nullopt;
  auto delay=[&]{p.nextStepAt=GetTickCount64()+500;w->app.wake();};
  if(!page||page->state==helly::YoutubeInteractionState::unavailable){delay();return S_OK;}
  if(page->state==helly::YoutubeInteractionState::signInRequired){
   p.finishInteraction(p.interactionIssued?L"YouTube требует входа. Результат действия не подтверждён.":(p.interactionOperation==helly::YoutubeInteraction::subscribe?L"Для подписки сначала войдите в YouTube. Ничего не нажато.":L"Для реакции сначала войдите в YouTube. Ничего не нажато."),false);return S_OK;}
  if(page->state==helly::YoutubeInteractionState::desired){
   Str message;
   switch(p.interactionOperation){
    case helly::YoutubeInteraction::subscribe:message=p.interactionIssued?L"Подписка оформлена.":L"Вы уже подписаны на этот канал.";break;
    case helly::YoutubeInteraction::like:message=p.interactionIssued?L"Лайк поставлен.":L"Лайк уже поставлен.";break;
    case helly::YoutubeInteraction::unlike:message=p.interactionIssued?L"Лайк снят.":L"Лайк уже отсутствует.";break;
    case helly::YoutubeInteraction::dislike:message=p.interactionIssued?L"Дизлайк поставлен.":L"Дизлайк уже поставлен.";break;
    case helly::YoutubeInteraction::undislike:message=p.interactionIssued?L"Дизлайк снят.":L"Дизлайк уже отсутствует.";break;
   }
   p.finishInteraction(std::move(message),true);return S_OK;}
  if(p.interactionIssued){delay();return S_OK;}
  if(!p.open||w->privateMode||w->pageFullscreen||IsIconic(w->h)||!IsWindowVisible(w->h)||!p.config.safeAutonomy||p.config.mode!=helly::Mode::api||!p.currentDocument()){
   p.finishInteraction(L"Действие отменено. Ничего не нажато.",false);return S_OK;}
  const auto click=helly::youtubeInteractionScript(p.requestURL,p.interactionOperation,true,page->signature,p.fixture());
  p.interactionIssued=true;p.interactionStage=2;p.snapshot=true;++p.taskActions;
  auto started=w->web()->ExecuteScript(click.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
   [weak,serial](HRESULT status2,LPCWSTR answer){
    if(auto window=weak.lock();window&&window->alive){auto& panel=window->helly;
     if(panel.sequence==serial&&panel.interactionStage){panel.snapshot=false;
      if(FAILED(status2)||!answer||Str(answer)!=L"true")panel.finishInteraction(L"Не удалось подтвердить нажатие кнопки. Повторного нажатия не было.",false);
      else{panel.nextStepAt=GetTickCount64()+500;window->app.wake();}
     }}
    return S_OK;
   }).Get());
  if(FAILED(started))p.finishInteraction(L"Не удалось выполнить действие. Повторного нажатия не было.",false);
  return S_OK;
 }).Get());
 if(FAILED(hr))finishInteraction(interactionIssued?L"Результат действия не подтверждён.":L"Не удалось проверить кнопку действия. Ничего не нажато.",false);
}
bool HellyPanel::startSemantic(helly::LocalSemanticCommand command,Str identity){
 if(!owner||owner->privateMode||!currentDocument())return false;
 semanticCommand=std::move(command);semanticIdentity=std::move(identity);semanticStage=1;semanticIssued=false;
 semanticDeadline=GetTickCount64()+15000;nextStepAt=GetTickCount64()+150;setMood(Thinking);refresh();owner->app.wake();return true;
}
void HellyPanel::finishSemantic(Str message,bool success){
 using Op=helly::LocalSemanticAction;
 if(batchActive&&success&&helly::localSemanticNavigation(semanticCommand.operation))batchGoalVerified=true;
 lastVerifiedSemantic.reset();
 if(success&&semanticStage&&currentDocument()&&!semanticIdentity.empty()&&
    (semanticCommand.operation==Op::like||semanticCommand.operation==Op::unlike))
  lastVerifiedSemantic=VerifiedSemantic{semanticCommand.operation,semanticIdentity,requestTab,requestEpoch,requestGeneration,requestURL,sequence};
 semanticStage=0;semanticIssued=false;semanticIdentity.clear();semanticCommand={};snapshot=false;offerContinue=false;
 append(false,std::move(message),!success);setMood(success?Success:Idle);refresh();
}
void HellyPanel::pollSemantic(ULONGLONG now){
 using Op=helly::LocalSemanticAction;
 if(now>semanticDeadline){
  finishSemantic(semanticIssued?L"Не удалось подтвердить новое состояние. Повторного нажатия не было.":L"Не удалось найти однозначный элемент на этой странице. Ничего не нажато.",false);return;
 }
 if(snapshot)return;
 auto active=owner->tabs.active();
 if(!currentDocument()||!active||!helly::localSemanticSiteMatches(semanticCommand,requestURL,active->label(),fixture())){
  finishSemantic(semanticIssued?L"Страница изменилась; результат действия не подтверждён.":L"Страница изменилась. Действие отменено.",false);return;
 }
 auto script=helly::localSemanticScript(requestURL,semanticCommand.operation,semanticCommand.label,false,{},fixture());
 snapshot=true;auto serial=sequence;auto weak=owner->weak_from_this();
 auto hr=owner->web()->ExecuteScript(script.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
 [weak,serial](HRESULT status,LPCWSTR result){
  auto w=weak.lock();if(!w||!w->alive)return S_OK;auto& p=w->helly;
  if(p.sequence!=serial||!p.semanticStage)return S_OK;p.snapshot=false;
  if(!p.currentDocument()){p.finishSemantic(p.semanticIssued?L"Страница изменилась; результат действия не подтверждён.":L"Страница изменилась. Действие отменено.",false);return S_OK;}
  const auto op=p.semanticCommand.operation;
  auto page=SUCCEEDED(status)&&result?helly::decodeLocalSemantic(result,p.requestURL,op,p.fixture()):std::nullopt;
  auto delay=[&]{p.nextStepAt=GetTickCount64()+500;w->app.wake();};
  if(!page||page->state==L"unavailable"){delay();return S_OK;}
  if(page->state==L"sign_in_required"){
   p.finishSemantic(p.semanticIssued?L"Сайт требует входа; результат не подтверждён.":L"Сначала войдите на сайт. Ничего не нажато.",false);return S_OK;
  }
  // Native controls may change the selected item without changing the URL.
  // Bind the operation (including short undo/restore) to its exact media identity.
  if(!p.semanticIdentity.empty()&&p.semanticIdentity!=page->identity){
   p.finishSemantic(p.semanticIssued?L"Объект на странице изменился; результат не подтверждён.":L"Объект на странице изменился. Ничего не нажато.",false);return S_OK;
  }
  if(page->identity.empty()){delay();return S_OK;}
  if(page->state==L"desired"){
   p.semanticIdentity=page->identity;
   Str message;
   switch(op){
    case Op::play:message=p.semanticIssued?L"Воспроизведение началось.":L"Уже воспроизводится.";break;
    case Op::pause:message=p.semanticIssued?L"Воспроизведение приостановлено.":L"Уже на паузе.";break;
    case Op::like:message=p.semanticIssued?L"Лайк поставлен.":L"Лайк уже поставлен.";break;
    case Op::unlike:message=p.semanticIssued?L"Лайк снят.":L"Лайк уже отсутствует.";break;
    case Op::section:message=L"Раздел уже открыт: "+semanticSectionLabel(p.semanticCommand.label)+L".";break;
    case Op::link:message=L"Страница уже открыта.";break;
    case Op::heading:message=p.semanticIssued?L"Прокручено до заголовка.":L"Заголовок уже виден.";break;
    case Op::expand:message=p.semanticIssued?L"Раздел раскрыт.":L"Раздел уже раскрыт.";break;
    case Op::collapse:message=p.semanticIssued?L"Раздел свёрнут.":L"Раздел уже свёрнут.";break;
   }
   p.finishSemantic(std::move(message),true);return S_OK;
  }
  if(p.semanticIssued){delay();return S_OK;}
  if(page->state!=L"available"||!p.open||w->privateMode||w->pageFullscreen||IsIconic(w->h)||!IsWindowVisible(w->h)||
     !p.config.safeAutonomy||p.config.mode!=helly::Mode::api||!p.currentDocument()||p.taskActions>=p.config.taskBudget().actions){
   p.finishSemantic(L"Действие отменено. Ничего не нажато.",false);return S_OK;
  }
  p.semanticIdentity=page->identity;
  if(helly::localSemanticNavigation(op)){
   auto source=parse(p.requestURL),target=parse(page->target);
   if(!source||!target||source->origin()!=target->origin()||!w->networkAllowed(page->target)){
    p.finishSemantic(L"Адрес раздела не подтверждён. Переход не выполнен.",false);return S_OK;
   }
   if(sameTarget(p.requestURL,page->target,p.fixture())){p.finishSemantic(op==Op::link?L"Страница уже открыта.":L"Раздел уже открыт: "+semanticSectionLabel(p.semanticCommand.label)+L".",true);return S_OK;}
   auto t=w->tabs.active();++p.taskActions;p.semanticStage=3;
   p.beginNavigationWait(t->id,t->epoch,page->target,true);{SelectGuard guard(p.agentSelecting);w->navigate(t->id,page->target);}return S_OK;
  }
  const auto click=helly::localSemanticScript(p.requestURL,op,p.semanticCommand.label,true,page->signature,p.fixture());
  p.semanticIssued=true;p.semanticStage=2;p.snapshot=true;++p.taskActions;
  auto started=w->web()->ExecuteScript(click.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
   [weak,serial](HRESULT status2,LPCWSTR answer){
    if(auto window=weak.lock();window&&window->alive){auto& panel=window->helly;
     if(panel.sequence==serial&&panel.semanticStage){panel.snapshot=false;
      if(FAILED(status2)||!answer||Str(answer)!=L"true")panel.finishSemantic(L"Не удалось подтвердить нажатие. Повторного нажатия не было.",false);
      else{panel.nextStepAt=GetTickCount64()+500;window->app.wake();}
     }}
    return S_OK;
   }).Get());
  if(FAILED(started))p.finishSemantic(L"Не удалось подтвердить действие. Повторного нажатия не было.",false);
  return S_OK;
 }).Get());
 if(FAILED(hr))finishSemantic(semanticIssued?L"Результат действия не подтверждён.":L"Не удалось проверить элемент страницы. Ничего не нажато.",false);
}
bool HellyPanel::startPopular(){
 if(!owner||owner->privateMode||!currentDocument()||taskActions>config.taskBudget().actions-3)return false;
 auto target=helly::youtubeRankVideosTarget(lastUser,requestURL,fixture());
 if(!target||!owner->networkAllowed(target->videosUrl))return false;
 sortOnly=false;sortChoice=target->sort;popularStage=1;popularSortIssued=popularSawPending=false;popularPriorGrid.clear();popularGridCandidate.clear();popularStable=0;popularSelectedAt=0;
 popularPage=target->videosUrl;popularCandidate.clear();popularTitle.clear();popularDeadline=GetTickCount64()+25000;
 if(sameTarget(requestURL,popularPage,fixture())){
  popularStage=2;nextStepAt=GetTickCount64()+250;setMood(Thinking);refresh();owner->app.wake();return true;
 }
 auto t=owner->tabs.active();++taskActions;
 beginNavigationWait(t->id,t->epoch,popularPage,true);{SelectGuard guard(agentSelecting);owner->navigate(t->id,popularPage);}
 return true;
}
void HellyPanel::pollPopular(ULONGLONG now){
 if(now>popularDeadline){haltTask(L"Не удалось подтвердить нужный порядок видео. Видео не было открыто.");return;}
 if(snapshot)return;
 if(!currentDocument()||!sameTarget(requestURL,popularPage,fixture())){haltTask(L"Страница канала изменилась.");return;}
 auto script=helly::youtubeVideoSortScript(popularPage,sortChoice,false,{},fixture());
 if(script.empty()){haltTask(L"Сортировка недоступна.");return;}
 snapshot=true;auto serial=sequence;auto weak=owner->weak_from_this();
 auto hr=owner->web()->ExecuteScript(script.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
 [weak,serial](HRESULT status,LPCWSTR result){
  auto w=weak.lock();if(!w||!w->alive)return S_OK;auto& panel=w->helly;
  if(panel.sequence!=serial||panel.popularStage!=2)return S_OK;
  panel.snapshot=false;
  if(!panel.currentDocument()){panel.haltTask(L"Страница канала изменилась.");return S_OK;}
  auto page=SUCCEEDED(status)&&result?helly::decodeYoutubePopular(result,panel.popularPage,panel.fixture()):std::nullopt;
  auto delay=[&]{panel.nextStepAt=GetTickCount64()+450;w->app.wake();};
  if(!page||page->pending){if(page&&page->pending&&panel.popularSortIssued)panel.popularSawPending=true;delay();return S_OK;}
  if(!page->selected){
   if(panel.popularSortIssued||page->signature.empty()||page->gridSignature.empty()){delay();return S_OK;}
   auto select=helly::youtubeVideoSortScript(panel.popularPage,panel.sortChoice,true,page->signature,panel.fixture());
   if(select.empty()){panel.haltTask(L"Сортировка не подтверждена.");return S_OK;}
   panel.popularPriorGrid=page->gridSignature;panel.popularSortIssued=true;panel.snapshot=true;panel.popularSelectedAt=GetTickCount64();if(!panel.sortOnly)++panel.taskActions;
   auto selected=w->web()->ExecuteScript(select.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
    [weak,serial](HRESULT status2,LPCWSTR answer){
     if(auto window=weak.lock();window&&window->alive){auto& p=window->helly;if(p.sequence==serial&&p.popularStage==2){p.snapshot=false;
      if(FAILED(status2)||!answer||Str(answer)!=L"true"){p.haltTask(L"Не удалось выбрать популярные видео.");}
      else{p.nextStepAt=GetTickCount64()+850;window->app.wake();}}}
     return S_OK;
    }).Get());
   if(FAILED(selected)){panel.snapshot=false;panel.haltTask(L"Не удалось прочитать сортировку.");}
   return S_OK;
  }
  if(page->firstVideo.empty()||page->gridSignature.empty()||
     (panel.popularSortIssued&&(panel.popularPriorGrid.empty()||page->gridSignature==panel.popularPriorGrid))){
   panel.popularStable=0;delay();return S_OK;
  }
  if(panel.popularCandidate==page->firstVideo&&panel.popularGridCandidate==page->gridSignature)++panel.popularStable;
  else{panel.popularCandidate=page->firstVideo;panel.popularGridCandidate=page->gridSignature;panel.popularStable=1;}
  if(panel.popularStable<2||GetTickCount64()-panel.popularSelectedAt<1000){delay();return S_OK;}
  if(panel.sortOnly){
   panel.popularStage=0;panel.sortOnly=false;panel.popularPage.clear();panel.popularCandidate.clear();
   panel.finishAction(L"Сортировка применена и список обновлён.",true);return S_OK;
  }
  if(!w->networkAllowed(page->firstVideo)||!panel.currentDocument()){panel.haltTask(L"Адрес видео не подтвержден.");return S_OK;}
  panel.popularTitle=cleanLabel(page->firstTitle,100);panel.popularStage=3;++panel.taskActions;
  auto t=w->tabs.active();panel.beginNavigationWait(t->id,t->epoch,page->firstVideo,true);
  {SelectGuard guard(panel.agentSelecting);w->navigate(t->id,page->firstVideo);}
  return S_OK;
 }).Get());
 if(FAILED(hr)){snapshot=false;haltTask(L"Не удалось прочитать список видео.");}
}
void HellyPanel::bindDocument(){
 auto t=owner->tabs.active();auto v=owner->current();requestTab=t?t->id:0;requestEpoch=t?t->epoch:0;
 requestGeneration=v?v->generation:0;requestURL=t?t->url:Str{};
}
// An unreadable observed source supplies no evidence or context. A fresh
// search uses only the original user's words, not the rejected document.
static bool nextPublicComparisonSearch(HellyPanel& panel){
 if(!panel.owner||panel.owner->privateMode||panel.config.mode!=helly::Mode::api||
    panel.config.level!=helly::Level::think||!panel.config.publicResearch()||
    !panel.currentDocument()||!panel.proposed.empty()||!panel.pendingToolCall.empty()||
    panel.taskActions>=panel.config.taskBudget().actions||
    helly::verifiedResearchLink(panel.context,panel.requestURL).empty()||
    !helly::comparisonSearchContext(panel.config,panel.context,panel.context.pageUrl,panel.lastUser,panel.fixture()))return false;
 // Revisit the observed SERP when it still contains another viable result.
 // The previous snapshot is used only to decide whether to return; capture
 // it again before opening any result so a stale link is never authority.
 if(helly::matchingComparisonResult(panel.config,panel.context,panel.context.pageUrl,panel.lastUser,panel.fixture(),panel.actionKeys,panel.researchSources)){
   const auto previous=panel.context.pageUrl;const auto tab=panel.owner->tabs.active();
   if(!tab)return false;
   panel.context={};panel.researchReturning=true;
   panel.beginNavigationWait(tab->id,tab->epoch,previous,true);
   {SelectGuard guard(panel.agentSelecting);panel.owner->navigate(tab->id,previous);}return true;
 }
 const auto queries=helly::publicResearchReformulations(panel.lastUser,!panel.researchSources.empty());
 for(const auto& query:queries){
   const auto key=L"search|"+lower(trim(query))+L"|0|";
   helly::Action search{L"search",query,0};
   if(std::find(panel.actionKeys.begin(),panel.actionKeys.end(),key)!=panel.actionKeys.end()||
      helly::actionDecision(search,{},panel.requestURL,panel.lastUser,false,panel.fixture(),&panel.config)!=helly::Decision::allow)continue;
   panel.conversation.push_back({false,L"[Native browser observation] A public search result was reached but its contents could not be verified. Do not use it as evidence.",{},{},false,true});
   panel.context={};panel.proposed.push_back(std::move(search));panel.localPlan=true;panel.nextAction();return true;
 }
 return false;
}
static bool synthesizeReadSources(HellyPanel& panel,ULONGLONG serial){
 if(panel.researchSources.empty()||!panel.proposed.empty()||!panel.pendingToolCall.empty()||!panel.config.publicResearch()||panel.owner->privateMode)return false;
 Str prompt=L"[Public research synthesis] Answer the original question now. Use only the source excerpts below as factual evidence; distinguish claims, tests and rumors. Point out material disagreement and missing information, including when the names in the question are ambiguous. Cite the exact URL next to the finding it supports. State how many distinct source pages were read; different websites may repeat the same report. Follow the requested format, including a compact Markdown table if requested. Original question: "+panel.lastUser;
 for(const auto& source:panel.researchSources)prompt+=L"\nVerified source URL: "+source.pageUrl+helly::deliberationEvidence(source);
 panel.conversation.push_back({true,std::move(prompt),{},{},false,true});
 panel.start(serial,{});return true;
}
void HellyPanel::captureContext(ULONGLONG serial,bool manual,bool continuation){
 if(!owner||sequence!=serial||owner->privateMode)return;
 auto t=owner->tabs.active();auto u=parse(requestURL);auto title=t?cleanLabel(t->label(),140):Str{};
 if(const auto local=developerOrigin();!local.empty()&&(!u||u->origin()!=local)){
  haltTask(L"Внешняя страница недоступна для mock-модели. Вернитесь вручную: "+local+L"/developer",false);return;
 }
 const auto developer=developerOrigin();const bool dev=!developer.empty()&&u&&u->origin()==developer;
 const bool automatic=!manual&&config.mode!=helly::Mode::mail&&config.autoContext&&t&&u&&(dev||helly::autoContextEligible(lastUser,requestURL,title,owner->privateMode,fixture(),continuation,config.publicResearch()));
 helly::Context attached;contextTabs.clear();contextTabEpochs.clear();
 if(dataPolicy(*this)){
  if(manual&&(manualConsentSerial!=serial||!u||!t||t->loading||t->failed||!owner->web())){
   haltTask(L"Контекст не передан: прикрепите публичную страницу заново.",false);return;
  }
  if(!manual&&automatic&&!config.contextDisclosureAccepted()){
   haltTask(L"Контекст не передан: сначала разрешите автоконтекст в настройках.",false);return;
  }
  // The attachment is this page only. Do not export titles of other tabs;
  // even the active title is included only after the DOM privacy check succeeds.
 }else if(manual){for(auto& tab:owner->tabs.items){attached.tabs.push_back(cleanLabel(tab.label(),140));contextTabs.push_back(tab.id);contextTabEpochs.push_back(tab.epoch);}}
 if((!manual&&!automatic)||!u||!owner->web()||!t||t->loading||t->failed){
  if(continuation&&!manual&&nextPublicComparisonSearch(*this))return;
  if(continuation&&!manual&&synthesizeReadSources(*this,serial))return;
  if(continuation&&config.autoContext&&u&&!automatic){haltTask(L"Автоконтекст недоступен для этой страницы. Дальнейшие действия остановлены.");return;}
  start(serial,std::move(attached));return;
 }
 const bool researchSource=!manual&&!dev&&continuation&&config.level==helly::Level::think&&config.publicResearch()&&
    currentDocument()&&!helly::verifiedResearchLink(context,requestURL).empty()&&
    helly::comparisonSearchContext(config,context,context.pageUrl,lastUser,fixture());
 const bool collectionSearch=!manual&&!dev&&continuation&&helly::publicCollectionRequest(config,lastUser);
 snapshot=true;setMood(Thinking);refresh();auto origin=u->origin(),url=requestURL;auto script=helly::pageScript(nullptr,nullptr,origin,fixture(),dev,config.publicResearch()||collectionSearch,researchSource?url:Str{});auto weak=owner->weak_from_this();
 auto hr=owner->web()->ExecuteScript(script.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
 [weak,serial,origin,title,url,manual,continuation,dev,researchSource,collectionSearch,attached=std::move(attached)](HRESULT status,LPCWSTR result)mutable{
  if(auto w=weak.lock();w&&w->alive&&w->helly.sequence==serial&&w->helly.snapshot){
   auto& panel=w->helly;panel.snapshot=false;
   if(!panel.currentDocument()){
    panel.contextTabs.clear();panel.contextTabEpochs.clear();panel.haltTask(L"Во время чтения страница изменилась. Данные не отправлены.");return S_OK;
   }
   if(SUCCEEDED(status)&&result){
    // Consent controls are handled by an exact-document, local script.
    // No consent text or page content is ever sent from these responses.
    // WebView2 may serialize object keys in sorted order. Match the
    // complete local two-field result in either possible order.
    const auto consentResult=[&](const Str& key){
      const Str raw(result);return raw==L"{\"site\":\""+origin+L"\",\""+key+L"\":true}"||
        raw==L"{\""+key+L"\":true,\"site\":\""+origin+L"\"}";
    };
    const bool changed=researchSource&&consentResult(L"researchConsentChanged");
    if(changed&&panel.captureRetries<3){
      ++panel.captureRetries;panel.continueQueued=true;panel.nextStepAt=GetTickCount64()+650;w->app.wake();return S_OK;
    }
    if(changed||(researchSource&&consentResult(L"researchConsentBlocked"))){
      if(nextPublicComparisonSearch(panel)||synthesizeReadSources(panel,serial))return S_OK;
      panel.haltTask(L"Не удалось получить открытый текст после диалога cookie. Согласие на рекламу не дано.",false);return S_OK;
    }
    if(!manual&&!dev&&!researchSource&&continuation&&panel.config.mode==helly::Mode::api&&
       panel.config.autoContext&&panel.config.safeAutonomy&&helly::publicMainStillLoading(result,origin,url)){
      // Only local polling. No provider call, no data transfer, no replay.
      // Every recapture rechecks the exact document, origin and privacy rules.
      static constexpr ULONGLONG waits[]={350,650,1200,2000};
      const auto now=GetTickCount64();
      if(panel.captureRetries<4&&now+waits[panel.captureRetries]<panel.taskDeadline){
        panel.nextStepAt=now+waits[panel.captureRetries++];panel.continueQueued=true;w->app.wake();return S_OK;
      }
      panel.haltTask(L"Основное содержимое страницы ещё загружается. Не стал выдавать заглушку за результат.",false);return S_OK;
    }
    auto page=dev?helly::decodeDeveloperPage(result,origin,title,url):manual?helly::decodePage(result,origin,title):helly::decodeAutoPage(result,origin,title,url,panel.lastUser,w->privateMode,panel.fixture(),continuation,panel.config.publicResearch()||collectionSearch,researchSource);
    const bool pendingSearch=!manual&&!dev&&continuation&&helly::pendingSearchScope(result,origin,url,panel.fixture());
    const bool returnedSerp=continuation&&panel.context.empty()&&panel.config.level==helly::Level::think&&panel.config.publicResearch()&&
      (pendingSearch||(page&&helly::comparisonSearchContext(panel.config,*page,url,panel.lastUser,panel.fixture())));
    const bool afterSearch=!manual&&!dev&&continuation&&!panel.actionKeys.empty()&&(panel.actionKeys.back().starts_with(L"search|")||returnedSerp);
    // A successfully decoded public page may precede its result anchors.
    // Null decode retries require the narrower typed public-search signal;
    // a privacy rejection never becomes authority for context transfer.
    if(afterSearch&&panel.captureRetries<3&&
       ((page&&page->publicLinks.empty())||(!page&&pendingSearch))){
     ++panel.captureRetries;panel.continueQueued=true;panel.nextStepAt=GetTickCount64()+600;w->app.wake();return S_OK;
    }
    if(page){
     page->pageUrl=url;
     if(researchSource&&helly::verifiedResearchSource(*page)&&page->excerpt.size()>=450&&
        panel.proposed.empty()&&panel.pendingToolCall.empty()){
      // Only verified article evidence enters the answer-only stage; the
      // model no longer needs a tool or to accept page-level cookies.
      if(helly::newResearchEvidence(*page,panel.researchSources))panel.researchSources.push_back(*page);
      // Two independently verified sources suffice for an initial comparison.
      if(panel.researchSources.size()<2&&panel.taskActions+2<panel.config.taskBudget().actions&&GetTickCount64()+35000<panel.taskDeadline){
       const Str previous=panel.context.pageUrl;
       // Return only to the search page actually verified for this task.
       panel.context={};panel.researchReturning=true;
       panel.beginNavigationWait(w->tabs.active()->id,w->tabs.active()->epoch,previous,true);
       {SelectGuard guard(panel.agentSelecting);w->navigate(w->tabs.active()->id,previous);}return S_OK;
      }
      if(!synthesizeReadSources(panel,serial))panel.haltTask(L"Не удалось подтвердить материал статьи. Я не буду выдавать поисковый заголовок за источник.",false);
      return S_OK;
     }
     if(researchSource&&page->excerpt.size()<450){
      // Article bodies can hydrate after the first visible frame. Only retry
      // locally on this exact, already verified article; no new URL or export.
      if(panel.captureRetries<2&&panel.currentDocument()){
       ++panel.captureRetries;panel.continueQueued=true;panel.nextStepAt=GetTickCount64()+550;w->app.wake();return S_OK;
      }
      if(nextPublicComparisonSearch(panel)||synthesizeReadSources(panel,serial))return S_OK;
      panel.haltTask(L"Не удалось прочитать достаточно содержательного текста открытого источника. Поисковый заголовок не использован как доказательство.",false);return S_OK;
     }
     if(!manual&&!dev&&panel.config.level==helly::Level::think&&
        !w->privateMode&&panel.proposed.empty()&&panel.pendingToolCall.empty()){
      if(auto action=helly::matchingComparisonResult(panel.config,*page,url,panel.lastUser,panel.fixture(),panel.actionKeys,panel.researchSources)){
       panel.context=std::move(*page);panel.proposed.push_back(std::move(*action));panel.localPlan=true;panel.nextAction();return S_OK;
      }
      // Investigate the real public result list before paying for a model
      // turn. No invented URLs or reading of an unscoped document.
      if(helly::comparisonSearchContext(panel.config,*page,url,panel.lastUser,panel.fixture())&&panel.taskActions<panel.config.taskBudget().actions){
       const Str marker=L"|"+url+L"|";
       const auto scrolls=std::count_if(panel.actionKeys.begin(),panel.actionKeys.end(),[&](const Str& key){return key.starts_with(L"scroll|")&&key.find(marker)!=Str::npos;});
       if(scrolls<2){
        helly::Action readMore{L"scroll",L"",scrolls==0?420:600};
        if(helly::actionDecision(readMore,*page,url,panel.lastUser,false,panel.fixture(),&panel.config)==helly::Decision::allow){
         panel.context=std::move(*page);panel.proposed.push_back(readMore);panel.localPlan=true;panel.nextAction();return S_OK;
        }
       }
       const auto searches=helly::publicResearchReformulations(panel.lastUser,!panel.researchSources.empty());
       for(const auto& query:searches){
        const auto key=L"search|"+lower(trim(query))+L"|0|";
        helly::Action search{L"search",query,0};
        if(std::find(panel.actionKeys.begin(),panel.actionKeys.end(),key)==panel.actionKeys.end()&&helly::actionDecision(search,*page,url,panel.lastUser,false,panel.fixture(),&panel.config)==helly::Decision::allow){
         panel.context=std::move(*page);panel.proposed.push_back(std::move(search));panel.localPlan=true;panel.nextAction();return S_OK;
        }
       }
      }
     }
     if(!manual&&continuation&&synthesizeReadSources(panel,serial))return S_OK;
     if(afterSearch&&(panel.config.publicResearch()||collectionSearch)&&panel.config.mode==helly::Mode::api&&
        !w->privateMode&&panel.proposed.empty()&&panel.pendingToolCall.empty()){
      if(auto action=helly::matchingNavigationResult(panel.config,*page,url,panel.lastUser,panel.fixture())){
       panel.context=std::move(*page);panel.proposed.push_back(std::move(*action));panel.localPlan=true;panel.nextAction();return S_OK;
      }
     }
     if(manual)page->tabs=std::move(attached.tabs);
     else panel.trace(L"Автоконтекст: "+origin+L" → "+panel.config.destination());
     panel.start(serial,std::move(*page));return S_OK;
    }
    if(!manual&&!continuation){panel.trace(L"Контекст этой страницы не передан.");panel.start(serial,{});return S_OK;}
   }
   if(!manual&&!dev&&continuation&&(nextPublicComparisonSearch(panel)||synthesizeReadSources(panel,serial)))return S_OK;
   panel.contextTabs.clear();panel.contextTabEpochs.clear();
   panel.haltTask(FAILED(status)||!result?L"Браузер не смог прочитать текущую страницу. Данные не отправлены.":L"На этой странице нет доступного публичного контекста для следующего шага. Данные не отправлены.");
  }return S_OK;
 }).Get());
 if(FAILED(hr)){snapshot=false;haltTask(L"Не удалось прочитать страницу. Контекст не отправлен.");}
}
void HellyPanel::stopOwnedNavigation(){
 if(!waitNavigation||!owner)return;
 if(waitTab&&waitNavigationId){cancelledTab=waitTab;cancelledNav=waitNavigationId;}
 auto t=owner->tabs.active();
 if(t&&t->id==waitTab&&t->loading&&
    ((!waitTarget.empty()&&sameTarget(waitTarget,t->pending,fixture()))||(waitNavigationId&&t->navigation==waitNavigationId)))owner->stopNavigation();
}
void HellyPanel::finishTool(Str observation){
 if(pendingToolCall.empty())return;
 conversation.push_back({false,std::move(observation),std::exchange(pendingToolCall,Str{}),{},true});
}
void HellyPanel::haltTask(Str reason,bool error){
 lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();interactionFollowupAuthorized=false;developerDirectNavigation=false;
 stopOwnedNavigation();researchRecovering=researchReturning=false;researchSources.clear();if(interactionIssued||semanticIssued)reason+=L" Результат действия не подтверждён; проверьте кнопку вручную.";interactionStage=0;interactionIssued=false;semanticStage=0;semanticIssued=false;semanticIdentity.clear();semanticCommand={};popularStage=0;popularSortIssued=false;popularPage.clear();popularCandidate.clear();popularTitle.clear();finishTool(L"Task stopped: "+reason);approvedContinuation=false;
 if(!conversation.empty()&&conversation.back().user&&conversation.back().text.starts_with(L"Continue the original request below,"))conversation.pop_back();
 if(job){job->cancelled=true;auto expected=helly::Job::GoogleApprovalDecision::pending;job->googleDecision.compare_exchange_strong(expected,helly::Job::GoogleApprovalDecision::cancel);}job.reset();snapshot=runningAction=autoQueued=autoExecuting=waitNavigation=continueQueued=retryQueued=localPlan=false;
 ++sequence;proposed.clear();context={};contextTabs.clear();contextTabEpochs.clear();
 offerContinue=resumingMail&&!pendingResumeNonce.empty();resumingMail=recoveredPlan=false;lastRequestFailed=false;lastProviderError=false;
 append(false,std::move(reason),true);setMood(error?Error:Idle);if(batchActive)finishBatch(false);else refresh();
}
void HellyPanel::beginNavigationWait(Id id,Id epoch,const Str& target,bool needEpoch){
 waitTab=id;waitEpoch=epoch;waitSeenEpoch=waitNavigationId=0;waitTarget=target;waitNeedEpoch=needEpoch;waitCompletesGoal=researchRecovering=false;
 const bool sourceRead=owner&&config.mode==helly::Mode::api&&config.level==helly::Level::think&&config.publicResearch()&&
   helly::comparisonSearchContext(config,context,context.pageUrl,lastUser,fixture())&&!helly::verifiedResearchLink(context,target).empty();
 // A single slow external article must not consume the whole reading budget.
 waitUntil=GetTickCount64()+(sourceRead?12000:25000);nextStepAt=GetTickCount64()+70;runningAction=false;waitNavigation=true;setMood(Navigating);refresh();owner->app.wake();
}
bool HellyPanel::observeNavigation(Id id,const Str& uri,Id nav,bool userInitiated,const Str& issued,bool redirected){
 if(lastVerifiedInteraction&&lastVerifiedInteraction->tab==id)lastVerifiedInteraction.reset();
 if(lastVerifiedSemantic&&lastVerifiedSemantic->tab==id)lastVerifiedSemantic.reset();
 if(oauthOperation||resumingMail)return true;
 if(cancelledNav&&id==cancelledTab&&nav==cancelledNav&&!userInitiated)return false;
 if(!waitNavigation){
  if(batchActive&&!batchDispatch&&!agentSelecting&&id==requestTab){
   if(batchWaitTab==id&&!batchWaitTarget.empty()&&sameTarget(batchWaitTarget,uri,fixture())&&(!batchNavId||batchNavId==nav))batchNavId=nav;
   else {haltTask(L"Страница изменилась во время мультитаска. Остальные задачи остановлены.",false);return true;}
  }
  if(!agentSelecting&&id==requestTab&&(job||snapshot||autoQueued||continueQueued||retryQueued||popularStage||interactionStage||semanticStage||!proposed.empty()))haltTask(L"Страница изменилась. Действие отменено.");
  return true;
 }
 if(id!=waitTab)return true;
 const bool consent=redirected&&waitNavigationId&&waitNavigationId==nav&&youtubeConsentTarget(waitTarget,uri);
 const bool different=!waitTarget.empty()&&!sameTarget(waitTarget,uri,fixture())&&!consent;
 const bool replaced=waitNavigationId&&waitNavigationId!=nav;
 // WebView2 treats Navigate() initiated by the host as user-initiated too.
 // Accept that bit only on the first exact native issued request that we
 // own. Window::navigate separately invalidates any user-originated call.
 const bool historyFirst=!waitNavigationId&&!redirected&&waitTarget.empty()&&id==requestTab&&!proposed.empty()&&
    (proposed.front().type==L"back"||proposed.front().type==L"forward");
 const bool ownedFirst=historyFirst||(!waitNavigationId&&!redirected&&!issued.empty()&&!waitTarget.empty()&&
    sameTarget(issued,waitTarget,fixture())&&sameTarget(uri,waitTarget,fixture()));
 if((userInitiated&&!ownedFirst&&!consent&&!(redirected&&waitNavigationId==nav&&sameTarget(waitTarget,uri,fixture())))||different||replaced){haltTask(L"Адрес изменился. Автодействия остановлены.",false);return userInitiated;}
 waitNavigationId=nav;return true;
}
void HellyPanel::observeNavigateRequest(Id id){
 if(lastVerifiedInteraction&&lastVerifiedInteraction->tab==id)lastVerifiedInteraction.reset();
 if(lastVerifiedSemantic&&lastVerifiedSemantic->tab==id)lastVerifiedSemantic.reset();
 if(oauthOperation||resumingMail||agentSelecting||(!busy()&&proposed.empty()))return;
 if(id==requestTab||(waitNavigation&&id==waitTab))haltTask(L"Пользователь изменил адрес. Действие отменено.");
}
void HellyPanel::observeSelection(Id id){
 if(lastVerifiedInteraction&&lastVerifiedInteraction->tab!=id)lastVerifiedInteraction.reset();
 if(lastVerifiedSemantic&&lastVerifiedSemantic->tab!=id)lastVerifiedSemantic.reset();
 if(oauthOperation||resumingMail||agentSelecting||(!busy()&&proposed.empty()))return;
 if(waitNavigation){if(id!=waitTab)haltTask(L"Выбрана другая вкладка. Автодействия остановлены.",false);}
 else if(id!=requestTab)haltTask(L"Выбрана другая вкладка. Автодействия остановлены.",false);
}
void HellyPanel::scheduleContinuation(){
 if(taskRounds>=config.taskBudget().rounds||taskActions>=config.taskBudget().actions){
  if(taskRounds<config.taskBudget().rounds&&synthesizeReadSources(*this,sequence))return;
  haltTask(L"Лимит автоматических шагов достигнут. Продолжите новым запросом.",false);return;
 }
 // Long tasks retain the newest complete exchanges and original task in
 // the latest continuation. Never leave an orphan assistant/tool pair;
 // local actionKeys and document authority are not pruned.
 if(config.fullMode||config.level==helly::Level::think){
  auto units=[](const helly::Turn& t){return t.text.size()+t.toolCallId.size()+t.toolArguments.size();};
  size_t size=0;for(const auto& t:conversation)size+=units(t);
  while(conversation.size()>3&&(conversation.size()>42||size>56000)){
   const size_t count=!conversation.front().toolCallId.empty()&&!conversation.front().toolObservation&&conversation.size()>1&&
      conversation[1].toolObservation&&conversation[1].toolCallId==conversation.front().toolCallId?2:1;
   for(size_t i=0;i<count;i++)size-=units(conversation[i]);
   conversation.erase(conversation.begin(),conversation.begin()+count);
  }
  while(conversation.size()>3&&!conversation.front().user){
   const size_t count=!conversation.front().toolCallId.empty()&&!conversation.front().toolObservation&&conversation.size()>1&&
      conversation[1].toolObservation&&conversation[1].toolCallId==conversation.front().toolCallId?2:1;
   conversation.erase(conversation.begin(),conversation.begin()+count);
  }
 }
 Str continuation=L"Continue the original request below, using the verified browser observation above. Do not repeat a completed operation. If the request is complete, answer with no actions. Original user request:\n"+lastUser;
 if(config.mode==helly::Mode::api&&config.level==helly::Level::think&&config.autoContext&&context.autoAttached&&!context.excerpt.empty()){
  // Preserve previously authorized, filtered public evidence across navigation.
  // No private URL, DOM signature, controls, or additional page data is exported.
  continuation+=helly::deliberationEvidence(context);
 }
 conversation.push_back({true,std::move(continuation),{},{},false,true});
 captureRetries=0;continueQueued=true;auto page=parse(requestURL);
 const bool hydratedSearch=page&&(page->host==L"www.youtube.com"||page->host==L"youtube.com")&&page->tail.starts_with(L"/results?");
 const bool searchResult=!actionKeys.empty()&&actionKeys.back().starts_with(L"search|");
 nextStepAt=GetTickCount64()+(searchResult?750:hydratedSearch?1000:120);setMood(Thinking);refresh();owner->app.wake();
}
void HellyPanel::advanceTask(ULONGLONG now){
 if(!owner||oauthOperation)return;if(config.safeAutonomy&&taskBusy()&&taskDeadline&&now>taskDeadline){haltTask(L"Истекло время автоматической задачи.",false);return;}if(!autoQueued&&!waitNavigation&&!continueQueued&&!retryQueued&&!popularStage&&!interactionStage&&!semanticStage)return;
 if(!open||owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h)){haltTask(L"Автодействия остановлены: панель скрыта.",false);return;}
 if(now<nextStepAt){owner->app.wake();return;}
 if(retryQueued){
  retryQueued=false;
  auto current=owner->tabs.active();
  if(!current||current->id!=requestTab||current->epoch!=requestEpoch||!equivalentSearchDocument(current->url,requestURL,fixture())||(parse(requestURL)&&!currentDocument())){
   haltTask(L"Вкладка изменилась. Повтор запроса отменён.",false);return;
  }
  // Same request and previously scoped context, no replayed browser action.
  auto original=context;start(sequence,std::move(original));return;
 }
 if(autoQueued){autoQueued=false;executeAction(true);return;}
 if(waitNavigation){
  auto t=owner->tabs.active();
   // A failed read-only source must not abort the whole research task.
   // Return only to the previously verified search document. Never read
   // or bypass a failed/certificate-error page.
   if(researchRecovering){
    if(!t||t->id!=waitTab||now>waitUntil){haltTask(L"Не удалось восстановить результаты поиска после недоступного источника.");return;}
    if(t->loading){nextStepAt=now+75;owner->app.wake();return;}
    if(!t->failed&&equivalentSearchDocument(t->url,context.pageUrl,fixture())){
     bindDocument();
     if(!currentDocument()){nextStepAt=now+75;owner->app.wake();return;}
     researchRecovering=waitNavigation=autoExecuting=localPlan=false;
     proposed.clear();
     const Str observation=L"One observed public source did not load. Continue with a different visible result; do not retry or cite the failed source.";
     if(!pendingToolCall.empty())finishTool(observation);
     else conversation.push_back({false,L"[Native browser observation] "+observation,{},{},false,true});
     scheduleContinuation();return;
    }
    if(sameTarget(waitTarget,t->url,fixture())&&
       helly::comparisonSearchContext(config,context,context.pageUrl,lastUser,fixture())){
     // A native error document replaced the old page. Leave it normally
     // and navigate back to the exact public search already verified.
     const Str previous=context.pageUrl;
     researchRecovering=false;waitNavigation=false;
     proposed.clear();context={};bindDocument();
     conversation.push_back({false,L"[Native browser observation] Source could not load securely. Do not cite or revisit it; returning to verified search.",{},{},false,true});
     researchReturning=true;beginNavigationWait(t->id,t->epoch,previous,true);
     {SelectGuard guard(agentSelecting);owner->navigate(t->id,previous);}
     return;
    }
    haltTask(L"Результаты поиска изменились. Исследование остановлено.");return;
   }
   if(t&&t->id==waitTab&&(t->failed||now>waitUntil)&&
      config.mode==helly::Mode::api&&config.level==helly::Level::think&&config.publicResearch()&&autoExecuting&&
      !owner->privateMode&&proposed.size()==1&&proposed.front().type==L"open"&&
      helly::comparisonSearchContext(config,context,requestURL,lastUser,fixture())&&
      !helly::verifiedResearchLink(context,waitTarget).empty()&&
      (equivalentSearchDocument(t->url,context.pageUrl,fixture())||sameTarget(waitTarget,t->url,fixture()))&&
      taskActions<config.taskBudget().actions){
    stopOwnedNavigation();researchRecovering=true;waitUntil=now+5000;nextStepAt=now+120;owner->app.wake();return;
   }
  if(t&&t->id==waitTab&&(t->failed||now>waitUntil)&&!researchSources.empty()&&
     (researchReturning||(!proposed.empty()&&proposed.front().type==L"search"))&&config.publicResearch()){
   stopOwnedNavigation();waitNavigation=researchReturning=autoExecuting=localPlan=false;proposed.clear();
   if(synthesizeReadSources(*this,sequence))return;
  }
  if(!t||t->id!=waitTab||t->failed||now>waitUntil){haltTask(L"Остановлено: вкладка изменилась, загрузка не удалась или истекло время ожидания.");return;}
  if(t->epoch!=waitEpoch){if(waitSeenEpoch&&waitSeenEpoch!=t->epoch){haltTask(L"Вкладка снова изменилась. Автодействия остановлены.");return;}waitSeenEpoch=t->epoch;}
  auto wanted=parse(waitTarget);auto pending=parse(t->pending);
  if(wanted&&pending&&!sameTarget(waitTarget,t->pending,fixture())&&!youtubeConsentTarget(waitTarget,t->pending)){haltTask(L"Адрес загрузки изменился. Автодействия остановлены.");return;}
  if(t->loading||(waitNeedEpoch&&!waitSeenEpoch)){nextStepAt=now+75;owner->app.wake();return;}
  auto actual=parse(t->url);
  if(youtubeConsentTarget(waitTarget,t->url)){waitNavigation=false;haltTask(L"YouTube требует выбрать настройки файлов cookie. Канал ещё не открыт; завершите это действие и повторите запрос.",false);return;}
  if(wanted&&(!actual||!sameTarget(waitTarget,t->url,fixture()))){haltTask(L"Переход на другой сайт. Автодействия остановлены.");return;}
  bindDocument();
  if(actual&&!currentDocument()){nextStepAt=now+75;owner->app.wake();return;}
  waitNavigation=false;
  if(std::exchange(researchReturning,false)){scheduleContinuation();nextStepAt=GetTickCount64()+1200;return;}
  if(semanticStage==3){
   if(!waitNavigationId||!actual||!currentDocument()||!sameTarget(waitTarget,t->url,fixture())){
    finishSemantic(L"Не удалось подтвердить переход в раздел.",false);return;
   }
   finishSemantic(semanticCommand.operation==helly::LocalSemanticAction::link?L"Ссылка открыта: "+semanticCommand.label+L".":L"Открыт раздел: "+semanticSectionLabel(semanticCommand.label)+L".",true);return;
  }
  if(developerDirectNavigation){developerDirectNavigation=false;append(false,L"Страница открыта. Контекст не передан mock-модели.",true);setMood(Success);refresh();return;}
  if(popularStage==1){popularStage=2;nextStepAt=now+450;setMood(Thinking);refresh();owner->app.wake();return;}
  if(popularStage==3){
   popularStage=0;
   const Str order=sortChoice==helly::YoutubeVideoSort::oldest?L"самое раннее":sortChoice==helly::YoutubeVideoSort::latest?L"самое новое":L"самое популярное";
   append(false,L"Открыто "+order+L" видео: "+popularTitle);
   conversation.push_back({false,L"[Native browser observation] Opened first video from verified selected "+order+L" sort.",{},{},false,true});
   popularPage.clear();popularCandidate.clear();popularTitle.clear();if(batchActive)batchGoalVerified=true;setMood(Success);refresh();return;
  }
  if(!config.autoContext&&!proposed.empty()&&wantsContinuation(lastUser,proposed.front().type)){autoExecuting=false;finishAction(L"Страница загружена. Чтобы прочитать её, включите автоконтекст или прикрепите страницу.",true);return;}
   auto heading=cleanLabel(t->label(),80);
   const auto host=actual?actual->host:Str{};
   const bool reached=waitCompletesGoal&&waitNavigationId&&actual&&currentDocument()&&sameTarget(waitTarget,t->url,fixture());
   if(batchActive&&batchSearchGoal&&waitNavigationId&&actual&&currentDocument()&&!proposed.empty()&&proposed.front().type==L"search")batchGoalVerified=true;
   if(batchActive&&batchNeedsGoal&&helly::pageRelativeIntent(lastUser)&&waitNavigationId&&actual&&currentDocument()&&
      !proposed.empty()&&(proposed.front().type==L"open"||proposed.front().type==L"new_tab"||proposed.front().type==L"back"||proposed.front().type==L"forward"))batchGoalVerified=true;
   finishAction(reached?L"Открыто: "+(heading.empty()?host:heading):L"Страница загружена: "+host+(heading.empty()?Str{}:L" · "+heading),true,reached);return;
 }
 if(interactionStage){pollInteraction(now);return;}
 if(semanticStage){pollSemantic(now);return;}
 if(popularStage==2){pollPopular(now);return;}
 if(continueQueued){continueQueued=false;if(!currentDocument()&&parse(requestURL)){haltTask(L"Страница изменилась. Автодействия остановлены.");return;}if(auto t=owner->tabs.active();t&&equivalentSearchDocument(t->url,requestURL,fixture()))requestURL=t->url;captureContext(sequence,false,true);}
}

bool HellyPanel::sameSearchDocument(const Str& a,const Str& b){return equivalentSearchDocument(a,b);}
bool HellyPanel::currentDocument()const{
 auto t=owner?owner->tabs.active():nullptr;auto v=owner?owner->current():nullptr;
 if(!t||t->id!=requestTab||t->epoch!=requestEpoch||!equivalentSearchDocument(t->url,requestURL,fixture())||!v||v->generation!=requestGeneration||t->loading||t->failed||!owner->web())return false;
 wv::Text source;return SUCCEEDED(owner->web()->get_Source(&source.p))&&equivalentSearchDocument(source.str(),requestURL,fixture());
}
void HellyPanel::start(ULONGLONG serial,helly::Context attached){
 lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();
 if(!owner||sequence!=serial)return;
 if(dataPolicy(*this)){
  if(!storedPermissionsCurrent(*this)){
   haltTask(L"Запрос не отправлен: настройки подключения или разрешения изменились в другом окне. Откройте настройки Хелли и повторите запрос.",false);return;
  }
  if(!attached.empty()&&!config.contextDisclosureAccepted()&&manualConsentSerial!=serial){
   haltTask(L"Контекст не передан: нет разрешения на передачу данных страницы.",false);return;
  }
  if(!approveProvider(*this)){
   // Declined request must not be included silently in a later chat.
   conversation.clear();context={};contextTabs.clear();contextTabEpochs.clear();
   haltTask(L"Запрос не отправлен: разрешение на передачу провайдеру не получено.",false);return;
  }
 }
 if(taskRounds>=config.taskBudget().rounds){haltTask(L"Достигнут лимит запросов модели.",false);return;}++taskRounds;context=std::move(attached);if(!context.empty())browserTurn=true;helly::Request req{config,conversation,context};req.config.clearInactive();req.nativeTools=fixture();const auto dev=developerOrigin();if(!dev.empty()){
  auto page=parse(requestURL);if(!page||page->origin()!=dev||!currentDocument()||context.site!=dev||context.pageUrl!=requestURL){
   haltTask(L"Developer-Web: внешние страницы и контекст не передаются.",false);return;
  }
  if(req.config.mode!=helly::Mode::api||req.config.endpoint!=dev+L"/v1/chat/completions"||req.config.model!=L"developer-fixture"||req.config.key!=L"developer-local-only"||!req.config.fallbackModel.empty()){haltTask(L"Developer sandbox: локальный mock API зафиксирован.",false);return;}
 }
 if(config.mode==helly::Mode::mail&&config.useOAuth){if(!oauthReady()){haltTask(L"Для отправки подтвердите аккаунт Google в настройках.");return;}req.oauth=oauth;}
 if(owner->app.probe&&owner->app.probe->localOnly()){auto u=parse(req.config.endpoint);if(req.config.mode==helly::Mode::mail||!u||(u->host!=L"127.0.0.1"&&u->host!=L"[::1]")){append(false,L"В тестовом режиме внешние API отключены.",true);setMood(Error);refresh();return;}}
 job=std::make_shared<helly::Job>();setMood(Thinking);refresh();auto active=job;auto weak=owner->weak_from_this();auto app=&owner->app;
 app->onDisk([app,weak,active,req=std::move(req)]()mutable{auto result=helly::exchange(req,*active);
 app->post([weak,active,result=std::move(result)]()mutable{if(auto w=weak.lock();w&&w->alive)w->helly.receive(active,std::move(result));});});
}
void HellyPanel::resumeMail(const Str& nonce){
 if(!owner||busy()||setup||!configured||!validResumeNonce(nonce)||config.mode!=helly::Mode::mail||!config.useOAuth||!oauthReady()||fixture())return;
 // This request is a read-only correlation lookup. No page, prior messages,
 // user text, or new outbound email body is supplied to the transport.
 attach=false;context={};contextTabs.clear();contextTabEpochs.clear();proposed.clear();
 autoQueued=autoExecuting=waitNavigation=continueQueued=localPlan=false;
 pendingResumeNonce=nonce;resumingMail=true;recoveredPlan=false;taskRounds=taskActions=0;lastRequestFailed=lastProviderError=offerContinue=false;
 ++sequence;bindDocument();auto active=std::make_shared<helly::Job>();active->stage=helly::Job::Stage::waiting;job=active;
 helly::Request req{config,{}, {},oauth};req.config.clearInactive();req.resumeNonce=nonce;
 trace(L"Ищу ответ на существующее письмо GLASS / Helly "+nonce+L". Новое письмо не отправляю.");
 setMood(Thinking);refresh();auto weak=owner->weak_from_this();auto app=&owner->app;
 app->onDisk([app,weak,active,req=std::move(req)]()mutable{
  auto result=helly::exchange(req,*active);
  app->post([weak,active,result=std::move(result)]()mutable{if(auto w=weak.lock();w&&w->alive)w->helly.receive(active,std::move(result));});
 });
}
void HellyPanel::receive(const std::shared_ptr<helly::Job>& active,helly::Result result){
 if(job!=active||active->cancelled)return;job.reset();localPlan=false;
 if(result.fromMail&&!result.error.empty()&&!result.reply.empty()){
  // Confirmed mail content could not be parsed into an actionable response.
  // Display as inert text only; never extract a plan, activate a URL, pass
  // this fallback into a model, or offer a duplicate-send retry.
  resumingMail=recoveredPlan=false;pendingResumeNonce.clear();proposed.clear();context={};contextTabs.clear();contextTabEpochs.clear();
  offerContinue=lastRequestFailed=lastProviderError=false;
  append(false,result.reply);append(false,result.error,true);setMood(Error);refresh();return;
 }
 if(std::exchange(resumingMail,false)){
  proposed.clear();context={};contextTabs.clear();contextTabEpochs.clear();lastProviderError=false;
  if(!result.error.empty()){append(false,result.error,true);offerContinue=true;setMood(Error);}
  else{
   pendingResumeNonce.clear();offerContinue=lastRequestFailed=false;
   if(!result.reply.empty())append(false,result.reply);
   if(result.fromMail){
    // Recovery transport is read-only. A validated public navigation may
    // be proposed separately, but mail actions always require user approval.
    bindDocument();
    for(auto& action:result.actions)if((action.type==L"open"||action.type==L"new_tab")&&!action.text.empty()&&
        helly::actionDecision(action,{},requestURL,lastUser,owner->privateMode,fixture(),&config)!=helly::Decision::block)proposed.push_back(std::move(action));
   }
   recoveredPlan=!proposed.empty();if(recoveredPlan)nextAction();else setMood(Success);
  }
  refresh();return;
 }
 if(config.safeAutonomy&&(!open||owner->pageFullscreen||IsIconic(owner->h)||!IsWindowVisible(owner->h))){haltTask(L"Автодействия остановлены: панель скрыта.",false);return;}
 if(config.mode==helly::Mode::api&&!context.pageUrl.empty()&&!currentDocument()){
  // A slow result (even a text-only one) cannot be presented as an
  // observation of a new SPA document or authorize further actions there.
  haltTask(L"Пока Хелли ждала ответ, страница изменилась. Результат для прежней страницы не использован.",false);return;
 }
 if(!result.error.empty()){
  // Full Mode may wait for a known free-provider capacity error, without
  // replaying any browser action. Never retry safety/refusal, unknown 503,
  // authentication, missing/paid model, mail, or a daily quota with no wait.
  const bool full=config.mode==helly::Mode::api&&config.fullMode&&config.autoContext&&config.safeAutonomy&&config.isOpenRouter()&&
    (config.model==L"openrouter/free"||config.model.ends_with(L":free"));
  const bool knownTemporary=(result.temporaryCapacity&&(result.httpStatus==502||result.httpStatus==503||result.httpStatus==504))||
    (result.httpStatus==429&&result.retryAfterSeconds>0);
  if(full&&result.usedModel==config.model&&result.retryable&&knownTemporary&&result.retryAfterSeconds<=120&&providerRetries<3&&
     taskRounds<config.taskBudget().rounds&&!pendingToolCall.size()){
   const auto seconds=std::max<long>(result.retryAfterSeconds,5L<<providerRetries);
   const auto due=GetTickCount64()+static_cast<ULONGLONG>(seconds)*1000;
   if(due<taskDeadline){
    ++providerRetries;retryQueued=true;nextStepAt=due;offerContinue=lastRequestFailed=lastProviderError=false;
    trace(L"API временно недоступен. Повтор через "+std::to_wstring(seconds)+L" с.");
    setMood(Thinking);refresh();owner->app.wake();return;
   }
  }
  const bool recovery=config.mode==helly::Mode::mail&&config.useOAuth&&validResumeNonce(result.resumeUuid);
  lastRequestFailed=result.retryable&&!recovery;lastProviderError=result.retryable&&!recovery;
  autoQueued=autoExecuting=continueQueued=waitNavigation=false;proposed.clear();
  if(!conversation.empty()&&conversation.back().user)conversation.pop_back();
  append(false,result.error,true);setMood(Error);
  if(recovery){pendingResumeNonce=result.resumeUuid;offerContinue=true;
   append(false,L"Восстановите ответ на существующее письмо. Новое письмо не будет отправлено.",true);}
  else if(result.retryable)append(false,L"Можно повторить запрос или изменить модель в настройках подключения. Можно открыть ChatGPT отдельно.",true);
 }
 else{
  const bool synthesis=!conversation.empty()&&conversation.back().user&&conversation.back().taskInternal&&
     conversation.back().text.starts_with(L"[Public research synthesis]");
  if(synthesis&&(!result.actions.empty()||!result.toolCallId.empty()||!result.toolError.empty())){
    // Never execute a browser action during the answer-only stage, even
    // if a provider ignores tool_choice=none. Retry the format once.
    if(toolRepairs<1&&taskRounds<config.taskBudget().rounds){
      ++toolRepairs;conversation.back().text+=L"\nReturn only the final textual comparison, without a tool call or action.";
      start(sequence,{});return;
    }
    haltTask(L"Источники прочитаны, но модель не сформировала текстовый итог.",false);return;
  }
  if(!result.toolCallId.empty()||!result.actions.empty())browserTurn=true;
  if(!result.toolCallId.empty()&&config.mode!=helly::Mode::mail){
    if(std::any_of(conversation.begin(),conversation.end(),[&](const auto& turn){return turn.toolCallId==result.toolCallId;})){
     haltTask(L"Duplicate tool call ID; no browser action executed.");return;
    }
    pendingToolCall=result.toolCallId;
    conversation.push_back({false,result.reply,result.toolCallId,result.toolArguments,false});
   }
   if(!result.toolError.empty()){
    // A recognized, rejected function is paired with a trusted local error.
    // No DOM action has run. Recover at most twice, within the original task.
    if(!pendingToolCall.empty())finishTool(result.toolError);
    else conversation.push_back({false,L"[Native browser observation] "+result.toolError,{},{},false,true});
    if(!config.safeAutonomy||!config.autoContext||config.mode==helly::Mode::mail||toolRepairs>=2||taskRounds>=config.taskBudget().rounds){
     haltTask(L"Модель не выбрала доступное действие. Ничего не выполнено.",false);return;
    }
    ++toolRepairs;proposed.clear();scheduleContinuation();return;
   }
   if(!synthesis&&config.level==helly::Level::think&&config.publicResearch()&&result.actions.empty()&&result.toolCallId.empty()&&!result.reply.empty()){
    const auto queries=helly::publicResearchQueries(lastUser);
    if(!queries.empty()){
     bool read=helly::verifiedResearchSource(context);
     for(const auto& t:conversation)if(t.user&&t.taskInternal&&t.text.find(L"\n[Non-search public source read]\n{")!=Str::npos)read=true;
     if(!read){
      if(auto review=helly::matchingComparisonResult(config,context,requestURL,lastUser,fixture(),actionKeys)){
       proposed.push_back(std::move(*review));localPlan=true;nextAction();return;
      }
      if(taskRounds<config.taskBudget().rounds&&taskActions<config.taskBudget().actions){
       // A real result may be below the fold or initially obscured by the
       // browser chrome. Read a fresh visible region before giving up on
       // this exact public document. Never acquire extra private scope.
       if(context.autoAttached&&context.pageUrl==requestURL&&!requestURL.empty()){
        const Str marker=L"|"+requestURL+L"|";
        const auto scrolls=std::count_if(actionKeys.begin(),actionKeys.end(),[&](const Str& key){return key.starts_with(L"scroll|")&&key.find(marker)!=Str::npos;});
        if(scrolls<2){
         helly::Action researchScroll{L"scroll",L"",scrolls==0?420:600};
         if(decisionFor(researchScroll)==helly::Decision::allow){proposed.push_back(researchScroll);localPlan=true;nextAction();return;}
        }
       }
       for(const auto& query:queries){
        auto key=L"search|"+lower(trim(query))+L"|0|";
        helly::Action search{L"search",query,0};
        if(std::find(actionKeys.begin(),actionKeys.end(),key)==actionKeys.end()&&decisionFor(search)==helly::Decision::allow){
         proposed.push_back(std::move(search));localPlan=true;nextAction();return;
        }
       }
      }
      result.reply=L"Не удалось подтвердить ответ по открытым источникам. Поисковые заголовки сами по себе не подтверждают факты.";
     }
    }
   }
   if(!synthesis&&!batchActive&&config.safeAutonomy&&config.mode==helly::Mode::api&&!owner->privateMode&&developerOrigin().empty()&&
      result.actions.empty()&&result.toolCallId.empty()&&helly::namedNavigationQuery(lastUser)){
    // A text reply cannot complete a standalone "open <service>" goal.
    // Verified navigation returns earlier in advanceTask/finishAction. A
    // search page (or a model saying "opened") is not the destination.
    const bool bound=currentDocument();
    const auto direct=helly::userNavigation(config,lastUser,false);
    if(bound&&direct&&direct->type==L"open"&&sameTarget(direct->text,requestURL,fixture())){
     offerContinue=false;append(false,L"Запрошенная страница уже открыта.");setMood(Success);refresh();return;
    }
    if(bound&&taskActions<config.taskBudget().actions){
     if(auto match=helly::matchingNavigationResult(config,context,requestURL,lastUser,fixture())){
      proposed.push_back(std::move(*match));localPlan=true;nextAction();return;
     }
    }
    const auto choices=bound?helly::ambiguousNamedDestinations(config,context,requestURL,lastUser,fixture()):std::vector<Str>{};
    Str reason=L"Открытие нужного сайта не подтверждено. Уточните название или пришлите точный адрес.";
    if(!choices.empty()){
     reason=L"Подходят несколько адресов. Какой открыть?";
     for(const auto& url:choices)reason+=L"\n"+url;
    }
    haltTask(std::move(reason),false);return;
   }
   if(synthesis&&result.actions.empty()&&result.toolCallId.empty()&&!researchSources.empty()){
    const bool russian=std::any_of(lastUser.begin(),lastUser.end(),[](wchar_t c){return (c>=L'А'&&c<=L'я')||c==L'ё'||c==L'Ё';});
    if(auto grounded=helly::checkedResearchAnswer(result.reply,researchSources,russian))result.reply=std::move(*grounded);
    else if(toolRepairs<1&&taskRounds<config.taskBudget().rounds){
     ++toolRepairs;conversation.back().text+=L"\nYour answer contains an unverified URL or no text. Use only the exact observed source URLs listed above; omit any other URL.";
     start(sequence,{});return;
    }else result.reply=helly::researchEvidenceFallback(researchSources,russian);
    researchSources.clear();
   }
   if(!result.reply.empty()&&(result.actions.empty()||!config.safeAutonomy)){append(false,result.reply,false,false,true);if(result.toolCallId.empty())conversation.push_back({false,result.reply});}
  if(!result.usedModel.empty()&&result.usedModel!=config.model)trace(L"Ответила резервная модель: "+result.usedModel);
  proposed.assign(result.actions.begin(),result.actions.end());
  if(auto query=helly::youtubeSearchQuery(lastUser);query&&!fixture()&&taskActions==0&&result.toolCallId.empty()&&!helly::pageRelativeIntent(lastUser))for(auto& action:proposed)if(action.type==L"search")action.text=*query;
  if(proposed.empty()){finishTool(L"No validated browser action was proposed.");offerContinue=false;setMood(Success);}else nextAction();
 }
 refresh();
}
void HellyPanel::cancel(){
 const bool recovering=resumingMail;const bool mailPending=config.mode==helly::Mode::mail&&job;
 const bool sent=runningAction||waitNavigation||batchWaitTab;
 if(!recovering&&!sent&&!autoExecuting&&!conversation.empty()&&conversation.back().user)conversation.pop_back();
 haltTask(recovering?L"Поиск ответа остановлен. Новые письма не отправлялись.":mailPending?L"Ожидание ответа остановлено. Уже отправленное письмо нельзя отозвать.":sent?L"Остановлено. Уже начатая операция браузера может завершиться; новых действий не будет.":L"Остановлено.",false);
}
void HellyPanel::nextAction(){
 if(proposed.empty()){setMood(Success);refresh();return;}
 if(taskActions>=config.taskBudget().actions){haltTask(L"Лимит автоматических действий достигнут.",false);return;}
 // A model may say click instead of open for a real public link.
 // Use native verified navigation instead of dispatching a site's arbitrary
 // event handler; all normal navigation policy checks must independently pass.
 if(config.safeAutonomy&&config.mode!=helly::Mode::mail){
  if(auto nav=helly::youtubeChannelTabNavigation(proposed.front(),context,requestURL,lastUser,fixture()))
   proposed.front()=std::move(*nav);
 }
 if(developerOrigin().empty()&&config.safeAutonomy&&config.mode!=helly::Mode::mail&&proposed.front().type==L"click"){
  for(const auto& e:context.elements)if(e.number==proposed.front().number&&e.role==L"link"&&!e.publicTarget.empty()){
   helly::Action nav{L"open",e.publicTarget,0};
   if(helly::actionDecision(nav,context,requestURL,lastUser,owner->privateMode,fixture(),&config)==helly::Decision::allow)
    proposed.front()=std::move(nav);
   break;
  }
 }
 if(config.mode==helly::Mode::api&&config.level==helly::Level::think&&config.publicResearch()&&proposed.front().type==L"search"){
  const auto original=decisionFor(proposed.front());
  auto used=[&](const Str& q){const auto key=L"search|"+lower(trim(q))+L"|0|";return std::find(actionKeys.begin(),actionKeys.end(),key)!=actionKeys.end();};
  // Never override a blocked/private query. A reformulated or repeated
  // public search can instead use a fresh subject directly from the owner.
  if(original!=helly::Decision::block&&(original!=helly::Decision::allow||used(proposed.front().text))){
   for(const auto& query:helly::publicResearchReformulations(lastUser,!researchSources.empty())){
    helly::Action fresh{L"search",query,0};
    if(!used(query)&&decisionFor(fresh)==helly::Decision::allow){
     proposed.front()=std::move(fresh);break;
    }
   }
  }
 }
 auto decision=decisionFor(proposed.front());
 if(decision==helly::Decision::block){haltTask(L"Это действие невозможно выполнить безопасно. Выполните его самостоятельно.");return;}
 if(proposed.front().type==L"inspect"){
  const auto tab=owner->tabs.active();
  // Fresh inspection can repair an empty initial snapshot, but cannot
  // attach an unrelated initial document merely because a model asks.
  const bool contextRelevant=!developerOrigin().empty()||context.autoAttached||
    (tab&&helly::autoContextEligible(lastUser,requestURL,tab->label(),owner->privateMode,fixture(),false,config.publicResearch()));
  if(!config.autoContext||!currentDocument()||!contextRelevant){
   haltTask(L"Не удалось получить разрешённый контекст страницы автоматически.",false);return;
  }
 }
 const auto safeSort=helly::youtubeVideoSortAction(proposed.front(),context,requestURL,lastUser,fixture());
 if(config.safeAutonomy&&config.mode!=helly::Mode::mail&&
    (decision==helly::Decision::allow&&(nativeAutoType(proposed.front().type,!developerOrigin().empty())||safeSort))){
  autoQueued=true;nextStepAt=GetTickCount64()+100;setMood(Navigating);refresh();owner->app.wake();return;
 }
 // Auto mode is deliberately non-interrupting: an unverified or
 // consequential proposal is not executed and does not open a modal.
 // The user can switch to manual mode for an intentional approved action.
 if(config.safeAutonomy&&config.mode!=helly::Mode::mail){
  if(!pendingToolCall.empty())finishTool(LR"({"status":"blocked","code":"manual_confirmation_required","executed":false,"message":"This action could not be verified as safe for automatic execution. Do not retry it or use another tool to accomplish the same unapproved side effect."})");
  haltTask(L"Действие не выполнено: его безопасность не удалось подтвердить. При необходимости включите ручной режим.",false);return;
 }
 autoExecuting=false;setMood(Navigating);
 if(config.mode==helly::Mode::mail&&!localPlan)append(false,L"Действие предложено в письме — требуется ваше подтверждение.",true);
 auto desc=approvalDetail(*this);if(desc.size()>120||approvalNeedsDetails(*this,formWidth/owner->dpi,formHeight/owner->dpi))append(false,L"Предлагаемое действие:\n"+desc,true);refresh();
}
void HellyPanel::finishAction(Str result,bool ok,bool verifiedGoal){
 runningAction=false;waitNavigation=false;const bool recovered=recoveredPlan;const bool automatic=std::exchange(autoExecuting,false);const auto completedType=proposed.empty()?Str{}:proposed.front().type;
 const auto completedTarget=proposed.empty()?Str{}:proposed.front().text;
 if(verifiedGoal){if(batchActive)batchGoalVerified=true;proposed.clear();append(false,result);}
 else if(!proposed.empty()){auto desc=helly::actionName(proposed.front(),context);proposed.pop_front();trace(desc+L"\n"+result);}
 else trace(result);
 const bool toolPending=!pendingToolCall.empty();
 offerContinue=ok&&!automatic&&!recovered;
 // Native observation history is sent back to providers. The local transcript
 // may show a full URL, but never export arbitrary private URL parameters.
 Str observation=result;
 if((completedType==L"open"||completedType==L"new_tab"||completedType==L"search")&&ok){
  if(auto page=parse(requestURL);page&&(verifiedGoal||result.starts_with(L"Страница загружена:")))
   observation=L"Verified document loaded at origin "+page->origin();
  if(config.level==helly::Level::think&&(completedType==L"open"||completedType==L"new_tab")){
   if(auto cite=helly::verifiedResearchLink(context,completedTarget);!cite.empty())observation+=L". Verified visible public source link: "+cite;
  }
 }
 if(!toolPending)conversation.push_back({false,L"[Native browser observation] "+observation,{},{},false,true});
 else if(!ok||proposed.empty()){
  if(completedType==L"inspect"&&ok)
   finishTool(LR"({"status":"ok","action":"inspect","message":"The same current document was inspected. Use the fresh policy-filtered public snapshot attached to the following request. Do not repeat inspect without a changed page or relevant navigation."})");
  else finishTool((ok?L"Browser observation: ":L"Browser action failed: ")+observation);
 }
 if(verifiedGoal){
  // The browser has observed the issued destination on the same tab and live
  // document. Do not read that page just to ask a model whether it opened.
  approvedContinuation=offerContinue=recoveredPlan=waitCompletesGoal=localPlan=false;
  context={};contextTabs.clear();contextTabEpochs.clear();setMood(Success);refresh();return;
 }
 if(!ok){proposed.clear();recoveredPlan=false;append(false,result);setMood(Error);}
 else if(!proposed.empty()){nextAction();}
 else{recoveredPlan=false;const bool approved=std::exchange(approvedContinuation,false);
  // If the model reached the correct public channel during the original rank
  // request, use the same verified browser operation as when starting there.
  // Only the original precise user intent can activate this.
  if((completedType==L"open"||completedType==L"new_tab"||completedType==L"search")&&
      config.safeAutonomy&&config.mode!=helly::Mode::mail&&!recovered&&(automatic||approved)&&startPopular()){
   offerContinue=false;return;
  }
  const auto currentIntent=lower(lastUser);
  const bool simpleScroll=completedType==L"scroll"&&(currentIntent.find(L"прокрут")!=Str::npos||currentIntent.find(L"пролист")!=Str::npos||currentIntent.find(L"scroll")!=Str::npos);
  const bool directLocal=simpleScroll||completedType==L"zoom"||completedType==L"mute"||completedType==L"unmute"||completedType==L"pause"||completedType==L"play"||completedType==L"back"||completedType==L"forward"||completedType==L"reload"||completedType==L"next_tab"||completedType==L"previous_tab"||completedType==L"switch_tab";
  const bool localOnly=(directLocal&&!wantsContinuation(lastUser,completedType))||completedType==L"bookmark"||completedType==L"bookmarks"||completedType==L"history"||completedType==L"downloads"||completedType==L"close_tab"||completedType==L"reopen_tab";
  if(!localOnly&&!recovered&&config.mode!=helly::Mode::mail&&config.autoContext&&
     (automatic||approved)&&(toolPending||config.level==helly::Level::think||wantsContinuation(lastUser,completedType))){offerContinue=false;scheduleContinuation();}
  else {append(false,result);setMood(Success);}}
 refresh();
}

void HellyPanel::scriptAction(const Str& script){
 if(!owner->web()||!currentDocument()){finishAction(L"Страница изменилась. Запросите новое действие.",false);return;}
 auto serial=sequence;auto weak=owner->weak_from_this();
 Str literal=L"\"";const wchar_t* hex=L"0123456789abcdef";for(auto ch:requestURL){literal+=L"\\u";for(int shift:{12,8,4,0})literal+=hex[(unsigned(ch)>>shift)&15];}literal+=L"\"";auto guarded=L"(()=> {if(window!==window.top||location.href!=="+literal+L")return false;return ("+script+L");})()";
 auto hr=owner->web()->ExecuteScript(guarded.c_str(),wv::Callback<ICoreWebView2ExecuteScriptCompletedHandler>(
 [weak,serial](HRESULT status,LPCWSTR result){if(auto w=weak.lock();w&&w->alive&&w->helly.sequence==serial&&w->helly.runningAction){
 auto& panel=w->helly;
 // The script result belongs to the document that received it. A same-tab
 // SPA replacement can happen without a NavigationStarting/epoch change.
 // Do not credit the new document, replay a possible mutation, or export it.
 if(!panel.currentDocument()){
  panel.haltTask(L"Страница изменилась во время действия. Результат не подтверждён; повторять действие не буду.",false);return S_OK;
 }
 bool ok=SUCCEEDED(status)&&result&&Str(result)==L"true";
 // False from our validated click/fill preflight or a no-movement
 // scroll means no DOM mutation took place. Do not repeat stale targets:
 // return a bounded, structured failure and capture the current page again.
 if(SUCCEEDED(status)&&result&&Str(result)==L"false"&&!panel.proposed.empty()&&
    (panel.proposed.front().type==L"click"||panel.proposed.front().type==L"fill"||panel.proposed.front().type==L"scroll")&&
    panel.autoExecuting&&!panel.localPlan&&panel.context.autoAttached&&panel.context.pageUrl==panel.requestURL&&
    panel.config.mode==helly::Mode::api&&panel.config.safeAutonomy&&panel.config.autoContext&&
    panel.toolRepairs<2&&panel.taskRounds<panel.config.taskBudget().rounds){
  ++panel.toolRepairs;panel.runningAction=panel.autoExecuting=panel.approvedContinuation=false;panel.proposed.clear();
  const Str observation=LR"({"status":"error","code":"no_effect_or_stale_target","executed":false,"message":"The target was not confirmed or the page did not move. Use the fresh attached page and choose a different relevant step. Do not replay a stale control or scroll at the boundary."})";
  if(!panel.pendingToolCall.empty())panel.finishTool(observation);
  else panel.conversation.push_back({false,L"[Native browser observation] "+observation,{},{},false,true});
  panel.scheduleContinuation();return S_OK;
 }
 const bool scroll=!panel.proposed.empty()&&panel.proposed.front().type==L"scroll";
 panel.finishAction(scroll?(ok?L"Страница прокручена.":L"Прокрутка не подтверждена: область не сдвинулась."):
                          (ok?L"Действие передано странице.":L"Действие не подтверждено страницей."),ok);}
 return S_OK;}).Get());
 if(FAILED(hr))finishAction(L"Не удалось выполнить действие.",false);
}
void HellyPanel::executeAction(bool automatic){
 if(proposed.empty()||taskBusy()||!owner)return;
 auto a=proposed.front();auto decision=decisionFor(a);
 const auto safeSort=helly::youtubeVideoSortAction(a,context,requestURL,lastUser,fixture());
 if(decision==helly::Decision::block||(automatic&&(config.mode==helly::Mode::mail||(decision!=helly::Decision::allow||(!safeSort&&!nativeAutoType(a.type,!developerOrigin().empty())))))){haltTask(L"Действие не разрешено автоматически.");return;}
 if(taskActions>=config.taskBudget().actions){haltTask(L"Достигнут лимит действий.",false);return;}
 Str key=a.type+L"|"+(a.type==L"search"?lower(trim(a.text)):a.text)+L"|"+std::to_wstring(a.number)+L"|"+(a.type==L"search"?Str{}:requestURL);
 // Read-only repeated steps are meaningful when the verified visible
 // page context changed (e.g. scrolling revealed new material). Do not
 // confuse a repeated scroll with repeating a mutation or navigation.
 if((a.type==L"scroll"||a.type==L"inspect")&&context.autoAttached){
  Str visibleState=context.excerpt;
  for(const auto& link:context.publicLinks)visibleState+=L"|"+link.label+L"|"+link.target;
  for(const auto& control:context.elements)visibleState+=L"|"+control.signature+L"|"+control.label;
  key+=L"|"+std::to_wstring(std::hash<Str>{}(visibleState));
 }
 if(automatic&&std::find(actionKeys.begin(),actionKeys.end(),key)!=actionKeys.end()){
  if(a.type==L"inspect"&&!pendingToolCall.empty()&&toolRepairs<2&&taskRounds<config.taskBudget().rounds&&config.autoContext&&currentDocument()){
   ++toolRepairs;proposed.clear();
   finishTool(LR"({"status":"error","code":"repeated_inspection","executed":false,"message":"The same document was already inspected. The current public page snapshot is available in the attached context. Choose a different relevant browser action based on its real links and controls, or state exactly which required data is missing. Do not inspect again."})");
   scheduleContinuation();return;
  }
  haltTask(L"Повтор действия без нового результата. Автодействия остановлены.",false);return;
 }
 if(!automatic&&!owner->app.probe&&approvalNeedsDetails(*this,formWidth/owner->dpi,formHeight/owner->dpi)){auto detail=approvalDetail(*this);if(detail.size()>512){finishAction(L"Действие слишком длинное для безопасного подтверждения. Выполните его вручную.",false);return;}if(MessageBoxW(h,detail.c_str(),L"Подтвердить действие Хелли",MB_OKCANCEL|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDOK)return;}auto t=owner->tabs.active();auto web=owner->web();
 if(proposed.empty()||!t||t->id!=requestTab||t->epoch!=requestEpoch||!equivalentSearchDocument(t->url,requestURL,fixture())||t->loading){
  finishAction(L"Вкладка изменилась. Сначала отправьте новый запрос.",false);return;
 }
 // An auto-observed link is authority only in the exact bound document,
 // including the live WebView source. Do not let a same-document SPA race
 // turn stale context into an automatic navigation. Blank tabs have no context.
 if(automatic&&context.autoAttached&&!currentDocument()){haltTask(L"Страница изменилась. Автодействие отменено.");return;}
 if(owner->web()&&(!owner->current()||owner->current()->generation!=requestGeneration)){finishAction(L"Страница изменилась. Повторите запрос.",false);return;}actionKeys.push_back(std::move(key));++taskActions;autoExecuting=automatic;approvedContinuation=!automatic&&config.safeAutonomy&&config.mode!=helly::Mode::mail;runningAction=true;setMood(Navigating);refresh();auto type=a.type;
 auto completed=[&](const wchar_t* text){finishAction(text,true);};
 auto unavailable=[&]{finishAction(L"Действие недоступно в текущей вкладке.",false);};
 if(safeSort&&automatic){
  if(!currentDocument()){unavailable();return;}
  sortOnly=true;sortChoice=*safeSort;popularStage=2;popularSortIssued=popularSawPending=false;
  popularPage=requestURL;popularCandidate.clear();popularTitle.clear();popularPriorGrid.clear();popularGridCandidate.clear();
  popularStable=0;popularSelectedAt=0;popularDeadline=GetTickCount64()+25000;
  runningAction=false;nextStepAt=GetTickCount64()+100;owner->app.wake();return;
 }
 if(type==L"inspect"){
  if(!config.autoContext||!currentDocument()){
   finishAction(L"Свежий контекст недоступен. Данные страницы не отправлены.",false);return;
  }
  completed(L"Запрашиваю свежий контекст текущей страницы.");return;
 }
 if(type==L"open"||type==L"new_tab"||type==L"search"){
  auto engine=owner->app.data.settings.search;
  // An alternate public search provider is used only for a comparison
  // reformulation derived locally from the original explicit question.
  if(type==L"search"&&!fixture()&&config.level==helly::Level::think&&config.publicResearch()&&localPlan&&!researchSources.empty()){
   const auto queries=helly::comparisonResearchQueries(lastUser);
   if(queries.size()==3){
    if(a.text==queries.front()+L" comparison")engine=engine==Search::google?Search::bing:Search::google;
    else if(a.text==queries.front()+L" review")engine=engine==Search::bing?Search::google:Search::bing;
   }
  }
  auto resolved=type==L"search"?explicitSearch(a.text,engine,true):Input{Kind::address,a.text};if(type==L"search"&&resolved.kind!=Kind::search){unavailable();return;}auto target=resolved.target;
  if(type==L"search"&&fixture()){
   if(auto mapped=owner->app.probe->mapSearchTarget(target)){auto local=parse(*mapped);if(!local||local->host!=L"127.0.0.1"){unavailable();return;}target=*mapped;}
  }
  if((!target.empty()&&(!parse(target)||!owner->networkAllowed(target)))||(target.empty()&&type!=L"new_tab")){unavailable();return;}
  Id id=t->id,epoch=t->epoch;const bool verify=automatic||config.mode!=helly::Mode::mail;
  bool finalDestination=false;
  if(verify&&type!=L"search"&&!target.empty()&&developerOrigin().empty()&&config.mode==helly::Mode::api&&!owner->privateMode){
   finalDestination=exactOpenGoal(lastUser,target);
   if(!finalDestination&&helly::namedNavigationQuery(lastUser)){
    const auto direct=helly::userNavigation(config,lastUser,false);
    const auto matched=helly::matchingNavigationResult(config,context,requestURL,lastUser,fixture());
    finalDestination=(direct&&direct->type==L"open"&&direct->text==target)||(matched&&matched->text==target);
   }
  }
  auto wait=[&]{beginNavigationWait(id,epoch,target,true);waitCompletesGoal=finalDestination;};
  if(type==L"new_tab"){{SelectGuard guard(agentSelecting);id=owner->add(verify?Str{}:target);}epoch=0;if(!id){unavailable();return;}if(verify){if(target.empty()){bindDocument();completed(L"Открыта новая вкладка.");}else {wait();{SelectGuard guard(agentSelecting);owner->navigate(id,target);}}return;}}
  else {if(verify)wait();{SelectGuard guard(agentSelecting);owner->navigate(id,target);}if(verify)return;}
  completed(L"Запрошено открытие страницы.");return;
 }
 if(type==L"back"||type==L"forward"){
  if(!web||(type==L"back"?!t->canBack:!t->canForward)){unavailable();return;}
  Id id=t->id,epoch=t->epoch;if(automatic)beginNavigationWait(id,epoch,{},true);auto hr=type==L"back"?web->GoBack():web->GoForward();if(FAILED(hr))unavailable();else if(!automatic)completed(L"Переход запрошен.");return;}
 if(type==L"reload"){Id id=t->id,epoch=t->epoch;Str target=t->url;if(!web){unavailable();return;}if(automatic)beginNavigationWait(id,epoch,target,true);if(FAILED(web->Reload()))unavailable();else if(!automatic)completed(L"Обновление запрошено.");return;}
 if(type==L"close_tab"){auto id=t->id;{SelectGuard guard(agentSelecting);owner->closeTab(id);}if(owner->tabs.find(id))finishAction(L"Закрытие требует подтверждения браузера.",false);else completed(L"Вкладка закрыта.");return;}
 if(type==L"reopen_tab"){if(owner->tabs.closed.empty()){unavailable();return;}{SelectGuard guard(agentSelecting);owner->action(Reopen);}completed(L"Запрошено восстановление вкладки.");return;}
 if(type==L"next_tab"||type==L"previous_tab"){
  if(owner->tabs.items.size()<2){unavailable();return;}{SelectGuard guard(agentSelecting);owner->shift(type==L"next_tab"?1:-1);}
  if(auto selected=owner->tabs.active();automatic&&selected){beginNavigationWait(selected->id,selected->epoch,selected->pending.empty()?selected->url:selected->pending,false);return;}completed(L"Вкладка переключена.");return;}
 if(type==L"switch_tab"){
  if(a.number<=0||size_t(a.number)>contextTabs.size()||size_t(a.number)>contextTabEpochs.size()||size_t(a.number)>context.tabs.size()){unavailable();return;}auto candidate=owner->tabs.find(contextTabs[a.number-1]);if(!candidate||candidate->epoch!=contextTabEpochs[a.number-1]||cleanLabel(candidate->label(),140)!=context.tabs[a.number-1]){unavailable();return;}
  {SelectGuard guard(agentSelecting);owner->select(contextTabs[a.number-1]);}if(auto selected=owner->tabs.active();automatic&&selected){beginNavigationWait(selected->id,selected->epoch,selected->pending.empty()?selected->url:selected->pending,false);return;}completed(L"Вкладка переключена.");return;}
 if(type==L"zoom"){if(!web){unavailable();return;}owner->setZoom(a.number/100.);completed(L"Масштаб изменён.");return;}
 if(type==L"bookmark"){
  if(!parse(t->url)){unavailable();return;}if(!owner->app.data.bookmarked(t->url)){owner->app.data.toggleBookmark(t->url,t->label());owner->app.mark();}completed(L"Страница в закладках.");return;}
 if(type==L"group"){t->group=cleanLabel(a.text,64);owner->app.mark();completed(L"Группа вкладки изменена.");return;}
 if(type==L"bookmarks"||type==L"history"||type==L"downloads"){owner->show(type==L"bookmarks"?Panel::bookmarks:type==L"history"?Panel::history:Panel::downloads,PageButton);completed(L"Панель браузера открыта.");return;}
 if(type==L"find"){if(!web){unavailable();return;}owner->show(Panel::find,PageButton);setEdit(owner->filter.field,a.text);owner->onFind();completed(L"Поиск на странице запущен.");return;}
 if(type==L"click"||type==L"fill"){
  const helly::Element* expected=nullptr;for(auto& e:context.elements)if(e.number==a.number)expected=&e;
  auto origin=parse(t->url);if(!expected||!origin||origin->origin()!=context.site){unavailable();return;}
  scriptAction(helly::pageScript(&a,expected,context.site,fixture(),!developerOrigin().empty()));return;}
 if(type==L"scroll"){scriptAction(helly::scrollPageScript(a.number));return;}
 if(type==L"mute"||type==L"unmute"){if(!web||FAILED(web->put_IsMuted(type==L"mute"))){unavailable();return;}completed(L"Звук вкладки изменён.");return;}
 if(type==L"pause"){scriptAction(L"(()=>{let v=[...document.querySelectorAll('video,audio')].find(v=>!v.paused);if(!v)return false;v.pause();return true})()");return;}
 if(type==L"play"){scriptAction(L"(()=>{let v=document.querySelector('video,audio');if(!v)return false;v.play().catch(()=>{});return !v.paused})()");return;}
 if(type==L"pip"){scriptAction(L"(()=>{let v=document.querySelector('video');if(!v||!document.pictureInPictureEnabled)return false;if(document.pictureInPictureElement){document.exitPictureInPicture().catch(()=>{});return true;}v.requestPictureInPicture().catch(()=>{});return true})()");return;}
 unavailable();
}
void HellyPanel::chooseProfile(int slot){
 if(!showSlots(*this)||busy()||slot<0||slot>=helly::Config::profileCount)return;
 confirmErase=-1;setupError.clear();
 if(slot!=draftProfile){
  draftProfile=slot;
  auto profile=config.profile(slot);
  if(profile.endpoint.empty()){
   helly::Config defaults;defaults.openRouterPreset();profile.endpoint=defaults.endpoint;profile.model=L"openrouter/free";
  }
  revealed=false;setEdit(secret,L"");SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);
  SetWindowTextW(buttons[Reveal],L"Показать API-ключ");
  setEdit(endpoint,profile.endpoint);setEdit(model,profile.model);setEdit(fallback,profile.fallbackModel);
 }
 refresh();SetFocus(secret);
}
void HellyPanel::removeProfile(){
 if(!showSlots(*this)||busy()||config.profile(draftProfile).key.empty())return;
 if(confirmErase!=draftProfile){
  confirmErase=draftProfile;setupError=L"Удалить ключ "+std::to_wstring(draftProfile+1)+L"? Подтвердите галочкой.";
  refresh();return;
 }
 confirmErase=-1;auto candidate=config;
 if(!candidate.eraseProfile(draftProfile)||!candidate.save(owner->app.profiles.base)){
  setupError=L"Не удалось удалить ключ.";refresh();return;
 }
 const bool removedActive=config.activeProfile==draftProfile&&config.mode==helly::Mode::api;
 config=candidate;
 if(removedActive){
  configured=false;conversation.clear();transcript.clear();bubbleSizes.clear();context={};contextTabs.clear();
  contextTabEpochs.clear();attach=false;lastRequestFailed=lastProviderError=offerContinue=false;
  lastUser.clear();pendingResumeNonce.clear();setEdit(composer,L"");config.openRouterPreset();config.model=L"openrouter/free";
 }
 chooseMode(false);
}
void HellyPanel::chooseLevel(int n){
 if(!open||!configured||setup||busy()||!proposed.empty()||config.mode!=helly::Mode::api||
    !developerOrigin().empty()||n<0||n>2)return;
 const auto next=helly::Level(n);
 if(config.level!=next){
  auto candidate=config;candidate.level=next;
  if(next!=helly::Level::multitask)candidate.fullMode=false;
  if(!candidate.save(owner->app.profiles.base)){owner->toast(L"Не удалось сохранить режим Хелли.");return;}
  config=candidate;
  lastVerifiedNumeric.reset();lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();
  offerContinue=lastRequestFailed=lastProviderError=false;
 }
 // Keep the expanded track visible until its release spring settles.
 levelPreview=-1;
 if(owner->animation&&expandedLevel(*this)&&!transcript.empty()){levelExpanded=true;levelCollapseAt=GetTickCount64()+500;}
 else{levelExpanded=false;levelCollapseAt=0;}
 if(!owner->animation)levelPosition.reset(float(config.level));
 owner->app.wake();refresh();
 if(keyboardFocus)SetFocus(buttons[LevelPicker]);else SetFocus(composer);
}
void HellyPanel::dictate(){
 if(!open||setup||!configured||busy()||!proposed.empty()||!owner||owner->privateMode||!IsWindowVisible(composer))return;
 SetFocus(composer);
 if(owner->app.probe)return;
 if(!startVoiceTyping(inputGlass.window,composer))owner->toast(L"Для голосового ввода нажмите Win + H.");
}
void HellyPanel::command(int id){
 if(!open)return;
 if(id>=KeyFirst&&id<=KeyLast){chooseProfile(id-KeyFirst);return;}
 if(id==EraseKey){removeProfile();return;}
 if(id==ReturnChat&&setup&&configured&&!busy()&&!oauthOperation){key(VK_ESCAPE,false,false,false,buttons[ReturnChat]);return;}
 if(id!=EraseKey&&confirmErase>=0){confirmErase=-1;setupError.clear();}
 if(id!=Dismiss){bool setupControl=id==ProviderRouter||id==ProviderOther||id==Reveal||id==SaveConfig||id==Advanced||id==ModeAPI||id==ModeMail||id==ModeGoogle||id==ImportGoogle||id==ConnectGoogle||id==AutoContext||id==AutoActions||id==FullMode;if(setup!=setupControl)return;if(busy()&&id!=Send&&!(id==ConnectGoogle&&oauthOperation))return;if(!proposed.empty()&&id!=Approve&&id!=Decline)return;}
 switch(id){
 case Dismiss:close();break;
 case Dictate:dictate();break;
 case LevelPicker:chooseLevel((int(config.level)+1)%3);break;
 case SettingsButton:beginSetup(true);break;
 case ModeAPI:if(!advanced)chooseMode(false);break;
 case ModeMail:if(!advanced&&mailEnabled)chooseMode(true,false);break;
 case ModeGoogle:if(!advanced&&googleAvailable())chooseMode(true,true);break;
 case ImportGoogle:importOAuth();break;
 case ConnectGoogle:connectOAuth();break;
 case ProviderRouter:{if(setupMail)break;advanced=true;if(!router(readEdit(endpoint))){helly::Config c;c.openRouterPreset();setEdit(secret,L"");revealed=false;SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);SetWindowTextW(buttons[Reveal],setupMail?L"Показать пароль приложения":L"Показать API-ключ");setEdit(endpoint,c.endpoint);setEdit(model,L"openrouter/free");setEdit(fallback,L"");}setupError.clear();refresh();break;}
 case ProviderOther:if(setupMail)break;advanced=true;if(router(readEdit(endpoint))){setEdit(secret,L"");revealed=false;SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);SetWindowTextW(buttons[Reveal],setupMail?L"Показать пароль приложения":L"Показать API-ключ");setEdit(endpoint,L"https://api.openai.com/v1/chat/completions");setEdit(model,L"");setEdit(fallback,L"");}setupError.clear();refresh();break;
 case Advanced:if(setupMail)break;advanced=!advanced;refresh();break;
 case Reveal:if(setupOAuth)break;revealed=!revealed;SendMessageW(secret,EM_SETPASSWORDCHAR,revealed?0:L'\x2022',0);SetWindowTextW(buttons[Reveal],setupMail?(revealed?L"Скрыть пароль приложения":L"Показать пароль приложения"):(revealed?L"Скрыть API-ключ":L"Показать API-ключ"));InvalidateRect(secret,nullptr,TRUE);InvalidateRect(buttons[Reveal],nullptr,FALSE);break;
 case SaveConfig:applySetup();break;
 case AttachPage:if(!attach&&!approveContext(*this,false))break;attach=!attach;if(attach){auto t=owner->tabs.active();auto u=t?parse(t->url):std::optional<Url>{};attachTab=t?t->id:0;attachEpoch=t?t->epoch:0;attachURL=t?t->url:Str{};attachOrigin=u?u->origin():L"Новая вкладка";}refresh();SetFocus(composer);break;
 case AutoContext:case AutoActions:case FullMode:{
  // Hidden or stale commands must never alter access while chatting or after
  // the user changes the draft API destination. These are explicit settings.
  if(!accessSettingsEnabled(*this)||!storedPermissionsCurrent(*this))break;
  auto c=config;
   if(id==FullMode){
    if(!c.fullMode&&!approveContext(*this,true))break;
    c.fullMode=!c.fullMode;if(c.fullMode){c.autoContext=c.safeAutonomy=true;c.level=helly::Level::multitask;if(dataPolicy(*this))c.contextConsentScope=c.transferScope();}
   }
   else if(id==AutoContext){
    if(!c.autoContext&&!approveContext(*this,true))break;
    c.autoContext=!c.autoContext;if(!c.autoContext){c.fullMode=false;c.contextConsentScope.clear();conversation.clear();context={};contextTabs.clear();contextTabEpochs.clear();attach=false;}
    else if(dataPolicy(*this))c.contextConsentScope=c.transferScope();
   }
  else{c.safeAutonomy=!c.safeAutonomy;if(!c.safeAutonomy)c.fullMode=false;}
  if(c.save(owner->app.profiles.base)){config=std::move(c);setupError.clear();}
  else setupError=L"Не удалось сохранить настройку доступа.";
  refresh();break;
 }
 case PrivacyData:{
  if(!dataPolicy(*this)||!confirmDisclosure(h,L"Отозвать разрешения на передачу запросов и контекста ИИ? "
    L"Сохранённый API-ключ не удаляется, но повторное обращение к провайдеру потребует нового разрешения. "
    L"Уже отправленные данные у провайдера не удаляются."))break;
  auto c=config;c.revokeTransfers();
  // Every regular window shares the profile's persisted settings. Stop
  // in-flight work before clearing consent; already delivered data cannot be recalled.
  for(auto& window:owner->app.windows)if(window->alive&&!window->privateMode&& &window->helly!=this){
   auto& other=window->helly;
   if(other.busy()||!other.proposed.empty())other.cancel();
   other.config.revokeTransfers();other.conversation.clear();other.context={};other.contextTabs.clear();other.contextTabEpochs.clear();
   other.attach=false;other.manualConsentSerial=0;other.refresh();
  }
  conversation.clear();context={};contextTabs.clear();contextTabEpochs.clear();attach=false;manualConsentSerial=0;
  helly::Config stored;const bool loaded=stored.load(owner->app.profiles.base);stored.revokeTransfers();
  if(loaded&&stored.save(owner->app.profiles.base)){
   config=std::move(c);append(false,L"Разрешения на передачу данных ИИ отозваны.",true);
  }else{
   config=std::move(c);append(false,L"Передача данных отключена в текущем окне. Не удалось сохранить отзыв разрешения; повторите его в настройках после восстановления доступа к профилю.",true);
  }
  refresh();break;
 }
 case ReportResponse:{
  if(!dataPolicy(*this)||!owner->networkAllowed(L"https://ferari-browser.pages.dev/#feedback"))break;
  auto latest=std::find_if(transcript.rbegin(),transcript.rend(),[](const auto& b){return b.reportable&&!b.hidden;});
  if(latest==transcript.rend())break;
  const int choice=MessageBoxW(h,L"Откроется официальная форма обратной связи Ferari. Данные чата и страницы не отправляются автоматически.\n\n"
   L"Да — скопировать последний ответ ИИ в системный буфер обмена и открыть форму (проверьте текст перед отправкой).\n"
   L"Нет — открыть форму без копирования.\nОтмена — ничего не делать.",L"Сообщить о неприемлемом ответе",
   MB_YESNOCANCEL|MB_ICONINFORMATION|MB_DEFBUTTON2);
  if(choice!=IDYES&&choice!=IDNO)break;
  if(choice==IDYES&&!copyPrompt(owner->h,latest->text)){
   owner->toast(L"Не удалось скопировать ответ. Можно описать проблему вручную.");
  }
  owner->add(L"https://ferari-browser.pages.dev/#feedback");break;
 }
 case Send:if(busy())cancel();else send();break;
 case Approve:executeAction();break;
 case Decline:if(awaitingApproval()&&!busy()){recoveredPlan=false;auto desc=helly::actionName(proposed.front(),context);proposed.clear();trace(desc+L"\nДействие отклонено.");append(false,L"Действие отклонено.");if(!pendingToolCall.empty())finishTool(L"Action declined by the user. Do not retry.");else conversation.push_back({false,L"[Действие отклонено пользователем]",{},{},false,true});approvedContinuation=false;nextAction();}break;
 case Reset:if(!busy()&&proposed.empty()){lastVerifiedInteraction.reset();lastVerifiedSemantic.reset();lastVerifiedNumeric.reset();composerLines=1;transcript.clear();conversation.clear();bubbleSizes.clear();lastRequestFailed=false;lastProviderError=false;offerContinue=false;lastUser.clear();pendingResumeNonce.clear();resumingMail=recoveredPlan=false;context={};contextTabs.clear();contextTabEpochs.clear();bottom=true;attach=false;setMood(Idle);refresh();}break;
 case OpenChatGPT:if(lastProviderError&&!busy()&&owner->networkAllowed(L"https://chatgpt.com/")){owner->add(L"https://chatgpt.com/");append(false,L"ChatGPT открыт отдельно. Контекст и ключ не переданы.",true);}break;
 case CopyFailed:if(lastProviderError&&!busy()&&copyPrompt(owner->h,lastUser))append(false,L"Скопирован только текст запроса; страница и настройки подключения не переданы.",true);break;
 case ContinueTask:if(!busy()&&proposed.empty()&&(offerContinue||lastRequestFailed||!pendingResumeNonce.empty())){if(!pendingResumeNonce.empty()){auto nonce=pendingResumeNonce;resumeMail(nonce);break;}if(lastRequestFailed&&config.mode!=helly::Mode::mail&&taskActions>0){if(taskRounds>=config.taskBudget().rounds||taskActions>=config.taskBudget().actions||!currentDocument()){haltTask(L"Retry stopped: browser document changed or task limit reached.",false);break;}offerContinue=lastRequestFailed=lastProviderError=false;taskDeadline=GetTickCount64()+config.taskBudget().durationMs;++sequence;scheduleContinuation();break;}if(lastRequestFailed){setEdit(composer,lastUser);send();break;}if(config.mode!=helly::Mode::mail&&taskRounds<config.taskBudget().rounds&&taskActions<config.taskBudget().actions&&!lastUser.empty()){offerContinue=false;taskDeadline=GetTickCount64()+config.taskBudget().durationMs;bindDocument();++sequence;scheduleContinuation();}else{setEdit(composer,lastUser);send();}}break;
 default:break;
 }
}
bool HellyPanel::key(UINT vk,bool ctrl,bool shift,bool alt,HWND from){
 if(!owns(from))return false;
 if(vk==VK_ESCAPE&&!ime(from)){if(levelPreview>=0){levelPreview=-1;ReleaseCapture();refresh();return true;}if(!setup&&levelExpanded){levelExpanded=false;refresh();SetFocus(composer);return true;}if(oauthOperation){cancelOAuth();return true;}if(setup&&configured){setup=false;advanced=false;revealed=false;SendMessageW(secret,EM_SETPASSWORDCHAR,L'\x2022',0);SetWindowTextW(buttons[Reveal],setupMail?L"Показать пароль приложения":L"Показать API-ключ");setEdit(secret,L"");refresh();SetFocus(composer);}else close();return true;}
 if(vk==VK_TAB&&!ctrl&&!alt){
  keyboardFocus=true;
  if(from==launcher.h||IsChild(launcher.h,from)){toggle();return true;}
  std::vector<HWND> order;
  if(setup){order={buttons[ReturnChat],buttons[ModeAPI],buttons[ModeMail],buttons[ModeGoogle],googleOwner,buttons[ImportGoogle],buttons[ConnectGoogle],buttons[KeyFirst],buttons[KeyFirst+1],buttons[KeyFirst+2],buttons[KeyFirst+3],buttons[KeyLast],buttons[EraseKey],secret,buttons[Reveal],buttons[Advanced],buttons[ProviderRouter],buttons[ProviderOther],endpoint,model,fallback,buttons[AutoContext],buttons[AutoActions],buttons[FullMode],buttons[SaveConfig],buttons[Dismiss]};}
  else order={buttons[Reset],buttons[SettingsButton],buttons[Dismiss],buttons[ContinueTask],buttons[CopyFailed],buttons[OpenChatGPT],buttons[Decline],buttons[Approve],buttons[ReportResponse],buttons[PrivacyData],buttons[LevelPicker],buttons[AttachPage],composer,buttons[Dictate],buttons[Send]};
  std::erase_if(order,[](HWND control){return !control||!IsWindowVisible(control)||!IsWindowEnabled(control);});
  if(order.empty())return true;auto it=std::find(order.begin(),order.end(),from);int i=it==order.end()?(shift?0:int(order.size())-1):int(it-order.begin());
  i=(i+(shift?-1:1)+int(order.size()))%int(order.size());SetFocus(order[size_t(i)]);return true;
 }
 if(vk==VK_RETURN&&!ctrl&&!alt&&!ime(from)){
  if(IsWindowEnabled(from)&&IsWindowVisible(from)){
   for(auto [id,button]:buttons)if(from==button){command(id);return true;}
  }
  if(from==composer&&!shift){if(busy())cancel();else send();return true;}
  if(setup&&setupOAuth&&from==googleOwner){SetFocus(buttons[ImportGoogle]);return true;}
  if(setup&&(from==endpoint||from==model||from==fallback||from==secret)){applySetup();return true;}
  if(from==launcher.h||IsChild(launcher.h,from)){toggle();return true;}
 }
 return false;
}
LRESULT CALLBACK HellyPanel::proc(HWND hwnd,UINT m,WPARAM wp,LPARAM lp){
 if(m==WM_NCCREATE){auto v=(HellyPanel*)((CREATESTRUCTW*)lp)->lpCreateParams;SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)v);}
 auto panel=(HellyPanel*)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
 if(!panel||!panel->owner)return DefWindowProcW(hwnd,m,wp,lp);auto& p=panel->owner->colors;
 switch(m){
 case WM_CLOSE:panel->close();return 0;
 case WM_ERASEBKGND:return TRUE;
 case WM_PAINT:{PAINTSTRUCT ps{};auto dc=BeginPaint(hwnd,&ps);panel->paint(dc);EndPaint(hwnd,&ps);return 0;}
 case WM_CTLCOLORBTN:{auto dc=(HDC)wp;SetTextColor(dc,native(p.glassInk()));SetBkColor(dc,native(pageFace(p)));return (LRESULT)(panel->baseBrush?panel->baseBrush:GetStockObject(DC_BRUSH));}
 case WM_CTLCOLOREDIT:case WM_CTLCOLORSTATIC:{auto dc=(HDC)wp;SetTextColor(dc,native(p.glassInk()));SetBkColor(dc,native(p.editFace()));HBRUSH brush=panel->fieldBrush;return (LRESULT)(brush?brush:GetStockObject(WHITE_BRUSH));}
 case WM_COMMAND:
  if(HIWORD(wp)==BN_CLICKED){panel->command(LOWORD(wp));return 0;}
  if(HIWORD(wp)==EN_CHANGE&&LOWORD(wp)==GoogleOwner&&panel->setup&&panel->setupOAuth){
   auto& o=panel->oauth;EnableWindow(panel->buttons[ConnectGoogle],panel->oauthOperation||(!panel->busy()&&!o.clientId.empty()&&(o.connected()||panel->oauthDraftValid())));
   EnableWindow(panel->buttons[SaveConfig],!panel->busy()&&panel->oauthReady());panel->owner->app.wake();return 0;
  }
  if(HIWORD(wp)==EN_CHANGE&&LOWORD(wp)==Endpoint&&panel->setup&&panel->advanced){
   // Only relayout when the custom endpoint transitions to or from a preset.
   if(IsWindowVisible(panel->h)&&((IsWindowVisible(panel->endpoint)!=FALSE)==router(readEdit(panel->endpoint))))panel->refresh();
   InvalidateRect(hwnd,nullptr,FALSE);return 0;
  }
  if(HIWORD(wp)==EN_CHANGE&&LOWORD(wp)==Composer&&!panel->setup){
   panel->composerChanged();return 0;
  }
  break;
 case WM_MOUSEWHEEL:
  panel->bottom=false;panel->scroll=std::clamp(panel->scroll-GET_WHEEL_DELTA_WPARAM(wp)*.48f,0.f,panel->maxScroll);panel->bottom=panel->scroll>=panel->maxScroll-1;InvalidateRect(hwnd,nullptr,FALSE);return 0;
 case WM_DRAWITEM:{
  auto item=(DRAWITEMSTRUCT*)lp;if(item->CtlType!=ODT_BUTTON)return FALSE;
  Canvas c;const float d=panel->owner->dpi;const int pw=item->rcItem.right,ph=item->rcItem.bottom;
  if(!c.begin(pw,ph,d))return FALSE;
  auto r=box(0,0,float(pw)/d,float(ph)/d);const bool pressed=(item->itemState&ODS_SELECTED)!=0,enabled=(item->itemState&ODS_DISABLED)==0;
  const auto id=item->CtlID;
  if(id==Approve||id==Decline)c.rt->Clear(D2D1::ColorF(cardFace(p)));
  else{
   POINT origin{};MapWindowPoints(item->hwndItem,panel->h,&origin,1);
   c.rt->SetTransform(D2D1::Matrix3x2F::Translation(-origin.x/d,-origin.y/d));
   drawPane(c,p,panel->formWidth/d,panel->formHeight/d);
   c.rt->SetTransform(D2D1::Matrix3x2F::Identity());
  }
  if(panel->glassOwns(id)){if(c.end())c.blit(item->hDC,0,0,pw,ph,0,0);return TRUE;}
  const float cx=midX(r),cy=midY(r);auto shape=pad(r,2.f);
  const auto accent=accentFill(p);const auto emphasis=symbolInk(p,enabled);auto fg=p.glassInk();
  if(!enabled)fg=p.contrast?p.muted:mix(fg,0x808080,.56f);
  auto tab=panel->owner->tabs.active();const bool home=p.dark&&tab&&!parse(tab->url)&&!tab->loading&&!tab->failed;
  // Same material in the native child while the floating surface is hidden
  // during transition; the translated inset is identical to the parent field.
  auto shared=[&](FRect parentShape,bool composer=false){
   RECT child{};GetWindowRect(item->hwndItem,&child);MapWindowPoints(HWND_DESKTOP,panel->h,(POINT*)&child,2);
   const float x=float(child.left)/d,y=float(child.top)/d;
   parentShape.left-=x;parentShape.right-=x;parentShape.top-=y;parentShape.bottom-=y;
   if(composer)c.surface(parentShape,p,false,home,1.f);else drawSetupInput(c,parentShape,p);
   if(composer&&(panel->keyboardFocus||p.contrast)&&GetFocus()==panel->composer)c.outline(pad(parentShape,2),keyFocusInk(p),height(parentShape)*.5f-2,1.2f,.75f);
  };
  if(id==LevelPicker){
   drawLevel(c,r,*panel,p,pressed,(item->itemState&ODS_FOCUS)&&panel->keyboardFocus);
  }else if(id==EraseKey||(id>=KeyFirst&&id<=KeyLast)){
   const int slot=int(id)-KeyFirst;
   const bool trash=id==EraseKey,chosen=!trash&&slot==panel->draftProfile;
   const auto fill=chosen||pressed||(trash&&enabled)?accent:p.contrast?p.paper:p.dark?0x48484d:0xf2f2f7;
   c.rect(r,fill,12);
   if(trash)c.symbol(panel->confirmErase==panel->draftProfile?Icon::check:Icon::clear,cx,cy,enabled?SymbolPaint{onPrimary(p)}:emphasis,18);
   else{
    const auto tone=chosen?onPrimary(p):p.glassInk();
    if(!chosen&&panel->config.profile(slot).key.empty()){
     c.symbol(Icon::add,width(r)>105?cx-34:cx,cy,emphasis,16);
     if(width(r)>105)c.text(L"Добавить",box(cx-20,0,70,height(r)),13,tone,550);
    }else c.text((width(r)>72?L"Ключ ":L"")+std::to_wstring(slot+1),r,14,tone,600,1);
   }
  }else if(id==SettingsButton){
   c.surface(r,p,false,home,1.f);

   drawIdentity(c,r,*panel,p);
  }else if(id==Dismiss||id==Reset||id==ReturnChat){
   const auto lens=r;c.surface(lens,p,false,home,1.f);
   c.symbol(id==ReturnChat?Icon::chevronBack:id==Dismiss?Icon::close:Icon::compose,cx,cy,emphasis,id==Dismiss?17.f:19.f);
  }else if(id==AttachPage){
   c.surface(r,p,false,home,1.f);c.symbol(panel->attach?Icon::check:Icon::add,cx,cy,emphasis,20);
  }else if(id==Dictate){
   auto g=footerGeometry(*panel,float(panel->formWidth)/d,float(panel->formHeight)/d);shared(g.composer,true);
   c.symbol(Icon::microphone,cx,cy,emphasis,21.f*unit(*panel));
  }else if(id==Send){
   auto g=footerGeometry(*panel,float(panel->formWidth)/d,float(panel->formHeight)/d);shared(g.composer,true);
   c.circle(cx,cy,diameter(*panel)*.34375f,sendFill(p,enabled));
   c.symbol(panel->busy()?Icon::stop:Icon::send,cx,cy,enabled||!p.contrast?onPrimary(p):p.muted,22.f*unit(*panel));
  }else if(id==Reveal){
   auto g=setupGeometry(*panel,float(panel->formWidth)/d,float(panel->formHeight)/d,panel->advanced,router(readEdit(panel->endpoint)));
   shared(g.keyField);c.symbol(panel->revealed?Icon::eyeSlash:Icon::eye,cx,cy,p.glassIcon(),19);
  }else if(id==AutoContext||id==AutoActions||id==FullMode){
   // iOS-style settings rows: content, not floating glass navigation. Real
   // owner-drawn buttons retain native focus, keyboard activation and names.
   const bool context=id==AutoContext,full=id==FullMode,on=full?panel->config.fullMode:context?panel->config.autoContext:panel->config.safeAutonomy;
   const auto rowColor=pressed?mix(cardFace(p),p.ink,.07f):cardFace(p);
   c.rect(r,rowColor,12.f);if(p.contrast)c.outline(pad(r,.5f),p.ink,11.5f,1.f);
   const auto track=box(r.right-Compact::fieldPadding-44.f,cy-13.f,44.f,26.f);
   Color trackColor=on?(p.contrast?accentFill(p):accentCoral):p.contrast?p.paper:p.dark?0x5b5b60:0xc7c7cb;
   if(!enabled&&!p.contrast)trackColor=mix(trackColor,rowColor,.50f);
   c.rect(track,trackColor,13.f);if(p.contrast)c.outline(pad(track,.5f),p.ink,12.5f,1.f);
   const float knobX=on?track.right-13.f:track.left+13.f;
   const Color knob=p.contrast?(on?p.onAccent():p.ink):0xffffffu;
   c.circle(knobX,cy,10.5f,knob);
   const float textW=std::max(1.f,track.left-Compact::fieldPadding-Compact::gap);
   c.text(full?L"Full Mode":context?L"Контекст страниц":L"Автодействия",box(Compact::fieldPadding,cy-17,textW,19),14.f,enabled?p.ink:p.muted,550);
   c.text(full?L"32 запроса · до 30 мин":context?L"Публичный текст в API":L"Безопасные действия",box(Compact::fieldPadding,cy+2,textW,15),11.5f,p.muted,400);
  }else if(id==Advanced){
   c.surface(shape,p,false,home,1.f);
   auto url=parse(trim(readEdit(panel->endpoint)));bool isRouter=router(readEdit(panel->endpoint));
   Str provider=isRouter?L"OpenRouter":url?url->host+url->port:L"Другой API";
   Str modelName=trim(readEdit(panel->model));if(modelName.empty())modelName=L"Выберите модель";
   drawProvider(c,r,p,provider,modelName,panel->advanced,enabled);
  }else{
   c.surface(shape,p,false,home,1.f);
   bool primary=id==SaveConfig||id==Approve||(id==ConnectGoogle&&!panel->oauth.connected()&&!panel->oauthOperation),selected=(id==ModeAPI&&!panel->setupMail)||(id==ModeMail&&panel->setupMail&&!panel->setupOAuth)||(id==ModeGoogle&&panel->setupOAuth)||(id==ProviderRouter&&router(readEdit(panel->endpoint)))||(id==ProviderOther&&!router(readEdit(panel->endpoint)));
   if(enabled&&(primary||selected)){auto inner=pad(shape,3);c.rect(inner,accent,height(inner)*.5f);fg=onPrimary(p);}
   Str label=id==ReportResponse?L"Жалоба на ответ":id==PrivacyData?L"Данные ИИ":id==ModeAPI?L"API":id==ModeMail?L"Пароль":id==ModeGoogle?L"Google":id==ImportGoogle?(panel->oauth.clientId.empty()?L"Выбрать JSON":L"JSON выбран"):id==ConnectGoogle?(panel->oauthOperation?L"Отменить":panel->oauth.connected()?L"Отключить Google":L"Войти в Google"):id==SaveConfig?(panel->configured?L"Сохранить":L"Подключить"):id==Approve?(approvalNeedsDetails(*panel,float(panel->formWidth)/d,float(panel->formHeight)/d)?L"Подробнее":L"Разрешить"):id==Decline?L"Отмена":
       id==ProviderRouter?L"OpenRouter":id==ProviderOther?L"Другой API":id==CopyFailed?L"Копировать запрос":id==OpenChatGPT?L"Открыть ChatGPT":!panel->pendingResumeNonce.empty()?L"Восстановить ответ":panel->lastRequestFailed?L"Повторить":L"Продолжить";
   if(id==ContinueTask){c.symbol(!panel->pendingResumeNonce.empty()?Icon::search:panel->lastRequestFailed?Icon::reload:Icon::forward,20,cy,emphasis,14);c.text(label,box(35,1,width(r)-43,height(r)-2),12.5f,fg,550);}
   else c.text(label,r,primary?14.f:id==CopyFailed||id==OpenChatGPT?12.f:13.f,fg,550,1);
  }  if(id!=LevelPicker&&(panel->keyboardFocus||p.contrast)&&(item->itemState&ODS_FOCUS))c.outline(shape,(id==AutoContext||id==AutoActions||id==FullMode)?p.focus:keyFocusInk(p),(id==AutoContext||id==AutoActions||id==FullMode)?10.f:height(shape)*.5f,1.2f,.75f);
  if(c.end())c.blit(item->hDC,0,0,pw,ph,0,0);return TRUE;
 }
 }
 return DefWindowProcW(hwnd,m,wp,lp);
}
}
