#pragma once
#include "keys.hpp"
#include <array>
#include <string>
#include <shlobj.h>
#include <shellapi.h>
#include <fstream>
#include <filesystem>
#include <sstream>
#include <memory>

namespace remap {
struct Rule {
    int from, to;
    std::wstring path{}; // Only used when to == keys::Launch.
    bool operator==(const Rule&) const = default;
};
inline std::string utf8(const std::wstring& text) {
    const int n=WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),nullptr,0,nullptr,nullptr);
    std::string out(n,'\0');
    WideCharToMultiByte(CP_UTF8,0,text.data(),int(text.size()),out.data(),n,nullptr,nullptr);
    return out;
}
inline std::wstring wide(const std::string& text) {
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),nullptr,0);
    std::wstring out(n,L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.data(),int(text.size()),out.data(),n);
    return out;
}
// What a destination is called in the list and editor.
inline std::wstring targetName(int to,const std::wstring& path) {
    if (to!=keys::Launch) return keys::name(to);
    if (path.empty()) return L"Open an application";
    return L"Open "+std::filesystem::path(path).stem().wstring();
}
struct Config {
    std::vector<Rule> rules;
    bool enabled = false;
    bool tray = true; // Close hides to the notification area.
    int warning = 15;

    int lookup(int source) const {
        for (auto rule : rules) if (rule.from == source) return rule.to;
        return 0;
    }
    bool valid() const {
        if ((rules.empty() && enabled) || rules.size() > keys::all.size() ||
            (warning != 0 && warning != 10 && warning != 15 && warning != 20 && warning != 25)) return false;
        std::array<bool, keys::Limit> used{};
        for (const auto& [from, to, path] : rules) {
            if (from <= 0 || !keys::find(from) || used[from] || from == to || to <= 0 ||
                (to != keys::Blocked && to != keys::Launch && !keys::find(to))) return false;
            if (to == keys::Launch ? (path.empty() || path.size() >= 32767 ||
                    path.find_first_of(L"\r\n") != std::wstring::npos) : !path.empty()) return false;
            used[from] = true;
        }
        return true;
    }
    std::string serialize() const {
        std::ostringstream s;
        s << "Cosynapse-1 " << enabled << ' ' << warning << ' ' << rules.size() << '\n';
        for (const auto& r : rules) {
            s << r.from << ' ' << r.to;
            if (r.to == keys::Launch) s << ' ' << utf8(r.path);
            s << '\n';
        }
        if (!tray) s << "tray 0\n";
        return s.str();
    }
    bool load(std::istream& s) {
        Config c;
        std::string version;
        size_t count = 0;
        if (!(s >> version >> c.enabled >> c.warning >> count) ||
            version != "Cosynapse-1" || count > keys::all.size()) return false;
        c.rules.resize(count);
        for (auto& r : c.rules) {
            if (!(s >> r.from >> r.to)) return false;
            if (r.to != keys::Launch) continue;
            std::string line;
            if (s.get() != ' ' || !std::getline(s, line)) return false;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            r.path = wide(line);
        }
        s >> std::ws;
        if (!s.eof()) {
            std::string key;
            if (!(s >> key >> c.tray) || key != "tray") return false;
            s >> std::ws;
        }
        if (!s.eof() || !c.valid()) return false;
        *this = std::move(c);
        return true;
    }
};

inline std::wstring configPath() {
    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return {};
    std::wstring path(local);
    CoTaskMemFree(local);
    return path + L"\\Cosynapse\\settings.txt";
}
inline bool loadFile(const std::wstring& path, Config& c) {
    if (path.empty()) return false;
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        auto error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    std::ifstream input{std::filesystem::path(path)};
    return input && c.load(input);
}
inline bool saveFile(const std::wstring& path, const Config& c) {
    if (path.empty() || !c.valid()) return false;
    auto folder = path.substr(0, path.find_last_of(L'\\'));
    if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS)
        return false;
    const auto temp = path + L".tmp";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    const auto text = c.serialize();
    DWORD done = 0;
    const bool ok = WriteFile(f, text.data(), DWORD(text.size()), &done, nullptr) && done == text.size();
    CloseHandle(f);
    if (ok && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

// Only the currently held mapped keys are tracked. Injection is supplied by the
// caller so the full state machine can be tested without touching the desktop.
class Engine {
    std::array<int, keys::Limit> mapping{}, held{}, count{};
public:
    void configure(const Config& c) {
        mapping.fill(0);
        if (c.enabled) for (const auto& r : c.rules) mapping[r.from] = r.to;
    }
    template<class Send> bool process(const KBDLLHOOKSTRUCT& e, Send send) {
        return process(e, send, [](int) {});
    }
    // open(source) runs once per physical press of a key mapped to an application.
    template<class Send, class Open> bool process(const KBDLLHOOKSTRUCT& e, Send send, Open open) {
        if (e.flags & (LLKHF_INJECTED | LLKHF_LOWER_IL_INJECTED)) return false;
        const int from = keys::identify(e);
        if (from < 1 || from >= keys::Limit) return false;
        int& current = held[from];
        if (e.flags & LLKHF_UP) {
            if (!current) return false;
            if (current < keys::Blocked && --count[current] == 0) send(current, true);
            current = 0;
            return true;
        }
        const int to = current ? current : mapping[from];
        if (!to) return false;
        if (to == keys::Launch) {
            if (!current) open(from);
        } else if (to != keys::Blocked) {
            if (!send(to, false)) return current != 0;
            if (!current) ++count[to];
        }
        current = to;
        return true;
    }
    template<class Send> void release(Send send) {
        for (int to = 1; to < keys::Blocked; ++to) if (count[to]) send(to, true);
        held.fill(0);
        count.fill(0);
    }
};

class Hook {
    static inline Engine engine;
    static inline std::array<std::wstring, keys::Limit> paths;
    HHOOK handle = nullptr;
    // Starting a program can take seconds, and Windows drops slow keyboard
    // hooks, so it happens on its own thread.
    static DWORD WINAPI openThread(void* p) {
        std::unique_ptr<std::wstring> path(static_cast<std::wstring*>(p));
        const auto folder=std::filesystem::path(*path).parent_path().wstring();
        const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        SHELLEXECUTEINFOW info{};
        info.cbSize=sizeof(info);
        info.fMask=SEE_MASK_NOASYNC;
        info.lpFile=path->c_str();
        info.lpDirectory=folder.empty()?nullptr:folder.c_str();
        info.nShow=SW_SHOWNORMAL;
        ShellExecuteExW(&info); // Windows reports a missing or moved file.
        if (SUCCEEDED(com)) CoUninitialize();
        return 0;
    }
    static void open(int source) {
        auto path=std::make_unique<std::wstring>(paths[source]);
        if (HANDLE thread=CreateThread(nullptr,0,openThread,path.get(),0,nullptr)) {
            path.release();
            CloseHandle(thread);
        }
    }
    static bool inject(int key, bool up) {
        auto input = keys::event(key, up);
        return SendInput(1, &input, sizeof(input)) == 1;
    }
    static LRESULT CALLBACK callback(int code, WPARAM w, LPARAM l) {
        if (code == HC_ACTION && engine.process(*reinterpret_cast<KBDLLHOOKSTRUCT*>(l), inject, open))
            return 1;
        return CallNextHookEx(nullptr, code, w, l);
    }
public:
    bool apply(const Config& c) {
        if (c.enabled && !handle) {
            handle = SetWindowsHookExW(WH_KEYBOARD_LL, callback, GetModuleHandleW(nullptr), 0);
            if (!handle) return false;
        }
        if (!c.enabled && handle) {
            UnhookWindowsHookEx(handle);
            handle = nullptr;
            engine.release(inject);
        }
        engine.configure(c);
        paths.fill({});
        for (const auto& r : c.rules) paths[r.from] = r.path;
        return true;
    }
    ~Hook() { apply({}); }
};
}
