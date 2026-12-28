// Identifies a game .exe, applies system fixes
#include "sys.h"
#include "specs.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <exdisp.h>
#include <shldisp.h>
#include <d3d12.h>
#include <algorithm>
using namespace std;
static string low(string s) {
    for (auto &c : s)
        if ((unsigned char)c < 128) c = (char)tolower(c);
    return s;
}
static string dirOf(const string &p) {
    size_t i = p.find_last_of("\\/");
    return i == string::npos ? "" : p.substr(0, i);
}
static string baseOf(const string &p) {
    size_t i = p.find_last_of("\\/");
    return i == string::npos ? p : p.substr(i + 1);
}
static bool readFile(const string &p, string &o, size_t mx) {
    HANDLE h =
        CreateFileW(W16(p).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER z;
    GetFileSizeEx(h, &z);
    size_t n = (size_t)min<unsigned long long>(z.QuadPart, mx), g = 0;
    o.resize(n);
    while (g < n) {
        DWORD r = 0;
        if (!ReadFile(h, &o[g], (DWORD)min<size_t>(n - g, 1 << 24), &r, 0) || !r) break;
        g += r;
    }
    o.resize(g);
    CloseHandle(h);
    return true;
}
static bool ex(const string &p) { return GetFileAttributesW(W16(p).c_str()) != INVALID_FILE_ATTRIBUTES; }
static vector<string> list(const string &pat) {
    vector<string> v;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW(W16(pat).c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return v;
    do
        v.push_back(U8(f.cFileName));
    while (FindNextFileW(h, &f) && v.size() < 3000);
    FindClose(h);
    return v;
}
static string verStr(const string &p, const wchar_t *k) {
    wstring w = W16(p);
    DWORD h, n = GetFileVersionInfoSizeW(w.c_str(), &h);
    if (!n) return "";
    vector<uint8_t> b(n);
    if (!GetFileVersionInfoW(w.c_str(), 0, n, b.data())) return "";
    struct LC {
        WORD l, c;
    } *t;
    UINT tl;
    WORD l = 0x409, c = 1200;
    if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void **)&t, &tl) && tl >= 4) {
        l = t->l;
        c = t->c;
    }
    wchar_t s[96];
    swprintf(s, 96, L"\\StringFileInfo\\%04x%04x\\%ls", l, c, k);
    wchar_t *v;
    UINT vl;
    return VerQueryValueW(b.data(), s, (void **)&v, &vl) && vl ? U8(wstring(v, wcsnlen(v, vl))) : "";
}
static bool inSet(const string &s, initializer_list<const char *> l) {
    for (auto x : l)
        if (s == x) return true;
    return false;
}
static int hasDx12() {
    static int r = -2;
    if (r != -2) return r;
    r = 0;
    if (HMODULE m = LoadLibraryExW(L"d3d12.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32)) {
        auto f = (PFN_D3D12_CREATE_DEVICE)(void *)GetProcAddress(m, "D3D12CreateDevice");
        if (f && SUCCEEDED(f(nullptr, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), nullptr))) r = 1;
    }
    return r;
}
ExeInfo IdentifyExe(const string &path) {
    ExeInfo e;
    e.path = path;
    string raw;
    if (!readFile(path, raw, 256u << 20)) {
        e.err = "Fichier illisible.";
        return e;
    }
    Pe pe = parsePe(vector<unsigned char>(raw.begin(), raw.end()));
    raw.clear();
    raw.shrink_to_fit();
    if (!pe.ok) {
        e.err = "Ce fichier n'est pas un programme Windows valide.";
        return e;
    }
    e.ok = true;
    e.x64 = pe.x64;
    string dir = dirOf(path), r = dir;
    for (int i = 0; i < 4; i++) {
        string b = low(baseOf(r));
        if (inSet(b, {"binaries", "win64", "win32", "x64", "x86", "bin", "bin64", "bin32", "system", "retail", "shipping",
                      "release", "wingdk", "engine"}) &&
            dirOf(r).size() > 2)
            r = dirOf(r);
        else
            break;
    }
    e.root = r;
    string b = low(baseOf(r));
    e.wide = r.size() <= 3 ||
             inSet(b, {"desktop", "bureau", "downloads", "documents", "program files", "program files (x86)", "games", "jeux",
                       "common", "users", "windows", "system32"}) ||
             b.compare(0, 4, "tél") == 0;
    // Steam: manifest or steam_appid.txt
    string lp = low(path);
    size_t c = lp.find("\\steamapps\\common\\");
    if (c != string::npos) {
        string lib = path.substr(0, c + 10), rest = path.substr(c + 18), d = rest.substr(0, rest.find('\\'));
        if (rest.find('\\') != string::npos) {
            e.root = lib + "\\common\\" + d;
            e.wide = false;
        }
        for (auto &f : list(lib + "\\appmanifest_*.acf")) {
            string t, n;
            if (readFile(lib + "\\" + f, t, 1 << 20))
                if (long id = acfApp(t, d, n)) {
                    e.appid = id;
                    e.name = n;
                    break;
                }
        }
    }
    if (!e.appid) {
        string d = dir;
        for (int i = 0; i < 4 && d.size() > 3; i++, d = dirOf(d)) {
            string t;
            if (readFile(d + "\\steam_appid.txt", t, 64)) {
                long id = atol(t.c_str());
                if (id > 0 && id != 480) {
                    e.appid = id;
                }
                break;
            }
        }
    }
    if (e.name.empty()) { // Epic
        string pd = "C:\\ProgramData";
        wchar_t w[MAX_PATH];
        if (SHGetFolderPathW(0, CSIDL_COMMON_APPDATA, 0, 0, w) == S_OK) pd = U8(w);
        string m = pd + "\\Epic\\EpicGamesLauncher\\Data\\Manifests\\";
        for (auto &f : list(m + "*.item")) {
            string t;
            if (!readFile(m + f, t, 4 << 20)) continue;
            string loc = low(jsonStr(t, "InstallLocation"));
            replace(loc.begin(), loc.end(), '/', '\\');
            while (!loc.empty() && loc.back() == '\\')
                loc.pop_back();
            if (loc.size() > 3 && lp.compare(0, loc.size() + 1, loc + "\\") == 0) {
                e.name = jsonStr(t, "DisplayName");
                e.root = path.substr(0, loc.size());
                e.wide = false;
                break;
            }
        }
    }
    if (e.name.empty()) {
        string d = dir;
        for (int i = 0; i < 4 && d.size() > 3 && e.name.empty(); i++, d = dirOf(d))
            for (auto &f : list(d + "\\goggame-*.info")) {
                string t;
                if (readFile(d + "\\" + f, t, 1 << 20) && !(e.name = jsonStr(t, "name")).empty()) break;
            }
    }
    if (e.name.empty()) {
        string s = baseOf(path);
        s = s.substr(0, s.find_last_of('.'));
        string v = cleanName(verStr(path, L"ProductName")), fd = cleanName(verStr(path, L"FileDescription")), ls = low(s);
        if (ls.find("fortnite") == 0)
            e.name = "Fortnite";
        else if (ls.find("valorant") == 0 || lp.find("\\riot games\\valorant\\") != string::npos)
            e.name = "VALORANT";
        else if (ls.find("league") == 0 || lp.find("\\riot games\\league of legends\\") != string::npos)
            e.name = "League of Legends";
        else if (ls.find("minecraft") == 0)
            e.name = "Minecraft: Java Edition";
        else if (!genericName(v))
            e.name = v;
        else if (!genericName(fd))
            e.name = fd;
        else if (!e.wide && !genericName(baseOf(e.root)))
            e.name = cleanName(baseOf(e.root));
        else
            e.name = cleanName(s);
    }
    e.name = cleanName(e.name);
    // components: only known redistributables, to avoid false alarms
    vector<string> d = pe.dlls;
    for (const char *x : {"UnityPlayer.dll", "GameAssembly.dll"}) {
        string t;
        if (ex(dir + "\\" + x) && readFile(dir + "\\" + x, t, 256u << 20)) {
            Pe q = parsePe(vector<unsigned char>(t.begin(), t.end()));
            d.insert(d.end(), q.dlls.begin(), q.dlls.end());
        }
    }
    auto has = [&](const char *n) { return find(d.begin(), d.end(), n) != d.end(); };
    bool d12 = has("d3d12.dll"), d11 = has("d3d11.dll"), vk = has("vulkan-1.dll"), d9 = has("d3d9.dll"), gl = has("opengl32.dll");
    e.api = d12 ? "DirectX 12" : d11 ? "DirectX 11" : vk ? "Vulkan" : d9 ? "DirectX 9" : gl ? "OpenGL" : "";
    if (d12 && !d11) e.dx12 = hasDx12();
    wchar_t sd[MAX_PATH];
    if (e.x64)
        GetSystemDirectoryW(sd, MAX_PATH);
    else if (!GetSystemWow64DirectoryW(sd, MAX_PATH))
        GetSystemDirectoryW(sd, MAX_PATH);
    string sys = U8(sd);
    for (auto &n : d) {
        string l;
        int k = runtimeOf(n, l);
        if (!k || ex(dir + "\\" + n) || ex(sys + "\\" + n)) continue;
        if (find(e.missing.begin(), e.missing.end(), l) == e.missing.end()) e.missing.push_back(l);
        if (!e.fix || k < e.fix) {
            e.fix = k;
            e.fixLabel = l;
        }
    }
    return e;
}
// Goes through Explorer so the game or page opens with normal rights
bool OpenAsUser(const string &t, const string &dir, const string &args) {
    bool ok = false;
    IShellWindows *sw = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_ShellWindows, 0, CLSCTX_LOCAL_SERVER, IID_PPV_ARGS(&sw)))) {
        VARIANT l, e;
        VariantInit(&l);
        VariantInit(&e);
        l.vt = VT_I4;
        l.lVal = CSIDL_DESKTOP;
        long h;
        IDispatch *d = nullptr;
        if (sw->FindWindowSW(&l, &e, SWC_DESKTOP, &h, SWFO_NEEDDISPATCH, &d) == S_OK && d) {
            IServiceProvider *sp = nullptr;
            if (SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(&sp)))) {
                IShellBrowser *b = nullptr;
                if (SUCCEEDED(sp->QueryService(SID_STopLevelBrowser, IID_PPV_ARGS(&b)))) {
                    IShellView *v = nullptr;
                    if (SUCCEEDED(b->QueryActiveShellView(&v))) {
                        IDispatch *bg = nullptr;
                        if (SUCCEEDED(v->GetItemObject(SVGIO_BACKGROUND, IID_PPV_ARGS(&bg)))) {
                            IShellFolderViewDual *fv = nullptr;
                            if (SUCCEEDED(bg->QueryInterface(IID_PPV_ARGS(&fv)))) {
                                IDispatch *a = nullptr;
                                if (SUCCEEDED(fv->get_Application(&a))) {
                                    IShellDispatch2 *s2 = nullptr;
                                    if (SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(&s2)))) {
                                        BSTR f = SysAllocString(W16(t).c_str());
                                        VARIANT va, vd, vo, vs;
                                        VariantInit(&va);
                                        VariantInit(&vd);
                                        VariantInit(&vo);
                                        VariantInit(&vs);
                                        if (!dir.empty()) {
                                            vd.vt = VT_BSTR;
                                            vd.bstrVal = SysAllocString(W16(dir).c_str());
                                        }
                                        if (!args.empty()) {
                                            va.vt = VT_BSTR;
                                            va.bstrVal = SysAllocString(W16(args).c_str());
                                        }
                                        vs.vt = VT_I4;
                                        vs.lVal = SW_SHOWNORMAL;
                                        ok = SUCCEEDED(s2->ShellExecute(f, va, vd, vo, vs));
                                        SysFreeString(f);
                                        VariantClear(&vd);
                                        VariantClear(&va);
                                        s2->Release();
                                    }
                                    a->Release();
                                }
                                fv->Release();
                            }
                            bg->Release();
                        }
                        v->Release();
                    }
                    b->Release();
                }
                sp->Release();
            }
            d->Release();
        }
        sw->Release();
    }
    if (!ok && !args.empty())
        ok = (INT_PTR)ShellExecuteW(0, L"open", W16(t).c_str(), W16(args).c_str(), dir.empty() ? 0 : W16(dir).c_str(),
                                    SW_SHOWNORMAL) > 32;
    if (!ok) {
        wstring a = L"\"" + W16(t) + L"\"";
        ok = (INT_PTR)ShellExecuteW(0, L"open", L"explorer.exe", a.c_str(), dir.empty() ? 0 : W16(dir).c_str(), SW_SHOWNORMAL) >
             32;
    }
    return ok;
}
// ---------- display ----------
static wchar_t hzDev[32];
static bool hzTemp = false;
static HWND mainW() { return FindWindowW(L"VigieWnd", 0); }
static bool modeFor(int hz, DEVMODEW &c) {
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof mi);
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(MonitorFromWindow(mainW(), MONITOR_DEFAULTTOPRIMARY), &mi)) return false;
    if (!hzTemp) wcscpy(hzDev, mi.szDevice);
    ZeroMemory(&c, sizeof c);
    c.dmSize = sizeof c;
    if (!EnumDisplaySettingsW(hzDev, ENUM_CURRENT_SETTINGS, &c)) return false;
    c.dmDisplayFrequency = hz;
    c.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL | DM_DISPLAYFREQUENCY;
    return true;
}
int SetHz(int hz) {
    DEVMODEW m;
    if (!modeFor(hz, m) || ChangeDisplaySettingsExW(hzDev, &m, 0, CDS_TEST, 0) != DISP_CHANGE_SUCCESSFUL) return 0;
    if (ChangeDisplaySettingsExW(hzDev, &m, 0, 0, 0) != DISP_CHANGE_SUCCESSFUL) return 0;
    hzTemp = true;
    return 1;
}
bool KeepHz(int hz) {
    DEVMODEW m;
    bool ok = modeFor(hz, m) && ChangeDisplaySettingsExW(hzDev, &m, 0, CDS_UPDATEREGISTRY, 0) == DISP_CHANGE_SUCCESSFUL;
    hzTemp = false;
    return ok;
}
void RevertHz() {
    if (hzTemp) ChangeDisplaySettingsExW(hzDev, 0, 0, 0, 0);
    hzTemp = false;
}
// ---------- BIOS ----------
bool IsUefi() {
    FIRMWARE_TYPE t = FirmwareTypeUnknown;
    return GetFirmwareType(&t) && t == FirmwareTypeUefi;
}
bool RebootBios(string &err) {
    wchar_t sd[MAX_PATH];
    GetSystemDirectoryW(sd, MAX_PATH);
    wstring exe = wstring(sd) + L"\\shutdown.exe";
    DWORD code = 1;
    for (int i = 0; i < 2 && code; i++) {
        wstring c = L"\"" + exe + L"\" /r /fw /t 3";
        STARTUPINFOW si{sizeof si};
        PROCESS_INFORMATION pi;
        if (!CreateProcessW(exe.c_str(), &c[0], 0, 0, FALSE, CREATE_NO_WINDOW, 0, 0, &si, &pi)) {
            err = "commande introuvable";
            return false;
        }
        WaitForSingleObject(pi.hProcess, 8000);
        GetExitCodeProcess(pi.hProcess, &code);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    if (code) err = "ta carte mère ne le permet pas (code " + to_string(code) + ")";
    return !code;
}
