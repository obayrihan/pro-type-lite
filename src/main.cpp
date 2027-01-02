#include "overlay.hpp"
#include <windowsx.h>
#include <dwmapi.h>
#include <dbt.h>
#include <atomic>
#include <memory>

namespace {
constexpr wchar_t className[]=L"Cosynapse.Desktop.1";
constexpr wchar_t runKey[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr UINT received=WM_APP+10;
constexpr UINT trayMessage=WM_APP+11, reveal=WM_APP+12, lightingReceived=WM_APP+13;
constexpr UINT pollTimer=1, toastTimer=2, deviceTimer=3, lockTimer=4;

std::wstring startupCommand() {
    wchar_t file[32768]{};
    GetModuleFileNameW(nullptr,file,32768);
    return std::wstring(L"\"")+file+L"\" --minimized";
}
bool startupEnabled() {
    wchar_t value[32768]{};
    DWORD len=sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER,runKey,L"Cosynapse",RRF_RT_REG_SZ,
            nullptr,value,&len)==ERROR_SUCCESS && value==startupCommand();
}
bool setStartup(bool on) {
    if (!on) return RegDeleteKeyValueW(HKEY_CURRENT_USER,runKey,L"Cosynapse")==ERROR_SUCCESS;
    auto cmd=startupCommand();
    return RegSetKeyValueW(HKEY_CURRENT_USER,runKey,L"Cosynapse",REG_SZ,cmd.c_str(),
                          DWORD((cmd.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}

// The message carries no pointer or data. The worker does not need to
// access the App object and only one check can be in flight.
protype::Reading pendingReading;
std::atomic<bool> ready=false;
DWORD WINAPI queryThread(void* p) {
    auto hwnd=static_cast<HWND>(p);
    pendingReading=protype::read();
    GetLocalTime(&pendingReading.time);
    ready.store(true);
    PostMessageW(hwnd,received,0,0);
    return 0;
}

protype::LightingResult pendingLighting;
std::atomic<bool> lightingReady=false;
struct LightingJob {
    HWND window;
    protype::LightingAction action;
    int brightness;
};
DWORD WINAPI lightingThread(void* data) {
    std::unique_ptr<LightingJob> job(static_cast<LightingJob*>(data));
    pendingLighting=protype::lighting(job->action,job->brightness);
    lightingReady.store(true);
    PostMessageW(job->window,lightingReceived,0,0);
    return 0;
}

using namespace ui;
struct App : View {
    remap::Hook hook;
    std::wstring path=remap::configPath();
    HWND hwnd=nullptr;
    int pressed=0, tiltDelta=0;
    bool warned=false, tailPoll=false, tracking=false;
    void repaint() { InvalidateRect(hwnd,nullptr,FALSE); }
    bool inTray=false;
    const UINT taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    NOTIFYICONDATAW trayData() const {
        NOTIFYICONDATAW icon{};
        icon.cbSize=sizeof(icon);
        icon.hWnd=hwnd;
        icon.uID=1;
        return icon;
    }
    bool addTray() {
        auto icon=trayData();
        icon.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;
        icon.uCallbackMessage=trayMessage;
        icon.hIcon=reinterpret_cast<HICON>(GetClassLongPtrW(hwnd,GCLP_HICONSM));
        wcscpy_s(icon.szTip,L"Pro Type Lite");
        return Shell_NotifyIconW(NIM_ADD,&icon);
    }
    void removeTray() {
        auto icon=trayData();
        Shell_NotifyIconW(NIM_DELETE,&icon);
        inTray=false;
    }
    bool hideToTray() {
        if (!addTray()) return false; // Never hide without a way back.
        inTray=true;
        ShowWindow(hwnd,SW_HIDE);
        KillTimer(hwnd,lockTimer);
        d.idle();
        model.idle();
        return true;
    }
    void showWindow() {
        if (inTray) removeTray();
        ShowWindow(hwnd,IsIconic(hwnd)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(hwnd);
        SetTimer(hwnd,lockTimer,40,nullptr);
        syncLockLights();
        repaint();
    }
    void trayMenu() {
        HMENU menu=CreatePopupMenu();
        if (!menu) return;
        AppendMenuW(menu,MF_STRING,1,L"Open Pro Type Lite");
        AppendMenuW(menu,MF_STRING,2,L"Exit");
        POINT at{};
        GetCursorPos(&at);
        SetForegroundWindow(hwnd);
        const int choice=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,at.x,at.y,0,hwnd,nullptr);
        DestroyMenu(menu);
        if (choice==1) showWindow();
        else if (choice==2) DestroyWindow(hwnd);
    }
    void syncLockLights() {
        const auto current=board::readLockLights();
        if (current!=lockLights) {
            lockLights=current;
            repaint();
        }
    }
    void notice(const wstring& text,bool bad=false) {
        message=text;
        error=bad;
        SetTimer(hwnd,toastTimer,bad?7000:3600,nullptr);
        repaint();
    }
    void refresh() {
        if (lightingBusy) { tailPoll=true; return; }
        if (reading) return;
        HANDLE thread=CreateThread(nullptr,0,queryThread,hwnd,0,nullptr);
        if (!thread) {
            notice(L"Could not start the battery check. Please try again.",true);
            return;
        }
        CloseHandle(thread);
        reading=true;
        repaint();
    }
    void changeLighting(protype::LightingAction action) {
        if (!lightingAvailable() || reading || lightingBusy) return;
        auto job=std::make_unique<LightingJob>(LightingJob{hwnd,action,lightDraft});
        auto* work=job.release();
        HANDLE thread=CreateThread(nullptr,0,lightingThread,work,0,nullptr);
        if (!thread) {
            delete work;
            lightingStatus=L"Could not start the lighting request.";
            repaint();
            return;
        }
        CloseHandle(thread);
        lightingBusy=true;
        repaint();
    }
    void update() {
        if (device.online()) {
            bool low=config.warning>0 && device.level<=config.warning && device.charging!=1;
            if (low && !warned) {
                FLASHWINFO flash{sizeof(flash),hwnd,FLASHW_TRAY,1,0};
                FlashWindowEx(&flash);
                notice(L"Low battery. Connect the keyboard to a charger.",true);
                if (inTray) {
                    auto icon=trayData();
                    icon.uFlags=NIF_INFO;
                    icon.dwInfoFlags=NIIF_WARNING;
                    wcscpy_s(icon.szInfoTitle,L"Pro Type Lite");
                    wcscpy_s(icon.szInfo,L"Keyboard battery is low.");
                    Shell_NotifyIconW(NIM_MODIFY,&icon);
                }
            }
            warned=low;
        }
        repaint();
    }
    // Follow the Windows app color mode, including the title bar.
    void applyTheme() {
        DWORD light=1, len=sizeof light;
        RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&light,&len);
        theme=light?lightTheme:darkTheme;
        BOOL dark=!light;
        DwmSetWindowAttribute(hwnd,20,&dark,sizeof(dark));
        COLORREF title=RGB((bg>>16)&255,(bg>>8)&255,bg&255);
        DwmSetWindowAttribute(hwnd,35,&title,sizeof(title));
        repaint();
    }
    void init() {
        applyTheme();
        startWithWindows=startupEnabled();
        if (!remap::loadFile(path,config))
            notice(L"Could not read settings. Saving changes will replace them.",true);
        if (!hook.apply(config)) {
            config.enabled=false;
            notice(L"Windows could not enable remapping. Your keys are unchanged.",true);
        }
        SetTimer(hwnd,pollTimer,60000,nullptr);
        SetTimer(hwnd,lockTimer,40,nullptr);
        refresh();
    }
    bool commit(remap::Config next) {
        if (next.rules.empty()) next.enabled=false;
        if (!next.valid() || !hook.apply(next)) {
            notice(L"Could not apply that change. Check the mapping and try again.",true);
            modal=Modal::None;
            return false;
        }
        if (!remap::saveFile(path,next)) {
            if (!hook.apply(config)) config.enabled=false;
            modal=Modal::None;
            notice(L"Unable to save settings to LocalAppData. Your change was cancelled.",true);
            return false;
        }
        config=std::move(next);
        return true;
    }
    void startEdit(int code,int index=-1) {
        editor=true;
        source=code;
        editing=index;
        target=index>=0 ? config.rules[index].to:0;
        targetPath=index>=0 ? config.rules[index].path:L"";
        message.clear();
    }
    void openRule(int code) {
        for (size_t i=0;i<config.rules.size();++i) if (config.rules[i].from==code) {
            startEdit(code,int(i));
            return;
        }
        startEdit(code);
    }
    void finishEdit() {
        editor=false;
        source=target=0;
        editing=-1;
    }
    void eraseRule(int i) {
        auto next=config;
        next.rules.erase(next.rules.begin()+i);
        if (!commit(std::move(next))) return;
        finishEdit();
        notice(L"Mapping removed.");
    }
    void pick(int code) {
        if (modal==Modal::Source) source=code; else target=code;
        modal=Modal::None;
    }
    // Returns an empty string if the dialog is cancelled or cannot open.
    wstring browseForApp() {
        const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        wstring result;
        IFileOpenDialog* dialog=nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,
                IID_IFileOpenDialog,reinterpret_cast<void**>(&dialog)))) {
            const COMDLG_FILTERSPEC filter[]={{L"Applications and shortcuts",L"*.exe;*.lnk;*.bat;*.cmd"}};
            dialog->SetFileTypes(1,filter);
            dialog->SetTitle(L"Choose an application");
            DWORD options=0;
            dialog->GetOptions(&options);
            // Keep shortcuts as chosen, so their arguments still apply.
            dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_FILEMUSTEXIST|FOS_NODEREFERENCELINKS);
            IShellItem* item=nullptr;
            if (SUCCEEDED(dialog->Show(hwnd)) && SUCCEEDED(dialog->GetResult(&item))) {
                PWSTR name=nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&name))) {
                    result=name;
                    CoTaskMemFree(name);
                }
                item->Release();
            }
            dialog->Release();
        }
        if (SUCCEEDED(com)) CoUninitialize();
        return result;
    }
    void act(int id) {
        if (id<=0) return;
        hot=focus=0;
        message.clear();
        if (id>=Option) pick(id-Option);
        else if (id>=Delete) {
            if (id-Delete<int(config.rules.size())) eraseRule(id-Delete);
        } else if (id>=Edit) {
            if (id-Edit<int(config.rules.size())) startEdit(config.rules[id-Edit].from,id-Edit);
        }
        else if (id>=Key) {
            int code=id-Key;
            if (!code) notice(L"Fn is handled by the keyboard and cannot be remapped in Windows.");
            else if (!editor) openRule(code);
            else if (!source) source=code;
            else target=code;
        } else if (id>=Category) category=id-Category;
        else if (id>=Threshold) {
            auto next=config;
            next.warning=id-Threshold;
            if (commit(next)) update();
        } else switch (id) {
        case TopView: angle=0; tiltDelta=0; break;
        case AngleView: angle=24; tiltDelta=0; break;
        case Refresh: refresh(); break;
        case Diagnostics: modal=Modal::Details; break;
        case LightPanel:
            modal=Modal::Lighting;
            lightDraft=lightActual=lightEffect=-1;
            lightingStatus.clear();
            changeLighting(protype::LightingAction::ReadBrightness);
            break;
        case LightDown: lightDraft=lightDraft<0?45:std::max(0,lightDraft-5); break;
        case LightUp: lightDraft=lightDraft<0?55:std::min(100,lightDraft+5); break;
        case LightRead: changeLighting(protype::LightingAction::ReadBrightness); break;
        case LightApply:
            if (lightDraft>=0) changeLighting(protype::LightingAction::Brightness);
            break;
        case LightOff: changeLighting(protype::LightingAction::Off); break;
        case LightStatic: changeLighting(protype::LightingAction::Static); break;
        case LightBreathing: changeLighting(protype::LightingAction::Breathing); break;
        case Settings:
            startWithWindows=startupEnabled();
            modal=Modal::Settings;
            break;
        case Toggle: {
            auto next=config;
            next.enabled=!config.enabled;
            if (commit(next)) notice(config.enabled?
                L"Remapping is on for all keyboards. Close Pro Type Lite to stop.":L"Remapping paused.");
            break;
        }
        case Add: startEdit(0); break;
        case Cancel:
            if (modal==Modal::Clear) modal=Modal::Settings;
            else finishEdit();
            break;
        case Dismiss: modal=Modal::None; break;
        case Save: {
            if (!canSave()) break;
            auto next=config;
            remap::Rule rule{source,target,target==keys::Launch?targetPath:L""};
            const int index=editing<0 ? int(next.rules.size()) : editing;
            if (editing<0) next.rules.push_back(rule); else next.rules[index]=rule;
            if (!commit(std::move(next))) break;
            page=index/perPage;
            finishEdit();
            notice(config.enabled?L"Saved. Your mapping is active on all keyboards.":
                   L"Saved. Turn on remapping to use this assignment.");
            break;
        }
        case Remove: if (editing>=0) eraseRule(editing); break;
        case From:
        case To: {
            modal=id==From?Modal::Source:Modal::Target;
            auto k=keys::find(id==From?source:target);
            category=k && k->code?k->group:id==To?keys::Media:keys::Controls;
            break;
        }
        case Next: ++page; break;
        case Previous: --page; break;
        case ClearAll: modal=Modal::Clear; break;
        case ConfirmClear: {
            auto next=config;
            next.rules.clear();
            if (commit(next)) {
                modal=Modal::None;
                finishEdit();
                notice(L"All mappings removed.");
            }
            break;
        }
        case Startup:
            if (setStartup(!startWithWindows)) startWithWindows=!startWithWindows;
            else { modal=Modal::None; notice(L"Windows could not update the sign-in setting.",true); }
            break;
        case DisableKey: pick(keys::Blocked); break;
        case CloseToTray: {
            auto next=config;
            next.tray=!config.tray;
            commit(next);
            break;
        }
        case ChooseApp:
            if (auto chosen=browseForApp(); !chosen.empty()) {
                targetPath=std::move(chosen);
                pick(keys::Launch);
            }
            break;
        }
        repaint();
    }
    void setSlider(int pixelX) {
        const float x=(pixelX-d.left)/d.scale;
        for (auto item:controls) {
            if (item.id!=LightSlider) continue;
            lightDraft=std::clamp(int(std::lround((x-item.r.x)*100/item.r.w)),0,100);
            repaint();
            break;
        }
    }
    void keydown(WPARAM code) {
        if (focus==LightSlider && (code==VK_LEFT || code==VK_RIGHT)) {
            int value=lightDraft<0?50:lightDraft;
            lightDraft=std::clamp(value+(code==VK_LEFT?-1:1),0,100);
            repaint();
            return;
        }
        if (code==VK_ESCAPE) {
            if (modal!=Modal::None) act(Dismiss);
            else if (editor) act(Cancel);
            else { focus=0; repaint(); }
        } else if (code==VK_TAB || (code>=VK_LEFT && code<=VK_DOWN)) {
            hot=0;
            navigate(code);
            repaint();
        } else if (code==VK_RETURN || code==VK_SPACE) {
            for (auto item:controls) if (item.id==focus) { act(focus); break; }
        } else if (code==VK_F5) refresh();
    }
    void draw(HDC dc) {
        RECT client{};
        GetClientRect(hwnd,&client);
        if (!client.right || !client.bottom) return;
        if (d.begin(dc,client)) {
            render();
            if (!d.end()) repaint();
        }
    }
    LRESULT handle(UINT msg,WPARAM w,LPARAM l) {
        if (msg==taskbarCreated && inTray) { addTray(); return 0; } // Explorer restarted.
        switch (msg) {
        case WM_CLOSE:
            if (config.tray && hideToTray()) return 0;
            break;
        case reveal: showWindow(); return 0;
        case trayMessage:
            if (l==WM_LBUTTONUP) showWindow();
            else if (l==WM_RBUTTONUP) trayMenu();
            return 0;
        case WM_CREATE: init(); return 0;
        case WM_ERASEBKGND: return 1;
        case WM_PRINTCLIENT: draw(reinterpret_cast<HDC>(w)); return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc=BeginPaint(hwnd,&paint);
            if (!IsIconic(hwnd)) draw(dc);
            EndPaint(hwnd,&paint);
            return 0;
        }
        case WM_SIZE:
            if (w==SIZE_MINIMIZED) {
                KillTimer(hwnd,lockTimer);
                d.idle();
                model.idle();
            } else {
                SetTimer(hwnd,lockTimer,40,nullptr);
                syncLockLights();
                repaint();
            }
            return 0;
        case WM_GETMINMAXINFO: {
            auto info=reinterpret_cast<MINMAXINFO*>(l);
            const auto dpi=GetDpiForWindow(hwnd);
            MONITORINFO m{sizeof(MONITORINFO),{},{},0};
            GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&m);
            info->ptMinTrackSize={std::min(LONG(MulDiv(810,dpi,96)),m.rcWork.right-m.rcWork.left),
                                  std::min(LONG(MulDiv(540,dpi,96)),m.rcWork.bottom-m.rcWork.top)};
            return 0;
        }
        case WM_DPICHANGED: {
            auto r=reinterpret_cast<RECT*>(l);
            SetWindowPos(hwnd,nullptr,r->left,r->top,r->right-r->left,r->bottom-r->top,
                         SWP_NOZORDER|SWP_NOACTIVATE);
            return 0;
        }
        case WM_SETCURSOR:
            if (LOWORD(l)==HTCLIENT) {
                POINT pt{}; GetCursorPos(&pt); ScreenToClient(hwnd,&pt);
                SetCursor(LoadCursorW(nullptr,hit(pt.x,pt.y)?IDC_HAND:IDC_ARROW));
                return TRUE;
            }
            break;
        case WM_MOUSEMOVE: {
            if (pressed==LightSlider) { setSlider(GET_X_LPARAM(l)); return 0; }
            if (!tracking) {
                TRACKMOUSEEVENT t{sizeof(t),TME_LEAVE,hwnd,0};
                tracking=TrackMouseEvent(&t);
            }
            int h=hit(GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if (h!=hot || focus) { hot=h; focus=0; repaint(); }
            return 0;
        }
        case WM_MOUSELEAVE:
            hot=0; tracking=false; repaint(); return 0;
        case WM_LBUTTONDOWN:
            pressed=hit(GET_X_LPARAM(l),GET_Y_LPARAM(l));
            if (pressed) SetCapture(hwnd);
            if (pressed==LightSlider) setSlider(GET_X_LPARAM(l));
            return 0;
        case WM_LBUTTONUP: {
            int id=pressed;
            pressed=0;
            if (GetCapture()==hwnd) ReleaseCapture();
            if (id==LightSlider) setSlider(GET_X_LPARAM(l));
            else if (id && hit(GET_X_LPARAM(l),GET_Y_LPARAM(l))==id) act(id);
            return 0;
        }
        case WM_CAPTURECHANGED: pressed=0; return 0;
        case WM_MOUSEWHEEL: {
            POINT cursor{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            ScreenToClient(hwnd,&cursor);
            if (modal!=Modal::None) return 0;
            if (board::viewport.contains(((cursor.x-d.left)/d.scale-modelLeft)/modelScale,
                                        ((cursor.y-d.top)/d.scale-modelTop)/modelScale)) {
                tiltDelta+=GET_WHEEL_DELTA_WPARAM(w);
                int next=std::clamp(angle-6*(tiltDelta/WHEEL_DELTA),0,48);
                tiltDelta%=WHEEL_DELTA;
                if (angle!=next) {
                    angle=next;
                    hot=pressed=0;
                    repaint();
                }
            } else if (!editor && int(config.rules.size())>perPage)
                act(GET_WHEEL_DELTA_WPARAM(w)>0 ? Previous:Next);
            return 0;
        }
        case WM_KEYDOWN:
            if (!(l & (1<<30)) || w==VK_TAB || (w>=VK_LEFT && w<=VK_DOWN)) keydown(w);
            return 0;
        case WM_SETFOCUS: syncLockLights(); repaint(); return 0;
        case WM_TIMER:
            if (w==toastTimer) {
                KillTimer(hwnd,toastTimer); message.clear(); repaint();
            } else if (w==deviceTimer) {
                KillTimer(hwnd,deviceTimer);
                if (reading) tailPoll=true;
                else refresh();
            } else if (w==pollTimer) refresh();
            else if (w==lockTimer) syncLockLights();
            return 0;
        case WM_SETTINGCHANGE:
            if (l && !wcscmp(reinterpret_cast<const wchar_t*>(l),L"ImmersiveColorSet")) applyTheme();
            break;
        case WM_DEVICECHANGE:
            if (w==DBT_DEVNODES_CHANGED) SetTimer(hwnd,deviceTimer,950,nullptr);
            break;
        case WM_POWERBROADCAST:
            if (w==PBT_APMRESUMEAUTOMATIC) SetTimer(hwnd,deviceTimer,1700,nullptr);
            return TRUE;
        case received: {
            if (!reading || !ready.exchange(false)) return 0;
            device=pendingReading;
            if (!lightingAvailable()) {
                lightDraft=lightActual=lightEffect=-1;
                lightingStatus.clear();
            }
            reading=false;
            update();
            if (tailPoll) { tailPoll=false; refresh(); }
            else if (modal==Modal::Lighting && lightingAvailable() && lightDraft<0 && lightingStatus.empty())
                changeLighting(protype::LightingAction::ReadBrightness);
            return 0;
        }
        case lightingReceived: {
            if (!lightingBusy || !lightingReady.exchange(false)) return 0;
            lightingBusy=false;
            const auto result=pendingLighting;
            if (result.effect>=0) lightEffect=result.effect;
            if (result.confirmed) {
                if (result.brightness>=0) lightDraft=lightActual=result.brightness;
                switch (result.action) {
                case protype::LightingAction::ReadBrightness: lightingStatus=L"Current brightness read from the keyboard."; break;
                case protype::LightingAction::Brightness: lightingStatus=L"Brightness applied."; break;
                case protype::LightingAction::Off: lightingStatus=L"Backlight off. Raise brightness to turn it on."; break;
                case protype::LightingAction::Static: lightingStatus=L"Static applied."; break;
                case protype::LightingAction::Breathing: lightingStatus=L"Breathing applied."; break;
                }
            } else {
                lightingStatus=L"The keyboard did not confirm the command. Wake it and retry.";
            }
            repaint();
            if (tailPoll) { tailPoll=false; refresh(); }
            return 0;
        }
        case WM_DESTROY:
            if (inTray) removeTray();
            hook.apply({});
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(hwnd,msg,w,l);
    }
};
LRESULT CALLBACK procedure(HWND window,UINT msg,WPARAM w,LPARAM l) {
    auto app=reinterpret_cast<App*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        app=static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        app->hwnd=window;
        SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(app));
    }
    return app ? app->handle(msg,w,l) : DefWindowProcW(window,msg,w,l);
}

[[maybe_unused]] int run(HINSTANCE h, bool minimized) {
    App app;
    if (!app.d.init()) {
        MessageBoxW(nullptr,L"Windows graphics could not initialize.",L"Pro Type Lite",MB_ICONERROR);
        return 1;
    }
    WNDCLASSEXW wc{};
    wc.cbSize=sizeof(wc);
    wc.style=CS_HREDRAW|CS_VREDRAW;
    wc.lpfnWndProc=procedure;
    wc.hInstance=h;
    wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    wc.hIcon=LoadIconW(h,MAKEINTRESOURCEW(101));
    wc.hIconSm=static_cast<HICON>(LoadImageW(h,MAKEINTRESOURCEW(101),IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),0));
    wc.lpszClassName=className;
    if (!RegisterClassExW(&wc)) return 1;
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
    const int dpi=GetDpiForSystem();
    const int w=std::min(MulDiv(1120,dpi,96),int((work.right-work.left)*.95f));
    const int height=std::min(MulDiv(760,dpi,96),int((work.bottom-work.top)*.95f));
    HWND hwnd=CreateWindowExW(0,className,L"Pro Type Lite",WS_OVERLAPPEDWINDOW,
        (work.left+work.right-w)/2,(work.top+work.bottom-height)/2,w,height,
        nullptr,nullptr,h,&app);
    if (!hwnd) return 1;
    if (!(minimized && app.config.tray && app.hideToTray())) {
        ShowWindow(hwnd,minimized?SW_SHOWMINNOACTIVE:SW_SHOWNORMAL);
        UpdateWindow(hwnd);
    }
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return int(msg.wParam);
}
}

#ifndef COSYNAPSE_TEST
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR command,int) {
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\Cosynapse.Desktop.1");
    if (!mutex) return 1;
    if (GetLastError()==ERROR_ALREADY_EXISTS) {
        if (HWND window=FindWindowW(className,nullptr)) {
            DWORD process=0;
            GetWindowThreadProcessId(window,&process);
            AllowSetForegroundWindow(process);
            PostMessageW(window,reveal,0,0);
        }
        CloseHandle(mutex);
        return 0;
    }
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int status=run(h,wcsstr(command,L"--minimized")!=nullptr);
    CoUninitialize();
    CloseHandle(mutex);
    return status;
}
#endif
