static const wchar_t* glyphNames[]={
    L"none",L"logo",L"back",L"forward",L"reload",L"close",L"search",L"add",L"minus",
    L"panel",L"more",L"star",L"marked",L"globe",L"history",L"file",L"download",L"gear",
    L"theme",L"glass",L"opaque",L"palette",L"folder",L"tabs",L"arrow",L"lock",L"warn",
    L"privateMode",L"secure",L"check",L"up",L"down",L"print",L"full",L"clear",L"cancel",
    L"mute",L"audio",L"pause",L"play",L"restore",L"link",L"moveLeft",L"moveRight",
    L"expand",L"permission",L"copy",L"pin",L"pageMenu",L"microphone",L"hand",L"phone",
    L"group",L"newTab",L"privateTab",L"dismiss",L"person",L"key",L"contrast",L"picture",
    L"send",L"stop",L"eye",L"eyeSlash",L"compose",L"chevronBack",L"bolt",L"multitask"
};
static_assert(std::size(glyphNames)==static_cast<size_t>(Icon::count));
static bool glyphSheet(){
    // Native contact sheet: actual D2D rendering, not browser-embedded SVG.
    const bool installed=localSymbolCount()!=0;
    constexpr unsigned cols=8,cellW=134,cellH=84;
    const unsigned count=static_cast<unsigned>(Icon::count)-2;
    unsigned rows=(count+cols-1)/cols;
    for(bool dark:{false,true}){
        Settings cfg;cfg.theme=dark?Theme::dark:Theme::light;
        auto palette=Palette::get(cfg);
        Canvas c;
        if(!c.begin(cols*cellW+32,rows*cellH+146,1))return false;
        c.rt->Clear(D2D1::ColorF(palette.paper));
        c.text(L"Ferari  /  Shared native symbol family",box(16,12,cols*cellW,34),21,palette.ink,650);
        c.text(installed?L"20 DIP  ·  32 DIP    |    Verified installed font, local-only prototype":L"20 DIP  ·  32 DIP    |    MIT Tabler vector geometry",box(16,46,cols*cellW,24),14,palette.muted);
        for(unsigned n=0;n<count;++n){
            unsigned id=n+2;
            auto x=16.f+(n%cols)*cellW,y=82.f+(n/cols)*cellH;
            c.symbol(static_cast<Icon>(id),x+cellW*.33f,y+27,palette.glassIcon(),20);
            c.symbol(static_cast<Icon>(id),x+cellW*.67f,y+27,palette.glassIcon(),32);
            c.text(glyphNames[id],box(x,y+53,cellW,22),12,palette.muted,450,1);
        }
        auto y=95.f+rows*cellH;
        c.text(L"Compact dock",box(16,y,190,34),14,palette.muted,500);
        float x=205;
        for(auto icon:{Icon::back,Icon::tabs,Icon::pageMenu,Icon::search,Icon::reload,Icon::close,Icon::microphone}){
            c.circle(x,y+17,21,palette.wash,0,.30f);
            c.compactIcon(icon,x,y+17,1,palette.glassIcon());
            x+=61;
        }
        if(!c.end()||!save(c,fs::path("renders")/(installed?(dark?"local-symbols-dark.png":"local-symbols-light.png"):(dark?"symbols-dark.png":"symbols-light.png"))))return false;
    }
    return true;
}
static bool glyphCoverage(){
    // Original page menu: two full bars and a shorter third.
    for(bool compact:{false,true}){
        Canvas c;
        if(!c.begin(144,144,3,true))return false;
        if(compact)c.compactIcon(Icon::pageMenu,24,24,1,0xffffff);
        else c.symbol(Icon::pageMenu,24,24,0xffffff,24);
        if(!c.end())return false;
        GdiFlush();
        int bars=0,previous=0;std::vector<int> lengths;
        for(int y=0;y<144;++y){
            int line=0;
            for(int x=0;x<144;++x)if((c.pixels[y*144+x]>>24)>127)++line;
            if(line>15&&previous<=15){++bars;lengths.push_back(0);}
            if(line>15&&!lengths.empty())lengths.back()=std::max(lengths.back(),line);
            previous=line;
        }
        if(bars!=3||lengths[2]>=std::min(lengths[0],lengths[1])*.9f){std::cerr<<"Expected two full and one short menu bar, got "<<bars<<"\n";return false;}
    }
    unsigned tested=0;
    for(unsigned id=2;id<static_cast<unsigned>(Icon::count);++id){
        auto icon=static_cast<Icon>(id);
        for(float dpi:{1.f,1.5f,2.f})for(float size:{12.f,16.f,20.f,24.f}){
            auto side=(UINT)std::lround(44*dpi);
            Canvas c;
            if(!c.begin(side,side,dpi,true))return false;
            D2D1_MATRIX_3X2_F before{},after{};c.rt->GetTransform(&before);
            c.symbol(icon,22,22,brandCoral,size);
            c.rt->GetTransform(&after);
            if(std::memcmp(&before,&after,sizeof(before))!=0)return false;
            if(!c.end())return false;
            GdiFlush();
            unsigned count=0,xmin=side,ymin=side,xmax=0,ymax=0;
            for(unsigned y=0;y<side;++y)for(unsigned x=0;x<side;++x){
                if((c.pixels[y*side+x]>>24)<64)continue;
                ++count;xmin=std::min(xmin,x);xmax=std::max(xmax,x);
                ymin=std::min(ymin,y);ymax=std::max(ymax,y);
            }
            if(count<6||count>side*side/2||xmin<2||ymin<2||xmax>=side-2||ymax>=side-2||
               std::abs((xmin+xmax)*.5f-side*.5f)>3.7f*dpi||
               std::abs((ymin+ymax)*.5f-side*.5f)>3.7f*dpi){
                std::wcerr<<L"Glyph "<<glyphNames[id]<<L" failed at "<<size<<L" DIP / "<<dpi
                    <<L" dpi factor: "<<count<<L" pixels bounds "<<xmin<<L","<<ymin<<L"–"<<xmax<<L","<<ymax<<L"\n";
                return false;
            }
            ++tested;
        }
    }
    // All seven dock symbols share geometry and preserve caller opacity
    // through the continuous control-morph scale range.
    for(auto icon:{Icon::back,Icon::tabs,Icon::pageMenu,Icon::search,Icon::reload,Icon::close,Icon::microphone}){
        for(float dpi:{1.f,1.5f,2.f})for(float k:{.66f,1.f,1.25f}){
            Canvas c;
            auto side=(UINT)std::lround(52*dpi);
            auto inkSum=[&](float opacity)->double{
                if(!c.begin(side,side,dpi,true))return -1;
                c.compactIcon(icon,26,26,k,brandCoral,opacity);
                if(!c.end())return -1;
                GdiFlush();double sum=0;
                for(unsigned n=0;n<side*side;++n)sum+=c.pixels[n]>>24;
                return sum;
            };
            auto solid=inkSum(1.f),fade=inkSum(.42f),clear=inkSum(0.f);
            if(solid<=1000||fade/solid<.39||fade/solid>.45||clear!=0){
                std::wcerr<<L"Compact glyph opacity failed: "<<glyphNames[(unsigned)icon]<<L" "<<solid<<L" "<<fade<<L" "<<clear<<L"\n";
                return false;
            }
            ++tested;
        }
    }
    std::cout<<"PASS "<<tested<<" shared symbol/compact geometry cases across three DPI scales\n";
    return true;
}
