#define COSYNAPSE_TEST
#include "main.cpp"
#include <cassert>
#include <cstdio>

void snapshot(App& app,const char* file,int w=1104,int h=720) {
    auto dc=CreateCompatibleDC(nullptr);
    BITMAPINFO info{};
    auto& header=info.bmiHeader;
    header.biSize=sizeof(header);
    header.biWidth=w; header.biHeight=-h;
    header.biPlanes=1; header.biBitCount=32;
    void* bits=nullptr;
    auto bmp=CreateDIBSection(dc,&info,DIB_RGB_COLORS,&bits,nullptr,0);
    auto old=SelectObject(dc,bmp);
    assert(app.d.begin(dc,{0,0,w,h}));
    app.render();
    assert(app.d.end());
    int faces=0;
    for (const auto& k:keys::all) if (k.y>=0) {
        ++faces;
        auto face=board::Cap(k).face(app.model.camera);
        assert(app.model.pick(face.x+face.w*.5f,face.y+face.h*.5f)==k.code);
    }
    assert(faces==104);
    GdiFlush();
    if (file) {
        BITMAPFILEHEADER prefix{};
        prefix.bfType=0x4d42;
        prefix.bfOffBits=sizeof(prefix)+sizeof(header);
        prefix.bfSize=prefix.bfOffBits+4*w*h;
        std::ofstream out(file,std::ios::binary);
        out.write(reinterpret_cast<char*>(&prefix),sizeof(prefix));
        out.write(reinterpret_cast<char*>(&header),sizeof(header));
        out.write(static_cast<char*>(bits),4*w*h);
        assert(out.good());
    }
    for (auto item:app.controls) {
        const auto r=item.r;
        assert(r.x>=0 && r.y>=0 && r.x+r.w<=width && r.y+r.h<=app.d.height);
        assert(item.id==app.hit(int(app.d.left+(r.x+r.w/2)*app.d.scale),
                                int(app.d.top+(r.y+r.h/2)*app.d.scale)));
    }
    SelectObject(dc,old);
    DeleteObject(bmp);
    DeleteDC(dc);
}
int main(int argc,char**) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    {
        App app;
        assert(app.d.init());
        printf("UI font: %ls\n",app.d.familyName());
        assert(wcscmp(app.d.legendFamily(),L"Titillium Web")==0);
        assert(wcscmp(app.d.familyName(),L"Segoe UI")!=0);
        // A message-only window keeps repaint and timers private to this test.
        app.hwnd=CreateWindowW(L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,nullptr,nullptr,nullptr);
        assert(app.hwnd);
        app.path=(std::filesystem::current_path()/L"test-settings.txt").wstring();
        if (argc>1) {
            app.device=protype::read();
            GetLocalTime(&app.device.time);
        }
        snapshot(app,"home.bmp");
        const auto originalDevice=app.device;
        app.modal=Modal::Lighting;
        app.device.state=protype::State::Ready;
        app.device.bluetooth=false;
        app.lightDraft=55;
        snapshot(app,"lighting.bmp");
        app.device.bluetooth=true;
        snapshot(app,"lighting-bluetooth.bmp");
        app.act(Dismiss);
        app.device=originalDevice;
        app.act(TopView);
        snapshot(app,"top.bmp");
        for(int angle=6;angle<=48;angle+=6) {
            app.angle=angle;
            snapshot(app,angle==48?"tilt.bmp":angle==36?"mid.bmp":nullptr);
        }
        app.act(AngleView);
        snapshot(app,"angled.bmp",1872,1216);
        snapshot(app,"small.bmp",800,482);
        app.act(Diagnostics);
        snapshot(app,"details.bmp");
        app.act(Dismiss);
        app.act(Settings);
        snapshot(app,"preferences.bmp");
        app.act(Dismiss);
        app.act(Key+VK_CAPITAL);
        assert(app.editor && app.source==VK_CAPITAL && !app.canSave());
        app.act(Key+VK_ESCAPE);
        assert(app.canSave());
        snapshot(app,"edit.bmp");
        app.act(Save);
        assert(!app.editor && !app.config.enabled && app.config.lookup(VK_CAPITAL)==VK_ESCAPE);
        remap::Config loaded;
        assert(remap::loadFile(app.path,loaded) && loaded.rules==app.config.rules);
        app.act(Add);
        app.act(Key+VK_F7);
        app.act(To);
        snapshot(app,"picker.bmp");
        app.act(Category+int(keys::Letters));
        snapshot(app,"letters.bmp");
        app.act(Option+VK_VOLUME_MUTE);
        app.act(Save);
        app.message.clear();
        snapshot(app,"saved.bmp");
        app.act(Edit);
        app.act(From);
        app.act(Option+VK_F7);
        assert(!app.canSave());
        app.act(Cancel);
        for (int i=0;i<8;i++) {
            app.act(Key+'A'+i); app.act(Key+VK_F1+i); app.act(Save);
        }
        snapshot(app,"many.bmp",1104,662);
        app.act(Previous);
        app.act(Delete);
        assert(!app.config.lookup(VK_CAPITAL));
        app.act(Settings); app.act(ClearAll); app.act(ConfirmClear);
        assert(app.config.rules.empty() && !app.config.enabled);
        app.act(Add);
        snapshot(app,"short.bmp",1104,662);
        app.act(Cancel);
        app.device={}; app.device.state=protype::State::Absent;
        snapshot(app,"offline.bmp",1680,1010);
        DestroyWindow(app.hwnd);
        DeleteFileW(app.path.c_str());
    }
    CoUninitialize();
    puts("PASS  desktop layout, hit testing, add/edit/delete, conflicts, paging, save/reload and reset");
}
