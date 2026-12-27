#include "Compact.h"
#include <cmath>
namespace glass::ui {
namespace {
FRect resize(FRect r,float sx,float sy,float tx=0,float ty=0) {
    auto x=midX(r)+tx,y=midY(r)+ty;
    auto w=width(r)*sx,h=height(r)*sy;
    return box(x-w/2,y-h/2,w,h);
}
}
FRect stretchControl(FRect body,const DockState& s) {
    const bool central=width(body)>height(body)*1.1f;
    const float grow=std::clamp(s.lift,-.15f,1.f);
    return resize(body,1+(central?.014f:.068f)*grow,1+.068f*grow,s.pullX*1.35f,s.pullY*1.35f);
}
Outline geometry(const DockState& s) {
    using D=Compact;
    float q=std::clamp(s.compact,0.f,1.f);
    float e=std::clamp(s.editAmount,0.f,1.f);
    float fade=1-std::min(1.f,(q+e)*1.8f);
    float side=.3f+.7f*fade;
    auto back=resize(D::back,side,side,12*q,13*q);
    auto tabs=resize(D::tabs,side,side,-12*q,13*q);
    auto field=resize(D::field,1-.275f*q+.52582f*e,1-.36667f*q,0,18.5f*q);
    if(s.pulled && q<.1f && e<.1f) {
        bool central=s.pulled!=Back && s.pulled!=ShowTabs;
        auto& body=s.pulled==Back?back:s.pulled==ShowTabs?tabs:field;
        (void)central;
        body=stretchControl(body,s);
    }
    return {back,field,tabs,side,fade};
}
void drawDock(Canvas& c,const Palette& p,const DockState& s) {
    using D=Compact;
    const auto fg=p.glassInk();
    const auto iconInk=p.glassIcon();
    const bool home=s.home && p.dark;
    auto g=geometry(s);
    float q=std::clamp(s.compact,0.f,1.f);
    auto side=[&](FRect shape,Icon icon,int id,SymbolPaint tone){
        if(g.iconAlpha<=.01f)return;
        if(width(shape)>6)c.surface(shape,p,false,home,std::max(.3f,g.sideScale));
        if(s.pressed==id && p.contrast)c.rect(pad(shape,1),fg,height(shape)*.5f-1,.16f);
        if(s.focused==id)c.outline(pad(shape,2),p.accentOnGlass(),height(shape)*.5f-2,p.contrast?2:1.2f,.95f);
        c.compactIcon(icon,midX(shape),midY(shape),width(shape)/48.f,tone,g.iconAlpha);
    };
    side(g.back,Icon::back,Back,iconInk);
    side(g.tabs,Icon::tabs,ShowTabs,iconInk);
    if(s.isPrivate && g.iconAlpha>.01f)
        c.circle(midX(g.tabs)+2.85f*g.sideScale,midY(g.tabs)+2.85f*g.sideScale,
            3.25f*g.sideScale,p.contrast?fg:0xff9489,0,g.iconAlpha);
    c.surface(g.field,p,false,home,1);
    float x=midX(g.field), y=midY(g.field);
    for(auto id:{PageButton,Address,Refresh}) {
        auto region=id==Address?g.field:id==PageButton?D::left:D::right;
        if(!s.editing && s.focused==id)
            c.outline(pad(region,2),p.accentOnGlass(),height(region)*.5f-2,p.contrast?2.f:1.2f,.95f);
    }
    float press=std::clamp(s.lift,0.f,1.f);
    if(press>.003f && s.pulled!=Back && s.pulled!=ShowTabs && !p.contrast) {
        auto from=s.pulled==PageButton?g.field.left+24:s.pulled==Refresh?g.field.right-24:x;
        from+=9*s.pullX;
        c.gradient(pad(g.field,1),height(g.field)/2-1,{from-80,y-7},{from+80,y+7},
            {{0,D2D1::ColorF(0xffffffu,0.f)},{.46f,D2D1::ColorF(0xffffffu,.11f*press)},
             {.59f,D2D1::ColorF(0xffffffu,.075f*press)},{1,D2D1::ColorF(0xffffffu,0.f)}});
    }
    if(s.editing) {
        c.compactIcon(Icon::search,g.field.left+24,y,.85f,iconInk);
        c.compactIcon(Icon::close,g.field.right-24,y,.78f,iconInk);
    }else if(s.home) {
        c.compactIcon(Icon::search,g.field.left+24,y,1,iconInk);
        c.text(s.fontScale>1.08f?L"Поиск":L"Запрос или сайт",box(x-64,y-24,128,48),15.5f*s.fontScale,
               p.contrast?p.muted:fg,600,1);
        c.compactIcon(Icon::microphone,g.field.right-24,y,1,iconInk);
    }else{
        float f=1-std::min(1.f,q*2.7f);
        if(f>.001f){
            c.compactIcon(Icon::pageMenu,g.field.left+24,y,.8f+.2f*f,iconInk,f);
            c.compactIcon(s.voice?Icon::microphone:(s.loading?Icon::close:Icon::reload),g.field.right-24,y,.8f+.2f*f,iconInk,f);
        }
        const bool warning=s.failed || (!s.secure && !s.search);
        float room=(warning || s.search?103.f:127.f)+3*q;
        float size=((s.search?19.5f:18.f)*(1-q)+13.5f*q)*s.fontScale;
        auto label=s.text;
        if(!s.search && label.starts_with(L"www.") && label.find(L'.',4)!=Str::npos)label.erase(0,4);
        auto measure=[&](const Str& value){return c.text(value,box(0,0,10000,44),size,fg,600,0,false,0,true);};
        float tw=measure(label);
        if(tw>room-1 && s.fontScale<=1.05f){size=std::max(12.5f,size*(room-1)/tw);tw=measure(label);}
        // Never elide the actual domain suffix to display a long subdomain.
        // The native edit field and the accessibility name retain the full URL.
        if(!s.search && tw>room-.5f){
            size_t lo=0,hi=label.size();
            while(lo<hi){
                auto n=(hi+lo)/2;
                if(measure(L"…"+label.substr(n))>room-1)lo=n+1;else hi=n;
            }
            if(lo<label.size() && label[lo]>=0xdc00 && label[lo]<=0xdfff)++lo;
            label=L"…"+label.substr(lo);tw=measure(label);
        }
        if(warning || s.search) {
            if(s.search)c.compactIcon(Icon::search,x-std::min(tw,room)*.5f-3,y,.78f,iconInk);
            else c.symbol(Icon::warn,x-std::min(tw,room)*.5f-3,y,iconInk,19);
        }
        c.text(label,box(x-room*.5f+(warning || s.search?10:0),y-24,room,48),size,fg,600,1);
    }
    if(s.loading && q<.05f && !s.editing) {
        float a=g.field.left+width(g.field)*std::clamp(s.progress,.12f,.995f);
        for(float t=0;t<2.5f;t+=.25f) {
            float off=std::sqrt(std::max(0.f,48*t-t*t));
            if(a>g.field.left+24-off)c.rect({g.field.left+24-off,g.field.bottom-.5f-t,
                std::min(a,g.field.right-24+off),g.field.bottom-t},p.contrast?p.focus:brandCoral);
        }
    }
}
Row& Sheet::add(int id,Icon icon,const Str& label,const Str& detail,bool red,bool active) {
    measuredLimit=-1;
    auto& r=rows.emplace_back();
    r.command=id;r.icon=icon;r.text=label;r.detail=detail;r.danger=red;r.enabled=active;
    return r;
}
void Sheet::separator(){measuredLimit=-1;rows.emplace_back();}
void Sheet::layout(Canvas& c,float maxHeight) {
    if(measuredWidth==w && measuredLimit==maxHeight && measuredText==textFactor){
        scroll=std::clamp(scroll,0.f,maxScroll);return;
    }
    measuredWidth=w;measuredLimit=maxHeight;measuredText=textFactor;
    if(gallery){layoutGallery(maxHeight);return;}
    const auto b=border;
    float offset=b+10;
    if(header){
        float bar=std::max(46.f,38*textFactor);
        backButton=box(b+12,offset+(bar-40)/2,40,40);
        closeButton=box(b+w-52,backButton.top,40,40);
        offset+=bar+5;
    }else if(!title.empty())offset+=38*textFactor;
    if(!description.empty())offset+=84*textFactor;
    if(!fieldHint.empty()){input=box(b+16,offset,w-32,40*textFactor);offset+=48*textFactor;}
    visibleTop=offset;
    int shortcuts=(int)std::count_if(rows.begin(),rows.end(),[](auto& row){return row.style==Style::quick;});
    int shortcut=0;
    for(auto& row:rows) {
        float hRow=preferences?10.f:pageMenu?10.f:14.f;
        if(row.style==Style::quick){
            float slot=(w-24)/shortcuts;
            row.r=box(b+12+slot*shortcut,offset,slot,62*textFactor);
            if(++shortcut==shortcuts)offset+=height(row.r);
            continue;
        }
        if(preferences && row.command){
            hRow=(row.style==Style::profile?64.f:row.style==Style::slider?76.f:
                row.want>0?row.want:row.style==Style::choice && !row.detail.empty()?58.f:44.f)*textFactor;
            if(textFactor>1.17f && row.style==Style::toggle)hRow=std::max(hRow,58*textFactor);
        }else if(pageMenu && row.command){
            hRow=46*textFactor;
        }else if(row.command) {
            float extent=w-(row.extra?102.f:86.f)-(row.secondary?33:0);
            float font=(row.detail.empty()?17.8f:15.f)*textFactor;
            float len=c.text(row.text,box(0,0,6000,54*textFactor),font,0,550,0,false,0,true);
            int lines=row.detail.empty()?std::clamp((int)std::ceil(len/extent),1,3):1;
            if(row.text.find(L'\n')!=Str::npos)lines=(int)std::count(row.text.begin(),row.text.end(),L'\n')+1;
            hRow=(row.detail.empty()?std::max(54.f,32.f+lines*22):62.f)*textFactor;
            if(row.want>0)hRow=row.want*textFactor;
        }
        auto inset=preferences?13.f:pageMenu?9.f:5.f;
        row.r=box(b+inset,offset,w-inset*2,hRow);
        offset+=hRow;
    }
    float tail=preferences?16.f:10.f;
    h=std::min(maxHeight,offset-b+tail);
    visibleBottom=b+h-tail;
    maxScroll=std::max(0.f,offset-visibleBottom);
    scroll=std::clamp(scroll,0.f,maxScroll);
    area=box(b,b,w,h);
}
void Sheet::reveal(int command) {
    if(gallery && command<FirstItem)return;
    for(auto& row:rows) if(command==row.command || (command && (row.extra==command || row.secondary==command))) {
        if(row.r.top-scroll<visibleTop)scroll=row.r.top-visibleTop;
        if(row.r.bottom-scroll>visibleBottom)scroll=row.r.bottom-visibleBottom;
        scroll=std::clamp(scroll,0.f,maxScroll);return;
    }
}
Morph sheetGeometry(const SheetMotion& m,FRect area,Pt origin,bool attach) {
    Morph g;
    g.original=area;g.source=origin;
    const auto smooth=[](float v){v=std::clamp(v,0.f,1.f);return v*v*(3.f-2.f*v);};
    float x=std::clamp(m.width.x,0.f,1.027f),y=std::clamp(m.height.x,0.f,1.019f);
    auto wide=width(area),tall=height(area);
    const float swap=1.f-m.change.x;
    const auto lift=std::clamp(m.pressure.x,-.14f,1.f);
    auto w=46+(wide-46)*x+2.2f*lift-wide*.025f*swap;
    auto h=42+(tall-42)*y+1.5f*lift-tall*.048f*swap;
    auto center=origin.x+(midX(area)-origin.x)*std::min(x,1.f)+1.85f*m.dx.x;
    float bottom=attach?area.bottom+(origin.y-area.bottom-24)*(1.f-smooth(y*.96f)):
        area.bottom+(origin.y-area.bottom+21)*(1.f-std::min(y,1.f));
    bottom+=1.3f*m.dy.x+.45f*lift;
    // One continuous rubber sheet. Pulling past the perimeter stretches
    // the long axis and gently shortens the other, down to the glyphs.
    float ax=m.pullX.x,ay=m.pullY.x;
    float ux=std::abs(ax),uy=std::abs(ay);
    float neutral=bottom-.5f*h;
    auto stretch=std::min(1.f,tall/250.f);
    w+=std::min(wide,280.f)*(.039f*ux-.041f*uy);
    h+=std::min(tall,360.f)*(.034f*uy-.017f*ux);
    center+=ax*12.7f;
    bottom=neutral+.5f*h+ay*stretch*16.4f;
    g.face=box(center-w*.5f,bottom-h,w,h);
    g.radius=std::min({34.f*(1-.025f*uy), .495f*w,.495f*h});
    g.axisX=w/wide;g.axisY=h/tall;
    g.alpha=smooth((x+.05f)*2.85f);
    g.ink=smooth((y-.285f)*1.70f)*(1-.36f*swap);
    g.gravity=std::clamp(m.height.v*.080f,-1.f,1.f);
    if(attach)g.junction=(1-smooth((y-.31f)*1.88f))*smooth(6.5f*x);
    return g;
}
void Sheet::draw(Canvas& c,const Palette& p,bool home,const Morph* form,bool inkOnly,ID2D1Bitmap* ink)const {
    auto colors=p;
    if(prompt)colors.mode=Material::opaque;
    auto face=form?form->face:area;
    if(!inkOnly)c.surface(face,colors,true,home && p.dark,form?form->radius/34.f:1.f);
    if(!inkOnly && preferences && !p.contrast){
        float wash=std::clamp(.65f-p.transparency*.005f,.12f,.62f);
        c.rect(pad(face,.65f),p.dark?0x08080d:0xf4f4fa,(form?form->radius:34.f)-.65f,p.dark?wash:std::max(.86f,wash+.32f));
    }
    if(ink){
        auto dest=box(0,0,c.w/c.scale,c.h/c.scale);
        c.rt->DrawBitmap(ink,form?form->map(dest):dest,form?form->ink:1.f);
        return;
    }
    if(form){
        if(form->ink<=.001f)return;
        c.inkOpacity=form->ink;
        c.rt->SetTransform(D2D1::Matrix3x2F::Translation(-area.left,-area.top)*
            D2D1::Matrix3x2F::Scale(form->axisX,form->axisY)*D2D1::Matrix3x2F::Translation(face.left,face.top));
    }
    const auto fg=p.glassInk();
    if(gallery){
        drawGallery(c,p);c.inkOpacity=1;c.rt->SetTransform(D2D1::Matrix3x2F::Identity());return;
    }
    float t=border+10;
    if(header){
        auto drawTop=[&](int cmd,FRect r,Icon ico){
            float x=midX(r),y=midY(r);
            if(preferences&&!p.contrast)c.circle(x,y,16,pressed==cmd?brandCoral:p.dark?0x56565b:p.paper);
            else c.circle(x,y,16,fg,0,pressed==cmd?.21f:.095f);
            if(cmd==PanelBack)c.compactIcon(ico,x,y,.66f,p.glassIcon());
            else c.compactIcon(ico,x,y,.81f,p.glassIcon());
            if(focus==cmd)c.circle(x,y,17,preferences?p.accentInk():p.accentOnGlass(),1.4f);
        };
        if(hasBack)drawTop(PanelBack,backButton,Icon::back);
        drawTop(HidePanel,closeButton,Icon::close);
        float bar=std::max(46.f,38*textFactor);
        c.text(title,box(border+52,t,w-104,bar),17.6f*textFactor,fg,620,1);
        t+=bar+5;
    }else if(!title.empty()){
        c.text(title,box(border+20,t,w-40,38*textFactor),18*textFactor,fg,650,1);
        t+=38*textFactor;
    }
    if(!description.empty())c.text(description,box(border+18,t,w-36,84*textFactor),14*textFactor,fg,400,0,true);
    if(!fieldHint.empty()) {
        c.outline(pad(input,.5f),fg,height(input)*.5f-.5f,1.f,p.contrast?1.f:p.dark?.21f:.14f);
        if(p.contrast && focus==PanelEdit)c.outline(input,p.focus,height(input)*.5f,2);
    }
    if(visibleBottom<=visibleTop){c.inkOpacity=1;c.rt->SetTransform(D2D1::Matrix3x2F::Identity());return;}
    c.rt->PushAxisAlignedClip({area.left,visibleTop,area.right,visibleBottom},D2D1_ANTIALIAS_MODE_ALIASED);
    if(preferences)drawPreferences(c,p);
    else for(auto& row:rows){
        auto r=row.r;r.top-=scroll;r.bottom-=scroll;
        if(r.bottom<visibleTop || r.top>visibleBottom)continue;
        float y=midY(r);
        if(!row.command) {
            c.line(border+24,y,border+w-24,y,fg,.9f,p.contrast?1:.14f);continue;
        }
        const auto iconTone=row.enabled?p.glassIcon():SymbolPaint{p.muted};
        auto tone=!row.enabled?mix(fg,0x55555a,.46f):row.danger && !p.contrast?p.danger:fg;
        if(row.style==Style::quick){
            auto x=midX(r);
            c.rect(pad(r,3),fg,17,pressed==row.command?.19f:.082f);
            c.symbol(row.icon,x,y-9*textFactor,iconTone,20);
            c.text(row.text,box(r.left+4,y+3*textFactor,width(r)-8,21*textFactor),12.4f*textFactor,tone,520,1);
            if(focus==row.command)c.outline(pad(r,3),p.accentOnGlass(),17,1.3f);
            continue;
        }
        if(pageMenu){
            if(pressed==row.command)c.rect(pad(r,1),p.contrast?fg:brandCoral,16,p.contrast?.075f:.62f);
            if(focus==row.command)c.outline(pad(r,1.5f),p.accentOnGlass(),16,1.25f);
            c.symbol(row.icon,r.left+24,y,iconTone,20);
            if(row.submenu)c.symbol(Icon::arrow,r.right-16,y,iconTone,17);
            float start=r.left+49;
            float right=r.right-(row.submenu?30:10);
            if(!row.detail.empty()){
                c.text(row.detail,box(right-66,y-17,66,34),15*textFactor,tone,450,2);right-=68;
            }
            c.text(row.text,{start,r.top,right,r.bottom},16.85f*textFactor,tone,490);
            continue;
        }
        float right=r.right-9;
        auto button=[&](int id,FRect region){
            if(pressed==id)c.rect(pad(region,1.5f),fg,std::min(23.f,height(region)*.46f),.085f);
            if(focus==id)c.outline(pad(region,2.5f),p.accentOnGlass(),16,p.contrast?2.f:1.2f,.95f);
        };
        auto extra=[&](int id,Icon icon){
            if(!id)return;
            auto area2=box(right-36,y-18,36,36);
            button(id,area2);c.symbol(icon,right-18,y,iconTone,19);
            right-=36;
        };
        extra(row.extra,row.extraIcon);extra(row.secondary,row.secondaryIcon);
        button(row.command,{r.left,r.top,right+3,r.bottom});
        bool dense=!row.detail.empty();
        float ix=border+(dense?28:tabMenu?59:groupMenu && row.command!=862?41:groupMenu?59:42);
        float start=border+(dense?50:tabMenu || (groupMenu && row.command==862)?85:68);
        if(row.checked)c.symbol(Icon::check,border+(dense?11:tabMenu || groupMenu?29:20),y,iconTone,tabMenu || groupMenu?19.f:15.f);
        if(row.favicon && row.favicon->w)c.image(box(ix-9,y-9,18,18),*row.favicon);
        else c.symbol(row.icon,ix,y,iconTone,dense?20.f:23.f);
        if(row.submenu){c.symbol(Icon::arrow,right-17,y,iconTone,22);right-=21;}
        if(groupMenu && row.command==PanelBack){
            c.symbol(Icon::down,right-17,y,iconTone,19);right-=22;
        }
        if(dense){
            c.text(row.text,box(start,y-22*textFactor,right-start,23*textFactor),15*textFactor,tone,600);
            c.text(row.detail,box(start,y+1,right-start,20*textFactor),12*textFactor,tone,400);
        }else {
            D2D1_MATRIX_3X2_F saved{};c.rt->GetTransform(&saved);
            float tracking=1.f;
            c.rt->SetTransform(D2D1::Matrix3x2F::Scale(tracking,1,{start,y})*saved);
            c.text(row.text,{start,r.top+3,start+(right-start)/tracking,r.bottom-3},
                   (tabMenu?17.2f:17.f)*textFactor,tone,groupMenu && row.command==PanelBack?680:500,0,true);
            c.rt->SetTransform(saved);
        }
    }
    c.rt->PopAxisAlignedClip();
    if(maxScroll>0){
        float top=std::max(visibleTop,area.top+32),end=std::min(visibleBottom,area.bottom-32);
        float len=end-top;
        if(len>12){
            float thumb=std::clamp(len*len/(len+maxScroll),12.f,len);
            c.rect(box(area.right-6,top+(len-thumb)*scroll/maxScroll,3,thumb),fg,1.5f,.14f);
        }
    }
    c.inkOpacity=1;c.rt->SetTransform(D2D1::Matrix3x2F::Identity());
}
} // namespace glass::ui
