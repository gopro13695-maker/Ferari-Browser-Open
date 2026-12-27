// Isolate host render, warp and upload cost. This is CPU wall time to the
// UpdateLayeredWindow return, never a measurement of DWM presentation.
void Lab::dragBench(){
    using namespace std::chrono;
    auto output=std::make_shared<std::ofstream>(home/L"drag.csv");
    *output<<"scale,material,control,run,sample,host_ms\n";
    for(float scale:{1.f,1.5f,2.f}){
        for(int control:{int(Address),int(ShowTabs),int(SettingsPanel)}){
            next("prepare drag",[]{return true;},[this,scale,control]{
                w->hide(false);w->fluid={};w->physics={};w->panel.hide();w->dock.reset();
                w->animation=true;
                sizeView(960,720,scale,true);
                w->animation=true;
                w->draw();
                if(control==SettingsPanel){
                    w->show(Panel::page,PageButton);
                    w->fluid.height.reset(1);w->fluid.width.reset(1);
                    w->fluid.change.reset(1);w->draw();
                }
            });
            for(int i=-2;i<32;++i){
                next("settled",[]{return true;},[this,scale,i,control,output]{
                    auto& target=control==SettingsPanel?w->panel:w->dock;
                    auto b=std::find_if(target.buttons.begin(),target.buttons.end(),[&](auto& btn){return btn.id==control;});
                    if(b==target.buttons.end()){finish(31);return;}
                    auto x=midX(b->rect),y=midY(b->rect);
                    target.dragStart=target.pointer={target.bounds.left+LONG(x*scale),target.bounds.top+LONG(y*scale)};
                    target.pressed=control;target.pressedAt=GetTickCount64();
                    if(control==SettingsPanel)w->fluid.point(x,y,control,target.pressedAt);
                    for(int j=0;j<7;j++){
                        float phase=(i*7+j)*.31f;
                        float dx=std::sin(phase)*46,dy=std::cos(.7f*phase)*33;
                        target.pointer={target.dragStart.x+LONG(dx*scale),target.dragStart.y+LONG(dy*scale)};
                        auto begin=steady_clock::now();
                        if(control==SettingsPanel){
                            w->fluid.step(1/60.f,control,x+dx,y+dy,w->sheet.maxScroll,false);
                            w->preparePanel();w->drawPanel();
                        } else {
                            w->physics.step(control,target.pressedAt,dx,dy,false,false,1/60.f,false);
                            w->drawBar();
                        }
                        double ms=duration<double,std::milli>(steady_clock::now()-begin).count();
                        if(i>=0)*output<<scale<<','<<int(w->colors.mode)<<','<<control<<','<<i<<','<<j<<','<<ms<<'\n';
                    }
                    target.pressed=0;host->wake();
                });
            }
        }
    }
    next("native drag render and upload, 32 passes per surface at 3 scales",[]{return true;},[output]{output->close();});
}
