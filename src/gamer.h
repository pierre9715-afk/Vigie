// Gaming tab (included by main.cpp)
#define DEMO_FG false
#include "specs.h"
#include <thread>
#include <mutex>
static int tab = 0;
static string bgMsg;
static bool bgOk = true, bgNew = false, svRdy = false;
static vector<Svc> svNew;
static HANDLE evUi;
static HwInfo hwi;
static bool hwOk = false;
static double hwAt = -100;
static vector<Row> gvis;
static vector<string> gorder;
static bool gfrozen = false, gforce = true;
static map<string, bool> choice;
static bool choiceLoaded = false;
static bool boost = false;
static BoostOpt bopt;
static BoostRes bres;
static map<DWORD, uint64_t> lowered;
static string gameKey, gameName;
static bool closing = false;
static mutex gmx;
static bool closeDone = false;
static CloseRes closeRes;
static char gq[96];
static string gqDone;
static double gqAt = 0;
static bool searching = false, loading = false, haveHits = false;
static vector<GameHit> hits;
static string netErr;
static GameInfo ginfo;
static bool haveInfo = false;
static int toGame = 0;
static bool pickExe = false;
static string dropped;
static ExeInfo exe;
static bool haveExe = false, exeBusy = false, eRdy = false;
static ExeInfo eExe;
static GameInfo eInfo;
static vector<GameHit> eHits;
static int genE = 0, eGen = 0;
static int mState = 0;
static vector<Sample> mS;
static int mGone = 0;
static double mT0 = 0;
static Measure mRes;
static double mLive = 0; // 1 waiting, 2 measuring, 3 done
static int fx = 0, fxHz = 0;
static bool fxOpen = false;
static double fxT = 0;
static vector<Row> fxRows; // 1 close, 2 BIOS, 3 keep the refresh rate
static int genS = 0, genD = 0;
static bool sRdy = false, dRdy = false;
static vector<GameHit> sHits;
static string sErr;
static GameInfo dInfo;
static int sGen = 0, dGen = 0;
enum Tag { T_NONE, T_REC, T_UNSAVED, T_LAUNCH, T_PERIPH, T_GAME };
static void rowTip(const Row &r) {
    if (r.idx.empty() || r.idx[0] >= (int)snap->procs.size()) return;
    auto &p = snap->procs[r.idx[0]];
    bool sv = true;
    for (int i : r.idx)
        if (snap->procs[i].session) sv = false;
    progTip(r.key, r.title, p.name, r.path, p.company, r.idx.size() == 1 ? p.services : "", sv, r.key == gameKey);
}
static bool inl(const string &n, initializer_list<const char *> l) {
    for (auto p : l)
        if (n.compare(0, strlen(p), p) == 0) return true;
    return false;
}
static string exeOf(const Row &r) { return low(snap->procs[r.idx[0]].name); }
static bool essential(const string &n) {
    return inl(n, {"vigie",
                   "demo.exe",
                   "nvcontainer",
                   "nvdisplay",
                   "nvidia ",
                   "nvsphelper",
                   "amdrs",
                   "radeonsoftware",
                   "amdow",
                   "atie",
                   "cncmd",
                   "rtk",
                   "realtek",
                   "nahimic",
                   "msmpeng",
                   "nissrv",
                   "securityhealth",
                   "mpdefender",
                   "avast",
                   "avg",
                   "avp",
                   "bdagent",
                   "bdservice",
                   "ekrn",
                   "egui",
                   "mbam",
                   "malwarebytes",
                   "norton",
                   "mcafee",
                   "vgc",
                   "vgtray",
                   "easyanticheat",
                   "beservice",
                   "faceit",
                   "audiodg",
                   "voicemeeter",
                   "msedgewebview2",
                   "conhost",
                   "igfx",
                   "igcc",
                   "intelcphds",
                   "sihost",
                   "ctfmon",
                   "explorer",
                   "taskhost",
                   "runtimebroker"});
}
static int tagOf(const Row &r) {
    string n = exeOf(r);
    if (r.key == gameKey) return T_GAME;

    if (inl(n, {"reaper",   "photoshop", "illustrator",    "blender", "winword",      "excel",   "powerpnt",   "code.exe",
                "devenv",   "notepad",   "audacity",       "fl64",    "fl.exe",       "ableton", "cubase",     "krita",
                "gimp",     "resolve",   "adobe premiere", "afterfx", "indesign",     "soffice", "obs64",      "lightburn",
                "inkscape", "onenote",   "figma",          "unity",   "unrealeditor", "godot",   "studio one", "bitwig"}))
        return T_UNSAVED;
    if (inl(n, {"steam", "epicgames", "battle.net", "riotclient", "eadesktop", "origin", "upc.exe", "ubisoftconnect",
                "galaxyclient", "rockstar"}))
        return T_LAUNCH;
    if (inl(n, {"lghub", "razer", "corsair", "icue", "steelseries", "armourycrate", "logioptions", "focusrite", "asio",
                "wootility", "dualsense", "ds4windows"}))
        return T_PERIPH;
    if (inl(n, {"chrome",        "msedge.exe",  "firefox",
                "opera",         "brave",       "vivaldi",
                "arc.exe",       "onedrive",    "dropbox",
                "googledrivefs", "icloud",      "megasync",
                "spotify",       "deezer",      "ms-teams",
                "teams",         "slack",       "skype",
                "whatsapp",      "telegram",    "creative cloud",
                "ccxprocess",    "cclibrary",   "adobe",
                "acrotray",      "coresync",    "phoneexperiencehost",
                "yourphone",     "widgets",     "msedgeupdate",
                "wallpaper32",   "wallpaper64", "lively",
                "itunes",        "applemusic",  "qbittorrent",
                "utorrent",      "zoom",        "notion",
                "evernote",      "olk",         "outlook",
                "hxoutlook",     "cortana",     "gamebar",
                "copilot",       "grammarly",   "ccleaner"}))
        return T_REC;
    return T_NONE;
}
static wstring choicePath() {
    auto d = AppDir();
    return d.empty() ? L"" : d + L"\\choix.txt";
}
static void loadChoice() {
    choiceLoaded = true;
    FILE *f = _wfopen(choicePath().c_str(), L"rb");
    if (!f) return;
    char b[300];
    while (fgets(b, 300, f)) {
        string s = b;
        while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
            s.pop_back();
        size_t e = s.rfind('=');
        if (e != string::npos) choice[s.substr(0, e)] = s.substr(e + 1) == "1";
    }
    fclose(f);
}
static void saveChoice() {
    FILE *f = _wfopen(choicePath().c_str(), L"wb");
    if (!f) return;
    for (auto &c : choice)
        fprintf(f, "%s=%d\n", c.first.c_str(), c.second);
    fclose(f);
}
static bool wanted(const Row &r) {
    int t = tagOf(r);
    if (t == T_GAME) return false;
    auto i = choice.find(exeOf(r));
    return i != choice.end() ? i->second : t == T_REC;
}
static double weight(const Row &r) {
    return (double)r.ram / max<uint64_t>(1, snap->ramTotal) + (snap->vramTotal ? (double)r.vram / snap->vramTotal : 0) +
           r.cpu / 100 + r.gpu / 100;
}
static bool closable(const Row &r) {
    if (r.critical || r.windows || essential(exeOf(r))) return false;
    for (int i : r.idx)
        if (snap->procs[i].session != 0) return true;
    return false;
}
static void gRefresh() {
    if (!choiceLoaded) loadChoice();
    gvis.clear();
    for (auto &r : rowsG)
        if (closable(r)) gvis.push_back(r);
    sort(gvis.begin(), gvis.end(), [](const Row &a, const Row &b) {
        double x = weight(a), y = weight(b);
        return x != y ? x > y : a.key < b.key;
    });
    if (gfrozen && !gforce) {
        unordered_map<string, int> o;
        for (int i = 0; i < (int)gorder.size(); i++)
            o[gorder[i]] = i;
        stable_sort(gvis.begin(), gvis.end(), [&](const Row &a, const Row &b) {
            auto x = o.find(a.key), y = o.find(b.key);
            return (x == o.end() ? 1 << 30 : x->second) < (y == o.end() ? 1 << 30 : y->second);
        });
    }
    gforce = false;
    gorder.clear();
    for (auto &r : gvis)
        gorder.push_back(r.key);
}
static void restoreAll() {
    for (auto &l : lowered)
        Restore(l.first, l.second);
    lowered.clear();
}
static bool ofGame(const Proc &p) {
    if (p.path.empty() || p.pid == GetCurrentProcessId()) return false;
    string a = low(p.path), q = low(exe.root) + "\\";
    return a == low(exe.path) || (!exe.wide && a.compare(0, q.size(), q) == 0);
}
static void mStop() {
    if (mState == 2 || mState == 1) {
        mRes = summarize(mS);
        mState = mState == 2 ? 3 : 0;
        SysFps(false);
        SysInterval(RMS[rate]);
        frames = max(frames, 10);
    }
}
static void mStart(bool launch) {
    mS.clear();
    mGone = 0;
    mState = 1;
    mT0 = ImGui::GetTime();
    mLive = 0;
    SysFps(true);
    SysInterval(1000);
    if (paused) {
        paused = false;
        SysPause(false);
    }
    if (launch) {
        string t = exe.appid && low(exe.path).find("\\steamapps\\") != string::npos ? "steam://rungameid/" + to_string(exe.appid)
                                                                                    : exe.path;
        size_t i = exe.path.find_last_of('\\');
        if (!OpenAsUser(t, i == string::npos ? "" : exe.path.substr(0, i))) {
            mStop();
            say("Impossible de lancer ce jeu", true);
        }
    }
}
static void mTick(DWORD fg) {
    if (mState != 1 && mState != 2) return;
    bool any = false, front = false;
    double f = 0, g = 0;
    for (auto &p : snap->procs)
        if (ofGame(p)) {
            any = true;
            if (p.pid == fg || DEMO_FG) front = true;
            f = max(f, p.fps);
            g += p.gpu;
        }
    if (!any) {
        if (mState == 2 && ++mGone >= 4)
            mStop();
        else if (mState == 1 && ImGui::GetTime() - mT0 > 180) {
            mStop();
            say("Le jeu n'a pas démarré, mesure annulée", true);
        }
        return;
    }
    mGone = 0;
    mState = 2;
    for (auto &r : rowsG)
        if (!r.path.empty() && ofGame(snap->procs[r.idx[0]]) && (gameKey.empty() || r.gpu >= 5)) {
            gameKey = r.key;
            gameName = exe.name;
        }
    if (front && (f > 1 || g >= 5)) {
        mLive = f;
        Sample s;
        s.fps = f;
        s.gpu = snap->gpu;
        s.cpu = snap->cpu;
        s.ram = 100.0 * snap->ramUsed / max<uint64_t>(1, snap->ramTotal);
        s.vram = snap->vramTotal ? 100.0 * snap->vramUsed / snap->vramTotal : 0;
        mS.push_back(s);
        if (mS.size() > 7200) mS.erase(mS.begin());
    }
}
// on every sample: spot the game and, while Max FPS is on, push the rest back
static void gamerTick() {
    DWORD fg = 0;
    if (HWND w = GetForegroundWindow()) GetWindowThreadProcessId(w, &fg);
    gameKey.clear();
    gameName.clear();
    double best = 20;
    for (auto &r : rowsG) {
        string n = exeOf(r);
        if (!closable(r) || tagOf(r) == T_REC || tagOf(r) == T_UNSAVED || inl(n, {"discord"})) continue;
        if (r.gpu > best) {
            best = r.gpu;
            gameKey = r.key;
            gameName = r.title;
        }
    }
    mTick(fg);
    if (!boost || !bopt.background) {
        if (!lowered.empty()) restoreAll();
        return;
    }
    map<DWORD, uint64_t> keep;
    for (auto &r : rowsG) {
        bool front = false;
        for (int i : r.idx)
            if (snap->procs[i].pid == fg) front = true;
        string n = exeOf(r);
        bool low_ = closable(r) && !front && r.key != gameKey && tagOf(r) != T_PERIPH && tagOf(r) != T_LAUNCH &&
                    !inl(n, {"obs", "discord", "teamspeak", "ts3client", "mumble", "streamlabs", "medal", "reaper"});
        if (low_)
            for (int i : r.idx) {
                auto &p = snap->procs[i];
                if (p.session) keep[p.pid] = p.ctime;
            }
    }
    for (auto i = lowered.begin(); i != lowered.end();)
        if (!keep.count(i->first) || keep[i->first] != i->second) {
            Restore(i->first, i->second);
            i = lowered.erase(i);
        } else
            ++i;
    for (auto &k : keep)
        if (!lowered.count(k.first) && Lower(k.first, k.second)) lowered[k.first] = k.second;
}
static void setBoost(bool on) {
    if (on == boost) return;
    boost = on;
    if (on) {
        bres = BoostOn(bopt);
        say("FPS max activé");
    } else {
        BoostOff();
        restoreAll();
        bres = BoostRes();
        say("FPS max coupé, réglages remis comme avant");
    }
    if (snap) gamerTick();
}
static void closeRows(const vector<Row> &rows) {
    vector<CloseItem> v;
    for (auto &r : rows) {
        CloseItem c;
        c.title = r.title;
        for (int i : r.idx)
            if (snap->procs[i].session) c.p.push_back({snap->procs[i].pid, snap->procs[i].ctime});
        v.push_back(c);
    }
    if (v.empty()) return;
    closing = true;
    thread([v] {
        auto r = CloseApps(v);
        {
            lock_guard<mutex> l(gmx);
            closeRes = r;
            closeDone = true;
        }
        SetEvent(evUi);
    }).detach();
}
static void startClose() {
    vector<Row> v;
    for (auto &r : gvis)
        if (wanted(r)) v.push_back(r);
    closeRows(v);
}
static string urlenc(const string &s) {
    string r;
    char b[4];
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.')
            r += c;
        else {
            snprintf(b, 4, "%%%02X", c);
            r += b;
        }
    }
    return r;
}
static void doSearch() {
    string q = gq;
    gqDone = q;
    netErr.clear();
    int g = ++genS;
    if (q.size() < 2) {
        searching = false;
        haveHits = false;
        hits.clear();
        return;
    }
    searching = true;
    thread([q, g] {
        string e, j = HttpGet("store.steampowered.com", "/api/storesearch/?term=" + urlenc(q) + "&l=french&cc=FR", e);
        auto h = e.empty() ? parseSearch(j) : vector<GameHit>();
        {
            lock_guard<mutex> l(gmx);
            if (g >= sGen) {
                sGen = g;
                sHits = h;
                sErr = e;
                sRdy = true;
            }
        }
        SetEvent(evUi);
    }).detach();
}
static void doDetails(const GameHit &h) {
    toGame = 3;
    haveInfo = false;
    ginfo = GameInfo();
    ginfo.name = h.name;
    int g = ++genD;
    if (h.id < 0) {
        ginfo = builtinInfo(h.id);
        haveInfo = true;
        loading = false;
        return;
    }
    loading = true;
    long id = h.id;
    string nm = h.name;
    thread([id, g, nm] {
        string e,
            j = HttpGet("store.steampowered.com", "/api/appdetails?appids=" + to_string(id) + "&l=english&filters=basic", e);
        GameInfo i;
        if (e.empty())
            i = parseDetails(j, id);
        else
            i.err = e;
        i.name = nm;
        {
            lock_guard<mutex> l(gmx);
            if (g >= dGen) {
                dGen = g;
                dInfo = i;
                dRdy = true;
            }
        }
        SetEvent(evUi);
    }).detach();
}
static void doExe(string path) {
    if (mState == 1 || mState == 2) mStop();
    if (path.size() > 4 && low(path.substr(path.size() - 4)) == ".lnk") {
        IShellLinkW *k = nullptr;
        if (SUCCEEDED(CoCreateInstance(CLSID_ShellLink, 0, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&k)))) {
            IPersistFile *f = nullptr;
            if (SUCCEEDED(k->QueryInterface(IID_PPV_ARGS(&f)))) {
                wchar_t w[1024] = L"";
                if (SUCCEEDED(f->Load(W16(path).c_str(), STGM_READ)) && k->GetPath(w, 1024, 0, 0) == S_OK && *w) path = U8(w);
                f->Release();
            }
            k->Release();
        }
    }
    string e4 = path.size() > 4 ? low(path.substr(path.size() - 4)) : "";
    if (e4 == ".url") {
        wchar_t w[512];
        GetPrivateProfileStringW(L"InternetShortcut", L"URL", L"", w, 512, W16(path).c_str());
        string u = U8(w);
        size_t i = u.find("rungameid/");
        long id = i == string::npos ? 0 : atol(u.c_str() + i + 10);
        if (id > 0) {
            haveExe = false;
            mState = 0;
            size_t b = path.find_last_of('\\');
            doDetails({path.substr(b + 1, path.size() - b - 5), id});
        } else
            say("Ce raccourci ne mène pas à un jeu Steam, choisis plutôt le .exe", true);
        return;
    }
    if (e4 != ".exe") {
        say("Choisis le fichier .exe du jeu", true);
        return;
    }
    int g = ++genE;
    exeBusy = true;
    haveExe = haveInfo = loading = false;
    mState = 0;
    genD++;
    thread([path, g] {
        ExeInfo x = IdentifyExe(path);
        GameInfo i;
        vector<GameHit> h;
        if (x.ok) {
            auto b = builtinSearch(x.name);
            int m = bestMatch(x.name, b);
            if (!x.appid && m >= 0)
                i = builtinInfo(b[m].id);
            else {
                string e;
                if (!x.appid) {
                    string j =
                        HttpGet("store.steampowered.com", "/api/storesearch/?term=" + urlenc(x.name) + "&l=french&cc=FR", e);
                    h = parseSearch(j);
                    m = bestMatch(x.name, h);
                    if (m >= 0) x.appid = -h[m].id;
                }
                long id = x.appid < 0 ? -x.appid : x.appid;
                if (id && e.empty()) {
                    string j = HttpGet("store.steampowered.com",
                                       "/api/appdetails?appids=" + to_string(id) + "&l=english&filters=basic", e);
                    if (e.empty()) {
                        i = parseDetails(j, id);
                        if (!i.name.empty() && (x.appid > 0 || i.ok)) x.name = i.name;
                    }
                }
                if (!e.empty()) i.err = e;
            }
            if (x.appid < 0) x.appid = 0;
        } // matched by name only: launch the .exe, not Steam
        {
            lock_guard<mutex> l(gmx);
            if (g >= eGen) {
                eGen = g;
                eExe = x;
                eInfo = i;
                eHits = h;
                eRdy = true;
            }
        }
        SetEvent(evUi);
    }).detach();
}
static void browseExe() {
    wchar_t f[2048] = L"";
    OPENFILENAMEW o{sizeof o};
    o.hwndOwner = hw;
    o.lpstrFile = f;
    o.nMaxFile = 2048;
    wstring fl = W16(tr("Jeux (.exe, raccourcis)")) + wstring(L"\0*.exe;*.lnk;*.url\0", 20) + L'\0',
            ti = W16(tr("Choisis le .exe du jeu"));
    o.lpstrFilter = fl.c_str();
    o.lpstrTitle = ti.c_str();
    o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
    if (GetOpenFileNameW(&o)) doExe(U8(f));
}
static void pollAsync() {
    lock_guard<mutex> l(gmx);
    if (eRdy) {
        eRdy = false;
        if (eGen == genE) {
            exeBusy = false;
            if (!eExe.ok)
                say(eExe.err, true);
            else {
                exe = eExe;
                haveExe = true;
                ginfo = eInfo;
                ginfo.name = exe.name;
                haveInfo = true;
                toGame = 3;
                hits = eHits;
                haveHits = false;
                netErr.clear();
            }
        }
    }
    if (sRdy) {
        sRdy = false;
        if (sGen == genS) {
            searching = false;
            hits = builtinSearch(gqDone);
            for (auto &h : sHits)
                hits.push_back(h);
            if (hits.size() > 7) hits.resize(7);
            netErr = sErr;
            haveHits = true;
        }
    }
    if (dRdy) {
        dRdy = false;
        if (dGen == genD) {
            loading = false;
            ginfo = dInfo;
            haveInfo = true;
        }
    }
    if (closeDone) {
        closeDone = false;
        closing = false;
        auto &r = closeRes;
        string s = to_string(r.closed) + (r.closed > 1 ? " programmes fermés" : " programme fermé");
        if (r.freedMb > 50) s += ", " + bytes(r.freedMb * 1048576) + " de RAM libérés";
        if (!r.waiting.empty())
            s += "  ·  " + r.waiting[0] +
                 (r.waiting.size() > 1 ? " et " + to_string(r.waiting.size() - 1) + " autre(s) attendent" : " attend") +
                 " ta réponse";
        if (!r.failed.empty()) s += "  ·  échec : " + r.failed[0];
        say(s, !r.failed.empty());
        toastT += 6;
    }
}
static void check(ImDrawList *d, V c, bool on, bool h, float n) {
    if (on) {
        d->AddRectFilled(c, V(c.x + n, c.y + n), CD, RR(4));
        V k[] = {V(c.x + n * .24f, c.y + n * .52f), V(c.x + n * .43f, c.y + n * .7f), V(c.x + n * .77f, c.y + n * .32f)};
        d->AddPolyline(k, 3, ::on(CD), 0, S(2));
    } else
        d->AddRect(c, V(c.x + n, c.y + n), h ? MUT : DIM, RR(4), 0, S(1.2f));
}
static vector<string> wrapR(ImFont *f, float w, const string &s) {
    vector<string> r{""};
    for (auto &k : splitS(s, " ")) {
        string t = r.back().empty() ? k : r.back() + " " + k;
        if (!r.back().empty() && tw(f, t) > w)
            r.push_back(k);
        else
            r.back() = t;
    }
    return r;
}
static float paraH(ImFont *f, float w, const string &s) {
    if (rtl) return wrapR(f, w, tr(s)).size() * f->FontSize;
    return f->CalcTextSizeA(f->FontSize, FLT_MAX, w, disp(s).c_str()).y;
}
static float para(ImDrawList *d, ImFont *f, float x, float y, float w, ImU32 c, const string &s) {
    if (rtl) {
        auto v = wrapR(f, w, tr(s));
        for (auto &l : v) {
            string z = disp(l);
            d->AddText(f, f->FontSize, V(floorf(x), floorf(y)), c, z.c_str());
            y += f->FontSize;
        }
        return v.size() * f->FontSize;
    }
    string z = disp(s);
    d->AddText(f, f->FontSize, V(floorf(x), floorf(y)), c, z.c_str(), 0, w);
    return paraH(f, w, s);
}
// ---------- left column ----------
static void closePanel(V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, b, PANEL, RR(10));
    brd(d, a, b);
    float L = a.x + S(16), R = b.x - S(16), y = a.y + S(14);
    int n = 0;
    double ram = 0, vr = 0;
    for (auto &r : gvis)
        if (wanted(r)) {
            n++;
            ram += r.ram;
            vr += r.vram;
        }
    text(d, fH, L, y - S(1), TXT, "Programmes à fermer");
    float bw = 0;
    V p(R - S(74), y - S(3));
    if (btn("none", "Aucun", p, S(30), B1, B2, TXT, &bw, true, S(74))) {
        for (auto &r : gvis)
            choice[exeOf(r)] = false;
        saveChoice();
    }
    if (btn("rec", "Conseillés", V(p.x - S(104), p.y), S(30), B1, B2, TXT, 0, true, S(98))) {
        for (auto &r : gvis)
            choice.erase(exeOf(r));
        saveChoice();
    }
    y += S(34);
    text(d, fS, L, y, MUT, fit(fS, "Windows, pilotes, antivirus et anti-triche sont déjà exclus. Tes choix sont gardés.", R - L));
    y += S(26);
    const float cw[] = {S(84), S(84), S(62)};
    const char *ct[] = {"RAM", "VRAM", "CPU"};
    float sb = S(12), x = b.x - sb - S(12);
    float xr[3];
    for (int i = 2; i >= 0; i--) {
        xr[i] = x;
        textR(d, fS, x, y, MUT, ct[i]);
        x -= cw[i];
    }
    y += S(20);
    d->AddLine(V(a.x + 1, y), V(b.x - 1, y), LINE);
    float fy = b.y - S(58);
    ImGui::SetCursorScreenPos(V(a.x + 1, y + 1));
    ImGui::BeginChild("cl", V(b.x - a.x - 2, fy - y - 1));
    auto *w = ImGui::GetWindowDrawList();
    gfrozen = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    float rh = S(42);
    if (gvis.empty()) {
        string m = "Rien à fermer, ton PC est déjà prêt.";
        text(w, fB, a.x + (b.x - a.x - tw(fB, m)) / 2, y + S(60), MUT, m);
    }
    ImGuiListClipper cl;
    cl.Begin((int)gvis.size(), rh);
    while (cl.Step())
        for (int i = cl.DisplayStart; i < cl.DisplayEnd; i++) {
            auto &r = gvis[i];
            V p = ImGui::GetCursorScreenPos();
            float X = b.x - sb;
            ImGui::PushID(r.key.c_str());
            bool on = wanted(r);
            int t = tagOf(r);
            if (ImGui::InvisibleButton("r", V(X - p.x, rh)) && t != T_GAME) {
                choice[exeOf(r)] = !on;
                saveChoice();
            }
            bool h = ImGui::IsItemHovered();
            ImGui::PopID();
            if (h) rowTip(r);
            if (h && t != T_GAME) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (h) w->AddRectFilled(V(p.x + S(4), p.y + 1), V(X - 1, p.y + rh - 1), HOVER, RR(6));
            if (t != T_GAME) check(w, V(L, p.y + (rh - S(16)) / 2), on, h, S(16));
            icon(w, r, V(L + S(28), p.y + (rh - S(20)) / 2), false);
            float tx = L + S(58), mw = x - tx - S(4);
            text(w, fB, tx, p.y + S(4), TXT, fit(fB, r.title, mw));
            static const char *TT[] = {"",
                                       "Conseillé",
                                       "À toi de voir : vérifie que ton travail est enregistré",
                                       "Lanceur : à garder si ton jeu passe par lui",
                                       "Gère tes périphériques : à garder en général",
                                       "Jeu détecté : gardé"};
            string s = TT[t];
            if (s.empty()) s = r.sub;
            text(w, fS, tx, p.y + S(22), t == T_REC ? CD : t == T_UNSAVED ? CV : t == T_GAME ? CR : DIM, fit(fS, s, mw));
            float ty = p.y + (rh - fB->FontSize) / 2;
            string v[] = {bytes((double)r.ram), snap->gpuOk ? bytes((double)r.vram) : "–", pct(r.cpu)};
            for (int k = 0; k < 3; k++)
                textR(w, fB, xr[k], ty, v[k] == "0" || v[k] == "0 %" || v[k] == "–" ? DIM : TXT, v[k]);
        }
    ImGui::EndChild();
    d->AddLine(V(a.x + 1, fy), V(b.x - 1, fy), LINE);
    float bh = S(36), by = fy + S(11);
    string bt = closing ? "Fermeture…" : n ? "Fermer la sélection (" + to_string(n) + ")" : "Rien de coché";
    float W = S(210);
    if (btn("go", bt, V(R - W, by), bh, n && !closing ? ACC : B1, ACCH, C(255, 255, 255), 0, n && !closing, W)) startClose();
    string s = n ? "Libère environ " + bytes(ram) + " de RAM" + (vr > 1e7 ? " et " + bytes(vr) + " de VRAM" : "") : "";
    text(d, fS, L, by + (bh - fS->FontSize) / 2, MUT, fit(fS, s, R - W - L - S(12)));
}
// ---------- fixes ----------
static void askFree(int k) {
    fxRows.clear();
    for (auto &r : gvis)
        if ((tagOf(r) == T_REC || wanted(r)) && r.key != gameKey && r.val(k) > (k == K_CPU ? .5 : 20e6)) fxRows.push_back(r);
    sort(fxRows.begin(), fxRows.end(), [k](const Row &a, const Row &b) { return a.val(k) > b.val(k); });
    if (fxRows.empty()) {
        say("Rien de conseillé à fermer : coche toi-même dans la liste");
        return;
    }
    fx = 1;
    fxHz = k;
    fxOpen = true;
}
static void askHz(int hz) {
    if (!SetHz(hz)) {
        say("L'écran a refusé " + to_string(hz) + " Hz", true);
        return;
    }
    fx = 3;
    fxHz = hz;
    fxT = ImGui::GetTime();
    fxOpen = true;
}
static void fixModal() {
    if (fxOpen) {
        ImGui::OpenPopup("##fix");
        fxOpen = false;
    }
    auto &io = ImGui::GetIO();
    float W = S(440);
    int n = min<int>(6, (int)fxRows.size());
    float H = fx == 1 ? S(134) + n * S(23) + (fxRows.size() > 6 ? S(23) : 0) : fx == 2 ? S(246) : S(150);
    ImGui::SetNextWindowPos(V(floorf((io.DisplaySize.x - W) / 2), floorf((io.DisplaySize.y - H) * .4f)));
    ImGui::SetNextWindowSize(V(W, H));
    if (!ImGui::BeginPopupModal("##fix", 0,
                                ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                    ImGuiWindowFlags_NoSavedSettings))
        return;
    auto *d = ImGui::GetWindowDrawList();
    V p = ImGui::GetWindowPos();
    float L = p.x + S(20), R = p.x + W - S(20), y = p.y + S(18);
    string yes, no = "Annuler";
    if (fx == 1) {
        text(d, fH, L, y, TXT,
             fxHz == K_VRAM  ? "Libérer de la VRAM ?"
             : fxHz == K_CPU ? "Soulager le processeur ?"
                             : "Libérer de la RAM ?");
        y += S(36);
        for (int i = 0; i < n; i++) {
            auto &r = fxRows[i];
            string v = fxHz == K_CPU ? pct(r.cpu) : bytes(r.val(fxHz));
            textR(d, fB, R, y, MUT, v);
            text(d, fB, L, y, TXT, fit(fB, r.title, R - L - S(90)));
            y += S(23);
        }
        if (fxRows.size() > 6) text(d, fS, L, y, DIM, "+ " + to_string(fxRows.size() - 6) + " autres");
        yes = "Fermer " + string(fxRows.size() > 1 ? "ces programmes" : "ce programme");
    } else if (fx == 2) {
        text(d, fH, L, y, TXT, "Redémarrer dans le BIOS ?");
        y += S(34);
        y += para(d, fB, L, y, R - L, MUT,
                  "Windows ne peut pas activer XMP / EXPO lui-même, ça se fait dans le BIOS. Vigie t'y emmène directement.") +
             S(10);
        y += para(d, fB, L, y, R - L, TXT,
                  "Là-bas : active « XMP », « EXPO » ou « DOCP », puis F10 pour enregistrer. Si le PC devient instable, "
                  "remets-le sur Auto.");
        y += S(10);
        text(d, fB, L, y, CV, "Enregistre ton travail avant.");
        yes = "Redémarrer";
    } else {
        int left = (int)ceil(15 - (ImGui::GetTime() - fxT));
        text(d, fH, L, y, TXT, "Garder " + to_string(fxHz) + " Hz ?");
        text(d, fB, L, y + S(34), MUT, "Retour à l'ancien réglage dans " + to_string(max(0, left)) + " s.");
        yes = "Garder";
        no = "Revenir";
        frames = max(frames, 3);
    }
    float bw = (W - S(50)) / 2, by = p.y + H - S(54);
    bool b = btn("no", no, V(L, by), S(34), B1, B2, TXT, 0, true, bw) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
             (fx == 3 && ImGui::GetTime() - fxT > 15),
         a = btn("ok", yes, V(L + bw + S(10), by), S(34), ACC, ACCH, C(255, 255, 255), 0, true, bw);
    if (a) {
        if (fx == 1)
            closeRows(fxRows);
        else if (fx == 2) {
            string e;
            if (RebootBios(e))
                say("Redémarrage vers le BIOS…");
            else
                say("Redémarrage impossible : " + e, true);
        } else {
            bool k = KeepHz(fxHz);
            say(k ? "Écran réglé sur " + to_string(fxHz) + " Hz" : "Réglage non enregistré par Windows", !k);
            hwAt = -100;
        }
    } else if (b && fx == 3) {
        RevertHz();
        hwAt = -100;
    }
    if (a || b) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}
// ---------- right column ----------
static void rightCol(V a, V b) {
    ImGui::SetCursorScreenPos(a);
    ImGui::BeginChild("rc", V(b.x - a.x, b.y - a.y));
    auto *d = ImGui::GetWindowDrawList();
    V o = ImGui::GetCursorScreenPos();
    float X0 = a.x, X1 = b.x - S(12), L = X0 + S(16), R = X1 - S(16), y = o.y;
    static float h1 = S(300), h2 = S(300);
    // Max FPS
    d->AddRectFilled(V(X0, y), V(X1, y + h1), PANEL, RR(10));
    d->AddRect(V(X0, y), V(X1, y + h1), boost ? A(CR, .75f) : LINE, RR(10), 0, boost ? S(1.5f) : 1);
    float y0 = y;
    y += S(14);
    text(d, fH, L, y + S(3), TXT, "FPS max");
    if (btn("boost", boost ? "Désactiver" : "Activer", V(R - S(120), y), S(34), boost ? B1 : GRN, boost ? B2 : GRNH,
            C(255, 255, 255), 0, true, S(120)))
        setBoost(!boost);
    y += S(30);
    text(d, fS, L, y, boost ? CR : MUT,
         boost ? (gameName.empty() ? "Actif, aucun jeu détecté pour l'instant" : fit(fS, "Actif sur " + gameName, R - L - S(130)))
               : "Tout est remis comme avant à l'arrêt.");
    y += S(30);
    struct It {
        const char *t, *s;
        bool *v;
        int r;
    } it[] = {{"Alimentation haute performance", "Le processeur ne ralentit plus pour économiser", &bopt.power, bres.power},
              {"Mettre le reste en retrait", "Le jeu passe devant les programmes de fond", &bopt.background,
               boost && bopt.background ? 1 : 0},
              {"Mode Jeu de Windows", "Évite les installations de pilotes en pleine partie", &bopt.gameMode, bres.gameMode},
              {"Couper l'enregistrement Xbox", "Arrête la capture vidéo en arrière-plan", &bopt.dvr, bres.dvr}};
    for (int i = 0; i < 4; i++) {
        bool h = false;
        ImGui::PushID(i);
        if (!boost) {
            if (hit("o", V(L, y), V(R, y + S(38)), &h)) *it[i].v = !*it[i].v;
        }
        ImGui::PopID();
        check(d, V(L, y + S(3)), *it[i].v, h, S(16));
        text(d, fB, L + S(28), y, *it[i].v ? TXT : MUT, it[i].t);
        string st, s = it[i].s;
        ImU32 sc = CR;
        if (boost && *it[i].v) {
            if (i == 1)
                st = to_string(lowered.size()) + " en retrait";
            else if (it[i].r == 1)
                st = "Fait";
            else if (it[i].r == 2)
                st = "Déjà bon";
            else {
                st = "Impossible ici";
                sc = CV;
            }
        }
        text(d, fS, L + S(28), y + S(20), DIM, fit(fS, s, R - L - S(28)));
        textR(d, fS, R, y + S(2), sc, st);
        y += S(44);
    }
    // advice
    d->AddLine(V(L, y), V(R, y), LINE);
    y += S(12);
    text(d, fM, L, y, TXT, "Ce qui limite ton PC");
    y += S(26);
    struct Ad {
        ImU32 c;
        string t;
        const char *b;
        function<void()> f;
    };
    vector<Ad> ad;
    double rp = snap->ramTotal ? 100.0 * snap->ramUsed / snap->ramTotal : 0,
           vp = snap->vramTotal ? 100.0 * snap->vramUsed / snap->vramTotal : 0;
    if (rp > 85)
        ad.push_back({CV, "RAM presque pleine (" + pct(rp) + ") : ferme ce qui ne sert pas.", "Libérer", [] { askFree(K_RAM); }});
    if (snap->gpuOk && vp > 90)
        ad.push_back({CV, "VRAM presque pleine (" + pct(vp) + ") : libère-la, puis baisse les textures si ça ne suffit pas.",
                      "Libérer", [] { askFree(K_VRAM); }});
    if (!gameName.empty() && snap->gpu > 95)
        ad.push_back({MUT, "Carte graphique à fond : baisse ombres et résolution, ou active DLSS / FSR dans le jeu.", 0, {}});
    else if (!gameName.empty() && snap->cpu > 85)
        ad.push_back({CV, "Processeur à fond : allège ce qui tourne derrière.", "Libérer", [] { askFree(K_CPU); }});
    if (hwOk) {
        if (hwi.hz > 1 && hwi.hzMax >= hwi.hz + 10)
            ad.push_back({CV, "Écran réglé sur " + to_string(hwi.hz) + " Hz alors qu'il monte à " + to_string(hwi.hzMax) + " Hz.",
                          "Corriger", [] { askHz(hwi.hzMax); }});
        if (hwi.battery) ad.push_back({CV, "Sur batterie : branche le chargeur, sinon les performances sont bridées.", 0, {}});
        if (hwi.sticks == 1)
            ad.push_back(
                {CV, "Une seule barrette de RAM : deux barrettes identiques donnent souvent plus de FPS (à acheter).", 0, {}});
        if (hwi.ramNow && hwi.ramMax >= hwi.ramNow + 200)
            ad.push_back({CV,
                          "RAM à " + to_string(hwi.ramNow) + " MT/s pour " + to_string(hwi.ramMax) +
                              " possibles : XMP ou EXPO est coupé." + string(IsUefi() ? "" : " À activer dans le BIOS."),
                          IsUefi() ? "Corriger" : 0, [] {
                              fx = 2;
                              fxOpen = true;
                          }});
    }
    if (ad.empty()) ad.push_back({CR, "Rien de bridé repéré.", 0, {}});
    int k = 0;
    for (auto &z : ad) {
        d->AddCircleFilled(V(L + S(5), y + S(8)), S(3.5f), z.c);
        float w = R - L - S(20) - (z.b ? S(98) : 0), h = para(d, fS, L + S(20), y, w, TXT, z.t);
        if (z.b) {
            ImGui::PushID(50 + k);
            if (btn("u", z.b, V(R - S(86), y - S(5)), S(28), ACC, ACCH, C(255, 255, 255), 0, true, S(86))) z.f();
            ImGui::PopID();
        }
        y += max(h, S(16)) + S(16);
        k++;
    }
    y += S(6);
    h1 = y - y0;
    y += S(12);
    // game
    d->AddRectFilled(V(X0, y), V(X1, y + h2), PANEL, RR(10));
    brd(d, V(X0, y), V(X1, y + h2));
    y0 = y;
    y += S(14);
    text(d, fH, L, y, TXT, "Mon PC peut-il le lancer ?");
    y += S(34);
    {
        float th = S(36), bw = S(134), R0 = R;
        R -= bw + S(8);
        static bool foc = false;
        d->AddRectFilled(V(L, y), V(R, y + th), BG, RR(7));
        d->AddRect(V(L, y), V(R, y + th), foc ? A(CD, .8f) : LINE, RR(7));
        float cx = L + S(17), cy = y + th / 2 - S(1);
        d->AddCircle(V(cx, cy), S(5), MUT, 0, S(1.5f));
        d->AddLine(V(cx + S(3.6f), cy + S(3.6f)), V(cx + S(7), cy + S(7)), MUT, S(1.5f));
        ImGui::SetCursorScreenPos(V(L + S(32), y));
        ImGui::SetNextItemWidth(R - L - S(38));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, V(0, (th - fB->FontSize) / 2));
        if (ImGui::InputTextWithHint("##g", disp("Nom du jeu…").c_str(), gq, sizeof gq, ImGuiInputTextFlags_EscapeClearsAll)) {
            gqAt = ImGui::GetTime();
            if (mState == 1 || mState == 2) mStop();
            mState = 0;
            haveInfo = haveExe = exeBusy = false;
            genE++;
            loading = false;
            genD++;
        }
        foc = ImGui::IsItemActive();
        ImGui::PopStyleVar();
        R = R0;
        if (btn("pick", "Choisir un .exe", V(R - bw, y), th, ACC, ACCH, C(255, 255, 255), 0, true, bw)) {
            pickExe = true;
            frames = max(frames, 2);
        }
        y += th + S(10);
        if (gqDone != gq) {
            if (ImGui::GetTime() - gqAt > .4)
                doSearch();
            else
                frames = max(frames, 2);
        }
    }
    const ImU32 col[] = {RED, CV, CR};
    float WW = R - L;
    auto banner = [&](int lvl, const string &t, const string &x) {
        ImU32 c = lvl < 0 ? MUT : col[lvl];
        float h = paraH(fS, WW - S(28), x), bh = S(45) + h;
        d->AddRectFilled(V(L, y), V(R, y + bh), A(c, .14f), RR(8));
        text(d, fH, L + S(14), y + S(9), c, t);
        para(d, fS, L + S(14), y + S(35), WW - S(28), TXT, x);
        y += bh + S(12);
    };
    auto rowsH = [&] {
        for (int i = 0; i < (int)hits.size(); i++) {
            bool h;
            ImGui::PushID(200 + i);
            float rh = S(34);
            if (hit("h", V(L, y), V(R, y + rh), &h)) {
                doDetails(hits[i]);
            }
            ImGui::PopID();
            if (h) d->AddRectFilled(V(L, y), V(R, y + rh), HOVER, RR(6));
            text(d, fB, L + S(10), y + (rh - fB->FontSize) / 2, TXT, fit(fB, hits[i].name, R - L - S(40)));
            text(d, fB, R - S(22), y + (rh - fB->FontSize) / 2, h ? TXT : DIM, "→");
            y += rh;
        }
    };
    if (exeBusy) {
        text(d, fB, L, y + S(4), MUT, "Analyse du jeu…");
        y += S(34);
    } else if (loading && !haveExe) {
        text(d, fB, L, y + S(4), MUT, "Lecture de la configuration de " + fit(fB, ginfo.name, S(180)) + "…");
        y += S(34);
    } else if (haveInfo || haveExe) {
        float bk = haveExe ? S(96) : S(136);
        if (btn("back", haveExe ? "Autre jeu" : "Autres résultats", V(R - bk, y), S(28), B1, B2, TXT, 0, true, bk)) {
            haveInfo = false;
            if (haveExe) {
                mStop();
                mState = 0;
                haveExe = false;
                hits.clear();
                haveHits = false;
                gq[0] = 0;
                gqDone.clear();
            }
        }
        text(d, fM, L, y + S(5), TXT, fit(fM, haveExe ? exe.name : ginfo.name, WW - bk - S(10)));
        y += S(26);
        if (haveExe) {
            string t = exe.path.substr(exe.path.find_last_of('\\') + 1) + (exe.api.empty() ? "" : "  ·  " + exe.api) +
                       (exe.x64 ? "" : "  ·  32 bits");
            text(d, fS, L, y, DIM, fit(fS, t, WW - bk - S(10)));
            y += S(22);
        }
        y += S(10);
        if (haveExe) {
            bool run = mState == 1 || mState == 2, on = false;
            for (auto &p : snap->procs)
                if (ofGame(p)) on = true;
            if (btn("meas",
                    run  ? "Arrêter la mesure"
                    : on ? "Mesurer la partie en cours"
                         : "Lancer et mesurer",
                    V(L, y), S(36), run ? B1 : GRN, run ? B2 : GRNH, C(255, 255, 255), 0, true, WW)) {
                if (run)
                    mStop();
                else
                    mStart(!on);
            }
            y += S(46);
            if (mState == 1)
                y += para(d, fS, L, y, WW, MUT, "En attente du jeu… Lance une vraie partie, Vigie mesure tout seul.") + S(12);
            else if (mState == 2) {
                size_t n = mS.size();
                string t = n ? to_string(n) + " s mesurées" + (mLive > 1 ? "  ·  " + to_string((int)(mLive + .5)) + " FPS" : "")
                             : "Jeu lancé. La mesure tourne quand il est au premier plan.";
                text(d, fS, L, y, CR, t);
                y += S(28);
            } else if (mState == 3) {
                string t = mRes.title;
                if (mRes.fps >= 0) t += " : " + to_string((int)(mRes.fps + .5)) + " FPS";
                banner(mRes.lvl, t, mRes.text);
                if (mRes.n >= 10) {
                    string v = (mRes.low >= 0 ? "Creux " + to_string((int)(mRes.low + .5)) + " FPS  ·  " : string()) + "GPU " +
                               pct(mRes.gpu) + "  ·  CPU " + pct(mRes.cpu) + "  ·  RAM max " + pct(mRes.ram) + "  ·  VRAM max " +
                               pct(mRes.vram);
                    y += para(d, fS, L, y, WW, MUT, v) + S(14);
                }
            } else
                y += para(d, fS, L, y, WW, DIM, "Mesure les vrais FPS et ce qui sature pendant que tu joues.") + S(14);
        }
        Verdict v;
        if (ginfo.ok && haveInfo) {
            Pc p;
            p.cpu = hwi.cpu;
            p.gpu = snap->gpuName.empty() ? "Inconnue" : snap->gpuName;
            p.ramGb = hwi.ramGb;
            p.ramFreeGb = (snap->ramTotal - snap->ramUsed) / 1073741824.0;
            p.vramGb = snap->vramTotal / 1073741824.0;
            p.disk = hwi.disk;
            p.diskGb = hwi.diskGb;
            p.win = hwi.win;
            v = judge(ginfo, p);
            if (haveExe)
                v.lines.erase(remove_if(v.lines.begin(), v.lines.end(), [](const Line &l) { return l.label == "Espace disque"; }),
                              v.lines.end()),
                    v = [&] {
                        Pc q = p;
                        q.diskGb = 1e6;
                        Verdict w = judge(ginfo, q);
                        w.lines = v.lines;
                        return w;
                    }();
            if (haveExe && !exe.missing.empty()) v.text += " Installe d'abord le composant manquant.";
            banner(v.lvl, v.title, v.text);
        } else if (loading) {
            text(d, fB, L, y + S(4), MUT, "Lecture de la configuration…");
            y += S(34);
        } else if (!haveExe) {
            y += para(d, fB, L, y, WW, MUT, ginfo.err + " Choisis son .exe pour le mesurer en vrai.") + S(12);
        } else {
            y += para(d, fB, L, y, WW, MUT,
                      ginfo.err.empty()
                          ? "Aucune configuration publiée trouvée pour ce jeu : la mesure te donnera la vraie réponse."
                          : ginfo.err + " La mesure marche quand même.") +
                 S(12);
            if (!hits.empty()) {
                text(d, fM, L, y, TXT, "C'est l'un de ceux-là ?");
                y += S(24);
                rowsH();
                y += S(10);
            }
        }
        if (haveExe) {
            Line l;
            l.label = "Composants requis";
            if (exe.missing.empty()) {
                l.lvl = 2;
                l.mine = "tout est installé";
            } else {
                l.lvl = 0;
                for (auto &m : exe.missing)
                    l.mine += (l.mine.empty() ? "il manque " : ", ") + m;
                l.note = "Souvent installé par le jeu à son premier lancement.";
            }
            v.lines.push_back(l);
            if (exe.dx12 >= 0) {
                Line x;
                x.label = "DirectX 12";
                x.lvl = exe.dx12 ? 2 : 0;
                x.mine = exe.dx12 ? "pris en charge" : "non pris en charge par ta carte";
                v.lines.push_back(x);
            }
        }
        static const char *LT[] = {"Trop juste", "Minimum", "Recommandé"};
        for (auto &l : v.lines) {
            bool fb = l.label == "Composants requis" && l.lvl == 0,
                 ok = l.need.empty() || l.label == "Espace disque" || l.label == "Windows";
            ImU32 c = l.lvl < 0 ? DIM : col[l.lvl];
            d->AddCircleFilled(V(L + S(5), y + S(8)), S(4), c);
            text(d, fM, L + S(20), y, TXT, l.label);
            if (fb) {
                if (btn("inst", "Installer", V(R - S(86), y - S(4)), S(28), ACC, ACCH, C(255, 255, 255), 0, true, S(86)))
                    OpenAsUser(exe.fix == 1   ? (exe.x64 ? "https://aka.ms/vs/17/release/vc_redist.x64.exe"
                                                         : "https://aka.ms/vs/17/release/vc_redist.x86.exe")
                               : exe.fix == 2 ? "https://learn.microsoft.com/cpp/windows/latest-supported-vc-redist"
                                              : "https://www.microsoft.com/en-us/download/details.aspx?id=35",
                               "");
            } else
                textR(d, fS, R, y + S(1), c,
                      l.lvl < 0          ? "Non comparé"
                      : l.lvl == 2 && ok ? "OK"
                      : l.need.empty()   ? "Bloquant"
                                         : LT[l.lvl]);
            y += S(20);
            float tx = L + S(20), w = R - tx - (fb ? S(94) : 0);
            string m = l.need.empty() ? l.mine : "Toi : " + l.mine;
            if (!m.empty() && l.need.empty()) m[0] = (char)toupper(m[0]);
            if (l.need.empty())
                y += para(d, fS, tx, y, w, MUT, m);
            else {
                text(d, fS, tx, y, MUT, fit(fS, m, w));
                y += S(17);
                y += para(d, fS, tx, y, w, DIM, "Jeu : " + l.need);
            }
            if (!l.note.empty()) y += S(2) + para(d, fS, tx, y + S(2), w, CV, l.note);
            y += S(12);
        }
        if (ginfo.ok && haveInfo)
            y += para(d, fS, L, y, WW, DIM,
                      "Source : " + ginfo.source + ". Processeur et carte graphique comparés par estimation de puissance.") +
                 S(4);
    } else if (searching && !haveHits) {
        text(d, fB, L, y + S(4), MUT, "Recherche…");
        y += S(34);
    } else if (haveHits) {
        if (!netErr.empty())
            y += para(d, fS, L, y + S(2), R - L, CV, netErr) + S(10);
        else if (hits.empty()) {
            y += para(d, fB, L, y + S(4), WW, MUT, "Introuvable sur Steam. Choisis son .exe, ça marche avec tous les jeux.") +
                 S(12);
        }
        rowsH();
    } else {
        if (!gameKey.empty()) {
            string pth;
            for (auto &r : rowsG)
                if (r.key == gameKey) pth = r.path;
            if (!pth.empty()) {
                if (btn("cur", fit(fB, "Analyser " + gameName + " (en cours)", WW - S(30)), V(L, y), S(36), B1, B2, TXT, 0, true,
                        WW))
                    doExe(pth);
                y += S(46);
            }
        }
        y += para(d, fS, L, y, WW, MUT,
                  "Tous les jeux marchent : choisis ou glisse ici leur .exe ou leur raccourci, Steam ou pas.");
    }
    y += S(12);
    h2 = y - y0;
    if (toGame > 0 && !exeBusy && !loading) {
        ImGui::SetScrollY(h1 + S(12));
        toGame--;
        frames = max(frames, 3);
    }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(V(1, y - o.y));
    ImGui::EndChild();
}
static void gamerUi(float m, float y, float W, float yb) {
    if (!hwOk || ImGui::GetTime() - hwAt > 20) {
        hwi = ReadHw(hw);
        hwOk = true;
        hwAt = ImGui::GetTime();
    }
    gRefresh();
    float g = S(12), w = floorf((W - 2 * m - g) * .56f);
    ImGui::PushID("G");
    closePanel(V(m, y), V(m + w, yb));
    rightCol(V(m + w + g, y), V(W - m + S(12), yb));
    fixModal();
    ImGui::PopID();
}
