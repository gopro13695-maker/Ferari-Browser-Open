bool save(Canvas& canvas,const fs::path& path) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IWICStream> stream;
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    BITMAP bm{};
    GetObject(canvas.buffer,sizeof(bm),&bm);
    GdiFlush();
    if(bm.bmBits)for(size_t i=3;i<canvas.h*(size_t)bm.bmWidthBytes;i+=4)
        static_cast<BYTE*>(bm.bmBits)[i]=255;
    return bm.bmBits && SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) && SUCCEEDED(stream->InitializeFromFilename(path.c_str(),GENERIC_WRITE)) &&
        SUCCEEDED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) &&
        SUCCEEDED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(&frame,nullptr)) && SUCCEEDED(frame->Initialize(nullptr)) &&
        SUCCEEDED(frame->SetSize(canvas.w,canvas.h)) && SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
        SUCCEEDED(frame->WritePixels(canvas.h,bm.bmWidthBytes,bm.bmWidthBytes*canvas.h,(BYTE*)bm.bmBits)) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}
