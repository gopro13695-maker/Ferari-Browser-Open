#include "Compact.h"
#include <cmath>

namespace glass::ui {
FRect Sheet::itemArea(const Row& row)const {
    auto r=row.r;
    if(!gallery || row.command>=FirstItem){r.top-=scroll;r.bottom-=scroll;}
    return r;
}
void Sheet::layoutGallery(float maxHeight) {
    auto b=border;
    float headerHeight=std::max(64.f,46*textFactor+14);
    float gap=16;
    int count=std::max(1,(int)rows.size()-2);
    columns=std::clamp(int((w-24)/(216*textFactor)),1,std::min(4,count));
    float size=(w-44-(columns-1)*gap)/columns;
    float cell=std::clamp(size*.608f,93.f,189.f)+38*textFactor;
    if(maxHeight>headerHeight+100)cell=std::min(cell,maxHeight-headerHeight-23);
    float body=(float)((count+columns-1)/columns)*(cell+gap)-gap;
    h=std::min(maxHeight,headerHeight+body+22);
    visibleTop=b+headerHeight;
    visibleBottom=b+h-16;
    maxScroll=std::max(0.f,body+6-(visibleBottom-visibleTop));
    scroll=std::clamp(scroll,0.f,maxScroll);
    area=box(b,b,w,h);
    for(auto& row:rows){
        if(row.command==NewTab){row.r=box(b+15,b+headerHeight*.5f-21,42,42);continue;}
        if(row.command==MoreTabs){row.r=box(b+w-57,b+headerHeight*.5f-21,42,42);continue;}
        int index=row.command-FirstItem;
        row.r=box(b+22+(size+gap)*(index%columns),visibleTop+3+(cell+gap)*(index/columns),size,cell);
    }
}
void Sheet::drawGallery(Canvas& c,const Palette& p)const {
    auto ink=p.glassInk();
    auto outline=p.accentOnGlass();
    float center=(visibleTop+area.top)*.5f;
    if(!p.contrast&&p.dark)c.rect(pad(area,1),0x060609,33,.24f);
    c.text(title,{area.left+66,area.top,area.right-66,visibleTop},18.5f*textFactor,ink,600,1);
    auto active=[&](int cmd){return pressed==cmd;};
    for(auto& row:rows)if(row.command<FirstItem){
        int id=row.command;
        float x=midX(row.r);
        c.circle(x,center,19,ink,0,active(id)?.22f:.115f);
        c.circle(x,center,19,ink,.65f,.14f);
        c.symbol(row.icon,x,center,p.glassIcon(),active(id)?23.f:21.f);
        if(focus==id)c.circle(x,center,20,outline,2);
    }
    if(visibleBottom<=visibleTop)return;
    c.rt->PushAxisAlignedClip({area.left+7,visibleTop,area.right-7,visibleBottom},D2D1_ANTIALIAS_MODE_ALIASED);
    for(auto& row:rows)if(row.command>=FirstItem) {
        auto r=itemArea(row);
        if(r.bottom<visibleTop || r.top>visibleBottom)continue;
        float rad=21;
        auto preview=r;
        preview.bottom-=37*textFactor;
        if(height(preview)<20)continue;
        if(!p.contrast)c.rect(pad(preview,-1.3f),0,rad+1.3f,.14f);
        c.rect(preview,p.contrast?p.paper:p.dark?0x252528:0xf2f2f7,rad);
        if(row.preview && row.preview->w)c.thumbnail(preview,*row.preview,rad);
        else {
            auto tint=p.contrast?p.ink:p.dark?0xe2e2e8:0x5a5a60;
            if(row.favicon && row.favicon->w)c.image(box(midX(r)-14,midY(preview)-22,28,28),*row.favicon);
            else c.symbol(Icon::globe,midX(r),midY(preview)-9,p.glassIcon(),29);
            c.text(row.detail,box(r.left+10,midY(preview)+10,width(r)-20,24),13*textFactor,tint,500,1);
        }
        if(focus==row.command || active(row.command) || row.checked)
            c.outline(pad(preview,-1),focus==row.command || row.checked?outline:ink,rad+1,
                focus==row.command?2.f:row.checked?1.3f:1.f);
        auto button=[&](int id,Icon ico,float x,float y){
            c.circle(x,y,active(id)?14.4f:13,p.contrast||!p.dark?p.paper:0x29292c,0,p.contrast?1:.83f);
            c.circle(x,y,13,ink,.65f,.26f);
            c.symbol(ico,x,y,p.glassIcon(),17);
            if(focus==id)c.circle(x,y,15,outline,2);
        };
        button(row.extra,row.extraIcon,r.right-21,r.top+21);
        button(row.secondary,row.secondaryIcon,r.left+21,r.top+21);
        float start=r.left+4,cy=midY({r.left,preview.bottom,r.right,r.bottom});
        if(row.favicon && row.favicon->w){c.image(box(start,cy-8,16,16),*row.favicon);start+=21;}
        else if(row.checked){c.symbol(Icon::check,start+8,cy,p.glassIcon(),14);start+=21;}
        c.text(row.text,{start,preview.bottom+1,r.right-3,r.bottom},14.4f*textFactor,ink,550,1);
    }
    c.rt->PopAxisAlignedClip();
    if(maxScroll>0){
        float len=visibleBottom-visibleTop-18,thumb=std::max(14.f,len*len/(len+maxScroll));
        c.rect(box(area.right-8,visibleTop+(len-thumb)*scroll/maxScroll,3,thumb),ink,1.5f,.29f);
    }
}
} // namespace glass::ui
