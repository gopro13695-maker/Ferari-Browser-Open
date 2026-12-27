// Owned native controls only. Route the same down, captured move and up messages
// as one mouse. No OS cursor movement, real profile, or global input injection.
static POINT onButton(Floating& bar,int command){
    for(auto& btn:bar.buttons)if(btn.id==command)
        return {bar.bounds.left+LONG(std::lround(midX(btn.rect)*bar.scale)),
                bar.bounds.top+LONG(std::lround(midY(btn.rect)*bar.scale))};
    return {};
}
static void sendPoint(HWND target,UINT msg,POINT screen){
    if(!target)return;
    ScreenToClient(target,&screen);
    SendMessage(target,msg,msg==WM_LBUTTONUP?0:MK_LBUTTON,MAKELPARAM(screen.x,screen.y));
}
static void startPress(Floating& bar,int command){
    if(bar.controls.contains(command))
        sendPoint(bar.controls.at(command),WM_LBUTTONDOWN,onButton(bar,command));
}
static void toRow(Window& w,int command,UINT msg=WM_MOUSEMOVE){
    sendPoint(w.panel.h,msg,onButton(w.panel,command));
}
void Lab::gestureTests(){
    sizeView(960,730,1,true);
    w->add({},false);w->add({},false);w->animation=true;w->draw();
    startPress(w->dock,ShowTabs);
    next("one held left button opens tab menu and transfers capture",[this]{
        return w->layer==Panel::tabs && w->contact.active && w->panel.tracking &&
           GetCapture()==w->panel.h && w->form.axisY>.999f && elapsed()>935;
    },[this]{
        toRow(*w,Overview);toRow(*w,CloseTab);toRow(*w,NewPrivateTab);
    },3500);
    next("selection follows press, no action when crossing destructive rows",[this]{
        return elapsed()>125 && w->fluid.light.x>.97f && w->contact.target==NewPrivateTab &&
            w->fluid.pullY.x>.25f && w->tabs.items.size()==3 && host->windows.size()==1;
    },[this]{
        auto away=onButton(w->panel,NewPrivateTab);
        away.x-=LONG(240*w->panel.scale);away.y-=LONG(421*w->panel.scale);
        sendPoint(w->panel.h,WM_MOUSEMOVE,away);
    },1800);
    next("elastic plate follows outside, selection clears",[this]{
        return elapsed()>210 && !w->contact.target && w->fluid.light.x<.025f &&
            w->form.face.left<w->sheet.area.left-4 && w->form.face.top<w->sheet.area.top-6;
    },[this]{toRow(*w,MoveGroup);},1800);
    next("brief rest on disclosure opens a layered child, same held button",[this]{
        return w->layer==Panel::groups && w->parents.size()==1 && w->parents.back()->surface.visible &&
           GetCapture()==w->panel.h && w->panel.tracking && w->contact.waiting && w->form.axisY>.998f && elapsed()>840;
    },[this]{
        auto& menu=w->panel;auto& m=w->parents.back()->surface;
        log<<"overlap dx="<<menu.bounds.left-m.bounds.left<<" dy="<<menu.bounds.top-m.bounds.top
            <<" child "<<w->sheet.w<<" x "<<w->sheet.h<<std::endl;
        toRow(*w,NewGroup);
    },3000);
    next("child is over parent and receives same press",[this]{
        return w->contact.target==NewGroup && std::abs(w->panel.bounds.left-w->parents.back()->surface.bounds.left)<4 &&
           w->fluid.light.x>.95f;
    },[this]{toRow(*w,NewGroup,WM_LBUTTONUP);},1800);
    next("release performs exactly the final choice",[this]{
        return w->layer==Panel::groupName && w->parents.size()==2 && !w->panel.tracking && !GetCapture() &&
            w->sheetEdit && w->tabs.items.size()==3;
    },[this]{
        SetWindowText(w->filter.field,L"Море");
        w->key(VK_RETURN,false,false,false,w->filter.field,true);
    });
    next("one named tab, remaining tabs unchanged",[this]{
        return w->layer==Panel::list && tab()->group==L"Море" && w->tabs.items.back().group.empty();
    },[this]{w->hide(false);w->action(ShowTabs,true);});
    delay(510,[this]{startPress(w->panel,NewTab);});
    next("direct press captured by popup",[this]{return w->contact.active && w->contact.target==NewTab;},[this]{
        toRow(*w,CloseTab);SendMessage(w->panel.h,WM_CANCELMODE,0,0);
    },1800);
    next("lost capture cancels, no destructive action",[this]{
        return !GetCapture() && !w->panel.tracking && !w->contact.active && w->tabs.items.size()==3 && elapsed()>100;
    },[this]{
        toRow(*w,CloseTab);toRow(*w,Overview);
    });
    next("hover remains inert, plate returns",[this]{
        return elapsed()>560 && !w->panel.pressed && w->fluid.light.x<.001f && !w->fluid.aimed &&
            std::abs(w->form.face.left-w->sheet.area.left)<.01f;
    },[this]{
        startPress(w->panel,Overview);toRow(*w,NewTab);toRow(*w,NewTab,WM_LBUTTONUP);
    });
    next("direct slide selects release row only",[this]{
        return w->tabs.items.size()==4 && w->editing && w->layer==Panel::none;
    },[this]{w->dismissEdit(false);w->action(ShowTabs,true);});
    delay(450,[this]{startPress(w->panel,CloseTab);});
    next("final outside test ready",[this]{return w->contact.active;},[this]{
        auto origin=w->panel.bounds;
        sendPoint(w->panel.h,WM_LBUTTONUP,{origin.right+18,origin.top-48});
    });
    next("release outside has no side effects",[this]{
        return !w->panel.tracking && w->tabs.items.size()==4 && elapsed()>350;
    });
}
