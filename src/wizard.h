// Install and uninstall window (included by main.cpp)
static int wiz = 0; // 0 normal Vigie, 1 install, 2 uninstall
static int wpage = 0, wres = 0;
static bool oDesk = true, oPin = true, oRepl = false, oWipe = false, wWas = false;
static atomic<bool> wDone{false};
static string wErr;
static ID3D11ShaderResourceView *phare() {
    static ID3D11ShaderResourceView *t = 0;
    static ID3D11Device *dv = 0;
    static int sz = 0;
    int n = (int)S(104);
    if (t && dv == dev && sz == n) return t;
    dv = dev;
    sz = n;
    t = 0; // the old texture goes away with the old device
    HICON h = (HICON)LoadImageW(GetModuleHandleW(0), MAKEINTRESOURCEW(1), IMAGE_ICON, 256, 256, 0);
    if (!h) return 0;
    BITMAPINFO bi{};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), 256, -256, 1, 32};
    void *b = 0;
    HDC dc = CreateCompatibleDC(0);
    HBITMAP bm = CreateDIBSection(dc, &bi, 0, &b, 0, 0);
    if (bm) {
        auto o = SelectObject(dc, bm);
        memset(b, 0, 256 * 256 * 4);
        DrawIconEx(dc, 0, 0, h, 256, 256, 0, 0, DI_NORMAL);
        GdiFlush();
        IconPix p;
        p.w = p.h = 256;
        p.px.resize(65536);
        auto *q = (uint32_t *)b;
        for (int i = 0; i < 65536; i++) {
            uint32_t c = q[i], a = c >> 24, r = (c >> 16) & 255, g = (c >> 8) & 255, l = c & 255;
            if (a && a < 255) {
                r = min(255u, r * 255 / a);
                g = min(255u, g * 255 / a);
                l = min(255u, l * 255 / a);
            }
            p.px[i] = a << 24 | l << 16 | g << 8 | r;
        }
        t = mkTex(p, n);
        SelectObject(dc, o);
        DeleteObject(bm);
    }
    DeleteDC(dc);
    DestroyIcon(h);
    return t;
}
static string wMsg(int r) {
    switch (r) {
    case W_REFUSED:
        return "Windows a besoin de ton accord pour continuer. Rien n'a été modifié.";
    case W_BUSY:
        return "Vigie est encore ouvert et ne se ferme pas. Ferme-le puis réessaie.";
    case W_REPL:
        return "Le remplacement du Gestionnaire des tâches a été bloqué, sans doute par l'antivirus.";
    case W_LNK:
        return "Un raccourci n'a pas pu être créé.";
    }
    return "Windows a refusé l'opération. Vérifie l'antivirus puis réessaie.";
}
static void wGo(wstring args) {
    wpage = 1;
    wDone = false;
    wErr.clear();
    thread([args] {
        CoInitializeEx(0, COINIT_APARTMENTTHREADED);
        if (wiz == 2) RunSelf(L"--desepingler", false, true);
        wres = RunSelf(args, true, true);
        if (wiz == 2 && !wres && oWipe) WipeSettings();
        wDone = true;
        PostMessageW(hw, WM_NULL, 0, 0);
        CoUninitialize();
    }).detach();
}
static void wizUi() {
    auto &io = ImGui::GetIO();
    float W = io.DisplaySize.x, H = io.DisplaySize.y;
    ImGui::SetNextWindowPos(V(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("w", 0,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    auto *d = ImGui::GetWindowDrawList();
    deco(d, W, H);
    float L = S(36), R = W - S(36), y = S(30);
    if (auto *t = phare()) d->AddImage((ImTextureID)(intptr_t)t, V(L, y), V(L + S(104), y + S(104)));
    lookMenus(R, S(18));
    float tx = L + S(126);
    auto head = [&](const char *t, const string &s) {
        text(d, fL, tx, y + S(30), TXT, fit(fL, t, R - tx));
        para(d, fB, tx, y + S(68), R - tx, MUT, s);
    };
    float by = H - S(58), bh = S(38);
    auto two = [&](const char *a, const char *b, ImU32 c, ImU32 ch) {
        float w2 = max(S(130), tw(fB, b) + S(36)), w1 = tw(fB, a) + S(30);
        int r = 0;
        if (btn("w2", b, V(R - w2, by), bh, c, ch, ::on(c), 0, true, w2)) r = 2;
        if (btn("w1", a, V(R - w2 - S(10) - w1, by), bh, B1, B2, TXT, 0, true, w1)) r = 1;
        return r;
    };
    auto opt = [&](const char *id, bool &v, float yy, const char *t, const char *s) {
        float n = S(18), w = R - L - S(56);
        float h = S(42) + (s ? paraH(fS, w, s) + S(5) : 0);
        V a(L, yy), b(R, yy + h);
        bool ho;
        if (hit(id, a, b, &ho)) v = !v;
        d->AddRectFilled(a, b, ho ? HOVER : PANEL, RR(9));
        brd(d, a, b);
        check(d, V(L + S(14), yy + S(12)), v, ho, n);
        text(d, fM, L + S(44), yy + S(11), TXT, t);
        if (s) para(d, fS, L + S(44), yy + S(35), w, MUT, s);
        return yy + h + S(8);
    };
    if (wpage == 1 && wDone) {
        wDone = false;
        SetForegroundWindow(hw);
        if (wres == 0 || (wiz == 1 && (wres == W_REPL || wres == W_LNK))) {
            wpage = 2;
            if (wres) wErr = wMsg(wres);
            if (wiz == 1 && oPin) PinStart();
        } else {
            wpage = 0;
            wErr = wMsg(wres);
        }
    }
    if (wiz == 1 && wpage == 0) {
        head("Installer Vigie", wWas ? "Vigie est déjà installé. Cette version va remplacer l'ancienne, tes réglages sont gardés."
                                     : "Voir et maîtriser ce qui tourne sur ton PC.");
        float q = S(158);
        q = opt("o1", oDesk, q, "Mettre une icône sur le Bureau", 0);
        q = opt("o2", oPin, q, "Épingler à la barre des tâches", "Selon la version de Windows, il te demandera de confirmer.");
        q = opt("o3", oRepl, q, "Ouvrir Vigie à la place du Gestionnaire des tâches",
                "Avec Ctrl+Maj+Échap, ou Ctrl+Alt+Suppr puis « Gestionnaire des tâches ». Se coupe à tout moment dans Outils.");
        if (!wErr.empty()) para(d, fB, L, q + S(4), R - L, RED, wErr);
        int r = two("Utiliser sans installer", wWas ? "Mettre à jour" : "Installer", ACC, ACCH);
        if (r == 2) wGo(wstring(L"--faire-installation") + (oDesk ? L" bureau" : L"") + (oRepl ? L" remplacer" : L""));
        if (r == 1) {
            RunSelf(L"--portable", false, false);
            PostQuitMessage(0);
        }
    } else if (wiz == 2 && wpage == 0) {
        head("Désinstaller Vigie ?",
             "Le programme, ses raccourcis et le remplacement du Gestionnaire des tâches seront retirés.");
        float q = opt("o4", oWipe, S(158), "Effacer aussi mes réglages et l'historique", 0);
        if (!wErr.empty()) para(d, fB, L, q + S(4), R - L, RED, wErr);
        int r = two("Annuler", "Désinstaller", DSO, DSOH);
        if (r == 2) wGo(L"--faire-desinstallation");
        if (r == 1) PostQuitMessage(0);
    } else if (wpage == 1) {
        head(wiz == 1 ? "Installation…" : "Désinstallation…", "Accepte la demande de Windows si elle apparaît.");
        float x0 = L, x1 = R, yy = S(190), w = (x1 - x0) * .28f, t = (float)fmod(ImGui::GetTime() * .7, 1.0),
              x = x0 - w + (x1 - x0 + w) * t;
        d->AddRectFilled(V(x0, yy), V(x1, yy + S(6)), B1, S(3));
        d->AddRectFilled(V(max(x0, x), yy), V(min(x1, x + w), yy + S(6)), ACC, S(3));
        frames = max(frames, 3);
    } else if (wiz == 1) {
        head("Vigie est installé", "Tu le retrouves dans le menu Démarrer.");
        float q = S(166);
        auto line = [&](ImU32 c, const string &s) {
            d->AddCircleFilled(V(L + S(5), q + S(9)), S(4), c);
            q += para(d, fB, L + S(22), q, R - L - S(22), TXT, s) + S(14);
        };
        int p = oPin ? PinTick() : PIN_IDLE;
        if (p == PIN_WAIT) frames = max(frames, 3);
        if (!wErr.empty()) line(RED, wErr);
        if (p == PIN_WAIT) line(MUT, "Épinglage à la barre des tâches… réponds à Windows s'il te pose la question.");
        if (p == PIN_OK) line(CR, "Vigie est épinglé à la barre des tâches.");
        if (p == PIN_NO)
            line(CV, "Vigie n'a pas été épinglé. Pour le faire toi-même : ouvre Vigie, clic droit sur son icône dans la barre "
                     "des tâches, puis « Épingler à la barre des tâches ».");
        if (oRepl && wres != W_REPL)
            line(CR, "Ctrl+Maj+Échap ouvre maintenant Vigie. Avec Ctrl+Alt+Suppr, choisis « Gestionnaire des tâches ».");
        int r = two("Fermer", "Lancer Vigie", ACC, ACCH);
        if (r == 2) {
            AllowSetForegroundWindow(ASFW_ANY);
            ShellExecuteW(hw, L"open", InstExe().c_str(), 0, InstDir().c_str(), SW_SHOWNORMAL);
        }
        if (r) PostQuitMessage(0);
    } else {
        head("Vigie est désinstallé",
             oWipe ? "Tes réglages ont été effacés aussi." : "Tes réglages sont gardés, au cas où tu le réinstalles.");
        float w = S(130);
        if (btn("w3", "Fermer", V(R - w, by), bh, ACC, ACCH, ::on(ACC), 0, true, w)) PostQuitMessage(0);
    }
    if (ImGui::GetTime() - toastT < 5) text(d, fS, L, by - S(24), toastErr ? RED : MUT, fit(fS, toast, R - L));
    ImGui::End();
}
