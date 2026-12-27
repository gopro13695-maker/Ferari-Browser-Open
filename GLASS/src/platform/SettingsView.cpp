#include "Compact.h"
#include <cmath>

namespace glass::ui {
FRect Sheet::sliderTrack()const{
    for(auto& row:rows)if(row.style==Style::slider){
        auto r=itemArea(row);
        const float span=std::min(width(r)-34,302.f);
        return box(midX(r)-span*.5f,r.bottom-25*textFactor,span,span*.02536f);
    }
    return {};
}
void Sheet::drawPreferences(Canvas& c,const Palette& p)const{
    auto fg=p.contrast?p.ink:p.dark?0xffffff:0x15151a;
    auto s=textFactor;
    // Inset groups share a single continuous background and short dividers.
    for(size_t i=0;i<rows.size();){
        if(!rows[i].command){++i;continue;}
        auto section=itemArea(rows[i]);
        size_t end=i+1;
        while(end<rows.size() && rows[end].command){
            section.bottom=itemArea(rows[end]).bottom;++end;
        }
        if(section.bottom>visibleTop && section.top<visibleBottom){
            if(!p.contrast){
                c.rect(section,p.paper,21,p.dark?.84f:.91f);
                c.outline(pad(section,.5f),p.ink,20.5f,.7f,.07f);
            }
            else c.outline(pad(section,1),fg,18,1);
        }
        i=end;
    }
    for(size_t i=0;i<rows.size();i++){
        auto& row=rows[i];
        if(!row.command)continue;
        auto r=itemArea(row);
        if(r.bottom<visibleTop || r.top>visibleBottom)continue;
        auto tone=!row.enabled?mix(fg,0x737378,.57f):row.danger && !p.contrast?(p.dark?0xff9297:0xd32936):fg;
        float y=midY(r);
        bool hasIcon=row.icon!=Icon::none;
        float x=r.left+16;
        float right=r.right-15;
        if(pressed==row.command && row.style!=Style::slider && row.style!=Style::toggle)
            c.rect(pad(r,1),fg,17,.079f);
        if(focus==row.command)c.outline(pad(r,1.3f),p.accentInk(),17,1.3f);
        if(row.style==Style::profile){
            float cx=r.left+36;
            if(!p.contrast)c.gradient(box(cx-23,y-23,46,46),23,{cx-5,y-23},{cx+9,y+23},
                {{0,D2D1::ColorF(0xff756bu)},{1,D2D1::ColorF(0xd63c38u)}});
            c.symbol(row.icon,cx,y,p.contrast?tone:0xffffff,30);
            x=r.left+70;
        }else if(hasIcon){
            float cx=r.left+27,cy=row.style==Style::slider?r.top+22*s:y;
            bool colored=row.accent && !p.contrast;
            if(colored){
                auto bright=row.accent==accentCoral?accentCoral:mix(row.accent,0xffffff,.16f);
                auto base=row.accent==accentCoral?0xd63c38:row.accent;
                c.gradient(box(cx-13,cy-13,26,26),7.5f,{cx,cy-13},{cx,cy+13},
                  {{0,D2D1::ColorF(bright)},{1,D2D1::ColorF(base)}});
            }
            c.symbol(row.icon,cx,cy,colored?SymbolPaint{0xffffff}:p.glassIcon(),colored?18.4f:20);
            x=r.left+52;
        }
        if(i+1<rows.size() && rows[i+1].command)c.line(x,r.bottom,r.right-3,r.bottom,fg,.7f,p.contrast?1:.105f);
        if(row.submenu){
            c.symbol(Icon::arrow,right-3,y,p.glassIcon(),16.3f);
            right-=17;
        }
        auto secondary=[&](auto label,FRect place,int align,float size){
            float prior=c.inkOpacity;
            if(!p.contrast)c.inkOpacity*=p.dark?.72f:.68f;
            c.text(label,place,size,tone,440,align);
            c.inkOpacity=prior;
        };
        if(row.style==Style::toggle){
            drawLens(c,p,switchTrack(row),row.lens,true,row.enabled);
            right-=71;
        }else if(row.style==Style::slider){
            drawLens(c,p,sliderTrack(),row.lens,false,row.enabled);
            secondary(row.detail,{right-62*s,r.top,right,r.top+44*s},2,15*s);
            c.text(row.text,{x,r.top,right-62*s,r.top+44*s},16.3f*s,tone,480);
            continue;
        }else if(row.style==Style::choice && row.checked){
            c.symbol(Icon::check,right-9,y,p.glassIcon(),20);
            right-=25;
        }
        if(row.style==Style::profile || (row.style==Style::choice && !row.detail.empty())){
            c.text(row.text,{x,y-22*s,right,y+2*s},(row.style==Style::profile?18.f:16.f)*s,
                tone,row.style==Style::profile?600:520);
            secondary(row.detail,{x,y+2*s,right,y+22*s},0,13*s);
        }else{
            if(row.style==Style::setting && !row.detail.empty()){
                float slot=std::min((right-x)*.49f,119*s);
                secondary(row.detail,{right-slot,r.top,right,r.bottom},2,15.2f*s);
                right-=slot+4;
            }
            c.text(row.text,{x,r.top+1,right,r.bottom-1},16.2f*s,tone,480,0,s>1.17f);
        }
    }
}
} // namespace glass::ui
