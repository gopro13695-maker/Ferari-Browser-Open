#pragma once
#include <algorithm>
#include <cmath>

namespace glass::ui {
// Analytic spring and resistant drag adapted from the local LiquidGlass demo.
// All values are dimensionless and independent of display DPI and frame rate.
struct Spring {
    float x{},v{};
    void reset(float target) {x=target;v=0;}
    bool step(float target,float hz,float damping,float dt) {
        if(x==target && v==0)return false;
        const float w=6.283185307f*hz,a=w*damping;
        const float b=w*std::sqrt(std::max(.0001f,1-damping*damping));
        float dx=x-target;
        float falloff=std::exp(-a*dt),cs=std::cos(b*dt),sn=std::sin(b*dt)/b;
        x=target+falloff*(dx*cs+(v+a*dx)*sn);
        v=falloff*(v*cs-(a*v+w*w*dx)*sn);
        if(std::abs(v)<.004f && std::abs(x-target)<.00025f){reset(target);return false;}
        return true;
    }
};
struct Motion {
    Spring touch,x,y,compact,edit;
    int piece=0;
    float remaining=0;
    unsigned long long started{};
    bool step(int id,unsigned long long down,float dx,float dy,bool collapse,bool editing,float dt,bool reduced){
        if(id && (piece!=id || started!=down)){
            piece=id;remaining=.06f;started=down;
        }
        if(reduced){
            touch.reset(0);x.reset(0);y.reset(0);compact.reset(collapse?1.f:0.f);edit.reset(editing?1.f:0.f);
            return false;
        }
        bool active=id || remaining>0;
        remaining=std::max(0.f,remaining-dt);
        float inv=1/std::sqrt(dx*dx+dy*dy+38.4f*38.4f);
        bool changing=touch.step(active?1.f:0.f,active?6.6f:4.65f,active?.74f:.57f,dt);
        changing|=x.step(id?dx*inv:0.f,id?19.5f:4.65f,id?.88f:.48f,dt);
        changing|=y.step(id?dy*inv:0.f,id?19.5f:4.65f,id?.88f:.48f,dt);
        changing|=compact.step(collapse?1.f:0.f,4.0f,.88f,dt);
        changing|=edit.step(editing?1.f:0.f,4.8f,.84f,dt);
        return changing || remaining>0;
    }
};
// A sheet retains its state on reversal. Its attachment, width, body and row
// highlight have different natural frequencies. All distances are logical points.
struct SheetMotion {
    Spring height,width,pressure,dx,dy,scroll,change;
    // The plate follows the contact. Its selection lens has its own mass and
    // follows the centres of rows, including rows of different heights.
    Spring pullX,pullY,light,centerX,centerY,halfW,halfH;
    float aimX{},aimY{},aimW{},aimH{},reachX{},reachY{},tipX{},tipY{};
    bool tracking{},aimed{},seeded{};
    void track(float x,float y,float middleX,float middleY,float wide,float tall){
        tipX=x;tipY=y;
        auto tx=(x-middleX)/std::max(64.f,wide*.57f);
        auto ty=(y-middleY)/std::max(89.f,tall*.56f);
        // Keep a finite reserve for pulling beyond any of the four edges.
        reachX=tx/std::sqrt(.40f+tx*tx);
        reachY=ty/std::sqrt(.58f+ty*ty);
        tracking=true;
    }
    void aim(float x,float y,float w,float h){
        aimed=true;
        aimX=x;aimY=y;aimW=w*.5f;aimH=h*.5f;
        if(!seeded || light.x<.006f) {
            centerX.reset(x);centerY.reset(y);
            halfW.reset(aimW*.96f);halfH.reset(aimH*.83f);
            seeded=true;
        }
    }
    void letGo(){tracking=aimed=false;reachX=reachY=0;}
    void clearLens(){
        letGo();seeded=false;
        for(auto* s:{&pullX,&pullY,&light,&halfW,&halfH,&centerX,&centerY})s->reset(0);
    }
    bool trackStep(float dt,bool reduced){
        if(reduced){
            pullX.reset(0);pullY.reset(0);light.reset(aimed?1.f:0.f);
            centerX.reset(aimX);centerY.reset(aimY);halfW.reset(aimW);halfH.reset(aimH);
            return false;
        }
        bool moving=pullX.step(reachX,tracking?12.4f:4.7f,tracking?.91f:.63f,dt);
        moving|=pullY.step(reachY,tracking?12.4f:4.7f,tracking?.91f:.63f,dt);
        moving|=light.step(aimed?1.f:0.f,aimed?8.2f:5.7f,.86f,dt);
        if(seeded){
            moving|=centerX.step(aimX,5.9f,.895f,dt);
            moving|=centerY.step(aimY,5.35f,.86f,dt);
            moving|=halfW.step(aimW,6.8f,.83f,dt);
            moving|=halfH.step(aimH,5.5f,.86f,dt);
        }
        return moving;
    }
    float targetScroll{},grabX{},grabY{},age=1.f,hold{},intensity=1.f;
    unsigned long long started{};
    int origin{},row{};
    bool visible{},closing{},attached{},lit{},fixed{};
    void show(int anchor,bool rigid,bool replace=false) {
        origin=anchor;
        if(!visible){width.reset(0);height.reset(0);}
        visible=true;closing=false;fixed=rigid;
        if(rigid){height.reset(1);width.reset(1);}
        change.reset(!rigid && replace?0.f:1.f);
        pressure.reset(0);dx.reset(0);dy.reset(0);
        row=0;lit=false;hold=0;clearLens();
        scroll.reset(0);targetScroll=0;
    }
    void hide(bool instant){
        closing=true;letGo();
        if(instant || fixed || height.x<.002f){height.reset(0);width.reset(0);visible=false;closing=false;}
    }
    void point(float x,float y,int id,unsigned long long time,float force=1.f) {
        lit=id!=0;
        if(id && (started!=time || id!=row)){
            grabX=x;grabY=y;started=time;age=0;hold=.063f;row=id;
            intensity=std::clamp(force,.3f,1.35f);
        }
    }
    bool step(float dt,int pressed,float x,float y,float maxScroll,bool reduced) {
        if(!visible)return false;
        pressed=closing?0:pressed;
        bool lensMoving=trackStep(dt,reduced);
        targetScroll=std::clamp(targetScroll,0.f,maxScroll);
        if(reduced){
            height.reset(closing?0.f:1.f);width.reset(height.x);
            pressure.reset(0);dx.reset(0);dy.reset(0);change.reset(1);
            scroll.reset(targetScroll);visible=!closing;
            if(!visible)closing=false;
            return false;
        }
        bool moving=height.step(closing?0.f:1.f,closing?4.7f:3.85f,closing?.90f:.786f,dt);
        moving|=width.step(closing?0.f:1.f,closing?4.05f:5.25f,closing?.93f:.805f,dt);
        moving|=change.step(1,4.35f,.83f,dt);
        if(closing && height.x<.0085f && width.x<.045f){visible=false;closing=false;return true;}
        moving|=scroll.step(targetScroll,5.55f,.918f,dt);
        bool active=pressed || tracking || hold>0;
        hold=std::max(0.f,hold-dt);
        age+=dt;
        auto u=x-grabX,v=y-grabY;
        auto k=1.f/std::sqrt(u*u+v*v+39.f*39.f);
        moving|=pressure.step(active?intensity:0.f,active?7.2f:4.35f,active?.71f:.575f,dt);
        moving|=dx.step(pressed?u*k:0,pressed?19.f:4.45f,pressed?.9f:.52f,dt);
        moving|=dy.step(pressed?v*k:0,pressed?19.f:4.45f,pressed?.9f:.52f,dt);
        return moving || lensMoving || hold>0 || age<.38f;
    }
};
} // namespace glass::ui
