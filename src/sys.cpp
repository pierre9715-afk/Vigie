#include <winsock2.h>
#include <ws2tcpip.h>
#include <ws2ipdef.h>
#include "sys.h"
#include <initguid.h>
#include <evntrace.h>
#include <evntcons.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <dxgi1_4.h>
#include <psapi.h>
#include <shellapi.h>
#include <winternl.h>
#include <thread>
#include <mutex>
#include <atomic>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <cwctype>
using namespace std;
string U8(const wstring &w) {
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), 0, 0, 0, 0);
    string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, 0, 0);
    return s;
}
wstring W16(const string &s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0);
    wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
bool IsElevated() {
    HANDLE t;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
    TOKEN_ELEVATION e{};
    DWORD n;
    BOOL ok = GetTokenInformation(t, TokenElevation, &e, sizeof e, &n);
    CloseHandle(t);
    return ok && e.TokenIsElevated;
}

// ---------- processes ----------
struct SPI {
    ULONG Next, Threads;
    LARGE_INTEGER WsPriv;
    ULONG HardFault, ThrHW;
    ULONGLONG Cycle;
    LARGE_INTEGER Create, User, Kernel;
    UNICODE_STRING Name;
    LONG Prio;
    HANDLE Pid, Parent;
    ULONG Handles, Session;
    ULONG_PTR Key;
    SIZE_T PeakVirt, Virt;
    ULONG Faults;
    SIZE_T PeakWs, Ws, QPP, QP, QPNP, QNP, Pagefile, PeakPagefile, PrivatePages;
    LARGE_INTEGER ROps, WOps, OOps, RBytes, WBytes, OBytes;
};
struct STI {
    LARGE_INTEGER K, U, C;
    ULONG Wait;
    PVOID Start;
    HANDLE P, T;
    LONG Prio, Base;
    ULONG Ctx, State, Reason;
};
static_assert(sizeof(SPI) == 256 && sizeof(STI) == 80, "agencement NT");
struct WinInf {
    string title;
    bool hung = false;
};
static BOOL CALLBACK enumWin(HWND h, LPARAM l) {
    auto &m = *(unordered_map<DWORD, WinInf> *)l;
    if (!IsWindowVisible(h) || GetWindow(h, GW_OWNER) || (GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) return TRUE;
    wchar_t t[200];
    int n = InternalGetWindowText(h, t, 200);
    if (n <= 0) return TRUE;
    DWORD ck = 0;
    static auto f = (HRESULT(WINAPI *)(HWND, DWORD, PVOID, DWORD))(void *)GetProcAddress(LoadLibraryW(L"dwmapi.dll"),
                                                                                         "DwmGetWindowAttribute");
    if (f && SUCCEEDED(f(h, 14, &ck, 4)) && ck) return TRUE;
    DWORD pid;
    GetWindowThreadProcessId(h, &pid);
    auto &w = m[pid];
    if (w.title.empty()) w.title = U8(wstring(t, n));
    if (IsHungAppWindow(h)) w.hung = true;
    return TRUE;
}
typedef LONG(NTAPI *NtQSI)(ULONG, PVOID, ULONG, PULONG);

// ---------- network per process (ETW Microsoft-Windows-Kernel-Network) ----------
static const GUID KNET = {0x7DD42A49, 0x5329, 0x4832, {0x8D, 0xFD, 0x43, 0xD9, 0x79, 0x15, 0x3A, 0x88}};
static const wchar_t *SESS = L"VigieReseau";
struct NetAcc {
    uint64_t d = 0, u = 0;
};
static const GUID KDXGI = {0xCA11C036, 0x0102, 0x4A2D, {0xA6, 0xAD, 0xF0, 0x3C, 0xFE, 0xD5, 0xD3, 0xC9}},
                  KD3D9 = {0x783ACA0A, 0x790E, 0x4D7F, {0x84, 0x51, 0xAA, 0x85, 0x05, 0x11, 0xC6, 0xB9}};
static unordered_map<DWORD, int> fpsAcc;
static atomic<bool> fpsWant{false};
static bool fpsOn = false;
void SysFps(bool b) { fpsWant = b; }
static mutex netMx;
static unordered_map<DWORD, NetAcc> netAcc;
static TRACEHANDLE hSess = 0, hTrace = INVALID_PROCESSTRACE_HANDLE;
static thread netThr;
struct TraceProps {
    EVENT_TRACE_PROPERTIES p;
    wchar_t name[64];
};
static void initProps(TraceProps &t) {
    ZeroMemory(&t, sizeof t);
    t.p.Wnode.BufferSize = sizeof t;
    t.p.Wnode.Flags = WNODE_FLAG_TRACED_GUID;
    t.p.Wnode.ClientContext = 1;
    t.p.BufferSize = 64;
    t.p.MinimumBuffers = 16;
    t.p.MaximumBuffers = 128;
    t.p.FlushTimer = 1;
    t.p.LogFileMode = EVENT_TRACE_REAL_TIME_MODE;
    t.p.LoggerNameOffset = offsetof(TraceProps, name);
}
static void WINAPI onEvent(PEVENT_RECORD r) {
    auto id = r->EventHeader.EventDescriptor.Id;
    if (IsEqualGUID(r->EventHeader.ProviderId, KDXGI) || IsEqualGUID(r->EventHeader.ProviderId, KD3D9)) {
        bool nine = r->EventHeader.ProviderId.Data1 == KD3D9.Data1;
        if (nine ? id != 1 : (id != 42 && id != 55)) return;
        if (id == 42) {
            unsigned o = r->EventHeader.Flags & EVENT_HEADER_FLAG_32_BIT_HEADER ? 4 : 8;
            if (r->UserDataLength >= o + 4) {
                DWORD f;
                memcpy(&f, (uint8_t *)r->UserData + o, 4);
                if (f & 1) return;
            }
        } // DXGI_PRESENT_TEST: nothing is displayed
        lock_guard<mutex> l(netMx);
        fpsAcc[r->EventHeader.ProcessId]++;
        return;
    }
    if (!IsEqualGUID(r->EventHeader.ProviderId, KNET)) return;
    bool up, v6;
    switch (r->EventHeader.EventDescriptor.Id) {
    case 10:
    case 42:
        up = true;
        v6 = false;
        break;
    case 11:
    case 43:
        up = false;
        v6 = false;
        break;
    case 26:
    case 58:
        up = true;
        v6 = true;
        break;
    case 27:
    case 59:
        up = false;
        v6 = true;
        break;
    default:
        return;
    }
    if (r->UserDataLength < (v6 ? 40 : 16)) return;
    const uint8_t *b = (const uint8_t *)r->UserData;
    DWORD pid, size;
    memcpy(&pid, b, 4);
    memcpy(&size, b + 4, 4);
    // local traffic (loopback 127.x / ::1) does not go over the network
    if (!v6) {
        if (b[8] == 127) return;
    } else {
        static const uint8_t lo[16] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1};
        if (!memcmp(b + 8, lo, 16)) return;
    }
    lock_guard<mutex> l(netMx);
    auto &a = netAcc[pid];
    (up ? a.u : a.d) += size;
}
static bool netStart() {
    TraceProps t;
    initProps(t);
    ControlTraceW(0, SESS, &t.p, EVENT_TRACE_CONTROL_STOP);
    initProps(t);
    if (StartTraceW(&hSess, SESS, &t.p) != ERROR_SUCCESS) {
        hSess = 0;
        return false;
    }
    auto stop = [&] {
        initProps(t);
        ControlTraceW(hSess, nullptr, &t.p, EVENT_TRACE_CONTROL_STOP);
        hSess = 0;
    };
    if (EnableTraceEx2(hSess, &KNET, EVENT_CONTROL_CODE_ENABLE_PROVIDER, TRACE_LEVEL_VERBOSE, 0x30, 0, 0, nullptr) !=
        ERROR_SUCCESS) {
        stop();
        return false;
    }
    EVENT_TRACE_LOGFILEW lf{};
    lf.LoggerName = (LPWSTR)SESS;
    lf.ProcessTraceMode = PROCESS_TRACE_MODE_REAL_TIME | PROCESS_TRACE_MODE_EVENT_RECORD;
    lf.EventRecordCallback = onEvent;
    hTrace = OpenTraceW(&lf);
    if (hTrace == INVALID_PROCESSTRACE_HANDLE) {
        stop();
        return false;
    }
    netThr = thread([] {
        TRACEHANDLE h = hTrace;
        ProcessTrace(&h, 1, nullptr, nullptr);
    });
    return true;
}
static void netFlush() {
    if (!hSess) return;
    TraceProps t;
    initProps(t);
    ControlTraceW(hSess, nullptr, &t.p, EVENT_TRACE_CONTROL_FLUSH);
    Sleep(40);
}
static void netStop() {
    if (!hSess) return;
    TraceProps t;
    initProps(t);
    ControlTraceW(hSess, nullptr, &t.p, EVENT_TRACE_CONTROL_STOP);
    CloseTrace(hTrace);
    if (netThr.joinable()) netThr.join();
    hSess = 0;
}

// ---------- GPU (PDH counters, all brands) ----------
static PDH_HQUERY q;
static PDH_HCOUNTER cDed, cSha, cEng, cAdD, cAdS, cIdle, cRd, cWr, cMs, cPerf;
static LUID gpuLuid;
static uint64_t gpuShared;
static wstring luidTag;
static uint64_t gpuTotal;
static string gpuName;
static bool integrated;
static void gpuInit() {
    IDXGIFactory1 *f = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) {
        IDXGIAdapter1 *a;
        uint64_t best = 0;
        bool any = false;
        for (UINT i = 0; f->EnumAdapters1(i, &a) == S_OK; i++) {
            DXGI_ADAPTER_DESC1 d;
            a->GetDesc1(&d);
            a->Release();
            if (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) continue;
            if (!any || d.DedicatedVideoMemory > best) {
                any = true;
                best = d.DedicatedVideoMemory;
                integrated = best < (600ull << 20);
                gpuTotal = best + (integrated ? d.SharedSystemMemory : 0);
                gpuName = U8(d.Description);
                wchar_t t[64];
                gpuLuid = d.AdapterLuid;
                gpuShared = d.SharedSystemMemory;
                swprintf(t, 64, L"luid_0x%08X_0x%08X", (unsigned)d.AdapterLuid.HighPart, (unsigned)d.AdapterLuid.LowPart);
                luidTag = t;
                for (auto &c : luidTag)
                    c = towlower(c);
            }
        }
        f->Release();
    }
    if (PdhOpenQueryW(0, 0, &q) != ERROR_SUCCESS) {
        q = 0;
        return;
    }
    auto add = [](const wchar_t *p, PDH_HCOUNTER *c) {
        if (PdhAddEnglishCounterW(q, p, 0, c) != ERROR_SUCCESS) *c = 0;
    };
    add(L"\\GPU Process Memory(*)\\Dedicated Usage", &cDed);
    add(L"\\GPU Process Memory(*)\\Shared Usage", &cSha);
    add(L"\\GPU Engine(*)\\Utilization Percentage", &cEng);
    add(L"\\GPU Adapter Memory(*)\\Dedicated Usage", &cAdD);
    add(L"\\GPU Adapter Memory(*)\\Shared Usage", &cAdS);
    add(L"\\PhysicalDisk(*)\\% Idle Time", &cIdle);
    add(L"\\PhysicalDisk(*)\\Disk Read Bytes/sec", &cRd);
    add(L"\\PhysicalDisk(*)\\Disk Write Bytes/sec", &cWr);
    add(L"\\PhysicalDisk(*)\\Avg. Disk sec/Transfer", &cMs);
    add(L"\\Processor Information(*)\\% Processor Performance", &cPerf);
    PdhCollectQueryData(q);
}
// GPU temperature and fan: same source as Task Manager
struct KPerf {
    UINT32 Idx;
    ULONGLONG MF, MMF, MMFO, MB, PB;
    ULONG Fan, Power, Temp;
    UCHAR Ov;
};
static void gpuSensors(Perf &p) {
    static auto g = GetModuleHandleW(L"gdi32.dll");
    struct OA {
        LUID l;
        UINT h;
    };
    struct QI {
        UINT h;
        int t;
        void *d;
        UINT n;
    };
    struct CA {
        UINT h;
    };
    static auto fo = (LONG(WINAPI *)(OA *))(void *)GetProcAddress(g, "D3DKMTOpenAdapterFromLuid");
    static auto fq = (LONG(WINAPI *)(QI *))(void *)GetProcAddress(g, "D3DKMTQueryAdapterInfo");
    static auto fc = (LONG(WINAPI *)(CA *))(void *)GetProcAddress(g, "D3DKMTCloseAdapter");
    if (!fo || !fq || !fc || luidTag.empty()) return;
    OA o{gpuLuid, 0};
    if (fo(&o)) return;
    KPerf k{};
    QI i{o.h, 62, &k, sizeof k};
    if (!fq(&i)) {
        if (k.Temp > 0 && k.Temp < 1500) p.gpuTemp = k.Temp / 10.0;
        if (k.Fan < 20000) p.gpuFan = k.Fan;
    }
    CA c{o.h};
    fc(&c);
}
template <class F> static bool each(PDH_HCOUNTER c, F f) {
    if (!c) return false;
    static vector<uint8_t> buf;
    for (int k = 0; k < 4; k++) {
        DWORD sz = (DWORD)buf.size(), n = 0;
        auto *it = (PDH_FMT_COUNTERVALUE_ITEM_W *)buf.data();
        PDH_STATUS s = PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE | PDH_FMT_NOCAP100, &sz, &n, sz ? it : nullptr);
        if (s == (PDH_STATUS)PDH_MORE_DATA) {
            buf.resize(sz + 4096);
            continue;
        }
        if (s != ERROR_SUCCESS) return false;
        for (DWORD i = 0; i < n; i++)
            if (it[i].szName &&
                (it[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || it[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)) {
                wstring nm = it[i].szName;
                for (auto &ch : nm)
                    ch = towlower(ch);
                f(nm, it[i].FmtValue.doubleValue);
            }
        return true;
    }
    return false;
}
static DWORD pidOf(const wstring &n) { return n.compare(0, 4, L"pid_") ? 0 : (DWORD)wcstoul(n.c_str() + 4, 0, 10); }
static bool mainGpu(const wstring &n) { return luidTag.empty() || n.find(luidTag) != wstring::npos; }

// ---------- file info ----------
struct FileInf {
    string desc, company;
};
static FileInf fileInfo(const wstring &p) {
    FileInf r;
    DWORD h, n = GetFileVersionInfoSizeW(p.c_str(), &h);
    if (!n) return r;
    vector<uint8_t> b(n);
    if (!GetFileVersionInfoW(p.c_str(), 0, n, b.data())) return r;
    struct LC {
        WORD l, c;
    } *t;
    UINT tl;
    WORD l = 0x409, c = 1200;
    if (VerQueryValueW(b.data(), L"\\VarFileInfo\\Translation", (void **)&t, &tl) && tl >= sizeof(LC)) {
        l = t->l;
        c = t->c;
    }
    auto get = [&](const wchar_t *k) {
        wchar_t s[96];
        swprintf(s, 96, L"\\StringFileInfo\\%04x%04x\\%ls", l, c, k);
        wchar_t *v;
        UINT vl;
        if (!VerQueryValueW(b.data(), s, (void **)&v, &vl) || !vl) return string();
        wstring w(v, wcsnlen(v, vl));
        while (!w.empty() && iswspace(w.back()))
            w.pop_back();
        size_t i = 0;
        while (i < w.size() && iswspace(w[i]))
            i++;
        return U8(w.substr(i));
    };
    r.desc = get(L"FileDescription");
    r.company = get(L"CompanyName");
    return r;
}
static shared_ptr<IconPix> iconOf(const wstring &p) {
    HICON ic = nullptr;
    UINT id;
    if (PrivateExtractIconsW(p.c_str(), 0, 64, 64, &ic, &id, 1, 0) != 1 || !ic) {
        ic = nullptr;
        SHFILEINFOW fi{};
        if (SHGetFileInfoW(p.c_str(), 0, &fi, sizeof fi, SHGFI_ICON | SHGFI_LARGEICON)) ic = fi.hIcon;
    }
    if (!ic) return nullptr;
    ICONINFO ii{};
    shared_ptr<IconPix> r;
    if (GetIconInfo(ic, &ii)) {
        BITMAP bm{};
        if (ii.hbmColor && GetObjectW(ii.hbmColor, sizeof bm, &bm) && bm.bmWidth > 0) {
            int w = bm.bmWidth, h = bm.bmHeight;
            BITMAPINFO bi{};
            bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
            vector<uint32_t> c(w * h), m(w * h);
            HDC dc = GetDC(0);
            GetDIBits(dc, ii.hbmColor, 0, h, c.data(), &bi, DIB_RGB_COLORS);
            bool a = false;
            for (auto v : c)
                if (v >> 24) {
                    a = true;
                    break;
                }
            if (!a) GetDIBits(dc, ii.hbmMask, 0, h, m.data(), &bi, DIB_RGB_COLORS);
            ReleaseDC(0, dc);
            r = make_shared<IconPix>();
            r->w = w;
            r->h = h;
            r->px.resize(w * h);
            for (int i = 0; i < w * h; i++) {
                uint32_t v = c[i], al = a ? v >> 24 : ((m[i] & 0xffffff) ? 0 : 255);
                r->px[i] = al << 24 | (v & 0xff) << 16 | (v & 0xff00) | ((v >> 16) & 0xff);
            }
        }
        if (ii.hbmColor) DeleteObject(ii.hbmColor);
        if (ii.hbmMask) DeleteObject(ii.hbmMask);
    }
    DestroyIcon(ic);
    return r;
}

// ---------- collection loop ----------
struct Known {
    uint64_t ctime = 0, cpuT = 0, dTot = 0, uTot = 0, rT = 0, wT = 0;
    double pd = 0, pu = 0;
    string name, path, desc, company;
    bool critical = false, windows = false, first = true;
};
static unordered_map<DWORD, Known> known;
static unordered_map<string, FileInf> fileCache;
static unordered_set<string> iconDone;
static unordered_map<DWORD, string> services;
static ULONGLONG svcAt = 0;
static mutex mx;
static shared_ptr<Snap> pend;
static HANDLE evOut, evStop;
static atomic<int> ival{1000};
static atomic<bool> paused{false};
static thread thr;
void SysInterval(int ms) { ival = ms; }
void SysPause(bool p) { paused = p; }
shared_ptr<Snap> SysTake() {
    lock_guard<mutex> l(mx);
    auto r = pend;
    pend.reset();
    return r;
}
static const char *CRIT[] = {"system",     "registry",    "secure system", "memory compression", "smss.exe",
                             "csrss.exe",  "wininit.exe", "winlogon.exe",  "services.exe",       "lsass.exe",
                             "lsaiso.exe", "svchost.exe", "dwm.exe",       "fontdrvhost.exe"};
static string low(string s) {
    for (auto &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
static void readServices() {
    services.clear();
    SC_HANDLE m = OpenSCManagerW(0, 0, SC_MANAGER_ENUMERATE_SERVICE);
    if (!m) return;
    DWORD need = 0, n = 0, res = 0;
    EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE, 0, 0, &need, &n, &res, 0);
    vector<uint8_t> b(need + 8192);
    res = 0;
    if (EnumServicesStatusExW(m, SC_ENUM_PROCESS_INFO, SERVICE_WIN32, SERVICE_ACTIVE, b.data(), (DWORD)b.size(), &need, &n, &res,
                              0)) {
        auto *s = (ENUM_SERVICE_STATUS_PROCESSW *)b.data();
        for (DWORD i = 0; i < n; i++) {
            auto &t = services[s[i].ServiceStatusProcess.dwProcessId];
            if (!t.empty()) t += ", ";
            t += U8(s[i].lpDisplayName);
        }
    }
    CloseServiceHandle(m);
}
static void conns(Snap &s) {
    vector<uint8_t> b;
    DWORD n;
    auto tbl = [&](int af) {
        n = 0;
        GetExtendedTcpTable(0, &n, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0);
        for (int i = 0; i < 4; i++) {
            b.resize(n + 2048);
            n = (DWORD)b.size();
            if (GetExtendedTcpTable(b.data(), &n, FALSE, af, TCP_TABLE_OWNER_PID_ALL, 0) == NO_ERROR) return true;
        }
        return false;
    };
    char t[64];
    if (tbl(AF_INET)) {
        auto *p = (MIB_TCPTABLE_OWNER_PID *)b.data();
        for (DWORD i = 0; i < p->dwNumEntries; i++) {
            auto &r = p->table[i];
            if (r.dwState == MIB_TCP_STATE_LISTEN || !r.dwRemoteAddr || (r.dwRemoteAddr & 0xff) == 127) continue;
            inet_ntop(AF_INET, &r.dwRemoteAddr, t, sizeof t);
            s.conns.push_back({r.dwOwningPid, t, ntohs((u_short)r.dwRemotePort), r.dwState == MIB_TCP_STATE_ESTAB});
        }
    }
    if (tbl(AF_INET6)) {
        auto *p = (MIB_TCP6TABLE_OWNER_PID *)b.data();
        for (DWORD i = 0; i < p->dwNumEntries; i++) {
            auto &r = p->table[i];
            if (r.dwState == MIB_TCP_STATE_LISTEN) continue;
            auto *a = (const in6_addr *)r.ucRemoteAddr;
            if (IN6_IS_ADDR_LOOPBACK(a) || IN6_IS_ADDR_UNSPECIFIED(a)) continue;
            inet_ntop(AF_INET6, a, t, sizeof t);
            s.conns.push_back({r.dwOwningPid, t, ntohs((u_short)r.dwRemotePort), r.dwState == MIB_TCP_STATE_ESTAB});
        }
    }
}
struct CoreT {
    LARGE_INTEGER Idle, Kernel, User, R1, R2;
    ULONG R3;
};
static map<uint64_t, pair<uint64_t, uint64_t>> ifPrev;
static void perfTick(Snap &s, NtQSI nt, double dt, const map<wstring, double> &eng, double sharedUsed) {
    Perf &p = s.perf;
    {
        static vector<CoreT> prev;
        vector<CoreT> c(256);
        ULONG n = 0;
        if (nt(8, c.data(), (ULONG)(c.size() * sizeof(CoreT)), &n) >= 0) {
            c.resize(n / sizeof(CoreT));
            if (prev.size() == c.size())
                for (size_t i = 0; i < c.size(); i++) {
                    double tot = (double)(c[i].Kernel.QuadPart - prev[i].Kernel.QuadPart) +
                                 (c[i].User.QuadPart - prev[i].User.QuadPart),
                           id = (double)(c[i].Idle.QuadPart - prev[i].Idle.QuadPart);
                    p.cores.push_back(tot > 0 ? max(0.0, min(100.0, 100 * (tot - id) / tot)) : 0);
                }
            else
                p.cores.assign(c.size(), 0);
            prev = c;
        }
    }
    {
        static double base = 0;
        if (!base) {
            DWORD m = 0, n = 4;
            RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", RRF_RT_REG_DWORD, 0,
                         &m, &n);
            base = m ? m : 1;
        }
        p.mhz = base > 1 ? base : 0;
        each(cPerf, [&](const wstring &n, double v) {
            if (n == L"_total" && v > 1) p.mhz = base * v / 100;
        });
    }
    PERFORMANCE_INFORMATION g{sizeof g};
    if (K32GetPerformanceInfo(&g, sizeof g)) {
        uint64_t z = g.PageSize;
        p.commit = g.CommitTotal * z;
        p.commitMax = g.CommitLimit * z;
        p.cached = g.SystemCache * z;
        p.paged = g.KernelPaged * z;
        p.nonpaged = g.KernelNonpaged * z;
        p.procs = g.ProcessCount;
        p.threads = g.ThreadCount;
        p.handles = g.HandleCount;
    }
    for (auto &x : s.procs)
        if (x.name == "Memory Compression") p.compressed = x.ws;
    map<int, DiskP> dk;
    auto idx = [](const wstring &n) { return iswdigit(n[0]) ? (int)wcstol(n.c_str(), 0, 10) : -1; };
    each(cIdle, [&](const wstring &n, double v) {
        int i = idx(n);
        if (i < 0) return;
        auto &d = dk[i];
        d.n = i;
        size_t b = n.find(L' ');
        d.letters = b == wstring::npos ? "" : U8(n.substr(b + 1));
        for (auto &c : d.letters)
            c = (char)toupper(c);
        d.active = max(0.0, min(100.0, 100 - v));
    });
    each(cRd, [&](const wstring &n, double v) {
        int i = idx(n);
        if (i >= 0 && dk.count(i)) dk[i].rd = v;
    });
    each(cWr, [&](const wstring &n, double v) {
        int i = idx(n);
        if (i >= 0 && dk.count(i)) dk[i].wr = v;
    });
    each(cMs, [&](const wstring &n, double v) {
        int i = idx(n);
        if (i >= 0 && dk.count(i)) dk[i].ms = v * 1000;
    });
    for (auto &d : dk)
        p.disks.push_back(d.second);
    static map<uint64_t, pair<string, string>> ips;
    static ULONGLONG ipAt = 0;
    if (!ipAt || GetTickCount64() - ipAt > 10000) {
        ipAt = GetTickCount64();
        ips.clear();
        ULONG n = 32768;
        vector<uint8_t> b(n);
        ULONG fl = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
        ULONG r = GetAdaptersAddresses(AF_UNSPEC, fl, 0, (IP_ADAPTER_ADDRESSES *)b.data(), &n);
        if (r == ERROR_BUFFER_OVERFLOW) {
            b.resize(n);
            r = GetAdaptersAddresses(AF_UNSPEC, fl, 0, (IP_ADAPTER_ADDRESSES *)b.data(), &n);
        }
        if (r == NO_ERROR)
            for (auto *a = (IP_ADAPTER_ADDRESSES *)b.data(); a; a = a->Next)
                for (auto *u = a->FirstUnicastAddress; u; u = u->Next) {
                    char t[64] = "";
                    auto *sa = u->Address.lpSockaddr;
                    auto &o = ips[a->Luid.Value];
                    if (sa->sa_family == AF_INET) {
                        inet_ntop(AF_INET, &((sockaddr_in *)sa)->sin_addr, t, 64);
                        if (o.first.empty()) o.first = t;
                    } else if (sa->sa_family == AF_INET6) {
                        inet_ntop(AF_INET6, &((sockaddr_in6 *)sa)->sin6_addr, t, 64);
                        if (o.second.empty() || o.second.compare(0, 4, "fe80") == 0) o.second = t;
                    }
                }
    }
    PMIB_IF_TABLE2 it = nullptr;
    if (GetIfTable2(&it) == NO_ERROR && it) {
        for (ULONG i = 0; i < it->NumEntries; i++) {
            auto &r = it->Table[i];
            if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface ||
                r.OperStatus != IfOperStatusUp)
                continue;
            NetP n;
            n.luid = r.InterfaceLuid.Value;
            n.alias = U8(r.Alias);
            n.desc = U8(r.Description);
            n.speed = r.ReceiveLinkSpeed == ~0ull ? 0 : r.ReceiveLinkSpeed;
            n.wifi = r.Type == IF_TYPE_IEEE80211;
            n.inTot = r.InOctets;
            n.outTot = r.OutOctets;
            for (ULONG k = 0; k < r.PhysicalAddressLength && k < 8; k++) {
                char h[4];
                snprintf(h, 4, k ? ":%02X" : "%02X", r.PhysicalAddress[k]);
                n.mac += h;
            }
            auto a = ips.find(n.luid);
            if (a != ips.end()) {
                n.ip4 = a->second.first;
                n.ip6 = a->second.second;
            }
            auto q = ifPrev.find(n.luid);
            if (q != ifPrev.end()) {
                n.down = r.InOctets > q->second.first ? (r.InOctets - q->second.first) / dt : 0;
                n.up = r.OutOctets > q->second.second ? (r.OutOctets - q->second.second) / dt : 0;
            }
            ifPrev[n.luid] = {r.InOctets, r.OutOctets};
            p.nets.push_back(n);
        }
        FreeMibTable(it);
    }
    map<string, double> en;
    for (auto &e : eng) {
        size_t k = e.first.find(L"engtype_");
        string n = k == wstring::npos ? "autre" : U8(e.first.substr(k + 8));
        auto &v = en[n];
        v = max(v, min(100.0, e.second));
    }
    for (auto &e : en)
        p.eng.push_back(e);
    sort(p.eng.begin(), p.eng.end(), [](auto &a, auto &b) { return a.second > b.second; });
    p.vshared = (uint64_t)sharedUsed;
    p.vsharedMax = gpuShared;
    if (s.gpuOk) gpuSensors(p);
}
static void run() {
    CoInitializeEx(0, COINIT_APARTMENTTHREADED);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    auto nt = (NtQSI)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQuerySystemInformation");
    gpuInit();
    bool net = IsElevated() && netStart();
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int ncpu = max(1, (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS));
    wchar_t wd[MAX_PATH];
    GetWindowsDirectoryW(wd, MAX_PATH);
    string winDir = low(U8(wd)) + "\\";
    LARGE_INTEGER fq, last, now;
    QueryPerformanceFrequency(&fq);
    QueryPerformanceCounter(&last);
    uint64_t ifIn = 0, ifOut = 0;
    bool ifFirst = true;
    vector<uint8_t> buf(1 << 20);
    bool firstLoop = true;
    for (;;) {
        if (!paused || firstLoop) {
            auto s = make_shared<Snap>();
            s->netOk = net;
            if (net && fpsWant != fpsOn) {
                fpsOn = fpsWant;
                for (auto *g : {&KDXGI, &KD3D9})
                    EnableTraceEx2(hSess, g, fpsOn ? EVENT_CONTROL_CODE_ENABLE_PROVIDER : EVENT_CONTROL_CODE_DISABLE_PROVIDER,
                                   TRACE_LEVEL_INFORMATION, 0x2, 0, 0, nullptr);
            }
            netFlush();
            if (q) PdhCollectQueryData(q);
            ULONG need = 0;
            LONG st;
            while ((st = nt(5, buf.data(), (ULONG)buf.size(), &need)) == (LONG)0xC0000004)
                buf.resize(max<size_t>(need, buf.size()) + (256 << 10));
            QueryPerformanceCounter(&now);
            double dt = max(0.05, double(now.QuadPart - last.QuadPart) / fq.QuadPart);
            last = now;
            unordered_map<DWORD, NetAcc> na;
            unordered_map<DWORD, int> fa;
            {
                lock_guard<mutex> l(netMx);
                na.swap(netAcc);
                fa.swap(fpsAcc);
            }
            struct G {
                double d = 0, sh = 0;
                map<wstring, double> e;
            };
            unordered_map<DWORD, G> g;
            bool okD = each(cDed, [&](const wstring &n, double v) {
                if (mainGpu(n)) g[pidOf(n)].d += v;
            });
            each(cSha, [&](const wstring &n, double v) {
                if (mainGpu(n)) g[pidOf(n)].sh += v;
            });
            map<wstring, double> tot;
            each(cEng, [&](const wstring &n, double v) {
                if (!mainGpu(n)) return;
                size_t k = n.find(L"_eng_");
                wstring e = k == wstring::npos ? L"" : n.substr(k);
                g[pidOf(n)].e[e] += v;
                tot[e] += v;
            });
            for (auto &t : tot)
                s->gpu = max(s->gpu, min(100.0, t.second));
            double aD = 0, aS = 0;
            each(cAdD, [&](const wstring &n, double v) {
                if (mainGpu(n)) aD += v;
            });
            each(cAdS, [&](const wstring &n, double v) {
                if (mainGpu(n)) aS += v;
            });
            s->gpuOk = okD && gpuTotal;
            s->gpuName = gpuName;
            s->integrated = integrated;
            s->vramTotal = gpuTotal;
            s->vramUsed = (uint64_t)(aD + (integrated ? aS : 0));
            if (GetTickCount64() - svcAt > 15000 || !svcAt) {
                readServices();
                svcAt = GetTickCount64();
            }
            unordered_set<DWORD> alive;
            unordered_map<DWORD, WinInf> wins;
            EnumWindows(enumWin, (LPARAM)&wins);
            if (st >= 0)
                for (uint8_t *p = buf.data();;) {
                    auto *i = (SPI *)p;
                    DWORD pid = (DWORD)(ULONG_PTR)i->Pid;
                    if (pid) {
                        alive.insert(pid);
                        auto &k = known[pid];
                        uint64_t ct = i->Create.QuadPart;
                        if (k.first || k.ctime != ct) {
                            k = Known();
                            k.ctime = ct;
                            k.first = false;
                            k.cpuT = i->User.QuadPart + i->Kernel.QuadPart;
                            k.rT = i->RBytes.QuadPart;
                            k.wT = i->WBytes.QuadPart;
                            if (!firstLoop) k.cpuT = k.rT = k.wT = 0;
                            k.name = i->Name.Buffer ? U8(wstring(i->Name.Buffer, i->Name.Length / 2)) : "?";
                            if (HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
                                wchar_t w[2048];
                                DWORD n = 2048;
                                if (QueryFullProcessImageNameW(h, 0, w, &n)) k.path = U8(wstring(w, n));
                                CloseHandle(h);
                            }
                            string ln = low(k.name);
                            for (auto c : CRIT)
                                if (ln == c) k.critical = true;
                            k.windows = k.path.empty() || low(k.path).compare(0, winDir.size(), winDir) == 0;
                            if (!k.windows) k.critical = false; // a fake svchost.exe must not be protected
                            if (!k.path.empty()) {
                                string lp = low(k.path);
                                auto f = fileCache.find(lp);
                                if (f == fileCache.end()) f = fileCache.emplace(lp, fileInfo(W16(k.path))).first;
                                k.desc = f->second.desc;
                                k.company = f->second.company;
                            }
                        }
                        if (!k.path.empty() && iconDone.insert(low(k.path)).second) {
                            if (auto ic = iconOf(W16(k.path))) s->icons.push_back({low(k.path), ic});
                        }
                        Proc o;
                        o.pid = pid;
                        o.ctime = ct;
                        o.name = k.name;
                        o.path = k.path;
                        o.desc = k.desc;
                        o.company = k.company;
                        o.critical = k.critical;
                        o.windows = k.windows;
                        uint64_t t = i->User.QuadPart + i->Kernel.QuadPart;
                        o.cpuSec = t > k.cpuT ? (t - k.cpuT) / 1e7 : 0;
                        o.ppid = (DWORD)(ULONG_PTR)i->Parent;
                        {
                            uint64_t rb = i->RBytes.QuadPart, wb = i->WBytes.QuadPart;
                            o.rd = rb > k.rT ? (rb - k.rT) / dt : 0;
                            o.wr = wb > k.wT ? (wb - k.wT) / dt : 0;
                            o.rdTot = rb;
                            o.wrTot = wb;
                            k.rT = rb;
                            k.wT = wb;
                        }
                        {
                            auto *th = (STI *)(i + 1);
                            bool sp = i->Threads > 0;
                            for (ULONG z = 0; z < i->Threads && (uint8_t *)(th + z + 1) <= buf.data() + buf.size(); z++)
                                if (th[z].State != 5 || th[z].Reason != 5) {
                                    sp = false;
                                    break;
                                }
                            o.susp = sp;
                        }
                        {
                            auto w = wins.find(pid);
                            if (w != wins.end()) {
                                o.win = true;
                                o.title = w->second.title;
                                o.hung = w->second.hung;
                            }
                        }
                        o.cpu = t > k.cpuT ? min(100.0, (t - k.cpuT) / 1e7 / dt / ncpu * 100) : 0;
                        k.cpuT = t;
                        o.ws = i->Ws;
                        o.ram = i->WsPriv.QuadPart ? i->WsPriv.QuadPart : i->Ws;
                        o.commit = i->Pagefile;
                        o.threads = i->Threads;
                        o.handles = i->Handles;
                        o.session = i->Session;
                        auto a = na.find(pid);
                        double d = 0, u = 0;
                        if (a != na.end()) {
                            k.dTot += a->second.d;
                            k.uTot += a->second.u;
                            d = a->second.d / dt;
                            u = a->second.u / dt;
                        }
                        o.down = (d + k.pd) / 2;
                        o.up = (u + k.pu) / 2;
                        k.pd = d;
                        k.pu = u;
                        o.downTot = k.dTot;
                        o.upTot = k.uTot;
                        {
                            auto f = fa.find(pid);
                            if (f != fa.end()) o.fps = f->second / dt;
                        }
                        auto gi = g.find(pid);
                        if (gi != g.end()) {
                            o.vram = (uint64_t)(gi->second.d + (integrated ? gi->second.sh : 0));
                            o.vshared = (uint64_t)gi->second.sh;
                            for (auto &e : gi->second.e)
                                o.gpu = max(o.gpu, min(100.0, e.second));
                        }
                        auto sv = services.find(pid);
                        if (sv != services.end()) o.services = sv->second;
                        s->cpu += o.cpu;
                        s->procs.push_back(move(o));
                    }
                    if (!i->Next) break;
                    p += i->Next;
                }
            for (auto it = known.begin(); it != known.end();)
                it = alive.count(it->first) ? next(it) : known.erase(it);
            s->cpu = min(100.0, s->cpu);
            s->dt = dt;
            perfTick(*s, nt, dt, tot, aS);
            MEMORYSTATUSEX m{sizeof m};
            GlobalMemoryStatusEx(&m);
            s->ramTotal = m.ullTotalPhys;
            s->ramUsed = m.ullTotalPhys - m.ullAvailPhys;
            PMIB_IF_TABLE2 it = nullptr;
            if (GetIfTable2(&it) == NO_ERROR && it) {
                uint64_t in = 0, out = 0;
                for (ULONG i = 0; i < it->NumEntries; i++) {
                    auto &r = it->Table[i];
                    if (r.InterfaceAndOperStatusFlags.HardwareInterface && !r.InterfaceAndOperStatusFlags.FilterInterface &&
                        r.OperStatus == IfOperStatusUp) {
                        in += r.InOctets;
                        out += r.OutOctets;
                    }
                }
                FreeMibTable(it);
                if (!ifFirst) {
                    s->down = in >= ifIn ? (in - ifIn) / dt : 0;
                    s->up = out >= ifOut ? (out - ifOut) / dt : 0;
                }
                ifIn = in;
                ifOut = out;
                ifFirst = false;
            }
            conns(*s);
            {
                lock_guard<mutex> l(mx);
                if (pend)
                    for (auto &x : pend->icons)
                        s->icons.push_back(x);
                pend = s;
            }
            SetEvent(evOut);
        }
        DWORD w = firstLoop ? 400 : (DWORD)ival;
        firstLoop = false;
        if (WaitForSingleObject(evStop, w) == WAIT_OBJECT_0) break;
    }
    netStop();
    if (q) PdhCloseQuery(q);
    CoUninitialize();
}
void SysStart(HANDLE e) {
    evOut = e;
    evStop = CreateEventW(0, TRUE, FALSE, 0);
    thr = thread(run);
}
void SysStop() {
    SetEvent(evStop);
    if (thr.joinable()) thr.join();
}
bool KillProc(DWORD pid, uint64_t ct, string &err) {
    HANDLE h = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) {
        DWORD e = GetLastError();
        if (e == ERROR_INVALID_PARAMETER) return true;
        err = e == ERROR_ACCESS_DENIED ? "accès refusé" : "erreur " + to_string(e);
        return false;
    }
    FILETIME c, x, k, u;
    if (GetProcessTimes(h, &c, &x, &k, &u) && ((uint64_t)c.dwHighDateTime << 32 | c.dwLowDateTime) != ct) {
        CloseHandle(h);
        return true;
    } // already closed, PID reused
    bool ok = TerminateProcess(h, 1);
    if (!ok) err = "erreur " + to_string(GetLastError());
    CloseHandle(h);
    return ok;
}
