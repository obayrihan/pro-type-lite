#pragma once
#include <windows.h>
#include <cfgmgr32.h>
#include <hidsdi.h>
#include <devpropdef.h>
#include <array>
#include <string>
#include <vector>

// The original Pro Type 2.4 GHz receiver exposes its 90-byte control
// interface on MI_00. No keyboard input reports are opened or consumed.
namespace protype {
using Packet = std::array<BYTE, 91>; // Windows prefixes report ID zero.
enum class Query : BYTE { Level = 0x80, Charging = 0x84 };
enum class State { Waiting, Absent, Access, Unsupported, Timeout, Invalid, NoLevel, Ready };

struct Reading {
    State state = State::Waiting;
    int level = -1;
    int charging = -1;
    bool bluetooth = false;
    DWORD error = 0;
    SYSTEMTIME time{};
    Packet battery{}, power{};
    bool online() const { return state == State::Ready; }
    std::wstring clock() const {
        if (!time.wYear) return L"—";
        wchar_t value[32]{};
        GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &time, L"HH':'mm':'ss", value, 32);
        return value;
    }
    const wchar_t* status() const {
        switch (state) {
        case State::Ready: return L"Connected";
        case State::Waiting: return L"Checking receiver";
        case State::Absent: return L"Receiver unplugged";
        case State::Access: return L"Receiver unavailable";
        case State::Unsupported: return L"Unexpected receiver interface";
        case State::Timeout: return L"No reply • Wake the keyboard";
        case State::Invalid: return L"Invalid battery reply";
        case State::NoLevel: return L"No level • Wake the keyboard";
        }
        return L"Unknown";
    }
    const wchar_t* powerText() const {
        if (!online()) return L"Battery unavailable";
        if (charging < 0) return L"Charge state unknown";
        return charging ? L"Charging" : L"On battery";
    }
};

inline BYTE checksum(const Packet& p) {
    BYTE x = 0;
    for (size_t i = 3; i < 89; ++i) x ^= p[i];
    return x;
}

inline Packet request(Query command) {
    Packet out{};
    out[2] = 0x9f;
    out[6] = 2;
    out[7] = 7;
    out[8] = BYTE(command);
    out[89] = checksum(out);
    return out;
}

inline bool valid(const Packet& p, Query cmd) {
    return p[0] == 0 && p[1] == 2 && p[2] == 0x9f && !p[3] && !p[4] && !p[5]
        && p[6] == 2 && p[7] == 7 && p[8] == BYTE(cmd) && p[9] == 0
        && p[89] == checksum(p) && p[90] == 0;
}

inline void interpret(Reading& r) {
    if (!valid(r.battery, Query::Level)) {
        r.state = (r.battery[1] == 1 || r.battery[1] == 4) ? State::Timeout : State::Invalid;
        return;
    }
    // Zero can mean a sleeping keyboard. Never invent a level on timeout.
    if (!r.battery[10]) { r.state = State::NoLevel; return; }
    r.state = State::Ready;
    r.level = (r.battery[10] * 100 + 127) / 255;
    if (valid(r.power, Query::Charging) && r.power[10] <= 1) r.charging = r.power[10];
}

inline bool query(HANDLE device, Query cmd, Packet& reply, DWORD& error) {
    for (int attempt = 0; attempt < 2; ++attempt) {
        auto q = request(cmd);
        // SetFeature carries a GET request. Only the two queries above are used.
        if (!HidD_SetFeature(device, q.data(), DWORD(q.size()))) {
            error = GetLastError();
            return false;
        }
        Sleep(60);
        reply.fill(0);
        if (!HidD_GetFeature(device, reply.data(), DWORD(reply.size()))) {
            error = GetLastError();
            return false;
        }
        if (valid(reply, cmd)) return true;
        if (reply[1] == 4 || reply[1] == 5) break;
        Sleep(80);
    }
    return true; // Transport succeeded. The decoder will report an invalid packet.
}

template<class Visitor>
inline void visitReceiver(Reading& r, Visitor visit) {
    r.state = State::Absent;
    GUID hid{};
    HidD_GetHidGuid(&hid);
    ULONG count = 0;
    constexpr auto present = CM_GET_DEVICE_INTERFACE_LIST_PRESENT;
    if (CM_Get_Device_Interface_List_SizeW(&count, &hid, nullptr, present) != CR_SUCCESS || !count) {
        r.state = State::Access;
        return;
    }
    std::vector<wchar_t> paths(count);
    if (CM_Get_Device_Interface_ListW(&hid, nullptr, paths.data(), count, present) != CR_SUCCESS) {
        r.state = State::Access;
        return;
    }
    for (auto path = paths.data(); *path; path += wcslen(path) + 1) {
        _wcslwr_s(path, wcslen(path) + 1);
        if (!wcsstr(path, L"#vid_1532&pid_0249&mi_00#")) continue;
        HANDLE h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) {
            r.state = State::Access;
            r.error = GetLastError();
            continue;
        }
        HIDD_ATTRIBUTES a{};
        a.Size = sizeof(a);
        PHIDP_PREPARSED_DATA data = nullptr;
        HIDP_CAPS caps{};
        r.state = State::Unsupported;
        if (HidD_GetAttributes(h, &a) && a.VendorID == 0x1532 && a.ProductID == 0x0249
            && HidD_GetPreparsedData(h, &data)) {
            auto result = HidP_GetCaps(data, &caps);
            HidD_FreePreparsedData(data);
            if (result == HIDP_STATUS_SUCCESS && caps.UsagePage == 1 && caps.Usage == 2
                && caps.FeatureReportByteLength == Packet{}.size()) {
                const bool done = visit(h);
                CloseHandle(h);
                if (done) return;
                continue;
            }
        }
        CloseHandle(h);
    }
}

inline Reading readReceiver() {
    Reading r;
    visitReceiver(r, [&](HANDLE h) {
        if (query(h, Query::Level, r.battery, r.error)) {
            if (valid(r.battery, Query::Level) && r.battery[10])
                query(h, Query::Charging, r.power, r.error);
            interpret(r);
        } else {
            r.state = State::Access;
        }
        return r.online();
    });
    return r;
}


// Over Bluetooth, Windows already reads the battery level and stores it on the
// paired device. The charging state is not available there.
inline Reading readBluetooth() {
    const DEVPROPKEY batteryKey{{0x104EA319,0x6EE2,0x4701,{0xBD,0x47,0x8D,0xDB,0xF4,0x25,0xBB,0xE5}},2};
    const DEVPROPKEY connectedKey{{0x83DA6326,0x97A6,0x4088,{0x94,0x53,0xA1,0x92,0x3F,0x57,0x3B,0x29}},15};
    const DEVPROPKEY nameKey{{0xb725f130,0x47ef,0x101a,{0xa5,0xf1,0x02,0x60,0x8c,0x9e,0xeb,0xac}},10};
    Reading r;
    r.state=State::Absent;
    r.bluetooth=true;
    for (auto enumerator : {L"BTHLE",L"BTHENUM"}) {
        constexpr ULONG flags=CM_GETIDLIST_FILTER_ENUMERATOR|CM_GETIDLIST_FILTER_PRESENT;
        ULONG count=0;
        if (CM_Get_Device_ID_List_SizeW(&count,enumerator,flags)!=CR_SUCCESS || !count) continue;
        std::vector<wchar_t> ids(count);
        if (CM_Get_Device_ID_ListW(enumerator,ids.data(),count,flags)!=CR_SUCCESS) continue;
        for (auto id=ids.data(); *id; id+=wcslen(id)+1) {
            DEVINST node=0;
            if (CM_Locate_DevNodeW(&node,id,CM_LOCATE_DEVNODE_NORMAL)!=CR_SUCCESS) continue;
            auto get=[&](const DEVPROPKEY& key,void* out,ULONG size) {
                DEVPROPTYPE type=0;
                return CM_Get_DevNode_PropertyW(node,&key,&type,static_cast<BYTE*>(out),&size,0)==CR_SUCCESS;
            };
            wchar_t name[256]{};
            if (!get(nameKey,name,sizeof(name)-sizeof(wchar_t)) || !wcsstr(name,L"Pro Type")
                || wcsstr(name,L"Ultra")) continue;
            BYTE connected=0, level=0;
            if (!get(connectedKey,&connected,sizeof(connected)) || !connected) continue;
            if (!get(batteryKey,&level,sizeof(level)) || level>100) { r.state=State::NoLevel; continue; }
            r.state=State::Ready;
            r.level=level;
            return r;
        }
    }
    return r;
}

// The receiver wins when it answers; otherwise look for a Bluetooth connection.
inline Reading read() {
    Reading receiver=readReceiver();
    if (receiver.online()) return receiver;
    Reading wireless=readBluetooth();
    return wireless.state==State::Absent ? receiver : wireless;
}

// Display only the protocol header, battery bytes and checksum from a matching
// command. Never expose a device path, serial number or another app's reply.
inline std::wstring summary(const Packet& p, Query cmd) {
    if (p[7] != 7 || p[8] != BYTE(cmd)) return L"No matching response";
    wchar_t result[96]{};
    swprintf_s(result, L"%02X %02X  …  %02X %02X %02X %02X %02X  …  %02X  %s",
        p[1], p[2], p[6], p[7], p[8], p[9], p[10], p[89],
        valid(p, cmd) ? L"OK" : L"Invalid");
    return result;
}
}
