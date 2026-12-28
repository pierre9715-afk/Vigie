// What a program is for and whether Windows needs it (included by main.cpp)
struct Know {
    int l = 0;
    string w, x;
    bool dir = false;
}; // l: 0 unknown, 1 safe to close, 2 useful, 3 important, 4 vital, 5 suspicious, 7 protection
struct KRef {
    int l;
    string w;
};
static unordered_map<string, KRef> kExact;
static vector<pair<string, KRef>> kPre;
static bool tipsOn = true;
static void knowLoad() {
    HMODULE m = GetModuleHandleW(0);
    HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(105), (LPCWSTR)RT_RCDATA);
    if (!r) return;
    string s((const char *)LockResource(LoadResource(m, r)), SizeofResource(m, r));
    for (auto &l : splitS(s, "\n")) {
        auto c = splitS(l, "|");
        if (c.size() != 3) continue;
        KRef k{atoi(c[0].c_str()), c[1]};
        for (auto &n : splitS(c[2], ",")) {
            if (n.empty()) continue;
            if (n.back() == '*')
                kPre.push_back({n.substr(0, n.size() - 1), k});
            else
                kExact[n] = k;
        }
    }
}
static bool inWin(const string &lp) {
    static string w;
    if (w.empty()) {
        wchar_t b[MAX_PATH];
        GetWindowsDirectoryW(b, MAX_PATH);
        w = low(U8(b)) + "\\";
    }
    return lp.compare(0, w.size(), w) == 0;
}
static bool hasAny(const string &s, initializer_list<const char *> l) {
    for (auto p : l)
        if (s.find(p) != string::npos) return true;
    return false;
}
static Know know(const string &exe, const string &path, const string &company, const string &title, bool service, bool game) {
    if (kExact.empty()) knowLoad();
    string n = low(exe), p = low(path), c = low(company), t = low(title);
    Know k;
    bool win = !p.empty() && inWin(p);
    static const set<string> SYS = {"svchost.exe",  "lsass.exe",        "csrss.exe",       "winlogon.exe",  "services.exe",
                                    "smss.exe",     "wininit.exe",      "dwm.exe",         "taskhostw.exe", "runtimebroker.exe",
                                    "spoolsv.exe",  "sihost.exe",       "fontdrvhost.exe", "conhost.exe",   "dllhost.exe",
                                    "rundll32.exe", "ctfmon.exe",       "audiodg.exe",     "explorer.exe",  "wmiprvse.exe",
                                    "lsaiso.exe",   "searchindexer.exe"};
    if (!p.empty() && !win && SYS.count(n))
        return {5, "Il porte le nom d'un fichier de Windows, mais il n'est pas dans le dossier de Windows.",
                "Lance une analyse antivirus pour vérifier.", true};
    const KRef *r = nullptr;
    auto i = kExact.find(n);
    if (i != kExact.end())
        r = &i->second;
    else {
        size_t L = 0;
        for (auto &x : kPre)
            if (x.first.size() > L && n.compare(0, x.first.size(), x.first) == 0) {
                L = x.first.size();
                r = &x.second;
            }
    }
    if (r) {
        k.l = r->l;
        k.w = r->w;
    } else {
        auto as = [&](const char *e) {
            auto j = kExact.find(e);
            if (j != kExact.end()) {
                k.l = j->second.l;
                k.w = j->second.w;
            }
        };
        string by = company;
        k.dir = true;
        if (game || hasAny(p, {"\\steamapps\\common\\", "\\epic games\\", "\\gog galaxy\\games\\", "\\gog games\\",
                               "\\xboxgames\\", "\\riot games\\", "\\ea games\\"})) {
            if (hasAny(n + t, {"crash"}))
                as("crashpad_handler.exe");
            else {
                k.l = 1;
                k.w = "Un jeu.";
            }
        } else if (hasAny(p, {"\\appdata\\local\\temp\\", "\\windows\\temp\\"})) {
            k.l = 0;
            k.w = "Il tourne depuis un dossier temporaire : souvent un installateur, sinon méfie-toi.";
        } else if (win && c.find("microsoft") != string::npos && p.find("\\driverstore\\") == string::npos) {
            k.l = 3;
            k.w = "Une pièce interne de Windows.";
        } else if ((win || p.find("\\driverstore\\") != string::npos) && !by.empty()) {
            k.l = 2;
            k.w = "Fait partie d'un pilote, fourni par " + by + ".";
        } else if (hasAny(n, {"crash"}))
            as("crashpad_handler.exe");
        else if (hasAny(n + " " + t, {"updat", "mise à jour", "autoupd"}))
            as("updater.exe");
        else if (hasAny(n, {"unins", "setup", "install"}))
            as("msiexec.exe");
        else if (p.find("\\windowsapps\\") != string::npos) {
            k.l = 1;
            k.w = "Une appli du Microsoft Store.";
        } else if (by.empty()) {
            k.l = 0;
            k.w = "Il n'indique pas qui l'a créé. Regarde son dossier pour deviner d'où il vient.";
        } else if (service || hasAny(n + " " + t, {"helper", "service", "agent", "daemon", "tray", "svc", "background"})) {
            k.l = service ? 2 : 1;
            k.w = "Un outil de fond de " + by + ", installé avec un de ses logiciels.";
        } else {
            k.l = 1;
            k.w = "Un programme installé, créé par " + by + ".";
        }
    }
    static const char *X[] = {"Dans le doute, clic droit puis « Rechercher en ligne ».",
                              "Tu peux le fermer. Enregistre ton travail avant.",
                              "Windows marche sans lui, mais tu perds ce qu'il fait.",
                              "Mieux vaut le laisser : une partie de Windows pourrait s'arrêter un moment.",
                              "Ne le ferme pas : Windows planterait ou perdrait une fonction de base.",
                              "",
                              "",
                              "Laisse-le tourner : sans lui, ton PC est moins protégé."};
    k.x = X[k.l];
    return k;
}
static float paraH(ImFont *, float, const string &);
static float para(ImDrawList *, ImFont *, float, float, float, ImU32, const string &);
static string tipKey;
static double tipT = 0, tipSeen = -10;
static void progTip(const string &key, const string &title, const string &exe, const string &path, const string &company,
                    const string &services, bool service, bool game, const string &extra = "") {
    if (!tipsOn || ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopup) || ImGui::IsMouseDown(0)) return;
    double now = ImGui::GetTime();
    if (tipKey != key) {
        tipKey = key;
        tipT = now;
    }
    if (now - tipT < (now - tipSeen < .4 ? .06 : .35)) {
        frames = max(frames, 2);
        return;
    }
    tipSeen = now;
    static unordered_map<string, Know> cache;
    string ck = low(exe) + "|" + path + (game ? "g" : "") + (service ? "s" : "");
    auto it = cache.find(ck);
    if (it == cache.end()) it = cache.emplace(ck, know(exe, path, company, title, service, game)).first;
    const Know &k = it->second;
    static const char *T[] = {"Pas connu de Vigie",
                              "Sans risque pour Windows",
                              "Utile, mais pas vital",
                              "Important pour Windows",
                              "Vital pour Windows",
                              "Suspect",
                              "",
                              "Protège ton PC"};
    ImU32 c = k.l == 0 ? MUT : k.l == 1 ? CR : k.l == 2 ? CD : k.l == 3 ? CV : k.l == 7 ? CD : RED;
    float W = S(350), P = S(14), iw = W - 2 * P;
    string sv = services.empty()
                    ? ""
                    : "Services : " +
                          (services.size() > 220
                               ? services.substr(0, services.find(", ", 180) == string::npos ? 180 : services.find(", ", 180)) +
                                     "…"
                               : services),
           ph = extra.empty() && k.dir ? path : extra;
    float h1 = paraH(fB, iw, k.w), h2 = paraH(fS, iw, k.x), h3 = sv.empty() ? 0 : paraH(fS, iw, sv) + S(8),
          h4 = ph.empty() ? 0 : fS->FontSize + S(8), H = P * 2 + S(23) + S(24) + h1 + S(8) + h2 + h3 + h4;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, RR(8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1);
    ImGui::SetNextWindowSize(V(W, ceilf(H)));
    if (ImGui::BeginTooltip()) {
        auto *d = ImGui::GetWindowDrawList();
        V p = ImGui::GetWindowPos();
        float x = p.x + P, y = p.y + P;
        text(d, fM, x, y, TXT, fit(fM, title, iw));
        y += S(23);
        d->AddCircleFilled(V(x + S(4), y + S(8)), S(4), c);
        text(d, fM, x + S(15), y, c, T[k.l]);
        y += S(24);
        para(d, fB, x, y, iw, TXT, k.w);
        y += h1 + S(8);
        para(d, fS, x, y, iw, MUT, k.x);
        y += h2;
        if (h3 > 0) {
            y += S(8);
            para(d, fS, x, y, iw, DIM, sv);
            y += h3 - S(8);
        }
        if (h4 > 0) {
            y += S(8);
            string q = ph;
            if (twr(fS, q) > iw) {
                while (q.size() > 4 && twr(fS, "…" + q) > iw) {
                    do
                        q.erase(0, 1);
                    while (!q.empty() && ((unsigned char)q[0] & 0xC0) == 0x80);
                }
                q = "…" + q;
            }
            d->AddText(fS, fS->FontSize, V(floorf(x), floorf(y)), DIM, q.c_str());
        }
        ImGui::Dummy(V(W, ceilf(H)));
        ImGui::EndTooltip();
    }
    ImGui::PopStyleVar(3);
}
static void rowTip(const Row &r);
