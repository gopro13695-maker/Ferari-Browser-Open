#include "BrowserSettings.h"
#include "Browser.h"

namespace glass::helly {
namespace {
using K = BrowserCommandKind;
bool settingKind(K kind){
    switch(kind){
    case K::setTheme:case K::setMaterial:case K::setSearchEngine:
    case K::setTransparency:case K::setToolbarSize:case K::setReducedMotion:case K::setRestore:
        return true;
    default:return false;
    }
}
BrowserSettingResult invalid(){
    return {false,L"Недопустимое значение настройки.",false};
}
}

std::optional<BrowserSettingResult> applyBrowserSetting(Window& window, const BrowserCommand& command){
    if(!settingKind(command.kind))return std::nullopt;
    if(!window.alive || !window.h || window.privateMode || window.app.finishing || window.app.writeError)
        return BrowserSettingResult{false,L"В этом окне изменение настроек недоступно.",false};

    auto& app=window.app;
    auto& cfg=app.data.settings;
    const int value=command.value;
    bool changed=false;
    Str message;
    // Only preference fields already offered in the native settings panel
    // are writable through this interface. Never apply a whole Settings struct.
    auto set=[&](auto& field, auto desired){
        changed=field!=desired;
        if(changed)field=desired;
    };
    switch(command.kind){
    case K::setTheme:{
        if(value<int(Theme::system)||value>int(Theme::dark))return invalid();
        const auto theme=static_cast<Theme>(value);
        set(cfg.theme,theme);
        // Use the same WebView2 preferred scheme update as the native menu.
        if(changed)app.syncPreferences();
        message=theme==Theme::system?L"Тема следует настройкам Windows.":
                theme==Theme::dark?L"Тёмная тема включена.":L"Светлая тема включена.";
        break;
    }
    case K::setMaterial:{
        if(value<int(Material::glass)||value>int(Material::opaque))return invalid();
        const auto material=static_cast<Material>(value);
        set(cfg.material,material);
        message=material==Material::glass?L"Материал: стекло.":
                material==Material::tint?L"Материал: оттенок.":L"Материал: плотный.";
        break;
    }
    case K::setSearchEngine:{
        if(value<int(Search::duck)||value>int(Search::yandex))return invalid();
        const auto search=static_cast<Search>(value);
        set(cfg.search,search);
        constexpr const wchar_t* names[]={L"DuckDuckGo",L"Bing",L"Google",L"Яндекс"};
        message=L"Поисковая система: "+Str(names[value])+L".";
        break;
    }
    case K::setToolbarSize:
        if(value!=40&&value!=44&&value!=48)return invalid();
        set(cfg.toolbar,value);
        message=L"Размер панели: "+std::to_wstring(cfg.toolbar)+L" пт.";
        break;
    case K::setTransparency:
        if(value<0||value>100)return invalid();
        // This mirrors fillPreferences: the slider is inactive when
        // Windows forces opaque / high contrast or the glass surface is unavailable.
        if(window.colors.contrast||window.colors.mode==Material::opaque||
           (window.colors.mode==Material::glass&&!window.dock.glass))
            return BrowserSettingResult{false,L"Прозрачность сейчас недоступна. Выберите прозрачный материал и проверьте настройки оформления Windows.",false};
        if(value!=cfg.transparency){
            window.setTransparency(value);
            if(cfg.transparency!=value)
                return BrowserSettingResult{false,L"Не удалось изменить прозрачность.",false};
            changed=true;
        }
        message=L"Прозрачность: "+std::to_wstring(cfg.transparency)+L" %.";
        break;
    case K::setReducedMotion:
        if(value!=0&&value!=1)return invalid();
        set(cfg.noMotion,value!=0);
        message=cfg.noMotion?L"Снижение движения включено.":L"Снижение движения выключено.";
        break;
    case K::setRestore:
        if(value!=0&&value!=1)return invalid();
        set(cfg.restore,value!=0);
        message=cfg.restore?L"Восстановление вкладок включено.":L"Восстановление вкладок выключено.";
        break;
    default:return std::nullopt;
    }

    if(changed){
        // The standard settings path updates affected browser chrome, layout,
        // open preference menus and every window before the app saves normally.
        app.settings();
        app.wake();
    }
    // Persist the selected preference without overstating effects overridden
    // by Windows accessibility or material availability.
    if(command.kind==K::setTheme&&window.colors.contrast)
        message=L"Тема выбрана. Высокая контрастность Windows сохраняет системные цвета.";
    else if(command.kind==K::setMaterial&&cfg.material!=Material::opaque&&
            (window.colors.mode==Material::opaque||(cfg.material==Material::glass&&!window.dock.glass)))
        message+=L" Пока используется плотное оформление: прозрачный материал недоступен.";
    else if(command.kind==K::setReducedMotion&&!cfg.noMotion&&!window.animation)
        message+=L" Системные настройки Windows всё ещё ограничивают анимацию.";
    return BrowserSettingResult{true,std::move(message),changed};
}
}
