#pragma once
#include "Draw.h"
#include "Motion.h"
#include "ControlMotion.h"
namespace glass::ui {
struct Compact {
    static constexpr float margin=12, diameter=48, gap=8, addressWidth=213;
    static constexpr float fieldPadding=16;
    static constexpr float inset(float clientHeight){return clientHeight<560?12.f:16.f;}
    static constexpr float total=2*margin+2*(diameter+gap)+addressWidth;
    static constexpr FRect back{12,12,60,60},field{68,12,281,60},tabs{289,12,337,60};
    static constexpr FRect left{68,12,116,60},center{116,12,233,60},right{233,12,281,60};
    static constexpr float high=72;
    static constexpr FRect edit{82,21,267,51};
};
enum ButtonId : int {
    Back=101,PageButton=102,Address=103,Refresh=104,ShowTabs=105,Edit=106,PanelEdit=107,
    Next=110,Reload,NewTab,Reopen,Overview,Menu,CloseTab,AllClose,AddWindow,PrivateWindow,
    History,Bookmarks,Downloads,SettingsPanel,Find,ZoomDown,ZoomUp,ZoomReset,Print,Full,
    Star,CopyAddress,SiteData,Permission,ForgetPermissions,SearchSetting,ThemeSetting,MaterialSetting,
    RestoreSetting,MotionSetting,AskSetting,ClearHistory,Accept,Reject,PrevMatch,NextMatch,Go,
    Retry,FolderSet,PanelBack,ReturnPage,PanelUp,PanelDown,SessionList,CloseSession,
    ModeNormal,ModePrivate,HidePanel,NewPrivateTab,BookmarkFolder,PanelMenu,StopDownload,RetryDownload,
    MoreTabs,PreviousTab,NextTab,MoveLeft,MoveRight,CloseWindow,Home,Zoom,Escape,ActivateVoice,PageInfo,
    SizeSetting,MoveGroup,SaveGroup,Transparency,AccountList,NewAccount,CreateAccount,
    RenameAccount,SaveName,PrivacySettings,PasswordSetting,AutofillSetting,ClearPasswords,
    ClearAutofill,ExtraActions,PictureInPicture,NewGroup,RuntimeCheck,FirstOption=510,FirstItem=1000,FirstExtra=8000,FirstMore=15000
};
struct DockState {
    Str text;
    bool home{},loading{},failed{},editing{},secure{},isPrivate{},canBack{},voice{};
    int focused{},pressed{};
    float progress{},compact{},lift{},pullX{},pullY{},editAmount{};
    float grabX=174.5f,grabY=36;
    int pulled{};
    float fontScale=1;
    bool search{};
    bool operator==(const DockState&) const=default;
};
struct Outline {
    FRect back,field,tabs;
    float sideScale=1,iconAlpha=1;
};
struct Morph {
    FRect original{},face{};
    Pt source{};
    float radius{},alpha=1,ink=1,junction=0,gravity=0;
    float axisX=1,axisY=1;
    FRect map(FRect r)const{
        return {face.left+(r.left-original.left)*axisX,face.top+(r.top-original.top)*axisY,
                face.left+(r.right-original.left)*axisX,face.top+(r.bottom-original.top)*axisY};
    }
};
Morph sheetGeometry(const SheetMotion& motion,FRect target,Pt source,bool attach);
void refractSheet(Canvas& c,const SheetMotion& motion,const Morph& form,const Palette& palette,bool home);
void healDock(Canvas& c,const DockState& s,float strength,int origin,const Palette& palette,bool home);
Outline geometry(const DockState& s);
void refractControl(Canvas& c,const DockState& s,Material mode,bool restImage=false);
// Same native dock volume deformation on independently placed glass controls.
FRect stretchControl(FRect base,const DockState& state);
void refractCapsule(Canvas& c,FRect face,FRect rest,const DockState& state,Material mode,bool restImage=false);
void drawDock(Canvas& canvas,const Palette& p,const DockState& state);
enum class Style {plain,quick,setting,toggle,slider,profile,choice};
struct Row {
    int command{};
    Icon icon{};
    Str text,detail;
    bool danger{},enabled=true,checked{};
    int extra{};
    Icon extraIcon=Icon::close;
    FRect r{};
    const Bitmap* favicon{};
    const Bitmap* preview{};
    bool submenu{};
    float want{};
    int secondary{};
    Icon secondaryIcon=Icon::none;
    Style style=Style::plain;
    Color accent{};
    float value{};
    controls::Pose lens{};
};
void drawLens(Canvas& c,const Palette& p,FRect track,const controls::Pose& pose,bool toggle,bool enabled);
struct Sheet {
    float w=251,h=0,scale=1,measuredWidth=-1,measuredLimit=-1,measuredText=-1;
    std::vector<Row> rows;
    Str title,fieldHint,description;
    int focus{},pressed{};
    float scroll{},maxScroll{},visibleTop{},visibleBottom{};
    bool prompt{},tabMenu{},groupMenu{},gallery{},preferences{},hasBack{},header{},pageMenu{};
    FRect backButton{},closeButton{};
    FRect sliderTrack()const;
    FRect switchTrack(const Row& row)const;
    void drawPreferences(Canvas& c,const Palette& p)const;
    int columns{};
    FRect itemArea(const Row& row)const;
    void layoutGallery(float maxHeight);
    void drawGallery(Canvas& c,const Palette& p)const;
    float textFactor=1;
    static constexpr float border=26;
    FRect area{},input{};
    Row& add(int id,Icon icon,const Str& name,const Str& detail={},bool danger=false,bool enabled=true);
    void separator();
    void layout(Canvas& c,float maxHeight);
    void reveal(int command);
    void draw(Canvas& c,const Palette& p,bool home,const Morph* form=nullptr,
              bool inkOnly=false,ID2D1Bitmap* ink=nullptr) const;
};
Str countTabs(size_t count);
void fillTabMenu(Sheet& sheet,size_t count,bool privateMode,bool verified,bool canReopen);
} // namespace glass::ui
