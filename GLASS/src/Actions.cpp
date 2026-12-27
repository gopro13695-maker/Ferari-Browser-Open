#include "Browser.h"
#include <imm.h>
#include <cmath>

namespace glass {
// The OS handles recognition and microphone consent. Only place dictated
// text into a visible foreground editor, never dispatch a chat or navigation.
bool startVoiceTyping(HWND editor,HWND field){
    if(!editor||!field||!IsWindowVisible(field)||!IsWindowEnabled(field)||
       GetFocus()!=field||GetForegroundWindow()!=editor||GetAncestor(field,GA_ROOT)!=editor)return false;
    for(auto key:{VK_CONTROL,VK_MENU,VK_SHIFT,VK_LWIN,VK_RWIN})
        if(GetKeyState(key)<0)return false;
    INPUT keys[4]{};
    for(auto& k:keys)k.type=INPUT_KEYBOARD;
    keys[0].ki.wVk=VK_LWIN;keys[1].ki.wVk='H';keys[2].ki.wVk='H';keys[3].ki.wVk=VK_LWIN;
    keys[2].ki.dwFlags=keys[3].ki.dwFlags=KEYEVENTF_KEYUP;
    return SendInput(4,keys,sizeof(INPUT))==4;
}

using namespace ui;
namespace {
bool copy(HWND owner,const Str& text) {
    if(text.empty())return false;
    auto bytes=(text.size()+1)*sizeof(wchar_t);
    auto h=GlobalAlloc(GMEM_MOVEABLE,bytes);
    if(!h)return false;
    auto p=GlobalLock(h);
    if(!p){GlobalFree(h);return false;}
    memcpy(p,text.c_str(),bytes);
    GlobalUnlock(h);
    if(!OpenClipboard(owner)){GlobalFree(h);return false;}
    bool ok=EmptyClipboard() && SetClipboardData(CF_UNICODETEXT,h);
    CloseClipboard();
    if(!ok)GlobalFree(h);
    return ok;
}
bool inIME(HWND control) {
    if(!control)return false;
    auto im=ImmGetContext(control);
    if(!im)return false;
    bool composing=ImmGetCompositionString(im,GCS_COMPSTR,nullptr,0)>0;
    ImmReleaseContext(control,im);return composing;
}
}
void Window::click(int cmd,bool held){
    later([cmd,held](Window& self){self.action(cmd,held);});
}
void Window::action(int cmd,bool held) {
    if(!alive || !tabs.active())return;
    if(popping)restoreParent();
    if(layer==Panel::permission && cmd!=Accept && cmd!=Reject && cmd!=Escape){answer(false);return;}
    if(layer==Panel::recover && cmd!=Accept && cmd!=Reject && cmd!=Escape)return;
    if(layer==Panel::confirm && cmd!=Accept && cmd!=Reject && cmd!=Escape){hide();return;}
    lastCommand=cmd;
    if(auto it=actions.find(cmd);it!=actions.end()){
        auto callback=it->second;
        if(held && cmd>=FirstItem && cmd<FirstExtra && layer==Panel::list){
            auto i=(size_t)(cmd-FirstItem);
            if(i<tabs.items.size()){contextTab=tabs.items[i].id;show(Panel::tabActions,ShowTabs);}
        }else callback();
        return;
    }
    auto& t=*tabs.active();
    auto& config=app.data.settings;
    const bool home=t.url.empty() && t.pending.empty() && !t.failed;
    auto toggle=[&](Panel which,int from){
        if(layer==which)hide();
        else show(which,from,dock.keyboard || panel.keyboard);
    };
    switch(cmd) {
    case Back:
        if(held){show(Panel::page,Back);return;}
        hide(false);dismissEdit(false);
        if(web() && t.canBack){t.failed=false;web()->GoBack();layout();}break;
    case Next:
        hide(false);dismissEdit(false);
        if(web() && t.canForward){t.failed=false;web()->GoForward();layout();}break;
    case Refresh:case Reload:{
        hide(false);dismissEdit(false);
        if(home && cmd==Refresh){
            focusAddress();
            if(!app.probe&&!startVoiceTyping(address.window,address.field))
                toast(L"Для голосового ввода нажмите Win + H.");
        }else if(t.loading && cmd==Refresh){
            stopNavigation();
        }else if(t.failed)retry();
        else if(web())web()->Reload();
        break;}
    case PageButton:if(home && !held)focusAddress();else toggle(Panel::page,PageButton);break;
    case Menu:toggle(Panel::page,PageButton);break;
    case Address:if(condensed){expand();break;}if(held)toggle(Panel::page,Address);else focusAddress();break;
    case ShowTabs:toggle(held?Panel::tabs:Panel::list,ShowTabs);break;
    case Overview:show(Panel::list,ShowTabs,panelKeyboard);break;
    case Home:if(!privateMode)show(Panel::start,PageButton,true);break;
    case MoreTabs:show(Panel::tabs,ShowTabs,panelKeyboard);break;
    case MoveGroup:
        if(layer!=Panel::tabActions)contextTab=t.id;
        show(Panel::groups,ShowTabs,panelKeyboard);break;
    case NewGroup:show(Panel::groupName,ShowTabs,panelKeyboard);break;
    case SaveGroup:{
        auto name=cleanLabel(trim(filter.text()),64);
        if(name.empty()){SetFocus(filter.field);break;}
        if(auto item=tabs.find(contextTab))item->group=name;
        if(!privateMode)app.mark();
        show(Panel::list,ShowTabs,panelKeyboard);break;}
    case NewTab:hide(false);add();focusAddress();break;
    case AddWindow:case ModeNormal:hide(false);app.open(false);break;
    case PrivateWindow:case NewPrivateTab:hide(false);if(app.privateVerified)app.open(true);break;
    case NextTab:shift(1);break;
    case PreviousTab:shift(-1);break;
    case MoveLeft:case MoveRight:{
        auto item=tabs.find(layer==Panel::tabActions?contextTab:t.id);
        if(!item)break;
        size_t pos=item-tabs.items.data();
        if(tabs.reorder(pos,cmd==MoveLeft?pos-1:pos+1) && !privateMode)app.mark();
        if(layer!=Panel::none)show(Panel::list,ShowTabs,true);
        break;}
    case AllClose:promptUser(Prompt::closeAll);break;
    case CloseTab:{
        auto id=layer==Panel::tabActions?contextTab:t.id;
        hide(false);closeTab(id);break;}
    case Reopen:
        if(!privateMode && !tabs.closed.empty()){
            auto url=tabs.closed.back();tabs.closed.pop_back();hide(false);add(url);
        }break;
    case History:if(!privateMode)toggle(Panel::history,PageButton);break;
    case Bookmarks:if(!privateMode){folder.clear();toggle(Panel::bookmarks,PageButton);}break;
    case Downloads:toggle(Panel::downloads,PageButton);break;
    case SettingsPanel:toggle(Panel::settings,PageButton);break;
    case ExtraActions:toggle(Panel::extra,PageButton);break;
    case PageInfo:show(Panel::connection,PageButton);break;
    case SiteData:promptUser(Prompt::removeSite);break;
    case ClearHistory:promptUser(Prompt::history);break;
    case ForgetPermissions:promptUser(Prompt::revoke);break;
    case FolderSet:{
        auto name=cleanLabel(filter.text(),64);
        for(auto& e:app.data.bookmarks)if(e.url==confirmationURL)e.folder=name;
        app.mark();folder.clear();show(Panel::bookmarks,PageButton);break;}
    case Star:
        if(!privateMode && parse(t.url)){
            bool added=app.data.toggleBookmark(t.url,t.label(),folder);
            app.mark();
            if(added){confirmationURL=t.url;show(Panel::folder,PageButton);}
            else {hide(false);toast(L"Закладка удалена.");}
        }break;
    case CopyAddress:{
        Str value=layer==Panel::context?(!contextLink.empty()?contextLink:contextSelected):t.url;
        hide(false);toast(copy(h,value)?L"Скопировано.":L"Не удалось скопировать.",1300);break;}
    case SizeSetting:case SearchSetting:case ThemeSetting:case MaterialSetting:case RestoreSetting:case MotionSetting:case AskSetting:
    case AccountList:case NewAccount:case CreateAccount:case RenameAccount:case SaveName:
    case PrivacySettings:case PasswordSetting:case AutofillSetting:case ClearPasswords:case ClearAutofill:
        preference(cmd);break;
    case Transparency:
        if(panel.keyboard && layer==Panel::settings)setTransparency(config.transparency>=100?0:config.transparency+5);
        break;
    case Full:
        hide(false);dismissEdit(false);leavePageFull();setFull(!winFullscreen,false);focusPage();break;
    case Print:
        hide(false);if(web())web()->ShowPrintUI(COREWEBVIEW2_PRINT_DIALOG_KIND_BROWSER);break;
    case Zoom:show(Panel::selection,PageButton);break;
    case ZoomUp:case ZoomDown:case ZoomReset:
        setZoom(cmd==ZoomReset?1:std::round(t.zoom*10+(cmd==ZoomUp?1:-1))/10);break;
    case Find:if(web() && !t.failed)toggle(Panel::find,PageButton);break;
    case NextMatch:case PrevMatch:onFind(cmd==PrevMatch);break;
    case Retry:retry();break;
    case Go:submit();break;
    case PanelBack:popMenu();break;
    case ReturnPage:case HidePanel:hide();break;
    case Accept:case Reject:{
        bool yes=cmd==Accept;
        auto old=layer;
        auto kind=prompt;
        if(old==Panel::permission){answer(yes);break;}
        inCommand=true;hide(false);inCommand=false;
        if(old==Panel::recover){app.restore(yes);break;}
        if(old==Panel::folder){show(Panel::bookmarks,PageButton);break;}
        if(old!=Panel::confirm)break;
        if(kind==Prompt::download){
            auto item=offered;
            if(yes)chooseFile(item);else stopDownload(item);
            break;
        }
        if(!yes){focusPage();break;}
        if(kind==Prompt::passwords || kind==Prompt::autofill)clearSaved(kind==Prompt::passwords);
        if(kind==Prompt::history){app.data.history.clear();app.mark();show(Panel::history,PageButton);}
        if(kind==Prompt::removeSite)deleteSite();
        if(kind==Prompt::revoke)revoke();
        if(kind==Prompt::closeWindow){
            for(auto& d:downloads)stopDownload(d);
            requestClose();
        }
        if(kind==Prompt::closeDownloads)closeTab(contextTab,true);
        if(kind==Prompt::closeAll){
            std::vector<Id> ids;for(auto& i:tabs.items)ids.push_back(i.id);
            for(auto id:ids)closeTab(id,true);
        }
        break;}
    case Escape:
        if(layer!=Panel::none)popMenu();
        else if(editing)dismissEdit(true);
        else if(pageFullscreen)leavePageFull();
        else if(winFullscreen)setFull(false,false);
        else if(t.loading)stopNavigation();
        else if(!notice.empty()){notice.clear();layout();}
        else focusPage();
        break;
    default:break;
    }
}
bool Window::key(UINT key,bool ctrl,bool shift,bool alt,HWND from,bool dispatch){
    if(helly.owns(from))return dispatch?helly.key(key,ctrl,shift,alt,from):false;
    if(ctrl && shift && !alt && key=='H' && !privateMode){if(dispatch)helly.toggle();return true;}
    auto run=[&](int cmd){
        if(dispatch){
            if(from && from!=filter.field && from!=address.field)dock.keyboard=true;
            action(cmd);
        }
        return true;
    };
    if(key==VK_ESCAPE){
        if((from==address.field || from==filter.field) && inIME(from))return false;
        if(!from && !winFullscreen && !pageFullscreen && layer==Panel::none && !editing && !tabs.active()->loading &&
           notice.empty())return false;
        return run(Escape);
    }
    if(key==VK_F11)return run(Full);
    if(key==VK_F5)return run(Reload);
    if(key==VK_F6 || (alt && key=='D'))return run(Address);
    if(alt && key==VK_LEFT)return run(Back);
    if(alt && key==VK_RIGHT)return run(Next);
    if(alt && key=='F')return run(Menu);
    if(key==VK_F3)return run(layer==Panel::find?(shift?PrevMatch:NextMatch):Find);
    if(ctrl && !alt) {
        switch(key) {
        case 'L':case 'K':case 'E':return run(Address);
        case 'T':return run(shift?Reopen:NewTab);
        case 'N':return run(shift?PrivateWindow:AddWindow);
        case 'W':return run(CloseTab);
        case 'R':return run(Reload);
        case 'H':return run(History);
        case 'J':return run(Downloads);
        case 'B':return run(Bookmarks);
        case 'D':return run(Star);
        case 'F':return run(Find);
        case 'P':return run(Print);
        case VK_OEM_COMMA:return run(SettingsPanel);
        case VK_TAB:return run(shift?PreviousTab:NextTab);
        case VK_PRIOR:return run(shift?MoveLeft:PreviousTab);
        case VK_NEXT:return run(shift?MoveRight:NextTab);
        case VK_OEM_PLUS:case VK_ADD:return run(ZoomUp);
        case VK_OEM_MINUS:case VK_SUBTRACT:return run(ZoomDown);
        case '0':case VK_NUMPAD0:return run(ZoomReset);
        }
        if(key>='1' && key<='9'){
            if(dispatch && layer!=Panel::permission && layer!=Panel::confirm){
                auto n=key=='9'?tabs.items.size()-1:(size_t)key-'1';
                if(n<tabs.items.size())select(tabs.items[n].id);
            }
            return true;
        }
    }
    if(!from)return false;
    if(key==VK_RETURN && (from==address.field || from==filter.field)) {
        if(inIME(from))return false;
        if(from==address.field)return run(Go);
        if(layer==Panel::find)return run(shift?PrevMatch:NextMatch);
        if(layer==Panel::folder)return run(FolderSet);
        if(layer==Panel::groupName)return run(SaveGroup);
        if(layer==Panel::accountName)return run(changingName?SaveName:CreateAccount);
        if(dispatch)sheetFocus(1);return true;
    }
    if(layer!=Panel::none){
        if(from!=filter.field && panel.focus==Transparency){
            int now=app.data.settings.transparency;
            if(key==VK_LEFT || key==VK_RIGHT || key==VK_HOME || key==VK_END){
                if(dispatch)setTransparency(key==VK_HOME?0:key==VK_END?100:now+(key==VK_LEFT?-2:2));
                return true;
            }
        }
        if(key==VK_LEFT && !parents.empty() && from!=filter.field)return run(PanelBack);
        if(key==VK_RIGHT && panel.focus && from!=filter.field){
            for(auto& row:sheet.rows)if(row.command==panel.focus && row.submenu)return run(panel.focus);
        }
        if(key==VK_TAB || key==VK_DOWN || key==VK_UP) {
            if(dispatch)sheetFocus(key==VK_UP || (shift && key==VK_TAB)?-1:1);
            return true;
        }
        if(key==VK_RETURN && panel.focus)return run(panel.focus);
    }
    if(key==VK_TAB && !ctrl) {
        if(dispatch){
            if(editing){dismissEdit(false);dock.select(shift?PageButton:ShowTabs);}
            else if(onStart && startKey(from,shift))return true;
            else if((dock.focus==ShowTabs && !shift) || (shift && (dock.focus==Back ||
                 (dock.focus==PageButton && !tabs.active()->canBack))))focusPage();
            else dock.move(shift?-1:1);
        }
        return true;
    }
    if(key==VK_RETURN && dock.focus)return run(dock.focus);
    if(key==VK_RETURN && from==homeSettings)return run(SettingsPanel);
    if(key==VK_RETURN && from==homeAction)return run(tabs.active()->failed?Retry:onStart?Home:Address);
    if(key==VK_RETURN && onStart && IsChild(h,from)) {
        if(dispatch)return startCommand(GetDlgCtrlID(from));
        return true;
    }
    return false;
}
} // namespace glass
