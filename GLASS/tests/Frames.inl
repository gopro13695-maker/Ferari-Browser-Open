// Deliberately separate host tick cadence from physical scan-out. This lab
// has no ETW or screen capture privileges. Its test window is off screen.
struct TimingRun {
    std::ofstream csv;
    HWND texture{};
    std::chrono::steady_clock::time_point previous{};
    int index=0,modeIndex=0;
};
static LRESULT CALLBACK textureWindow(HWND h,UINT m,WPARAM wp,LPARAM lp){
    if(m==WM_ERASEBKGND)return 1;
    if(m==WM_PAINT){
        PAINTSTRUCT ps{};
        auto dc=BeginPaint(h,&ps);
        int phase=(int)GetWindowLongPtr(h,GWLP_USERDATA);
        RECT bounds{};GetClientRect(h,&bounds);
        for(int x=-64+phase;x<bounds.right;x+=32){
            RECT r{x,0,x+32,bounds.bottom};
            SetDCBrushColor(dc,((x-phase)/32)%2?RGB(241,245,248):RGB(14,32,55));
            FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));
        }
        EndPaint(h,&ps);return 0;
    }
    return DefWindowProc(h,m,wp,lp);
}
void Lab::frameBench(){
    using namespace std::chrono;
    auto run=std::make_shared<TimingRun>();
    run->csv.open(home/L"frames.csv");
    run->csv<<"mode,cycle,frame,segment,interval_ms,render_ms,driver_ms,working_set_bytes,private_bytes\n";
    sizeView(960,720,1,true);
    go(L"/a");
    next("controlled HTML ready",[this]{return at(L"/a");},[this,run]{
        WNDCLASS cls{};cls.hInstance=host->instance;cls.lpszClassName=L"Glass.Lab.Texture";cls.lpfnWndProc=textureWindow;
        RegisterClass(&cls);
        run->texture=CreateWindow(cls.lpszClassName,L"",WS_CHILD|WS_VISIBLE,0,585,960,135,w->h,nullptr,host->instance,nullptr);
        if(!run->texture)finish(32);
    });
    for(auto modeValue:{Material::opaque,Material::tint,Material::glass}){
        next("prepare material",[]{return true;},[this,run,modeValue]{
            host->data.settings.material=modeValue;
            w->refreshTheme();w->draw();
            log<<"requested="<<int(modeValue)<<" effective="<<int(w->colors.mode)<<" dpi="<<w->dpi
               <<" animation="<<w->animation<<" size="<<w->client.right<<'x'<<w->client.bottom<<std::endl;
            if(w->colors.mode!=modeValue || !w->animation || (modeValue==Material::glass && !w->dock.glass))finish(33);
            run->index=0;run->previous={};host->wake();
        });
        next("30 host interaction cycles plus one warmup",[this,run,modeValue]{
            auto begin=steady_clock::now(),tick=w->frameAt;
            if(run->previous==tick)return false;
            host->wake();
            constexpr int perCycle=108;
            auto n=run->index++,i=n%perCycle,round=n/perCycle-1;
            double interval=duration<double,std::milli>(tick-run->previous).count();
            double render=duration<double,std::milli>(begin-tick).count();
            run->previous=tick;
            SetWindowLongPtr(run->texture,GWLP_USERDATA,(i*3)%64);
            RedrawWindow(run->texture,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
            if(i==0){w->holdExpandedUntil=0;script(*w,L"window.scrollTo(0,800)");}
            if(i==3 || i==10 || i==17 || i==101)w->observeScroll();
            if(i==22)w->key('L',true,false,false,w->h,true);
            if(i==42)w->dismissEdit(false);
            if(i==53)w->action(Menu);
            if(i==77){
                auto& panel=w->panel;
                auto row=std::find_if(panel.buttons.begin(),panel.buttons.end(),[](auto& b){return b.id==SettingsPanel;});
                if(row==panel.buttons.end()){finish(34);return true;}
                panel.pointer=panel.dragStart={panel.bounds.left+LONG(midX(row->rect)),panel.bounds.top+LONG(midY(row->rect))};
                panel.pressedAt=GetTickCount64();panel.pressed=SettingsPanel;panel.changed();
            }
            if(i>=78 && i<=89){
                w->panel.pointer.x=w->panel.dragStart.x+LONG(std::sin(.25f*(i-78))*50);
                w->panel.pointer.y=w->panel.dragStart.y+LONG(std::sin(.5f*(i-78))*14);
                w->panel.dragged();
            }
            if(i==90){w->panel.pressed=0;w->panel.changed();}
            if(i==94){w->hide(false);script(*w,L"window.scrollTo(0,0)");}
            if(round>=0){
                PROCESS_MEMORY_COUNTERS_EX mem{};mem.cb=sizeof(mem);
                if(i==107)GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&mem),sizeof(mem));
                auto label=i<22?"scroll":i<53?"address":i<77?"menu":i<94?"drag":"dismiss";
                double driver=duration<double,std::milli>(steady_clock::now()-begin).count();
                run->csv<<int(modeValue)<<','<<round<<','<<i<<','<<label<<','<<interval<<','<<render<<','
                    <<driver<<','<<mem.WorkingSetSize<<','<<mem.PrivateUsage<<'\n';
            }
            return run->index>=perCycle*31;
        },{},108000);
    }
    next("host timing file",[]{return true;},[run]{
        run->csv.close();DestroyWindow(run->texture);
    });
}
