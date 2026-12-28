// Task manager tabs and actions (included by main.cpp)
static void killModal();
static map<string, Hist> ph;
static CpuInfo cpuI;
static bool cpuOk = false;
static string perfSel = "cpu";
static bool perCore = false;
static wstring cfgPath() {
    auto d = AppDir();
    return d.empty() ? L"" : d + L"\\reglages.txt";
}
static void saveCfg() {
    if (FILE *f = _wfopen(cfgPath().c_str(), L"wb")) {
        fprintf(f, "%d %d %d %d %d %d %d %s\n", colMask, filt, rate, topmost, grouped, perCore, theme + (tipsOn ? 0 : 100),
                lang.c_str());
        fclose(f);
    }
}
static void setTop() {
    SetWindowPos(hw, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
static void applyTheme(int i) {
    palette(i);
    skin();
    anim.clear();
    frames = max(frames, 20);
}
static void loadCfg() {
    string lg;
    if (FILE *f = _wfopen(cfgPath().c_str(), L"rb")) {
        int a, b, c, t, g, p, th = 0;
        char lb[200] = "fr";
        int n = fscanf(f, "%d %d %d %d %d %d %d %199[^\r\n]", &a, &b, &c, &t, &g, &p, &th, lb);
        lg = lb;
        if (n >= 7) {
            tipsOn = th < 100;
            applyTheme(th % 100);
        }
        if (n >= 6) {
            if (a > 0 && a < 512) colMask = a;
            if (b >= 0 && b < 5) filt = b;
            if (c >= 0 && c < 4) {
                rate = c;
                SysInterval(RMS[c]);
            }
            topmost = t;
            grouped = g;
            perCore = p;
            if (topmost) setTop();
        }
        fclose(f);
    }
    if (lg.empty()) {
        static const pair<int, const char *> P[] = {
            {LANG_FRENCH, "fr"},  {LANG_SPANISH, "es"},  {LANG_PORTUGUESE, "pt"}, {LANG_GERMAN, "de"},  {LANG_ITALIAN, "it"},
            {LANG_DUTCH, "nl"},   {LANG_POLISH, "pl"},   {LANG_RUSSIAN, "ru"},    {LANG_TURKISH, "tr"}, {LANG_ARABIC, "ar"},
            {LANG_CHINESE, "zh"}, {LANG_JAPANESE, "ja"}, {LANG_KOREAN, "ko"}};
        lg = "en";
        for (auto &x : P)
            if (PRIMARYLANGID(GetUserDefaultUILanguage()) == x.first) lg = x.second;
    }
    setLang(lg);
}
// ---------- history ----------
struct HApp {
    string title;
    double cpu = 0, d = 0, u = 0;
};
static map<string, HApp> happ;
static long long hSince = 0;
static double hAt = 0;
static wstring hPath() {
    auto d = AppDir();
    return d.empty() ? L"" : d + L"\\historique.txt";
}
static void histSave() {
    if (FILE *f = _wfopen(hPath().c_str(), L"wb")) {
        fprintf(f, "%lld\n", hSince);
        for (auto &h : happ)
            fprintf(f, "%.1f\t%.0f\t%.0f\t%s\t%s\n", h.second.cpu, h.second.d, h.second.u, h.first.c_str(),
                    h.second.title.c_str());
        fclose(f);
    }
}
static void histLoad() {
    hSince = _time64(0);
    if (FILE *f = _wfopen(hPath().c_str(), L"rb")) {
        char b[4096];
        if (fgets(b, 4096, f) && atoll(b) > 0) hSince = atoll(b);
        while (fgets(b, 4096, f)) {
            vector<string> p{""};
            for (char *c = b; *c && *c != '\n' && *c != '\r'; c++)
                if (*c == '\t')
                    p.push_back("");
                else
                    p.back() += *c;
            if (p.size() == 5) {
                HApp h;
                h.cpu = atof(p[0].c_str());
                h.d = atof(p[1].c_str());
                h.u = atof(p[2].c_str());
                h.title = p[4];
                happ[p[3]] = h;
            }
        }
        fclose(f);
    }
}
static void perfIngest() {
    auto &p = snap->perf;
    auto add = [&](const string &k, double a, double b = 0) { ph[k].add((float)a, (float)b, 0, 0); };
    add("cpu", snap->cpu);
    add("ram", (double)snap->ramUsed);
    add("gpu", snap->gpu);
    add("vram", (double)snap->vramUsed);
    add("vsh", (double)p.vshared);
    for (size_t i = 0; i < p.cores.size(); i++)
        add("c" + to_string(i), p.cores[i]);
    for (auto &d : p.disks) {
        string k = to_string(d.n);
        add("d" + k, d.active);
        add("t" + k, d.rd, d.wr);
    }
    for (auto &n : p.nets)
        add("n" + to_string(n.luid), n.down, n.up);
    for (const char *e : {"3d", "copy", "videodecode", "videoencode"}) {
        double v = 0;
        for (auto &x : p.eng)
            if (x.first == e) v = x.second;
        add(string("e") + e, v);
    }
    for (auto &r : rowsG) {
        double c = 0;
        for (int i : r.idx)
            c += snap->procs[i].cpuSec;
        double dn = r.down * snap->dt, u = r.up * snap->dt;
        if (c > .001 || dn > 1 || u > 1) {
            auto &h = happ[r.key];
            h.title = r.title;
            h.cpu += c;
            h.d += dn;
            h.u += u;
        }
    }
    double t = GetTickCount64() / 1000.0;
    if (!hAt) hAt = t;
    if (t - hAt > 60) {
        hAt = t;
        histSave();
    }
}
// ---------- prompts ----------
struct Ask {
    string t, x, yes;
    function<void()> f;
};
static Ask ask;
static bool askOpen = false;
static void doAsk(const string &t, const string &x, const string &y, function<void()> f) {
    ask = {t, x, y, f};
    askOpen = true;
}
static void bg(function<string(bool &)> f) {
    thread([f] {
        bool ok = true;
        string m = f(ok);
        {
            lock_guard<mutex> l(gmx);
            bgMsg = m;
            bgOk = ok;
            bgNew = true;
        }
        SetEvent(evUi);
    }).detach();
}
static bool modalBegin(const char *id, float W, float H) {
    auto &io = ImGui::GetIO();
    ImGui::SetNextWindowPos(V(floorf((io.DisplaySize.x - W) / 2), floorf((io.DisplaySize.y - H) * .4f)));
    ImGui::SetNextWindowSize(V(W, H));
    return ImGui::BeginPopupModal(id, 0,
                                  ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                      ImGuiWindowFlags_NoSavedSettings);
}
static int modalEnd(float W, float H, const string &yes, bool red, bool en = true) {
    V p = ImGui::GetWindowPos();
    float bw = (W - S(50)) / 2, by = p.y + H - S(54);
    int r = 0;
    if (btn("no", "Annuler", V(p.x + S(20), by), S(34), B1, B2, TXT, 0, true, bw) || ImGui::IsKeyPressed(ImGuiKey_Escape, false))
        r = -1;
    if (btn("ok", yes, V(p.x + S(30) + bw, by), S(34),
            !en   ? B1
            : red ? DSO
                  : ACC,
            red ? DSOH : ACCH, C(255, 255, 255), 0, en, bw) ||
        (en && ImGui::IsKeyPressed(ImGuiKey_Enter, false)))
        r = 1;
    if (r) ImGui::CloseCurrentPopup();
    return r;
}
// ---------- actions on a program ----------
template <class F> static void each_(const Row &r, const string &okMsg, F f) {
    int bad = 0;
    string e;
    for (int i : r.idx) {
        auto &p = snap->procs[i];
        string x;
        if (!f(p, x)) {
            bad++;
            e = x;
        }
    }
    if (bad == (int)r.idx.size())
        say("Refusé : " + e, true);
    else
        say(okMsg + (bad ? " (" + to_string(bad) + " processus refusés)" : ""));
}
static Row affRow;
static bool affOpen = false;
static uint64_t affM = 0, affS = 0;
static ProcMore more;
static string moreKey;
static double moreAt = -10;
static void killTree(const Row &r) {
    map<DWORD, uint64_t> set;
    for (int i : r.idx)
        set[snap->procs[i].pid] = snap->procs[i].ctime;
    for (bool g = true; g;) {
        g = false;
        for (auto &p : snap->procs)
            if (!set.count(p.pid) && !p.critical && p.pid != GetCurrentProcessId()) {
                auto q = set.find(p.ppid);
                if (q != set.end() && p.ctime >= q->second) {
                    set[p.pid] = p.ctime;
                    g = true;
                }
            }
    }
    vector<pair<DWORD, uint64_t>> v(set.begin(), set.end());
    string t = r.title;
    doAsk("Terminer " + t + " et ce qu'il a lancé ?",
          to_string(v.size()) + " processus seront fermés de force. Tout travail non enregistré sera perdu.", "Tout terminer",
          [v, t] {
              int bad = 0;
              string e;
              for (auto &x : v)
                  if (x.first == GetCurrentProcessId())
                      PostMessageW(hw, WM_CLOSE, 0, 0);
                  else if (!KillProc(x.first, x.second, e))
                      bad++;
              if (bad)
                  say(to_string(bad) + " processus non terminés : " + e, true);
              else
                  say(t + " terminé, avec ses sous-programmes");
          });
}
static const pair<DWORD, const char *> PR[] = {{REALTIME_PRIORITY_CLASS, "Temps réel"},
                                               {HIGH_PRIORITY_CLASS, "Haute"},
                                               {ABOVE_NORMAL_PRIORITY_CLASS, "Supérieure à la normale"},
                                               {NORMAL_PRIORITY_CLASS, "Normale"},
                                               {BELOW_NORMAL_PRIORITY_CLASS, "Inférieure à la normale"},
                                               {IDLE_PRIORITY_CLASS, "Basse"}};
static const char *prName(int c) {
    for (auto &p : PR)
        if ((int)p.first == c) return p.second;
    return "–";
}
static void procMenu(const Row &r) {
    static bool prio = false;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(S(6), S(6)));
    if (ImGui::BeginPopup("ctx")) {
        bool self = false;
        for (int i : r.idx)
            if (i < (int)snap->procs.size() && snap->procs[i].pid == GetCurrentProcessId()) self = true;
        const Row *lr = nullptr;
        for (auto *v : {&rowsG, &rowsP})
            for (auto &x : *v)
                if (x.key == r.key) lr = &x; // the sample may have changed since the click
        if (!lr || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            ImGui::PopStyleVar();
            return;
        }
        const Row &q = *lr;
        bool ok = !q.critical, done = false;
        static ProcMore m;
        static string mk;
        if (ImGui::IsWindowAppearing() || mk != q.key) {
            mk = q.key;
            m = ReadMore(snap->procs[q.idx[0]].pid);
            prio = false;
        }
        if (mi(ok ? "Terminer…" : "Protégé par Windows", ok, RED)) {
            askKill(q);
            done = true;
        }
        if (mi("Terminer l'arborescence…", ok, RED)) {
            killTree(q);
            done = true;
        }
        if (mi(q.susp ? "Reprendre" : "Suspendre", ok && !self)) {
            bool on = !q.susp;
            each_(q, on ? q.title + " suspendu" : q.title + " repris", [on](const Proc &p, string &e) {
                bool k = Suspend(p.pid, p.ctime, on, e);
                if (k) {
                    if (on)
                        suspSet[p.pid] = p.ctime;
                    else
                        suspSet.erase(p.pid);
                }
                return k;
            });
            done = true;
        }
        sepm();
        if (mi(prio ? "Priorité" : (string("Priorité : ") + prName(m.prio)).c_str(), ok)) prio = !prio;
        if (prio)
            for (auto &p : PR)
                if (mi(p.second, true, p.first == REALTIME_PRIORITY_CLASS ? CV : TXT, m.prio == (int)p.first, S(12))) {
                    DWORD c = p.first;
                    each_(q, "Priorité : " + string(p.second),
                          [c](const Proc &x, string &e) { return SetPrio(x.pid, x.ctime, c, e); });
                    done = true;
                }
        if (mi("Cœurs utilisés…", ok && m.affSys)) {
            affRow = q;
            affM = m.aff;
            affS = m.affSys;
            affOpen = true;
            done = true;
        }
        if (mi("Mode efficacité", ok, TXT, m.eco)) {
            bool on = !m.eco;
            each_(q, on ? "Mode efficacité activé" : "Mode efficacité coupé",
                  [on](const Proc &x, string &e) { return SetEco(x.pid, x.ctime, on, e); });
            done = true;
        }
        sepm();
        if (mi("Ouvrir l'emplacement", !q.path.empty())) {
            openLoc(q);
            done = true;
        }
        if (mi("Propriétés du fichier", !q.path.empty())) {
            SHObjectProperties(hw, 2, W16(q.path).c_str(), 0);
            done = true;
        }
        if (mi("Copier le chemin", !q.path.empty())) {
            ImGui::SetClipboardText(q.path.c_str());
            say("Chemin copié");
            done = true;
        }
        if (mi("Rechercher en ligne")) {
            OpenAsUser("https://www.google.com/search?q=" + urlenc(snap->procs[q.idx[0]].name + " " + q.title), "");
            done = true;
        }
        if (mi("Créer un vidage mémoire", ok && !self)) {
            int b = q.idx[0];
            for (int i : q.idx)
                if (snap->procs[i].ram > snap->procs[b].ram) b = i;
            auto p = snap->procs[b];
            say("Vidage en cours…");
            bg([p](bool &k) {
                string e, f = Dump(p.pid, p.ctime, p.name, e);
                k = !f.empty();
                return k ? "Vidage enregistré sur le Bureau" : "Vidage impossible : " + e;
            });
            done = true;
        }
        {
            float H = ImGui::GetCursorPosY() + S(8), Y = ImGui::GetIO().DisplaySize.y - S(6);
            V p = ImGui::GetWindowPos();
            if (p.y + H > Y) {
                ImGui::SetWindowPos(V(p.x, max(S(4), Y - H)));
                frames = max(frames, 3);
            }
        }
        if (done) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
template <class F> static void detailMore(const Row &r, F kv) {
    auto &p = snap->procs[r.idx[0]];
    if (moreKey != r.key || ImGui::GetTime() - moreAt > 4) {
        moreKey = r.key;
        moreAt = ImGui::GetTime();
        more = ReadMore(p.pid);
        more.parent.clear();
        for (auto &x : snap->procs)
            if (x.pid == p.ppid && x.ctime <= p.ctime) more.parent = x.name;
    }
    kv("Lecture disque", r.rd < 100 ? bytes((double)r.rdT) + " au total" : rateS(r.rd));
    kv("Écriture disque", r.wr < 100 ? bytes((double)r.wrT) + " au total" : rateS(r.wr));
    for (int i : r.idx)
        if (!snap->procs[i].title.empty()) {
            kv("Fenêtre", snap->procs[i].title);
            break;
        }
    if (!more.user.empty()) kv("Utilisateur", more.user);
    if (more.prio) kv("Priorité", prName(more.prio) + string(more.eco ? " (efficacité)" : ""));
    if (!more.arch.empty()) kv("Type", more.arch + (more.elev == 1 ? ", administrateur" : ""));
    if (!more.version.empty()) kv("Version", more.version);
    if (!more.parent.empty()) kv("Lancé par", more.parent);
    if (more.gdi + more.uobj) kv("Objets GDI / USER", to_string(more.gdi) + " / " + to_string(more.uobj));
    if (!more.cmd.empty()) kv("Commande", more.cmd);
}
// ---------- themes and languages ----------
static float lookMenus(float x1, float y) {
    auto *d = ImGui::GetWindowDrawList();
    float h = S(28), H = ImGui::GetIO().DisplaySize.y;
    auto drop = [&](const char *id, const string &t, float r) {
        float w = tw(fB, t) + S(36);
        V p(r - w, y), b(r, y + h);
        bool ho;
        bool c = hit(id, p, b, &ho);
        d->AddRectFilled(p, b, ho ? B2 : B1, RR(6));
        text(d, fB, p.x + S(11), p.y + (h - fB->FontSize) / 2, TXT, t);
        float ax = b.x - S(14), ay = p.y + h / 2;
        d->AddTriangleFilled(V(ax - S(4), ay - S(2)), V(ax + S(4), ay - S(2)), V(ax, ay + S(3)), MUT);
        if (c) ImGui::OpenPopup(id);
        return w;
    };
    string sc = lang.size() > 1 && lang[0] == '@' ? lang.substr(1, 3) : "FR";
    for (auto &l : LG)
        if (lang == l.code) sc = l.sc;
    float w1 = drop("lang", sc, x1), x2 = x1 - w1 - S(6), w2 = drop("theme", "Thèmes", x2);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(S(6), S(6)));
    ImGui::SetNextWindowPos(V(max(S(6), x1 - S(262)), y + S(32)));
    ImGui::SetNextWindowSizeConstraints(V(0, 0), V(FLT_MAX, H - y - S(44)));
    if (ImGui::BeginPopup("lang")) {
        for (auto &l : LG)
            if (mi(l.name, canShow(l.code), TXT, lang == l.code)) {
                setLang(l.code);
                saveCfg();
                ImGui::CloseCurrentPopup();
            }
        static vector<ExtL> ex;
        if (ImGui::IsWindowAppearing()) ex = extLangs();
        for (auto &e : ex)
            if (mi(e.name.c_str(), true, TXT, lang == "@" + e.file)) {
                setLang("@" + e.file);
                saveCfg();
                ImGui::CloseCurrentPopup();
            }
        sepm();
        if (mi("Ajouter une langue…")) {
            langModel();
            OpenAsUser(U8(langDir()), "");
            say("Copie modele.txt, traduis-le, et la langue apparaîtra ici");
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    ImGui::SetNextWindowPos(V(max(S(6), x2 - S(262)), y + S(32)));
    ImGui::SetNextWindowSizeConstraints(V(0, 0), V(FLT_MAX, H - y - S(44)));
    if (ImGui::BeginPopup("theme")) {
        auto *q = ImGui::GetWindowDrawList();
        for (int i = 0; i < NTH; i++) {
            V p = ImGui::GetCursorScreenPos();
            if (mi(TH[i].n, true, TXT, theme == i)) {
                applyTheme(i);
                saveCfg();
            }
            auto &t = TH[i];
            float bx = p.x + S(166), by = p.y + S(6), s = S(19);
            unsigned c[] = {t.panel, t.acc, t.cv, t.cr};
            for (int k = 0; k < 4; k++)
                q->AddRectFilled(V(bx + k * s, by), V(bx + (k + 1) * s, by + s), hx(c[k]), k == 0 || k == 3 ? S(4) : 0,
                                 k == 0   ? ImDrawFlags_RoundCornersLeft
                                 : k == 3 ? ImDrawFlags_RoundCornersRight
                                          : 0);
            q->AddRect(V(bx, by), V(bx + 4 * s, by + s), mix(LINE, TXT, .2f), S(4));
        }
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
    return w1 + w2 + S(6);
}
// ---------- tools ----------
static char runT[1024];
static bool runOpen = false, runAdm = false;
static void exportCsv() {
    wchar_t f[MAX_PATH] = L"programmes.csv";
    OPENFILENAMEW o{sizeof o};
    o.hwndOwner = hw;
    o.lpstrFile = f;
    o.nMaxFile = MAX_PATH;
    o.lpstrFilter = L"CSV\0*.csv\0";
    o.lpstrDefExt = L"csv";
    o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&o)) return;
    FILE *h = _wfopen(f, L"wb");
    if (!h) {
        say("Export impossible", true);
        return;
    }
    fputs(("\xEF\xBB\xBF" + tr("Nom") + ";" + tr("Fichier") + ";PID;CPU %;RAM (" + uMo + ");VRAM (" + uMo + ");GPU %;" +
           tr("Réception") + " (" + uKo + "/s);" + tr("Envoi") + " (" + uKo + "/s);" + tr("Threads") + ";" + tr("Handles") + ";" +
           tr("Chemin") + "\r\n")
              .c_str(),
          h);
    for (auto &p : snap->procs) {
        auto q = [](string s) {
            for (auto &c : s)
                if (c == '"') c = '\'';
            if (!s.empty() && strchr("=+-@", s[0])) s = "'" + s;
            return "\"" + s + "\"";
        };
        fprintf(h, "%s;%s;%lu;%s;%s;%s;%s;%s;%s;%d;%d;%s\r\n", q(p.desc).c_str(), q(p.name).c_str(), (unsigned long)p.pid,
                fr("%.1f", p.cpu).c_str(), fr("%.1f", p.ram / 1048576.0).c_str(), fr("%.1f", p.vram / 1048576.0).c_str(),
                fr("%.1f", p.gpu).c_str(), fr("%.1f", p.down / 1024).c_str(), fr("%.1f", p.up / 1024).c_str(), p.threads,
                p.handles, q(p.path).c_str());
    }
    fclose(h);
    say("Liste exportée");
}
static bool wantCsv = false;
static void toolsMenu(V tr) {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, V(S(6), S(6)));
    ImGui::SetNextWindowPos(V(tr.x - S(262), tr.y));
    if (ImGui::BeginPopup("tools")) {
        bool d = false;
        if (mi("Exécuter une tâche… (Ctrl+N)")) {
            runOpen = true;
            d = true;
        }
        if (mi("Toujours au premier plan", true, TXT, topmost)) {
            topmost = !topmost;
            setTop();
            saveCfg();
            d = true;
        }
        if (mi("Infobulles sur les programmes", true, TXT, tipsOn)) {
            tipsOn = !tipsOn;
            saveCfg();
        }
        if (mi("Exporter la liste (CSV)…")) {
            wantCsv = true;
            d = true;
        }
        sepm();
        if (mi("Redémarrer l'Explorateur…")) {
            doAsk("Redémarrer l'Explorateur ?",
                  "La barre des tâches et le Bureau disparaissent quelques secondes, et les dossiers ouverts se ferment. Utile "
                  "quand Windows bugue.",
                  "Redémarrer", [] {
                      bg([](bool &) {
                          RestartExplorer();
                          return string("Explorateur redémarré");
                      });
                  });
            d = true;
        }
        {
            static bool rep = false, inst = false;
            if (ImGui::IsWindowAppearing()) {
                rep = IsReplacing();
                inst = IsInstCopy();
            }
            if (!inst) {
                if (mi("Installer Vigie…")) {
                    RunSelf(L"--assistant", false, false);
                    d = true;
                }
            } else if (mi("À la place du Gestionnaire Windows", true, TXT, rep)) {
                if (!elevated)
                    say("Il faut relancer Vigie en administrateur", true);
                else if (!SetReplacing(!rep))
                    say("Le remplacement du Gestionnaire des tâches a été bloqué, sans doute par l'antivirus.", true);
                else {
                    rep = !rep;
                    say(rep ? "Ctrl+Maj+Échap ouvre maintenant Vigie"
                            : "Ctrl+Maj+Échap ouvre de nouveau le Gestionnaire de Windows");
                }
                d = true;
            }
        }
        if (mi("Gestionnaire de Windows")) {
            if (!RealTaskmgr()) say("Le Gestionnaire de Windows n'a pas pu s'ouvrir", true);
            d = true;
        }
        if (mi("Moniteur de ressources")) {
            ShellExecuteW(hw, L"open", L"resmon.exe", 0, 0, SW_SHOWNORMAL);
            d = true;
        }
        if (d) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar();
}
static void tailUi() {
    auto &io = ImGui::GetIO();
    if (io.KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_N, false)) runOpen = true;
    killModal();
    {
        lock_guard<mutex> l(gmx);
        if (bgNew) {
            bgNew = false;
            say(bgMsg, !bgOk);
        }
    }
    if (askOpen) {
        ImGui::OpenPopup("##ask");
        askOpen = false;
    }
    {
        float W = S(430), h = paraH(fB, W - S(40), ask.x), H = S(120) + h;
        if (modalBegin("##ask", W, H)) {
            auto *d = ImGui::GetWindowDrawList();
            V p = ImGui::GetWindowPos();
            text(d, fH, p.x + S(20), p.y + S(18), TXT, fit(fH, ask.t, W - S(40)));
            para(d, fB, p.x + S(20), p.y + S(50), W - S(40), MUT, ask.x);
            if (modalEnd(W, H, ask.yes, true) == 1 && ask.f) ask.f();
            ImGui::EndPopup();
        }
    }
    if (runOpen) {
        ImGui::OpenPopup("##run");
        runOpen = false;
    }
    {
        float W = S(470), H = S(196);
        if (modalBegin("##run", W, H)) {
            auto *d = ImGui::GetWindowDrawList();
            V p = ImGui::GetWindowPos();
            float L = p.x + S(20), R = p.x + W - S(20), y = p.y + S(18);
            text(d, fH, L, y, TXT, "Exécuter une tâche");
            y += S(36);
            d->AddRectFilled(V(L, y), V(R, y + S(36)), BG, RR(7));
            d->AddRect(V(L, y), V(R, y + S(36)), A(CD, .8f), RR(7));
            if (ImGui::IsWindowAppearing()) ImGui::SetKeyboardFocusHere();
            ImGui::SetCursorScreenPos(V(L + S(12), y));
            ImGui::SetNextItemWidth(R - L - S(24));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, V(0, (S(36) - fB->FontSize) / 2));
            ImGui::InputTextWithHint("##rt", disp("Programme, dossier, document ou adresse web").c_str(), runT, sizeof runT);
            ImGui::PopStyleVar();
            y += S(46);
            bool h;
            if (hit("adm", V(L, y), V(R, y + S(22)), &h)) runAdm = !runAdm;
            check(d, V(L, y + S(2)), runAdm, h, S(16));
            text(d, fB, L + S(26), y + S(1), TXT, "En administrateur");
            if (modalEnd(W, H, "Lancer", false, runT[0] != 0) == 1) {
                string e;
                if (RunTask(runT, runAdm, e))
                    say("Lancé : " + string(runT));
                else
                    say("Lancement impossible : " + e, true);
            }
            ImGui::EndPopup();
        }
    }
    if (affOpen) {
        ImGui::OpenPopup("##aff");
        affOpen = false;
    }
    {
        int n = 64;
        while (n > 1 && !(affS >> (n - 1) & 1))
            n--;
        int cols = 8, rows = (n + cols - 1) / cols;
        float W = S(460), H = S(166) + rows * S(34);
        if (modalBegin("##aff", W, H)) {
            auto *d = ImGui::GetWindowDrawList();
            V p = ImGui::GetWindowPos();
            float L = p.x + S(20), y = p.y + S(18);
            text(d, fH, L, y, TXT, fit(fH, "Cœurs utilisés par " + affRow.title, W - S(40)));
            y += S(36);
            if (btn("all", "Tous", V(L, y), S(28), B1, B2, TXT)) affM = affS;
            y += S(40);
            float cw = (W - S(40)) / cols;
            for (int i = 0; i < n; i++) {
                V a(L + (i % cols) * cw, y + (i / cols) * S(34)), b(a.x + cw - S(6), a.y + S(28));
                bool can = affS >> i & 1, on = affM >> i & 1, h = false;
                ImGui::PushID(i);
                if (can && hit("c", a, b, &h)) affM ^= 1ull << i;
                ImGui::PopID();
                d->AddRectFilled(a, b, on ? ACC : h ? B2 : B1, RR(5));
                string t = to_string(i);
                text(d, fB, a.x + (b.x - a.x - tw(fB, t)) / 2, a.y + S(5), can ? TXT : DIM, t);
            }
            if (modalEnd(W, H, "Appliquer", false, affM != 0) == 1) {
                uint64_t mk = affM;
                each_(affRow, "Cœurs appliqués", [mk](const Proc &x, string &e) { return SetAff(x.pid, x.ctime, mk, e); });
            }
            ImGui::EndPopup();
        }
    }
}
// ---------- generic table ----------
struct LCol {
    const char *t;
    float w;
    bool r;
};
struct LSt {
    int s = 0;
    bool d = false;
    string sel;
};
static void listView(const char *id, V a, V b, const vector<LCol> &cs, int n, LSt &st, function<string(int)> key,
                     function<void(ImDrawList *, int, int, float, float, float, bool)> cell, function<void(int, int)> click,
                     const string &empty, float rh0 = 38) {
    auto *d = ImGui::GetWindowDrawList();
    d->AddRectFilled(a, b, PANEL, RR(10));
    brd(d, a, b);
    float hh = S(34), rh = S(rh0), sb = S(12), fix = 0;
    for (size_t i = 1; i < cs.size(); i++)
        fix += S(cs[i].w);
    vector<float> x{a.x + S(14)};
    float q = b.x - sb - fix;
    for (size_t i = 1; i < cs.size(); i++) {
        x.push_back(q);
        q += S(cs[i].w);
    }
    x.push_back(b.x - sb - S(6));
    ImGui::PushID(id);
    for (size_t i = 0; i < cs.size(); i++) {
        bool h;
        ImGui::PushID((int)i);
        if (hit("h", V(x[i], a.y), V(x[i + 1], a.y + hh), &h)) {
            if (st.s == (int)i)
                st.d = !st.d;
            else {
                st.s = (int)i;
                st.d = cs[i].r;
            }
        }
        ImGui::PopID();
        float w = tw(fS, cs[i].t), tx = cs[i].r ? x[i + 1] - S(12) - w : x[i], ty = a.y + (hh - fS->FontSize) / 2;
        bool on = st.s == (int)i;
        text(d, fS, tx, ty, on || h ? TXT : MUT, cs[i].t);
        if (on) {
            float ax = cs[i].r ? tx - S(9) : tx + w + S(9), ay = ty + fS->FontSize / 2, r = S(3.5f);
            if (st.d)
                d->AddTriangleFilled(V(ax - r, ay - r * .5f), V(ax + r, ay - r * .5f), V(ax, ay + r * .8f), CD);
            else
                d->AddTriangleFilled(V(ax - r, ay + r * .5f), V(ax, ay - r * .8f), V(ax + r, ay + r * .5f), CD);
        }
    }
    d->AddLine(V(a.x + 1, a.y + hh), V(b.x - 1, a.y + hh), LINE);
    ImGui::SetCursorScreenPos(V(a.x + 1, a.y + hh + 1));
    ImGui::BeginChild("r", V(b.x - a.x - 2, b.y - a.y - hh - S(5)));
    auto *w = ImGui::GetWindowDrawList();
    if (!n) text(w, fB, a.x + (b.x - a.x - tw(fB, empty)) / 2, a.y + S(100), MUT, empty);
    ImGuiListClipper cl;
    cl.Begin(n, rh);
    while (cl.Step())
        for (int i = cl.DisplayStart; i < cl.DisplayEnd; i++) {
            V p = ImGui::GetCursorScreenPos();
            string k = key(i);
            ImGui::PushID(k.c_str());
            ImGui::SetNextItemAllowOverlap();
            if (ImGui::InvisibleButton("i", V(b.x - sb - p.x, rh),
                                       ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight)) {
                st.sel = k;
                if (click) click(i, ImGui::IsMouseReleased(1) ? 1 : 0);
            }
            bool h = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem), s = st.sel == k;
            V nx = ImGui::GetCursorScreenPos();
            if (h || s) w->AddRectFilled(V(p.x + S(4), p.y + 1), V(b.x - sb - S(1), p.y + rh - 1), s ? SEL : HOVER, RR(6));
            for (size_t c = 0; c < cs.size(); c++)
                cell(w, i, (int)c, x[c], x[c + 1] - S(12), p.y, h);
            ImGui::SetCursorScreenPos(nx);
            ImGui::PopID();
        }
    ImGui::EndChild();
    ImGui::PopID();
}
static bool find_(char *buf, size_t n, V a, float w) {
    auto *d = ImGui::GetWindowDrawList();
    float th = S(34);
    static bool foc = false;
    d->AddRectFilled(a, V(a.x + w, a.y + th), PANEL, RR(7));
    d->AddRect(a, V(a.x + w, a.y + th), foc ? A(CD, .8f) : LINE, RR(7));
    float cx = a.x + S(17), cy = a.y + th / 2 - S(1);
    d->AddCircle(V(cx, cy), S(5), MUT, 0, S(1.5f));
    d->AddLine(V(cx + S(3.6f), cy + S(3.6f)), V(cx + S(7), cy + S(7)), MUT, S(1.5f));
    ImGui::SetCursorScreenPos(V(a.x + S(32), a.y));
    ImGui::SetNextItemWidth(w - S(38));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, V(0, (th - fB->FontSize) / 2));
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_F, false)) ImGui::SetKeyboardFocusHere();
    bool r = ImGui::InputTextWithHint("##find", disp("Rechercher (Ctrl+F)").c_str(), buf, n, ImGuiInputTextFlags_EscapeClearsAll);
    foc = ImGui::IsItemActive();
    ImGui::PopStyleVar();
    return r;
}
static bool toggle(const char *id, V p, bool on) {
    auto *d = ImGui::GetWindowDrawList();
    float w = S(38), h = S(21);
    bool ho;
    bool c = hit(id, p, V(p.x + w, p.y + h), &ho);
    float t = ease(ImGui::GetID(id), on ? 1.f : 0.f);
    if (t > 0 && t < 1) frames = max(frames, 3);
    d->AddRectFilled(p, V(p.x + w, p.y + h), on ? ACC : ho ? mix(B2, TXT, .1f) : B2, h / 2);
    d->AddCircleFilled(V(p.x + h / 2 + (w - h) * t, p.y + h / 2), h / 2 - S(3), C(255, 255, 255));
    return c;
}
// ---------- performance ----------
struct PIt {
    string k, t, s, v;
    ImU32 c;
    float mx;
};
static void grid(ImDrawList *d, float L, float R, float &y, const vector<pair<string, string>> &v) {
    int n = max(2, (int)((R - L) / S(170)));
    float w = (R - L) / n;
    for (size_t i = 0; i < v.size(); i++) {
        float x = L + (i % n) * w, yy = y + (i / n) * S(50);
        text(d, fS, x, yy, MUT, fit(fS, v[i].first, w - S(10)));
        string t = fit(fM, v[i].second, w - S(12));
        text(d, fM, x, yy + S(19), TXT, t);
        if (t != tr(v[i].second) && ImGui::IsMouseHoveringRect(V(x, yy), V(x + w, yy + S(40)))) tip(v[i].second);
    }
    y += ((v.size() + n - 1) / n) * S(50);
}
static string upt(uint64_t s) {
    char z[64];
    snprintf(z, 64, "%d j %02d h %02d min", (int)(s / 86400), (int)(s % 86400 / 3600), (int)(s % 3600 / 60));
    return z;
}
static string link(uint64_t b) {
    return !b ? "–" : b >= 1000000000 ? fr(b % 1000000000 ? "%.1f Gbit/s" : "%.0f Gbit/s", b / 1e9) : fr("%.0f Mbit/s", b / 1e6);
}
static void perfUi(V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    auto &P = snap->perf;
    if (!cpuOk) {
        cpuI = ReadCpu();
        cpuOk = true;
    }
    if (!hwOk) {
        hwi = ReadHw(hw);
        hwOk = true;
        hwAt = ImGui::GetTime();
    }
    static map<int, DiskInfo> di;
    for (auto &x : P.disks)
        if (!di.count(x.n)) di[x.n] = ReadDisk(x.n);
    static string drv = GpuDriver();
    static int sl = 0, us = 0;
    static string form = MemForm(sl, us);
    vector<PIt> it;
    it.push_back({"cpu", "Processeur", P.mhz > 0 ? fr("%.2f GHz", P.mhz / 1000) : "", pct(snap->cpu), CK, 100});
    it.push_back({"ram", "Mémoire", gb((double)snap->ramUsed) + " / " + gb((double)snap->ramTotal) + " " + gGo,
                  pct(100.0 * snap->ramUsed / max<uint64_t>(1, snap->ramTotal)), CR, (float)snap->ramTotal});
    if (snap->gpuOk)
        it.push_back(
            {"gpu", "Carte graphique", P.gpuTemp > 0 ? fr("%.0f °C", P.gpuTemp) : snap->gpuName, pct(snap->gpu), CV, 100});
    for (auto &x : P.disks)
        it.push_back({"d" + to_string(x.n), "Disque " + to_string(x.n) + (x.letters.empty() ? "" : " (" + x.letters + ")"),
                      di[x.n].ssd == 1   ? "SSD"
                      : di[x.n].ssd == 0 ? "Disque dur"
                                         : "",
                      pct(x.active), CDK, 100});
    for (auto &x : P.nets) {
        auto &h = ph["n" + to_string(x.luid)];
        float m = 20 * 1024;
        for (int i = 0; i < h.n; i++)
            m = max(m, max(h.at(0, i), h.at(1, i)));
        it.push_back({"n" + to_string(x.luid), x.wifi ? "Wi-Fi" : "Réseau", x.alias,
                      rateS(x.down + x.up) == "0" ? "0 " + uKo + "/s" : rateS(x.down + x.up), CD, m * 1.1f});
    }
    bool found = false;
    for (auto &i : it)
        if (i.k == perfSel) found = true;
    if (!found) perfSel = "cpu";
    float lw = S(250);
    ImGui::SetCursorScreenPos(a);
    ImGui::BeginChild("pl", V(lw + S(12), b.y - a.y));
    auto *w = ImGui::GetWindowDrawList();
    float y = ImGui::GetCursorScreenPos().y;
    float y0 = y;
    for (auto &i : it) {
        V p(a.x, y), q(a.x + lw, y + S(72));
        bool h;
        ImGui::PushID(i.k.c_str());
        if (hit("p", p, q, &h)) perfSel = i.k;
        ImGui::PopID();
        bool on = perfSel == i.k;
        w->AddRectFilled(p, q, on ? SEL : h ? HOVER : PANEL, RR(9));
        V g(p.x + S(12), p.y + S(13)), g2(g.x + S(70), q.y - S(13));
        w->AddRectFilled(g, g2, BG, RR(5));
        area(w, ph[i.k], 0, V(g.x + 1, g.y + 2), V(g2.x - 1, g2.y), i.mx, i.c);
        float x = g2.x + S(12), r = q.x - S(12);
        textR(w, fM, r, p.y + S(14), i.c, i.v);
        text(w, fM, x, p.y + S(14), TXT, fit(fM, i.t, r - x - tw(fM, i.v) - S(6)));
        text(w, fS, x, p.y + S(38), MUT, fit(fS, i.s, r - x));
        w->AddRect(p, q, on ? A(i.c, .75f) : LINE, RR(9), 0, on ? S(1.5f) : 1);
        y += S(80);
    }
    ImGui::SetCursorScreenPos(V(a.x, y0));
    ImGui::Dummy(V(1, y - y0));
    ImGui::EndChild();
    V c(a.x + lw + S(14), a.y);
    d->AddRectFilled(c, b, PANEL, RR(10));
    brd(d, c, b);
    ImGui::SetCursorScreenPos(V(c.x + 1, c.y + 1));
    ImGui::BeginChild("pd", V(b.x - c.x - 2, b.y - c.y - 2));
    d = ImGui::GetWindowDrawList();
    V o = ImGui::GetCursorScreenPos();
    float L = c.x + S(20), R = b.x - S(24);
    y = o.y + S(16);
    PIt cur = it[0];
    for (auto &i : it)
        if (i.k == perfSel) cur = i;
    string secs = to_string(Hist::N * RMS[rate] / 1000) + " s";
    auto head = [&](const string &t, const string &s) {
        text(d, fH, L, y, TXT, t);
        textR(d, fS, R, y + S(5), MUT, fit(fS, s, R - L - tw(fH, t) - S(20)));
        y += S(34);
    };
    auto graph = [&](const string &t, const string &top, Hist &h, int s, int s2, float mx, ImU32 c1, ImU32 c2, float H, float x0,
                     float x1) {
        text(d, fS, x0, y, MUT, t);
        textR(d, fS, x1, y, MUT, top);
        V p(x0, y + S(20)), q(x1, y + S(20) + H);
        d->AddRectFilled(p, q, BG, RR(7));
        for (int i = 1; i < 4; i++)
            d->AddLine(V(p.x, p.y + H * i / 4), V(q.x, p.y + H * i / 4), A(LINE, .6f));
        area(d, h, s, V(p.x + 1, p.y + 3), V(q.x - 1, q.y), mx, c1);
        if (s2 >= 0) area(d, h, s2, V(p.x + 1, p.y + 3), V(q.x - 1, q.y), mx, c2, .1f);
        if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(p, q) && h.n > 1) {
            float dx = (q.x - p.x - 2) / (Hist::N - 1);
            int i = (int)lroundf((ImGui::GetIO().MousePos.x - (q.x - 1 - dx * (h.n - 1))) / dx);
            if (i >= 0 && i < h.n) {
                float x = q.x - 1 - dx * (h.n - 1 - i);
                d->AddLine(V(x, p.y), V(x, q.y), A(TXT, .35f));
                float v = h.at(s, i);
                string l = mx == 100 ? pct(v) : s2 >= 0 ? "↓ " + rateS(v) + "   ↑ " + rateS(h.at(s2, i)) : bytes(v);
                tip(l + "\n" + fr("il y a %.0f s", (h.n - 1 - i) * RMS[rate] / 1000.0));
            }
        }
    };
    float big = max(S(150), min(S(420), (b.y - c.y) * .44f));
    if (cur.k == "cpu") {
        head("Processeur", hwi.cpu);
        {
            const char *T[] = {"Global", "Par cœur"};
            float x = L;
            for (int i = 0; i < 2; i++) {
                float bw = tw(fB, T[i]) + S(22);
                if (btn(T[i], T[i], V(x, y), S(28), perCore == i ? B2 : HOVER, B2, perCore == i ? TXT : MUT, 0, true, bw)) {
                    perCore = i;
                    saveCfg();
                }
                x += bw + S(6);
            }
            y += S(40);
        }
        if (!perCore || P.cores.empty()) {
            graph("Utilisation sur " + secs, "100 %", ph["cpu"], 0, -1, 100, CK, CK, big, L, R);
            y += big + S(36);
        } else {
            int n = (int)P.cores.size(), cl = n <= 4 ? n : n <= 16 ? 4 : n <= 32 ? 8 : n <= 64 ? 8 : 16, rw = (n + cl - 1) / cl;
            float gw = (R - L - (cl - 1) * S(8)) / cl, gh = max(S(40), min(S(90), (big + S(40)) / rw - S(8)));
            for (int i = 0; i < n; i++) {
                V p(L + (i % cl) * (gw + S(8)), y + (i / cl) * (gh + S(8))), q(p.x + gw, p.y + gh);
                d->AddRectFilled(p, q, BG, RR(6));
                area(d, ph["c" + to_string(i)], 0, V(p.x + 1, p.y + S(20)), V(q.x - 1, q.y), 100, CK);
                text(d, fS, p.x + S(7), p.y + S(4), MUT, to_string(i));
                textR(d, fS, q.x - S(7), p.y + S(4), TXT, pct(P.cores[i]));
            }
            y += rw * (gh + S(8)) + S(14);
        }
        grid(d, L, R, y,
             {{"Utilisation", pct(snap->cpu)},
              {"Vitesse", P.mhz > 0 ? fr("%.2f GHz", P.mhz / 1000) : "–"},
              {"Vitesse de base", cpuI.baseMhz ? fr("%.2f GHz", cpuI.baseMhz / 1000.0) : "–"},
              {"Cœurs / logiques", to_string(cpuI.cores) + " / " + to_string(cpuI.logical)},
              {"Processus", to_string(P.procs)},
              {"Threads", to_string(P.threads)},
              {"Handles", to_string(P.handles)},
              {"PC allumé depuis", upt(GetTickCount64() / 1000)},
              {"Virtualisation", cpuI.virt ? "Activée" : "Désactivée"},
              {"Cache L1 / L2 / L3", bytes((double)cpuI.l1) + " / " + bytes((double)cpuI.l2) + " / " + bytes((double)cpuI.l3)},
              {"Sockets", to_string(cpuI.sockets)}});
    } else if (cur.k == "ram") {
        head("Mémoire", gb((double)snap->ramTotal) + " " + gGo + (form.empty() ? "" : " " + form));
        graph("Utilisation sur " + secs, gb((double)snap->ramTotal) + " " + gGo, ph["ram"], 0, -1, (float)snap->ramTotal, CR, CR,
              big, L, R);
        y += big + S(36);
        {
            text(d, fS, L, y, MUT, "Répartition");
            y += S(20);
            float T = (float)snap->ramTotal, x = L, ww = R - L;
            uint64_t av = snap->ramTotal - snap->ramUsed, ca = min(av, P.cached);
            pair<float, ImU32> z[] = {{snap->ramUsed / T, CR}, {ca / T, A(CR, .4f)}};
            d->AddRectFilled(V(L, y), V(R, y + S(16)), BG, RR(5));
            for (auto &k : z) {
                float w2 = ww * k.first;
                d->AddRectFilled(V(x, y), V(x + w2 - 1, y + S(16)), k.second, RR(3));
                x += w2;
            }
            y += S(22);
            text(d, fS, L, y, MUT, "Utilisée  ·  en cache (réutilisable)  ·  libre");
            y += S(32);
        }
        grid(d, L, R, y,
             {{"Utilisée", gb((double)snap->ramUsed) + " " + gGo},
              {"Disponible", gb((double)(snap->ramTotal - snap->ramUsed)) + " " + gGo},
              {"En cache", gb((double)P.cached) + " " + gGo},
              {"Compressée", P.compressed ? bytes((double)P.compressed) : "–"},
              {"Allouée / limite", gb((double)P.commit) + " / " + gb((double)P.commitMax) + " " + gGo},
              {"Réserve paginée", bytes((double)P.paged)},
              {"Réserve non paginée", bytes((double)P.nonpaged)},
              {"Vitesse", hwi.ramNow ? to_string(hwi.ramNow) + " MT/s" : "–"},
              {"Emplacements", sl ? to_string(us) + " sur " + to_string(sl) + " utilisés" : "–"}});
    } else if (cur.k == "gpu") {
        head("Carte graphique", snap->gpuName);
        static const pair<const char *, const char *> E[] = {
            {"3d", "3D"}, {"copy", "Copie"}, {"videodecode", "Décodage vidéo"}, {"videoencode", "Encodage vidéo"}};
        float gw = (R - L - S(14)) / 2, gh = max(S(70), big * .45f);
        for (int i = 0; i < 4; i++) {
            float x = L + (i % 2) * (gw + S(14));
            auto &h = ph[string("e") + E[i].first];
            graph(E[i].second, h.n ? pct(h.at(0, h.n - 1)) : "", h, 0, -1, 100, CV, CV, gh, x, x + gw);
            if (i % 2) y += gh + S(32);
        }
        graph("VRAM", gb((double)snap->vramTotal) + " " + gGo, ph["vram"], 0, -1, (float)max<uint64_t>(1, snap->vramTotal), CV,
              CV, gh, L, R);
        y += gh + S(34);
        vector<pair<string, string>> g = {
            {"Utilisation", pct(snap->gpu)},
            {"VRAM", gb((double)snap->vramUsed) + " / " + gb((double)snap->vramTotal) + " " + gGo},
            {"Mémoire partagée", gb((double)P.vshared) + " / " + gb((double)P.vsharedMax) + " " + gGo},
            {"Température", P.gpuTemp > 0 ? fr("%.0f °C", P.gpuTemp) : "–"},
            {"Ventilateur", P.gpuFan > 0 ? fr("%.0f tr/min", P.gpuFan) : "–"},
            {"Pilote", drv.empty() ? "–" : drv}};
        for (auto &e : P.eng)
            if (e.second > .5 && e.first != "3d" && e.first != "copy" && e.first != "videodecode" && e.first != "videoencode")
                g.push_back({e.first.compare(0, 7, "compute") == 0
                                 ? "Calcul" + (e.first.size() > 8 ? " " + e.first.substr(8) : "")
                                 : "Moteur " + e.first,
                             pct(e.second)});
        grid(d, L, R, y, g);
    } else if (cur.k[0] == 'd') {
        for (auto &x : P.disks)
            if ("d" + to_string(x.n) == cur.k) {
                auto &f = di[x.n];
                head(cur.t, f.model);
                float gh = big * .72f;
                graph("Temps d'activité sur " + secs, "100 %", ph[cur.k], 0, -1, 100, CDK, CDK, gh, L, R);
                y += gh + S(34);
                auto &h = ph["t" + to_string(x.n)];
                float m = 1024 * 1024;
                for (int i = 0; i < h.n; i++)
                    m = max(m, max(h.at(0, i), h.at(1, i)));
                gh *= .6f;
                graph("Débit : lecture et écriture", rateS(m), h, 0, 1, m * 1.05f, CD, CU, gh, L, R);
                y += gh + S(34);
                double fr_ = 0, to = 0;
                string ls = x.letters;
                for (size_t i = 0; i + 1 < ls.size(); i++)
                    if (ls[i + 1] == ':') {
                        ULARGE_INTEGER q, t;
                        wchar_t p[4] = {(wchar_t)ls[i], L':', L'\\', 0};
                        if (GetDiskFreeSpaceExW(p, &q, &t, 0)) {
                            fr_ += (double)q.QuadPart;
                            to += (double)t.QuadPart;
                        }
                    }
                grid(d, L, R, y,
                     {{"Activité", pct(x.active)},
                      {"Lecture", x.rd < 100 ? "0 " + uKo + "/s" : rateS(x.rd)},
                      {"Écriture", x.wr < 100 ? "0 " + uKo + "/s" : rateS(x.wr)},
                      {"Temps de réponse", fr("%.1f ms", x.ms)},
                      {"Capacité", f.size ? bytes((double)f.size) : "–"},
                      {"Espace libre", to > 0 ? bytes(fr_) + " (" + pct(100 * fr_ / to) + ")" : "–"},
                      {"Type", string(f.ssd == 1   ? "SSD"
                                      : f.ssd == 0 ? "Disque dur"
                                                   : "–") +
                                   (f.bus.empty() ? "" : " " + f.bus)}});
            }
    } else
        for (auto &x : P.nets)
            if ("n" + to_string(x.luid) == cur.k) {
                head(x.alias, x.desc);
                graph("Débit : réception et envoi, sur " + secs, rateS(cur.mx), ph[cur.k], 0, 1, cur.mx, CD, CU, big, L, R);
                y += big + S(36);
                grid(d, L, R, y,
                     {{"Réception", x.down < 100 ? "0 " + uKo + "/s" : rateS(x.down)},
                      {"Envoi", x.up < 100 ? "0 " + uKo + "/s" : rateS(x.up)},
                      {"Vitesse du lien", link(x.speed)},
                      {"Reçu / envoyé", bytes((double)x.inTot) + " / " + bytes((double)x.outTot)},
                      {"Adresse IPv4", x.ip4.empty() ? "–" : x.ip4},
                      {"Adresse IPv6", x.ip6.empty() ? "–" : x.ip6},
                      {"Adresse MAC", x.mac.empty() ? "–" : x.mac}});
            }
    ImGui::SetCursorScreenPos(o);
    ImGui::Dummy(V(1, y - o.y + S(10)));
    ImGui::EndChild();
}
// ---------- startup ----------
static vector<StartupItem> sit;
static double sitAt = -100;
static void startupUi(V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    if (ImGui::GetTime() - sitAt > 15) {
        sit = ReadStartup();
        sitAt = ImGui::GetTime();
        for (auto &s : sit)
            if (!s.path.empty() && !icons.count(low(s.path))) {
                for (auto &r : rowsG)
                    if (low(r.path) == low(s.path)) icons[low(s.path)] = icons[r.iconKey];
            }
    }
    static char q[80];
    find_(q, sizeof q, a, S(280));
    int on = 0;
    for (auto &s : sit)
        on += s.on;
    text(d, fB, a.x + S(296), a.y + S(8), MUT,
         to_string(on) + " sur " + to_string(sit.size()) +
             " se lancent avec Windows. Coupe ce qui ne sert pas pour démarrer plus vite.");
    a.y += S(46);
    static LSt st;
    vector<int> ix;
    string f = low(q);
    for (int i = 0; i < (int)sit.size(); i++)
        if (f.empty() || low(sit[i].name + " " + sit[i].company + " " + sit[i].cmd).find(f) != string::npos) ix.push_back(i);
    auto now = [&](const StartupItem &s) -> const Row * {
        for (auto &r : rowsG)
            if (!r.path.empty() && low(r.path) == low(s.path)) return &r;
        return nullptr;
    };
    stable_sort(ix.begin(), ix.end(), [&](int x, int z) {
        auto &A_ = sit[x], &B_ = sit[z];
        int c = 0;
        if (st.s == 1)
            c = low(A_.company).compare(low(B_.company));
        else if (st.s == 2)
            c = A_.where.compare(B_.where);
        else if (st.s == 3) {
            auto *r = now(A_), *t = now(B_);
            double u = r ? r->ram : 0, v = t ? t->ram : 0;
            c = u < v ? -1 : u > v;
        } else if (st.s == 4)
            c = (int)A_.on - (int)B_.on;
        else
            c = low(A_.name).compare(low(B_.name));
        return st.d ? c > 0 : c < 0;
    });
    listView(
        "st", a, b,
        {{"Programme", 0, false},
         {"Éditeur", 190, false},
         {"Lancé depuis", 180, false},
         {"RAM en ce moment", 130, true},
         {"Au démarrage", 110, true}},
        (int)ix.size(), st,
        [&](int i) {
            auto &s = sit[ix[i]];
            return to_string(s.kind) + s.key + s.val;
        },
        [&](ImDrawList *w, int i, int c, float x0, float x1, float y, bool h) {
            auto &s = sit[ix[i]];
            float ty = y + (S(42) - fB->FontSize) / 2;
            if (c == 0) {
                Row r;
                r.title = s.name;
                r.iconKey = low(s.path);
                icon(w, r, V(x0, y + S(11)), false);
                text(w, fB, x0 + S(32), ty, s.on ? TXT : MUT, fit(fB, s.name, x1 - x0 - S(32)));
                if (h) {
                    size_t q = s.path.find_last_of("\\/");
                    progTip("s" + s.key + s.val, s.name,
                            s.kind == 5         ? s.name + ".exe"
                            : q == string::npos ? s.path
                                                : s.path.substr(q + 1),
                            s.kind == 5 ? "x\\windowsapps\\" + s.cmd : s.path, s.company, "", false, false, s.cmd);
                }
            } else if (c == 1)
                text(w, fB, x0, ty, MUT, fit(fB, s.company, x1 - x0));
            else if (c == 2)
                text(w, fS, x0, ty + S(1), MUT, fit(fS, s.where, x1 - x0));
            else if (c == 3) {
                auto *r = now(s);
                textR(w, fB, x1, ty, r ? TXT : DIM, r ? bytes((double)r->ram) : "Fermé");
            } else if (toggle("t", V(x1 - S(38), y + S(10)), s.on)) {
                bool n = !s.on;
                if (SetStartup(s, n)) {
                    sit[ix[i]].on = n;
                    say(s.name + (n ? " se lancera" : " ne se lancera plus") + " avec Windows");
                } else
                    say("Modification refusée par Windows", true);
            }
        },
        [&](int i, int b) {
            if (b && !sit[ix[i]].path.empty()) {
                Row r;
                r.path = sit[ix[i]].path;
                openLoc(r);
            }
        },
        "Aucun programme au démarrage", 42);
}
// ---------- services ----------
static vector<Svc> svcs;
static double svAt = -100;
static bool svBusy = false;
static void servicesUi(V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    if (!svBusy && ImGui::GetTime() - svAt > 4) {
        svBusy = true;
        svAt = ImGui::GetTime();
        thread([] {
            auto v = ReadServices();
            {
                lock_guard<mutex> l(gmx);
                svNew = v;
                svRdy = true;
            }
            SetEvent(evUi);
        }).detach();
    }
    {
        lock_guard<mutex> l(gmx);
        if (svRdy) {
            svRdy = false;
            svBusy = false;
            svcs = svNew;
        }
    }
    static char q[80];
    static int fl = 0;
    find_(q, sizeof q, a, S(280));
    float x = a.x + S(292);
    static const char *F[] = {"Tous", "Actifs", "Arrêtés"};
    for (int i = 0; i < 3; i++) {
        float w = tw(fB, F[i]) + S(24);
        if (btn(F[i], F[i], V(x, a.y), S(34), fl == i ? B2 : PANEL, HOVER, fl == i ? TXT : MUT, 0, true, w)) fl = i;
        x += w + S(6);
    }
    int run = 0;
    for (auto &s : svcs)
        run += s.state == 4;
    text(d, fB, x + S(10), a.y + S(8), MUT, to_string(run) + " actifs sur " + to_string(svcs.size()));
    if (btn("msc", "Ouvrir services.msc", V(b.x - S(170), a.y), S(34), PANEL, HOVER, TXT, 0, true, S(170)))
        ShellExecuteW(hw, L"open", L"services.msc", 0, 0, SW_SHOWNORMAL);
    a.y += S(46);
    static LSt st;
    vector<int> ix;
    string f = low(q);
    for (int i = 0; i < (int)svcs.size(); i++) {
        auto &s = svcs[i];
        if ((fl == 1 && s.state != 4) || (fl == 2 && s.state != 1)) continue;
        if (f.empty() || low(s.name + " " + s.disp).find(f) != string::npos || to_string(s.pid) == f) ix.push_back(i);
    }
    auto SN = [](int s) {
        return s == 4 ? "Actif" : s == 1 ? "Arrêté" : s == 2 ? "Démarre…" : s == 3 ? "S'arrête…" : "En pause";
    };
    auto TN = [](const Svc &s) {
        return s.start == 2   ? (s.delayed ? "Auto (différé)" : "Automatique")
               : s.start == 3 ? "Manuel"
               : s.start == 4 ? "Désactivé"
                              : "–";
    };
    stable_sort(ix.begin(), ix.end(), [&](int p, int z) {
        auto &A_ = svcs[p], &B_ = svcs[z];
        int c = 0;
        if (st.s == 1)
            c = low(A_.name).compare(low(B_.name));
        else if (st.s == 2)
            c = (int)A_.pid - (int)B_.pid;
        else if (st.s == 3)
            c = strcmp(TN(A_), TN(B_));
        else if (st.s == 4)
            c = A_.state - B_.state;
        else
            c = low(A_.disp).compare(low(B_.disp));
        return st.d ? c > 0 : c < 0;
    });
    const Svc *sel = nullptr;
    for (auto &s : svcs)
        if (s.name == st.sel) sel = &s;
    float bh = sel ? S(104) : 0;
    V lb(b.x, b.y - (sel ? bh + S(12) : 0));
    listView(
        "sv", a, lb,
        {{"Service", 0, false}, {"Nom", 190, false}, {"PID", 70, true}, {"Démarrage", 140, false}, {"État", 100, false}},
        (int)ix.size(), st, [&](int i) { return svcs[ix[i]].name; },
        [&](ImDrawList *w, int i, int c, float x0, float x1, float y, bool) {
            auto &s = svcs[ix[i]];
            float ty = y + (S(34) - fB->FontSize) / 2;
            if (c == 0)
                text(w, fB, x0, ty, TXT, fit(fB, s.disp, x1 - x0));
            else if (c == 1)
                text(w, fS, x0, ty + S(1), MUT, fit(fS, s.name, x1 - x0));
            else if (c == 2)
                textR(w, fB, x1, ty, s.pid ? TXT : DIM, s.pid ? to_string(s.pid) : "–");
            else if (c == 3)
                text(w, fB, x0 + S(8), ty, s.start == 4 ? DIM : MUT, TN(s));
            else {
                w->AddCircleFilled(V(x0 + S(5), y + S(17)), S(3.5f), s.state == 4 ? CR : s.state == 1 ? DIM : CV);
                text(w, fB, x0 + S(16), ty, s.state == 4 ? TXT : MUT, SN(s.state));
            }
        },
        nullptr, svcs.empty() ? "Lecture des services…" : "Aucun service ne correspond", 34);
    if (sel) {
        V p(a.x, b.y - bh);
        d->AddRectFilled(p, b, PANEL, RR(10));
        brd(d, p, b);
        static string dn, ds;
        if (dn != sel->name) {
            dn = sel->name;
            ds = SvcDesc(dn);
        }
        float L = p.x + S(16), R = b.x - S(16);
        text(d, fM, L, p.y + S(12), TXT, fit(fM, sel->disp, S(420)));
        string n = sel->name, t = sel->disp;
        float bx = R;
        auto act = [&](const char *l, int w, bool en) {
            float bw = tw(fB, l) + S(26);
            bx -= bw;
            if (btn(l, l, V(bx, p.y + S(9)), S(30), B1, B2, TXT, 0, en, bw)) {
                auto go = [n, t, w] {
                    say("Patiente…");
                    svAt = ImGui::GetTime() - 3;
                    bg([n, t, w](bool &k) {
                        string e;
                        k = SvcDo(n, w, e);
                        return k ? t + (w == 0 ? " arrêté" : w == 1 ? " démarré" : " redémarré") : "Échec : " + e;
                    });
                };
                if (w == 1)
                    go();
                else
                    doAsk((w ? "Redémarrer " : "Arrêter ") + t + " ?",
                          "Ce qui dépend de ce service peut cesser de marcher" +
                              string(w ? " un instant." : " jusqu'à son redémarrage."),
                          w ? "Redémarrer" : "Arrêter", go);
            }
            bx -= S(8);
        };
        act("Redémarrer", 2, sel->state == 4 && sel->canStop);
        act("Arrêter", 0, sel->state == 4 && sel->canStop);
        act("Démarrer", 1, sel->state == 1 && sel->start != 4);
        auto ty = [&](const char *l, int v) {
            float bw = tw(fB, l) + S(22);
            bx -= bw;
            bool on = sel->start == v;
            if (btn(l, l, V(bx, p.y + S(9)), S(30), on ? B2 : POP, B2, on ? TXT : MUT, 0, true, bw) && !on) {
                auto go = [n, t, v] {
                    string e;
                    if (SvcStart(n, v, e))
                        say(t + (v == 2 ? " : démarrage automatique" : v == 3 ? " : démarrage manuel" : " désactivé"));
                    else
                        say("Échec : " + e, true);
                    svAt = -100;
                };
                if (v == 4)
                    doAsk("Désactiver " + t + " ?",
                          "Il ne pourra plus démarrer, même si un programme en a besoin. Tu pourras le remettre ici.",
                          "Désactiver", go);
                else
                    go();
            }
            bx -= S(4);
        };
        bx -= S(10);
        ty("Désactivé", 4);
        ty("Manuel", 3);
        ty("Auto", 2);
        string z = ds.empty() ? "Pas de description." : ds;
        d->PushClipRect(V(L, p.y), V(R, b.y - S(8)), true);
        para(d, fS, L, p.y + S(50), R - L, MUT, z);
        d->PopClipRect();
    }
}
// ---------- history ----------
static void histUi(V a, V b) {
    auto *d = ImGui::GetWindowDrawList();
    static char q[80];
    find_(q, sizeof q, a, S(280));
    time_t t = hSince;
    tm z;
    localtime_s(&z, &t);
    char ds[64];
    snprintf(ds, 64, "%02d/%02d/%04d à %02d h %02d", z.tm_mday, z.tm_mon + 1, z.tm_year + 1900, z.tm_hour, z.tm_min);
    text(d, fB, a.x + S(296), a.y + S(8), MUT, string("Depuis le ") + ds + ", quand Vigie est ouvert.");
    if (btn("rz", "Effacer", V(b.x - S(90), a.y), S(34), PANEL, HOVER, TXT, 0, true, S(90)))
        doAsk("Effacer l'historique ?", "Les compteurs repartent de zéro.", "Effacer", [] {
            happ.clear();
            hSince = _time64(0);
            histSave();
        });
    a.y += S(46);
    static LSt st{1, true, ""};
    struct H {
        const string *k;
        const HApp *h;
    };
    vector<H> v;
    string f = low(q);
    for (auto &h : happ)
        if (f.empty() || low(h.second.title).find(f) != string::npos) v.push_back({&h.first, &h.second});
    sort(v.begin(), v.end(), [&](const H &x, const H &y) {
        double c = 0;
        if (st.s == 0)
            c = low(x.h->title).compare(low(y.h->title));
        else {
            auto g = [&](const HApp &h) { return st.s == 1 ? h.cpu : st.s == 2 ? h.d : st.s == 3 ? h.u : h.d + h.u; };
            c = g(*x.h) - g(*y.h);
        }
        return c == 0 ? *x.k < *y.k : st.d ? c > 0 : c < 0;
    });
    auto ct = [](double s) {
        char b[32];
        snprintf(b, 32, "%d:%02d:%02d", (int)(s / 3600), (int)(s / 60) % 60, (int)s % 60);
        return string(b);
    };
    listView(
        "hi", a, b,
        {{"Programme", 0, false},
         {"Temps processeur", 150, true},
         {"Reçu", 120, true},
         {"Envoyé", 120, true},
         {"Réseau total", 130, true}},
        (int)v.size(), st, [&](int i) { return *v[i].k; },
        [&](ImDrawList *w, int i, int c, float x0, float x1, float y, bool hv) {
            auto &h = *v[i].h;
            float ty = y + (S(38) - fB->FontSize) / 2;
            if (c == 0) {
                Row r;
                r.title = h.title;
                r.iconKey = v[i].k->size() > 2 ? v[i].k->substr(2) : "";
                icon(w, r, V(x0, y + S(9)), false);
                text(w, fB, x0 + S(32), ty, TXT, fit(fB, h.title, x1 - x0 - S(32)));
                if (hv) {
                    string pa = v[i].k->size() > 2 ? v[i].k->substr(2) : "";
                    size_t q = pa.find_last_of('\\');
                    string co;
                    for (auto &z : rowsG)
                        if (z.key == *v[i].k) co = snap->procs[z.idx[0]].company;
                    progTip("h" + pa, h.title, q == string::npos ? pa : pa.substr(q + 1), q == string::npos ? "" : pa, co, "",
                            false, false);
                }
            } else {
                string s = c == 1 ? ct(h.cpu) : bytes(c == 2 ? h.d : c == 3 ? h.u : h.d + h.u);
                textR(w, fB, x1, ty, s == "0" || s == "0:00:00" ? DIM : TXT, s);
            }
        },
        nullptr, "Rien d'enregistré pour l'instant");
}
// ---------- users ----------
static void usersUi(V a, V b) {
    static vector<Sess> ss;
    static double at = -100;
    if (ImGui::GetTime() - at > 5) {
        ss = ReadSessions();
        at = ImGui::GetTime();
    }
    static LSt st{0, false, ""};
    struct T {
        int n = 0;
        double cpu = 0, net = 0, disk = 0;
        uint64_t ram = 0, vram = 0;
    };
    map<DWORD, T> m;
    for (auto &p : snap->procs) {
        auto &t = m[p.session];
        t.n++;
        t.cpu += p.cpu;
        t.ram += p.ram;
        t.vram += p.vram;
        t.net += p.down + p.up;
        t.disk += p.rd + p.wr;
    }
    vector<Sess> v = ss;
    stable_sort(v.begin(), v.end(), [&](const Sess &x, const Sess &y) {
        auto &p = m[x.id], &q = m[y.id];
        double c = st.s == 0   ? (double)y.me - x.me
                   : st.s == 1 ? p.n - q.n
                   : st.s == 2 ? p.cpu - q.cpu
                   : st.s == 3 ? (double)p.ram - q.ram
                   : st.s == 4 ? (double)p.vram - q.vram
                               : p.net - q.net;
        return st.d ? c > 0 : c < 0;
    });
    listView(
        "us", a, b,
        {{"Session", 0, false},
         {"Processus", 100, true},
         {"CPU", 80, true},
         {"RAM", 100, true},
         {"VRAM", 100, true},
         {"Réseau", 110, true},
         {"", 284, true}},
        (int)v.size(), st, [&](int i) { return to_string(v[i].id); },
        [&](ImDrawList *w, int i, int c, float x0, float x1, float y, bool) {
            auto &s = v[i];
            auto &t = m[s.id];
            float ty = y + (S(52) - fB->FontSize) / 2;
            if (c == 0) {
                string n = s.user.empty() ? "Services Windows" : s.user;
                text(w, fM, x0, y + S(8), TXT, fit(fM, n + (s.me ? " (toi)" : ""), x1 - x0));
                text(w, fS, x0, y + S(29), DIM,
                     s.user.empty() ? "Processus du système"
                     : s.state == 0 ? "Connecté"
                     : s.state == 4 ? "Déconnecté, programmes toujours ouverts"
                                    : "Inactif");
            } else if (c < 6) {
                string z = c == 1   ? to_string(t.n)
                           : c == 2 ? pct(t.cpu)
                           : c == 3 ? bytes((double)t.ram)
                           : c == 4 ? (snap->gpuOk ? bytes((double)t.vram) : "–")
                                    : rateS(t.net);
                textR(w, fB, x1, ty, z == "0" || z == "0 %" || z == "–" ? DIM : TXT, z);
            } else if (!s.user.empty()) {
                DWORD id = s.id;
                string u = s.user;
                if (btn("lo", "Fermer la session", V(x1 - S(140), y + S(10)), S(32), DNG, DNGH, DNGT, 0, true, S(140)))
                    doAsk("Fermer la session de " + u + " ?",
                          "Tous ses programmes seront fermés. Le travail non enregistré sera perdu.", "Fermer la session", [id] {
                              if (!SessDo(id, true)) say("Refusé par Windows", true);
                          });
                if (btn("dc", "Déconnecter", V(x1 - S(248), y + S(10)), S(32), B1, B2, TXT, 0, true, S(100)))
                    doAsk("Déconnecter " + u + " ?", "Retour à l'écran de connexion. Les programmes restent ouverts.",
                          "Déconnecter", [id] {
                              if (!SessDo(id, false)) say("Refusé par Windows", true);
                          });
            }
        },
        nullptr, "Aucune session", 52);
}
static void tasksUi(int t, V a, V b) {
    ImGui::PushID(t);
    if (t == 2)
        perfUi(a, b);
    else if (t == 3)
        startupUi(a, b);
    else if (t == 4)
        servicesUi(a, b);
    else if (t == 5)
        histUi(a, b);
    else
        usersUi(a, b);
    ImGui::PopID();
}
