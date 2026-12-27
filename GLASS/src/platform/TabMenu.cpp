#include "Compact.h"
namespace glass::ui {
Str countTabs(size_t count){
    int n=(int)(count%100);
    return std::to_wstring(count)+(n>=11 && n<=14?L" вкладок":
        (n%10==1?L" вкладка":n%10>=2 && n%10<=4?L" вкладки":L" вкладок"));
}

void fillTabMenu(Sheet& sheet,size_t count,bool privateMode,bool verified,bool canReopen) {
    auto addRow=[&](int cmd,Icon ico,const Str& name)->Row&{return sheet.add(cmd,ico,name);};
    bool normal=!privateMode;
    sheet.tabMenu=true;
    if(verified) {
        auto& pr=addRow(privateMode?ModeNormal:PrivateWindow,Icon::hand,
            privateMode?L"Обычное\nокно":L"Частный\nдоступ");
        pr.want=68;
    }
    auto& current=addRow(Overview,Icon::phone,countTabs(count));
    current.checked=true;current.want=50;sheet.separator();
    if(count>1){
        auto& close=addRow(AllClose,Icon::dismiss,L"Закрыть все\n("+countTabs(count)+L")");
        close.danger=true;close.want=72;
    }
    auto& one=addRow(CloseTab,Icon::dismiss,L"Закрыть\nвкладку");one.danger=true;one.want=66;
    auto& move=addRow(MoveGroup,Icon::group,L"Переместить\nв группу\nвкладок");move.want=92;move.submenu=true;
    if(canReopen)addRow(Reopen,Icon::restore,L"Открыть снова");
    if(normal && verified)addRow(NewPrivateTab,Icon::privateTab,L"Новая частная\nвкладка").want=67;
    addRow(NewTab,Icon::newTab,L"Новая вкладка").want=48;
}
} // namespace glass::ui
