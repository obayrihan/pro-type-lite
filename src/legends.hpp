#pragma once
#include "keyboard3d.hpp"

namespace ui::board {
// Legends stay vector-sharp at the Windows display scale. Anchor them to the
// projected face, using the original Pro Type's primary-over-secondary print.
inline void legend(Draw& d,const keys::Key& k,Rect r) {
    constexpr Color fg=0x7b2fbe;
    constexpr Color secondary=0x9b63cc;
    const float x=r.x+r.w/2,y=r.y+r.h/2;
    const int v=k.code;
    const bool compact=d.scale<.88f || r.h<25;
    const float offset=r.h<25?2.3f:std::min(6.5f,r.h*.214f);
    Rect main=r.offset(0,-offset),sub=r.offset(0,std::min(7.f,r.h*.22f));
    if(v==VK_SPACE) {
        d.line(x-10,y-offset,x+10,y-offset,fg,1.35f,.76f);
        return;
    }
    if(v==VK_LWIN) {
        for(int i=0;i<4;i++)
            d.box({x-5.3f+(i%2)*5.85f,y-11.f+(i/2)*5.85f,4.9f,4.9f},.12f,fg);
        return;
    }
    if(v==VK_APPS) {
        d.border({x-4.8f,y-11,9.6f,10},.8f,fg,1.15f);
        for(int i=0;i<3;i++) d.line(x-2.6f,y-8.3f+i*2.35f,x+2.6f,y-8.3f+i*2.35f,fg);
        return;
    }
    if(v>=VK_F1 && v<=VK_F12) {
        constexpr int icons[]={0xe74f,0xe993,0xe995,0xe715,0xe72c,0xe892,0xe768,0xe893,0xe8ef,0xe7f8,0xe738,0xe706};
        d.text(k.label,main,10.8f,fg,400,Center,3);
        if (!compact) d.icon(icons[v-VK_F1],sub,9.4f,secondary);
        return;
    }
    wstring a=k.label,b;
    if(v>='0'&&v<='9') b=wstring(1,L")!@#$%^&*("[v-'0']);
    if(v>=VK_NUMPAD0&&v<=VK_NUMPAD9) {
        constexpr const wchar_t* alt[]={L"ins",L"end",L"↓",L"pg dn",L"←",L"",L"→",L"home",L"↑",L"pg up"};
        b=alt[v-VK_NUMPAD0];
    }
    if (v==VK_BACK) {
        float at=y-6;
        d.line(x-9,at,x+9,at,fg,1.15f);
        for(float t:{-1.f,1.f}) d.line(x-9,at,x-5,at+t*3.55f,fg,1.15f);
        return;
    }
    if(v>=VK_LEFT && v<=VK_DOWN) {
        float dx=(v==VK_LEFT?-1.f:v==VK_RIGHT?1.f:0.f),dy=(v==VK_UP?-1.f:v==VK_DOWN?1.f:0.f);
        for(float t:{-1.f,1.f}) d.line(x+dx*2,y-5+dy*2,x-dx*2+dy*t*4,y-5-dy*2+dx*t*4,fg,1.4f);
        return;
    }
    switch(v) {
    case VK_OEM_3: a=L"\x60"; b=L"~"; break;
    case VK_OEM_MINUS: b=L"_"; break;
    case VK_OEM_PLUS: b=L"+"; break;
    case VK_OEM_4: b=L"{"; break;
    case VK_OEM_6: b=L"}"; break;
    case VK_OEM_5: b=L"|"; break;
    case VK_OEM_1: b=L":"; break;
    case VK_OEM_7: b=L"\""; break;
    case VK_OEM_COMMA: b=L"<"; break;
    case VK_OEM_PERIOD: b=L">"; break;
    case VK_OEM_2: b=L"?"; break;
    case VK_SNAPSHOT: a=L"prt sc"; b=L"sys rq"; break;
    case VK_SCROLL: a=L"scr lk"; break;
    case VK_PRIOR: a=L"pg up"; break;
    case VK_NEXT: a=L"pg dn"; break;
    case VK_NUMLOCK: a=L"num lk"; break;
    case VK_DECIMAL: b=L"del"; break;
    case VK_CAPITAL: a=L"caps"; break;
    case VK_PAUSE: a=L"pause"; break;
    default:
        if(a.size()>1) for(auto& c:a) c=wchar_t(towlower(c));
    }
    const float size=a.size()==1?14.f:k.w>=1.45f?11.8f:a.size()>=5?9.8f:11.f;
    d.text(a,k.h>1?r:main,size-.6f,fg,400,Center,3);
    if(!b.empty() && r.h>=25 && (!compact || b.size()==1))
        d.text(b,sub,b.size()==1?9.8f:8.6f,b.size()>1?fg:secondary,400,Center,3);
    if(r.h>=25 && (v=='F' || v=='J' || v==VK_NUMPAD5)) {
        d.line(x-4,y+10,x+4,y+10,0x9aa4ad,1.6f);
        d.line(x-4,y+9,x+4,y+9,0x737d87,1.f,.7f);
    }
    if(v==VK_PAUSE && !compact) d.icon(0xe708,sub,9.f,secondary);
}

inline constexpr std::array<int,3> lockKeys{VK_CAPITAL,VK_NUMLOCK,VK_SCROLL};
using LockLights=std::array<bool,lockKeys.size()>;

inline LockLights readLockLights() {
    LockLights lights{};
    for(size_t i=0;i<lights.size();++i) lights[i]=(GetKeyState(lockKeys[i])&1)!=0;
    return lights;
}

inline void marks(Draw& d,const Camera& cam,const LockLights& lights) {
    // Thin, spaced lettering in the gap between the nav cluster and arrows.
    auto p=cam.project(16.87f,3.83f,.01f);
    // Keep the print in the exposed part of the plate as the up arrow rises.
    const auto edge=cam.project(16.87f,4.40f,.69f);
    p.y=std::min(p.y,edge.y-6);
    const Color metal=0x5c6269;
    auto stroke=[&](float x,float y,float a,float b) {
        d.line(p.x+x,p.y+cam.c*y,p.x+a,p.y+cam.c*b,metal,1.15f);
    };
    for(float x:{-34.f,26.f}) {
        stroke(x,5,x,-5); stroke(x,-5,x+6,-5); stroke(x+6,-5,x+8,-3.3f);
        stroke(x+8,-3.3f,x+8,-1.7f); stroke(x+8,-1.7f,x+6,0);
        stroke(x+6,0,x,0); stroke(x+4,0,x+8,5);
    }
    stroke(-19,5,-15,-5); stroke(-15,-5,-11,5);
    stroke(-4,-5,4,-5); stroke(4,-5,-4,5); stroke(-4,5,4,5);
    for(float y:{-5.f,0.f,5.f}) stroke(11,y,19,y);
    for(int i=0;i<3;i++) {
        const auto lamp=cam.project(19.74f+i,.43f-.41f*cam.s,.01f);
        const bool on=lights[i];
        d.circle(lamp.x,lamp.y+.8f,3.2f,0xffffff,.75f);
        d.circle(lamp.x,lamp.y,3,0x646d72);
        d.circle(lamp.x,lamp.y,2.4f,0x252a30);
        if(on) {
            for(int j=10;j>2;--j) d.circle(lamp.x,lamp.y,float(j),0xe2fbff,.08f);
            d.circle(lamp.x,lamp.y,2.45f,0xffffff);
        }
        if(cam.degrees<36)
            d.text(i==0?L"A":i==1?L"1":L"S",{lamp.x-11,lamp.y+7,22,17},10.2f,metal,400,Center,3);
    }
}
}
