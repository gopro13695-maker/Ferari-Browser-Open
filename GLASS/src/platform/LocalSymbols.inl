#include "LocalSymbolMap.inl"

// Use only the known font already installed by this Windows user.
// FERARI_LOCAL_SYMBOLS=0 provides a deterministic vector fallback for QA.
static bool localSymbolsRequested() {
    static const bool enabled=[](){
        wchar_t mode[4]{};
        return GetEnvironmentVariableW(L"FERARI_LOCAL_SYMBOLS",mode,4)!=1||mode[0]!=L'0';
    }();
    return enabled;
}
static bool knownLocalFont(IDWriteFontFace* face) {
    if(!face||face->GetGlyphCount()!=2566)return false;
    UINT32 count=0;
    if(FAILED(face->GetFiles(&count,nullptr))||count!=1)return false;
    ComPtr<IDWriteFontFile> file;
    if(FAILED(face->GetFiles(&count,file.GetAddressOf())))return false;
    const void* key=nullptr;UINT32 keySize=0;
    ComPtr<IDWriteFontFileLoader> loader;
    ComPtr<IDWriteLocalFontFileLoader> local;
    if(FAILED(file->GetReferenceKey(&key,&keySize))||FAILED(file->GetLoader(&loader))||
       FAILED(loader.As(&local)))return false;
    UINT32 pathLen=0;
    if(FAILED(local->GetFilePathLengthFromKey(key,keySize,&pathLen))||pathLen>32767)return false;
    std::vector<wchar_t> path(static_cast<size_t>(pathLen)+1);
    if(FAILED(local->GetFilePathFromKey(key,keySize,path.data(),static_cast<UINT32>(path.size()))))return false;
    HANDLE disk=CreateFileW(path.data(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
        nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(disk==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER size{};
    HCRYPTPROV provider=0;HCRYPTHASH hash=0;
    bool okay=GetFileSizeEx(disk,&size)&&size.QuadPart==1315980&&
        CryptAcquireContextW(&provider,nullptr,nullptr,PROV_RSA_AES,CRYPT_VERIFYCONTEXT)&&
        CryptCreateHash(provider,CALG_SHA_256,0,0,&hash);
    if(okay){
        BYTE block[16384];DWORD read=0;long long total=0;
        do{
            okay=ReadFile(disk,block,sizeof(block),&read,nullptr)!=FALSE;
            if(okay&&read){total+=read;okay=CryptHashData(hash,block,read,0)!=FALSE;}
        }while(okay&&read);
        okay=okay&&total==size.QuadPart;
    }
    constexpr BYTE expected[32]={
        0xa6,0x7d,0xa6,0xeb,0x0d,0xf5,0xb7,0xae,0xac,0xc3,0x8b,0x53,0xd0,0x9a,0x97,0x26,
        0x4a,0xc3,0x83,0xa8,0x86,0xb0,0xd6,0x32,0xa0,0xe1,0x88,0x9e,0x69,0x46,0x3e,0x83};
    BYTE value[32]{};DWORD len=sizeof(value);
    okay=okay&&CryptGetHashParam(hash,HP_HASHVAL,value,&len,0)&&len==sizeof(expected)&&
        std::memcmp(value,expected,sizeof(expected))==0;
    if(hash)CryptDestroyHash(hash);
    if(provider)CryptReleaseContext(provider,0);
    CloseHandle(disk);
    return okay;
}
struct LocalGlyph {
    UINT16 index{};
    float left{},top{},width{},height{};
};
struct LocalGlyphs {
    ComPtr<IDWriteFontFace> face;
    std::array<LocalGlyph,static_cast<size_t>(Icon::count)> mapped{};
    float units{};
    unsigned loaded{};
    std::array<bool,static_cast<size_t>(Icon::count)*2> nativeUsed{};
    LocalGlyphs(){
        if(!localSymbolsRequested())return;
        ComPtr<IDWriteFactory> factory;
        ComPtr<IDWriteFontCollection> collection;
        UINT32 familyIndex=0;BOOL exists=FALSE;
        if(FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
              reinterpret_cast<IUnknown**>(factory.GetAddressOf())))||
           FAILED(factory->GetSystemFontCollection(&collection,TRUE))||
           FAILED(collection->FindFamilyName(L"SF-Symbols",&familyIndex,&exists))||!exists)return;
        ComPtr<IDWriteFontFamily> family;
        ComPtr<IDWriteFont> font;
        if(FAILED(collection->GetFontFamily(familyIndex,&family))||
           FAILED(family->GetFirstMatchingFont(DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
                   DWRITE_FONT_STYLE_NORMAL,&font))||
           FAILED(font->CreateFontFace(&face))||!knownLocalFont(face.Get())){
            face.Reset();return;
        }
        DWRITE_FONT_METRICS fm{};face->GetMetrics(&fm);units=static_cast<float>(fm.designUnitsPerEm);
        if(units<=0){face.Reset();return;}
        for(size_t i=0;i<mapped.size();++i){
            const UINT32 codepoint=localCodepoint(static_cast<Icon>(i));
            if(!codepoint)continue;
            UINT16 glyph=0;DWRITE_GLYPH_METRICS m{};
            if(FAILED(face->GetGlyphIndices(&codepoint,1,&glyph))||!glyph||
               FAILED(face->GetDesignGlyphMetrics(&glyph,1,&m,FALSE)))continue;
            float width=static_cast<float>(m.advanceWidth)-m.leftSideBearing-m.rightSideBearing;
            float height=static_cast<float>(m.advanceHeight)-m.topSideBearing-m.bottomSideBearing;
            if(width<=0||height<=0)continue;
            mapped[i]={glyph,static_cast<float>(m.leftSideBearing),
                static_cast<float>(m.topSideBearing)-m.verticalOriginY,width,height};
            ++loaded;
        }
    }
};
static LocalGlyphs& localGlyphs(){static thread_local LocalGlyphs glyphs;return glyphs;}
// Measured stroke-width deficit (DIP on the 24-unit optical grid).
// Each value is derived from a high-resolution raster of the installed glyph,
// using distance-transform stroke peaks; dense/filled glyphs receive caps or
// no emboldening. See BRAND-SYSTEM.md for the calibration method.
static float localWeight(Icon icon,bool compact) {
    if(compact){
        switch(icon){
        case Icon::chevronBack:return .27f;
        case Icon::tabs:return .55f;
        case Icon::pageMenu:return .68f;
        case Icon::reload:return .72f;
        case Icon::search:return .52f;
        case Icon::close:return .50f;
        case Icon::microphone:return .74f;
        default:break;
        }
    }
    switch(icon) {
    // Normal optical target ~2.25 units at nominal 24 DIP.
    case Icon::back:case Icon::forward:return .36f;
    case Icon::reload:case Icon::restore:return .74f;
    case Icon::close:return .44f;
    case Icon::search:return .52f;
    case Icon::add:return .57f;
    case Icon::minus:return .53f;
    case Icon::panel:return .80f;
    case Icon::star:return .83f;
    case Icon::history:return .69f;
    case Icon::file:return .65f;
    case Icon::download:return .79f;
    case Icon::glass:return .63f;
    case Icon::palette:return .62f;
    case Icon::folder:return .80f;
    case Icon::tabs:case Icon::newTab:return .66f;
    case Icon::arrow:return .64f;
    case Icon::lock:case Icon::secure:return .64f;
    case Icon::warn:return .59f;
    case Icon::privateMode:return .75f;
    case Icon::check:return .37f;
    case Icon::up:case Icon::down:return .64f;
    case Icon::full:return .62f;
    case Icon::clear:return .58f;
    case Icon::cancel:return .58f;
    case Icon::mute:return .62f;
    case Icon::audio:return .70f;
    case Icon::link:return .69f;
    case Icon::moveLeft:return .56f;
    case Icon::moveRight:return .43f;
    case Icon::permission:return .55f;
    case Icon::copy:return .80f;
    case Icon::pageMenu:return .75f;
    case Icon::microphone:return .75f;
    case Icon::phone:return .62f;
    case Icon::group:return .55f;
    case Icon::dismiss:return .08f; // already a heavier SF xmark variant
    case Icon::person:return .55f;
    case Icon::key:return .60f;
    case Icon::send:return .60f;
    case Icon::compose:return .56f;
    case Icon::bolt:return .44f;
    case Icon::multitask:return .60f;
    case Icon::chevronBack:return .72f;
    // Complex narrow interior gaps: prefer preserving detail over a heavier
    // outer stroke. Filled, half-filled and media symbols keep their shape.
    case Icon::globe:return .48f;
    case Icon::gear:return .52f;
    case Icon::hand:return .56f;
    case Icon::eye:case Icon::eyeSlash:return .60f;
    case Icon::theme:case Icon::contrast:return .22f;
    case Icon::picture:return .23f;
    default:return 0.f;
    }
}
struct LocalOutline {
    ComPtr<ID2D1PathGeometry> shape;
    Pt center{};
};
static LocalOutline* localOutline(Canvas& c,Icon icon,bool compact) {
    struct Cache {
        ComPtr<ID2D1Factory> factory;
        std::array<LocalOutline,static_cast<size_t>(Icon::count)*2> shapes{};
    };
    static thread_local Cache cache;
    ComPtr<ID2D1Factory> factory;
    c.rt->GetFactory(factory.GetAddressOf());
    if(factory.Get()!=cache.factory.Get()){
        cache.shapes={};cache.factory=factory;
    }
    auto& local=localGlyphs();
    size_t i=static_cast<size_t>(icon);
    if(!local.face||i>=local.mapped.size()||!local.mapped[i].index)return nullptr;
    const auto& glyph=local.mapped[i];
    auto& entry=cache.shapes[2*i+(compact?1:0)];
    if(entry.shape)return &entry;
    // DirectWrite's native geometry sink is a rendering API. Outlines exist only
    // in the local process, never saved, exported, embedded or distributed.
    float span=.82f;
    switch(icon){
    case Icon::chevronBack:span=.60f;break;
    case Icon::arrow:case Icon::up:case Icon::down:span=.62f;break;
    case Icon::close:case Icon::dismiss:case Icon::add:case Icon::minus:span=.66f;break;
    case Icon::more:span=.76f;break;
    case Icon::send:case Icon::check:span=.72f;break;
    case Icon::stop:case Icon::opaque:span=.66f;break;
    default:break;
    }
    const float scale=24.f*span/std::max(glyph.width,glyph.height);
    const float em=local.units*scale;
    if(em<=0||em>1024.f)return nullptr;
    ComPtr<ID2D1PathGeometry> base;
    ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(factory->CreatePathGeometry(&base))||FAILED(base->Open(&sink)))return nullptr;
    const float advance=glyph.width*scale;
    const DWRITE_GLYPH_OFFSET offset{};
    if(FAILED(local.face->GetGlyphRunOutline(em,&glyph.index,&advance,&offset,1,FALSE,FALSE,sink.Get()))||
       FAILED(sink->Close()))return nullptr;
    sink.Reset();
    // A single unioned filled silhouette prevents opacity buildup at overlapping
    // edges when the dock morphs or a button fades. No per-frame allocation.
    // Add a bold optical stroke on the common 24-DIP grid. Preserve the
    // counters on dense glyphs and leave solid shapes nearly untouched.
    const float standard=localWeight(icon,compact);
    const bool detailed=icon==Icon::gear||icon==Icon::globe||icon==Icon::eyeSlash||
        icon==Icon::hand||icon==Icon::picture||icon==Icon::theme||icon==Icon::contrast;
    const float delta=standard+(detailed?.29f:standard==0?.24f:.64f);
    ComPtr<ID2D1PathGeometry> final=base;
    if(delta>.005f){
        ComPtr<ID2D1PathGeometry> widened;
        if(FAILED(factory->CreatePathGeometry(&widened))||FAILED(widened->Open(&sink)))return nullptr;
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        if(FAILED(base->Widen(delta,c.roundStroke.Get(),nullptr,.035f,sink.Get()))||
           FAILED(sink->Close()))return nullptr;
        sink.Reset();
        ComPtr<ID2D1PathGeometry> merged;
        if(FAILED(factory->CreatePathGeometry(&merged))||FAILED(merged->Open(&sink)))return nullptr;
        sink->SetFillMode(D2D1_FILL_MODE_WINDING);
        if(FAILED(base->CombineWithGeometry(widened.Get(),D2D1_COMBINE_MODE_UNION,nullptr,.035f,sink.Get()))||
           FAILED(sink->Close()))return nullptr;
        final=merged;
    }
    FRect bounds{};
    if(FAILED(final->GetBounds(nullptr,&bounds))||width(bounds)<=0||height(bounds)<=0)return nullptr;
    entry.shape=final;entry.center={midX(bounds),midY(bounds)};
    return &entry;
}
static bool renderLocalGlyph(Canvas& c,Icon icon,float x,float y,SymbolPaint paint,float size,float opacity,bool compact) {
    if(!localSymbolsRequested())return false;
    auto* outline=localOutline(c,icon,compact);
    if(!outline)return false;
    D2D1_MATRIX_3X2_F saved{};
    c.rt->GetTransform(&saved);
    c.rt->SetTransform(D2D1::Matrix3x2F::Translation(-outline->center.x,-outline->center.y)*
        D2D1::Matrix3x2F::Scale(size/24.f,size/24.f)*
        D2D1::Matrix3x2F::Translation(x,y)*saved);
    if(paint.shadow)symbolShadow(c,outline->shape.Get(),0.f,opacity);
    c.rt->FillGeometry(outline->shape.Get(),c.ink(paint.color,opacity));
    localGlyphs().nativeUsed[2*static_cast<size_t>(icon)+(compact?1:0)]=true;
    c.rt->SetTransform(saved);
    return true;
}
