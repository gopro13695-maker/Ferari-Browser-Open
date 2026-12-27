#include "Browser.h"
#include <shlobj.h>
#include <shellapi.h>
#include <cmath>
#include <utility>
namespace glass {
using namespace ui;
namespace {
Str prettySize(std::int64_t n) {
    if(n<1024)return std::to_wstring(n)+L" Б";
    if(n<1024*1024)return std::to_wstring(n/1024)+L" КБ";
    return std::to_wstring(n/1048576)+L" МБ";
}
Str transferInfo(const Transfer& d) {
    using S=Transfer::State;
    switch(d.state){
    case S::offered:return L"Ожидает подтверждения";
    case S::running:return prettySize(d.received)+(d.total>0?L" из "+prettySize(d.total):L"");
    case S::paused:return L"На паузе · "+prettySize(d.received);
    case S::ready:return L"Готово · Показать в папке";
    case S::cancelled:return L"Отменено · Повторить";
    case S::interrupted:return L"Прервано · Повторить";
    case S::failed:return d.message.empty()?L"Ошибка · Повторить":d.message;
    }
    return {};
}
}
void Window::hide(bool restoreFocus){
    auto old=std::exchange(layer,Panel::none);
    bool focusRing=panelKeyboard || panel.keyboard;
    if(old==Panel::none)return;
    parents.clear();
    popping=false;
    filter.hide();sheetEdit=false;
    panel.reset();panel.passThrough=true;
    lenses.clear();
    for(auto& row:sheet.rows){row.favicon=nullptr;row.preview=nullptr;}
    fluid.hide(!animation || sheet.prompt || !alive || pageFullscreen || old==Panel::context);
    if(!fluid.visible)panel.hide();
    panelKeyboard=false;actions.clear();
    if(old==Panel::find)stopFind();
    if(old==Panel::permission && permissionRequest)answer(false);
    if(old==Panel::confirm && prompt==Prompt::download && offered && !inCommand)stopDownload(offered);
    if(old==Panel::recover && !inCommand)app.restore(false);
    if(restoreFocus && returnControl && dock.controls.contains(returnControl))dock.select(returnControl,focusRing);
    else if(restoreFocus)focusPage();
    returnControl=0;repaint();
}
void Window::show(Panel which,int from,bool keyboard){
    if(!alive || which==Panel::none)return;
    if(popping)restoreParent();
    dock.focus=0;
    expand();
    dismissEdit(false);
    if(layer==Panel::permission && which!=Panel::permission)answer(false);
    if(layer==Panel::recover && which!=Panel::recover)return;
    if(layer==Panel::find && which!=layer)stopFind();
    if(layer==Panel::confirm && prompt==Prompt::download && offered && which!=Panel::confirm && !inCommand)stopDownload(offered);
    retainMenu(which);
    if(layer!=which){filter.hide();sheetEdit=false;panel.reset();}
    prior=layer;layer=which;
    if(from)returnControl=from;
    else if(!returnControl)returnControl=PageButton;
    panelKeyboard=keyboard;animStart=GetTickCount64();
    if(which==Panel::list)tabPreview(tabs.active()->id);
    updatePanel(true);
    lastSheet=which;
    panel.passThrough=false;
    if(!parents.empty() && !returning)fluid.visible=false;
    fluid.show(returnControl,!animation || sheet.prompt,prior!=Panel::none && parents.empty());
    if(returning){
        fluid.height.reset(1);fluid.width.reset(1);fluid.change.reset(1);
    }
    app.wake();
    draw();
    if(!sheetEdit && !app.background()){
        if(keyboard)sheetFocus(1);
        else if(panel.h)SetActiveWindow(panel.h);
    }
    report("panel",tabs.active()->id);
}
void Window::promptUser(Prompt kind){
    if(!tabs.active())return;
    prompt=kind;confirmationTab=tabs.active()->id;confirmationURL=tabs.active()->url;
    show(Panel::confirm,kind==Prompt::closeAll?ShowTabs:PageButton,true);
}
void Window::updatePanel(bool reset){
    if(!alive || layer==Panel::none || !tabs.active())return;
    dirtyPanel=false;
    panel.invalidate();
    float scroll=reset?0:sheet.scroll;
    sheet={};sheet.scroll=scroll;
    sheet.hasBack=!parents.empty();sheet.header=sheet.hasBack;
    sheet.textFactor=std::min(textFactor,1.65f);
    sheet.w=std::min(425.f,251.f*sheet.textFactor);
    auto& t=*tabs.active();
    bool site=web() && !t.failed && parse(t.url).has_value(), normal=!privateMode;
    bool starred=normal && app.data.bookmarked(t.url);
    actions.clear();
    auto addRow=[&](int cmd,Icon ico,const Str& name,bool disabled=false)->Row&{
        return sheet.add(cmd,ico,name,{},false,!disabled);
    };
    auto sub=[&](int cmd,Icon ico,const Str& name){
        addRow(cmd,ico,name).submenu=true;
    };
    auto wide=[&]{sheet.w=std::max(sheet.w,std::min(386.f,318.f*sheet.textFactor));};
    auto sep=[&]{sheet.separator();};
    auto entry=[&](int id,Icon ico,Str label,Str subtext,std::function<void()> run)->Row&{
        actions[id]=std::move(run);return sheet.add(id,ico,label,subtext);
    };
    switch(layer){
    case Panel::start:wide();startChoices();break;
    case Panel::page:{
        sheet.pageMenu=true;sheet.w=std::min(425.f,264.f*sheet.textFactor);
        if(site){
            auto quick=[&](int cmd,Icon ico,const Str& name){addRow(cmd,ico,name).style=Style::quick;};
            quick(Find,Icon::search,L"Найти");
            if(normal)quick(Star,starred?Icon::marked:Icon::star,starred?L"Убрать":L"Закладка");
            quick(CopyAddress,Icon::copy,L"Адрес");
            sep();
        }
        if(t.canForward)addRow(Next,Icon::forward,L"Вперёд");
        if(site){
            auto& zoom=addRow(Zoom,Icon::expand,L"Масштаб");
            zoom.detail=std::to_wstring((int)std::lround(100*t.zoom))+L" %";zoom.submenu=true;
            sub(PageInfo,Icon::permission,L"О сайте");
            sep();
        }
        if(normal){
            sub(Bookmarks,Icon::star,L"Закладки");
            sub(History,Icon::history,L"История");
        }
        sub(Downloads,Icon::download,L"Загрузки");
        sep();
        addRow(Full,Icon::full,winFullscreen?L"Оконный режим":L"Во весь экран");
        sub(SettingsPanel,Icon::gear,L"Настройки");
        sub(ExtraActions,Icon::more,L"Ещё");
        break;
    }
    case Panel::extra:
        sheet.title=L"Ещё";sheet.pageMenu=true;
        if(site)addRow(Print,Icon::print,L"Напечатать");
        addRow(AddWindow,Icon::tabs,L"Новое окно");
        if(app.privateVerified)addRow(PrivateWindow,Icon::hand,L"Частное окно");
        break;
    case Panel::tabs:{
        if(sheet.header)sheet.title=L"Вкладки";
        fillTabMenu(sheet,tabs.items.size(),privateMode,app.privateVerified,!tabs.closed.empty());
        break;
    }
    case Panel::groups:{
        auto* item=tabs.find(contextTab);
        if(!item){layer=Panel::list;updatePanel(true);return;}
        sheet.header=false;sheet.groupMenu=true;
        addRow(PanelBack,Icon::group,L"Переместить\nв группу\nвкладок").want=92;
        sep();
        auto assign=[this](Str name){
            if(auto t=tabs.find(contextTab))t->group=name;
            if(!privateMode)app.mark();
            hide();
        };
        std::set<Str> groups;
        size_t ungrouped=0;
        for(auto& page:tabs.items){
            if(!page.group.empty())groups.insert(page.group);
            else ++ungrouped;
        }
        auto& root=entry(862,Icon::phone,countTabs(ungrouped),{},[assign]{assign({});});
        root.checked=item->group.empty();root.want=52;
        for(auto& name:groups) {
            auto& row=entry(FirstItem+(int)sheet.rows.size(),Icon::tabs,name,{},
                [assign,name]{assign(name);});
            row.checked=item->group==name;
        }
        sep();
        addRow(NewGroup,Icon::newTab,L"Новая группа\nвкладок").want=72;
        break;
    }
    case Panel::groupName:{
        wide();sheet.title=L"Новая группа";sheet.fieldHint=L"Название группы";
        addRow(SaveGroup,Icon::newTab,L"Создать группу");break;
    }
    case Panel::list:{
        sheet.gallery=true;sheet.title=countTabs(tabs.items.size());
        addRow(NewTab,Icon::add,L"Новая вкладка");sub(MoreTabs,Icon::more,L"Действия с вкладками");
        for(size_t i=0;i<tabs.items.size();++i){
            auto& item=tabs.items[i];Id id=item.id;
            auto origin=parse(item.url.empty()?item.pending:item.url);
            auto text=origin?origin->host+origin->port:L"Ferari";
            if(item.sound)text=L"Звук · "+text;
            if(item.loading)text=L"Загрузка…";
            if(!item.group.empty())text=item.group+L" · "+text;
            int key=FirstItem+(int)i;
            auto& r=entry(key,Icon::globe,item.label(),text,[this,id]{hide(false);select(id);});
            if(auto v=view(id)){
                if(v->icon.w)r.favicon=&v->icon;
                if(v->preview.w)r.preview=&v->preview;
            }
            r.checked=isActive(id);
            r.extra=FirstExtra+(int)i;r.secondary=FirstMore+(int)i;r.secondaryIcon=Icon::more;
            actions[r.extra]=[this,id]{closeTab(id);if(layer==Panel::list)updatePanel();};
            actions[r.secondary]=[this,id]{contextTab=id;show(Panel::tabActions,ShowTabs);};
        }
        if(reset)lastPanelFocus=FirstItem+(int)tabs.selected;
        break;
    }
    case Panel::tabActions:{
        auto* item=tabs.find(contextTab);
        if(!item){layer=Panel::list;updatePanel(true);return;}
        sheet.title=item->label();
        sub(MoveGroup,Icon::group,L"Группа вкладок");
        addRow(MoveLeft,Icon::moveLeft,L"Переместить\nвлево",item==&tabs.items.front());
        addRow(MoveRight,Icon::moveRight,L"Переместить\nвправо",item==&tabs.items.back());
        addRow(CloseTab,Icon::close,L"Закрыть вкладку").danger=true;
        addRow(Overview,Icon::tabs,L"Все вкладки");break;
    }
    case Panel::history:case Panel::bookmarks:{
        bool history=layer==Panel::history;
        wide(); sheet.title=history?L"История":L"Закладки";
        sheet.fieldHint=history?L"Поиск в истории":L"Поиск в закладках";
        auto query=sheetEdit?filter.text():Str{};
        auto& all=history?app.data.history:app.data.bookmarks;
        if(!history && site && !starred)addRow(Star,Icon::add,L"Добавить страницу");
        if(history && !all.empty())addRow(ClearHistory,Icon::clear,L"Очистить историю").danger=true;
        if(!history && !folder.empty()) {
            sheet.title=folder;
            entry(850,Icon::back,L"Все закладки",{},[this]{folder.clear();updatePanel(true);});
        }
        std::set<Str> folders;
        int n=0;
        if(!history && folder.empty() && query.empty()) {
            for(auto& e:all)if(!e.folder.empty())folders.insert(e.folder);
            for(auto& f:folders){
                auto& row=entry(FirstItem+n++,Icon::folder,f,{},[this,f]{folder=f;updatePanel(true);});
                row.submenu=true;
            }
        }
        for(size_t idx=0;idx<all.size() && n<1200;++idx){
            auto& e=all[idx];
            if(!includes(e,query) || (!history && query.empty() && e.folder!=folder))continue;
            int key=FirstItem+n++;
            auto url=e.url;
            auto& r=entry(key,history?Icon::history:Icon::star,e.title.empty()?url:e.title,
                (e.folder.empty()?L"":e.folder+L" · ")+url,[this,url]{hide(false);navigate(tabs.active()->id,url);});
            r.extra=FirstExtra+n;r.extraIcon=Icon::clear;
            actions[r.extra]=[this,history,idx,url]{
                auto& list=history?app.data.history:app.data.bookmarks;
                if(idx<list.size() && list[idx].url==url)list.erase(list.begin()+idx);
                app.mark();updatePanel();
            };
            if(!history){
                r.secondary=FirstMore+n;r.secondaryIcon=Icon::folder;
                actions[r.secondary]=[this,url]{confirmationURL=url;show(Panel::folder);};
            }
        }
        if(!n)addRow(ReturnPage,Icon::back,all.empty()?L"Пока пусто":L"Нет совпадений");
        break;
    }
    case Panel::folder:
        wide();sheet.title=L"Папка закладок";sheet.fieldHint=L"Название папки";
        addRow(FolderSet,Icon::folder,L"Сохранить");
        addRow(Reject,Icon::back,L"Отмена");break;
    case Panel::downloads:{
        wide();sheet.title=L"Загрузки";
        if(downloads.empty())addRow(ReturnPage,Icon::back,L"Загрузок пока нет");
        int idx=0;
        for(auto& d:downloads){
            auto& r=entry(FirstItem+idx,Icon::download,d->name,transferInfo(*d),[this,d]{
                if(d->state==Transfer::State::ready){
                    auto pidl=ILCreateFromPath(d->path.c_str());
                    if(pidl){SHOpenFolderAndSelectItems(pidl,0,nullptr,0);ILFree(pidl);}
                }else if(d->active() && d->operation){
                    if(d->state==Transfer::State::paused){
                        BOOL ok{};d->operation->get_CanResume(&ok);
                        if(ok && SUCCEEDED(d->operation->Resume()))d->state=Transfer::State::running;
                    }else if(d->state==Transfer::State::running && SUCCEEDED(d->operation->Pause()))
                        d->state=Transfer::State::paused;
                    updatePanel();
                }else if(networkAllowed(d->source)){hide(false);navigate(tabs.active()->id,d->source);}
            });
            if(d->active()){
                r.extra=FirstExtra+idx;r.extraIcon=Icon::cancel;
                actions[r.extra]=[this,d]{stopDownload(d);};
                r.icon=d->state==Transfer::State::paused?Icon::play:Icon::pause;
            }else if(d->state==Transfer::State::ready)r.icon=Icon::folder;
            else r.icon=Icon::reload;
            ++idx;
        }
        break;
    }
    case Panel::settings:case Panel::choice:case Panel::accounts:case Panel::accountName:case Panel::privacy:
        fillPreferences();break;
    case Panel::connection:{
        auto u=parse(t.url);
        if(u){
            wide();sheet.title=u->host;sheet.description=u->origin()+
                (u->scheme==L"https" && !t.failed?L"\nСоединение зашифровано.":L"\nЗащита соединения не подтверждена.");
            addRow(SiteData,Icon::clear,L"Удалить данные этого сайта").danger=true;
            if(!grants.empty())addRow(ForgetPermissions,Icon::permission,L"Отозвать доступ");
        }
        addRow(ReturnPage,Icon::back,L"Закрыть");break;
    }
    case Panel::selection:
        sheet.title=L"Масштаб";
        addRow(ZoomUp,Icon::add,L"Увеличить");addRow(ZoomReset,Icon::restore,std::to_wstring((int)std::lround(100*t.zoom))+L" % · Сбросить");
        addRow(ZoomDown,Icon::minus,L"Уменьшить");break;
    case Panel::find:
        wide();sheet.title=L"Найти на странице";sheet.fieldHint=L"Текст для поиска";
        addRow(NextMatch,Icon::down,L"Далее");addRow(PrevMatch,Icon::up,L"Назад");addRow(ReturnPage,Icon::close,L"Готово");break;
    case Panel::confirm:case Panel::permission:case Panel::recover:{
        wide();sheet.prompt=true;
        Str accept=L"Продолжить",deny=L"Отмена";
        if(layer==Panel::recover){
            sheet.title=L"Восстановить вкладки?";
            sheet.description=L"Ferari завершился неожиданно. Можно заново открыть адреса обычных окон.";
            accept=L"Восстановить";deny=L"Чистое окно";
        }else if(layer==Panel::permission){
            sheet.title=L"Разрешить доступ?";
            sheet.description=permissionOrigin+L"\nСайт запрашивает "+permissionKind+L".";
            deny=L"Запретить";accept=L"Разрешить один раз";
        }else switch(prompt){
        case Prompt::passwords:
            sheet.title=L"Удалить пароли?";
            sheet.description=L"Из этого профиля будут удалены все сохранённые логины и пароли сайтов. Отменить удаление нельзя.";
            accept=L"Удалить пароли";break;
        case Prompt::autofill:
            sheet.title=L"Очистить данные форм?";
            sheet.description=L"Данные автозаполнения этого профиля будут удалены. Сохранённые пароли останутся.";
            accept=L"Удалить";break;
        case Prompt::removeSite:{
            auto u=parse(confirmationURL);sheet.title=L"Удалить данные?";
            sheet.description=(u?u->origin():Str{})+L"\nЛокальное хранилище и cookies хоста, включая общие для его поддоменов. Вы можете выйти из аккаунта.";
            accept=L"Удалить";break;}
        case Prompt::revoke:
            sheet.title=L"Отозвать доступ?";sheet.description=L"Вкладки с выданным доступом остановятся. Несохранённые данные этих страниц будут потеряны.";break;
        case Prompt::download:
            sheet.title=L"Сохранить файл?";
            sheet.description=offered?offered->name:L"";accept=L"Выбрать папку…";break;
        case Prompt::closeWindow:case Prompt::closeDownloads:
            sheet.title=L"Загрузка ещё идёт";sheet.description=L"Закрытие отменит незавершённые загрузки.";
            accept=L"Всё равно закрыть";break;
        case Prompt::closeAll:sheet.title=L"Закрыть все вкладки?";sheet.description=L"Загрузки будут отменены. Несохранённые данные страниц могут быть потеряны.";accept=L"Закрыть все";break;
        case Prompt::history:sheet.title=L"Очистить историю?";sheet.description=L"Удалить список посещений Ferari в обычном профиле? Закладки и cookies сохранятся.";accept=L"Очистить";break;
        default:break;
        }
        addRow(Reject,Icon::close,deny);
        addRow(Accept,Icon::check,accept).danger=layer==Panel::confirm && prompt!=Prompt::download;
        break;
    }
    case Panel::context:
        if(!contextLink.empty()){
            entry(860,Icon::tabs,L"Открыть в новой вкладке",{},[this]{auto url=contextLink;hide(false);add(url);});
            addRow(CopyAddress,Icon::copy,L"Скопировать ссылку");sep();
        }else if(!contextSelected.empty())addRow(CopyAddress,Icon::copy,L"Скопировать");
        addRow(Back,Icon::back,L"Назад",!t.canBack);addRow(Next,Icon::forward,L"Вперёд",!t.canForward);
        addRow(Reload,Icon::reload,L"Обновить");if(site)addRow(Find,Icon::search,L"Найти на странице");break;
    default:break;
    }
    syncLenses(reset);
    repaint();
}
} // namespace glass
