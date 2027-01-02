#pragma once
#include "lighting.hpp"
#include "remap.hpp"
#include "draw.hpp"
#include "legends.hpp"

namespace ui {
enum Action : int {
    None, Refresh, Settings, Diagnostics, Toggle, Add, Cancel, Save, Remove, From, To,
    Previous, Next, Dismiss, Startup, ClearAll, ConfirmClear, DisableKey,
    TopView, AngleView, ChooseApp, CloseToTray, LightPanel, LightDown, LightUp, LightApply, LightOff, LightStatic, LightBreathing, LightRead, LightSlider, Threshold=40, Category=100, Key=1000, Edit=2000, Delete=3000, Option=4000
};
enum class Modal { None, Settings, Details, Source, Target, Clear, Lighting };
struct Hit { int id; Rect r; };
struct View {
    Draw d;
    board::Model model;
    board::LockLights lockLights=board::readLockLights();
    int angle=24;
    static constexpr float modelScale=.92f, modelLeft=width*(1-modelScale)/2, modelTop=-.5f;
    protype::Reading device;
    remap::Config config;
    int lightDraft=-1, lightActual=-1, lightEffect=-1;
    bool lightingBusy=false;
    wstring lightingStatus;
    bool lightingAvailable() const { return device.online() && !device.bluetooth; }
    std::vector<Hit> controls;
    int hot=0, focus=0, page=0, perPage=1, category=keys::Controls;
    int editing=-1, source=0, target=0;
    bool editor=false, reading=false, startWithWindows=false;
    Modal modal=Modal::None;
    wstring message;
    wstring targetPath;
    bool error=false;
    float height() const { return d.height; }
    int hit(int px,int py) const {
        float x=(px-d.left)/d.scale, y=(py-d.top)/d.scale;
        if (modal==Modal::None) {
            const int key=model.pick((x-modelLeft)/modelScale,(y-modelTop)/modelScale);
            if(key>=0) return Key+key;
        }
        for (auto i=controls.rbegin();i!=controls.rend();++i)
            if (i->r.contains(x,y)) return i->id;
        return 0;
    }
    void navigate(WPARAM key) {
        if (controls.empty()) return;
        auto found=std::find_if(controls.begin(),controls.end(),[&](Hit h){return h.id==focus;});
        int n=int(controls.size());
        if (key==VK_TAB || found==controls.end()) {
            const bool back=key==VK_TAB && (GetKeyState(VK_SHIFT)&0x8000);
            int i=found==controls.end() ? (back ? n-1 : 0) : (int(found-controls.begin())+(back?-1:1)+n)%n;
            // The whole keyboard is one tab stop. Arrows move between keycaps.
            while (controls[i].id>=Key && controls[i].id<Edit && controls[i].id!=Key+VK_ESCAPE)
                i=(i+(back?-1:1)+n)%n;
            focus=controls[i].id;
            return;
        }
        bool horizontal=key==VK_LEFT || key==VK_RIGHT;
        float sign=key==VK_LEFT || key==VK_UP ? -1.f : 1.f;
        auto here=found->r;
        float score=1e9f;
        for (auto item:controls) {
            if (item.id==Key) continue;
            float dx=item.r.x+item.r.w/2-(here.x+here.w/2);
            float dy=item.r.y+item.r.h/2-(here.y+here.h/2);
            float along=sign*(horizontal?dx:dy), across=horizontal?dy:dx;
            float rank=along*along+3*across*across;
            if (along>1 && rank<score) { score=rank; focus=item.id; }
        }
    }
    bool active(int id) const { return hot==id || focus==id; }
    void button(int id,Rect r,const wstring& label,int glyph=0,bool primary=false,bool enabled=true,bool red=false) {
        const bool over=active(id) && enabled;
        Color fg=primary ? onAccent : (red ? danger:ink);
        const bool quiet=label.empty(); // Icon-only buttons have no resting frame.
        if (!enabled) {
            fg=faint;
            if (!quiet) d.box(r,controlRadius,hover);
        } else if (primary) {
            d.box(r,controlRadius,over?theme.accentHover:accent);
        } else if (quiet) {
            if (over) d.box(r,controlRadius,hover);
        } else {
            d.panel(r,controlRadius);
            if(over) d.box(r,controlRadius,ink,.05f);
        }
        if (enabled) controls.push_back({id,r});
        Rect t=r;
        if (glyph) {
            if (label.empty()) d.icon(glyph,t,17,fg);
            else { d.icon(glyph,{r.x+11,r.y,20,r.h},14,fg); t.x+=18; t.w-=12; }
        }
        d.text(label,t,14,fg,600,Center);
    }
    void toggle(int id, float right,float y,bool on,bool enabled=true) {
        Rect r{right-40,y-11,40,22};
        d.box(r,11,on?accent:enabled?(active(id)?faint:theme.track):stroke);
        d.circle(right-(on?11:29),y+.7f,8.5f,0x354956,.26f);
        d.circle(right-(on?11:29),y,8,on?onAccent:0xffffff);
        if (enabled) controls.push_back({id,r.inset(-6)});
    }
    void closeButton(float x,float y) {
        Rect r{x,y,34,34};
        controls.push_back({Dismiss,r});
        if (active(Dismiss)) d.box(r,controlRadius,hover);
        d.icon(0xe711,r,15,ink);
    }
    void header() {
        d.text(L"Razer Pro Type",{44,20,500,38},28,ink,600);
        const bool ok=device.online();
        d.circle(49,73,3.5f,ok?connected:faint);
        wstring state=device.status();
        if (ok) state+=device.bluetooth?L" over Bluetooth":L" over 2.4 GHz";
        d.text(state,{61,60,420,26},14,muted);

        // Low stays visible while charging; only the urgency changes.
        const bool low=ok && device.level<=std::max(config.warning,15);
        const Color tint=!ok?faint:!low?ink:device.charging==1?caution:danger; // Unknown counts as not charging.
        const float bx=748,by=47;
        d.border({bx,by,26,13},3,tint,1.3f);
        d.box({bx+27.5f,by+3.5f,2.5f,6},1,tint);
        if (ok) d.box({bx+2.5f,by+2.5f,std::max(2.f,device.level*.21f),8},1,tint);
        wstring power=L"Battery unavailable";
        if (ok) power=std::to_wstring(device.level)+L"%";
        if (ok && device.charging>=0) power+=wstring(L"  ")+device.powerText();
        if (reading) power=L"Checking battery…";
        d.text(power,{bx+40,38,194,31},14,tint,low?600:400);
        button(LightPanel,{948,36,34,34},L"",0xe706);
        button(Refresh,{988,36,34,34},L"",0xe72c,false,!reading);
        button(Settings,{1028,36,34,34},L"",0xe713);
    }
    void cameraControl() {
        d.box({464,401,176,30},controlRadius+2,hover);
        for(int i=0;i<2;++i) {
            int id=i?TopView:AngleView;
            bool selected=(angle==0)==bool(i);
            Rect r{466+86.f*i,403,86,26};
            controls.push_back({id,r});
            if(selected) d.box(r,controlRadius,surface);
            else if(active(id)) d.box(r,controlRadius,surface,.6f);
            d.text(i?L"Top view":L"3D view",r,13,selected?ink:muted,selected?600:400,Center);
        }
    }

    void keyboard() {
        board::Model::Palette colors{};
        for (const auto& k:keys::all) {
            if(k.y<0 || !k.code) continue;
            const bool mark=editor ? source==k.code : config.lookup(k.code)!=0;
            if(editor && target==k.code) colors[k.code+1]=0xd3c0e8;
            else if(mark) colors[k.code+1]=0xa1cde9;
            else if(active(Key+k.code)) colors[k.code+1]=editor && source?0xe0d5ed:0xc2daea;
        }
        auto transform=d.pushObject(modelScale,modelLeft,modelTop);
        model.draw(d,angle,colors);
        board::marks(d,model.camera,lockLights);
        for (const auto& k:keys::all) {
            if(k.y<0) continue;
            board::Cap cap(k);
            Rect face=cap.face(model.camera);
            // Give narrow gaps a forgiving fallback to the closest key.
            Rect slot=model.camera.projectRect(cap.x,cap.y,k.w,k.h,cap.z-.20f);
            controls.push_back({Key+k.code,{modelLeft+modelScale*slot.x,modelTop+modelScale*slot.y,
                slot.w*modelScale,slot.h*modelScale}});
            board::legend(d,k,face);
            if(!editor && config.lookup(k.code))
                d.circle(face.x+face.w-4,face.y+face.h-4,1.9f,0x136443);
        }
        d.restore(transform);
    }
    void picker(int id,Rect r,int code) {
        controls.push_back({id,r});
        d.panel(r,controlRadius);
        d.border(r,controlRadius,active(id)?accent:stroke);
        d.text(code ? remap::targetName(code,targetPath):L"Select a key",{r.x+15,r.y,r.w-48,r.h},15,code?ink:muted,600);
        d.icon(0xe70d,{r.x+r.w-35,r.y,26,r.h},12,muted);
    }
    bool canSave() const {
        if (!source || !target || source==target || (target==keys::Launch && targetPath.empty())) return false;
        int original=editing<0 ? 0:config.rules[editing].from;
        return original==source || !config.lookup(source);
    }
    wstring hint() const {
        if (editor) {
            if (!source) return L"Choose a source key on the keyboard or from the list.";
            if (source==target) return L"Choose a different destination key.";
            if (config.lookup(source) && (editing<0 || source!=config.rules[editing].from))
                return L"That source already has a mapping. Edit it from the list.";
            return L"Click a destination key above or pick an action or app from the list.";
        }
        return L"";
    }
    void editPanel(Rect area) {
        const float y=area.y, b=area.y+area.h;
        d.line(44,y,1060,y,stroke);
        d.text(editing<0?L"New mapping":L"Edit mapping",{44,y+10,190,34},18,ink,600);
        d.text(hint(),{228,y+12,690,32},14,muted);
        if (editing>=0) button(Remove,{933,y+11,112,34},L"Remove",0xe74d,false,true,true);
        const float top=y+53+(area.h-151)*.5f;
        d.text(L"From",{44,top,280,23},13,accent,600);
        d.text(L"To",{416,top,280,23},13,lilac,600);
        picker(From,{44,top+29,294,43},source);
        d.icon(0xe72a,{358,top+29,52,43},19,muted);
        picker(To,{416,top+29,294,43},target);
        button(Cancel,{769,top+29,112,43},L"Cancel");
        button(Save,{894,top+29,151,43},L"Save mapping",0xe73e,true,canSave());
        if (b-top>114)
            d.text(config.enabled?L"Changes apply when you save.":L"After saving, turn on remapping to use this assignment.",
                   {44,top+81,780,23},13,muted);
    }
    void listPanel(Rect area) {
        const auto n=int(config.rules.size());
        const float y=area.y;
        d.text(L"Key mappings",{44,y+8,150,30},18,ink,600);
        if(n) d.text(std::to_wstring(n),{202,y+8,42,30},14,muted,400,Center);
        d.text(L"Applies to all keyboards while Pro Type Lite is running",{44,y+37,520,24},13,muted);
        d.text(config.enabled?L"Remapping on":L"Remapping off",
            {668,y+14,145,38},14,config.enabled?ink:muted,400,Right);
        toggle(Toggle,867,y+33,config.enabled,n>0);
        button(Add,{910,y+16,150,34},L"Add mapping",0xe710,true);
        d.line(44,y+70,1060,y+70,stroke);
        if (!n) {
            d.text(L"Click a key above to remap it.",{44,y+82,700,28},14,muted);
            return;
        }
        perPage=std::max(1,int((area.h-76)/44));
        int pages=(n+perPage-1)/perPage;
        page=std::clamp(page,0,pages-1);
        if (pages>1) {
            button(Previous,{252,y+8,34,30},L"",0xe76b,false,page>0);
            d.text(std::to_wstring(page+1)+L" / "+std::to_wstring(pages),{288,y+8,65,30},13,ink,500,Center);
            button(Next,{355,y+8,34,30},L"",0xe76c,false,page+1<pages);
        }
        float row=std::min(48.f,(area.h-74)/perPage);
        for (int i=page*perPage; i<std::min(n,(page+1)*perPage); ++i) {
            float top=y+72+(i-page*perPage)*row;
            int id=Edit+i;
            const auto& [from,to,path]=config.rules[i];
            Rect line{38,top+2,955,row-4};
            controls.push_back({id,line});
            if (active(id)) d.box(line,controlRadius,hover);
            d.circle(54,top+row/2,4,accent);
            d.text(keys::name(from),{72,top,250,row},15,ink,600);
            d.icon(0xe72a,{345,top,42,row},17,muted);
            d.text(remap::targetName(to,path),{414,top,290,row},15,to==keys::Blocked?danger:ink,500);
            d.icon(0xe70f,{936,top,51,row},16,active(id)?accent:muted);
            Rect remove{1001,top+(row-36)*.5f,44,36};
            controls.push_back({Delete+i,remove});
            if (active(Delete+i)) d.box(remove,controlRadius,theme.pressed);
            d.icon(0xe74d,remove,16,active(Delete+i)?danger:muted);
            if (i+1<std::min(n,(page+1)*perPage)) d.line(44,top+row,1060,top+row,stroke);
        }
    }
    void footer() {
        int id=focus ? focus : hot;
        wstring status;
        Color tint=muted;
        if (!message.empty()) {
            status=message;
            tint=error?danger:accent;
        } else if (id==Key) {
            status=L"Fn is handled by the keyboard and cannot be remapped in Windows.";
        } else if (id>Key && id<Edit) {
            int code=id-Key, to=config.lookup(code);
            status=keys::name(code);
            for (const auto& r:config.rules)
                if (r.from==code) status+=L"   →   "+remap::targetName(r.to,r.path);
            if (!to && !editor) status+=L"    ·    Click to remap    ·    Scroll to tilt the keyboard";
        } else if (id==Refresh) {
            status=L"Check the battery now";
            if (device.online()) status+=L"    ·    Last checked "+device.clock();
        }
        else if (id==Settings) status=L"Open preferences";
        else if (id==LightPanel) status=L"Adjust keyboard lighting";
        else if (id==Toggle) status=L"Enable or pause your mappings on all keyboards.";
        else if (id>=Delete && id<Option) status=L"Remove this mapping";
        const float y=height()-46;
        if (!status.empty()) d.icon(0xe946,{44,y,18,32},14,tint);
        d.text(status,{70,y,792,32},13.5f,tint);
        Rect link{897,y,171,32};
        controls.push_back({Diagnostics,link});
        const auto c=active(Diagnostics)?accent:muted;
        d.text(L"Device details",{897,y,145,32},14,c,600,Right);
        d.icon(0xe76c,{1046,y,22,32},12,c);
    }
    void overlay();
    void scene() {
        controls.clear();
        d.backdrop();
        header();
        keyboard();
        cameraControl();
        Rect area{36,450,1032,height()-502};
        if (editor) editPanel(area); else listPanel(area);
        footer();
    }
    void render() {
        scene();
        if (modal!=Modal::None) {
            controls.clear();
            d.box({-d.left/d.scale,-d.top/d.scale,width+2*d.left/d.scale,height()+2*d.top/d.scale},0,0x000000,.30f);
            overlay();
        }
        if (focus)
            for (auto item:controls) if (focus==item.id) d.border(item.r.inset(-1),controlRadius+1,accent,2);
    }
};
}
