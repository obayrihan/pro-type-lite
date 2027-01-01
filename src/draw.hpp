#pragma once
#include <windows.h>
#include <d2d1.h>
#include <dwrite_3.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

namespace ui {
using Color = unsigned;
using std::wstring;
struct Theme {
    Color bg, surface, hover, stroke, ink, muted, faint, accent, accentHover,
        onAccent, lilac, danger, caution, connected, selection, pressed, track;
};
inline constexpr Theme lightTheme{0xf3f3f3,0xffffff,0xe7e7e7,0xdcdcdc,0x1b1b1b,0x5c5c5c,0x8a8a8a,
    0x005fb8,0x196ebf,0xffffff,0x7a4fa3,0xc42b1c,0x9d5d00,0x0f7b0f,0xdcebf8,0xd4d4d4,0x868686};
inline constexpr Theme darkTheme{0x202020,0x2b2b2b,0x383838,0x3d3d3d,0xffffff,0xc5c5c5,0x8a8a8a,
    0x60cdff,0x7ad6ff,0x00344f,0xc9a0f0,0xff99a4,0xfce100,0x6ccb5f,0x173a4d,0x454545,0x6e6e6e};
// The active palette. Light until the window reads the Windows setting.
inline Theme theme=lightTheme;
inline const Color &bg=theme.bg, &surface=theme.surface, &hover=theme.hover, &stroke=theme.stroke,
    &ink=theme.ink, &muted=theme.muted, &faint=theme.faint, &accent=theme.accent,
    &onAccent=theme.onAccent, &lilac=theme.lilac, &danger=theme.danger, &caution=theme.caution,
    &connected=theme.connected;
constexpr float controlRadius=4, sheetRadius=8;
constexpr float width = 1104, minHeight = 662;
enum Align { Left, Center, Right };
struct Rect {
    float x,y,w,h;
    D2D1_RECT_F bounds() const { return {x,y,x+w,y+h}; }
    Rect inset(float n) const { return {x+n,y+n,w-2*n,h-2*n}; }
    Rect offset(float dx,float dy) const { return {x+dx,y+dy,w,h}; }
    bool contains(float px, float py) const {
        return px>=x && px<x+w && py>=y && py<y+h;
    }
};

template<class T> void clear(T*& ptr) { if (ptr) { ptr->Release(); ptr=nullptr; } }
class Draw {
    ID2D1Factory* factory = nullptr;
    IDWriteFactory* dw = nullptr;
    IDWriteInMemoryFontFileLoader* loader = nullptr;
    IDWriteFontCollection1* privateFonts = nullptr;
    IDWriteFontCollection1* keyFonts = nullptr;
    const wchar_t* body = L"Segoe UI";
    const wchar_t* display = L"Segoe UI";
    const wchar_t* mono = L"Consolas";
    const wchar_t* symbols = L"Segoe MDL2 Assets";
    static bool has(IDWriteFontCollection* collection,const wchar_t* family) {
        BOOL exists=FALSE;
        UINT32 index=0;
        return collection && SUCCEEDED(collection->FindFamilyName(family,&index,&exists)) && exists;
    }
    // Let DirectWrite map the local variable font from disk. There is no system
    // installation and no copy of this user-supplied font in the executable.
    bool loadSF(const wstring& path) {
        if (GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES) return false;
        IDWriteFactory5* advanced=nullptr;
        IDWriteFontFile* file=nullptr;
        IDWriteFontSetBuilder1* builder=nullptr;
        IDWriteFontSet* set=nullptr;
        bool ok=SUCCEEDED(dw->QueryInterface(IID_PPV_ARGS(&advanced))) &&
            SUCCEEDED(dw->CreateFontFileReference(path.c_str(),nullptr,&file)) &&
            SUCCEEDED(advanced->CreateFontSetBuilder(&builder)) &&
            SUCCEEDED(builder->AddFontFile(file)) &&
            SUCCEEDED(builder->CreateFontSet(&set)) &&
            SUCCEEDED(advanced->CreateFontCollectionFromFontSet(set,&privateFonts)) &&
            has(privateFonts,L"SF Pro");
        clear(set); clear(builder); clear(file); clear(advanced);
        if (!ok) clear(privateFonts);
        return ok;
    }
    bool userFont() {
        wchar_t exe[32768]{};
        GetModuleFileNameW(nullptr,exe,32768);
        wstring path(exe);
        if (loadSF(path.substr(0,path.find_last_of(L'\\')+1)+L"SF-Pro.ttf")) return true;
        PWSTR downloads=nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_Downloads,0,nullptr,&downloads))) return false;
        path=downloads;
        CoTaskMemFree(downloads);
        return loadSF(path+L"\\SF-Pro.ttf");
    }
    // Load the fallback from this executable only. No font installation or network access.
    bool loadEmbedded(int first,int last,const wchar_t* name,IDWriteFontCollection1*& fonts) {
        IDWriteFactory5* advanced=nullptr;
        if (FAILED(dw->QueryInterface(IID_PPV_ARGS(&advanced)))) return false;
        IDWriteFontSetBuilder1* builder=nullptr;
        IDWriteFontSet* set=nullptr;
        bool ok=loader || (SUCCEEDED(advanced->CreateInMemoryFontFileLoader(&loader)) &&
                SUCCEEDED(dw->RegisterFontFileLoader(loader)));
        ok=ok && SUCCEEDED(advanced->CreateFontSetBuilder(&builder));
        auto module=GetModuleHandleW(nullptr);
        for (int id=first;ok && id<=last;++id) {
            HRSRC res=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
            if (!res) { ok=false; break; }
            auto data=LockResource(LoadResource(module,res));
            IDWriteFontFile* file=nullptr;
            ok=data && SUCCEEDED(loader->CreateInMemoryFontFileReference(dw,data,
                SizeofResource(module,res),nullptr,&file)) && SUCCEEDED(builder->AddFontFile(file));
            clear(file);
        }
        ok=ok && SUCCEEDED(builder->CreateFontSet(&set)) &&
            SUCCEEDED(advanced->CreateFontCollectionFromFontSet(set,&fonts)) && has(fonts,name);
        clear(set); clear(builder); clear(advanced);
        if (!ok) clear(fonts);
        return ok;
    }
    void chooseFonts() {
        loadEmbedded(205,206,L"Titillium Web",keyFonts);
        IDWriteFontCollection* system=nullptr;
        dw->GetSystemFontCollection(&system);
        if (has(system,L"Segoe Fluent Icons")) symbols=L"Segoe Fluent Icons";
        if (has(system,L"SF Mono")) mono=L"SF Mono";
        if (userFont()) {
            body=display=L"SF Pro";
            clear(system);
            return;
        }
        bool found=false;
        for (auto name : {L"SF Pro Text",L"SF Pro",L"SF Pro Display",L"SF UI Text",
                          L"SF UI Display",L"San Francisco"}) {
            if (has(system,name)) { body=display=name; found=true; break; }
        }
        if (has(system,L"SF Pro Display")) display=L"SF Pro Display";
        if (!found && has(system,L"Segoe UI Variable Text")) {
            body=display=L"Segoe UI Variable Text";
            if (has(system,L"Segoe UI Variable Display")) display=L"Segoe UI Variable Display";
        } else if (!found && loadEmbedded(201,203,L"Inter",privateFonts)) body=display=L"Inter";
        clear(system);
    }
    ID2D1DCRenderTarget* windowTarget = nullptr;
    ID2D1RenderTarget* target = nullptr;
    ID2D1SolidColorBrush* paint = nullptr;
    std::map<int,IDWriteTextFormat*> formats;
    ID2D1Bitmap* model=nullptr;
    void reset() {
        clear(model); clear(paint); clear(windowTarget); target=nullptr;
    }
    ID2D1SolidColorBrush* color(Color c,float alpha=1) {
        paint->SetColor(D2D1::ColorF(c,alpha));
        return paint;
    }
public:
    float scale = 1, left = 0, top = 0, height = 720;
    ~Draw() {
        for (auto& f:formats) clear(f.second);
        reset(); clear(factory); clear(privateFonts); clear(keyFonts);
        if (loader) dw->UnregisterFontFileLoader(loader);
        clear(loader); clear(dw);
    }
    bool init() {
        bool ok=SUCCEEDED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,&factory))
            && SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                                            reinterpret_cast<IUnknown**>(&dw)));
        if (ok) chooseFonts();
        return ok;
    }
    const wchar_t* familyName() const { return body; }
    const wchar_t* legendFamily() const { return keyFonts?L"Titillium Web":body; }
    void size(float w,float h) {
        scale = std::max(.01f,std::min(w/width, h/minHeight));
        height = std::min(h/scale,900.f);
        left = (w-width*scale)*.5f;
        top = (h-height*scale)*.5f;
    }
    bool begin(HDC dc, RECT client) {
        if (!target) {
            auto props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
            if (FAILED(factory->CreateDCRenderTarget(&props,&windowTarget))) return false;
            target=windowTarget;
            if (FAILED(target->CreateSolidColorBrush(D2D1::ColorF(0u),&paint))) { reset(); return false; }
        }
        if (FAILED(windowTarget->BindDC(dc,&client))) return false;
        size(float(client.right),float(client.bottom));
        target->BeginDraw();
        target->SetTransform(D2D1::Matrix3x2F(scale,0,0,scale,left,top));
        target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
        target->Clear(D2D1::ColorF(bg));
        return true;
    }
    bool end() {
        if (SUCCEEDED(target->EndDraw())) return true;
        reset();
        return false;
    }
    void idle() { reset(); }
    D2D1_MATRIX_3X2_F pushObject(float factor,float x,float y) {
        D2D1_MATRIX_3X2_F current{};
        target->GetTransform(&current);
        target->SetTransform(D2D1::Matrix3x2F(factor,0,0,factor,x,y)*current);
        return current;
    }
    void restore(const D2D1_MATRIX_3X2_F& matrix) { target->SetTransform(matrix); }
    void backdrop() { target->Clear(D2D1::ColorF(bg)); }
    // A flat panel. Only modal sheets get a shadow.
    void panel(Rect r,float radius,bool sheet=false) {
        if (sheet) for(int i=4;i>=1;--i)
            box(r.offset(0,2.f*i).inset(-1.f*i),radius+i,0x000000,.035f);
        box(r,radius,surface);
        border(r,radius,stroke);
    }
    void bitmap(Rect r,UINT w,UINT h,const unsigned* data,bool changed) {
        const auto size=D2D1::SizeU(w,h);
        const auto format=D2D1::BitmapProperties(D2D1::PixelFormat(
            DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        if (!model) target->CreateBitmap(size,data,w*4,format,&model);
        else if (changed) model->CopyFromMemory(nullptr,data,w*4);
        if (model) target->DrawBitmap(model,r.bounds());
    }
    void box(Rect r, float rad, Color c, float alpha=1) {
        target->FillRoundedRectangle({r.bounds(),rad,rad},color(c,alpha));
    }
    void border(Rect r, float rad, Color c, float thickness=1, float alpha=1) {
        target->DrawRoundedRectangle({r.bounds(),rad,rad},color(c,alpha),thickness);
    }
    void gradient(Rect r, float rad, Color a, Color b,float firstAlpha=1,float lastAlpha=1) {
        const D2D1_GRADIENT_STOP stops[] = {{0,D2D1::ColorF(a,firstAlpha)},{1,D2D1::ColorF(b,lastAlpha)}};
        ID2D1GradientStopCollection* colors=nullptr;
        ID2D1LinearGradientBrush* brush=nullptr;
        if (SUCCEEDED(target->CreateGradientStopCollection(stops,2,&colors)))
            target->CreateLinearGradientBrush({{r.x,r.y},{r.x,r.y+r.h}},colors,&brush);
        if (brush) target->FillRoundedRectangle({r.bounds(),rad,rad},brush);
        else box(r,rad,a);
        clear(brush); clear(colors);
    }
    void line(float x1,float y1,float x2,float y2,Color c,float weight=1,float alpha=1) {
        target->DrawLine({x1,y1},{x2,y2},color(c,alpha),weight);
    }
    void circle(float x,float y,float radius, Color c,float alpha=1) {
        target->FillEllipse({{x,y},radius,radius},color(c,alpha));
    }
    void text(const wstring& s, Rect r,float font,Color c,int weight=400,Align align=Left,
              int family=0) {
        if (s.empty()) return;
        auto& format = formats[(family*1000+weight)*1000+int(font*10)];
        if (!format) {
            const wchar_t* face = family==3 ? legendFamily() : family==1 ? symbols : family==2 ? mono : font>=20 ? display : body;
            IDWriteFontCollection* collection=family==3 && keyFonts ? keyFonts : family==0 || family==3 ? privateFonts : nullptr;
            if (FAILED(dw->CreateTextFormat(face,collection,DWRITE_FONT_WEIGHT(weight),
                    DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,font,L"en-US",&format))) return;
            format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        format->SetTextAlignment(align==Left ? DWRITE_TEXT_ALIGNMENT_LEADING :
            align==Right ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_CENTER);
        target->DrawText(s.c_str(),UINT(s.size()),format,r.bounds(),color(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void icon(int glyph,Rect r, float font,Color c) {
        text(wstring(1,wchar_t(glyph)),r,font,c,400,Center,1);
    }
};
}
