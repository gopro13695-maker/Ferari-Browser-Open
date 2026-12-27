static bool formPolicy(Window& win,bool save,bool fill){
    ComPtr<ICoreWebView2Settings> base;
    if(!win.web() || FAILED(win.web()->get_Settings(&base)))return false;
    auto s=query<ICoreWebView2Settings4>(base.Get());
    BOOL one{},two{};
    return s && SUCCEEDED(s->get_IsPasswordAutosaveEnabled(&one)) && SUCCEEDED(s->get_IsGeneralAutofillEnabled(&two))
        && !!one==save && !!two==fill;
}
void Lab::interfaceTests(){
    fs::create_directories(home/L"screens");
    sizeView(1024,728,1,true);
    w->focusAddress();
    delay(510,[this]{snapshot(L"edit");w->dismissEdit(false);go(L"/prism");});
    next("normal GLASS profile offers password saving",[this]{return at(L"/prism") && formPolicy(*w,true,false);});
    delay(200,[this]{fetchPhoto();});
    next("local visual backdrop",[this]{return hasPhoto;},[this]{snapshot(L"bar",true);w->action(Menu);});
    delay(580,[this]{snapshot(L"menu",true);w->action(ExtraActions);});
    next("one DWM underlay for More, no double tint or occluded ink",[this]{
        if(elapsed()<590 || w->layer!=Panel::extra || w->parents.size()!=1 ||
           w->panel.underlays.size()!=1 || w->parents[0]->surface.backing.hwnd())return false;
        auto& root=w->parents[0]->surface;
        auto centerX=w->panel.bounds.left+LONG(midX(w->form.face)*w->panel.scale)-root.bounds.left;
        auto centerY=w->panel.bounds.top+LONG(midY(w->form.face)*w->panel.scale)-root.bounds.top;
        if(centerX<0 || centerY<0 || UINT(centerX)>=root.canvas.w || UINT(centerY)>=root.canvas.h)return false;
        auto pixelIndex=size_t(centerY)*root.canvas.w+centerX;
        return pixelIndex<root.rest.size() && root.canvas.pixels[pixelIndex]==0 && (root.rest[pixelIndex]&255)>19 &&
            (w->colors.mode!=Material::glass || IsWindowVisible(w->panel.backing.hwnd()));
    },[this]{snapshot(L"extra",true);w->action(ui::Escape);});
    next("closing More restores original menu",[this]{
        return w->layer==Panel::page && w->parents.empty() && w->panel.underlays.empty();
    },[this]{w->action(SettingsPanel);});
    next("settings overlay leaves parent visible",[this]{
        return elapsed()>580 && w->form.axisX>.999f && w->form.axisX<1.001f && w->layer==Panel::settings && w->parents.size()==1 && w->parents[0]->surface.visible &&
            w->panel.controls.contains(Transparency) && w->panel.controls.contains(PanelBack);
    },[this]{
        snapshot(L"settings",true);
        auto& menu=w->panel;auto line=w->form.map(w->sheet.sliderTrack());
        menu.pointer.x=menu.bounds.left+(LONG)std::lround((midX(line)+.8*controls::Rail*width(line))*menu.scale);
        menu.pointer.y=menu.bounds.top+(LONG)std::lround(midY(line)*menu.scale);
        POINT rel=menu.pointer;auto slider=menu.controls.at(Transparency);ScreenToClient(slider,&rel);
        SendMessage(slider,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(rel.x,rel.y));
        log<<"slider target="<<w->slideTo<<" axis="<<w->form.axisX<<" material="<<int(w->colors.mode)<<"\n";
        SendMessage(slider,WM_LBUTTONUP,0,MAKELPARAM(rel.x,rel.y));
    });
    next("transparency drag live",[this]{return host->data.settings.transparency==90 && w->colors.transparency==90;},
        [this]{snapshot(L"transparent",true);w->action(MaterialSetting);});
    next("third level and native controls",[this]{
        return elapsed()>500 && w->layer==Panel::choice && w->parents.size()==2 && w->panel.controls.contains(FirstOption+2);
    },[this]{snapshot(L"material",true);w->action(FirstOption+2);});
    next("opaque mode and parent preserved",[this]{
        return w->colors.mode==Material::opaque && w->layer==Panel::settings && w->parents.size()==1;
    },[this]{w->action(MaterialSetting);w->action(FirstOption);w->setTransparency(72);w->action(PrivacySettings);});
    delay(500,[this]{snapshot(L"logins",true);w->action(PasswordSetting);w->action(AutofillSetting);});
    next("WebView2 flags update immediately",[this]{return formPolicy(*w,false,true);},[this]{
        w->action(PasswordSetting);w->action(AutofillSetting);w->action(ClearPasswords);
    });
    next("deletion requires explicit confirmation",[this]{return w->layer==Panel::confirm && !events["saved-data-cleared"];},[this]{
        w->action(Accept);
    });
    next("empty throwaway profile clear completed",[this]{return events["saved-data-cleared"]==1;},[this]{
        w->action(SettingsPanel);w->action(AccountList);w->action(NewAccount);
        SetWindowText(w->filter.field,L"Лаборатория");w->key(VK_RETURN,false,false,false,w->filter.field,true);
    });
    next("created separate named profile",[this]{
        return w->layer==Panel::accounts && host->accounts.list().size()==2;
    },[this]{
        w->action(RenameAccount);SetWindowText(w->filter.field,L"Личный");w->action(SaveName);
    });
    delay(510,[this]{snapshot(L"profiles",true);w->action(ui::Escape);});
    next("Escape pops one overlay only",[this]{return w->layer==Panel::settings && w->parents.empty();},[this]{
        w->action(ui::Escape);w->action(Full);
    });
    next("F11 keeps all three toolbar pieces",[this]{
        return w->winFullscreen && w->dock.visible && w->dock.controls.contains(Back) && w->dock.controls.contains(ShowTabs);
    },[this]{side=w->add(http+L"/b");});
    next("fullscreen survives tab change",[this]{
        return at(L"/b") && w->winFullscreen && w->dock.visible && w->physics.compact.x==0;
    },[this]{script(*w,L"window.scrollTo(0,670); true");});
    delay(610,[this]{w->observeScroll();});
    next("F11 scroll contracts to a single pill",[this]{
        return w->condensed && w->physics.compact.x>.96f && w->dock.controls.size()==1;
    },[this]{script(*w,L"window.scrollTo(0,0); true");});
    delay(160,[this]{w->observeScroll();});
    next("F11 scroll back restores all controls",[this]{
        return !w->condensed && w->physics.compact.x<.02f && w->dock.controls.contains(ShowTabs);
    },[this]{w->select(original);w->toast(L"test");w->setFull(true,true);});
    next("video gets full viewport, no banner or toolbar",[this]{
        return elapsed()>250 && w->pageFullscreen && !w->dock.visible && !IsWindowVisible(w->status) &&
            EqualRect(&w->content,&w->client) && !w->panel.visible;
    },[this]{w->action(Menu);});
    next("page fullscreen can show page menu and dock",[this]{
        return w->pageFullscreen && w->dock.visible && w->panel.visible && w->layer==Panel::page;
    },[this]{
        w->hide(false);
    });
    next("closing the menu hides chrome again",[this]{return !w->dock.visible && !w->panel.visible;},[this]{
        w->action(ui::Escape);
    });
    next("Escape exits video and restores underlying F11",[this]{return !w->pageFullscreen && w->winFullscreen && w->dock.visible;},[this]{
        w->setFull(false,false);w->closeTab(side);
        w->action(ShowTabs,true);
    });
    delay(530,[this]{w->action(MoveGroup);});
    delay(510,[this]{snapshot(L"group",true);w->action(NewGroup);});
    delay(510,[this]{snapshot(L"group-edit",true);w->hide(false);priv=host->open(true);priv->navigate(priv->tabs.active()->id,http+L"/a");});
    next("private passwords and autofill stay off",[this]{
        return loaded(*priv,http+L"/a") && formPolicy(*priv,false,false) && formPolicy(*w,true,false);
    },[this]{priv->action(Menu);priv->action(SettingsPanel);});
    next("private appearance settings available, account controls excluded",[this]{
        return priv->layer==Panel::settings && priv->panel.controls.contains(Transparency) &&
            !priv->panel.controls.contains(PasswordSetting) && !priv->panel.controls.contains(PrivacySettings);
    },[this]{
        host->close(*priv);priv.reset();
        sizeView(840,640,1.5f,false);w->action(SettingsPanel);
    });
    delay(350,[this]{fetchPhoto();});
    next("light page at 150%",[this]{return hasPhoto && elapsed()>400;},[this]{
        snapshot(L"light-150",true);w->hide(false);sizeView(640,480,1,true);w->action(Menu);w->action(SettingsPanel);
    });
    delay(330,[this]{fetchPhoto();});
    next("small page",[this]{return hasPhoto && elapsed()>400;},[this]{
        snapshot(L"small",true);w->hide(false);sizeView(640,480,1,true,2);w->action(SettingsPanel);
    });
    delay(550,[this]{snapshot(L"large",true);});
}
