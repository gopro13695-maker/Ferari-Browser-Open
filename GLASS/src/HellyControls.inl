// Shared native controls for Helly. Geometry is in DIPs.
constexpr const wchar_t* levelNames[]={L"Быстрый",L"Обдумать",L"Многозадачный"};
constexpr const wchar_t* levelNotes[]={L"Короткий ответ или одна задача",L"Анализ и решение сложной задачи",L"До пяти задач по очереди"};
float levelPositionAt(HWND button,int x){
 RECT r{};GetClientRect(button,&r);
 const float end=GetDpiForWindow(button)/96.f*26;
 return std::clamp(2.f*(x-end)/std::max(1.f,r.right-2*end),0.f,2.f);
}
int levelAt(HWND button,int x){return int(std::lround(levelPositionAt(button,x)));}
bool expandedLevel(const HellyPanel& panel){
 return panel.levelExpanded||panel.levelPreview>=0||panel.transcript.empty();
}
void drawLevel(Canvas& c,FRect r,HellyPanel& panel,const Palette& p,bool pressed,bool focused){
 const int level=panel.levelPreview>=0?panel.levelPreview:int(panel.config.level);
 const float w=width(r),h=height(r),x=w*.5f;
 const bool expanded=h>60;
 const Color active=p.contrast?p.ink:p.dark?0xff9288:p.accentInk();
 // Use the exact browser glass material for the floating card, not an opaque tile.
 const auto face=pad(r,1.f);
 c.surface(face,p,true,false,expanded?.66f:.50f);
 if(focused)c.outline(pad(r,2.f),p.focus,expanded?21.f:15.f,1.6f);
 const Icon icons[]={Icon::bolt,Icon::compose,Icon::multitask};
 const auto muted=p.contrast||!p.dark?p.muted:0xd2d2d5;
 if(!expanded){
  c.symbol(icons[level],19,h*.5f,p.glassIcon(),16);
  const float label=std::min(w*.48f,128.f);
  c.text(levelNames[level],box(34,0,label,h),13.5f,p.glassInk(),600);
  c.text(panel.config.model,box(label+36,0,w-label-67,h),12.f,muted,500,2);
  c.symbol(Icon::up,w-19,h*.5f,p.glassIcon(),14);
  return;
 }
 c.symbol(icons[level],26,28,p.glassIcon(),20);
 c.symbol(Icon::gear,w-26,28,p.glassIcon(),18);
 c.text(levelNames[level],box(44,7,w-88,24),19,active,650,1);
 c.text(panel.config.model,box(44,30,w-88,19),13.5f,muted,520,1);
 c.text(levelNotes[level],box(10,51,w-20,20),13,muted,500,1);
 const float y=h-28.f;
 // Preserve the original coral rail and white knob, exactly as before.
 const auto track=box(13,y-13,w-26,26);
 const bool animate=panel.owner&&panel.owner->animation&&!p.contrast;
 const float pos=animate&&panel.levelMotionReady?std::clamp(panel.levelPosition.x,0.f,2.f):
    panel.levelPreview>=0?panel.levelPointer:float(level);
 const float lift=animate?std::clamp(panel.levelLift.x,0.f,1.f):0.f;
 const float px=26+(x-26)*pos;
 if(p.contrast)c.rect(track,p.ink,13);
 else{
  c.gradient(track,13,{13,y-7},{w-13,y+7},{{0,D2D1::ColorF(0xeb3736u)},
   {.43f,D2D1::ColorF(0xff6252u)},{.78f,D2D1::ColorF(0xff8770u)},
   {1,D2D1::ColorF(0xff3634u)}});
  // Slow independent drift and soft glints; each particle fades at the
  // edge before recycling, avoiding flashes, jumps or overflow.
  const float t=animate?panel.levelParticleTime:0.f;
  const float energy=animate?std::min(1.f,std::abs(panel.levelPosition.v)*.15f+lift*.5f):0.f;
  for(int i=0;i<44;++i){
   const float seed=float((i*29)%97)/97.f;
   const float rate=.035f+float((i*7)%11)*.004f;
   const float phase=std::fmod(seed+t*rate,1.f);
   const float envelope=std::min({1.f,phase*11.f,(1.f-phase)*11.f});
   const float pulse=.72f+.28f*std::sin(t*(1.5f+(i%5)*.31f)+i*1.73f);
   const float py=y+float((i*23+i*i*7)%19)-9+1.65f*std::sin(t*.8f+i*2.1f);
   const float ax=22+(w-44)*phase;
   const float radius=.6f+(i%4)*.24f;
   const float glow=std::exp(-std::abs(ax-px)/26.f)*energy;
   const float alpha=std::clamp(envelope*pulse*(.36f+(i%5)*.11f+glow*.3f),0.f,1.f);
   if(i%5==0)c.circle(ax,py,radius+1.5f,0xffffff,0,alpha*.16f);
   c.circle(ax,py,radius,0xffffff,0,alpha);
  }
 }
 for(int i=0;i<3;++i){
  const float dot=26+(x-26)*i;
  c.circle(dot,y,3,p.contrast?p.paper:0xffffff,0,.9f);
 }
 // Only during the gesture the white knob gently stretches, then springs
 // back to the original circle at the selected stop.
 const float stretch=animate?std::min(2.8f,std::abs(panel.levelPosition.v)*.27f):0.f;
 const float rx=16.f+lift+stretch,ry=16.f+lift-stretch*.23f;
 if(p.contrast){
  c.circle(px,y,16,p.paper);c.circle(px,y,16,p.ink,2);
 }else if(stretch+.01f<.02f&&lift<.01f){
  c.circle(px,y+1,17,0x6e1514,0,.2f);
  c.circle(px,y,pressed?17.f:16.f,0xffffff);
 }else{
  c.rect(box(px-rx,y-ry+1,2*rx,2*ry),0x6e1514,ry,.2f);
  c.rect(box(px-rx,y-ry,2*rx,2*ry),0xffffff,ry);
 }

}

void drawHellyMascot(Canvas& c,FRect r,HellyPanel& panel,const Palette& p,bool forceMono=false){
 if(!panel.mascot||!panel.owner)return;
 const auto elapsed=GetTickCount64()-panel.stateSince;
 const auto state=HellyState(panel.mood);
 if(forceMono)
  panel.mascot->drawMonochrome(c,r,state,elapsed,panel.owner->animation,p.dark);
 else panel.mascot->draw(c,r,state,elapsed,panel.owner->animation);
}
void drawIdentity(Canvas& c,FRect r,HellyPanel& panel,const Palette& p){
 const float side=std::min(28.f,height(r)-8.f);
 const float label=c.text(L"Хелли",box(0,0,120,36),16,p.glassInk(),600,1,false,0,true);
 const float gap=5.f;
 const bool withMascot=panel.mascot&&width(r)>=side+gap+label+12;
 const float group=label+(withMascot?side+gap:0);
 const float left=midX(r)-group*.5f;
 if(withMascot)drawHellyMascot(c,box(left,midY(r)-side*.5f,side,side),panel,p);
 c.text(L"Хелли",box(left+group-label-2,r.top,label+4,height(r)),16,p.glassInk(),600,1);
}

// This surface and its standard EDIT children share the popup's single
// compositor alpha. Their matching face prevents a second inset rectangle.
void drawSetupInput(Canvas& c,FRect r,const Palette& p){
 const float rad=height(r)*.5f;
 c.rect(r,p.editFace(),rad);
 c.outline(pad(r,.7f),p.glassInk(),rad-.7f,p.contrast?1.5f:1.f,p.contrast?1.f:p.dark?.21f:.14f);
}
