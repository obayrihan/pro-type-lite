#pragma once
#include "device.hpp"
#include <algorithm>

namespace protype {
enum class LightingAction { ReadBrightness, Brightness, Off, Static, Breathing };
struct LightingResult {
    LightingAction action=LightingAction::ReadBrightness;
    bool confirmed=false;
    int brightness=-1, effect=-1;
};

inline Packet lightingRequest(LightingAction action,int percent=0) {
    // Exact 1532:0249 lighting writes recorded in OpenRazer issue #1238.
    // The effect's white triplet is part of the command on this white-LED model.
    Packet p{};
    p[2]=0x1f;
    p[7]=0x0f;
    p[9]=1;
    p[10]=5;
    if (action==LightingAction::Static || action==LightingAction::Breathing) {
        p[6]=9;
        p[8]=2;
        p[11]=action==LightingAction::Static?1:2;
        p[13]=p[14]=1;
        p[15]=p[16]=p[17]=255;
    } else {
        p[6]=3;
        p[8]=action==LightingAction::ReadBrightness?0x84:0x04;
        if (action==LightingAction::Brightness)
            p[11]=BYTE(std::clamp(percent,0,100)*255/100);
    }
    p[89]=checksum(p);
    return p;
}

inline bool validLightingReply(const Packet& sent,const Packet& reply) {
    if (reply[0] || reply[1]!=2 || reply[2]!=sent[2] || reply[3] || reply[4] ||
        reply[5] || reply[6]!=sent[6] || reply[7]!=sent[7] || reply[8]!=sent[8] ||
        reply[89]!=checksum(reply) || reply[90]) return false;
    const bool read=sent[8]==0x84 || sent[8]==0x82;
    const auto end=sent.begin()+(read?11:9+sent[6]);
    return std::equal(sent.begin()+9,end,reply.begin()+9);
}

inline bool exchangeLighting(HANDLE handle,Packet sent,Packet& reply) {
    // Issue the command once. Poll the acknowledgement through receiver busy.
    if (!HidD_SetFeature(handle,sent.data(),DWORD(sent.size()))) return false;
    for (int attempt=0;attempt<4;++attempt) {
        Sleep(45);
        reply.fill(0);
        if (!HidD_GetFeature(handle,reply.data(),DWORD(reply.size()))) return false;
        if (validLightingReply(sent,reply)) return true;
        if (reply[2]==sent[2] && reply[7]==sent[7] && reply[8]==sent[8] && reply[1]>=3) break;
    }
    return false;
}

inline LightingResult lighting(LightingAction action,int percent=0) {
    Reading receiver;
    LightingResult result{action};
    visitReceiver(receiver,[&](HANDLE handle) {
        const auto sent=lightingRequest(action,percent);
        Packet reply{};
        result.confirmed=exchangeLighting(handle,sent,reply);
        if (result.confirmed) {
            switch (action) {
            case LightingAction::ReadBrightness: result.brightness=(reply[11]*100+127)/255; break;
            case LightingAction::Brightness: result.brightness=(sent[11]*100+127)/255; break;
            case LightingAction::Off: result.brightness=0; break;
            case LightingAction::Static: result.effect=1; break;
            case LightingAction::Breathing: result.effect=2; break;
            }
        }
        if (action==LightingAction::ReadBrightness) {
            auto effect=lightingRequest(LightingAction::Static);
            effect[8]=0x82;
            std::fill(effect.begin()+11,effect.begin()+18,0);
            effect[89]=checksum(effect);
            if (exchangeLighting(handle,effect,reply) && (reply[11]==1 || reply[11]==2))
                result.effect=reply[11];
        }
        // Never fan out a write to multiple receivers.
        return true;
    });
    return result;
}
}
