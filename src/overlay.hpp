#pragma once
#include "view.hpp"

namespace ui {
inline void View::overlay() {
    const bool pick=modal==Modal::Source || modal==Modal::Target;
    const bool clear=modal==Modal::Clear;
    const float w=pick?826.f:610.f;
    const float h=pick?546.f:clear?212.f:modal==Modal::Details?482.f:474.f;
    const Rect box{(width-w)/2,(height()-h)/2,w,h};
    const float x=box.x+28, y=box.y, right=box.x+w-28;
    d.panel(box,sheetRadius,true);
    wstring title=modal==Modal::Details?L"Device details":modal==Modal::Settings?L"Preferences":
        clear?L"Remove all mappings?":modal==Modal::Source?L"Choose a source key":L"Choose a destination";
    d.text(title,{x,y+17,505,42},23,ink,600);
    closeButton(right-31,y+22);
    d.line(x,y+76,right,y+76,stroke);
    if (clear) {
        d.text(L"This will turn off remapping and delete all saved assignments.",{x,y+89,550,33},15,muted);
        button(Cancel,{right-283,y+149,108,39},L"Cancel");
        button(ConfirmClear,{right-160,y+149,160,39},L"Remove all",0xe74d,false,true,true);
    } else if (modal==Modal::Settings) {
        d.text(L"Open at sign-in",{x,y+90,330,32},16,ink,600);
        d.text(L"Start out of the way, in the tray or on the taskbar.",{x,y+119,460,23},14,muted);
        toggle(Startup,right,y+116,startWithWindows);
        d.line(x,y+162,right,y+162,stroke);
        d.text(L"Close button keeps running in the tray",{x,y+172,460,28},16,ink,600);
        d.text(L"Mappings stay active. Exit from the tray icon.",{x,y+201,460,23},14,muted);
        toggle(CloseToTray,right,y+198,config.tray);
        d.line(x,y+234,right,y+234,stroke);
        d.text(L"Low battery alert",{x,y+247,330,30},16,ink,600);
        d.text(L"Flash the taskbar once when the battery reaches this level.",{x,y+273,550,27},14,muted);
        int i=0;
        for (int level:{0,10,15,20,25}) {
            button(Threshold+level,{x+i*95,y+311,84,36},level?std::to_wstring(level)+L"%":L"Off",
                   0,level==config.warning);
            ++i;
        }
        d.line(x,y+368,right,y+368,stroke);
        d.text(L"Saved mappings",{x,y+382,315,30},16,ink,600);
        d.text(L"Stored only on this PC.",{x,y+409,310,25},14,muted);
        button(ClearAll,{right-153,y+393,153,41},L"Remove all",0xe74d,false,!config.rules.empty(),true);
    } else if (modal==Modal::Details) {
        auto row=[&](float offset,const wchar_t* name,const wstring& value,Color color=ink,bool fixed=false) {
            d.text(name,{x,y+offset,164,29},14,muted);
            d.text(value,{x+166,y+offset,388,29},fixed?14.f:14.5f,color,500);
        };
        row(91,L"Model",device.bluetooth?L"Razer Pro Type  ·  Bluetooth":L"Razer Pro Type  ·  2.4 GHz");
        row(125,L"Source",device.bluetooth?L"Windows Bluetooth":L"1532:0249   /   MI_00   /   HID",ink,!device.bluetooth);
        row(159,L"Status",device.status(),device.online()?accent:danger);
        wstring level=device.online() && device.bluetooth?std::to_wstring(device.level)+L"%":
            device.online()?std::to_wstring(device.battery[10])+L" / 255   →   "+
            std::to_wstring(device.level)+L"%   ·   "+device.powerText():L"Unavailable";
        row(193,L"Battery",level);
        row(227,L"Last check",device.clock()+(device.error?L"   ·   Windows error "+std::to_wstring(device.error):L""));
        if (!device.bluetooth) {
            d.line(x,y+271,right,y+271,stroke);
            row(285,L"Level  ·  07 80",protype::summary(device.battery,protype::Query::Level),muted,true);
            row(320,L"Power  ·  07 84",protype::summary(device.power,protype::Query::Charging),muted,true);
            d.text(L"Replies show the header, two data bytes and checksum.",{x,y+359,550,22},13,muted);
        }
        d.text(wstring(L"Pro Type Lite 1.0   ·   ")+d.familyName()+L"   ·   Updates every minute",
               {x,y+408,387,45},13,muted);
        button(Refresh,{right-155,y+410,155,41},reading?L"Checking…":L"Refresh",0xe72c,true,!reading);
    } else if (pick) {
        for (int g=0;g<keys::GroupCount;++g) {
            Rect r{x,y+93+g*43.f,195,39};
            controls.push_back({Category+g,r});
            bool selected=g==category;
            if (selected||active(Category+g)) d.box(r,controlRadius,selected?theme.selection:hover);
            d.text(keys::groups[g],r.offset(12,0),14,selected?accent:ink,selected?600:400);
        }
        d.line(x+217,y+94,x+217,y+h-29,stroke);
        if (modal==Modal::Target) {
            button(ChooseApp,{x,y+440,194,36},L"Open an app…",0xe8a7);
            button(DisableKey,{x,y+484,194,36},L"Disable key",0xe711,false,true,true);
        }
        std::vector<const keys::Key*> items;
        for (const auto& k:keys::all) if (k.code && k.group==category) items.push_back(&k);
        if (category==keys::Letters) {
            std::sort(items.begin(),items.end(),[](auto a,auto b){return a->code < b->code;});
        }
        int i=0;
        for (auto k:items) {
            const bool selected=k->code==(modal==Modal::Source ? source:target);
            Rect r{x+239+(i%3)*180.f,y+94+(i/3)*47.f,170,39};
            button(Option+k->code,r,k->name,0,selected);
            ++i;
        }
    }
}
}
