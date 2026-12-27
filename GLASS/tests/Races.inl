// Trusted UI input dispatch is linked into GlassLab only. Every target is
// the loopback gesture page served by this test, never a public site.
void Lab::tapLink(Window& win,int row,bool middle,bool ctrl){
    if(mode!=L"races" || !localOnly() || !loaded(win,http+L"/gestures")){finish(40);return;}
    auto web=win.web();
    auto input=[&](bool down){
        Str payload=L"{\"type\":\""+Str(down?L"mousePressed":L"mouseReleased")+
           L"\",\"button\":\""+(middle?L"middle":L"left")+L"\",\"buttons\":"+
           std::to_wstring(down?(middle?4:1):0)+L",\"modifiers\":"+(ctrl?L"2":L"0")+
           L",\"x\":72,\"y\":"+std::to_wstring(row*60+24)+L",\"clickCount\":1}";
        auto hr=web->CallDevToolsProtocolMethod(L"Input.dispatchMouseEvent",payload.c_str(),
            Callback<ICoreWebView2CallDevToolsProtocolMethodCompletedHandler>(
                [this](HRESULT h,LPCWSTR){
                    if(FAILED(h))finish(41);return S_OK;
                }).Get());
        if(FAILED(hr))finish(42);
    };
    input(true);input(false);
}
void Lab::races(){
    auto fixture=L"/gestures";
    go(fixture);
    next("gesture document",[this]{return at(L"/gestures") && elapsed()>1150;},[this]{tapLink(*w,0,false,true);});
    next("Ctrl+click opens tab without synthetic override",[this]{
        return w->tabs.items.size()==2 && !w->tabs.items.back().loading && w->tabs.items.back().url==http+L"/ctrl";
    },[this]{
        w->closeTab(w->tabs.items.back().id);
    },5000);
    delay(370,[this]{tapLink(*w,1,true,false);});
    next("middle click opens tab without synthetic override",[this]{
        return w->tabs.items.size()==2 && !w->tabs.items.back().loading && w->tabs.items.back().url==http+L"/middle";
    },[this]{w->closeTab(w->tabs.items.back().id);},5000);
    delay(370,[this]{
        raceAction=1;tapLink(*w,2,false,false);
    });
    next("navigate during pending popup denies once",[this]{
        return at(L"/fresh") && lastLease && lastLease->done && events["popup-cancelled"]==1 &&
            w->tabs.items.size()==1 && w->views.size()==1;
    },[this]{side=w->add(http+L"/gestures");});
    next("second source ready",[this]{return at(L"/gestures") && elapsed()>500;},[this]{
        raceAction=2;tapLink(*w,2,false,false);
    });
    next("close before creation denies once",[this]{
        return at(L"/fresh") && lastLease && lastLease->done && events["popup-cancelled"]==2 &&
               w->tabs.items.size()==1 && w->views.size()==1;
    },[this]{go(L"/gestures");});
    next("timeout test source",[this]{return at(L"/gestures") && elapsed()>350;},[this]{raceAction=3;tapLink(*w,2,false,false);});
    next("expired popup lease cannot be completed twice",[this]{
        return lastLease && lastLease->done && !lastLease->settle() && events["popup-cancelled"]==3 && w->tabs.items.size()==1;
    },[this]{priv=host->open(true);priv->navigate(priv->tabs.active()->id,http+L"/gestures");});
    next("independent window gesture ready",[this]{return loaded(*priv,http+L"/gestures") && elapsed()>1100;},[this]{
        raceAction=4;tapLink(*priv,2,false,false);
    });
    next("private child remains in original window after normal selection",[this]{
        return priv && priv->tabs.items.size()==2 && loaded(*priv,http+L"/child") &&
               priv->profile->transient && priv->profile!=w->profile && w->tabs.items.size()==2 && at(L"/ordinary");
    },[this]{
        host->close(*priv);priv.reset();w->select(original);checkAsk=true;
        host->data.settings.ask=true;go(L"/frame");
    });
    next("embedded permission request cannot inherit active origin",[this]{
        return at(L"/frame") && elapsed()>650 && events["permission-pending"]==0 && !w->permissionRequest;
    },[this]{go(L"/permissions");});
    next("real top-level deferred request",[this]{return w->layer==Panel::permission && w->permissionRequest;},[this]{
        w->closeTab(original);
    });
    next("source close retires permission",[this]{
        return !w->permissionRequest && lastLease && lastLease->done && at(L"/ordinary") && !events["permission-approved"];
    },[this]{
        checkAsk=false;host->data.settings.ask=false;side=w->add(http+L"/a",false);
    });
    next("hidden load ready",[this]{
        auto t=w->tabs.find(side);return t && t->ready && !t->loading && t->url==http+L"/a";
    },[this]{
        auto v=w->view(side);
        v->idleSince=GetTickCount64()-16000;w->memoryAt=0;w->idleMemory(GetTickCount64());
    });
    next("hidden tab receives low-memory hint, retained controller",[this]{
        auto v=w->view(side);return v && v->page.saving && !v->page.visible;
    },[this]{w->select(side);});
    next("visible tab restored to normal budget",[this]{
        return at(L"/a") && !w->current()->page.saving && w->current()->page.visible;
    },[this]{go(L"/gestures");});
    next("standalone fullscreen target",[this]{return at(L"/gestures") && elapsed()>1000;},[this]{
        w->current()->page.focus();
    });
    delay(500,[this]{
        tapLink(*w,3,false,false);
    });
    next("HTML fullscreen without toolbar or banner",[this]{
        return events["full-on"] && w->pageFullscreen && !w->dock.visible && !IsWindowVisible(w->status) && EqualRect(&w->content,&w->client);
    },[this]{w->action(ui::Escape);},5500);
    next("HTML fullscreen exit",[this]{return events["full-off"] && !w->pageFullscreen;});
}
