#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <algorithm>

namespace keys {
constexpr int NumpadEnter = 256, Blocked = 257, Limit = 258;
// A destination only, never a source: opens the application stored in the rule.
constexpr int Launch = 258;
using std::wstring;
enum Group { Letters, Numbers, Punctuation, Functions, Controls, Navigation, Numpad, Media, GroupCount };
constexpr const wchar_t* groups[] = {
    L"Letters", L"Numbers", L"Punctuation", L"Function keys",
    L"Controls & modifiers", L"Navigation", L"Numeric keypad", L"Media & browser"
};
struct Key {
    int code;
    wstring label, name;
    Group group;
    float x, y, w, h; // measured in key widths, excluding the case
};

inline std::vector<Key> layout() {
    std::vector<Key> result;
    float x = 0, y = 0;
    auto add = [&](int code, wstring label, Group group, float w = 1, wstring name = {}, float h = 1) {
        result.push_back({code, label, name.empty() ? label : name, group, x, y, w, h});
        x += w;
    };
    auto row = [&](int i, float left = 0.f) { x = left; y = i + .36f; };
    auto letters = [&](const wchar_t* text) {
        for (; *text; ++text) add(*text, wstring(1, *text), Letters);
    };
    add(VK_ESCAPE,L"Esc",Controls,1,L"Escape");
    for (int i = 0; i < 12; ++i) {
        if (i % 4 == 0) x += i == 0 ? 1.f : .5f;
        add(VK_F1+i,L"F"+std::to_wstring(i+1),Functions);
    }
    constexpr float nav = 15.37f, pad = 18.74f;
    x = nav;
    add(VK_SNAPSHOT,L"PrtSc",Navigation,1,L"Print Screen");
    add(VK_SCROLL,L"ScrLk",Navigation,1,L"Scroll Lock");
    add(VK_PAUSE,L"Pause",Navigation);
    row(1);
    add(VK_OEM_3,L"~  " L"\x60",Punctuation,1,L"Grave accent");
    for (int i=1;i<=10;++i) add('0'+i%10,std::to_wstring(i%10),Numbers);
    add(VK_OEM_MINUS,L"−",Punctuation,1,L"Minus");
    add(VK_OEM_PLUS,L"=",Punctuation,1,L"Equals");
    add(VK_BACK,L"Backspace",Controls,2);
    row(2);
    add(VK_TAB,L"Tab",Controls,1.5f);
    letters(L"QWERTYUIOP");
    add(VK_OEM_4,L"[",Punctuation,1,L"Left bracket");
    add(VK_OEM_6,L"]",Punctuation,1,L"Right bracket");
    add(VK_OEM_5,L"\\",Punctuation,1.5f,L"Backslash");
    row(3);
    add(VK_CAPITAL,L"Caps Lock",Controls,1.75f);
    letters(L"ASDFGHJKL");
    add(VK_OEM_1,L";",Punctuation,1,L"Semicolon");
    add(VK_OEM_7,L"'",Punctuation,1,L"Apostrophe");
    add(VK_RETURN,L"Enter",Controls,2.25f);
    row(4);
    add(VK_LSHIFT,L"Shift",Controls,2.25f,L"Left Shift");
    letters(L"ZXCVBNM");
    add(VK_OEM_COMMA,L",",Punctuation,1,L"Comma");
    add(VK_OEM_PERIOD,L".",Punctuation,1,L"Period");
    add(VK_OEM_2,L"/",Punctuation,1,L"Slash");
    add(VK_RSHIFT,L"Shift",Controls,2.75f,L"Right Shift");
    row(5);
    add(VK_LCONTROL,L"Ctrl",Controls,1.5f,L"Left Ctrl");
    add(VK_LWIN,L"Win",Controls,1,L"Left Windows");
    add(VK_LMENU,L"Alt",Controls,1.5f,L"Left Alt");
    add(VK_SPACE,L"",Controls,6,L"Space");
    add(VK_RMENU,L"Alt",Controls,1.5f,L"Right Alt");
    add(0,L"Fn",Controls,1,L"Fn • Hardware only");
    add(VK_APPS,L"Menu",Controls,1);
    add(VK_RCONTROL,L"Ctrl",Controls,1.5f,L"Right Ctrl");
    row(1,nav);
    add(VK_INSERT,L"Ins",Navigation,1,L"Insert");
    add(VK_HOME,L"Home",Navigation);
    add(VK_PRIOR,L"PgUp",Navigation,1,L"Page Up");
    row(2,nav);
    add(VK_DELETE,L"Del",Navigation,1,L"Delete");
    add(VK_END,L"End",Navigation);
    add(VK_NEXT,L"PgDn",Navigation,1,L"Page Down");
    row(4,nav+1);
    add(VK_UP,L"↑",Navigation,1,L"Up arrow");
    row(5,nav);
    add(VK_LEFT,L"←",Navigation,1,L"Left arrow");
    add(VK_DOWN,L"↓",Navigation,1,L"Down arrow");
    add(VK_RIGHT,L"→",Navigation,1,L"Right arrow");
    row(1,pad);
    add(VK_NUMLOCK,L"Num",Numpad,1,L"Num Lock");
    add(VK_DIVIDE,L"/",Numpad,1,L"Numpad /");
    add(VK_MULTIPLY,L"×",Numpad,1,L"Numpad *");
    add(VK_SUBTRACT,L"−",Numpad,1,L"Numpad -");
    for (int r = 2; r <= 4; ++r) {
        row(r,pad);
        for (int i=0;i<3;++i) {
            int n=(4-r)*3+i+1;
            add(VK_NUMPAD0+n,std::to_wstring(n),Numpad,1,L"Numpad "+std::to_wstring(n));
        }
        if (r==2) add(VK_ADD,L"+",Numpad,1,L"Numpad +",2);
        if (r==4) add(NumpadEnter,L"Enter",Numpad,1,L"Numpad Enter",2);
    }
    row(5,pad);
    add(VK_NUMPAD0,L"0",Numpad,2,L"Numpad 0");
    add(VK_DECIMAL,L".",Numpad,1,L"Numpad decimal");

    // Commands not printed on the keyboard are available through both pickers.
    y = -1;
    add(VK_RWIN,L"Right Windows",Controls);
    for (int i=13;i<=24;++i) add(VK_F1+i-1,L"F"+std::to_wstring(i),Functions);
    add(VK_VOLUME_MUTE,L"Mute",Media);
    add(VK_VOLUME_DOWN,L"Volume down",Media);
    add(VK_VOLUME_UP,L"Volume up",Media);
    add(VK_MEDIA_PLAY_PAUSE,L"Play / pause",Media);
    add(VK_MEDIA_NEXT_TRACK,L"Next track",Media);
    add(VK_MEDIA_PREV_TRACK,L"Previous track",Media);
    add(VK_MEDIA_STOP,L"Stop playback",Media);
    add(VK_BROWSER_BACK,L"Browser back",Media);
    add(VK_BROWSER_FORWARD,L"Browser forward",Media);
    add(VK_BROWSER_REFRESH,L"Browser refresh",Media);
    add(VK_BROWSER_HOME,L"Browser home",Media);
    return result;
}
inline const auto all = layout();
inline const Key* find(int code) {
    for (const auto& k : all) if (k.code == code) return &k;
    return nullptr;
}
inline wstring name(int code) {
    if (code == Blocked) return L"Disable key";
    if (const auto* key = find(code)) return key->name;
    return L"Unknown";
}

inline int identify(const KBDLLHOOKSTRUCT& e) {
    const bool extended = e.flags & LLKHF_EXTENDED;
    if (e.vkCode == VK_RETURN && extended) return NumpadEnter;
    if (!extended) {
        switch (e.vkCode) {
        case VK_INSERT: return VK_NUMPAD0;
        case VK_END: return VK_NUMPAD1;
        case VK_DOWN: return VK_NUMPAD2;
        case VK_NEXT: return VK_NUMPAD3;
        case VK_LEFT: return VK_NUMPAD4;
        case VK_CLEAR: return VK_NUMPAD5;
        case VK_RIGHT: return VK_NUMPAD6;
        case VK_HOME: return VK_NUMPAD7;
        case VK_UP: return VK_NUMPAD8;
        case VK_PRIOR: return VK_NUMPAD9;
        case VK_DELETE: return VK_DECIMAL;
        }
    }
    return int(e.vkCode);
}

inline INPUT event(int code, bool up) {
    INPUT event{};
    event.type = INPUT_KEYBOARD;
    auto& k = event.ki;
    k.wVk = WORD(code == NumpadEnter ? VK_RETURN : code);
    k.wScan = WORD(MapVirtualKeyW(k.wVk, MAPVK_VK_TO_VSC));
    k.dwFlags = up ? KEYEVENTF_KEYUP : 0;
    if (code == NumpadEnter || code == VK_RCONTROL || code == VK_RMENU ||
        code == VK_LWIN || code == VK_RWIN || code == VK_APPS || code == VK_NUMLOCK ||
        code == VK_DIVIDE || code == VK_SNAPSHOT || code == VK_INSERT || code == VK_DELETE ||
        (code >= VK_PRIOR && code <= VK_DOWN) ||
        (code >= VK_BROWSER_BACK && code <= VK_MEDIA_PLAY_PAUSE))
        k.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    return event;
}
}
