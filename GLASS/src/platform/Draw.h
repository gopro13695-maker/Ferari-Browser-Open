#pragma once
#include "core/Model.h"
#include <windows.h>
#include <wrl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <map>
#include <array>
namespace glass::ui {
using Microsoft::WRL::ComPtr;
using Color=unsigned;
// Helly brand: exact coral is retained for identity, progress and large shapes.
inline constexpr Color brandCoral=0xff3634;
inline constexpr Color accentCoral=0xff5149; // Shared interactive color.
using FRect=D2D1_RECT_F;
using Pt=D2D1_POINT_2F;
inline FRect box(float x,float y,float w,float h){return {x,y,x+w,y+h};}
inline FRect pad(FRect r,float n){return {r.left+n,r.top+n,r.right-n,r.bottom-n};}
inline float midX(FRect r){return (r.left+r.right)*.5f;}
inline float midY(FRect r){return (r.top+r.bottom)*.5f;}
inline float width(FRect r){return r.right-r.left;}
inline float height(FRect r){return r.bottom-r.top;}
inline bool hit(FRect r, float x, float y){return x>=r.left && x<r.right && y>=r.top && y<r.bottom;}
enum class Icon { none, logo, back, forward, reload, close, search, add, minus, panel, more, star, marked,
    globe, history, file, download, gear, theme, glass, opaque, palette, folder, tabs, arrow, lock, warn,
    privateMode, secure, check, up, down, print, full, clear, cancel, mute, audio, pause, play, restore,
    link, moveLeft, moveRight, expand, permission, copy, pin, pageMenu, microphone,
    hand, phone, group, newTab, privateTab, dismiss, person, key, contrast, picture,
    send, stop, eye, eyeSlash, compose, chevronBack, bolt, multitask, count };
// Semantic system glyphs adapt to the theme; colored actions retain their own ink.
struct SymbolPaint {
    Color color;
    bool shadow;
    constexpr SymbolPaint(Color rgb,bool shade=false):color(rgb),shadow(shade){}
};
struct Palette {
    Color base,paper,ink,muted,focus,line,wash,danger,deep;
    bool dark{},contrast{};
    Material mode{};
    int transparency=72;
    bool operator==(const Palette&) const=default;
    // Text and controls share semantic brand tokens; contrast mode keeps OS colors.
    SymbolPaint glassIcon()const{return {contrast||!dark?ink:0xffffff,false};}
    Color glassInk()const{return contrast||!dark?ink:0xffffff;}
    Color editFace()const{return paper;}
    Color accentFill() const;
    Color accentInk() const;
    Color onAccent() const;
    Color accentOnGlass() const;
    static Palette get(const Settings& settings, bool privateWindow=false);
};
struct Bitmap {
    std::vector<unsigned char> bgra;
    UINT w{},h{};
    bool load(IStream* stream,bool thumbnail=false);
};
Color mix(Color first,Color second,float f);
RECT pixel(FRect r,float dpi);
bool motion(const Settings& settings);
float textScale();
const wchar_t* typeface();
unsigned localSymbolCount(); // zero unless the verified local font loads
unsigned localRenderedSymbolCount(bool compact=false); // actual local outline renders (test diagnostics)
struct Canvas {
    HDC dc{};
    HBITMAP buffer{};
    unsigned* pixels{};
    HGDIOBJ old{};
    bool alpha{};
    UINT w{},h{};
    float scale=1;
    float inkOpacity=1;
    ComPtr<ID2D1DCRenderTarget> rt;
    ComPtr<ID2D1SolidColorBrush> brush;
    ComPtr<ID2D1StrokeStyle> roundStroke;
    std::map<int,ComPtr<IDWriteTextFormat>> formats;
    struct Shadow {FRect rect;float radius,extent;bool menu;};
    std::vector<Shadow> shadows;
    void shade();
    Canvas()=default;
    Canvas(const Canvas&)=delete;
    ~Canvas();
    void release();
    bool begin(UINT pxWidth,UINT pxHeight,float factor,bool layered=false);
    bool end();
    void blit(HDC target,int x,int y,int cx,int cy,int sourceX,int sourceY) const;
    ID2D1SolidColorBrush* ink(Color c,float alpha=1);
    void rect(FRect r, Color c,float radius=0,float alpha=1);
    void outline(FRect r, Color c,float radius=0,float size=1,float alpha=1);
    void circle(float x,float y,float radius, Color c, float stroke=0,float alpha=1);
    void line(float x,float y,float x2,float y2,Color c,float weight=1,float alpha=1);
    void gradient(FRect r,float radius,Pt a,Pt b,const std::vector<D2D1_GRADIENT_STOP>& stops,float stroke=0);
    void image(FRect r,const Bitmap& icon);
    void thumbnail(FRect r,const Bitmap& icon,float radius);
    float text(const Str& s,FRect r,float size,Color c,int weight=400,int align=0,bool wrap=false,
               size_t emphasized=0,bool measure=false);
    void symbol(Icon i, float x,float y, SymbolPaint c,float size=20);
    void logo(float x,float y,float size);
    void surface(FRect field,const Palette& p,bool panel,bool home,float k);
    void compactIcon(Icon i,float x,float y,float k,SymbolPaint c,float alpha=1);
};
} // namespace glass::ui
