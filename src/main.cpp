#include "sys.h"
#include "setup.h"
#include <d3d11.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <atomic>
#include <commdlg.h>
#include <map>
#include <unordered_map>
#include <set>
#include <cmath>
#include <algorithm>
#include <functional>
#include "imgui/imgui.h"
#include "imgui/imgui_internal.h"
#include "imgui/backends/imgui_impl_win32.h"
#include "imgui/backends/imgui_impl_dx11.h"
using namespace std;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
typedef ImVec2 V;
// ---------- theme ----------
#define C(r, g, b) IM_COL32(r, g, b, 255)
static ImU32 A(ImU32 c, float a) { return (c & 0xffffff) | (ImU32)(((c >> 24) * a)) << 24; }
// ---------- state ----------
static HWND hw;
static float dpi = 1;
static ImFont *fB, *fS, *fM, *fH, *fL, *fT;
static ID3D11Device *dev;
static ID3D11DeviceContext *ctx;
static IDXGISwapChain *sc;
static ID3D11RenderTargetView *rtv;
static bool lost = false, inFrame = false, ready = false;
static int frames = 30;
static float S(float x) { return floorf(x * dpi + .5f); }
#include "theme.h"
#include "i18n.h"
enum Key { K_VRAM, K_RAM, K_NET, K_DOWN, K_UP, K_GPU, K_CPU, K_NAME, K_DISK, K_THR, K_HND };
static int colMask = 0x7F, filt = 0;
static bool topmost = false;
static int sortK = K_VRAM;
static bool sortDesc = true, grouped = true, paused = false, elevated = false, forceSort = true, frozen = false;
static int rate = 1;
static const int RMS[] = {500, 1000, 2000, 5000};
static const char *RNM[] = {"0,5 s", "1 s", "2 s", "5 s"};
static char qtext[128];
static string selKey;
static bool panelOpen = true;
static string toast;
static double toastT = -10;
static bool toastErr = false;
static shared_ptr<Snap> snap;
struct Hist {
    static const int N = 90;
    float v[4][N] = {};
    int n = 0, p = 0;
    uint64_t seen = 0;
    void add(float a, float b, float c, float d) {
        float x[] = {a, b, c, d};
        for (int i = 0; i < 4; i++)
            v[i][p] = x[i];
        p = (p + 1) % N;
        n = min(n + 1, N);
    }
    float at(int s, int i) const { return v[s][(p - n + i + 2 * N) % N]; }
};
static unordered_map<string, Hist> hist;
static Hist hSys;
static uint64_t seq = 0;
struct Row {
    string key, title, sub, path, iconKey;
    vector<int> idx;
    bool win = false, hung = false, susp = true;
    double rd = 0, wr = 0;
    uint64_t rdT = 0, wrT = 0;
    double cpu = 0, gpu = 0, down = 0, up = 0;
    uint64_t vram = 0, vsh = 0, ram = 0, ws = 0, commit = 0, dT = 0, uT = 0;
    int thr = 0, hnd = 0;
    bool critical = false, windows = false;
    double val(int k) const {
        switch (k) {
        case K_VRAM:
            return (double)vram;
        case K_RAM:
            return (double)ram;
        case K_NET:
            return down + up;
        case K_DOWN:
            return down;
        case K_UP:
            return up;
        case K_GPU:
            return gpu;
        case K_CPU:
            return cpu;
        case K_DISK:
            return rd + wr;
        case K_THR:
            return thr;
        case K_HND:
            return hnd;
        }
        return 0;
    }
};
static vector<Row> rowsG, rowsP, vis;
static vector<string> order;
struct Tex {
    ID3D11ShaderResourceView *s = nullptr, *l = nullptr;
};
static unordered_map<string, shared_ptr<IconPix>> icons;
static unordered_map<string, Tex> texs;
struct KillReq {
    string title;
    vector<pair<DWORD, uint64_t>> p;
};
static KillReq kreq;
static bool openKill = false;
static unordered_map<ImGuiID, float> anim;
static float ease(ImGuiID id, float t) {
    auto it = anim.find(id);
    if (it == anim.end()) {
        anim[id] = t;
        return t;
    }
    float &v = it->second;
    v += (t - v) * min(1.f, ImGui::GetIO().DeltaTime * 14);
    if (fabsf(t - v) < .002f) v = t;
    return v;
}
static string low(string s) {
    for (auto &c : s)
        if ((unsigned char)c < 128) c = (char)tolower(c);
    return s;
}
static string fr(const char *f, double v) {
    char b[64];
    snprintf(b, 64, f, v);
    for (char *p = b; *p; p++)
        if (*p == '.') *p = gDec;
    return b;
}
static string bytes(double v) {
    if (v < 1) return "0";
    if (v < 1024 * 1024) return fr("%.0f ", max(1.0, v / 1024)) + uKo;
    v /= 1048576;
    if (v < 10) return fr("%.1f ", v) + uMo;
    if (v < 1000) return fr("%.0f ", v) + uMo;
    v /= 1024;
    return fr(v < 100 ? "%.2f " : "%.0f ", v) + gGo;
}
static string rateS(double v) { return v < 100 ? "0" : bytes(v) + "/s"; }
static string pct(double v) { return v < .05 ? "0 %" : fr(v < 10 ? "%.1f %%" : "%.0f %%", v); }
static string gb(double v) {
    v /= 1073741824.0;
    return fr(v < 100 ? "%.1f" : "%.0f", v);
}
// ---------- D3D ----------
static void mkRT() {
    ID3D11Texture2D *b = nullptr;
    if (sc && SUCCEEDED(sc->GetBuffer(0, IID_PPV_ARGS(&b)))) {
        dev->CreateRenderTargetView(b, 0, &rtv);
        b->Release();
    }
}
static void rmRT() {
    if (rtv) {
        rtv->Release();
        rtv = nullptr;
    }
}
static bool mkDev() {
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferCount = 2;
    d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    d.OutputWindow = hw;
    d.SampleDesc.Count = 1;
    d.Windowed = TRUE;
    D3D_FEATURE_LEVEL fl, ls[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    for (DXGI_SWAP_EFFECT e : {DXGI_SWAP_EFFECT_FLIP_DISCARD, DXGI_SWAP_EFFECT_DISCARD})
        for (D3D_DRIVER_TYPE t : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            d.SwapEffect = e;
            if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(0, t, 0, 0, ls, 2, D3D11_SDK_VERSION, &d, &sc, &dev, &fl, &ctx))) {
                mkRT();
                return true;
            }
        }
    return false;
}
static void clrTex() {
    for (auto &t : texs) {
        if (t.second.s) t.second.s->Release();
        if (t.second.l) t.second.l->Release();
    }
    texs.clear();
}
static void rmDev() {
    clrTex();
    rmRT();
    if (sc) sc->Release();
    if (ctx) ctx->Release();
    if (dev) dev->Release();
    sc = nullptr;
    ctx = nullptr;
    dev = nullptr;
}
static ID3D11ShaderResourceView *mkTex(const IconPix &s, int n) { // area-average downscale
    vector<uint32_t> o(n * n);
    double fx = (double)s.w / n, fy = (double)s.h / n;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            double r = 0, g = 0, b = 0, a = 0, t = 0;
            double x0 = x * fx, x1 = (x + 1) * fx, y0 = y * fy, y1 = (y + 1) * fy;
            for (int j = (int)y0; j < min((double)s.h, ceil(y1)); j++)
                for (int i = (int)x0; i < min((double)s.w, ceil(x1)); i++) {
                    double w = (min(x1, i + 1.0) - max(x0, (double)i)) * (min(y1, j + 1.0) - max(y0, (double)j));
                    if (w <= 0) continue;
                    uint32_t p = s.px[j * s.w + i];
                    double al = (p >> 24) * w;
                    r += (p & 255) * al;
                    g += ((p >> 8) & 255) * al;
                    b += ((p >> 16) & 255) * al;
                    a += al;
                    t += w;
                }
            if (a > 0)
                o[y * n + x] = (uint32_t)(a / t + .5) << 24 | (uint32_t)(b / a + .5) << 16 | (uint32_t)(g / a + .5) << 8 |
                               (uint32_t)(r / a + .5);
        }
    D3D11_TEXTURE2D_DESC d{};
    d.Width = d.Height = n;
    d.MipLevels = d.ArraySize = 1;
    d.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA sd{o.data(), (UINT)n * 4, 0};
    ID3D11Texture2D *t = nullptr;
    ID3D11ShaderResourceView *v = nullptr;
    if (SUCCEEDED(dev->CreateTexture2D(&d, &sd, &t))) {
        dev->CreateShaderResourceView(t, 0, &v);
        t->Release();
    }
    return v;
}
// ---------- fonts ----------
static ImFont *addF(int id, float px) {
    HMODULE m = GetModuleHandleW(0);
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(id), (LPCWSTR)RT_RCDATA);
    void *p = LockResource(LoadResource(m, r));
    static const ImWchar rg[] = {0x20,   0x24F,  0x370,  0x52F,  0x2010, 0x203F, 0x20AC, 0x20AC,
                                 0x2122, 0x2122, 0x2190, 0x2199, 0x2212, 0x2212, 0};
    ImFontConfig c;
    c.FontDataOwnedByAtlas = false;
    c.OversampleH = 2;
    c.OversampleV = 1;
    c.PixelSnapH = true;
    ImFont *r_ = ImGui::GetIO().Fonts->AddFontFromMemoryTTF(p, (int)SizeofResource(m, r), S(px), &c, rg);
    addExtra(S(px));
    return r_;
}
static void fonts() {
    auto &io = ImGui::GetIO();
    io.Fonts->Clear();
    fB = addF(101, 15);
    fS = addF(101, 13);
    fM = addF(102, 15);
    fH = addF(103, 19);
    fL = addF(103, 28);
    fT = addF(103, 17);
    io.FontDefault = fB;
    io.Fonts->Build();
    auto &s = ImGui::GetStyle();
    s = ImGuiStyle();
    s.WindowPadding = V(0, 0);
    s.WindowBorderSize = 0;
    s.ItemSpacing = V(0, 0);
    s.ScrollbarSize = S(10);
    s.PopupBorderSize = 1;
    skin();
}
// ---------- drawing ----------
static float tw(ImFont *f, const string &s0) {
    string s = disp(s0);
    return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, s.c_str()).x;
}
static void text(ImDrawList *d, ImFont *f, float x, float y, ImU32 c, const string &s0) {
    string s = disp(s0);
    d->AddText(f, f->FontSize, V(floorf(x), floorf(y)), c, s.c_str());
}
static void textR(ImDrawList *d, ImFont *f, float x, float y, ImU32 c, const string &s) { text(d, f, x - tw(f, s), y, c, s); }
static float twr(ImFont *f, const string &s0) {
    string s = rtl ? arabic(s0) : s0;
    noteG(s);
    return f->CalcTextSizeA(f->FontSize, FLT_MAX, 0, s.c_str()).x;
}
static string fit(ImFont *f, string s, float w) {
    s = tr(s);
    if (twr(f, s) <= w) return s;
    while (!s.empty()) {
        do
            s.pop_back();
        while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80);
        if (!s.empty() && (unsigned char)s.back() >= 0xC0) s.pop_back();
        if (twr(f, s + "…") <= w) return s + "…";
    }
    return s;
}
static void area(ImDrawList *d, const Hist &h, int s, V a, V b, float mx, ImU32 col, float fill = .28f) {
    if (h.n < 2 || mx <= 0) return;
    float dx = (b.x - a.x) / (Hist::N - 1), x0 = b.x - dx * (h.n - 1);
    static vector<V> p;
    p.clear();
    for (int i = 0; i < h.n; i++)
        p.push_back(V(x0 + i * dx, b.y - 1 - (b.y - a.y - 2) * min(1.f, h.at(s, i) / mx)));
    V uv = ImGui::GetDrawListSharedData()->TexUvWhitePixel;
    int n = (int)p.size();
    d->PrimReserve((n - 1) * 6, n * 2);
    unsigned base = d->_VtxCurrentIdx;
    for (int i = 0; i < n; i++) {
        float t = (b.y - p[i].y) / (b.y - a.y);
        d->PrimWriteVtx(p[i], uv, A(col, fill * (.25f + .75f * t)));
        d->PrimWriteVtx(V(p[i].x, b.y), uv, A(col, 0.02f));
    }
    for (int i = 0; i < n - 1; i++) {
        unsigned k = base + i * 2;
        for (unsigned j : {k, k + 1, k + 2, k + 2, k + 1, k + 3})
            d->PrimWriteIdx((ImDrawIdx)j);
    }
    d->AddPolyline(p.data(), n, col, 0, S(1.5f));
}
static bool hit(const char *id, V a, V b, bool *hov = nullptr) {
    ImGui::SetCursorScreenPos(a);
    bool c = ImGui::InvisibleButton(id, V(max(1.f, b.x - a.x), max(1.f, b.y - a.y)));
    bool h = ImGui::IsItemHovered();
    if (hov) *hov = h;
    if (h) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    return c;
}
static bool btn(const char *id, const string &t, V p, float h, ImU32 bg, ImU32 bgH, ImU32 fg, float *outW = nullptr,
                bool en = true, float w = 0) {
    if (!w) w = tw(fB, t) + S(24);
    if (outW) *outW = w;
    auto *d = ImGui::GetWindowDrawList();
    V b(p.x + w, p.y + h);
    bool ho = false, c = false;
    if (en) c = hit(id, p, b, &ho);
    if (fg == IM_COL32_WHITE) fg = on((ho ? bgH : bg) | 0xff000000u);
    d->AddRectFilled(p, b, ho ? bgH : bg, RR(6));
    if (bg == PANEL) d->AddRect(p, b, LINE, RR(6));
    text(d, fB, p.x + (w - tw(fB, t)) / 2, p.y + (h - fB->FontSize) / 2, en ? fg : DIM, t);
    return c && en;
}
static void tip(const string &s) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(S(10), S(7)));
    ImGui::PushFont(fS);
    ImGui::SetTooltip("%s", disp(s).c_str());
    ImGui::PopFont();
    ImGui::PopStyleVar();
}
static void icon(ImDrawList *d, const Row &r, V p, bool big) {
    float n = S(big ? 36 : 20);
    auto it = icons.find(r.iconKey);
    if (it != icons.end() && it->second) {
        auto &t = texs[r.iconKey];
        auto *&v = big ? t.l : t.s;
        if (!v) v = mkTex(*it->second, (int)n);
        if (v) {
            d->AddImage((ImTextureID)(intptr_t)v, p, V(p.x + n, p.y + n));
            return;
        }
    }
    d->AddRectFilled(p, V(p.x + n, p.y + n), B1, RR(big ? 8 : 5));
    string c;
    for (char ch : r.title) {
        c += ch;
        if (((unsigned char)ch < 0x80) || c.size() > 1) break;
    }
    if (!c.empty() && c[0] >= 'a' && c[0] <= 'z') c[0] -= 32;
    ImFont *f = big ? fH : fS;
    text(d, f, p.x + (n - tw(f, c)) / 2, p.y + (n - f->FontSize) / 2, MUT, c);
}
static void perfIngest();
static void saveCfg();
// ---------- data ----------
static void addTo(Row &r, const Proc &p, int i) {
    r.idx.push_back(i);
    r.cpu += p.cpu;
    r.gpu = min(100.0, r.gpu + p.gpu);
    r.down += p.down;
    r.up += p.up;
    r.vram += p.vram;
    r.vsh += p.vshared;
    r.ram += p.ram;
    r.ws += p.ws;
    r.commit += p.commit;
    r.dT += p.downTot;
    r.uT += p.upTot;
    r.thr += p.threads;
    r.hnd += p.handles;
    r.critical |= p.critical;
    r.win |= p.win;
    r.hung |= p.hung;
    r.susp &= p.susp;
    r.rd += p.rd;
    r.wr += p.wr;
    r.rdT += p.rdTot;
    r.wrT += p.wrTot;
}
static map<DWORD, uint64_t> suspSet;
static void ingest(shared_ptr<Snap> s) {
    if (!suspSet.empty()) {
        set<DWORD> al;
        for (auto &p : s->procs) {
            auto i = suspSet.find(p.pid);
            if (i != suspSet.end() && i->second == p.ctime) {
                p.susp = true;
                al.insert(p.pid);
            }
        }
        for (auto i = suspSet.begin(); i != suspSet.end();)
            i = al.count(i->first) ? next(i) : suspSet.erase(i);
    }
    snap = s;
    seq++;
    rowsG.clear();
    rowsP.clear();
    for (auto &i : s->icons)
        icons[i.first] = i.second;
    unordered_map<string, int> m;
    for (int i = 0; i < (int)s->procs.size(); i++) {
        auto &p = s->procs[i];
        string ik = low(p.path), k = ik.empty() ? low(p.name) : ik;
        string nm = p.name;
        if (nm.size() > 4 && low(nm.substr(nm.size() - 4)) == ".exe") nm.resize(nm.size() - 4);
        string t = p.desc.empty() ? nm : p.desc;
        auto f = m.find(k);
        if (f == m.end()) {
            f = m.emplace(k, (int)rowsG.size()).first;
            Row r;
            r.key = "g:" + k;
            r.title = t;
            r.path = p.path;
            r.iconKey = ik;
            r.windows = p.windows;
            rowsG.push_back(r);
        }
        addTo(rowsG[f->second], p, i);
        Row r;
        r.key = "p:" + to_string(p.pid) + ":" + to_string(p.ctime);
        r.title = t;
        r.sub = "PID " + to_string(p.pid);
        r.path = p.path;
        r.iconKey = ik;
        r.windows = p.windows;
        addTo(r, p, i);
        rowsP.push_back(r);
    }
    for (auto &r : rowsG) {
        auto &p = s->procs[r.idx[0]];
        r.sub = r.idx.size() > 1 ? p.name + "  ·  " + to_string(r.idx.size()) + " processus" : p.name;
    }
    for (auto *v : {&rowsG, &rowsP})
        for (auto &r : *v) {
            auto &h = hist[r.key];
            h.add((float)r.vram, (float)r.ram, (float)r.down, (float)r.up);
            h.seen = seq;
        }
    for (auto it = hist.begin(); it != hist.end();)
        it = it->second.seen + 5 < seq ? hist.erase(it) : next(it);
    hSys.add((float)s->vramUsed, (float)s->ramUsed, (float)s->down, (float)s->up);
    perfIngest();
    if (anim.size() > 20000) anim.clear();
    frames = max(frames, 14);
    if (seq == 2 && !s->gpuOk && sortK == K_VRAM) {
        sortK = K_RAM;
        forceSort = true;
    }
}
static void refresh() { // filter + sort; the order stays frozen while the mouse is over the list
    auto &src = grouped ? rowsG : rowsP;
    vis.clear();
    string q = low(qtext);
    for (auto &r : src) {
        if ((filt == 1 && !r.win) || (filt == 2 && (r.win || r.windows)) || (filt == 3 && !r.windows) || (filt == 4 && r.windows))
            continue;
        if (!q.empty() && low(r.title).find(q) == string::npos && low(r.sub).find(q) == string::npos) continue;
        vis.push_back(r);
    }
    auto cmp = [](const Row &a, const Row &b) {
        if (sortK != K_NAME) {
            double x = a.val(sortK), y = b.val(sortK);
            if (x != y) return sortDesc ? x > y : x < y;
            if (a.ram != b.ram) return a.ram > b.ram;
            return a.key < b.key;
        }
        int c = low(a.title).compare(low(b.title));
        if (c) return sortDesc ? c > 0 : c < 0;
        return a.key < b.key;
    };
    sort(vis.begin(), vis.end(), cmp);
    if (frozen && !forceSort) {
        unordered_map<string, int> o;
        for (int i = 0; i < (int)order.size(); i++)
            o[order[i]] = i;
        stable_sort(vis.begin(), vis.end(), [&](const Row &a, const Row &b) {
            auto x = o.find(a.key), y = o.find(b.key);
            return (x == o.end() ? 1 << 30 : x->second) < (y == o.end() ? 1 << 30 : y->second);
        });
    }
    forceSort = false;
    order.clear();
    for (auto &r : vis)
        order.push_back(r.key);
    if (selKey.empty() && !vis.empty() && seq == 2) selKey = vis[0].key;
}
static void setSort(int k) {
    if (sortK == k)
        sortDesc = !sortDesc;
    else {
        sortK = k;
        sortDesc = k != K_NAME;
    }
    forceSort = true;
}
static void say(const string &s, bool e = false) {
    toast = s;
    toastT = ImGui::GetTime();
    toastErr = e;
    frames = max(frames, 10);
}
static void askKill(const Row &r) {
    kreq = {r.title, {}};
    for (int i : r.idx)
        kreq.p.push_back({snap->procs[i].pid, snap->procs[i].ctime});
    openKill = true;
}
static void openLoc(const Row &r) {
    if (r.path.empty()) return;
    wstring a = L"/select,\"" + W16(r.path) + L"\"";
    ShellExecuteW(hw, L"open", L"explorer.exe", a.c_str(), 0, SW_SHOWNORMAL);
}
static void relaunch() {
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(0, p, MAX_PATH);
    if ((INT_PTR)ShellExecuteW(hw, L"runas", p, L"--relance", 0, SW_SHOWNORMAL) > 32) PostQuitMessage(0);
}
#include "know.h"
// ---------- cards ----------
static void card(int k, V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    bool on = k == K_NET ? (sortK == K_NET || sortK == K_DOWN || sortK == K_UP) : sortK == k;
    bool h;
    ImGui::PushID(k);
    if (hit("card", a, b, &h) && sortK != k) {
        sortK = k;
        sortDesc = true;
        forceSort = true;
    }
    ImGui::PopID();
    d->AddRectFilled(a, b, h ? HOVER : PANEL, RR(10));
    auto &s = *snap;
    ImU32 col = k == K_VRAM ? CV : k == K_RAM ? CR : CD;
    float x = a.x + S(16), y = a.y + S(13);
    d->PushClipRect(a, b, true);
    V ca(a.x + (b.x - a.x) * .5f, a.y + S(16)), cb(b.x - S(14), b.y - S(16));
    if (k == K_NET) {
        float m = 50 * 1024;
        for (int i = 0; i < hSys.n; i++)
            m = max(m, max(hSys.at(2, i), hSys.at(3, i)));
        area(d, hSys, 2, ca, cb, m * 1.1f, CD);
        area(d, hSys, 3, ca, cb, m * 1.1f, CU, .12f);
    } else
        area(d, hSys, k == K_VRAM ? 0 : 1, ca, cb, (float)(k == K_VRAM ? s.vramTotal : s.ramTotal), col);
    d->PopClipRect();
    text(d, fM, x, y, on ? TXT : MUT, k == K_VRAM ? "VRAM" : k == K_RAM ? "RAM" : "Réseau");
    y += S(25);
    if (k == K_NET) {
        string v = rateS(s.down), u = rateS(s.up);
        if (v == "0") v = "0 " + uKo + "/s";
        if (u == "0") u = "0 " + uKo + "/s";
        text(d, fH, x, y, CD, "↓");
        text(d, fH, x + S(20), y, TXT, v);
        text(d, fH, x, y + S(27), CU, "↑");
        text(d, fH, x + S(20), y + S(27), TXT, u);
    } else {
        uint64_t u = k == K_VRAM ? s.vramUsed : s.ramUsed, t = k == K_VRAM ? s.vramTotal : s.ramTotal;
        if (k == K_VRAM && !s.gpuOk) {
            text(d, fB, x, y, MUT, "Non disponible");
            text(d, fS, x, y + S(22), DIM, "Pilote sans compteurs GPU");
        } else {
            string v = gb((double)u);
            text(d, fL, x, y, TXT, v);
            text(d, fB, x + tw(fL, v) + S(6), y + fL->FontSize - fB->FontSize - S(3), MUT, "/ " + gb((double)t) + " " + gGo);
            double p = t ? 100.0 * u / t : 0;
            string l = pct(p);
            if (k == K_VRAM) {
                string n = s.gpuName;
                for (string v : {"NVIDIA ", "AMD ", "Intel(R) "})
                    if (n.compare(0, v.size(), v) == 0) n = n.substr(v.size());
                l += "  ·  " + n;
            }
            text(d, fS, x, y + S(35), MUT, fit(fS, l, ca.x - x - S(10)));
        }
    }
    d->AddRect(a, b, on ? A(col, .75f) : LINE, RR(10), 0, on ? S(1.5f) : 1);
}
// ---------- menus ----------
static bool mi(const char *t, bool en = true, ImU32 c = TXT, int chk = -1, float ind = 0) {
    V p = ImGui::GetCursorScreenPos();
    float W = S(250), H = S(31);
    bool ho = false, cl = false;
    if (en)
        cl = hit(t, p, V(p.x + W, p.y + H), &ho);
    else
        ImGui::Dummy(V(W, H));
    auto *d = ImGui::GetWindowDrawList();
    if (ho) d->AddRectFilled(p, V(p.x + W, p.y + H), B1, RR(5));
    float x = p.x + S(10) + ind;
    if (chk >= 0) {
        if (chk) {
            V k[] = {V(x + S(1), p.y + H / 2), V(x + S(5), p.y + H / 2 + S(4)), V(x + S(12), p.y + H / 2 - S(4))};
            d->AddPolyline(k, 3, CD, 0, S(2));
        }
        x += S(22);
    }
    text(d, fB, x, p.y + (H - fB->FontSize) / 2, en ? c : DIM, t);
    return cl;
}
static void sepm() {
    V p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(V(S(250), S(9)));
    ImGui::GetWindowDrawList()->AddLine(V(p.x + S(6), p.y + S(4)), V(p.x + S(244), p.y + S(4)), LINE);
}
static void procMenu(const Row &);
// ---------- list ----------
struct Col {
    int k;
    const char *t;
    float w;
    ImU32 c;
};
static void table(V a, V b, bool narrow) {
    auto *d = ImGui::GetWindowDrawList();
    const Col ALL[] = {{K_VRAM, "VRAM", 92, CV},  {K_RAM, "RAM", 92, CR},          {K_DOWN, "↓ Réception", 106, CD},
                       {K_UP, "↑ Envoi", 96, CU}, {K_DISK, "Disque E/S", 98, CDK}, {K_GPU, "GPU", 70, CV},
                       {K_CPU, "CPU", 70, CK},    {K_THR, "Threads", 78, MUT},     {K_HND, "Handles", 82, MUT}};
    vector<Col> cs;
    for (int i = 0; i < 9; i++)
        if (colMask >> i & 1) cs.push_back(ALL[i]);
    for (int k : {K_HND, K_THR, K_DISK, K_GPU, K_CPU, K_UP, K_DOWN}) {
        float t = 0;
        for (auto &c : cs)
            t += S(c.w);
        if (b.x - a.x - S(24) - t >= S(200)) break;
        for (size_t i = 0; i < cs.size(); i++)
            if (cs[i].k == k) {
                cs.erase(cs.begin() + i);
                break;
            }
    }
    float hh = S(34), rh = S(44), pad = S(12), sb = S(12);
    float tot = 0;
    for (auto &c : cs)
        tot += S(c.w);
    float nx = a.x + pad, cx0 = b.x - sb - tot;
    auto head = [&](int k, const char *t, float x0, float x1, bool right, ImU32 col) {
        bool on = sortK == k || (sortK == K_NET && (k == K_DOWN || k == K_UP)), h;
        ImGui::PushID(k + 100);
        if (hit("h", V(x0, a.y), V(x1, a.y + hh), &h)) setSort(k);
        ImGui::PopID();
        string s = t;
        float w = tw(fS, s), x = right ? x1 - S(12) - w : x0;
        float y = a.y + (hh - fS->FontSize) / 2;
        text(d, fS, x, y, on ? TXT : h ? TXT : MUT, s);
        if (on) {
            float ax = right ? x - S(9) : x + w + S(9), ay = y + fS->FontSize / 2, r = S(3.5f);
            if (sortDesc)
                d->AddTriangleFilled(V(ax - r, ay - r * .5f), V(ax + r, ay - r * .5f), V(ax, ay + r * .8f), col);
            else
                d->AddTriangleFilled(V(ax - r, ay + r * .5f), V(ax, ay - r * .8f), V(ax + r, ay + r * .5f), col);
        }
    };
    head(K_NAME, grouped ? "Programme" : "Processus", nx, cx0, false, MUT);
    {
        float x = cx0;
        for (auto &c : cs) {
            head(c.k, c.t, x, x + S(c.w), true, c.c);
            x += S(c.w);
        }
    }
    d->AddLine(V(a.x, a.y + hh), V(b.x, a.y + hh), LINE);
    map<int, double> mx;
    for (auto &c : cs) {
        double m = c.k == K_VRAM || c.k == K_RAM                   ? 64e6
                   : c.k == K_DOWN || c.k == K_UP || c.k == K_DISK ? 20e3
                   : c.k == K_THR || c.k == K_HND                  ? 100
                                                                   : 10;
        for (auto &r : vis)
            m = max(m, r.val(c.k));
        mx[c.k] = m;
    }
    if (mx.count(K_DOWN)) {
        double m = max(mx[K_DOWN], mx[K_UP]);
        mx[K_DOWN] = mx[K_UP] = m;
    }
    ImGui::SetCursorScreenPos(V(a.x, a.y + hh + 1));
    ImGui::BeginChild("rows", V(b.x - a.x, b.y - a.y - hh - 1));
    auto *w = ImGui::GetWindowDrawList();
    bool hovList =
        ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_AllowWhenBlockedByPopup);
    frozen = hovList || ImGui::IsPopupOpen("ctx");
    if (vis.empty()) {
        string m = qtext[0] ? "Aucun programme ne correspond à « " + string(qtext) + " »" : "Rien à afficher";
        text(w, fB, a.x + (b.x - a.x - tw(fB, m)) / 2, a.y + S(110), MUT, m);
    }
    // keyboard
    static bool scrollTo = false;
    auto &io = ImGui::GetIO();
    if (!io.WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) && !vis.empty()) {
        int cur = -1;
        for (int i = 0; i < (int)vis.size(); i++)
            if (vis[i].key == selKey) cur = i;
        int n = cur;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) n = min((int)vis.size() - 1, cur + 1);
        if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) n = max(0, cur - 1);
        if (n != cur) {
            selKey = vis[n].key;
            panelOpen = true;
            scrollTo = true;
        }
        if (cur >= 0 && ImGui::IsKeyPressed(ImGuiKey_Delete, false) && !vis[cur].critical) askKill(vis[cur]);
    }
    if (scrollTo) {
        for (int i = 0; i < (int)vis.size(); i++)
            if (vis[i].key == selKey) {
                float y = i * rh, sy = ImGui::GetScrollY(), vh = ImGui::GetWindowHeight();
                if (y < sy)
                    ImGui::SetScrollY(y);
                else if (y + rh > sy + vh)
                    ImGui::SetScrollY(y + rh - vh);
            }
        scrollTo = false;
    }
    ImGuiListClipper cl;
    cl.Begin((int)vis.size(), rh);
    static Row ctxRow;
    bool openCtx = false;
    while (cl.Step())
        for (int i = cl.DisplayStart; i < cl.DisplayEnd; i++) {
            auto &r = vis[i];
            V p = ImGui::GetCursorScreenPos();
            V q(b.x - sb, p.y + rh);
            ImGui::PushID(r.key.c_str());
            ImGuiID id = ImGui::GetID("v");
            if (ImGui::InvisibleButton("r", V(q.x - p.x, rh),
                                       ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight)) {
                selKey = r.key;
                panelOpen = true;
                if (ImGui::IsMouseReleased(1)) {
                    ctxRow = r;
                    openCtx = true;
                }
            }
            bool h = ImGui::IsItemHovered(), sel = r.key == selKey;
            if (h) rowTip(r);
            if (sel || h) w->AddRectFilled(V(p.x + S(4), p.y + 1), V(q.x - S(1), q.y - 1), sel ? SEL : HOVER, RR(6));
            icon(w, r, V(p.x + pad, p.y + (rh - S(20)) / 2), false);
            float tx = p.x + pad + S(32), mw = cx0 - tx - S(8);
            text(w, fB, tx, p.y + S(5), TXT, fit(fB, r.title, mw));
            text(w, fS, tx, p.y + S(24),
                 r.hung   ? RED
                 : r.susp ? CV
                          : DIM,
                 fit(fS,
                     r.hung   ? "Ne répond pas"
                     : r.susp ? "Suspendu"
                              : r.sub,
                     mw));
            float x = cx0;
            for (auto &c : cs) {
                float x1 = x + S(c.w) - S(12), x0 = x + S(10);
                double v = r.val(c.k);
                string s;
                if (c.k == K_VRAM)
                    s = snap->gpuOk ? bytes(v) : "–";
                else if (c.k == K_RAM)
                    s = bytes(v);
                else if (c.k == K_DOWN || c.k == K_UP)
                    s = snap->netOk ? rateS(v) : "–";
                else if (c.k == K_DISK)
                    s = rateS(v);
                else if (c.k == K_THR || c.k == K_HND)
                    s = to_string((int)v);
                else
                    s = c.k == K_GPU && !snap->gpuOk ? "–" : pct(v);
                bool z = s == "0" || s == "–" || s == "0 %";
                textR(w, fB, x1, p.y + S(9), z ? DIM : TXT, s);
                float f = ease(id + c.k * 7919, (float)min(1.0, v / mx[c.k]));
                float by = p.y + S(31), bh = S(3);
                w->AddRectFilled(V(x0, by), V(x1, by + bh), TRACK, bh / 2);
                if (f > .004f) w->AddRectFilled(V(x1 - max(bh, (x1 - x0) * f), by), V(x1, by + bh), c.c, bh / 2);
                x += S(c.w);
            }
            ImGui::PopID();
        }
    if (openCtx) ImGui::OpenPopup("ctx");
    procMenu(ctxRow);
    ImGui::EndChild();
}
template <class F> static void detailMore(const Row &, F);
// ---------- details ----------
static const char *svcName(int p) {
    switch (p) {
    case 443:
        return "HTTPS";
    case 80:
        return "HTTP";
    case 53:
        return "DNS";
    case 22:
        return "SSH";
    case 21:
        return "FTP";
    case 993:
        return "IMAP";
    case 587:
    case 465:
        return "SMTP";
    case 5228:
        return "Google Push";
    case 1935:
        return "RTMP";
    case 3389:
        return "Bureau à distance";
    case 445:
        return "Partage Windows";
    }
    return "";
}
static void detail(V a, V b) {
    auto *d0 = ImGui::GetWindowDrawList();
    d0->AddRectFilled(a, b, PANEL, RR(10));
    brd(d0, a, b);
    const Row *r = nullptr;
    for (auto *v : {&rowsG, &rowsP})
        for (auto &x : *v)
            if (x.key == selKey) r = &x;
    bool hx;
    if (!r) {
        string m = selKey.empty() ? "Sélectionne un programme" : "Ce programme est fermé";
        text(d0, fB, a.x + (b.x - a.x - tw(fB, m)) / 2, a.y + S(80), MUT, m);
    }
    if (r) {
        float L = a.x + S(16), R = b.x - S(16), y = a.y + S(16);
        auto &p0 = snap->procs[r->idx[0]];
        icon(d0, *r, V(L, y), true);
        float mw = R - L - S(76);
        text(d0, fH, L + S(48), y - S(2), TXT, fit(fH, r->title, mw));
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(V(L, y - S(2)), V(L + S(48) + mw, y + S(38)))) rowTip(*r);
        text(d0, fS, L + S(48), y + S(21), MUT, fit(fS, p0.company.empty() ? p0.name : p0.company, R - L - S(48)));
        float fy = b.y - S(50);
        ImGui::SetCursorScreenPos(V(a.x + 1, y + S(50)));
        ImGui::BeginChild("det", V(b.x - a.x - 2, fy - (y + S(50))));
        auto *d = ImGui::GetWindowDrawList();
        float top = ImGui::GetCursorScreenPos().y;
        y = top;
        R -= S(4);
        auto &h = hist[r->key];
        auto chart = [&](const char *t, int s, int s2, ImU32 c, ImU32 c2, const string &val, const string &val2, float mn) {
            float H = S(54);
            text(d, fM, L, y, TXT, t);
            float vx = R;
            if (!val2.empty()) {
                textR(d, fM, vx, y, c2, val2);
                vx -= tw(fM, val2) + S(14);
            }
            textR(d, fM, vx, y, c, val);
            y += S(23);
            V p(L, y), q(R, y + H);
            d->AddRectFilled(p, q, BG, RR(6));
            float m = mn;
            for (int i = 0; i < h.n; i++) {
                m = max(m, h.at(s, i));
                if (s2 >= 0) m = max(m, h.at(s2, i));
            }
            V p1(p.x + 1, p.y + S(4));
            area(d, h, s, p1, q, m * 1.08f, c);
            if (s2 >= 0) area(d, h, s2, p1, q, m * 1.08f, c2, .1f);
            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p, q) && h.n > 1) {
                float dx = (q.x - p1.x) / (Hist::N - 1), mxx = ImGui::GetIO().MousePos.x;
                int i = (int)lroundf((mxx - (q.x - dx * (h.n - 1))) / dx);
                if (i >= 0 && i < h.n) {
                    float x = q.x - dx * (h.n - 1 - i);
                    d->AddLine(V(x, p.y), V(x, q.y), A(TXT, .35f));
                    string ago = fr("il y a %.0f s", (h.n - 1 - i) * RMS[rate] / 1000.0);
                    tip(s2 >= 0 ? "↓ " + rateS(h.at(s, i)) + "   ↑ " + rateS(h.at(s2, i)) + "\n" + ago
                                : bytes(h.at(s, i)) + "\n" + ago);
                }
            }
            y += H + S(16);
        };
        chart("VRAM", 0, -1, CV, CV, snap->gpuOk ? bytes((double)r->vram) : "–", "", 32e6f);
        chart("RAM", 1, -1, CR, CR, bytes((double)r->ram), "", 32e6f);
        if (snap->netOk)
            chart("Réseau", 2, 3, CD, CU, "↓ " + rateS(r->down), "↑ " + rateS(r->up), 20e3f);
        else {
            text(d, fM, L, y, TXT, "Réseau");
            y += S(23);
            text(d, fS, L, y, MUT, elevated ? "Suivi indisponible." : "Nécessite les droits administrateur.");
            y += S(30);
        }
        auto kv = [&](const char *k, const string &v) {
            text(d, fS, L, y, MUT, k);
            textR(d, fS, R, y, TXT, fit(fS, v, R - L - tw(fS, k) - S(14)));
            y += S(23);
        };
        auto sec = [&](const string &t) {
            y += S(6);
            d->AddLine(V(L, y), V(R, y), LINE);
            y += S(12);
            text(d, fM, L, y, TXT, t);
            y += S(26);
        };
        y -= S(10);
        sec("Détails");
        if (snap->gpuOk) {
            kv("Utilisation GPU", pct(r->gpu));
            kv("Mémoire GPU partagée", bytes((double)r->vsh));
        }
        kv("Utilisation CPU", pct(r->cpu));
        kv("RAM totale (partagée incluse)", bytes((double)r->ws));
        kv("Mémoire réservée", bytes((double)r->commit));
        if (snap->netOk) {
            kv("Reçu depuis l'ouverture de Vigie", bytes((double)r->dT));
            kv("Envoyé depuis l'ouverture de Vigie", bytes((double)r->uT));
        }
        kv("Threads / handles", to_string(r->thr) + " / " + to_string(r->hnd));
        {
            uint64_t c = ~0ull;
            for (int i : r->idx)
                c = min(c, snap->procs[i].ctime);
            FILETIME n;
            GetSystemTimeAsFileTime(&n);
            uint64_t t = (uint64_t)n.dwHighDateTime << 32 | n.dwLowDateTime;
            if (c && t > c) {
                uint64_t s = (t - c) / 10000000;
                char z[64];
                if (s >= 86400)
                    snprintf(z, 64, "%d j %d h", (int)(s / 86400), (int)(s % 86400 / 3600));
                else if (s >= 3600)
                    snprintf(z, 64, "%d h %02d min", (int)(s / 3600), (int)(s % 3600 / 60));
                else if (s >= 60)
                    snprintf(z, 64, "%d min", (int)(s / 60));
                else
                    snprintf(z, 64, "%d s", (int)s);
                kv("Ouvert depuis", z);
            }
        }
        detailMore(*r, kv);
        if (!r->path.empty()) {
            V p(L, y);
            kv("Chemin", r->path);
            if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p, V(R, y))) tip(r->path);
        }
        {
            map<pair<string, int>, int> m;
            set<DWORD> pids;
            for (int i : r->idx)
                pids.insert(snap->procs[i].pid);
            for (auto &c : snap->conns)
                if (pids.count(c.pid) && c.established) m[{c.addr, c.port}]++;
            sec(m.empty() ? "Aucune connexion active" : "Connexions actives (" + to_string(m.size()) + ")");
            int n = 0;
            for (auto &c : m) {
                if (n++ == 12) {
                    text(d, fS, L, y, DIM, "+ " + to_string(m.size() - 12) + " autres");
                    y += S(23);
                    break;
                }
                string s = svcName(c.first.second);
                string rt = s.empty() ? "port " + to_string(c.first.second) : s;
                if (c.second > 1) rt += " ×" + to_string(c.second);
                textR(d, fS, R, y, MUT, rt);
                text(d, fS, L, y, TXT, fit(fS, c.first.first, R - L - tw(fS, rt) - S(12)));
                y += S(23);
            }
        }
        if (r->idx.size() > 1 || !p0.services.empty()) {
            sec(r->idx.size() > 1 ? "Processus (" + to_string(r->idx.size()) + ")" : "Services hébergés");
            vector<int> ix = r->idx;
            int k = sortK == K_NAME ? K_RAM : sortK;
            auto val = [&](int i) {
                auto &p = snap->procs[i];
                switch (k) {
                case K_VRAM:
                    return (double)p.vram;
                case K_NET:
                    return p.down + p.up;
                case K_DOWN:
                    return p.down;
                case K_UP:
                    return p.up;
                case K_GPU:
                    return p.gpu;
                case K_CPU:
                    return p.cpu;
                }
                return (double)p.ram;
            };
            sort(ix.begin(), ix.end(), [&](int x, int z) {
                double u = val(x), v = val(z);
                return u != v ? u > v : snap->procs[x].pid < snap->procs[z].pid;
            });
            for (int i : ix) {
                auto &p = snap->procs[i];
                string v = k == K_GPU || k == K_CPU ? pct(val(i)) : k == K_VRAM || k == K_RAM ? bytes(val(i)) : rateS(val(i));
                string l = "PID " + to_string(p.pid) + (p.services.empty() ? "" : "  " + p.services);
                textR(d, fS, R, y, MUT, v);
                string f = fit(fS, l, R - L - tw(fS, v) - S(14));
                text(d, fS, L, y, TXT, f);
                if (f != tr(l) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(V(L, y), V(R, y + S(20)))) tip(l);
                y += S(23);
            }
        }
        ImGui::SetCursorScreenPos(V(a.x + 1, top));
        ImGui::Dummy(V(1, y - top + S(8)));
        ImGui::EndChild();
        d0->AddLine(V(a.x + 1, fy), V(b.x - 1, fy), LINE);
        float bw = (b.x - a.x - S(40)) / 2, bh = S(32), by = fy + S(9);
        if (btn("loc", "Emplacement", V(a.x + S(16), by), bh, B1, B2, TXT, 0, !r->path.empty(), bw)) openLoc(*r);
        if (btn("kill", r->critical ? "Protégé" : "Terminer", V(b.x - S(16) - bw, by), bh, r->critical ? HOVER : DNG, DNGH, DNGT,
                0, !r->critical, bw))
            askKill(*r);
        if (r->critical && ImGui::IsMouseHoveringRect(V(b.x - S(16) - bw, by), V(b.x - S(16), by + bh)))
            tip("Le fermer ferait planter Windows.");
    }
    V x(b.x - S(38), a.y + S(10));
    if (hit("x", x, V(x.x + S(28), x.y + S(28)), &hx)) panelOpen = false;
    if (hx) d0->AddRectFilled(x, V(x.x + S(28), x.y + S(28)), SEL, RR(6));
    float cx = x.x + S(14), cy = x.y + S(14), q = S(4.5f);
    ImU32 c = hx ? TXT : MUT;
    d0->AddLine(V(cx - q, cy - q), V(cx + q, cy + q), c, S(1.5f));
    d0->AddLine(V(cx + q, cy - q), V(cx - q, cy + q), c, S(1.5f));
}
#include "gamer.h"
#include "tasks.h"
#include "wizard.h"
// ---------- window ----------
static void killModal() {
    if (openKill) {
        ImGui::OpenPopup("##kill");
        openKill = false;
    }
    auto &io = ImGui::GetIO();
    float W = S(400);
    ImGui::SetNextWindowPos(V(floorf((io.DisplaySize.x - W) / 2), floorf(io.DisplaySize.y * .34f)));
    ImGui::SetNextWindowSize(V(W, S(166)));
    if (ImGui::BeginPopupModal("##kill", 0,
                               ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings)) {
        auto *d = ImGui::GetWindowDrawList();
        V p = ImGui::GetWindowPos();
        text(d, fH, p.x + S(20), p.y + S(18), TXT, fit(fH, "Terminer " + kreq.title + " ?", W - S(40)));
        string l = kreq.p.size() > 1 ? to_string(kreq.p.size()) + " processus seront fermés de force."
                                     : "Le programme sera fermé de force.";
        text(d, fB, p.x + S(20), p.y + S(52), MUT, l);
        text(d, fB, p.x + S(20), p.y + S(73), MUT, "Tout travail non enregistré sera perdu.");
        float bw = (W - S(50)) / 2, by = p.y + S(166) - S(54);
        bool no = btn("no", "Annuler", V(p.x + S(20), by), S(34), B1, B2, TXT, 0, true, bw) ||
                  ImGui::IsKeyPressed(ImGuiKey_Escape, false);
        bool ok = btn("ok", "Terminer", V(p.x + S(30) + bw, by), S(34), DSO, DSOH, C(255, 255, 255), 0, true, bw) ||
                  ImGui::IsKeyPressed(ImGuiKey_Enter, false);
        if (ok) {
            int bad = 0;
            string e;
            for (auto &k : kreq.p)
                if (k.first == GetCurrentProcessId())
                    PostMessageW(hw, WM_CLOSE, 0, 0);
                else if (!KillProc(k.first, k.second, e))
                    bad++;
            if (bad)
                say("Impossible de terminer " + kreq.title + " : " + e, true);
            else
                say(kreq.title + " terminé");
        }
        if (ok || no) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}
static void ui() {
    auto &io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y, g = S(12), m = S(16);
    ImGui::SetNextWindowPos(V(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("m", 0,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    auto *d = ImGui::GetWindowDrawList();
    deco(d, W, H);
    if (!snap) {
        string t = "Lecture des programmes…";
        text(d, fB, (W - tw(fB, t)) / 2, H / 2, MUT, t);
        ImGui::End();
        return;
    }
    pollAsync();
    float y = m;
    if (io.KeyCtrl) {
        static const int OR2[] = {0, 2, 3, 4, 5, 6, 1};
        int c = 0;
        for (int k = 0; k < 7; k++)
            if (OR2[k] == tab) c = k;
        int n = c;
        if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false)) n = (c + 1) % 7;
        if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false)) n = (c + 6) % 7;
        if (n != c) {
            tab = OR2[n];
            gforce = forceSort = true;
        }
    }
    {
        float th = S(36), x = m;
        static const char *T[] = {"Moniteur", "Gamer", "Performances", "Démarrage", "Services", "Historique", "Utilisateurs"};
        static const int OR[] = {0, 2, 3, 4, 5, 6, 1};
        ImFont *ft = fT;
        float gp = S(22);
        {
            float room = W - 2 * m - S(60) - tw(fB, "Outils") - tw(fB, "Thèmes") - S(96), t = 0;
            for (auto q : T)
                t += tw(ft, q);
            if (t + 7 * gp > room) {
                ft = fB;
                t = 0;
                for (auto q : T)
                    t += tw(ft, q);
                if (t + 7 * gp > room) gp = max(S(9), (room - t) / 7);
            }
        }
        for (int k = 0; k < 7; k++) {
            int i = OR[k];
            float w = tw(ft, T[i]) + S(8);
            bool h;
            ImGui::PushID(900 + i);
            if (hit("tab", V(x, y), V(x + w, y + th - S(4)), &h)) {
                tab = i;
                gforce = forceSort = true;
            }
            ImGui::PopID();
            text(d, ft, x + S(4), y + S(4) + (fT->FontSize - ft->FontSize) / 2, tab == i ? TXT : h ? MUT : DIM, T[i]);
            if (tab == i) d->AddRectFilled(V(x + S(4), y + S(28)), V(x + w - S(4), y + S(31)), CD, RR(1.5f));
            x += w + gp - S(8);
        }
        float ow = max(S(66), tw(fB, "Outils") + S(22)), bx = W - m - ow;
        if (btn("more", "Outils", V(bx, y), S(28), B1, B2, TXT, 0, true, ow)) ImGui::OpenPopup("tools");
        toolsMenu(V(W - m, y + S(32)));
        bx -= lookMenus(bx - S(6), y) + S(6);
        if (boost) {
            string t = "FPS max";
            float w = tw(fS, t) + S(32);
            V p(bx - S(10) - w, y + S(1));
            if (p.x > x) {
                d->AddRectFilled(p, V(p.x + w, p.y + S(26)), A(CR, .16f), RR(13));
                d->AddCircleFilled(V(p.x + S(13), p.y + S(13)), S(3.5f), CR);
                text(d, fS, p.x + S(22), p.y + (S(26) - fS->FontSize) / 2, CR, t);
            }
        }
        y += th + S(6);
    }
    float fh = S(34), yb = H - fh;
    auto footer = [&](bool fz) {
        float ty = yb + (fh - fS->FontSize) / 2;
        string l = to_string(snap->procs.size()) + " processus   ·   CPU " + pct(snap->cpu) +
                   (snap->gpuOk ? "   ·   GPU " + pct(snap->gpu) : "") +
                   (tab ? "   ·   RAM " + gb((double)snap->ramUsed) + " / " + gb((double)snap->ramTotal) + " " + gGo : "");
        text(d, fS, m + S(2), ty, MUT, l);
        if (ImGui::GetTime() - toastT < 5)
            textR(d, fS, W - m, ty, toastErr ? RED : TXT, fit(fS, toast, W - 2 * m - tw(fS, l) - S(30)));
        else if (paused)
            textR(d, fS, W - m, ty, MUT, "Mesures en pause");
        else if (fz)
            textR(d, fS, W - m, ty, DIM, "Ordre figé tant que la souris est sur la liste");
    };
    if (tab == 1) {
        gamerUi(m, y, W, yb);
        footer(gfrozen);
        tailUi();
        ImGui::End();
        return;
    }
    if (tab > 1) {
        tasksUi(tab, V(m, y), V(W - m, yb));
        footer(false);
        tailUi();
        ImGui::End();
        return;
    }
    refresh();
    if (!snap->netOk) {
        float h = S(42);
        d->AddRectFilled(V(m, y), V(W - m, y + h), WRN, RR(8));
        string t = elevated ? "Le suivi réseau par programme n'a pas pu démarrer."
                            : "Réseau par programme désactivé : Windows ne le donne qu'en administrateur.";
        text(d, fB, m + S(14), y + (h - fB->FontSize) / 2, WRNT, fit(fB, t, W - 2 * m - S(230)));
        if (!elevated && btn("adm", "Relancer en administrateur", V(W - m - S(6) - S(206), y + S(6)), S(30), CV,
                             mix(CV, TXT, .2f), ::on(CV), 0, true, S(206)))
            relaunch();
        y += h + g;
    }
    float cw = (W - 2 * m - 2 * g) / 3, ch = S(110);
    for (int i = 0; i < 3; i++) {
        float x = m + i * (cw + g);
        card(i, V(floorf(x), y), V(floorf(x + cw), y + ch));
    }
    y += ch + g;
    // toolbar
    float th = S(34);
    {
        float sw = min(S(300), W * .28f);
        V a(m, y), b(m + sw, y + th);
        static bool foc = false;
        d->AddRectFilled(a, b, PANEL, RR(7));
        d->AddRect(a, b, foc ? A(CD, .8f) : LINE, RR(7));
        float cx = a.x + S(17), cy = a.y + th / 2 - S(1);
        d->AddCircle(V(cx, cy), S(5), MUT, 0, S(1.5f));
        d->AddLine(V(cx + S(3.6f), cy + S(3.6f)), V(cx + S(7), cy + S(7)), MUT, S(1.5f));
        ImGui::SetCursorScreenPos(V(a.x + S(32), a.y));
        ImGui::SetNextItemWidth(sw - S(38));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, V(0, (th - fB->FontSize) / 2));
        if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) ImGui::SetKeyboardFocusHere();
        if (ImGui::InputTextWithHint("##s", disp("Rechercher (Ctrl+F)").c_str(), qtext, sizeof qtext,
                                     ImGuiInputTextFlags_EscapeClearsAll))
            forceSort = true;
        foc = ImGui::IsItemActive();
        ImGui::PopStyleVar();
        auto seg = [&](const char *id, float x, vector<const char *> t, int cur) {
            int r = -1;
            vector<float> w;
            float tot = 0;
            for (auto s : t) {
                w.push_back(tw(fB, s) + S(22));
                tot += w.back();
            }
            d->AddRectFilled(V(x, y), V(x + tot + S(6), y + th), PANEL, RR(7));
            d->AddRect(V(x, y), V(x + tot + S(6), y + th), LINE, RR(7));
            float q = x + S(3);
            ImGui::PushID(id);
            for (int i = 0; i < (int)t.size(); i++) {
                ImGui::PushID(i);
                bool h;
                if (hit("s", V(q, y + S(3)), V(q + w[i], y + th - S(3)), &h)) r = i;
                if (i == cur) d->AddRectFilled(V(q, y + S(3)), V(q + w[i], y + th - S(3)), B2, RR(5));
                text(d, fB, q + S(11), y + (th - fB->FontSize) / 2, i == cur || h ? TXT : MUT, t[i]);
                q += w[i];
                ImGui::PopID();
            }
            ImGui::PopID();
            return make_pair(r, tot + S(6));
        };
        float x = b.x + g;
        auto s = seg("g", x, {"Programmes", "Processus"}, grouped ? 0 : 1);
        if (s.first >= 0 && (s.first == 0) != grouped) {
            grouped = s.first == 0;
            const Row *r = nullptr;
            for (auto *v : {&rowsG, &rowsP})
                for (auto &z : *v)
                    if (z.key == selKey) r = &z;
            if (r) {
                string ik = r->iconKey;
                double best = -1;
                string k;
                for (auto &z : grouped ? rowsG : rowsP)
                    if (z.iconKey == ik && z.title == r->title && z.val(sortK) > best) {
                        best = z.val(sortK);
                        k = z.key;
                    }
                if (!k.empty()) selKey = k;
            }
            forceSort = true;
        }
        x += s.second + g;
        {
            static const char *FN[] = {"Tout afficher", "Applications", "Arrière-plan", "Windows seul", "Sans Windows"};
            string t = string(FN[filt]);
            float w = tw(fB, t) + S(24);
            if (btn("filt", t, V(x, y), th, filt ? ACS : PANEL, HOVER, TXT, 0, true, w)) ImGui::OpenPopup("pf");
            V pp(x, y + th + S(4));
            x += w + S(8);
            w = S(94);
            if (btn("cols", "Colonnes", V(x, y), th, PANEL, HOVER, TXT, 0, true, w)) ImGui::OpenPopup("pc");
            V pq(x, y + th + S(4));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(S(6), S(6)));
            ImGui::SetNextWindowPos(pp);
            if (ImGui::BeginPopup("pf")) {
                for (int i = 0; i < 5; i++)
                    if (mi(FN[i], true, TXT, filt == i)) {
                        filt = i;
                        forceSort = true;
                        saveCfg();
                        ImGui::CloseCurrentPopup();
                    }
                ImGui::EndPopup();
            }
            ImGui::SetNextWindowPos(pq);
            if (ImGui::BeginPopup("pc")) {
                static const char *CN[] = {"VRAM", "RAM", "Réception réseau", "Envoi réseau", "Disque (lectures + écritures)",
                                           "GPU",  "CPU", "Threads",          "Handles"};
                for (int i = 0; i < 9; i++)
                    if (mi(CN[i], true, TXT, colMask >> i & 1)) {
                        colMask ^= 1 << i;
                        saveCfg();
                    }
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar();
        }
        float pw = S(84);
        if (btn("pause", paused ? "Reprendre" : "Pause", V(W - m - pw - S(8), y), th, paused ? ACS : PANEL, paused ? ACSH : HOVER,
                TXT, 0, true, pw + S(8))) {
            paused = !paused;
            SysPause(paused);
        }
        if (W > S(1130)) {
            float tot = S(6);
            for (auto t : RNM)
                tot += tw(fB, t) + S(22);
            auto r = seg("r", W - m - pw - S(8) - g - tot, {RNM[0], RNM[1], RNM[2], RNM[3]}, rate);
            if (r.first >= 0 && r.first != rate) {
                rate = r.first;
                SysInterval(RMS[rate]);
                hist.clear();
                hSys = Hist();
                ph.clear();
                saveCfg();
            }
        }
    }
    y += th + g;
    bool pan = panelOpen && !selKey.empty();
    float dw = pan ? S(340) : 0;
    float tr = W - m - (pan ? dw + g : 0);
    d->AddRectFilled(V(m, y), V(tr, yb), PANEL, RR(10));
    brd(d, V(m, y), V(tr, yb));
    table(V(m + 1, y), V(tr - 1, yb - S(4)), tr - m < S(740));
    if (pan) {
        ImGui::PushID("d");
        detail(V(W - m - dw, y), V(W - m, yb));
        ImGui::PopID();
    }
    footer(frozen);
    static bool wasPop = false, wasTxt = false;
    bool pop = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup);
    if (!pop && !wasPop && !wasTxt && ImGui::IsKeyPressed(ImGuiKey_Escape, false)) panelOpen = false;
    wasPop = pop;
    wasTxt = io.WantTextInput;
    tailUi();
    ImGui::End();
}
static void frame() {
    if (!ready || inFrame || IsIconic(hw)) return;
    inFrame = true;
    if (lost) {
        ImGui_ImplDX11_Shutdown();
        rmDev();
        if (!mkDev()) {
            inFrame = false;
            Sleep(300);
            return;
        }
        ImGui_ImplDX11_Init(dev, ctx);
        lost = false;
    }
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (wiz)
        wizUi();
    else
        ui();
    ImGui::Render();
    ImVec4 bc = ImGui::ColorConvertU32ToFloat4(BG);
    float c[] = {bc.x, bc.y, bc.z, 1};
    ctx->OMSetRenderTargets(1, &rtv, 0);
    ctx->ClearRenderTargetView(rtv, c);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    HRESULT hr = sc->Present(1, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        lost = true;
    else if (hr == DXGI_STATUS_OCCLUDED)
        Sleep(30);
    inFrame = false;
}
static void redpi(float n) {
    dpi = n;
    clrTex();
    fonts();
    ImGui_ImplDX11_InvalidateDeviceObjects();
}
static UINT WM_ME = 0; // "show yourself", sent by a second launch
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (WM_ME && m == WM_ME) {
        if (IsIconic(h)) ShowWindow(h, SW_RESTORE);
        SetForegroundWindow(h);
        frames = max(frames, 5);
        return 77;
    }
    if (ready && ImGui_ImplWin32_WndProcHandler(h, m, w, l)) return 1;
    switch (m) {
    case WM_SIZE:
        if (ready && sc && w != SIZE_MINIMIZED) {
            rmRT();
            sc->ResizeBuffers(0, LOWORD(l), HIWORD(l), DXGI_FORMAT_UNKNOWN, 0);
            mkRT();
            frame();
        }
        return 0;
    case WM_GETMINMAXINFO: {
        auto *i = (MINMAXINFO *)l;
        if (!wiz) i->ptMinTrackSize = {(LONG)S(960), (LONG)S(580)};
        return 0;
    }
    case WM_DPICHANGED: {
        if (ready) redpi(HIWORD(w) / 96.f);
        auto *r = (RECT *)l;
        SetWindowPos(h, 0, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_DROPFILES: {
        HDROP hd = (HDROP)w;
        wchar_t f[2048];
        if (DragQueryFileW(hd, 0, f, 2048)) {
            dropped = U8(f);
            tab = 1;
            frames = max(frames, 3);
        }
        DragFinish(hd);
        return 0;
    }
    case WM_CLOSE:
        if (wiz && wpage == 1) return 0;
        break;
    case WM_ENDSESSION:
        if (w && boost) {
            BoostOff();
            boost = false;
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((w & 0xfff0) == SC_KEYMENU) return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR cmd, int) {
    palette(0);
    elevated = IsElevated();
    CoInitializeEx(0, COINIT_APARTMENTTHREADED);
    auto has = [&](const wchar_t *a) { return wcsstr(cmd, a) != 0; };
    AppId();
    WM_ME = RegisterWindowMessageW(L"VigieMontreToi");
    if (has(L"--faire-installation")) return DoInstall(has(L" bureau"), has(L" remplacer"));
    if (has(L"--faire-desinstallation")) return DoUninstall();
    if (has(L"--epingler")) return PinOld(true);
    if (has(L"--desepingler")) return PinOld(false);
    if (has(L"--vrai-gestionnaire")) return RealTaskmgr() ? 0 : 1;
    bool forTm = StrStrIW(cmd, L"taskmgr") != 0; // Windows launched Vigie in place of Task Manager
    if (has(L"--desinstaller"))
        wiz = 2;
    else if (has(L"--assistant"))
        wiz = 1;
    else if (!IsInstCopy() && !has(L"--portable") && !has(L"--relance") && !has(L"--sans-admin"))
        wiz = 1;
    if (!wiz && !has(L"--relance"))
        if (HWND o = FindWindowW(L"VigieWnd", 0)) {
            DWORD p = 0;
            GetWindowThreadProcessId(o, &p);
            AllowSetForegroundWindow(p);
            DWORD_PTR r = 0;
            SendMessageTimeoutW(o, WM_ME, 0, 0, SMTO_ABORTIFHUNG, 2500, &r);
            if (r == 77) return 0;
            if (forTm && RealTaskmgr()) return 0;
        } // already open: no need to ask for administrator approval again
    if (!wiz && !elevated && !wcsstr(cmd, L"--sans-admin") && !wcsstr(cmd, L"--relance")) {
        wchar_t p[MAX_PATH];
        GetModuleFileNameW(0, p, MAX_PATH);
        SHELLEXECUTEINFOW e{sizeof e};
        e.lpVerb = L"runas";
        e.lpFile = p;
        e.lpParameters = forTm ? L"--relance taskmgr" : L"--relance";
        e.nShow = SW_SHOWNORMAL;
        if (ShellExecuteExW(&e)) return 0;
    }
    const wchar_t *MU = wiz ? L"VigieInstallationUnique" : L"VigieInstanceUnique", *CL = wiz ? L"VigieSetupWnd" : L"VigieWnd";
    HANDLE mu = CreateMutexW(0, TRUE, MU);
    for (int i = 0; GetLastError() == ERROR_ALREADY_EXISTS; i++) { // on relaunch, give the old instance time to close
        if (i < (wcsstr(cmd, L"--relance") ? 15 : 1)) {
            if (mu) CloseHandle(mu);
            Sleep(100);
            SetLastError(0);
            mu = CreateMutexW(0, TRUE, MU);
            continue;
        }
        if (HWND o = FindWindowW(CL, 0)) {
            ShowWindow(o, SW_RESTORE);
            SetForegroundWindow(o);
        }
        return 0;
    }
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = proc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(0, IDC_ARROW);
    wc.lpszClassName = CL;
    wc.hIcon = wc.hIconSm = LoadIconW(hi, MAKEINTRESOURCEW(1));
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassExW(&wc);
    hw = CreateWindowExW(0, wc.lpszClassName, L"Vigie",
                         wiz ? WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX : WS_OVERLAPPEDWINDOW, CW_USEDEFAULT,
                         CW_USEDEFAULT, 1200, 780, 0, 0, hi, 0);
    dpi = ImGui_ImplWin32_GetDpiScaleForHwnd(hw);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(hw, MONITOR_DEFAULTTONEAREST), &mi);
    int ww = min((int)S(wiz ? 660 : 1240), (int)(mi.rcWork.right - mi.rcWork.left)),
        wh = min((int)S(wiz ? 520 : 800), (int)(mi.rcWork.bottom - mi.rcWork.top));
    SetWindowPos(hw, 0, (mi.rcWork.left + mi.rcWork.right - ww) / 2, (mi.rcWork.top + mi.rcWork.bottom - wh) / 2, ww, wh,
                 SWP_NOZORDER);
    if (!mkDev()) {
        if (forTm && RealTaskmgr()) return 1;
        MessageBoxW(0, L"Impossible d'initialiser l'affichage (DirectX 11).", L"Vigie", MB_ICONERROR);
        return 1;
    }
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = 0;
    ImGui::GetIO().LogFilename = 0;
    ImGui_ImplWin32_Init(hw);
    ImGui_ImplDX11_Init(dev, ctx);
    fonts();
    ready = true;
    HANDLE ev = CreateEventW(0, FALSE, FALSE, 0);
    if (!wiz) SysStart(ev);
    ShowWindow(hw, SW_SHOWDEFAULT);
    UpdateWindow(hw);
    evUi = ev;
    if (!wiz) BoostRecover();
    loadCfg();
    if (wiz) {
        wWas = IsInstalled();
        if (wWas) {
            oDesk = HasDesk();
            oPin = IsPinned();
            oRepl = IsReplacing();
        }
    } else {
        histLoad();
        DragAcceptFiles(hw, TRUE);
        for (UINT u : {0x0233u, 0x0049u, 0x004Au, WM_ME})
            ChangeWindowMessageFilterEx(hw, u, MSGFLT_ALLOW, 0);
    }
    if (wiz == 1) SetWindowTextW(hw, W16(tr("Installer Vigie")).c_str());
    for (bool run = true; run;) {
        MSG m;
        while (PeekMessageW(&m, 0, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                run = false;
                break;
            }
            TranslateMessage(&m);
            DispatchMessageW(&m);
            frames = max(frames, 5);
        }
        if (!run) break;
        if (auto s = SysTake()) {
            ingest(s);
            gamerTick();
        }
        if (fontDirty) {
            fontDirty = false;
            fonts();
            ImGui_ImplDX11_InvalidateDeviceObjects();
            frames = max(frames, 3);
        }
        if (!dropped.empty() && snap) {
            string f = dropped;
            dropped.clear();
            doExe(f);
        }
        if (wantCsv) {
            wantCsv = false;
            exportCsv();
            frames = max(frames, 5);
        }
        if (pickExe) {
            pickExe = false;
            browseExe();
            frames = max(frames, 5);
        }
        if (frames > 0 && !IsIconic(hw)) {
            frames--;
            frame();
        } else {
            DWORD r =
                MsgWaitForMultipleObjectsEx(1, &ev, ImGui::GetIO().WantTextInput ? 300 : 5000, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            if (r == WAIT_TIMEOUT) frames = 1;
        }
    }
    ready = false;
    ShowWindow(hw, SW_HIDE);
    if (!wiz) {
        histSave();
        RevertHz();
        if (boost) {
            BoostOff();
            restoreAll();
        }
        SysStop();
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    rmDev();
    return 0;
}
