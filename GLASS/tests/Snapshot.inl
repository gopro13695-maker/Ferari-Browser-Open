#include "Save.inl"
// Capture only this lab's controllers, owned controls and GLASS bitmaps.
// Reproduce a frosted underlay for offscreen comparisons. DWM's real host
// backdrop cannot be read back from a layered window in isolation.
static bool documentBitmap(IStream* data,Canvas& out){
    if(!data)return false;
    data->Seek({},STREAM_SEEK_SET,nullptr);
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICBitmapDecoder> file;
    ComPtr<IWICBitmapFrameDecode> raw;
    ComPtr<IWICFormatConverter> convert;
    ComPtr<IWICBitmapScaler> scaled;
    BITMAP bm{};GdiFlush();GetObject(out.buffer,sizeof(bm),&bm);
    return bm.bmBits && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&f))) &&
        SUCCEEDED(f->CreateDecoderFromStream(data,nullptr,WICDecodeMetadataCacheOnDemand,&file)) &&
        SUCCEEDED(file->GetFrame(0,&raw)) && SUCCEEDED(f->CreateBitmapScaler(&scaled)) &&
        SUCCEEDED(scaled->Initialize(raw.Get(),out.w,out.h,WICBitmapInterpolationModeLinear)) &&
        SUCCEEDED(f->CreateFormatConverter(&convert)) &&
        SUCCEEDED(convert->Initialize(scaled.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) &&
        SUCCEEDED(convert->CopyPixels(nullptr,4*out.w,4*out.w*out.h,(BYTE*)bm.bmBits));
}
struct BlurTile {
    RECT bounds{};std::vector<unsigned> pixels;
};
static void soften(Canvas& back,const Floating& front,int left,int top,BlurTile* cached=nullptr) {
    BITMAP b{},f{};GdiFlush();
    if(!GetObject(back.buffer,sizeof(b),&b) || !GetObject(front.canvas.buffer,sizeof(f),&f))return;
    int pad=(int)std::lround(40*front.scale),n=(int)std::lround(15*front.scale);
    int l=std::max(0,left-pad),r=std::min(b.bmWidth,LONG(left+f.bmWidth+pad));
    int t=std::max(0,top-pad),end=std::min(b.bmHeight,LONG(top+f.bmHeight+pad));
    int w=r-l,h=end-t;
    if(w<2 || h<2)return;
    std::vector<unsigned> local;
    auto& a=cached?cached->pixels:local;
    auto buf=(unsigned*)b.bmBits;
    RECT zone{l,t,r,end};
    auto apply=[&]{
        for(int j=std::max(0,-top);j<std::min(f.bmHeight,b.bmHeight-top);j++){
            auto row=(unsigned*)f.bmBits+j*f.bmWidth;
            auto dest=buf+(j+top)*b.bmWidth;
            auto src=a.data()+(j+top-t)*w;
            for(int i=std::max(0,-left);i<std::min(f.bmWidth,b.bmWidth-left);i++)
                if((row[i]>>24)>34)dest[i+left]=src[i+left-l];
        }
    };
    if(cached && EqualRect(&cached->bounds,&zone) && a.size()==size_t(w)*h){apply();return;}
    a.resize(size_t(w)*h);
    std::vector<unsigned> tmp(a.size());
    if(cached)cached->bounds=zone;
    for(int y=0;y<h;y++)std::copy_n(buf+(y+t)*b.bmWidth+l,w,a.data()+y*w);
    auto pass=[n](unsigned* src,unsigned* dst,int stride,int len) {
        int red=0,green=0,blue=0;
        auto update=[&](int i,int sign){
            auto p=src[stride*std::clamp(i,0,len-1)];
            blue+=(p&255)*sign;green+=((p>>8)&255)*sign;red+=((p>>16)&255)*sign;
        };
        for(int i=-n;i<=n;i++)update(i,1);
        int d=2*n+1;
        for(int i=0;i<len;i++){
            dst[i*stride]=0xff000000|((red/d)<<16)|((green/d)<<8)|(blue/d);
            update(i-n,-1);update(i+n+1,1);
        }
    };
    for(int iteration=0;iteration<3;iteration++){
        for(int j=0;j<h;j++)pass(a.data()+w*j,tmp.data()+w*j,1,w);
        for(int i=0;i<w;i++)pass(tmp.data()+i,a.data()+i,w,h);
    }
    apply();
}
void Lab::sizeView(int cx,int cy,float factor,bool dark,float text,bool contrast) {
    auto& settings=host->data.settings;
    settings.theme=dark?Theme::dark:Theme::light;
    w->refreshTheme();
    RECT r{0,0,(LONG)std::lround(cx*factor),(LONG)std::lround(cy*factor)};
    AdjustWindowRectExForDpi(&r,WS_OVERLAPPEDWINDOW,FALSE,0,GetDpiForWindow(w->h));
    SetWindowPos(w->h,nullptr,-24000,-800,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_NOZORDER);
    w->dpi=factor;w->textFactor=text;
    if(contrast)w->colors={0,0,0xffffff,0xffffff,0xfffc64,0xffffff,0,0xffffff,0,true,true,Material::opaque};
    w->layout();
    if(auto c=w->current();c && c->page.controller){
        auto v=query<ICoreWebView2Controller3>(c->page.controller.Get());
        if(v){v->put_ShouldDetectMonitorScaleChanges(FALSE);v->put_RasterizationScale(factor);}
    }
    w->draw();
}
void Lab::fetchPhoto(){
    hasPhoto=false;photo.Reset();
    if(!w->web() || w->privateMode || FAILED(CreateStreamOnHGlobal(nullptr,TRUE,&photo)) ||
       FAILED(w->web()->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG,photo.Get(),
        Callback<ICoreWebView2CapturePreviewCompletedHandler>([this](HRESULT h){
            if(FAILED(h))finish(52);else hasPhoto=true;return S_OK;
        }).Get())))finish(51);
}
void Lab::snapshot(const Str& name,bool includePage){
    if(w->privateMode || w->profile->transient || !w->h){finish(53);return;}
    w->draw();
    Canvas c;
    if(!c.begin(w->client.right,w->client.bottom,w->dpi) || !c.end()){finish(54);return;}
    if(includePage){
        if(mode==L"helly"&&UINT(w->content.right)<c.w){
            Canvas page;
            if(!page.begin(w->content.right,w->client.bottom,w->dpi)||!page.end()||
               !documentBitmap(photo.Get(),page)){finish(55);return;}
            page.blit(c.dc,0,0,page.w,page.h,0,0);
        }else if(!documentBitmap(photo.Get(),c)){finish(55);return;}
    }else w->paint(c.dc);
    POINT clientOrigin{};ClientToScreen(w->h,&clientOrigin);
    auto position=[&](HWND element,auto callback) {
        if(!IsWindowVisible(element))return;
        POINT xy{};ClientToScreen(element,&xy);
        auto saved=SaveDC(c.dc);SetViewportOrgEx(c.dc,xy.x-clientOrigin.x,xy.y-clientOrigin.y,nullptr);
        RECT rect{};GetClientRect(element,&rect);
        callback(rect);
        RestoreDC(c.dc,saved);
    };
    auto ownerDraw=[&](HWND element){
        position(element,[&](RECT r){
            DRAWITEMSTRUCT d{ODT_BUTTON,(UINT)GetDlgCtrlID(element),0,ODA_DRAWENTIRE,0,element,c.dc,r,0};
            SendMessage(w->h,WM_DRAWITEM,d.CtlID,(LPARAM)&d);
        });
    };
    if(!includePage){
        for(auto& item:w->tiles)ownerDraw(item.control);
        ownerDraw(w->homeAction);ownerDraw(w->homeSettings);
    }
    auto layer=[&](Floating& layer){
        if(!layer.visible || !layer.canvas.buffer)return;
        auto x=layer.bounds.left-clientOrigin.x,y=layer.bounds.top-clientOrigin.y;
        auto& surface=layer.canvas;
        if(layer.glass && w->colors.mode==Material::glass)soften(c,layer,x,y);
        AlphaBlend(c.dc,x,y,surface.w,surface.h,surface.dc,0,0,surface.w,surface.h,{AC_SRC_OVER,0,layer.opacity,AC_SRC_ALPHA});
    };
    auto field=[&](Editor& e){
        if(!e.visible())return;
        e.renderInk();
        if(e.glyphs.dc)AlphaBlend(c.dc,e.placed.left-clientOrigin.x,e.placed.top-clientOrigin.y,
            e.glyphs.w,e.glyphs.h,e.glyphs.dc,0,0,e.glyphs.w,e.glyphs.h,{AC_SRC_OVER,0,e.alpha,AC_SRC_ALPHA});
    };
    layer(w->dock);field(w->address);
    for(auto& parent:w->parents)layer(parent->surface);
    layer(w->panel);field(w->filter);
    if(mode==L"helly"){
        layer(w->helly.launcher);
        auto& h=w->helly;
        layer(h.frame);
        // Composite the native popup at its real region and window opacity.
        Canvas backdrop;
        const bool paneVisible=IsWindowVisible(h.h)&&h.frame.visible;
        int saved=0;
        if(paneVisible){
            if(!backdrop.begin(c.w,c.h,w->dpi)||!backdrop.end()){finish(54);return;}
            c.blit(backdrop.dc,0,0,c.w,c.h,0,0);
            POINT pos{};ClientToScreen(h.h,&pos);
            auto clip=CreateRectRgn(0,0,0,0);saved=SaveDC(c.dc);
            if(GetWindowRgn(h.h,clip)!=ERROR){
                OffsetRgn(clip,pos.x-clientOrigin.x,pos.y-clientOrigin.y);SelectClipRgn(c.dc,clip);
            }
            DeleteObject(clip);
        }
        position(w->helly.h,[&](RECT){w->helly.paint(c.dc);});
        for(auto [id,control]:w->helly.buttons)position(control,[&](RECT r){
            const UINT flags=(IsWindowEnabled(control)?0u:ODS_DISABLED)|(GetFocus()==control?ODS_FOCUS:0u);
            DRAWITEMSTRUCT d{ODT_BUTTON,(UINT)id,0,ODA_DRAWENTIRE,flags,control,c.dc,r,0};
            SendMessage(w->helly.h,WM_DRAWITEM,d.CtlID,(LPARAM)&d);
        });
        for(auto hellyField:{w->helly.endpoint,w->helly.model,w->helly.fallback,w->helly.secret,w->helly.googleOwner})
            position(hellyField,[&](RECT){SendMessage(hellyField,WM_PRINTCLIENT,(WPARAM)c.dc,PRF_CLIENT|PRF_ERASEBKGND);});
        if(paneVisible){
            AlphaBlend(c.dc,0,0,c.w,c.h,backdrop.dc,0,0,c.w,c.h,{AC_SRC_OVER,0,BYTE(255-h.paneAlpha),0});
            RestoreDC(c.dc,saved);
        }
        layer(w->helly.glassHeader);
        layer(w->helly.glassFooter);
        field(w->helly.inputGlass);
    }
    if(!save(c,home/L"screens"/(name+L".png")))finish(56);
    log<<"frame "<<utf8(name)<<" "<<c.w<<"x"<<c.h<<" "<<w->dpi<<"x text "<<w->textFactor<<std::endl;
}
void Lab::render(){
    fs::create_directories(home/L"screens");
    for(bool dark:{true,false})for(float factor:{1.f,1.5f}){
        Str name=(dark?L"dark":Str(L"light"))+(factor==1?L"-100":L"-150");
        auto set=[this,factor,dark]{sizeView(factor==1?1440:960,factor==1?900:720,factor,dark);};
        next("start "+utf8(name),[]{return true;},[this,name,set]{
            if(!tab()->url.empty())w->add();
            set();snapshot(name+L"-start");
            w->navigate(tab()->id,L"https://www.wikipedia.org/");
        });
        next("HTTPS document",[this]{return loaded(*w,L"https://www.wikipedia.org/");},set,35000);
        delay(530,[this]{fetchPhoto();});
        next("HTTPS pixels",[this]{return hasPhoto;},[this,name]{
            snapshot(name+L"-site",true);w->key('L',true,false,false,w->h,true);
        });
        delay(420,[this,name]{snapshot(name+L"-address",true);w->dismissEdit(false);w->action(Menu);});
        delay(480,[this,name]{snapshot(name+L"-page-menu",true);w->action(ShowTabs,true);});
        delay(480,[this,name]{snapshot(name+L"-tabs-menu",true);w->hide(false);});
        delay(420,[this]{w->action(ShowTabs);});
        delay(540,[this,name]{snapshot(name+L"-overview",true);w->hide(false);});
        delay(420,[this]{w->navigate(tab()->id,tls+L"/invalid");});
        next("certificate rejected",[this]{return tab()->failed && !tab()->loading;},[this,name]{snapshot(name+L"-blocked");});
    }
    next("minimum and enlarged text",[]{return true;},[this]{
        w->add();
        for(float dpi:{1.f,1.5f,2.f}){
            auto suffix=std::to_wstring((int)(dpi*100));
            sizeView(640,480,dpi,true);snapshot(L"minimum-"+suffix);
            sizeView(640,480,dpi,true,2);snapshot(L"large-text-"+suffix);
        }
        sizeView(960,720,1.f,true,1,true);snapshot(L"contrast");
    });
}
