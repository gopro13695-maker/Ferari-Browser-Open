#include "platform/HellyMotion.h"
#include <shlwapi.h>
#include <algorithm>
#include <cstring>

namespace glass::ui {
namespace {
ComPtr<IStream> resourceStream(int id) {
    ComPtr<IStream> stream;
    const auto module=GetModuleHandleW(nullptr);
    const auto res=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
    if(!res)return stream;
    const auto size=SizeofResource(module,res);
    const auto loaded=LoadResource(module,res);
    const auto data=static_cast<const BYTE*>(loaded?LockResource(loaded):nullptr);
    if(data && size && size<=16u*1024u*1024u)stream.Attach(SHCreateMemStream(data,size));
    return stream;
}
}
bool HellyMotion::decode(HellyState state, Bitmap& out) {
    const auto index=static_cast<int>(state);
    if(index<0 || index>4)return false;
    const auto stream=resourceStream(340+index);
    if(!stream)return false;
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> convert;
    UINT w{},h{};
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic))) ||
       FAILED(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) ||
       w!=frameSize_*columns_ || h!=frameSize_*rows_ ||
       FAILED(wic->CreateFormatConverter(&convert)) ||
       FAILED(convert->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,
                                  WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    Bitmap decoded;
    decoded.w=w; decoded.h=h;
    decoded.bgra.resize(static_cast<size_t>(w)*h*4);
    if(FAILED(convert->CopyPixels(nullptr,w*4,static_cast<UINT>(decoded.bgra.size()),decoded.bgra.data())))return false;
    out=std::move(decoded);
    return true;
}
bool HellyMotion::load() {
    if(!triedIdle_) {
        triedIdle_=true;
        decode(HellyState::idle,idle_);
    }
    if(!idle_.w && !triedFallback_) {
        triedFallback_=true;
        auto stream=resourceStream(308); // existing neutral coral pose
        if(stream)fallback_.load(stream.Get());
    }
    return idle_.w || fallback_.w;
}
const Bitmap* HellyMotion::atlas(HellyState state) {
    load();
    if(state==HellyState::idle)return idle_.w?&idle_:nullptr;
    if(!triedActivity_ || cached_!=state) {
        cached_=state;
        triedActivity_=true;
        activity_=Bitmap{};
        decode(state,activity_);
    }
    return activity_.w?&activity_:(idle_.w?&idle_:nullptr);
}
bool HellyMotion::tile(const Bitmap& a,unsigned frame,Bitmap& out) {
    if(a.w!=frameSize_*columns_ || a.h!=frameSize_*rows_ || frame>=frameCount_ ||
       a.bgra.size()!=static_cast<size_t>(a.w)*a.h*4)return false;
    out.w=out.h=frameSize_;
    out.bgra.resize(static_cast<size_t>(frameSize_)*frameSize_*4);
    const UINT left=(frame%columns_)*frameSize_;
    const UINT top=(frame/columns_)*frameSize_;
    for(UINT y=0;y<frameSize_;++y) {
        const auto offset=(static_cast<size_t>(top+y)*a.w+left)*4;
        std::memcpy(out.bgra.data()+static_cast<size_t>(y)*frameSize_*4,a.bgra.data()+offset,frameSize_*4);
    }
    return true;
}
void HellyMotion::draw(Canvas& canvas,FRect field,HellyState state,ULONGLONG elapsed,bool motion) {
    if(!load() || !canvas.rt || width(field)<=1 || height(field)<=1)return;
    // Keep the original square composition, rather than stretching the character.
    const auto side=std::min(width(field),height(field));
    field=box(midX(field)-side*.5f,midY(field)-side*.5f,side,side);
    if(!hasShown_ || showing_!=state) {
        transitioning_=hasShown_ && motion && last_.w==frameSize_;
        if(transitioning_)from_=last_; else from_=Bitmap{};
        showing_=state;
        hasShown_=true;
    }
    if(!motion)transitioning_=false;
    const Bitmap* a=atlas(state);
    if(a) {
        constexpr ULONGLONG period=static_cast<ULONGLONG>(frameCount_)*1000/fps_;
        // Success is an authored one-shot; pending/idle/error loops are seamless.
        const auto ms=state==HellyState::success?std::min(elapsed,period-1):elapsed%period;
        const unsigned idx=motion?static_cast<unsigned>(ms*fps_/1000):0;
        if(!tile(*a,idx,next_))return;
        // Smooth a brief change between authored states from the last displayed
        // premultiplied frame. No independent moving sticker or scale pulse.
        constexpr ULONGLONG settle=160;
        if(transitioning_ && elapsed<settle && from_.bgra.size()==next_.bgra.size()) {
            float t=static_cast<float>(elapsed)/static_cast<float>(settle);
            t=t*t*(3.f-2.f*t);
            const unsigned k=static_cast<unsigned>(t*256.f);
            for(size_t i=0;i<next_.bgra.size();++i) {
                next_.bgra[i]=static_cast<unsigned char>((from_.bgra[i]*(256-k)+next_.bgra[i]*k+128)/256);
            }
        } else { transitioning_=false; from_=Bitmap{}; }
        canvas.image(field,next_);
        last_=next_;
    } else if(fallback_.w) {
        canvas.image(field,fallback_);
        last_=fallback_;
    }
}
void HellyMotion::drawMonochrome(Canvas& canvas,FRect field,HellyState state,ULONGLONG elapsed,bool motion,bool dark) {
    if(!load() || !canvas.rt || width(field)<=1 || height(field)<=1)return;
    const auto side=std::min(width(field),height(field));
    field=box(midX(field)-side*.5f,midY(field)-side*.5f,side,side);
    if(const Bitmap* a=atlas(state)) {
        constexpr ULONGLONG period=static_cast<ULONGLONG>(frameCount_)*1000/fps_;
        const auto ms=state==HellyState::success?std::min(elapsed,period-1):elapsed%period;
        const unsigned idx=motion?static_cast<unsigned>(ms*fps_/1000):0;
        if(!tile(*a,idx,mono_))return;
    } else if(fallback_.w) {
        mono_=fallback_;
    } else return;
    // WIC returns premultiplied BGRA. Rec.709 weighted luminance on those
    // channels preserves the authored alpha exactly (including frame edges).
    // A small alpha-weighted tone lift keeps the gray silhouette legible on
    // a dark surface without a white halo or the loss of eye detail.
    // Scratch storage is reused; neither the coral tile nor its transition is
    // touched by this second draw.
    auto& pixels=mono_.bgra;
    for(size_t i=0;i+3<pixels.size();i+=4) {
        const unsigned alpha=pixels[i+3];
        unsigned level=(19u*pixels[i]+183u*pixels[i+1]+54u*pixels[i+2]+128u)>>8;
        if(dark)level=(level*5u+2u)/4u+(alpha*20u+127u)/255u;
        const auto gray=static_cast<unsigned char>(std::min(alpha,level));
        pixels[i]=pixels[i+1]=pixels[i+2]=gray;
    }
    canvas.image(field,mono_);
}
} // namespace glass::ui
