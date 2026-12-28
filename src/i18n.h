// Translation: every displayed text goes through tr(). The keys are the French texts, {} = variable part.
#include <functional>
extern char gDec;
extern string gGo;
static string uKo = "Ko", uMo = "Mo";
struct Tpl {
    vector<string> k;
    string v;
    int len;
};
static unordered_map<string, string> dic, trC;
static vector<Tpl> tpls;
static string lang = "fr";
static bool rtl = false;
struct LangD {
    const char *code, *name, *sc;
};
static const LangD LG[] = {{"fr", "Français", "FR"},   {"en", "English", "EN"}, {"es", "Español", "ES"},
                           {"pt", "Português", "PT"},  {"de", "Deutsch", "DE"}, {"it", "Italiano", "IT"},
                           {"nl", "Nederlands", "NL"}, {"pl", "Polski", "PL"},  {"ru", "Русский", "RU"},
                           {"tr", "Türkçe", "TR"},     {"ar", "العربية", "AR"}, {"zh", "简体中文", "ZH"},
                           {"ja", "日本語", "JA"},     {"ko", "한국어", "KO"}};
static const int NLG = sizeof LG / sizeof *LG;
static vector<string> splitS(const string &s, const string &d) {
    vector<string> r;
    size_t p = 0, q;
    while ((q = s.find(d, p)) != string::npos) {
        r.push_back(s.substr(p, q - p));
        p = q + d.size();
    }
    r.push_back(s.substr(p));
    return r;
}
static vector<string> langTable() {
    static vector<string> L;
    if (L.empty()) {
        HMODULE m = GetModuleHandleW(0);
        HRSRC r = FindResourceW(m, MAKEINTRESOURCEW(104), (LPCWSTR)RT_RCDATA);
        string s((const char *)LockResource(LoadResource(m, r)), SizeofResource(m, r));
        for (auto &l : splitS(s, "\n")) {
            while (!l.empty() && l.back() == '\r')
                l.pop_back();
            if (!l.empty()) L.push_back(l);
        }
    }
    return L;
}
static void addKey(const string &k, const string &v) {
    if (v.empty()) return;
    if (k.find("{}") == string::npos) {
        dic[k] = v;
        return;
    }
    Tpl t;
    t.k = splitS(k, "{}");
    t.v = v;
    t.len = 0;
    for (auto &x : t.k)
        t.len += (int)x.size();
    tpls.push_back(t);
}
static bool tplMatch(const Tpl &t, const string &s, vector<string> &c) {
    size_t n = t.k.size();
    auto &a = t.k[0], &z = t.k[n - 1];
    if ((int)s.size() < t.len + (int)n - 1 || s.compare(0, a.size(), a) || s.compare(s.size() - z.size(), z.size(), z))
        return false;
    size_t p = a.size(), end = s.size() - z.size();
    for (size_t i = 1; i + 1 < n; i++) {
        size_t q = s.find(t.k[i], p + 1);
        if (q == string::npos || q + t.k[i].size() > end) return false;
        c.push_back(s.substr(p, q - p));
        p = q + t.k[i].size();
    }
    if (p >= end) return false;
    c.push_back(s.substr(p, end - p));
    return true;
}
static string trRaw(const string &s, int dep) {
    if (s.size() < 2 || dep > 5) return s;
    auto i = dic.find(s);
    if (i != dic.end()) return i->second;
    bool al = false;
    for (unsigned char c : s)
        if (isalpha(c) || c > 127) {
            al = true;
            break;
        }
    if (!al) return s;
    for (const char *sep : {"\n", "   ·   ", "  ·  "})
        if (s.find(sep) != string::npos) {
            string r;
            auto v = splitS(s, sep);
            for (size_t k = 0; k < v.size(); k++)
                r += (k ? sep : "") + trRaw(v[k], dep + 1);
            return r;
        }
    for (auto &t : tpls) {
        vector<string> c;
        if (!tplMatch(t, s, c)) continue;
        string r;
        size_t w = 0;
        for (size_t k = 0; k < t.v.size();) {
            if (t.v[k] == '{') {
                size_t e = t.v.find('}', k);
                if (e != string::npos && e - k < 3) {
                    size_t g = e - k == 2 ? (size_t)(t.v[k + 1] - '1') : w++;
                    r += trRaw(g < c.size() ? c[g] : "", dep + 1);
                    k = e + 1;
                    continue;
                }
            }
            r += t.v[k++];
        }
        return r;
    }
    if (dep && s.find(", ") != string::npos) {
        string r;
        auto v = splitS(s, ", ");
        for (size_t k = 0; k < v.size(); k++)
            r += (k ? ", " : "") + trRaw(v[k], dep + 1);
        return r;
    }
    if (dep && s[0] >= 'a' && s[0] <= 'z') {
        string u = s;
        u[0] -= 32;
        auto j = dic.find(u);
        if (j != dic.end()) {
            string r = j->second;
            if (lang != "de" && r.size() > 1 && r[0] >= 'A' && r[0] <= 'Z' && r[1] >= 'a') r[0] += 32;
            return r;
        }
    }
    return s;
}
static const string &tr(const string &s) {
    if (lang == "fr" || s.empty()) return s;
    auto i = trC.find(s);
    if (i != trC.end()) return i->second;
    if (trC.size() > 9000) trC.clear();
    string r = trRaw(s, 0);
    return trC[s] = r;
}
// ---------- Arabic: joined letter forms and reading order ----------
static int cpAt(const string &s, size_t &i) {
    unsigned char c = s[i++];
    if (c < 0x80) return c;
    int n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1, v = c & (0x3F >> n);
    while (n-- && i < s.size())
        v = v << 6 | (s[i++] & 0x3F);
    return v;
}
static void cpOut(string &r, int c) {
    if (c < 0x80)
        r += (char)c;
    else if (c < 0x800) {
        r += (char)(0xC0 | c >> 6);
        r += (char)(0x80 | (c & 63));
    } else if (c < 0x10000) {
        r += (char)(0xE0 | c >> 12);
        r += (char)(0x80 | (c >> 6 & 63));
        r += (char)(0x80 | (c & 63));
    } else {
        r += (char)(0xF0 | c >> 18);
        r += (char)(0x80 | (c >> 12 & 63));
        r += (char)(0x80 | (c >> 6 & 63));
        r += (char)(0x80 | (c & 63));
    }
}
static int arForm(int c, int &n) {
    static const int F[] = {0xFE80, 1, 0xFE81, 2, 0xFE83, 2, 0xFE85, 2, 0xFE87, 2, 0xFE89, 4, 0xFE8D, 2, 0xFE8F, 4, 0xFE93, 2,
                            0xFE95, 4, 0xFE99, 4, 0xFE9D, 4, 0xFEA1, 4, 0xFEA5, 4, 0xFEA9, 2, 0xFEAB, 2, 0xFEAD, 2, 0xFEAF, 2,
                            0xFEB1, 4, 0xFEB5, 4, 0xFEB9, 4, 0xFEBD, 4, 0xFEC1, 4, 0xFEC5, 4, 0xFEC9, 4, 0xFECD, 4},
                     G[] = {0xFED1, 4, 0xFED5, 4, 0xFED9, 4, 0xFEDD, 4, 0xFEE1, 4,
                            0xFEE5, 4, 0xFEE9, 4, 0xFEED, 2, 0xFEEF, 2, 0xFEF1, 4};
    if (c >= 0x621 && c <= 0x63A) {
        n = F[(c - 0x621) * 2 + 1];
        return F[(c - 0x621) * 2];
    }
    if (c >= 0x641 && c <= 0x64A) {
        n = G[(c - 0x641) * 2 + 1];
        return G[(c - 0x641) * 2];
    }
    n = 0;
    return 0;
}
static string arabic(const string &s) {
    vector<int> u;
    bool any = false;
    for (size_t i = 0; i < s.size();) {
        int c = cpAt(s, i);
        if (c >= 0x64B && c <= 0x652) continue;
        if (c >= 0x600 && c < 0x700) any = true;
        u.push_back(c);
    }
    if (!any) return s;
    vector<int> o;
    for (size_t i = 0; i < u.size(); i++) {
        int n, b = arForm(u[i], n);
        if (!b) {
            o.push_back(u[i]);
            continue;
        }
        int pn = 0;
        bool pj = i > 0 && arForm(u[i - 1], pn) && pn == 4;
        if (u[i] == 0x644 && i + 1 < u.size()) {
            int a = u[i + 1], l = a == 0x622 ? 0xFEF5 : a == 0x623 ? 0xFEF7 : a == 0x625 ? 0xFEF9 : a == 0x627 ? 0xFEFB : 0;
            if (l) {
                o.push_back(l + pj);
                i++;
                continue;
            }
        }
        int nn = 0;
        bool nj = n == 4 && i + 1 < u.size() && arForm(u[i + 1], nn) && nn > 1;
        o.push_back(b + (pj && n > 1 ? (nj ? 3 : 1) : nj ? 2 : 0));
    }
    auto isA = [](int c) { return (c >= 0x600 && c < 0x700) || (c >= 0xFB50 && c < 0xFF00); };
    auto isL = [&](int c) { return (c < 128 && isalnum(c)) || (c >= 0xC0 && c < 0x530); };
    vector<int> r;
    for (int e = (int)o.size(); e > 0;) {
        int c = o[e - 1];
        auto lt = [&](int x) { return isL(x) || x == '%' || x == '+'; };
        if (lt(c)) {
            int b = e - 1, last = b;
            while (b >= 0 && !isA(o[b])) {
                if (isL(o[b])) last = b;
                b--;
            }
            while (last > 0 && strchr("+\\-.", o[last - 1] < 128 && o[last - 1] > 0 ? o[last - 1] : '?'))
                last--;
            for (int k = last; k < e; k++)
                r.push_back(o[k]);
            e = last;
        } else {
            r.push_back(c == '('    ? ')'
                        : c == ')'  ? '('
                        : c == '['  ? ']'
                        : c == ']'  ? '['
                        : c == 0xAB ? 0xBB
                        : c == 0xBB ? 0xAB
                                    : c);
            e--;
        }
    }
    string q;
    for (int c : r)
        cpOut(q, c);
    return q;
}
// ---------- characters missing from the base font: loaded from Windows fonts when they appear ----------
static set<int> extraG;
static bool fontDirty = false;
static bool baseCp(int c) {
    return c < 0x250 || (c >= 0x370 && c < 0x530) || (c >= 0x2010 && c < 0x2040) || c == 0x20AC || c == 0x2122 ||
           (c >= 0x2190 && c < 0x219A) || c == 0x2212;
}
static void noteG(const string &s) {
    for (size_t i = 0; i < s.size();) {
        if ((unsigned char)s[i] < 0x80) {
            i++;
            continue;
        }
        int c = cpAt(s, i);
        if (!baseCp(c) && c < 0x10000 && extraG.size() < 6000 && extraG.insert(c).second) fontDirty = true;
    }
}
static string disp(const string &s) {
    const string &t = tr(s);
    bool hi = false;
    for (unsigned char c : t)
        if (c >= 0xD6) {
            hi = true;
            break;
        }
    if (!hi) return t;
    string r;
    if (rtl && t.find("·") != string::npos) {
        const char *sp = t.find("   ·   ") != string::npos ? "   ·   " : "  ·  ";
        auto v = splitS(t, sp);
        for (size_t k = 0; k < v.size(); k++)
            r += (k ? sp : "") + arabic(v[k]);
    } else
        r = arabic(t);
    noteG(r);
    return r;
}
static wstring langDir() {
    auto d = AppDir();
    if (d.empty()) return d;
    d += L"\\langues";
    CreateDirectoryW(d.c_str(), 0);
    return d;
}
struct ExtL {
    string file, name;
};
static vector<ExtL> extLangs() {
    vector<ExtL> r;
    auto d = langDir();
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((d + L"\\*.txt").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return r;
    do {
        string n = U8(f.cFileName);
        n = n.substr(0, n.size() - 4);
        if (n != "modele" && r.size() < 20) r.push_back({n, n});
    } while (FindNextFileW(h, &f));
    FindClose(h);
    return r;
}
static void setLang(string c) {
    dic.clear();
    trC.clear();
    tpls.clear();
    rtl = c == "ar";
    int col = -1;
    for (int i = 0; i < NLG; i++)
        if (c == LG[i].code) col = i;
    if (col < 0 && c.size() > 1 && c[0] == '@') {
        FILE *f = _wfopen((langDir() + L"\\" + W16(c.substr(1)) + L".txt").c_str(), L"rb");
        if (f) {
            char b[4096];
            while (fgets(b, 4096, f)) {
                string s = b;
                if (s.compare(0, 3, "\xEF\xBB\xBF") == 0) s = s.substr(3);
                while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' '))
                    s.pop_back();
                size_t p = s.find(" => ");
                if (p != string::npos) addKey(s.substr(0, p), s.substr(p + 4));
            }
            fclose(f);
        } else
            c = "fr";
    } else if (col < 0)
        c = "fr";
    lang = c;
    if (col > 0)
        for (auto &l : langTable()) {
            auto v = splitS(l, "|");
            if ((int)v.size() > col) addKey(v[0], v[col]);
        }
    if (c != "fr") {
        for (auto &d : dic)
            noteG(arabic(d.second));
        for (auto &t : tpls)
            noteG(arabic(t.v));
    }
    stable_sort(tpls.begin(), tpls.end(), [](const Tpl &a, const Tpl &b) { return a.len > b.len; });
    bool pt = c == "en" || c == "zh" || c == "ja" || c == "ko" || c == "ar";
    gDec = pt ? '.' : ',';
    if (c == "fr") {
        uKo = "Ko";
        uMo = "Mo";
        gGo = "Go";
    } else if (c == "ru") {
        uKo = "КБ";
        uMo = "МБ";
        gGo = "ГБ";
    } else {
        uKo = "KB";
        uMo = "MB";
        gGo = "GB";
    }
}
static const vector<char> &fontFile(int k) {
    static vector<char> F[5];
    static bool done[5] = {};
    if (!done[k]) {
        done[k] = true;
        static const wchar_t *N[5][4] = {{L"segoeui.ttf", L"arial.ttf", L"tahoma.ttf", 0},
                                         {L"arial.ttf", L"tahoma.ttf", L"times.ttf", 0},
                                         {L"msyh.ttc", L"Deng.ttf", L"simsun.ttc", 0},
                                         {L"YuGothR.ttc", L"meiryo.ttc", L"msgothic.ttc", 0},
                                         {L"malgun.ttf", L"gulim.ttc", 0, 0}};
        wchar_t w[MAX_PATH];
        GetWindowsDirectoryW(w, MAX_PATH);
        for (int i = 0; i < 4 && N[k][i]; i++) {
            FILE *f = _wfopen((wstring(w) + L"\\Fonts\\" + N[k][i]).c_str(), L"rb");
            if (!f) continue;
            fseek(f, 0, SEEK_END);
            long n = ftell(f);
            fseek(f, 0, SEEK_SET);
            F[k].resize(n);
            if (fread(F[k].data(), 1, n, f) != (size_t)n) F[k].clear();
            fclose(f);
            if (!F[k].empty()) break;
        }
    }
    return F[k];
}
static void addExtra(float px) {
    if (extraG.empty()) return;
    static vector<ImWchar> R[5];
    static size_t built = 0;
    if (built != extraG.size()) {
        built = extraG.size();
        for (auto &v : R)
            v.clear();
        auto put = [](vector<ImWchar> &v, int c) {
            if (!v.empty() && v.back() == c - 1)
                v.back() = c;
            else {
                v.push_back(c);
                v.push_back(c);
            }
        };
        for (int c : extraG) {
            bool ar = (c >= 0x600 && c < 0x700) || (c >= 0xFB50 && c < 0xFE00) || (c >= 0xFE70 && c < 0xFF00),
                 cj = c >= 0x2E80 && !ar;
            if (ar)
                put(R[1], c);
            else if (cj)
                for (int k : {2, 3, 4})
                    put(R[k], c);
            else
                put(R[0], c);
        }
        for (auto &v : R)
            v.push_back(0);
    }
    int ord[5] = {0, 1, 2, 3, 4};
    if (lang == "ja") swap(ord[2], ord[3]);
    if (lang == "ko") swap(ord[2], ord[4]);
    for (int k : ord)
        if (R[k].size() > 1) {
            auto &f = fontFile(k);
            if (f.empty()) continue;
            ImFontConfig c;
            c.MergeMode = true;
            c.FontDataOwnedByAtlas = false;
            c.OversampleH = 1;
            c.OversampleV = 1;
            c.PixelSnapH = true;
            ImGui::GetIO().Fonts->AddFontFromMemoryTTF((void *)f.data(), (int)f.size(), px, &c, R[k].data());
        }
}
static bool canShow(const char *code) {
    string c = code;
    int k = c == "ar" ? 1 : c == "zh" ? 2 : c == "ja" ? 3 : c == "ko" ? 4 : -1;
    return k < 0 || !fontFile(k).empty();
}
static void langModel() {
    auto d = langDir();
    if (d.empty()) return;
    if (FILE *f = _wfopen((d + L"\\modele.txt").c_str(), L"wb")) {
        fputs("\xEF\xBB\xBF# Copie ce fichier sous le nom de ta langue (ex. Svenska.txt), puis écris la traduction après chaque "
              "=>\r\n# Copy this file under your language's name, then write the translation after each =>. Keep every {}.\r\n",
              f);
        for (auto &l : langTable()) {
            auto v = splitS(l, "|");
            fprintf(f, "%s => \r\n", v[0].c_str());
        }
        fclose(f);
    }
}
