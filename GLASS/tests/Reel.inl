// Deterministic sixty-hertz capture of the real native menu windows. WebView2
// supplies the local document. Never sample the desktop or any third-party tab.
// The only overlay added by the recorder is the Windows arrow cursor.
void Lab::recordGesture(){
    fs::create_directories(home/L"screens");
    sizeView(640,700,2,true);
    for(int i=1;i<55;++i)w->tabs.add({},false);
    w->navigate(original,L"https://one.glass.test/sky.html");
    next("local atlas",[this]{return loaded(*w,L"https://one.glass.test/sky.html");},[this]{
        sizeView(640,700,2,true);w->animation=true;
    },30000);
    delay(650,[this]{fetchPhoto();});
    next("isolated document captured",[this]{return hasPhoto;},[this]{
        reel=std::make_unique<Reel>();
        auto& film=*reel;
        if(!film.page.begin(1280,1400,2) || !film.page.end() || !documentBitmap(photo.Get(),film.page) ||
           !film.frame.begin(1280,1400,2) || !film.frame.end()){
            finish(61);return;
        }
        filmFrame=0;
    });
    next("single-press replay",[this]{return recordFrame();},[this]{
        if(!reel || !reel->childFrame || !reel->switchMoved || !reel->sliderMoved || w->activeLens || w->contact.active ||
           w->tabs.items.size()!=55 || w->layer!=Panel::settings || host->data.settings.transparency!=72)
            finish(63);
        else log<<"replay frames="<<filmFrame<<" submenu frame="<<reel->childFrame<<" scale=2"<<std::endl;
    },1200000);
}
bool Lab::recordFrame(){
    if(!reel || filmFrame<0 || w->privateMode || !loaded(*w,L"https://one.glass.test/sky.html")){
        finish(64);return false;
    }
    auto& video=*reel;
    int i=filmFrame;
    constexpr int frames=1200;
    struct Key {int frame;float x,y;};
    static constexpr Key trace[]{
        {0,403,619},{22,459,647},{60,459,647},{72,448,638},
        {96,388,578},{111,349,518},{126,324,440},{144,328,294},
        {162,385,216},{180,439,150},{202,460,85},{217,446,84},
        {240,402,245},{258,367,358},{277,354,517},{293,300,582},
        {309,272,593},{325,267,447},{343,287,278},{362,335,176},
        {379,383,280},{396,422,503},{408,420,523},{424,397,442},
        {482,397,442},{496,376,474},{509,329,550},{525,308,564},
        {545,296,393},{564,352,233},{585,438,153},{604,446,143},
        {624,385,484},{639,363,499},{657,340,553},{670,335,520},
        {687,336,222},{709,374,394},{733,374,394},{761,387,368}
    };
    float x=trace[0].x,y=trace[0].y;
    for(size_t j=1;j<std::size(trace);j++){
        auto a=trace[j-1],b=trace[j];
        if(i>b.frame)continue;
        float t=std::clamp(float(i-a.frame)/(b.frame-a.frame),0.f,1.f);
        t=t*t*(3-2*t);
        x=a.x+(b.x-a.x)*t;y=a.y+(b.y-a.y)*t;break;
    }
    POINT pos{};ClientToScreen(w->h,&pos);
    auto point=POINT{pos.x+LONG(std::lround(2*x)),pos.y+LONG(std::lround(2*y))};
    if(i==25){
        startPress(w->dock,ShowTabs);
        // The recording advances the same timer at the 480 ms boundary.
        KillTimer(w->dock.h,Floating::HoldTimer);
    }
    if(i==54)SendMessage(w->dock.h,WM_TIMER,Floating::HoldTimer,0);
    if(i>54 && i<688){
        if(!w->panel.tracking || GetCapture()!=w->panel.h){
            log<<"capture lost at "<<i<<std::endl;finish(65);return false;
        }
        sendPoint(w->panel.h,WM_MOUSEMOVE,point);
    }
    if(i==688){sendPoint(w->panel.h,WM_LBUTTONUP,point);}
    if(w->layer==Panel::groups && !video.childFrame){
        video.childFrame=i;log<<"submenu at "<<i<<std::endl;
    }
    if(i==714){
        startPress(w->panel,PanelBack);
    }
    if(i==725){toRow(*w,PanelBack,WM_LBUTTONUP);}
    if(i==760){
        if(w->layer!=Panel::tabs){finish(68);return false;}
        w->key(VK_ESCAPE,false,false,false,w->panel.h,true);
    }
    if(i==795)w->key(VK_OEM_COMMA,true,false,false,w->h,true);
    if(i>=832){
        if(w->layer!=Panel::settings || !w->lenses.contains(RestoreSetting)){finish(69);return false;}
        auto& menu=w->panel;
        auto& sheet=w->sheet;
        auto onTrack=[&](FRect box,float p){
            auto r=w->form.map(box);
            return POINT{menu.bounds.left+LONG(std::lround((midX(r)+p*width(r))*menu.scale)),
                         menu.bounds.top+LONG(std::lround(midY(r)*menu.scale))};
        };
        auto row=std::find_if(sheet.rows.begin(),sheet.rows.end(),[](auto& r){return r.command==RestoreSetting;});
        if(row==sheet.rows.end()){finish(70);return false;}
        auto track=sheet.sliderTrack();
        auto toggle=sheet.switchTrack(*row);
        auto ease=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);};
        auto blendPt=[&](POINT a,POINT b,int start,int span){
            float v=ease(float(i-start)/span);
            return POINT{a.x+LONG(std::lround((b.x-a.x)*v)),a.y+LONG(std::lround((b.y-a.y)*v))};
        };
        POINT initial=onTrack(track,.44f*controls::Rail);
        POINT low=onTrack(track,-.68f*controls::Rail),high=onTrack(track,.91f*controls::Rail);
        POINT knob=onTrack(toggle,0);
        point=blendPt(point,initial,832,27);
        if(i>=859)point=blendPt(initial,low,872,41);
        if(i>=913)point=blendPt(low,high,921,40);
        if(i>=961)point=blendPt(high,initial,970,22);
        if(i==862)sendPoint(menu.controls.at(Transparency),WM_LBUTTONDOWN,point);
        if(i>=863 && i<1001)sendPoint(menu.h,WM_MOUSEMOVE,point);
        if(i==1001)sendPoint(menu.h,WM_LBUTTONUP,point);
        if(i>=1002)point=blendPt(initial,knob,1005,32);
        if(i==1041 || i==1113)sendPoint(menu.controls.at(RestoreSetting),WM_LBUTTONDOWN,point);
        if(i==1049)sendPoint(menu.h,WM_LBUTTONUP,point);
        if(i>=1114){
            float direction=w->lenses.at(RestoreSetting).initial?-1.f:1.f;
            point=blendPt(knob,onTrack(toggle,direction*.392f),1123,28);
            if(i<1157)sendPoint(menu.h,WM_MOUSEMOVE,point);
            if(i==1157)sendPoint(menu.h,WM_LBUTTONUP,point);
        }
        video.sliderMoved|=host->data.settings.transparency<24 && w->activeLens==Transparency;
        video.switchMoved|=w->lenses.at(RestoreSetting).pose().lift>.7f;
    }
    auto& output=video.frame;
    video.page.blit(output.dc,0,0,output.w,output.h,0,0);
    // Each stationary backdrop uses the same captured WebView pixels.
    // Recompute only when its bounds or layer stack change.
    static std::array<BlurTile,4> blur;
    size_t index=0;
    auto stack=[&](Floating& layer){
        if(!layer.visible || !layer.canvas.pixels || !layer.opacity)return;
        auto& c=layer.canvas;
        int left=layer.bounds.left-pos.x,top=layer.bounds.top-pos.y;
        if(layer.glass && w->colors.mode==Material::glass)
            soften(output,layer,left,top,index<blur.size()?&blur[index++]:nullptr);
        AlphaBlend(output.dc,left,top,c.w,c.h,c.dc,0,0,c.w,c.h,{AC_SRC_OVER,0,layer.opacity,AC_SRC_ALPHA});
    };
    stack(w->dock);
    for(auto& parent:w->parents)stack(parent->surface);
    stack(w->panel);
    int cx=point.x-pos.x,cy=point.y-pos.y;
    static HICON arrow=(HICON)LoadImage(nullptr,IDC_ARROW,IMAGE_CURSOR,48,48,LR_SHARED);
    DrawIconEx(output.dc,cx-3,cy-3,arrow,48,48,0,nullptr,DI_NORMAL);
    GdiFlush();
    if(i==0 || i==90 || i==110 || i==183 || i==273 || i==445 || i==471 || i==512 || i==592 || i==697 || i==754 || i==855 || i==909 || i==959 || i==1056 || i==1141 || i==1198){
        log<<"frame "<<i<<" layer="<<int(w->layer)<<" selection="<<w->contact.target<<std::endl;
        if(!save(output,home/L"screens"/(std::to_wstring(i)+L".png"))){finish(66);return false;}
    }
    DWORD wrote=0,bytes=output.w*output.h*4;
    if(!WriteFile(GetStdHandle(STD_OUTPUT_HANDLE),output.pixels,bytes,&wrote,nullptr) || wrote!=bytes){
        finish(67);return false;
    }
    filmFrame++;host->wake();
    return filmFrame==frames;
}
