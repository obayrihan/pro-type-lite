#include "lighting.hpp"
#include "remap.hpp"
#include <cassert>
#include <set>
#include <cstdio>

int main(int argc, char**) {
    using namespace protype;
    Reading sample;
    sample.battery = {0,2,0x9f,0,0,0,2,7,0x80,0,0xe8};
    sample.battery[89] = 0x6d;
    sample.power = {0,2,0x9f,0,0,0,2,7,0x84,0,0};
    sample.power[89] = 0x81;
    interpret(sample);
    assert(sample.online() && sample.level == 91 && sample.charging == 0);
    auto q = request(Query::Level);
    assert(q[2] == 0x9f && q[7] == 7 && q[8] == 0x80 && q[89] == 0x85);
    for (auto i : {0,1,2,3,4,5,6,7,8,9,10,89,90}) {
        auto wrong = sample.battery;
        wrong[i] ^= 1;
        assert(!valid(wrong,Query::Level));
    }
    for (int n=0; n<=255; ++n) {
        Reading r;
        r.battery=sample.battery;
        r.battery[10]=BYTE(n);
        r.battery[89]=checksum(r.battery);
        r.power=sample.power;
        r.power[10]=1;
        r.power[89]=checksum(r.power);
        interpret(r);
        assert(n ? (r.online() && r.charging==1 && r.level>=0 && r.level<=100) : !r.online());
    }
    const auto staticRequest=lightingRequest(LightingAction::Static);
    const auto breathingRequest=lightingRequest(LightingAction::Breathing);
    const auto halfBrightness=lightingRequest(LightingAction::Brightness,50);
    const auto offRequest=lightingRequest(LightingAction::Off);
    assert(staticRequest[2]==0x1f && staticRequest[11]==1 && staticRequest[89]==0xfe);
    assert(breathingRequest[11]==2 && breathingRequest[89]==0xfd);
    assert(halfBrightness[11]==127 && halfBrightness[89]==0x73);
    assert(offRequest[11]==0 && offRequest[89]==0x0c);
    auto acknowledgement=staticRequest;
    acknowledgement[1]=2;
    assert(validLightingReply(staticRequest,acknowledgement));
    assert(!validLightingReply(breathingRequest,acknowledgement));
    acknowledgement[89]^=1;
    assert(!validLightingReply(staticRequest,acknowledgement));
    std::set<int> ids;
    for (auto& k: keys::all) {
        assert(k.code>=0 && k.code<keys::Blocked && ids.insert(k.code).second);
        assert(k.y<0 || (k.x>=0 && k.x+k.w<22.75f && k.y+k.h<6.37f));
    }
    assert(keys::event(keys::NumpadEnter,true).ki.dwFlags == (KEYEVENTF_EXTENDEDKEY|KEYEVENTF_KEYUP));
    assert(keys::identify({VK_RETURN,0,LLKHF_EXTENDED,0,0})==keys::NumpadEnter);
    assert(keys::identify({VK_END,0,0,0,0})==VK_NUMPAD1);
    assert(keys::identify({VK_END,0,LLKHF_EXTENDED,0,0})==VK_END);
    using namespace remap;
    Config c{{{'A','B'},{'C','B'},{'X',keys::Blocked},{'B','A'}},true};
    assert(c.valid());
    std::istringstream input(c.serialize());
    Config backup;
    assert(backup.load(input) && backup.rules==c.rules && backup.enabled);
    for (auto bad : {"", "Cosynapse-1 1 15 0", "Cosynapse-1 1 15 1 16 1950",
        "Cosynapse-1 0 15 1 66 66", "Cosynapse-1 0 15 2 65 66 65 67",
        "Cosynapse-1 0 15 1 65 0", "Cosynapse-1 0 15 2 65 66", "Other 0 15 0"}) {
        std::istringstream s(bad);
        assert(!backup.load(s) && backup.rules==c.rules);
    }
    Engine engine;
    std::vector<int> events;
    auto send = [&](int code,bool up) { events.push_back(up ? -code : code); return true; };
    auto feed = [&](DWORD code, DWORD flags=0){ return engine.process({code,0,flags,0,0},send); };
    assert(!feed('A'));
    engine.configure(c);
    assert(!feed('A',LLKHF_INJECTED) && !feed('Q') && !feed('A',LLKHF_UP));
    assert(feed('X') && feed('X',LLKHF_UP) && events.empty());
    assert(feed('A') && feed('A') && feed('C') && feed('C',LLKHF_UP));
    assert(events==std::vector<int>({'B','B','B'}));
    engine.configure({});
    assert(feed('A', LLKHF_UP) && events.back()==-'B');
    engine.configure(c);
    assert(!engine.process({'A',0,0,0,0}, [](int,bool){return false;}));
    assert(feed('B'));
    engine.release(send);
    assert(events.back()==-'A' && !feed('B', LLKHF_UP));
    // Test Windows hook registration without changing any real key bindings.
    Hook hook;
    Config empty;
    empty.enabled=true;
    assert(hook.apply(empty));
    assert(hook.apply({}));
    puts("PASS  HID decoder, layout, configuration, virtual keys and remapping");
    if (argc>1) {
        Reading live=protype::read();
        printf("Receiver state=%d raw=%d percentage=%d charging=%d error=%lu\n",
            int(live.state),live.battery[10],live.level,live.charging,live.error);
        return live.online() ? 0 : 2;
    }
}
