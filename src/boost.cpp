#include "sys.h"
#include <winhttp.h>
#include <powrprof.h>
#include <shlobj.h>
#include <fstream>
#include <algorithm>
#include <set>
#include <mutex>
using namespace std;
wstring AppDir() {
    wchar_t p[MAX_PATH];
    if (SHGetFolderPathW(0, CSIDL_APPDATA, 0, 0, p) != S_OK) return L"";
    wstring d = wstring(p) + L"\\Vigie";
    CreateDirectoryW(d.c_str(), 0);
    return d;
}
// ---------- clean closing ----------
struct EW {
    const set<DWORD> *p;
    vector<HWND> w;
};
static BOOL CALLBACK enumW(HWND h, LPARAM l) {
    auto *e = (EW *)l;
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    if (e->p->count(pid) && IsWindowVisible(h) && !(GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
        RECT r;
        if (GetWindowRect(h, &r) && (IsIconic(h) || (r.right - r.left > 1 && r.bottom - r.top > 1))) e->w.push_back(h);
    }
    return TRUE;
}
static vector<HWND> wins(const set<DWORD> &p) {
    EW e{&p, {}};
    EnumWindows(enumW, (LPARAM)&e);
    return e.w;
}
static bool alive(DWORD pid, uint64_t ct) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED;
    FILETIME c, x, k, u;
    bool a = WaitForSingleObject(h, 0) == WAIT_TIMEOUT && GetProcessTimes(h, &c, &x, &k, &u) &&
             ((uint64_t)c.dwHighDateTime << 32 | c.dwLowDateTime) == ct;
    CloseHandle(h);
    return a;
}
static uint64_t avail() {
    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    return m.ullAvailPhys;
}
CloseRes CloseApps(const vector<CloseItem> &items) {
    CloseRes r;
    uint64_t before = avail();
    size_t n = items.size();
    vector<bool> had(n);
    auto pids = [&](size_t i) {
        set<DWORD> s;
        for (auto &x : items[i].p)
            if (alive(x.first, x.second)) s.insert(x.first);
        return s;
    };
    for (size_t i = 0; i < n; i++) {
        auto w = wins(pids(i));
        had[i] = !w.empty();
        for (HWND h : w)
            PostMessageW(h, WM_CLOSE, 0, 0);
    }
    // give programs time to close or to show their "Save changes?" prompt
    for (int t = 0; t < 24; t++) {
        bool any = false;
        for (size_t i = 0; i < n; i++)
            if (had[i] && !wins(pids(i)).empty()) any = true;
        if (!any) break;
        Sleep(250);
    }
    Sleep(400);
    for (size_t i = 0; i < n; i++) {
        auto s = pids(i);
        if (!s.empty() && !wins(s).empty()) {
            r.waiting.push_back(items[i].title);
            continue;
        }
        string e;
        bool ok = true;
        for (auto &x : items[i].p)
            if (s.count(x.first) && !KillProc(x.first, x.second, e)) ok = false;
        if (ok)
            r.closed++;
        else
            r.failed.push_back(items[i].title);
    }
    Sleep(1200);
    r.freedMb = ((double)avail() - (double)before) / 1048576;
    return r;
}
// ---------- hardware ----------
typedef LONG(WINAPI *RtlGV)(OSVERSIONINFOW *);
HwInfo ReadHw(HWND hw) {
    HwInfo i;
    wchar_t b[256];
    DWORD n = sizeof b;
    if (!RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString",
                      RRF_RT_REG_SZ, 0, b, &n))
        i.cpu = U8(b);
    while (!i.cpu.empty() && i.cpu.back() == ' ')
        i.cpu.pop_back();
    ULONGLONG kb = 0;
    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    i.ramGb = GetPhysicallyInstalledSystemMemory(&kb) && kb ? kb / 1048576.0 : m.ullTotalPhys / 1073741824.0;
    if (auto f = (RtlGV)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion")) {
        OSVERSIONINFOW v{sizeof v};
        f(&v);
        i.win = v.dwBuildNumber >= 22000 ? 11 : v.dwMajorVersion;
    }
    UINT sz = GetSystemFirmwareTable('RSMB', 0, 0, 0);
    if (sz > 8) {
        vector<uint8_t> t(sz);
        sz = GetSystemFirmwareTable('RSMB', 0, t.data(), sz);
        size_t p = 8, e = min<size_t>(sz, t.size());
        while (p + 4 <= e) {
            uint8_t ty = t[p], ln = t[p + 1];
            if (ln < 4 || p + ln > e) break;
            auto w = [&](int o) -> int { return o + 2 <= ln ? t[p + o] | t[p + o + 1] << 8 : 0; };
            if (ty == 17 && w(0x0C)) {
                i.sticks++;
                int s = w(0x15), c = w(0x20);
                if (s > 0 && s < 0xFFFF) i.ramMax = i.ramMax ? min(i.ramMax, s) : s;
                if (c > 0 && c < 0xFFFF) i.ramNow = i.ramNow ? min(i.ramNow, c) : c;
            }
            size_t q = p + ln;
            while (q + 1 < e && (t[q] || t[q + 1]))
                q++;
            p = q + 2;
            if (ty == 127) break;
        }
    }
    MONITORINFOEXW mi;
    ZeroMemory(&mi, sizeof mi);
    mi.cbSize = sizeof mi;
    if (GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTOPRIMARY), &mi)) {
        DEVMODEW c{}, d{};
        c.dmSize = d.dmSize = sizeof c;
        if (EnumDisplaySettingsW(mi.szDevice, ENUM_CURRENT_SETTINGS, &c)) {
            i.hz = i.hzMax = c.dmDisplayFrequency;
            for (DWORD k = 0; EnumDisplaySettingsW(mi.szDevice, k, &d); k++)
                if (d.dmPelsWidth == c.dmPelsWidth && d.dmPelsHeight == c.dmPelsHeight)
                    i.hzMax = max(i.hzMax, (int)d.dmDisplayFrequency);
        }
    }
    wchar_t ds[512];
    GetLogicalDriveStringsW(511, ds);
    for (wchar_t *p = ds; *p; p += wcslen(p) + 1)
        if (GetDriveTypeW(p) == DRIVE_FIXED) {
            ULARGE_INTEGER a;
            if (GetDiskFreeSpaceExW(p, &a, 0, 0) && a.QuadPart / 1073741824.0 > i.diskGb) {
                i.diskGb = a.QuadPart / 1073741824.0;
                i.disk = U8(wstring(p, 2));
            }
        }
    SYSTEM_POWER_STATUS ps;
    i.battery = GetSystemPowerStatus(&ps) && ps.ACLineStatus == 0;
    return i;
}
// ---------- Max FPS: every setting is saved to disk before it is changed, then restored ----------
struct RV {
    const wchar_t *k, *v;
    DWORD want;
};
static const RV RVS[] = {{L"Software\\Microsoft\\GameBar", L"AutoGameModeEnabled", 1},
                         {L"System\\GameConfigStore", L"GameDVR_Enabled", 0},
                         {L"Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR", L"AppCaptureEnabled", 0}};
static const GUID HIPERF = {0x8c5e7fda, 0xe8bf, 0x4a96, {0x9a, 0x85, 0xa6, 0xe2, 0x3a, 0x8c, 0x63, 0x5c}};
static wstring statePath() {
    auto d = AppDir();
    return d.empty() ? L"" : d + L"\\fpsmax.txt";
}
static long long rd(const RV &r) {
    DWORD d, n = 4;
    return RegGetValueW(HKEY_CURRENT_USER, r.k, r.v, RRF_RT_REG_DWORD, 0, &d, &n) ? -1 : (long long)d;
}
static bool wr(const RV &r, DWORD d) { return !RegSetKeyValueW(HKEY_CURRENT_USER, r.k, r.v, REG_DWORD, &d, 4); }
static vector<string> saved;
static bool store() {
    auto p = statePath();
    if (p.empty()) return false;
    FILE *f = _wfopen(p.c_str(), L"wb");
    if (!f) return false;
    for (auto &s : saved)
        fprintf(f, "%s\n", s.c_str());
    return fclose(f) == 0;
}
BoostRes BoostOn(const BoostOpt &o) {
    BoostRes r;
    saved.clear();
    auto reg = [&](int i) {
        long long c = rd(RVS[i]);
        if (c == RVS[i].want || (c < 0 && i == 0)) return 2;
        saved.push_back("reg " + to_string(i) + " " + to_string(c));
        if (!store()) {
            saved.pop_back();
            return -1;
        }
        return wr(RVS[i], RVS[i].want) ? 1 : -1;
    };
    if (o.gameMode) r.gameMode = reg(0);
    if (o.dvr) {
        int a = reg(1), b = reg(2);
        r.dvr = a < 0 || b < 0 ? -1 : a == 1 || b == 1 ? 1 : 2;
    }
    if (o.power) {
        GUID *g = nullptr;
        if (PowerGetActiveScheme(0, &g) == ERROR_SUCCESS && g) {
            if (IsEqualGUID(*g, HIPERF))
                r.power = 2;
            else {
                wchar_t w[64];
                StringFromGUID2(*g, w, 64);
                saved.push_back("power " + U8(w));
                r.power = store() && PowerSetActiveScheme(0, &HIPERF) == ERROR_SUCCESS ? 1 : -1;
                if (r.power < 0) saved.pop_back();
            }
            LocalFree(g);
        } else
            r.power = -1;
    }
    if (saved.empty())
        DeleteFileW(statePath().c_str());
    else
        store();
    return r;
}
void BoostOff() {
    for (auto &s : saved) {
        int i;
        long long v;
        if (sscanf(s.c_str(), "reg %d %lld", &i, &v) == 2 && i >= 0 && i < 3) {
            if (rd(RVS[i]) != RVS[i].want) continue;
            if (v < 0)
                RegDeleteKeyValueW(HKEY_CURRENT_USER, RVS[i].k, RVS[i].v);
            else
                wr(RVS[i], (DWORD)v);
        } else if (s.compare(0, 6, "power ") == 0) {
            GUID g, *c = nullptr;
            bool ours = PowerGetActiveScheme(0, &c) == ERROR_SUCCESS && c && IsEqualGUID(*c, HIPERF);
            if (c) LocalFree(c);
            if (ours && CLSIDFromString(W16(s.substr(6)).c_str(), &g) == S_OK) PowerSetActiveScheme(0, &g);
        }
    }
    saved.clear();
    auto p = statePath();
    if (!p.empty()) DeleteFileW(p.c_str());
}
void BoostRecover() {
    auto p = statePath();
    if (p.empty()) return;
    FILE *f = _wfopen(p.c_str(), L"rb");
    if (!f) return;
    char b[256];
    saved.clear();
    while (fgets(b, 256, f)) {
        string s = b;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
            s.pop_back();
        if (!s.empty()) saved.push_back(s);
    }
    fclose(f);
    BoostOff();
}
typedef BOOL(WINAPI *SPI_)(HANDLE, int, LPVOID, DWORD);
static bool prio(DWORD pid, uint64_t ct, bool lower) {
    HANDLE h = OpenProcess(PROCESS_SET_INFORMATION | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return false;
    FILETIME c, x, k, u;
    bool ok = GetProcessTimes(h, &c, &x, &k, &u) && ((uint64_t)c.dwHighDateTime << 32 | c.dwLowDateTime) == ct;
    if (ok)
        ok = GetPriorityClass(h) == (lower ? NORMAL_PRIORITY_CLASS : BELOW_NORMAL_PRIORITY_CLASS) &&
             SetPriorityClass(h, lower ? BELOW_NORMAL_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    if (ok)
        if (auto f = (SPI_)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "SetProcessInformation")) {
            ULONG s[3] = {1, lower ? 1ul : 0ul, lower ? 1ul : 0ul};
            f(h, 4, s, sizeof s);
        }
    CloseHandle(h);
    return ok;
}
bool Lower(DWORD p, uint64_t c) { return prio(p, c, true); }
void Restore(DWORD p, uint64_t c) { prio(p, c, false); }
// ---------- web ----------
string HttpGet(const string &host, const string &path, string &err) {
    string out;
    HINTERNET s = WinHttpOpen(L"Vigie/1.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, 0, 0, 0), c = 0, r = 0;
    if (!s) s = WinHttpOpen(L"Vigie/1.1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, 0, 0, 0);
    if (s) {
        WinHttpSetTimeouts(s, 6000, 6000, 8000, 8000);
        c = WinHttpConnect(s, W16(host).c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    }
    if (c) r = WinHttpOpenRequest(c, L"GET", W16(path).c_str(), 0, 0, 0, WINHTTP_FLAG_SECURE);
    if (r && WinHttpSendRequest(r, 0, 0, 0, 0, 0, 0) && WinHttpReceiveResponse(r, 0)) {
        DWORD st = 0, n = 4;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, 0, &st, &n, 0);
        if (st != 200)
            err = st == 429 ? "Steam limite les recherches, réessaie dans une minute."
                            : "Steam a répondu avec une erreur (" + to_string(st) + ").";
        else
            for (;;) {
                char b[16384];
                DWORD g = 0;
                if (!WinHttpReadData(r, b, sizeof b, &g)) {
                    err = "Connexion interrompue.";
                    break;
                }
                if (!g) break;
                out.append(b, g);
                if (out.size() > 8u << 20) break;
            }
    } else
        err = "Impossible de joindre Steam. Vérifie ta connexion.";
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return out;
}
