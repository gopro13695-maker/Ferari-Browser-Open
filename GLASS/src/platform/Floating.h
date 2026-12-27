#pragma once
#include "Backdrop.h"
#include "Compact.h"
#include <functional>
#include <map>
#include <vector>
namespace glass::ui {
struct Button {
    int id;
    FRect rect;
    Str name;
    bool enabled=true;
};
struct Floating {
    static constexpr UINT_PTR HoldTimer=0x613;
    HWND owner{},h{};
    Backdrop backing;
    bool sharedBacking{};
    // Screen pixels. All nested menu shapes share this window's backdrop.
    std::vector<std::pair<FRect,float>> underlays;
    Canvas canvas;
    bool glass{},visible{},panel{},keyboard{},passThrough{},panning{};
    int focus{},pressed{};
    POINT dragStart{},pointer{};
    float pressure=1;
    RECT bounds{};
    float scale=1,priorScale=1;
    BYTE opacity=255;
    ULONGLONG pressedAt{};
    std::map<int,HWND> controls;
    std::vector<Button> buttons;
    std::function<void(int,bool)> invoke;
    std::function<void(int,POINT)> longPress;
    std::function<bool(int,POINT)> touch;
    std::function<void(POINT)> motion;
    std::function<void(POINT,bool)> lifted;
    bool tracking{};
    void cancelTouch();
    std::function<void(int,int)> drag;
    std::function<void()> changed,dragged;
    std::function<void(bool)> pan;
    std::function<void(Canvas&)> optics;
    std::function<void(int)> wheel;
    std::function<void(bool)> activated;
    std::vector<unsigned> rest;
    ComPtr<ID2D1Bitmap> ink,plate;
    Material restMode{};
    bool reused{},captureRest{};
    void invalidate(){rest.clear();ink.Reset();plate.Reset();}
    bool create(HWND main,bool menu,bool shared=false);
    bool begin(RECT region,float s,Material& requested,const std::vector<std::pair<FRect,float>>& masks,
               bool cache=false,bool reuse=false);
    bool present(const std::vector<Button>& items,BYTE opacity=255);
    void hide();
    void destroy();
    int at(POINT pt) const;
    void select(int command,bool showRing=true);
    void move(int direction);
    void reset();
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK child(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
};
int editLineHeight(HFONT font);
struct Editor {
    HWND owner{},window{},field{};
    HFONT font{};
    HBRUSH bg{};
    Color background{},ink{};
    int id{},size{},lineHeight{},visibleLines=1;
    RECT placed{};
    BYTE alpha=255;
    void fade(float level);
    Str placeholder;
    static LRESULT CALLBACK editProc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    std::function<void()> onChange;
    std::function<void()> lost;
    bool visible()const{return window && IsWindowVisible(window);}
    // The native EDIT owns keyboard, selection, IME and accessibility.
    // A per-pixel layer presents its ink over the existing glass surface.
    Canvas glyphs;
    bool rendering{},caretOn=true,inkPresented{};
    void renderInk();
    bool multiline{};
    bool create(HWND ownerWindow,int controlId,bool multi=false);
    void show(RECT r,float fontHeight,const Str& text,const Str& hint,Color surface,Color foreground,bool selectAll);
    void reposition(RECT r,float fontHeight,Color surface,Color foreground,int lines=1);
    void hide();
    void destroy();
    Str text() const;
    static LRESULT CALLBACK proc(HWND,UINT,WPARAM,LPARAM);
};
} // namespace glass::ui
