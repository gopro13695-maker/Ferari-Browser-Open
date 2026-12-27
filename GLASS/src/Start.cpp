#include "Browser.h"
#include <cmath>

namespace glass {
using namespace ui;
namespace {
constexpr int firstTile=6200;
struct Shortcut { const wchar_t* name; const wchar_t* url; };
constexpr Shortcut defaults[]={
    {L"Google",L"https://www.google.com/"},{L"Яндекс",L"https://ya.ru/"},
    {L"Википедия",L"https://www.wikipedia.org/"},{L"YouTube",L"https://www.youtube.com/"},
    {L"Карты",L"https://www.openstreetmap.org/"},{L"Bing",L"https://www.bing.com/"}
};
int markFor(const Str& url){
    auto site=parse(url);
    if(site)for(int i=0;i<6;i++)if(parse(defaults[i].url)->host==site->host)return i;
    return -1;
}
void tileIcon(Canvas& c,FRect r,int mark,const Str& name,bool flat) {
    auto center=Pt{midX(r),midY(r)};
    auto x=center.x,y=center.y,k=width(r)/64;
    if(!flat){
        for(int i=8;i>0;i--){
            auto shade=pad(r,-k*.84f*i);
            shade.top+=k*.34f*i;shade.bottom+=k*.34f*i;
            c.outline(shade,0x000000,(16+.84f*i)*k,1.8f*k,.0054f*(9-i));
        }
    }
    auto tx=D2D1::Matrix3x2F::Scale(k,k)*D2D1::Matrix3x2F::Translation(x,y);
    c.rt->SetTransform(tx);
    FRect b=box(-32,-32,64,64);
    if(mark>=0)c.rect(b,0xffffff,16);
    auto arc=[&](float a,float z,float radius,float weight,Color color){
        for(int i=0;i<30;i++){
            float s=(a+(z-a)*i/30)*.017453293f,t=s+(z-a)*.017453293f/30;
            c.line(radius*std::cos(s),radius*std::sin(s),radius*std::cos(t),radius*std::sin(t),color,weight);
        }
    };
    switch(mark){
    case 0:
        arc(200,309,17.5f,8,0xea4335);arc(130,159,17.5f,8,0x34a853);
        arc(155,205,17.5f,8,0xfbbc05);arc(42,148,17.5f,8,0x34a853);
        arc(3,40,17.5f,8,0x4285f4);c.rect(box(.3f,-3.3f,21,7.8f),0x4285f4);
        break;
    case 1:
        c.circle(0,0,24,0xff3d00);
        c.text(L"Я",box(-31,-31,63,61),37,0xffffff,500,1);break;
    case 2:{
        // A custom serif monogram. No downloaded icons or external resources.
        for(float off:{-10.7f,10.7f}){
            c.line(off-11,-15,off+1.5f,15,0x141414,3.8f);
            c.line(off+1.5f,15,off+12,-15,0x141414,1.75f);
            c.line(off-15,-15,off-5,-15,0x141414,1.9f);
            c.line(off+7,-15,off+15,-15,0x141414,1.75f);
        }break;}
    case 3:{
        c.rect(box(-24,-16,48,32),0xff0033,8);
        for(int i=0;i<22;i++){
            float f=i/22.f;c.line(-5+13*f,-7.25f*(1-f),-5+13*f,7.25f*(1-f),0xffffff,1.24f);
        }break;}
    case 4:{
        c.rect(b,0xdef0d3,16);
        c.rect(box(-31,-9,62,18),0x95d3ff,3);
        c.line(-14,-29,-3,31,0xffffff,4);
        c.line(-27,19,25,-20,0xffffff,8);
        c.line(-27,19,25,-20,0xffcb65,4.35f);
        c.circle(2,-7,14,0xed4751);
        for(int i=0;i<28;i++){
            float f=i/28.f;c.line(2-11*(1-f),1+19*f,2+11*(1-f),1+19*f,0xed4751,1.55f);
        }
        c.circle(2,-7,5.75f,0xffffff);break;}
    case 5:
        c.line(-11,-17,-11,11,0x1786d5,11);
        c.line(-10,14,12,2,0x1273bd,12);
        c.line(4,-9,13,1,0x2dc3de,10);
        c.line(-11,-17,-11,1,0x2eade5,11);break;
    default:{
        constexpr Color tone[]={0xc53531,0xd63c38,0xe34940,0xb53138,0xce3f36,0xd24039};
        auto color=tone[(name.empty()?0:name.front())%6];
        c.gradient(b,16,{-8,-32},{8,32},{{0,D2D1::ColorF(mix(color,0xffffff,.23f))},{1,D2D1::ColorF(color)}});
        auto letter=cleanLabel(name,1);
        if(!letter.empty())CharUpperBuff(letter.data(),1);
        c.text(letter.empty()?L"•":letter,b,34,0xffffff,600,1);break;
    }}
    c.outline(pad(b,.56f),0x0b1930,15.5f,.8f,.12f);
    c.rt->SetTransform(D2D1::Matrix3x2F::Identity());
}
}
void Window::layoutStart(bool visible){
    onStart=visible;
    auto old=std::move(tiles);
    tiles.clear();
    float cw=content.right/dpi,ch=client.bottom/dpi;
    if(visible){
        auto flags=app.data.settings.startFlags;
        // Reserve the same clear space above the dock and below the last
        // favorites card. The edit control must never straddle a card edge.
        const float dockTop=ch-2*Compact::inset(ch)-Compact::diameter*dockFactor;
        const float usableHeight=dockTop-16.f;
        const float editHeight=40*textFactor;
        float space=std::min(660*textFactor,cw-40);
        tileScale=std::min(textFactor,1.35f);
        int cols=std::clamp((int)(space/(89*tileScale)),3,6);
        float pitch=space/cols,cell=103*tileScale+15*(textFactor-tileScale);
        startX=std::round((cw-space)/2);
        startY=std::round(std::clamp(usableHeight*.22f,22.f,std::max(22.f,usableHeight-110*textFactor-cell)));
        float top=startY+46*textFactor;
        float limit=usableHeight-editHeight-22.f;
        const float twoRows=limit-2*cell-46*textFactor;
        if(cols<6&&twoRows>=24&&startY>twoRows){
            startY=std::floor(twoRows);top=startY+46*textFactor;
        }
        if(top+cell>limit && usableHeight>244){
            startY=12;
            top=startY+38*textFactor;
            limit=usableHeight-editHeight-22.f;
            cell=std::max(64.f,limit-top-6);
            tileScale=std::clamp((cell-23*textFactor-3)/69.f,.55f,1.35f);
        }
        startContentX=startX+std::max(8.f,(pitch-64*tileScale)*.5f);
        size_t rows=static_cast<size_t>(std::clamp((int)((limit-top+1)/cell),0,2));
        size_t budget=std::min<size_t>(12,cols*rows);
        std::set<Str> shownSites;
        auto add=[&](Str name,Str url,int mark,bool recent,int index){
            auto u=parse(url);
            if(!u || !shownSites.insert(u->host).second)return false;
            auto place=box(startX+(index%cols)*pitch,top+(index/cols)*cell,pitch,cell);
            tiles.push_back({std::move(name),std::move(url),place,mark,recent,{}});
            return true;
        };
        if(flags&1)for(auto& bookmark:app.data.bookmarks){
            if(tiles.size()>=budget)break;
            add(bookmark.title.empty()?bookmark.url:bookmark.title,bookmark.url,markFor(bookmark.url),false,(int)tiles.size());
        }
        for(int i:{1,0,2,3,4,5})if(tiles.size()<budget && (flags&(4u<<i)))
            add(defaults[i].name,defaults[i].url,i,false,(int)tiles.size());
        recentY=0;
        size_t n=tiles.size();
        if(n)top+=((int)(n+cols-1)/cols)*cell+38;
        if(flags&2 && top+46*textFactor+cell<=limit){
            recentY=n?top:startY;
            top=recentY+46*textFactor;
            for(auto& recent:app.data.history){
                if(tiles.size()-n>=size_t(cols))break;
                add(recent.title.empty()?recent.url:recent.title,recent.url,markFor(recent.url),true,(int)(tiles.size()-n));
            }
            if(tiles.size()==n)recentY=0;
            else top+=cell+38;
        }
        editTop=std::min(usableHeight-editHeight,std::max(top-16.f,usableHeight*.50f));
        for(size_t i=0;i<tiles.size();++i){
            auto& tile=tiles[i];
            auto r=pixel(tile.place,dpi);
            auto text=tile.label+L" · "+tile.target;
            if(i<old.size()){
                tile.control=old[i].control;
                SetWindowText(tile.control,text.c_str());
            }else{
                tile.control=CreateWindow(L"BUTTON",text.c_str(),WS_CHILD|BS_OWNERDRAW|WS_TABSTOP,
                    0,0,1,1,h,(HMENU)(INT_PTR)(firstTile+i),app.instance,nullptr);
            }
            SetWindowPos(tile.control,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
            InvalidateRect(tile.control,nullptr,FALSE);
        }
    }
    for(size_t i=tiles.size();i<old.size();++i)DestroyWindow(old[i].control);
}
// Child controls and the parent share one continuous neutral card surface.
void Window::startBackground(Canvas& c,HWND child){
    if(colors.contrast||!onStart)return;
    const float w=content.right/dpi;
    POINT offset{};
    if(child)MapWindowPoints(child,h,&offset,1);
    c.rt->SetTransform(D2D1::Matrix3x2F::Translation(-offset.x/dpi,-offset.y/dpi));
    const bool dark=colors.dark;
    if(!tiles.empty()){
        const float left=startContentX-16.f,right=w-left;
        auto group=[&](bool recent,float y){
            float end=y;
            for(const auto& tile:tiles)if(tile.recent==recent)end=std::max(end,tile.place.bottom);
            if(end<=y)return;
            const auto r=FRect{left,y-16,right,end+6};
            c.rect(r,colors.paper,26,colors.mode==Material::opaque?1.f:dark?.84f:.79f);
            c.outline(pad(r,.5f),colors.ink,25.5f,.85f,dark?.12f:.07f);
        };
        group(false,startY);if(recentY)group(true,recentY);
    }
    c.rt->SetTransform(D2D1::Matrix3x2F::Identity());
}
void Window::drawStart(Canvas& c) {
    startBackground(c);
    if(tiles.empty()) {
        float center=std::max(63.f,(editTop-58*textFactor)*.57f);
        c.symbol(Icon::globe,content.right/(2*dpi),center,colors.glassIcon(),42*tileScale);
        return;
    }
    if(!tiles.front().recent)c.text(L"Избранное",box(startContentX,startY,content.right/dpi-2*startContentX-42,34*textFactor),
        25*textFactor,colors.ink,680);
    if(recentY)c.text(L"Недавние",box(startContentX,recentY,content.right/dpi-2*startContentX,34*textFactor),
        25*textFactor,colors.ink,680);
}
bool Window::drawShortcut(const DRAWITEMSTRUCT& item){
    auto i=(size_t)item.CtlID-firstTile;
    if(!onStart || i>=tiles.size())return false;
    auto& tile=tiles[i];
    int a=item.rcItem.right,b=item.rcItem.bottom;
    Canvas c;
    if(!c.begin(a,b,dpi))return true;
    c.rt->Clear(D2D1::ColorF(colors.base));
    startBackground(c,tile.control);
    float size=std::min(64*tileScale,a/dpi-16);
    auto area=box((a/dpi-size)*.5f,6*tileScale,size,size);
    if(item.itemState&ODS_SELECTED)area=pad(area,2*tileScale);
    tileIcon(c,area,tile.mark,tile.label,colors.contrast);
    c.text(tile.label,box(3,8*tileScale+size,a/dpi-6,23*textFactor),13.5f*textFactor,colors.ink,520,1);
    if(item.itemState&ODS_FOCUS)c.outline(pad(area,-3),colors.ink,size*.28f,1.25f);
    if(c.end())c.blit(item.hDC,0,0,a,b,0,0);
    return true;
}
bool Window::startKey(HWND from,bool reverse){
    if(!onStart)return false;
    std::vector<HWND> order;
    order.push_back(homeSettings);
    for(auto& t:tiles)order.push_back(t.control);
    order.push_back(homeAction);
    HWND first=order.front(),last=order.back();
    if(from==h || (dock.focus==ShowTabs && !reverse)){SetFocus(reverse?last:first);return true;}
    auto pos=std::find(order.begin(),order.end(),from);
    if(pos==order.end())return false;
    if(!reverse && from==last)dock.select(PageButton);
    else if(reverse && from==first)dock.select(ShowTabs);
    else SetFocus(*(pos+(reverse?-1:1)));
    return true;
}
bool Window::startCommand(int id){
    auto i=(size_t)id-firstTile;
    if(!onStart || i>=tiles.size())return false;
    auto target=tiles[i].target;
    later([target](Window& self){
        if(!self.onStart)return;
        self.hide(false);self.dismissEdit(false);
        self.navigate(self.tabs.active()->id,target);
    });
    return true;
}
void Window::startChoices(){
    sheet.title=L"Начальная страница";sheet.preferences=true;sheet.header=true;
    if(parents.empty()){
        auto& options=sheet.add(SettingsPanel,Icon::gear,L"Настройки");options.accent=accentCoral;options.submenu=true;
        sheet.separator();
    }
    for(unsigned i=0;i<8;i++){
        if(i==2)sheet.separator();
        auto id=900+(int)i;
        auto name=i==0?L"Мои закладки":i==1?L"Недавние":defaults[i-2].name;
        auto& row=sheet.add(id,i==0?Icon::star:i==1?Icon::history:Icon::globe,name);
        row.checked=(app.data.settings.startFlags&(1u<<i))!=0;
        row.style=Style::toggle;row.value=row.checked?1.f:0.f;row.accent=accentCoral;
        actions[id]=[this,i]{
            app.data.settings.startFlags^=(1u<<i);
            for(auto& w:app.windows)if(w->onStart)w->layout();
            app.mark();updatePanel();
        };
    }

}
} // namespace glass
