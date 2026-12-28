// Install, uninstall, taskbar pinning and Task Manager replacement
#include "sys.h"
#include "setup.h"
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
#include <propvarutil.h>
#include <propkey.h>
#include <roapi.h>
#include <winstring.h>
using namespace std;
static const wchar_t *AUMID = L"Vigie.GestionnaireDesTaches",
                     *IFEO = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Image File Execution Options\\taskmgr.exe",
                     *UNI = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vigie", *OWN = L"SOFTWARE\\Vigie";
static wstring known(REFKNOWNFOLDERID f) {
    PWSTR p = 0;
    wstring r;
    if (SUCCEEDED(SHGetKnownFolderPath(f, KF_FLAG_DONT_VERIFY, 0, &p)) && p) r = p;
    CoTaskMemFree(p);
    return r;
}
static wstring self() {
    wchar_t p[1024];
    DWORD n = GetModuleFileNameW(0, p, 1024);
    return wstring(p, n < 1024 ? n : 0);
}
wstring InstDir() {
    auto p = known(FOLDERID_ProgramFiles);
    return p.empty() ? L"" : p + L"\\Vigie";
}
wstring InstExe() {
    auto d = InstDir();
    return d.empty() ? L"" : d + L"\\Vigie.exe";
}
static bool exists(const wstring &p) { return !p.empty() && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool IsInstalled() { return exists(InstExe()); }
bool IsInstCopy() {
    auto a = self(), b = InstExe();
    if (a.empty() || b.empty()) return false;
    if (!_wcsicmp(a.c_str(), b.c_str())) return true;
    wchar_t l[1024];
    return GetLongPathNameW(a.c_str(), l, 1024) && !_wcsicmp(l, b.c_str());
}
void AppId() { SetCurrentProcessExplicitAppUserModelID(AUMID); }
static wstring startLnk() {
    auto p = known(FOLDERID_CommonPrograms);
    return p.empty() ? L"" : p + L"\\Vigie.lnk";
}
static wstring deskLnk() {
    auto p = known(FOLDERID_PublicDesktop);
    return p.empty() ? L"" : p + L"\\Vigie.lnk";
}
bool HasDesk() { return exists(deskLnk()); }
// ---------- shortcuts ----------
static bool mkLnk(const wstring &lnk) {
    if (lnk.empty()) return false;
    IShellLinkW *s = 0;
    bool ok = false;
    auto e = InstExe(), d = InstDir();
    if (FAILED(CoCreateInstance(CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s)))) return false;
    s->SetPath(e.c_str());
    s->SetWorkingDirectory(d.c_str());
    s->SetIconLocation(e.c_str(), 0);
    s->SetDescription(L"Vigie");
    IPropertyStore *ps = 0;
    if (SUCCEEDED(s->QueryInterface(IID_PPV_ARGS(&ps)))) {
        PROPVARIANT v;
        if (SUCCEEDED(InitPropVariantFromString(AUMID, &v))) {
            if (SUCCEEDED(ps->SetValue(PKEY_AppUserModel_ID, v))) ps->Commit();
            PropVariantClear(&v);
        }
        ps->Release();
    }
    IPersistFile *f = 0;
    if (SUCCEEDED(s->QueryInterface(IID_PPV_ARGS(&f)))) {
        ok = SUCCEEDED(f->Save(lnk.c_str(), TRUE));
        f->Release();
    }
    s->Release();
    if (ok) SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, lnk.c_str(), 0);
    return ok;
}
static wstring target(const wstring &lnk) {
    IShellLinkW *s = 0;
    wstring r;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&s)))) return r;
    IPersistFile *f = 0;
    if (SUCCEEDED(s->QueryInterface(IID_PPV_ARGS(&f)))) {
        wchar_t p[1024] = L"";
        if (SUCCEEDED(f->Load(lnk.c_str(), STGM_READ)) && s->GetPath(p, 1024, 0, 0) == S_OK) r = p;
        f->Release();
    }
    s->Release();
    return r;
}
static wstring pinned() {
    auto d = known(FOLDERID_RoamingAppData);
    if (d.empty()) return L"";
    d += L"\\Microsoft\\Internet Explorer\\Quick Launch\\User Pinned\\TaskBar\\";
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((d + L"*.lnk").c_str(), &f);
    wstring r, e = InstExe();
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        if (!_wcsicmp(target(d + f.cFileName).c_str(), e.c_str())) {
            r = d + f.cFileName;
            break;
        }
    } while (FindNextFileW(h, &f));
    FindClose(h);
    return r;
}
bool IsPinned() { return !pinned().empty(); }
// ---------- registry ----------
static bool setS(const wchar_t *k, const wchar_t *n, const wstring &v) {
    HKEY h;
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, k, 0, 0, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, 0, &h, 0)) return false;
    bool ok = !RegSetValueExW(h, n, 0, REG_SZ, (const BYTE *)v.c_str(), (DWORD)(v.size() + 1) * 2);
    RegCloseKey(h);
    return ok;
}
static void setD(const wchar_t *k, const wchar_t *n, DWORD v) {
    HKEY h;
    if (!RegCreateKeyExW(HKEY_LOCAL_MACHINE, k, 0, 0, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, 0, &h, 0)) {
        RegSetValueExW(h, n, 0, REG_DWORD, (BYTE *)&v, 4);
        RegCloseKey(h);
    }
}
static wstring getS(const wchar_t *k, const wchar_t *n) {
    wchar_t b[2048];
    DWORD s = sizeof b;
    return RegGetValueW(HKEY_LOCAL_MACHINE, k, n, RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, 0, b, &s) ? L"" : b;
}
static bool delV(const wchar_t *k, const wchar_t *n) {
    HKEY h;
    LONG r = RegOpenKeyExW(HKEY_LOCAL_MACHINE, k, 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &h);
    if (r == ERROR_FILE_NOT_FOUND) return true;
    if (r) return false;
    r = RegDeleteValueW(h, n);
    RegCloseKey(h);
    return !r || r == ERROR_FILE_NOT_FOUND;
}
static void delIfEmpty(const wchar_t *k) {
    HKEY h;
    DWORD a = 1, b = 1;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, k, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &h)) return;
    LONG r = RegQueryInfoKeyW(h, 0, 0, 0, &a, 0, 0, &b, 0, 0, 0, 0);
    RegCloseKey(h);
    if (!r && !a && !b) RegDeleteKeyExW(HKEY_LOCAL_MACHINE, k, KEY_WOW64_64KEY, 0);
}
// ---------- in place of Task Manager ----------
static wstring dbg() { return L"\"" + InstExe() + L"\""; }
bool IsReplacing() {
    auto v = getS(IFEO, L"Debugger");
    return !v.empty() && !_wcsicmp(v.c_str(), dbg().c_str());
}
bool SetReplacing(bool on) {
    auto v = getS(IFEO, L"Debugger");
    bool ours = IsReplacing();
    if (on) {
        if (ours) return true;
        if (!IsInstalled()) return false;
        if (!v.empty() && !setS(OWN, L"AncienDebugger", v)) return false;
        return setS(IFEO, L"Debugger", dbg());
    }
    if (!ours) return true;
    auto old = getS(OWN, L"AncienDebugger");
    wstring f = old;
    if (!f.empty()) {
        if (f[0] == L'"') {
            f = f.substr(1);
            f = f.substr(0, f.find(L'"'));
        }
        if (!exists(f)) old.clear();
    } // the previous replacement may have been deleted since
    bool ok = old.empty() ? delV(IFEO, L"Debugger") : setS(IFEO, L"Debugger", old);
    if (ok) {
        delV(OWN, L"AncienDebugger");
        delIfEmpty(OWN);
        delIfEmpty(IFEO);
    }
    return ok;
}
bool RealTaskmgr() {
    if (!IsReplacing() && getS(IFEO, L"Debugger").empty())
        return (INT_PTR)ShellExecuteW(0, L"open", L"taskmgr.exe", 0, 0, SW_SHOWNORMAL) > 32;
    if (!IsElevated()) return RunSelf(L"--vrai-gestionnaire", true, false) != -1;
    wchar_t s[MAX_PATH];
    if (!GetSystemDirectoryW(s, MAX_PATH)) return false;
    wstring e = wstring(s) + L"\\taskmgr.exe", c = L"\"" + e + L"\"";
    STARTUPINFOW si{sizeof si};
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_SHOWNORMAL;
    PROCESS_INFORMATION pi{};
    SetEnvironmentVariableW(L"_NO_DEBUG_HEAP", L"1"); // a program started under a debugger is not redirected
    if (!CreateProcessW(e.c_str(), &c[0], 0, 0, FALSE, DEBUG_ONLY_THIS_PROCESS, 0, s, &si, &pi)) return false;
    DebugSetProcessKillOnExit(FALSE);
    DebugActiveProcessStop(pi.dwProcessId);
    AllowSetForegroundWindow(pi.dwProcessId);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
// ---------- helper processes ----------
int RunSelf(const wstring &args, bool admin, bool wait) {
    auto p = self();
    SHELLEXECUTEINFOW e{sizeof e};
    e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    {
        HWND f = GetForegroundWindow();
        DWORD q = 0;
        GetWindowThreadProcessId(f, &q);
        if (q == GetCurrentProcessId()) e.hwnd = f;
    }
    e.lpVerb = admin && !IsElevated() ? L"runas" : nullptr;
    e.lpFile = p.c_str();
    e.lpParameters = args.c_str();
    e.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&e)) return GetLastError() == ERROR_CANCELLED ? W_REFUSED : -1;
    int r = 0;
    if (e.hProcess) {
        if (wait) {
            DWORD c = 1;
            if (WaitForSingleObject(e.hProcess, 60000) == WAIT_OBJECT_0) GetExitCodeProcess(e.hProcess, &c);
            r = (int)c;
        }
        CloseHandle(e.hProcess);
    }
    return r;
}
static bool closeVigie() {
    HWND w = FindWindowW(L"VigieWnd", 0);
    if (!w) return true;
    DWORD p = 0;
    GetWindowThreadProcessId(w, &p);
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, p);
    bool ok = false; // wait for the process to end: it saves its settings last
    for (int i = 0; i < 4 && !ok; i++) {
        PostMessageW(w, WM_CLOSE, 0, 0);
        if (h)
            ok = WaitForSingleObject(h, 3000) == WAIT_OBJECT_0;
        else {
            Sleep(3000);
            ok = !IsWindow(w);
        }
    }
    if (h) CloseHandle(h);
    return ok;
}
static bool writable(const wstring &p) {
    if (!exists(p)) return true;
    for (int i = 0; i < 50; i++) {
        HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            return true;
        }
        Sleep(100);
    }
    return false;
}
static bool copyExe(const wstring &to) {
    HANDLE a = CreateFileW(self().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (a == INVALID_HANDLE_VALUE) return false;
    auto tmp = to + L".new";
    HANDLE b = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    bool ok = b != INVALID_HANDLE_VALUE;
    if (ok) {
        vector<char> z(1 << 20);
        DWORD n = 0, m = 0;
        for (;;) {
            if (!ReadFile(a, z.data(), (DWORD)z.size(), &n, 0)) {
                ok = false;
                break;
            }
            if (!n) break;
            if (!WriteFile(b, z.data(), n, &m, 0) || m != n) {
                ok = false;
                break;
            }
        }
        CloseHandle(b);
    }
    CloseHandle(a);
    if (ok) ok = MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}
int DoInstall(bool desk, bool repl) {
    auto d = InstDir(), e = InstExe();
    if (d.empty() || !IsElevated()) return W_FAIL;
    if (!closeVigie() || !writable(e)) return W_BUSY;
    if (!CreateDirectoryW(d.c_str(), 0) && GetLastError() != ERROR_ALREADY_EXISTS) return W_FAIL;
    if (!copyExe(e)) return W_FAIL;
    bool ok = mkLnk(startLnk());
    if (desk)
        ok &= mkLnk(deskLnk());
    else if (HasDesk() && !_wcsicmp(target(deskLnk()).c_str(), e.c_str()))
        DeleteFileW(deskLnk().c_str());
    setS(UNI, L"DisplayName", L"Vigie");
    setS(UNI, L"DisplayVersion", L"1.0");
    setS(UNI, L"Publisher", L"Quantic Crafting");
    setS(UNI, L"DisplayIcon", e + L",0");
    setS(UNI, L"InstallLocation", d);
    setS(UNI, L"UninstallString", L"\"" + e + L"\" --desinstaller");
    setD(UNI, L"NoModify", 1);
    setD(UNI, L"NoRepair", 1);
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (GetFileAttributesExW(e.c_str(), GetFileExInfoStandard, &a)) setD(UNI, L"EstimatedSize", a.nFileSizeLow / 1024);
    SHChangeNotify(SHCNE_ASSOCCHANGED, 0, 0, 0);
    if (!SetReplacing(repl)) return W_REPL;
    return ok ? 0 : W_LNK;
}
int DoUninstall() {
    auto d = InstDir(), e = InstExe();
    if (d.empty() || !IsElevated()) return W_FAIL;
    if (!closeVigie()) return W_BUSY;
    if (!SetReplacing(false)) return W_REPL;
    BoostRecover(); // remove the taskmgr redirection first: without Vigie it would lead nowhere
    for (auto l : {startLnk(), deskLnk()})
        if (exists(l) && !_wcsicmp(target(l).c_str(), e.c_str())) {
            DeleteFileW(l.c_str());
            SHChangeNotify(SHCNE_DELETE, SHCNF_PATHW | SHCNF_FLUSHNOWAIT, l.c_str(), 0);
        }
    if (exists(e) && !DeleteFileW(e.c_str())) {
        wchar_t w[MAX_PATH];
        GetWindowsDirectoryW(w, MAX_PATH);
        wstring t = wstring(w) + L"\\Temp\\Vigie-" + to_wstring(GetTickCount64()) + L".tmp";
        if (MoveFileExW(e.c_str(), t.c_str(), 0))
            MoveFileExW(t.c_str(), 0, MOVEFILE_DELAY_UNTIL_REBOOT);
        else {
            MoveFileExW(e.c_str(), 0, MOVEFILE_DELAY_UNTIL_REBOOT);
            MoveFileExW(d.c_str(), 0, MOVEFILE_DELAY_UNTIL_REBOOT);
        }
    }
    RemoveDirectoryW(d.c_str());
    RegDeleteKeyExW(HKEY_LOCAL_MACHINE, UNI, KEY_WOW64_64KEY, 0);
    delIfEmpty(OWN);
    return 0;
}
void WipeSettings() {
    auto d = AppDir();
    if (d.empty()) return;
    for (auto f : {L"reglages.txt", L"choix.txt", L"historique.txt", L"fpsmax.txt"})
        DeleteFileW((d + L"\\" + f).c_str());
    auto l = d + L"\\langues";
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((l + L"\\*.txt").c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) {
        do
            DeleteFileW((l + L"\\" + f.cFileName).c_str());
        while (FindNextFileW(h, &f));
        FindClose(h);
    }
    RemoveDirectoryW(l.c_str());
    RemoveDirectoryW(d.c_str());
}
// ---------- pinning ----------
struct IPin3Vtbl {
    HRESULT(STDMETHODCALLTYPE *QI)(void *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(void *);
    ULONG(STDMETHODCALLTYPE *Release)(void *);
    void *x[13];
    HRESULT(STDMETHODCALLTYPE *Modify)(void *, PCIDLIST_ABSOLUTE, PCIDLIST_ABSOLUTE, int);
};
int PinOld(bool on) { // Windows 10, and 11 before 2026: same method as Firefox, in a separate process because it is undocumented
    auto l = on ? startLnk() : pinned();
    if (!exists(l)) return 1;
    const GUID c = {0x90AA3A4E, 0x1CBA, 0x4233, {0xB8, 0xBB, 0x53, 0x57, 0x73, 0xD4, 0x84, 0x49}},
               i = {0x0DD79AE2, 0xD156, 0x45D4, {0x9E, 0xEB, 0x3B, 0x54, 0x97, 0x69, 0xE9, 0x40}};
    struct O {
        IPin3Vtbl *v;
    } *o = 0;
    if (FAILED(CoCreateInstance(c, 0, CLSCTX_INPROC_SERVER, i, (void **)&o)) || !o) return 2;
    PIDLIST_ABSOLUTE p = ILCreateFromPathW(l.c_str());
    HRESULT h = E_FAIL;
    if (p) {
        h = o->v->Modify(o, on ? 0 : p, on ? p : 0, INT_MAX);
        ILFree(p);
    }
    o->v->Release(o);
    return SUCCEEDED(h) ? 0 : 3;
}
template <class T> static T vt(void *o, int n) { return (T)(*(void ***)o)[n]; }
typedef HRESULT(STDMETHODCALLTYPE *FB)(void *, unsigned char *);
typedef HRESULT(STDMETHODCALLTYPE *FP)(void *, void **);
typedef HRESULT(STDMETHODCALLTYPE *FI)(void *, int *);
static void rel(void *&o) {
    if (o) ((IUnknown *)o)->Release();
    o = 0;
}
static void *mgr = 0, *op = 0;
static int st = PIN_IDLE, phase = 0;
static ULONGLONG t0 = 0;
static HANDLE child = 0;
static void *manager() { // null if this Windows cannot do it for a desktop app
    HKEY k;
    DWORD v = 0, s = 4;
    if (!RegOpenKeyExW(
            HKEY_LOCAL_MACHINE,
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\AppModel\\LimitedAccessFeatures\\com.microsoft.windows.taskbar.pin",
            0, KEY_READ | KEY_WOW64_64KEY, &k)) {
        LONG r = RegQueryValueExW(k, L"4096B239A7295B635C090E647E867B5707DA6AB6CB78340B01FE4E0C8F4953D4", 0, 0, (BYTE *)&v, &s);
        RegCloseKey(k);
        if (!r && v) return 0;
    }
    HMODULE m = LoadLibraryExW(L"combase.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return 0;
    auto gf = (HRESULT(WINAPI *)(HSTRING, REFIID, void **))(void *)GetProcAddress(m, "RoGetActivationFactory");
    auto cs = (HRESULT(WINAPI *)(PCWSTR, UINT32, HSTRING *))(void *)GetProcAddress(m, "WindowsCreateString");
    auto ds = (HRESULT(WINAPI *)(HSTRING))(void *)GetProcAddress(m, "WindowsDeleteString");
    if (!gf || !cs || !ds) return 0;
    const GUID S = {0xdb32ab74, 0xde52, 0x4fe6, {0xb7, 0xb6, 0x95, 0xff, 0x9f, 0x83, 0x95, 0xdf}},
               D = {0xcdfefd63, 0xe879, 0x4134, {0xb9, 0xa7, 0x82, 0x83, 0xf0, 0x5f, 0x94, 0x80}};
    HSTRING n = 0;
    const wchar_t *N = L"Windows.UI.Shell.TaskbarManager";
    if (FAILED(cs(N, (UINT32)wcslen(N), &n))) return 0;
    void *f = 0, *d = 0, *r = 0;
    if (SUCCEEDED(gf(n, D, &d)) && d) {
        rel(d);
        if (SUCCEEDED(gf(n, S, &f)) && f) {
            if (FAILED(vt<FP>(f, 6)(f, &r))) r = 0;
            rel(f);
        }
    }
    ds(n);
    return r;
}
static int opState() {
    void *i = 0;
    const GUID A = {0x36, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
    int s = 3;
    if (FAILED(((IUnknown *)op)->QueryInterface(A, &i)) || !i) return 3;
    if (FAILED(vt<FI>(i, 7)(i, &s))) s = 3;
    rel(i);
    return s;
}
static bool inStart() {
    IShellItem *i = 0;
    bool ok = SUCCEEDED(SHCreateItemFromParsingName((wstring(L"shell:AppsFolder\\") + AUMID).c_str(), 0, IID_PPV_ARGS(&i)));
    if (i) i->Release();
    return ok;
}
static void old_() {
    rel(op);
    rel(mgr);
    auto p = self();
    SHELLEXECUTEINFOW e{sizeof e};
    e.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    e.lpFile = p.c_str();
    e.lpParameters = L"--epingler";
    t0 = GetTickCount64();
    if (ShellExecuteExW(&e) && e.hProcess) {
        child = e.hProcess;
        phase = 4;
    } else
        st = PIN_NO;
}
void PinStart() {
    if (st == PIN_WAIT) return;
    if (IsPinned()) {
        st = PIN_OK;
        return;
    }
    st = PIN_WAIT;
    phase = 1;
    t0 = GetTickCount64();
}
int PinTick() {
    if (st != PIN_WAIT) return st;
    auto now = GetTickCount64();
    unsigned char b = 0;
    if (phase == 1) {
        if (!inStart() && now - t0 < 15000) return st;
        mgr = manager();
        if (!mgr || FAILED(vt<FB>(mgr, 6)(mgr, &b)) || !b) {
            old_();
            return st;
        }
        b = 0;
        if (FAILED(vt<FB>(mgr, 7)(mgr, &b)) || !b) {
            rel(mgr);
            return st = PIN_NO;
        } // pinning blocked by the PC's administrator
        if (FAILED(vt<FP>(mgr, 8)(mgr, &op)) || !op) {
            old_();
            return st;
        }
        phase = 2;
        t0 = now;
    } else if (phase == 2 || phase == 3) {
        int s = opState();
        if (s == 0) {
            if (now - t0 > (phase == 2 ? 10000u : 120000u)) {
                rel(op);
                rel(mgr);
                st = PIN_NO;
            }
            return st;
        }
        bool ok = s == 1 && SUCCEEDED(vt<FB>(op, 8)(op, &b));
        rel(op);
        if (!ok) {
            rel(mgr);
            return st = PIN_NO;
        }
        if (b) {
            rel(mgr);
            return st = PIN_OK;
        }
        if (phase == 3) {
            rel(mgr);
            return st = PIN_NO;
        }
        if (FAILED(vt<FP>(mgr, 10)(mgr, &op)) || !op) {
            rel(op);
            rel(mgr);
            return st = PIN_NO;
        }
        phase = 3;
        t0 = now;
    } // Windows asks the user itself; a refusal is respected
    else if (phase == 4) {
        if (WaitForSingleObject(child, 0) != WAIT_OBJECT_0 && now - t0 < 15000) return st;
        CloseHandle(child);
        child = 0;
        phase = 5;
        t0 = now;
    } else if (phase == 5) {
        if (IsPinned())
            st = PIN_OK;
        else if (now - t0 > 2500)
            st = PIN_NO;
    }
    return st;
}
