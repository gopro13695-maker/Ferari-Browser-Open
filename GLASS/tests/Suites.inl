void Lab::local(){
    go(L"/a");
    next("native controller, settings, profile and local A",[this]{
        if(!at(L"/a") || tab()->title!=L"GLASS A" || !lockedDown(w->web()))return false;
        ComPtr<ICoreWebView2Settings> settings;
        if(FAILED(w->web()->get_Settings(&settings)))return false;
        auto s=query<ICoreWebView2Settings8>(settings.Get());
        BOOL rep{},pass=TRUE,fill=TRUE;
        return s && SUCCEEDED(s->get_IsReputationCheckingRequired(&rep)) && rep &&
            SUCCEEDED(s->get_IsPasswordAutosaveEnabled(&pass)) && pass &&
            SUCCEEDED(s->get_IsGeneralAutofillEnabled(&fill)) && !fill;
    },[this]{mapPids();go(L"/redirect");});
    next("redirect and history",[this]{return at(L"/b") && tab()->canBack;},[this]{w->action(Back);});
    next("back",[this]{return at(L"/a") && tab()->canForward;},[this]{w->action(Next);});
    next("forward",[this]{return at(L"/b");},[this]{go(L"/bridge");});
    next("no delivered host messages from page and frame",[this]{
        return at(L"/bridge") && elapsed()>350 && webMessages==0 && lockedDown(w->web());
    },[this]{go(L"/permissions");});
    next("default deny location",[this]{return at(L"/permissions") && tab()->title==L"denied 1" &&
          !events["permission-approved"];},[this]{w->navigate(original,tls+L"/a");});
    next("untrusted TLS fails closed",[this]{return tab()->failed && events["tls-failed"]==1;},
        [this]{w->action(Retry);});
    next("TLS retry still denied",[this]{return tab()->failed && events["tls-failed"]==2;},
        [this]{go(L"/a");});
    next("recovery and PID snapshot",[this]{return at(L"/a") && webMessages==0 && mapped;},
        [this]{mapPids();});
    delay(1700,{});
}
void Lab::publicWeb(){
    for(Str url:{L"https://example.com/",L"https://www.iana.org/",L"https://www.wikipedia.org/"}){
        next("start HTTPS",[]{return true;},[this,url]{w->navigate(original,url);});
        next("HTTPS "+utf8(url),[this,url]{
            auto u=parse(tab()->url);
            return u && u->scheme==L"https" && u->host==parse(url)->host && !tab()->failed &&
                !tab()->loading && !tab()->title.empty() && wv::lockedDown(w->web());
        },{},30000);
    }
}
void Lab::features(){
    go(L"/a");
    next("start",[this]{return at(L"/a");},[this]{
        side=w->add(http+L"/b",false);w->add(http+L"/c",false);
    });
    next("three distinct pages",[this]{
        if(w->tabs.items.size()!=3 || !at(L"/a"))return false;
        int i=0;
        for(auto& t:w->tabs.items){
            BOOL yes=FALSE;
            auto p=w->view(t.id);
            if(t.loading || !p || t.failed || t.title!=Str(L"GLASS ")+wchar_t(L'A'+i++) ||
               !p->page.controller || FAILED(p->page.controller->get_IsVisible(&yes)) ||
               !!yes!=(t.id==original))return false;
        }
        return true;
    },[this]{
        w->key(VK_TAB,true,false,false,w->h,true);
        w->key(VK_NEXT,true,true,false,w->h,true);
    });
    next("Ctrl+Tab and keyboard reorder retain page",[this]{return at(L"/b") && w->tabs.selected==2;},
        [this]{w->key('W',true,false,false,w->h,true);w->key('T',true,true,false,w->h,true);});
    next("close and reopen",[this]{return at(L"/b") && w->tabs.items.size()==3 && tab()->id!=side;},
        [this]{w->action(ZoomUp);});
    next("zoom increases",[this]{return std::abs(tab()->zoom-1.10)<.01;},
        [this]{w->action(ZoomReset);w->action(ShowTabs,true);});
    next("tab actions expand",[this]{
        return w->panel.visible && w->layer==Panel::tabs && w->form.axisY>.99f &&
               std::abs(w->form.axisX-1)<.01 && std::abs(tab()->zoom-1)<.01;
    },[this]{w->action(MoveGroup);});
    next("group choices overlay",[this]{return w->layer==Panel::groups && !w->sheetEdit &&
        w->panel.controls.contains(NewGroup);},[this]{w->action(NewGroup);});
    next("group editor",[this]{return w->layer==Panel::groupName && w->sheetEdit;},[this]{
        SetWindowText(w->filter.field,L"Статьи");w->action(SaveGroup);
    });
    next("group applied",[this]{return w->layer==Panel::list && tab()->group==L"Статьи";},[this]{
        w->hide(false);w->action(SettingsPanel);w->action(SizeSetting);w->action(FirstOption+44);
    });
    next("toolbar 44pt",[this]{return std::abs(w->dockFactor*48-44)<.02;},[this]{w->action(SizeSetting);w->action(FirstOption+40);});
    next("toolbar 40pt",[this]{return std::abs(w->dockFactor*48-40)<.02;},[this]{
        w->action(SizeSetting);w->action(FirstOption+48);w->action(MotionSetting);w->hide(false);w->action(Menu);
    });
    next("motion off and default scale",[this]{return !w->animation && w->form.axisY==1.f && w->dockFactor==1.f;},[this]{
        w->action(SettingsPanel);w->action(MotionSetting);w->hide(false);
        w->action(Find);SetWindowText(w->filter.field,L"Стекло");w->onFind();
    });
    next("native find",[this]{return events["found"]>0;},[this]{w->onFind(true);w->hide(false);w->action(Star);});
    next("bookmark editor",[this]{return w->layer==Panel::folder && w->sheetEdit;},[this]{
        SetWindowText(w->filter.field,L"Чтение");w->action(FolderSet);
    });
    next("saved bookmark and folder",[this]{
        return w->layer==Panel::bookmarks && !host->data.bookmarks.empty() &&
            host->data.bookmarks[0].folder==L"Чтение" && host->data.bookmarks[0].url==http+L"/b";
    },[this]{
        w->hide(false);w->action(History);SetWindowText(w->filter.field,L"GLASS C");
    });
    next("history query",[this]{
        return w->sheet.rows.size()>=2 && std::any_of(w->sheet.rows.begin(),w->sheet.rows.end(),
          [](auto& r){return r.text==L"GLASS C";}) && std::none_of(w->sheet.rows.begin(),w->sheet.rows.end(),
          [](auto& r){return r.text==L"GLASS B";});
    },[this]{w->action(ClearHistory);w->action(Reject);});
    next("clear cancellation",[this]{return !host->data.history.empty();},[this]{
        w->action(History);w->action(ClearHistory);w->action(Accept);
    });
    next("clear history preserves bookmarks",[this]{
        return host->data.history.empty() && host->data.bookmarks.size()==1;
    },[this]{w->hide(false);w->select(original);go(L"/slow");});
    next("slow request started",[this]{return tab()->loading && w->current()->issued.empty() && elapsed()>245;},[this]{w->action(Refresh);});
    next("stop and recover previous address",[this]{return at(L"/a") && events["stopped"]>=1;},[this]{
        go(L"/slow");w->action(Refresh);
    });
    next("stop before NavigationStarting keeps the prior document",[this]{
        return elapsed()>450 && at(L"/a") && events["stopped"]>=2 && w->current()->issued.empty();
    },[this]{
        w->action(Address);SetWindowText(w->address.field,L"Пример запроса");
        w->navigate(w->tabs.items[1].id,http+L"/b");
    });
    next("background completion preserves editing",[this]{
        return elapsed()>450 && w->editing && w->address.text()==L"Пример запроса" && !w->tabs.items[1].loading;
    },[this]{SetWindowText(w->address.field,(http+L"/redirect").c_str());w->submit();});
    next("address submission resolves final location",[this]{return at(L"/b") && !w->editing;},[this]{
        script(*w,L"window.scrollTo(0,670); true");
    });
    delay(610,[this]{w->observeScroll();});
    next("scroll contracts",[this]{return w->condensed && w->physics.compact.x>.96f;},
        [this]{script(*w,L"window.scrollTo(0,0); true");});
    delay(140,[this]{w->observeScroll();});
    next("scroll expands",[this]{return !w->condensed && w->physics.compact.x<.02f;},[this]{
        synthetic=true;script(*w,L"document.querySelector('#popup').click();true");
    });
    next("target blank opens in original window",[this]{
        return w->tabs.items.size()==4 && events["popup-opened"]==1 && at(L"/popup") && w->deferred.empty();
    },[this]{
        w->action(CloseTab);w->select(original);synthetic=false;
        host->data.settings.ask=true;checkAsk=true;
        go(L"/permissions");
    });
    next("permission prompt",[this]{return w->layer==Panel::permission && lastLease && !lastLease->done;},
        [this]{go(L"/a");});
    next("navigation cancels outstanding permission once",[this]{
        return at(L"/a") && lastLease->done && events["permission-cancelled"]==1 && !w->permissionRequest &&
            !lastLease->settle() && w->grants.empty();
    },[this]{
        checkAsk=false;host->data.settings.ask=false;
        if(FAILED(w->web()->CallDevToolsProtocolMethod(L"Page.crash",L"{}",nullptr)))finish(31);
    });
    next("controlled local renderer exit",[this]{return events["renderer-crash"] && tab()->crashed;},[this]{w->retry();});
    next("renderer retry",[this]{return at(L"/a") && !tab()->crashed;});
}
void Lab::transfers(){
    go(L"/a");
    next("start download checks",[this]{return at(L"/a");},[this]{
        destination=home/L"first.bin";go(L"/file");
    });
    next("saved expected bytes",[this]{
        if(events["download-ready"]!=1 || !fs::exists(destination) || fs::file_size(destination)!=16384)return false;
        std::ifstream input(destination,std::ios::binary);
        std::string line;
        for(int i=0;i<1024;i++)if(!std::getline(input,line) || line!="GLASS0123456789")return false;
        return w->downloads.front()->state==State::ready && at(L"/a");
    },[this]{go(L"/file");});
    next("name conflict did not overwrite",[this]{
        return events["download-failed"]==1 && fs::file_size(destination)==16384;
    },[this]{destination=home/L"missing"/L"test.bin";go(L"/file");});
    next("unavailable directory",[this]{return events["download-failed"]==2 && !fs::exists(destination);},[this]{
        destination.clear();go(L"/file");
    });
    next("save declined",[this]{return events["download-cancelled"]==1;},[this]{
        destination=home/L"stream.bin";go(L"/stream");
    });
    next("transfer in progress",[this]{
        auto d=w->downloads.front();return d->state==State::running && d->received>0 && d->received<d->total;
    },[this]{w->action(Downloads);w->action(FirstItem);});
    next("pause",[this]{return events["download-paused"]==1 && w->downloads.front()->state==State::paused;},
        [this]{w->action(FirstItem);});
    next("resume",[this]{return w->downloads.front()->state==State::running;},[this]{w->closeTab(original);});
    next("close warning",[this]{return w->layer==Panel::confirm && w->prompt==Prompt::closeDownloads;},
        [this]{w->action(Reject);w->stopDownload(w->downloads.front());});
    next("cancel leaves no final file",[this]{return events["download-cancelled"]==2 &&
         !fs::exists(destination) && w->isActive(original);},[this]{
        destination=home/L"broken.bin";go(L"/broken");
    });
    next("server truncation interrupted",[this]{return events["download-interrupted"] &&
          !fs::exists(destination);},[this]{
        destination=home/L"retry.bin";go(L"/file");
    },35000);
    next("subsequent transfer",[this]{return events["download-ready"]==2 && fs::file_size(destination)==16384;});
}
void Lab::privateTests(){
    auto privateUrl=http+L"/"+marker;
    if(mode==L"restart"){
        next("cold startup offers only ordinary pages",[this]{
            if(host->recovery.empty() || w->layer!=Panel::recover || w->web())return false;
            for(auto& session:host->recovery)for(auto& u:session.urls)
                if(u.find(marker)!=Str::npos)return false;
            return true;
        },[this]{w->action(Accept);});
        next("restored selected ordinary page",[this]{return at(L"/ordinary");},[this]{inspect(*w,L"");});
        next("site A stayed clear after cold startup",[this]{return matches() && host->data.bookmarks.size()==1;},
            [this]{w->navigate(tab()->id,other+L"/other");});
        next("access B after recovery",[this]{return loaded(*w,other+L"/other");},[this]{inspect(*w,L"");});
        next("site B still present and orphan removed",[this]{
            return matches(L"Second") && host->profiles.idle() && fs::is_empty(host->profiles.base/L"Private");
        },[this]{priv=host->open(true);if(priv)priv->navigate(priv->tabs.active()->id,http+L"/private");});
        next("new isolated session after crash",[this]{return priv && loaded(*priv,http+L"/private");},
            [this]{inspect(*priv,L"");});
        next("no recovered private cookie or local storage",[this]{return matches();});
        return;
    }
    if(mode==L"crash"){
        next("clean launch restores normal tab only",[this]{
            return host->recovery.empty() && at(L"/ordinary") && host->windows.size()==1 && w->tabs.items.size()==1;
        },[this]{inspect(*w,L"");});
        next("site A stayed clear on clean restart",[this]{return matches();},[this]{
            w->navigate(original,other+L"/other");
        });
        next("load ordinary B",[this]{return loaded(*w,other+L"/other");},[this]{inspect(*w,L"");});
        next("B cookie and storage survived clean exit",[this]{return matches(L"Second");},[this,privateUrl]{
            go(L"/ordinary");priv=host->open(true);
            if(priv)priv->navigate(priv->tabs.active()->id,privateUrl);
        });
        next("both processes ready",[this,privateUrl]{return at(L"/ordinary") && priv && loaded(*priv,privateUrl);},
            [this]{inspect(*priv,L"");});
        next("no previous transient data",[this]{return matches();},[this]{inspect(*priv,marker,true);});
        next("write crash witness",[this]{return matches(marker);},[this]{host->save();});
        delay(1400,[this]{
            log<<"PASS crash checkpoint before forced exit of test host only"<<std::endl;
            std::_Exit(73);
        });
        return;
    }
    host->data.settings.restore=true;
    go(L"/ordinary");
    next("normal A",[this]{return at(L"/ordinary");},[this]{
        host->data.bookmarks.clear();
        host->data.toggleBookmark(tab()->url,tab()->title,L"Lab");
        inspect(*w,L"Normal",true);
    });
    next("ordinary A marker",[this]{return matches(L"Normal");},[this]{
        w->navigate(original,other+L"/other");
    });
    next("normal B",[this]{return loaded(*w,other+L"/other");},[this]{inspect(*w,L"Second",true);});
    next("ordinary B marker",[this]{return matches(L"Second");},[this,privateUrl]{
        go(L"/ordinary");priv=host->open(true);
        if(priv)priv->navigate(priv->tabs.active()->id,privateUrl);
    });
    next("concurrent normal and private profiles",[this,privateUrl]{
        return at(L"/ordinary") && priv && priv->privateMode && priv->profile!=w->profile && loaded(*priv,privateUrl);
    },[this]{inspect(*priv,L"");});
    next("private starts without ordinary A data",[this]{return matches();},[this]{inspect(*priv,marker,true);});
    next("transient marker",[this]{return matches(marker);},[this]{
        second=host->open(true);if(second)second->navigate(second->tabs.active()->id,other+L"/transient");
    });
    next("private B",[this]{return second && loaded(*second,other+L"/transient");},
        [this]{inspect(*second,L"");});
    next("private B starts empty",[this]{return matches();},[this]{inspect(*second,marker+L"B",true);});
    next("private B has distinct data",[this]{return matches(marker+L"B");},[this]{inspect(*w,L"");});
    next("ordinary A unaffected",[this]{return matches(L"Normal");},[this]{
        w->action(SiteData);w->action(Accept);
    });
    next("confirmed per-site clear",[this]{return events["cleared"]==1;},[this]{inspect(*w,L"");});
    next("A cookie and local storage removed",[this]{
        return matches() && !host->data.history.empty() && host->data.bookmarks.size()==1;
    },[this]{inspect(*priv,L"");});
    next("other profile A survives",[this]{return matches(marker);},[this]{inspect(*second,L"");});
    next("other profile B survives",[this]{return matches(marker+L"B");},[this]{
        synthetic=true;script(*priv,L"document.querySelector('#popup').click();true");
    });
    next("popup retained private profile and original owner",[this]{
        return priv->tabs.items.size()==2 && loaded(*priv,http+L"/popup") && w->tabs.items.size()==1;
    },[this]{inspect(*priv,L"");});
    next("private popup has private cookie",[this]{return matches(marker);},[this]{
        priv->closeTab(priv->tabs.active()->id);
        if(!priv->tabs.closed.empty()){finish(34);return;}
        host->close(*priv);priv.reset();
        second->navigate(second->tabs.active()->id,http+L"/another");
    });
    next("one transient window remains",[this]{return loaded(*second,http+L"/another");},
        [this]{inspect(*second,L"");});
    next("same private session survives one window closing",[this]{return matches(marker);},[this]{
        host->close(*second);second.reset();
    });
    next("private filesystem retired after final window",[this]{
        return host->profiles.idle() && !host->profiles.incognito && fs::is_empty(host->profiles.base/L"Private");
    },[this]{
        for(auto& e:host->data.history)if(e.url.find(marker)!=Str::npos){finish(35);return;}
        w->navigate(original,other+L"/other");
    },35000);
    next("ordinary neighbour still available",[this]{return loaded(*w,other+L"/other");},
        [this]{inspect(*w,L"");});
    next("ordinary B preserved",[this]{return matches(L"Second");},[this]{go(L"/ordinary");});
    next("normal exit",[this]{return at(L"/ordinary");});
}
