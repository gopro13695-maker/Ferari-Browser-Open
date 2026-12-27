#include "Browser.h"
#include "platform/RuntimeSecurity.h"
#include <cmath>

namespace glass {
using namespace ui;
namespace {
constexpr Color coral=accentCoral;
constexpr const wchar_t* searches[]={L"DuckDuckGo",L"Bing",L"Google",L"Яндекс"};
constexpr const wchar_t* themes[]={L"Система",L"Светлая",L"Тёмная"};
constexpr const wchar_t* finishes[]={L"Стекло",L"Оттенок",L"Плотный"};
Str percent(int value){return std::to_wstring(value)+L" %";}
}
void Window::fillPreferences(){
    auto& cfg=app.data.settings;
    auto& book=app.accounts;
    auto& s=sheet;
    s.header=true;s.preferences=true;
    s.w=std::min(476.f,346.f*s.textFactor);
    auto row=[&](int cmd,Icon ico,Color accent,Str label,Str detail={},Style style=Style::setting)->Row&{
        auto& item=s.add(cmd,ico,label,detail);
        item.accent=accent;item.style=style;
        item.submenu=style==Style::setting || style==Style::profile;
        return item;
    };
    auto toggle=[&](int cmd,Icon ico,Color accent,Str label,bool on){
        auto& r=row(cmd,ico,accent,label,{},Style::toggle);r.checked=on;r.value=on?1.f:0.f;
    };
    auto link=[&](int cmd,Icon ico,Color accent,Str label)->Row&{
        auto& r=row(cmd,ico,accent,label);r.submenu=false;return r;
    };
    if(layer==Panel::settings){
        s.title=L"Настройки";
        if(!privateMode){
            auto& profileRow=row(AccountList,Icon::person,0,book.name,L"Локальный профиль",Style::profile);
            if(app.temporary){profileRow.detail=L"Временный профиль";profileRow.submenu=false;profileRow.enabled=false;}
        }else{
            auto& info=row(AccountList,Icon::hand,0,L"Частный доступ",L"Пароли не сохраняются",Style::profile);
            info.submenu=false;info.enabled=false;
        }
        s.separator();
        row(SearchSetting,Icon::search,coral,L"Поиск",searches[(int)cfg.search]);
        if(!privateMode)row(PrivacySettings,Icon::key,coral,L"Пароли и данные");
        s.separator();
        row(SizeSetting,Icon::expand,coral,L"Размер",std::to_wstring(cfg.toolbar)+L" пт");
        row(ThemeSetting,Icon::contrast,coral,L"Тема",themes[(int)cfg.theme]);
        bool disabled=colors.mode==Material::opaque || (colors.mode==Material::glass && !dock.glass);
        row(MaterialSetting,Icon::glass,coral,L"Материал",disabled?L"Плотный":finishes[(int)cfg.material]);
        auto& slider=row(Transparency,Icon::palette,coral,L"Прозрачность",disabled?L"Выкл.":percent(cfg.transparency),Style::slider);
        slider.value=float(cfg.transparency);slider.enabled=!disabled;
        toggle(MotionSetting,Icon::moveRight,coral,L"Снизить движение",cfg.noMotion);
        if(!privateMode){
            s.separator();
            row(Home,Icon::panel,coral,L"Начальная страница");
            toggle(RestoreSetting,Icon::restore,coral,L"Вернуть вкладки",cfg.restore);
        }
#ifdef FERARI_PUBLIC_RELEASE_POLICY
        if(!privateMode&&!app.probe){
            s.separator();link(RuntimeCheck,Icon::reload,coral,L"Проверить WebView2");
            actions[RuntimeCheck]=[this]{
                hide(false);wv::Text version;
                if(profile&&profile->environment)profile->environment->get_BrowserVersionString(&version.p);
                if(version.str().empty())GetAvailableCoreWebView2BrowserVersionString(nullptr,&version.p);
                runtimeSecurity::checkOnUserRequest(app.accounts.root,version.str());
            };
        }
#endif
        if(!grants.empty())link(ForgetPermissions,Icon::permission,coral,L"Отозвать доступ");
    }else if(layer==Panel::choice){
        s.w=std::min(415.f,280*s.textFactor);
        auto pick=[&](int value,Str title,bool checked,Str subtitle={}){
            int id=FirstOption+value;
            auto& option=row(id,Icon::none,0,title,subtitle,Style::choice);option.checked=checked;
            actions[id]=[this,value]{
                auto& setting=app.data.settings;
                switch(choice){
                case ThemeSetting:setting.theme=static_cast<Theme>(value);app.syncPreferences();break;
                case SizeSetting:setting.toolbar=value;break;
                case MaterialSetting:setting.material=static_cast<Material>(value);break;
                case SearchSetting:setting.search=static_cast<Search>(value);break;
                default:return;
                }
                app.settings();
                popMenu();
            };
        };
        if(choice==ThemeSetting){
            s.title=L"Тема";
            for(int i:{0,1,2})pick(i,themes[i],i==(int)cfg.theme);
        }else if(choice==MaterialSetting){
            s.title=L"Материал";
            pick(0,L"Стекло",cfg.material==Material::glass,L"Размытие и блики");
            pick(1,L"Оттенок",cfg.material==Material::tint,L"Без размытия");
            pick(2,L"Плотный",cfg.material==Material::opaque,L"Без прозрачности");
        }else if(choice==SizeSetting){
            s.title=L"Размер";
            pick(40,L"Маленький",cfg.toolbar==40,L"40 пт");
            pick(44,L"Компактный",cfg.toolbar==44,L"44 пт");
            pick(48,L"Стандартный",cfg.toolbar==48,L"48 пт");
        }else{
            s.title=L"Поисковая система";
            for(int i:{3,2,1,0})pick(i,searches[i],i==(int)cfg.search);
        }
    }else if(layer==Panel::accounts && !privateMode){
        s.title=L"Профили";
        int id=FirstItem;
        for(auto& [key,name]:book.list()){
            auto& account=row(id,Icon::person,coral,name,key==book.active?L"Текущий профиль":L"Открыть в новом окне",Style::choice);
            account.checked=key==book.active;
            actions[id++]=[this,k=key]{
                if(k==app.accounts.active){preference(RenameAccount);return;}
                if(app.openAccount(k))hide(false);
                else toast(L"Не удалось открыть профиль.");
            };
        }
        s.separator();
        row(NewAccount,Icon::add,coral,L"Добавить профиль");
        row(RenameAccount,Icon::person,coral,L"Изменить имя");
    }else if(layer==Panel::accountName && !privateMode){
        s.title=changingName?L"Имя профиля":L"Новый профиль";
        s.fieldHint=L"Имя профиля";
        link(changingName?SaveName:CreateAccount,Icon::check,coral,changingName?L"Сохранить":L"Создать профиль");
    }else if(layer==Panel::privacy && !privateMode){
        s.title=L"Пароли и данные";
        toggle(PasswordSetting,Icon::key,coral,L"Сохранять пароли",cfg.passwords);
        toggle(AutofillSetting,Icon::person,coral,L"Данные форм",cfg.autofill);
        toggle(AskSetting,Icon::permission,coral,L"Запросы сайтов",cfg.ask);
        s.separator();
        link(ClearPasswords,Icon::clear,0,L"Удалить пароли").danger=true;
        link(ClearAutofill,Icon::clear,0,L"Очистить данные форм").danger=true;
        s.description=cfg.passwords?L"WebView2 предложит сохранить логин и пароль для этого профиля. В частных окнах сохранение отключено.":
            L"Новые пароли не сохраняются. Ранее сохранённые пароли могут предлагаться до их удаления.";
    }
}
void Window::setTransparency(int value){
    auto& cfg=app.data.settings;
    value=std::clamp(value,0,100);
    if(value==cfg.transparency || colors.contrast || colors.mode==Material::opaque)return;
    cfg.transparency=value;
    for(auto& win:app.windows)if(win->alive){
        win->colors.transparency=value;
        for(auto& r:win->sheet.rows)if(r.command==Transparency){r.value=float(value);r.detail=percent(value);}
        if(auto it=win->lenses.find(Transparency);it!=win->lenses.end() && !it->second.held &&
           std::abs(it->second.slider-value*.01f)>.0051f)
            it->second.change(value*.01f,win->animation);
        win->barDirty=true;win->overlayDirty=win->layer!=Panel::none;
        for(auto& entry:win->parents)entry->surface.invalidate();
    }
    app.mark();app.wake();
}
void Window::preference(int cmd){
    auto& settings=app.data.settings;
    if(cmd==SizeSetting || cmd==SearchSetting || cmd==ThemeSetting || cmd==MaterialSetting){
        choice=cmd;show(Panel::choice,PageButton,panelKeyboard);return;
    }
    if(privateMode && cmd!=MotionSetting)return;
    if(cmd==PrivacySettings){show(Panel::privacy,PageButton,panelKeyboard);return;}
    if(cmd==AccountList){if(!app.temporary)show(Panel::accounts,PageButton,panelKeyboard);return;}
    if(cmd==RenameAccount || cmd==NewAccount){
        changingName=cmd==RenameAccount;
        show(Panel::accountName,PageButton,panelKeyboard);return;
    }
    if(cmd==SaveName || cmd==CreateAccount){
        if(layer!=Panel::accountName || !sheetEdit || app.temporary)return;
        auto name=cleanLabel(trim(filter.text()),40);
        if(name.empty()){SetFocus(filter.field);return;}
        auto key=app.accounts.active;
        bool creating=cmd==CreateAccount;
        if(creating){
            key=lower(token());std::erase_if(key,[](auto c){return c==L'-' || c==L'{' || c==L'}';});
        }
        if(!app.accounts.setName(key,name,creating)){
            toast(L"Не удалось сохранить профиль.");return;
        }
        for(auto& win:app.windows)if(win->alive){
            win->updateTitle();
            if(win.get()!=this && (win->layer==Panel::accounts || win->layer==Panel::settings))win->updatePanel();
        }
        popMenu();
        return;
    }
    if(cmd==ClearPasswords || cmd==ClearAutofill){
        if(layer==Panel::privacy)promptUser(cmd==ClearPasswords?Prompt::passwords:Prompt::autofill);
        return;
    }
    if(cmd==RestoreSetting)settings.restore=!settings.restore;
    if(cmd==MotionSetting)settings.noMotion=!settings.noMotion;
    if(cmd==AskSetting)settings.ask=!settings.ask;
    if(cmd==PasswordSetting)settings.passwords=!settings.passwords;
    if(cmd==AutofillSetting)settings.autofill=!settings.autofill;
    if(cmd==PasswordSetting || cmd==AutofillSetting)app.syncPreferences();
    for(auto& win:app.windows)if(win->alive){
        if(cmd==MotionSetting)win->animation=motion(settings);
        if(win->layer==Panel::settings || win->layer==Panel::privacy)win->updatePanel();
    }
    app.mark();
}
void Window::clearSaved(bool passwords){
    if(privateMode || !tabs.active())return;
    auto id=tabs.active()->id;
    ensure(id,[weak=weak_from_this(),id,passwords](bool ok){
        auto w=weak.lock();
        if(!w || !w->alive || !w->isActive(id) || w->privateMode)return;
        w->layout(false);
        wv::ComPtr<ICoreWebView2Profile> p;
        BOOL priv=TRUE;
        if(!ok || !w->web() || FAILED(w->web()->get_Profile(&p)) ||
           FAILED(p->get_IsInPrivateModeEnabled(&priv)) || priv){w->toast(L"Нет доступа к профилю.");return;}
        auto data=wv::query<ICoreWebView2Profile2>(p.Get());
        auto kind=passwords?COREWEBVIEW2_BROWSING_DATA_KINDS_PASSWORD_AUTOSAVE:COREWEBVIEW2_BROWSING_DATA_KINDS_GENERAL_AUTOFILL;
        if(!data || FAILED(data->ClearBrowsingData(kind,wv::Callback<ICoreWebView2ClearBrowsingDataCompletedHandler>(
            [weak,passwords](HRESULT hr){
                if(auto self=weak.lock();self && self->alive){
                    self->report(SUCCEEDED(hr)?"saved-data-cleared":"saved-data-error");
                    self->toast(FAILED(hr)?L"Не удалось очистить данные.":passwords?L"Пароли удалены.":L"Данные форм удалены.");
                }
                return S_OK;
            }).Get())))w->toast(L"Очистка недоступна.");
    });
}
} // namespace glass
