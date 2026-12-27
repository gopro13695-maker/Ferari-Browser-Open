#include "platform/Draw.h"
#include <cmath>
#include <shlobj.h>
namespace glass::ui {
namespace {
ComPtr<ID2D1Factory> drawing;
ComPtr<IDWriteFactory> writing;
ComPtr<IWICImagingFactory> wic;
const wchar_t* fontName=L"Segoe UI";
bool factory() {
    if(!drawing && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,drawing.GetAddressOf()))) return false;
    if(!writing) {
        if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
              reinterpret_cast<IUnknown**>(writing.GetAddressOf()))))return false;
        ComPtr<IDWriteFontCollection> fonts;
        BOOL ok{};UINT32 i{};
        if(SUCCEEDED(writing->GetSystemFontCollection(&fonts)))
            for(auto name:{L"SF Pro Display",L"SF Pro",L"SF Pro Text",L"Segoe UI Variable Text"})
                if(SUCCEEDED(fonts->FindFamilyName(name,&i,&ok)) && ok){fontName=name;break;}
    }
    return true;
}
DWORD setting(LPCWSTR path,LPCWSTR name,DWORD fallback) {
    DWORD v=0,bytes=sizeof(v);
    return RegGetValue(HKEY_CURRENT_USER,path,name,RRF_RT_REG_DWORD,nullptr,&v,&bytes)==ERROR_SUCCESS?v:fallback;
}
Color system(int i) {
    auto c=GetSysColor(i);
    return (GetRValue(c)<<16)|(GetGValue(c)<<8)|GetBValue(c);
}
}
const wchar_t* typeface(){factory();return fontName;}
bool motion(const Settings& settings) {
    BOOL enabled=FALSE;
    return !settings.noMotion && SystemParametersInfo(SPI_GETCLIENTAREAANIMATION,0,&enabled,0) && enabled;
}
float textScale() {
    return std::clamp(setting(L"Software\\Microsoft\\Accessibility",L"TextScaleFactor",100)/100.f,1.f,2.25f);
}
Color Palette::accentFill() const {
    return contrast?focus:(dark?accentCoral:0xd63c38);
}
Color Palette::accentInk() const {
    return contrast?focus:(dark?0xff8276:0xc53531);
}
Color Palette::onAccent() const {
    return contrast?system(COLOR_HIGHLIGHTTEXT):(dark?0x161618:0xffffff);
}
Color Palette::accentOnGlass() const {
    return contrast?focus:dark?0xff9489:accentInk();
}
Palette Palette::get(const Settings& settings,bool privateWindow) {
    constexpr auto path=L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
    bool dark=settings.theme==Theme::dark ||
        (settings.theme==Theme::system && !setting(path,L"AppsUseLightTheme",1));
    HIGHCONTRASTW hc{sizeof(hc)};
    if(SystemParametersInfo(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) && (hc.dwFlags&HCF_HIGHCONTRASTON)) {
        auto paper=system(COLOR_WINDOW),ink=system(COLOR_WINDOWTEXT);
        return {paper,paper,ink,ink,system(COLOR_HIGHLIGHT),ink,paper,ink,paper,
                GetGValue(GetSysColor(COLOR_WINDOW))<128,true,Material::opaque};
    }
    auto mode=setting(path,L"EnableTransparency",1)? settings.material:Material::opaque;
    Palette p=dark?Palette{0x161618,0x212124,0xf5f5f7,0xb4b4bb,0xff8276,0x48484a,0x2c2c2e,0xffa4ac,0x171719,true,false,mode}:
                   Palette{0xffffff,0xffffff,0x1d1d1f,0x66666b,0xc53531,0xd1d1d6,0xf2f2f7,0xa12238,0xf7f7f8,false,false,mode};
    p.base=dark?0x161618:0xf5f5f7;

    if(privateWindow)p.base=dark?0x141416:0xededf2;
    p.transparency=settings.transparency;
    return p;
}
Color mix(Color first,Color second,float f) {
    f=std::clamp(f,0.f,1.f);
    auto channel=[&](int shift){return (unsigned)std::lround((float)((first>>shift)&255)*(1-f)+
        (float)((second>>shift)&255)*f);};
    return (channel(16)<<16)|(channel(8)<<8)|channel(0);
}
RECT pixel(FRect r,float dpi) {
    return {std::lround(r.left*dpi),std::lround(r.top*dpi),std::lround(r.right*dpi),std::lround(r.bottom*dpi)};
}
bool Bitmap::load(IStream* stream,bool thumbnail) {
    if(!stream) return false;
    if(!wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))))return false;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;
    UINT x=0,y=0;
    stream->Seek({},STREAM_SEEK_SET,nullptr);
    if(FAILED(wic->CreateDecoderFromStream(stream,nullptr,WICDecodeMetadataCacheOnDemand,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&x,&y)) || !x || !y ||
       x>(thumbnail?12288u:512u) || y>(thumbnail?8192u:512u))return false;
    ComPtr<IWICBitmapScaler> scaled;
    if(thumbnail){
        float factor=std::min({1.f,420.f/x,298.f/y});
        x=std::max(1u,(UINT)std::lround(x*factor));y=std::max(1u,(UINT)std::lround(y*factor));
        if(FAILED(wic->CreateBitmapScaler(&scaled)) ||
           FAILED(scaled->Initialize(frame.Get(),x,y,WICBitmapInterpolationModeLinear)))return false;
    }
    IWICBitmapSource* input=frame.Get();
    if(scaled)input=scaled.Get();
    if(FAILED(wic->CreateFormatConverter(&convert)) || FAILED(convert->Initialize(input,GUID_WICPixelFormat32bppPBGRA,
       WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    std::vector<unsigned char> data(4*x*y);
    if(FAILED(convert->CopyPixels(nullptr,4*x,4*x*y,data.data()))) return false;
    bgra=std::move(data);w=x;h=y;return true;
}
Canvas::~Canvas(){release();}
void Canvas::release(){
    brush.Reset();rt.Reset();
    if(dc && old) SelectObject(dc,old);
    if(buffer) DeleteObject(buffer);
    if(dc) DeleteDC(dc);
    dc=nullptr;old=nullptr;buffer=nullptr;pixels=nullptr;w=h=0;
}
bool Canvas::begin(UINT a,UINT b,float factor,bool layered) {
    if(!a || !b || !factory())return false;
    if(!rt || a!=w || b!=h || scale!=factor || alpha!=layered) {
        release();
        w=a;h=b;scale=factor;alpha=layered;
        BITMAPINFO info{};
        info.bmiHeader={sizeof(BITMAPINFOHEADER),(LONG)w,-(LONG)h,1,32,BI_RGB};
        void* bits{};
        dc=CreateCompatibleDC(nullptr);
        buffer=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
        pixels=static_cast<unsigned*>(bits);
        if(!buffer || !dc)return false;
        old=SelectObject(dc,buffer);
        // A layered-window DIB needs CPU pixels for the optical pass. Keep the
        // small ink surface local and avoid a GPU pipeline stall per frame.
        // WebView2 content and DWM backdrop composition retain GPU acceleration.
        const auto props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,layered?D2D1_ALPHA_MODE_PREMULTIPLIED:D2D1_ALPHA_MODE_IGNORE),96*scale,96*scale);
        if(FAILED(drawing->CreateDCRenderTarget(&props,&rt)))return false;
        RECT r{0,0,(LONG)w,(LONG)h};
        if(FAILED(rt->BindDC(dc,&r)) || FAILED(rt->CreateSolidColorBrush(D2D1::ColorF(0u),&brush))){
            release();return false;
        }
        rt->SetDpi(96*scale,96*scale);
        rt->SetTextAntialiasMode(layered?D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE:D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
        if(!roundStroke)drawing->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND,
            D2D1_CAP_STYLE_ROUND,D2D1_CAP_STYLE_ROUND,D2D1_LINE_JOIN_ROUND),nullptr,0,&roundStroke);
    }
    inkOpacity=1;
    shadows.clear();
    rt->BeginDraw();rt->SetTransform(D2D1::Matrix3x2F::Identity());
    if(layered)rt->Clear(D2D1::ColorF(0u,0.f));
    return true;
}
bool Canvas::end() {
    if(!rt || FAILED(rt->EndDraw())){release();return false;}
    if(alpha && !shadows.empty())shade();
    return true;
}
void Canvas::blit(HDC target,int x,int y,int cx,int cy,int x0,int y0) const {
    if(dc)BitBlt(target,x,y,cx,cy,dc,x0,y0,SRCCOPY);
}
ID2D1SolidColorBrush* Canvas::ink(Color c,float opacity){
    brush->SetColor(D2D1::ColorF(c,opacity*inkOpacity));return brush.Get();
}
void Canvas::rect(FRect r,Color c,float radius,float a){
    if(radius)rt->FillRoundedRectangle({r,radius,radius},ink(c,a));else rt->FillRectangle(r,ink(c,a));
}
void Canvas::outline(FRect r,Color c,float radius,float size,float a){
    rt->DrawRoundedRectangle({r,radius,radius},ink(c,a),size);
}
void Canvas::circle(float x,float y,float radius, Color c,float stroke,float a) {
    if(stroke)rt->DrawEllipse({{x,y},radius,radius},ink(c,a),stroke);
    else rt->FillEllipse({{x,y},radius,radius},ink(c,a));
}
void Canvas::line(float x,float y,float xx,float yy,Color c,float weight,float a){
    rt->DrawLine({x,y},{xx,yy},ink(c,a),weight,roundStroke.Get());
}
void Canvas::gradient(FRect r,float rad,Pt a,Pt b,const std::vector<D2D1_GRADIENT_STOP>& stops,float stroke){
    ComPtr<ID2D1GradientStopCollection> collection;
    ComPtr<ID2D1LinearGradientBrush> g;
    if(FAILED(rt->CreateGradientStopCollection(stops.data(),(UINT32)stops.size(),&collection)) ||
       FAILED(rt->CreateLinearGradientBrush({a,b},collection.Get(),&g)))return;
    if(stroke)rt->DrawRoundedRectangle({r,rad,rad},g.Get(),stroke);
    else rt->FillRoundedRectangle({r,rad,rad},g.Get());
}
void Canvas::image(FRect r,const Bitmap& icon) {
    ComPtr<ID2D1Bitmap> bitmap;
    if(icon.w && SUCCEEDED(rt->CreateBitmap({icon.w,icon.h},icon.bgra.data(),icon.w*4,
            D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&bitmap)))
        rt->DrawBitmap(bitmap.Get(),r,inkOpacity);
}
void Canvas::thumbnail(FRect r,const Bitmap& image,float radius){
    if(!image.w || !image.h || width(r)<=1 || height(r)<=1)return;
    ComPtr<ID2D1Bitmap> bitmap;
    ComPtr<ID2D1RoundedRectangleGeometry> mask;
    ComPtr<ID2D1Layer> clip;
    if(FAILED(rt->CreateBitmap({image.w,image.h},image.bgra.data(),image.w*4,
       D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED)),&bitmap)) ||
       FAILED(drawing->CreateRoundedRectangleGeometry({r,radius,radius},&mask)) ||
       FAILED(rt->CreateLayer(&clip)))return;
    float k=std::max(width(r)/image.w,height(r)/image.h),span=width(r)/k;
    auto src=box((image.w-span)*.5f,0,span,height(r)/k);
    rt->PushLayer(D2D1::LayerParameters(r,mask.Get()),clip.Get());
    rt->DrawBitmap(bitmap.Get(),r,inkOpacity,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,src);
    rt->PopLayer();
}
float Canvas::text(const Str& s,FRect r,float size,Color c,int weight,int align,bool wrap,size_t emphasized,bool measure) {
    if(s.empty() || width(r)<1 || height(r)<1)return 0;
    int key=(int)std::lround(size*100)*1000+weight;
    if(formats.size()>96)formats.clear();
    auto& font=formats[key];
    if(!font && FAILED(writing->CreateTextFormat(fontName,nullptr,static_cast<DWRITE_FONT_WEIGHT>(weight),
        DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,size,L"ru-RU",&font)))return 0;
    ComPtr<IDWriteTextLayout> layout;
    if(FAILED(writing->CreateTextLayout(s.data(),(UINT32)s.size(),font.Get(),width(r),height(r),&layout)))return 0;
    layout->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
    layout->SetTextAlignment(align==1?DWRITE_TEXT_ALIGNMENT_CENTER:align==2?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if(!wrap) {
        DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
        ComPtr<IDWriteInlineObject> mark;
        writing->CreateEllipsisTrimmingSign(font.Get(),&mark);
        layout->SetTrimming(&t,mark.Get());
    }
    if(emphasized)layout->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD,{0,(UINT32)emphasized});
    if(!measure)rt->DrawTextLayout({r.left,r.top},layout.Get(),ink(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    DWRITE_TEXT_METRICS m{};layout->GetMetrics(&m);
    return m.widthIncludingTrailingWhitespace;
}
} // namespace glass::ui
