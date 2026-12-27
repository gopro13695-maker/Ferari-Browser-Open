static POINT settingsPoint(Window& w,int command,float u){
    for(auto& row:w.sheet.rows)if(row.command==command){
        auto r=w.form.map(command==Transparency?w.sheet.sliderTrack():w.sheet.switchTrack(row));
        return {w.panel.bounds.left+LONG(std::lround((midX(r)+width(r)*u)*w.panel.scale)),
                w.panel.bounds.top+LONG(std::lround(midY(r)*w.panel.scale))};
    }
    return {};
}
void Lab::lensTests(){
    fs::create_directories(home/L"screens");
    sizeView(960,744,1,true);
    w->animation=true;
    host->data.settings.restore=true;
    w->action(SettingsPanel);
    auto point=[this](int cmd,float x,UINT msg){
        auto& menu=w->panel;
        if(!menu.controls.contains(cmd)){finish(91);return;}
        sendPoint(msg==WM_LBUTTONDOWN?menu.controls.at(cmd):menu.h,msg,settingsPoint(*w,cmd,x));
    };
    next("switch and slider loaded",[this]{
        return w->panel.controls.contains(RestoreSetting) && w->panel.controls.contains(Transparency) &&
            w->lenses.contains(RestoreSetting) && w->lenses.contains(Transparency) &&
            w->sheet.maxScroll==0 && std::abs(w->form.axisX-1)<.0008f && elapsed()>600;
    },[this,point]{
        snapshot(L"rest");point(RestoreSetting,controls::End,WM_LBUTTONDOWN);
    });
    next("switch pickup grows, backing state unchanged",[this]{
        auto pose=w->lenses.at(RestoreSetting).pose();
        return w->activeLens==RestoreSetting && pose.w>.88f && pose.lift>.85f &&
            host->data.settings.restore && !w->contact.active;
    },[this,point]{
        snapshot(L"lift");point(RestoreSetting,-controls::End,WM_MOUSEMOVE);
    });
    next("switch follows left drag, no early commit",[this]{
        auto& lens=w->lenses.at(RestoreSetting);
        return lens.dragged && lens.pose().x<-.14f && lens.pose().value<.15f && host->data.settings.restore;
    },[this,point]{
        snapshot(L"drag");point(RestoreSetting,-controls::End,WM_LBUTTONUP);
    });
    next("switch drag commits exactly once",[this]{
        return !host->data.settings.restore && !w->activeLens && !GetCapture() &&
            w->lenses.at(RestoreSetting).pose().lift<.02f;
    },[this,point]{
        point(RestoreSetting,-controls::End,WM_LBUTTONDOWN);
        point(RestoreSetting,controls::End,WM_MOUSEMOVE);
        SendMessage(w->panel.h,WM_CANCELMODE,0,0);
    });
    next("cancel restores prior switch state",[this]{
        return !host->data.settings.restore && !w->panel.tracking && w->lenses.at(RestoreSetting).selection==0;
    },[point]{
        point(RestoreSetting,0,WM_LBUTTONDOWN);point(RestoreSetting,0,WM_LBUTTONUP);
    });
    next("tap commits and returns to a seated capsule",[this]{
        auto pose=w->lenses.at(RestoreSetting).pose();
        return host->data.settings.restore && pose.x>.17f && pose.value>.99f && pose.w<.581f;
    },[point]{
        point(Transparency,.44f*controls::Rail,WM_LBUTTONDOWN);
        point(Transparency,-.70f*controls::Rail,WM_MOUSEMOVE);
    });
    next("continuous live slider, 15 percent",[this]{
        auto& lens=w->lenses.at(Transparency);
        return lens.dragged && w->colors.transparency==15 && lens.pose().lift>.9f && !w->panel.panning;
    },[this,point]{
        snapshot(L"slider");point(Transparency,-.8f,WM_MOUSEMOVE);
    });
    next("lower rubber stop at zero",[this]{return w->colors.transparency==0;},[point]{
        point(Transparency,.8f,WM_MOUSEMOVE);
    });
    next("upper rubber stop at 100",[this]{return w->colors.transparency==100;},[this]{
        SendMessage(w->panel.h,WM_CANCELMODE,0,0);
    });
    next("slider cancellation restores the pre-drag value",[this]{
        return w->colors.transparency==72 && !w->activeLens && !GetCapture();
    },[this]{
        w->animation=false;
        w->action(RestoreSetting);
        w->panel.focus=Transparency;w->key(VK_RIGHT,false,false,false,w->panel.h,true);
    });
    next("reduced motion and keyboard step",[this]{
        auto a=w->lenses.at(RestoreSetting).pose();
        return w->colors.transparency==74 && !host->data.settings.restore && a.lift==0 && a.x<-.17f;
    },[this]{
        w->action(Home);
    });
    next("start page uses the same eight switches",[this]{
        return w->lenses.size()==8 && w->layer==Panel::start;
    });
}
