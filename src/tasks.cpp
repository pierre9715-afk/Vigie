// Task manager functions: details, actions, startup, services, sessions
#include "sys.h"
#include <winsvc.h>
#include <wtsapi32.h>
#include <winioctl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <sddl.h>
#include <algorithm>
#include <map>
using namespace std;
static string low(string s) {
    for (auto &c : s)
        if ((unsigned char)c < 128) c = (char)tolower(c);
    return s;
}
static string werr(DWORD e) {
    if (e == ERROR_ACCESS_DENIED) return "accès refusé";
    wchar_t *b = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, 0, e, 0,
                             (LPWSTR)&b, 0, 0);
    string s = n ? U8(wstring(b, n)) : "erreur " + to_string(e);
    if (b) LocalFree(b);
    while (!s.empty() && (unsigned char)s.back() <= ' ')
        s.pop_back();
    return s;
}
CpuInfo ReadCpu() {
    CpuInfo c;
    DWORD n = 0;
    GetLogicalProcessorInformationEx(RelationAll, 0, &n);
    vector<uint8_t> b(n);
    if (n && GetLogicalProcessorInformationEx(RelationAll, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)b.data(), &n))
        for (DWORD o = 0; o < n;) {
            auto *i = (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX *)&b[o];
            if (!i->Size) break;
            if (i->Relationship == RelationProcessorCore) {
                c.cores++;
                for (int g = 0; g < i->Processor.GroupCount; g++)
                    c.logical += __builtin_popcountll(i->Processor.GroupMask[g].Mask);
            } else if (i->Relationship == RelationProcessorPackage)
                c.sockets++;
            else if (i->Relationship == RelationCache) {
                auto &k = i->Cache;
                (k.Level == 1 ? c.l1 : k.Level == 2 ? c.l2 : c.l3) += k.CacheSize;
            }
            o += i->Size;
        }
    DWORD m = 0, z = 4;
    RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, 0, &m, &z);
    c.baseMhz = m;
    c.virt = IsProcessorFeaturePresent(21) || IsProcessorFeaturePresent(20);
    return c;
}
DiskInfo ReadDisk(int n) {
    DiskInfo d;
    wchar_t p[64];
    swprintf(p, 64, L"\\\\.\\PhysicalDrive%d", n);
    HANDLE h = CreateFileW(p, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return d;
    DWORD r;
    uint8_t b[2048] = {};
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceProperty;
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &r, 0)) {
        auto *s = (STORAGE_DEVICE_DESCRIPTOR *)b;
        if (s->ProductIdOffset && s->ProductIdOffset < sizeof b) d.model = (char *)b + s->ProductIdOffset;
        while (!d.model.empty() && d.model.back() == ' ')
            d.model.pop_back();
        d.bus = s->BusType == 17 ? "NVMe" : s->BusType == 11 ? "SATA" : s->BusType == 7 ? "USB" : s->BusType == 3 ? "ATA" : "";
    }
    q.PropertyId = (STORAGE_PROPERTY_ID)7;
    struct {
        DWORD v, s;
        BOOLEAN seek;
    } sp{};
    if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, &sp, sizeof sp, &r, 0)) d.ssd = !sp.seek;
    uint8_t g[256];
    if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, 0, 0, g, sizeof g, &r, 0))
        d.size = ((DISK_GEOMETRY_EX *)g)->DiskSize.QuadPart;
    CloseHandle(h);
    return d;
}
string GpuDriver() {
    for (int i = 0; i < 16; i++) {
        wchar_t k[160], v[128], t[256];
        swprintf(k, 160, L"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\%04d", i);
        DWORD n = sizeof v, m = sizeof t;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, k, L"DriverVersion", RRF_RT_REG_SZ, 0, v, &n)) continue;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, k, L"DriverDesc", RRF_RT_REG_SZ, 0, t, &m)) continue;
        if (wcsstr(t, L"Basic")) continue;
        wstring r = v;
        DWORD z = sizeof v;
        if (!RegGetValueW(HKEY_LOCAL_MACHINE, k, L"DriverDate", RRF_RT_REG_SZ, 0, v, &z)) r += L" (" + wstring(v) + L")";
        return U8(r);
    }
    return "";
}
string MemForm(int &slots, int &used) {
    slots = used = 0;
    string f;
    UINT sz = GetSystemFirmwareTable(0x52534D42, 0, 0, 0);
    if (sz <= 8) return f;
    vector<uint8_t> t(sz);
    sz = GetSystemFirmwareTable(0x52534D42, 0, t.data(), sz);
    size_t p = 8, e = min<size_t>(sz, t.size());
    while (p + 4 <= e) {
        uint8_t ty = t[p], ln = t[p + 1];
        if (ln < 4 || p + ln > e) break;
        if (ty == 17 && ln > 0x12) {
            slots++;
            if (t[p + 0xC] | t[p + 0xD]) {
                used++;
                int m = t[p + 0x12], ff = t[p + 0xE];
                f = string(m == 0x18   ? "DDR3"
                           : m == 0x1A ? "DDR4"
                           : m == 0x22 ? "DDR5"
                           : m == 0x1E ? "LPDDR4"
                           : m == 0x23 ? "LPDDR5"
                                       : "") +
                    (ff == 0xD ? " SODIMM"
                     : ff == 9 ? " DIMM"
                               : "");
            }
        }
        size_t q = p + ln;
        while (q + 1 < e && (t[q] || t[q + 1]))
            q++;
        p = q + 2;
        if (ty == 127) break;
    }
    return f;
}
// ---------- processes ----------
static HANDLE openChk(DWORD pid, uint64_t ct, DWORD acc, string &err) {
    HANDLE h = OpenProcess(acc | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        err = werr(GetLastError());
        return 0;
    }
    FILETIME c, x, k, u;
    if (!GetProcessTimes(h, &c, &x, &k, &u) || ((uint64_t)c.dwHighDateTime << 32 | c.dwLowDateTime) != ct) {
        CloseHandle(h);
        err = "programme déjà fermé";
        return 0;
    }
    return h;
}
typedef BOOL(WINAPI *SPIf)(HANDLE, int, LPVOID, DWORD);
template <class F> static F k32(const char *n) { return (F)(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), n); }
ProcMore ReadMore(DWORD pid) {
    ProcMore m;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return m;
    m.prio = GetPriorityClass(h);
    DWORD_PTR a = 0, s = 0;
    if (GetProcessAffinityMask(h, &a, &s)) {
        m.aff = a;
        m.affSys = s;
    }
    BOOL w = FALSE;
    IsWow64Process(h, &w);
    m.arch = w ? "32 bits" : "64 bits";
    m.gdi = GetGuiResources(h, GR_GDIOBJECTS);
    m.uobj = GetGuiResources(h, GR_USEROBJECTS);
    if (auto f = k32<SPIf>("GetProcessInformation")) {
        ULONG t[3] = {1, 0, 0};
        if (f(h, 4, t, sizeof t)) m.eco = (t[1] & 1) && (t[2] & 1);
    }
    HANDLE t;
    if (OpenProcessToken(h, TOKEN_QUERY, &t)) {
        uint8_t b[512];
        DWORD n;
        if (GetTokenInformation(t, TokenUser, b, sizeof b, &n)) {
            wchar_t u[128], d[128];
            DWORD un = 128, dn = 128;
            SID_NAME_USE x;
            if (LookupAccountSidW(0, ((TOKEN_USER *)b)->User.Sid, u, &un, d, &dn, &x)) m.user = U8(u);
        }
        TOKEN_ELEVATION e;
        if (GetTokenInformation(t, TokenElevation, &e, sizeof e, &n)) m.elev = e.TokenIsElevated != 0;
        CloseHandle(t);
    }
    typedef LONG(NTAPI * Q)(HANDLE, ULONG, PVOID, ULONG, PULONG);
    if (auto q = (Q)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")) {
        ULONG n = 0;
        q(h, 60, 0, 0, &n);
        if (n > 0 && n < (1u << 20)) {
            vector<uint8_t> b(n + 16);
            if (q(h, 60, b.data(), n, &n) >= 0) {
                struct US {
                    USHORT l, m;
                    wchar_t *b;
                } *u = (US *)b.data();
                uint8_t *p = (uint8_t *)u->b;
                if (p >= b.data() && p + u->l <= b.data() + b.size()) m.cmd = U8(wstring(u->b, u->l / 2));
            }
        }
    }
    wchar_t p[2048];
    DWORD pn = 2048;
    if (QueryFullProcessImageNameW(h, 0, p, &pn)) {
        DWORD z, vn = GetFileVersionInfoSizeW(p, &z);
        if (vn) {
            vector<uint8_t> b(vn);
            VS_FIXEDFILEINFO *f;
            UINT fl;
            if (GetFileVersionInfoW(p, 0, vn, b.data()) && VerQueryValueW(b.data(), L"\\", (void **)&f, &fl) && fl) {
                char v[64];
                snprintf(v, 64, "%d.%d.%d.%d", HIWORD(f->dwFileVersionMS), LOWORD(f->dwFileVersionMS), HIWORD(f->dwFileVersionLS),
                         LOWORD(f->dwFileVersionLS));
                m.version = v;
            }
        }
    }
    CloseHandle(h);
    return m;
}
bool SetPrio(DWORD p, uint64_t c, DWORD cls, string &e) {
    HANDLE h = openChk(p, c, PROCESS_SET_INFORMATION, e);
    if (!h) return false;
    bool ok = SetPriorityClass(h, cls);
    if (!ok) e = werr(GetLastError());
    CloseHandle(h);
    return ok;
}
bool SetAff(DWORD p, uint64_t c, uint64_t m, string &e) {
    HANDLE h = openChk(p, c, PROCESS_SET_INFORMATION, e);
    if (!h) return false;
    bool ok = SetProcessAffinityMask(h, (DWORD_PTR)m);
    if (!ok) e = werr(GetLastError());
    CloseHandle(h);
    return ok;
}
bool Suspend(DWORD p, uint64_t c, bool on, string &e) {
    HANDLE h = openChk(p, c, PROCESS_SUSPEND_RESUME, e);
    if (!h) return false;
    typedef LONG(NTAPI * F)(HANDLE);
    auto f = (F)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), on ? "NtSuspendProcess" : "NtResumeProcess");
    bool ok = f && f(h) >= 0;
    if (!ok) e = "refusé par Windows";
    CloseHandle(h);
    return ok;
}
bool SetEco(DWORD p, uint64_t c, bool on, string &e) {
    HANDLE h = openChk(p, c, PROCESS_SET_INFORMATION, e);
    if (!h) return false;
    auto f = k32<SPIf>("SetProcessInformation");
    ULONG s[3] = {1, on ? 1ul : 0ul, on ? 1ul : 0ul};
    bool ok = f && f(h, 4, s, sizeof s);
    if (ok) ok = SetPriorityClass(h, on ? IDLE_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    if (!ok) e = werr(GetLastError());
    CloseHandle(h);
    return ok;
}
string Dump(DWORD p, uint64_t c, const string &name, string &e) {
    HANDLE h = openChk(p, c, PROCESS_QUERY_INFORMATION | PROCESS_VM_READ | PROCESS_DUP_HANDLE, e);
    if (!h) return "";
    wchar_t dir[MAX_PATH];
    SHGetFolderPathW(0, CSIDL_DESKTOPDIRECTORY, 0, 0, dir);
    SYSTEMTIME t;
    GetLocalTime(&t);
    char ts[40];
    snprintf(ts, 40, "_%02d%02d_%02dh%02d%02d.dmp", t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    string out = U8(dir) + "\\" + name + ts;
    HANDLE f = CreateFileW(W16(out).c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    bool ok = false;
    if (f != INVALID_HANDLE_VALUE) {
        typedef BOOL(WINAPI * M)(HANDLE, DWORD, HANDLE, int, void *, void *, void *);
        auto m = (M)(void *)GetProcAddress(LoadLibraryExW(L"dbghelp.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32), "MiniDumpWriteDump");
        ok = m && m(h, p, f, 0x2 | 0x4 | 0x20 | 0x800 | 0x1000, 0, 0, 0);
        if (!ok) e = werr(GetLastError());
        CloseHandle(f);
        if (!ok) DeleteFileW(W16(out).c_str());
    } else
        e = werr(GetLastError());
    CloseHandle(h);
    return ok ? out : "";
}
// ---------- startup ----------
static const wchar_t
    *RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",
    *RUN32 = L"Software\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run",
    *APPR = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\",
    *STORE = L"Software\\Classes\\Local Settings\\Software\\Microsoft\\Windows\\CurrentVersion\\AppModel\\SystemAppData";
static string exeFrom(const string &c) {
    wstring w = W16(c);
    wchar_t x[2048];
    if (ExpandEnvironmentStringsW(w.c_str(), x, 2048)) w = x;
    string s = U8(w);
    if (!s.empty() && s[0] == '"') {
        size_t e = s.find('"', 1);
        return s.substr(1, e == string::npos ? string::npos : e - 1);
    }
    size_t e = low(s).find(".exe");
    return e == string::npos ? s.substr(0, s.find(' ')) : s.substr(0, e + 4);
}
static string verK(const string &p, const wchar_t *k) {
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
static wstring apprKey(int k) { return wstring(APPR) + (k == 2 ? L"Run32" : k >= 3 ? L"StartupFolder" : L"Run"); }
static HKEY rootOf(int k) { return k == 0 || k == 3 || k == 5 ? HKEY_CURRENT_USER : HKEY_LOCAL_MACHINE; }
static bool approved(int k, const wstring &v) {
    uint8_t b[64];
    DWORD n = sizeof b;
    if (RegGetValueW(rootOf(k), apprKey(k).c_str(), v.c_str(), RRF_RT_REG_BINARY, 0, b, &n) || !n) return true;
    return !(b[0] & 1);
}
static void fill(StartupItem &i) {
    string d = verK(i.path, L"FileDescription");
    i.company = verK(i.path, L"CompanyName");
    if (!d.empty()) i.name = d;
}
vector<StartupItem> ReadStartup() {
    vector<StartupItem> r;
    static const char *W[] = {"Registre (toi)",          "Registre (tous)",          "Registre 32 bits (tous)",
                              "Dossier Démarrage (toi)", "Dossier Démarrage (tous)", "Appli du Store"};
    for (int k = 0; k < 3; k++) {
        HKEY h;
        if (RegOpenKeyExW(rootOf(k), k == 2 ? RUN32 : RUN, 0, KEY_READ | KEY_WOW64_64KEY, &h)) continue;
        for (DWORD i = 0;; i++) {
            wchar_t n[512];
            vector<wchar_t> d(4096);
            DWORD nl = 512, dl = (DWORD)d.size() * 2 - 2, t;
            LONG e = RegEnumValueW(h, i, n, &nl, 0, &t, (BYTE *)d.data(), &dl);
            if (e == ERROR_NO_MORE_ITEMS) break;
            if (e || (t != REG_SZ && t != REG_EXPAND_SZ) || !nl) continue;
            StartupItem s;
            s.kind = k;
            s.val = s.name = U8(n);
            s.cmd = U8(d.data());
            s.path = exeFrom(s.cmd);
            s.where = W[k];
            s.on = approved(k, n);
            fill(s);
            r.push_back(s);
        }
        RegCloseKey(h);
    }
    for (int k = 3; k < 5; k++) {
        wchar_t p[MAX_PATH];
        if (SHGetFolderPathW(0, k == 3 ? CSIDL_STARTUP : CSIDL_COMMON_STARTUP, 0, 0, p) != S_OK) continue;
        WIN32_FIND_DATAW f;
        HANDLE h = FindFirstFileW((wstring(p) + L"\\*").c_str(), &f);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || !_wcsicmp(f.cFileName, L"desktop.ini")) continue;
            StartupItem s;
            s.kind = k;
            s.val = U8(f.cFileName);
            s.name = s.val.substr(0, s.val.find_last_of('.'));
            s.cmd = s.path = U8(wstring(p) + L"\\" + f.cFileName);
            s.where = W[k];
            s.on = approved(k, f.cFileName);
            IShellLinkW *l = nullptr;
            if (low(s.val).find(".lnk") != string::npos &&
                SUCCEEDED(CoCreateInstance(CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&l)))) {
                IPersistFile *pf;
                if (SUCCEEDED(l->QueryInterface(IID_PPV_ARGS(&pf)))) {
                    wchar_t t[1024] = L"";
                    if (SUCCEEDED(pf->Load(W16(s.cmd).c_str(), STGM_READ)) && l->GetPath(t, 1024, 0, 0) == S_OK && *t)
                        s.path = U8(t);
                    pf->Release();
                }
                l->Release();
            }
            string keep = s.name;
            fill(s);
            if (s.name.empty()) s.name = keep;
            r.push_back(s);
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    HKEY a;
    if (!RegOpenKeyExW(HKEY_CURRENT_USER, STORE, 0, KEY_READ, &a)) {
        for (DWORD i = 0;; i++) {
            wchar_t n[256];
            DWORD nl = 256;
            if (RegEnumKeyExW(a, i, n, &nl, 0, 0, 0, 0)) break;
            HKEY b;
            if (RegOpenKeyExW(a, n, 0, KEY_READ, &b)) continue;
            for (DWORD j = 0;; j++) {
                wchar_t t[256];
                DWORD tl = 256;
                if (RegEnumKeyExW(b, j, t, &tl, 0, 0, 0, 0)) break;
                DWORD st, z = 4;
                if (RegGetValueW(b, t, L"State", RRF_RT_REG_DWORD, 0, &st, &z)) continue;
                StartupItem s;
                s.kind = 5;
                s.key = U8(wstring(n) + L"\\" + t);
                string f = U8(n);
                f = f.substr(0, f.find('_'));
                size_t d = f.rfind('.');
                s.name = d == string::npos ? f : f.substr(d + 1);
                s.company = d == string::npos ? "" : f.substr(0, d);
                s.cmd = U8(n);
                s.where = W[5];
                s.on = st == 2 || st == 4;
                r.push_back(s);
            }
            RegCloseKey(b);
        }
        RegCloseKey(a);
    }
    sort(r.begin(), r.end(), [](auto &x, auto &y) { return low(x.name) < low(y.name); });
    return r;
}
bool SetStartup(const StartupItem &s, bool on) {
    if (s.kind == 5) {
        DWORD v = on ? 2 : 1;
        return !RegSetKeyValueW(HKEY_CURRENT_USER, (wstring(STORE) + L"\\" + W16(s.key)).c_str(), L"State", REG_DWORD, &v, 4);
    }
    uint8_t b[12] = {(uint8_t)(on ? 2 : 3)};
    if (!on) {
        FILETIME f;
        GetSystemTimeAsFileTime(&f);
        memcpy(b + 4, &f, 8);
    }
    return !RegSetKeyValueW(rootOf(s.kind), apprKey(s.kind).c_str(), W16(s.val).c_str(), REG_BINARY, b, 12);
}
// ---------- services ----------
struct SH {
    SC_HANDLE h;
    ~SH() {
        if (h) CloseServiceHandle(h);
    }
    operator SC_HANDLE() { return h; }
};
vector<Svc> ReadServices() {
    vector<Svc> r;
    SH m{OpenSCManagerW(0, 0, SC_MANAGER_ENUMERATE_SERVICE | SC_MANAGER_CONNECT)};
    if (!m.h) return r;
    DWORD need = 0, n = 0, res = 0;
    EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL, 0, 0, &need, &n, &res, 0);
    vector<uint8_t> b(need + 65536);
    res = 0;
    if (!EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_STATE_ALL, b.data(), (DWORD)b.size(), &need, &n,
                               &res, 0))
        return r;
    auto *s = (ENUM_SERVICE_STATUS_PROCESSW *)b.data();
    for (DWORD i = 0; i < n; i++) {
        Svc v;
        v.name = U8(s[i].lpServiceName);
        v.disp = U8(s[i].lpDisplayName);
        v.pid = s[i].ServiceStatusProcess.dwProcessId;
        v.state = s[i].ServiceStatusProcess.dwCurrentState;
        v.canStop = s[i].ServiceStatusProcess.dwControlsAccepted & SERVICE_ACCEPT_STOP;
        SH h{OpenServiceW(m, s[i].lpServiceName, SERVICE_QUERY_CONFIG)};
        if (h.h) {
            vector<uint8_t> c(8192);
            DWORD z;
            if (QueryServiceConfigW(h, (QUERY_SERVICE_CONFIGW *)c.data(), (DWORD)c.size(), &z)) {
                auto *q = (QUERY_SERVICE_CONFIGW *)c.data();
                v.start = q->dwStartType;
                v.path = q->lpBinaryPathName ? U8(q->lpBinaryPathName) : "";
            }
            SERVICE_DELAYED_AUTO_START_INFO di;
            if (v.start == 2 && QueryServiceConfig2W(h, SERVICE_CONFIG_DELAYED_AUTO_START_INFO, (BYTE *)&di, sizeof di, &z))
                v.delayed = di.fDelayedAutostart;
        }
        r.push_back(v);
    }
    return r;
}
string SvcDesc(const string &n) {
    SH m{OpenSCManagerW(0, 0, SC_MANAGER_CONNECT)};
    SH h{m.h ? OpenServiceW(m, W16(n).c_str(), SERVICE_QUERY_CONFIG) : 0};
    if (!h.h) return "";
    vector<uint8_t> b(16384);
    DWORD z;
    if (!QueryServiceConfig2W(h, SERVICE_CONFIG_DESCRIPTION, b.data(), (DWORD)b.size(), &z)) return "";
    auto *d = (SERVICE_DESCRIPTIONW *)b.data();
    return d->lpDescription ? U8(d->lpDescription) : "";
}
bool SvcDo(const string &n, int w, string &e) {
    SH m{OpenSCManagerW(0, 0, SC_MANAGER_CONNECT)};
    SH h{m.h ? OpenServiceW(m, W16(n).c_str(), SERVICE_START | SERVICE_STOP | SERVICE_QUERY_STATUS) : 0};
    if (!h.h) {
        e = werr(GetLastError());
        return false;
    }
    auto wait = [&](DWORD st) {
        SERVICE_STATUS s;
        for (int i = 0; i < 60; i++) {
            if (!QueryServiceStatus(h, &s)) return false;
            if (s.dwCurrentState == st) return true;
            Sleep(250);
        }
        return false;
    };
    SERVICE_STATUS s;
    if (w == 0 || w == 2) {
        if (!ControlService(h, SERVICE_CONTROL_STOP, &s) && GetLastError() != ERROR_SERVICE_NOT_ACTIVE) {
            DWORD c = GetLastError();
            e = c == ERROR_DEPENDENT_SERVICES_RUNNING ? "d'autres services actifs en dépendent" : werr(c);
            return false;
        }
        if (!wait(SERVICE_STOPPED)) {
            e = "il ne s'est pas arrêté à temps";
            return false;
        }
    }
    if (w == 1 || w == 2) {
        if (!StartServiceW(h, 0, 0) && GetLastError() != ERROR_SERVICE_ALREADY_RUNNING) {
            e = werr(GetLastError());
            return false;
        }
        if (!wait(SERVICE_RUNNING)) {
            e = "il n'a pas démarré à temps";
            return false;
        }
    }
    return true;
}
bool SvcStart(const string &n, int t, string &e) {
    SH m{OpenSCManagerW(0, 0, SC_MANAGER_CONNECT)};
    SH h{m.h ? OpenServiceW(m, W16(n).c_str(), SERVICE_CHANGE_CONFIG) : 0};
    if (!h.h || !ChangeServiceConfigW(h, SERVICE_NO_CHANGE, t, SERVICE_NO_CHANGE, 0, 0, 0, 0, 0, 0, 0)) {
        e = werr(GetLastError());
        return false;
    }
    return true;
}
// ---------- sessions ----------
vector<Sess> ReadSessions() {
    vector<Sess> r;
    WTS_SESSION_INFOW *w = nullptr;
    DWORD n = 0, me = 0;
    ProcessIdToSessionId(GetCurrentProcessId(), &me);
    if (WTSEnumerateSessionsW(0, 0, 1, &w, &n)) {
        for (DWORD i = 0; i < n; i++) {
            Sess s;
            s.id = w[i].SessionId;
            s.state = w[i].State;
            s.station = U8(w[i].pWinStationName ? w[i].pWinStationName : L"");
            s.me = s.id == me;
            wchar_t *u = nullptr;
            DWORD z;
            if (WTSQuerySessionInformationW(0, s.id, WTSUserName, &u, &z) && u) {
                s.user = U8(u);
                WTSFreeMemory(u);
            }
            if (!s.user.empty() || s.id == 0) r.push_back(s);
        }
        WTSFreeMemory(w);
    }
    return r;
}
bool SessDo(DWORD id, bool off) { return off ? WTSLogoffSession(0, id, FALSE) : WTSDisconnectSession(0, id, FALSE); }
bool RunTask(const string &l, bool admin, string &e) {
    wstring w = W16(l);
    wchar_t x[4096];
    if (ExpandEnvironmentStringsW(w.c_str(), x, 4096)) w = x;
    while (!w.empty() && w[0] == L' ')
        w.erase(0, 1);
    wstring f = w, a;
    if (!w.empty() && w[0] == L'"') {
        size_t q = w.find(L'"', 1);
        if (q != wstring::npos) {
            f = w.substr(1, q - 1);
            a = w.substr(q + 1);
        }
    } else if (GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES) {
        size_t q = w.find(L' ');
        if (q != wstring::npos && w.find(L"://") == wstring::npos) {
            f = w.substr(0, q);
            a = w.substr(q + 1);
        }
    }
    while (!a.empty() && a[0] == L' ')
        a.erase(0, 1);
    if (f.empty()) return false;
    if (!admin) return OpenAsUser(U8(f), "", U8(a));
    SHELLEXECUTEINFOW s{sizeof s};
    s.fMask = SEE_MASK_FLAG_NO_UI;
    s.lpVerb = IsElevated() ? nullptr : L"runas";
    s.lpFile = f.c_str();
    s.lpParameters = a.empty() ? 0 : a.c_str();
    s.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExW(&s)) return true;
    e = werr(GetLastError());
    return false;
}
void RestartExplorer() {
    HWND t = FindWindowW(L"Shell_TrayWnd", 0);
    DWORD pid = 0;
    if (t) GetWindowThreadProcessId(t, &pid);
    if (pid)
        if (HANDLE h = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid)) {
            TerminateProcess(h, 2);
            WaitForSingleObject(h, 3000);
            CloseHandle(h);
        }
    for (int i = 0; i < 16; i++) {
        Sleep(250);
        if (FindWindowW(L"Shell_TrayWnd", 0)) return;
    } // Windows restarts it by itself; otherwise we do
    ShellExecuteW(0, L"open", L"explorer.exe", 0, 0, SW_SHOWNORMAL);
}
