// Drives the production model and the real D2D drawing passes with deterministic
// pointer traces. This is a material test, not a capture of an iPhone or DWM.
int menus(bool film){
    if(film)_setmode(_fileno(stdout),_O_BINARY);
    Canvas dock,popup,output;
    Settings cfg;cfg.theme=Theme::light;
    if(!film)cfg.transparency=50;
    auto palette=Palette::get(cfg);
    DockState s;
    s.secure=s.canBack=true;
    s.text=L"tapi.blook.app";
    Motion touch;
    SheetMotion fluid;
    Sheet rows;fillTabMenu(rows,50,false,true,false);
    float k=film?2.f:3.f;
    if(!dock.begin((int)(349*k),(int)(72*k),k,true))return 5;
    rows.layout(dock,512);
    if(!dock.end() || rows.w!=251 || std::abs(rows.h-497)>2)return 6;
    int w=film?864:1179,h=film?1260:1890;
    float dockX=(w/k-349)*.5f,dockY=h/k-89;
    float left=dockX+349-4-rows.w-Sheet::border;
    float top=dockY+3-rows.h-Sheet::border;
    Pt source{dockX+313-left,dockY+36-top};
    auto blend=[&](Canvas& c,float x,float y,float a){
        return AlphaBlend(output.dc,std::lround(x*k),std::lround(y*k),c.w,c.h,c.dc,0,0,c.w,c.h,
            {AC_SRC_OVER,0,(BYTE)std::lround(a*255),AC_SRC_ALPHA})!=FALSE;
    };
    const auto smooth=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3-2*v);};
    for(int i=0;i<(film?450:1);++i){
        float time=i/60.f;
        s.pressed=((i>=14 && i<43) || (i>=213 && i<222) || (i>=233 && i<240))?ShowTabs:0;
        float v=smooth((i-15)/22.f);
        touch.step(s.pressed,i<100?1:unsigned(i/25+1),8*v,-16*v,false,false,1.f/60.f,false);
        s.grabX=312;s.grabY=33;
        s.pulled=touch.piece;s.lift=touch.touch.x;s.pullX=touch.x.x;s.pullY=touch.y.x;
        if(!film || i==43 || i==222 || i==240 || i==281)fluid.show(ShowTabs,!film);
        if(i==186 || i==229 || i==271 || i==416)fluid.hide(false);
        rows.pressed=0;
        float x=148,y=407+Sheet::border;
        if((i>=80 && i<170) || (i>=300 && i<401)){
            if(i<170){
                y=103+Sheet::border+223*smooth((i-81)/26.f);
                if(i>=111 && i<157){
                    rows.pressed=MoveGroup;
                    x+=102*smooth((i-111)/26.f);y-=32*std::sin((i-111)*.097f);
                }
            }else{
                y=404+Sheet::border+60*smooth((i-300)/14.f);
                if(i>319 && i<=384){
                    rows.pressed=NewTab;
                    x+=118*smooth((i-324)/28.f)-180*smooth((i-349)/23.f);
                    y+=52*smooth((i-317)/20.f)-71*smooth((i-360)/17.f);
                }
            }
            fluid.point(x,y,rows.pressed,i<200?42:99);
        }
        fluid.step(1.f/60.f,rows.pressed,x,y,0,!film);
        auto g=sheetGeometry(fluid,rows.area,source,true);
        if(fluid.visible && g.junction>0){
            float weight=std::max(0.f,1.f-1.6f*g.junction);
            s.lift*=weight;s.pullX*=weight;s.pullY*=weight;
        }
        if(!dock.begin((int)(349*k),(int)(72*k),k,true))return 7;
        drawDock(dock,palette,s);
        if(!dock.end())return 8;
        refractControl(dock,s,palette.mode);
        if(fluid.visible && g.junction>0)healDock(dock,s,g.junction,ShowTabs,palette,false);
        if(!output.begin(w,h,k))return 9;
        auto shade=smooth((time-3.30f)/.8f);
        output.rt->Clear(D2D1::ColorF(mix(0xffffff,0x141416,shade)));
        if(!output.end() || !blend(dock,dockX,dockY,1))return 10;
        if(fluid.visible){
            if(!popup.begin((int)((rows.w+52)*k),(int)((rows.h+52)*k),k,true))return 11;
            rows.draw(popup,palette,false,&g);
            if(!popup.end())return 12;
            refractSheet(popup,fluid,g,palette,false);
            if(!blend(popup,left,top,g.alpha))return 13;
        }
        BITMAP bitmap{};GdiFlush();GetObject(output.buffer,sizeof(bitmap),&bitmap);
        if(!film){
            if(!save(output,fs::path("renders")/"5561.png"))return 14;
            std::cout<<"Tab menu "<<rows.w<<" x "<<rows.h<<", 7 actions, 3x scale\n";
        }else{
            if(i==44 || i==46 || i==49 || i==78 || i==139 || i==232 || i==352)
                if(!save(output,fs::path("renders")/("menu"+std::to_string(i)+".png")))return 15;
            if(std::fwrite(bitmap.bmBits,4,(size_t)w*h,stdout)!=(size_t)w*h)return 16;
        }
    }
    return 0;
}
