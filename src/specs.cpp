#include "specs.h"
#include "json/json.hpp"
#include <regex>
#include <algorithm>
#include <cmath>
using namespace std;
using nlohmann::json;
char gDec = ',';
string gGo = "Go";
static string low(string s) {
    for (auto &c : s)
        if ((unsigned char)c < 128) c = (char)tolower(c);
    return s;
}
static string squash(const string &s) {
    string r;
    for (char c : low(s))
        if (isalnum((unsigned char)c)) r += c;
    return r;
}
static bool has(const string &s, const char *t) { return s.find(t) != string::npos; }
// Approximate power index, GTX 1060 6 GB = 100. Ranks two cards; does not predict FPS.
static const pair<const char *, int> G[] = {{"rtx5090", 1010},
                                            {"rtx5080", 690},
                                            {"rtx5070ti", 600},
                                            {"rtx5070", 480},
                                            {"rtx5060ti", 375},
                                            {"rtx5060", 325},
                                            {"rtx5050", 225},
                                            {"rtx4090", 790},
                                            {"rtx4080super", 620},
                                            {"rtx4080", 605},
                                            {"rtx4070tisuper", 535},
                                            {"rtx4070ti", 490},
                                            {"rtx4070super", 455},
                                            {"rtx4070", 395},
                                            {"rtx4060ti", 310},
                                            {"rtx4060", 275},
                                            {"rtx4050", 205},
                                            {"rtx3090ti", 490},
                                            {"rtx3090", 445},
                                            {"rtx3080ti", 435},
                                            {"rtx3080", 395},
                                            {"rtx3070ti", 325},
                                            {"rtx3070", 300},
                                            {"rtx3060ti", 265},
                                            {"rtx3060", 205},
                                            {"rtx3050ti", 140},
                                            {"rtx3050", 145},
                                            {"rtx2080ti", 285},
                                            {"rtx2080super", 245},
                                            {"rtx2080", 230},
                                            {"rtx2070super", 220},
                                            {"rtx2070", 195},
                                            {"rtx2060super", 185},
                                            {"rtx2060", 165},
                                            {"gtx1660ti", 145},
                                            {"gtx1660super", 143},
                                            {"gtx1660", 125},
                                            {"gtx1650super", 108},
                                            {"gtx1650ti", 85},
                                            {"gtx1650", 78},
                                            {"gtx1630", 48},
                                            {"gtx1080ti", 215},
                                            {"gtx1080", 165},
                                            {"gtx1070ti", 155},
                                            {"gtx1070", 135},
                                            {"gtx10603gb", 92},
                                            {"gtx1060", 100},
                                            {"gtx1050ti", 62},
                                            {"gtx1050", 50},
                                            {"gt1030", 25},
                                            {"gtx980ti", 130},
                                            {"gtx980", 105},
                                            {"gtx970", 90},
                                            {"gtx960", 58},
                                            {"gtx950", 47},
                                            {"gtx780ti", 95},
                                            {"gtx780", 80},
                                            {"gtx770", 65},
                                            {"gtx760", 52},
                                            {"gtx750ti", 38},
                                            {"gtx750", 32},
                                            {"gtx titan", 85},
                                            {"gtx690", 85},
                                            {"gtx680", 60},
                                            {"gtx670", 54},
                                            {"gtx660ti", 48},
                                            {"gtx660", 42},
                                            {"gtx650ti", 30},
                                            {"gtx650", 20},
                                            {"gt740", 12},
                                            {"gt730", 9},
                                            {"gt710", 5},
                                            {"gtx580", 38},
                                            {"gtx570", 33},
                                            {"gtx560ti", 28},
                                            {"gtx560", 25},
                                            {"gtx550ti", 15},
                                            {"gtx480", 33},
                                            {"gtx470", 27},
                                            {"gtx460", 21},
                                            {"gt640", 10},
                                            {"gt630", 7},
                                            {"mx450", 45},
                                            {"mx350", 32},
                                            {"mx250", 25},
                                            {"mx150", 24},
                                            {"rx9070xt", 590},
                                            {"rx9070", 520},
                                            {"rx9060xt", 350},
                                            {"rx9060", 300},
                                            {"rx7900xtx", 650},
                                            {"rx7900xt", 560},
                                            {"rx7900gre", 460},
                                            {"rx7800xt", 430},
                                            {"rx7700xt", 360},
                                            {"rx7700", 335},
                                            {"rx7650gre", 265},
                                            {"rx7600xt", 265},
                                            {"rx7600", 250},
                                            {"rx6950xt", 455},
                                            {"rx6900xt", 420},
                                            {"rx6800xt", 395},
                                            {"rx6800", 340},
                                            {"rx6750xt", 290},
                                            {"rx6700xt", 270},
                                            {"rx6700", 245},
                                            {"rx6650xt", 225},
                                            {"rx6600xt", 215},
                                            {"rx6600", 185},
                                            {"rx6500xt", 95},
                                            {"rx6400", 70},
                                            {"rx5700xt", 205},
                                            {"rx5700", 180},
                                            {"rx5600xt", 165},
                                            {"rx5600", 150},
                                            {"rx5500xt", 105},
                                            {"rx5500", 98},
                                            {"radeonvii", 215},
                                            {"rxvega64", 155},
                                            {"rxvega56", 140},
                                            {"vega64", 155},
                                            {"vega56", 140},
                                            {"rx590", 115},
                                            {"rx580", 102},
                                            {"rx570", 88},
                                            {"rx560", 50},
                                            {"rx550", 28},
                                            {"rx480", 97},
                                            {"rx470", 85},
                                            {"rx460", 44},
                                            {"r9furyx", 130},
                                            {"r9fury", 122},
                                            {"r9nano", 115},
                                            {"r9390x", 105},
                                            {"r9390", 98},
                                            {"r9380x", 70},
                                            {"r9380", 62},
                                            {"r9290x", 98},
                                            {"r9290", 92},
                                            {"r9285", 60},
                                            {"r9280x", 64},
                                            {"r9280", 55},
                                            {"r9270x", 46},
                                            {"r9270", 42},
                                            {"r7370", 42},
                                            {"r7360", 28},
                                            {"r7265", 38},
                                            {"r7260x", 30},
                                            {"r7250", 13},
                                            {"r7240", 8},
                                            {"r5220", 3},
                                            {"hd7990", 95},
                                            {"hd7970", 60},
                                            {"hd7950", 52},
                                            {"hd7870", 44},
                                            {"hd7850", 37},
                                            {"hd7790", 30},
                                            {"hd7770", 22},
                                            {"hd7750", 16},
                                            {"hd6970", 35},
                                            {"hd6950", 31},
                                            {"hd6870", 27},
                                            {"hd6850", 23},
                                            {"hd6790", 18},
                                            {"hd6770", 14},
                                            {"hd6570", 7},
                                            {"hd5870", 28},
                                            {"hd5850", 24},
                                            {"hd5770", 14},
                                            {"arcb580", 300},
                                            {"arcb570", 255},
                                            {"arca770", 215},
                                            {"arca750", 195},
                                            {"arca580", 175},
                                            {"arca380", 65},
                                            {"arca310", 42},
                                            {"780m", 62},
                                            {"760m", 48},
                                            {"680m", 55},
                                            {"660m", 35},
                                            {"890m", 75},
                                            {"880m", 66},
                                            {"vega11", 24},
                                            {"vega8", 19},
                                            {"vega7", 18},
                                            {"vega3", 10},
                                            {"irisxe", 28},
                                            {"iris xe", 28},
                                            {"uhd770", 16},
                                            {"uhd750", 14},
                                            {"uhd730", 12},
                                            {"uhd630", 9},
                                            {"uhd620", 8},
                                            {"hd630", 8},
                                            {"hd620", 7},
                                            {"hd530", 7},
                                            {"hd520", 6},
                                            {"hd4600", 5},
                                            {"hd4400", 4},
                                            {"hd4000", 3},
                                            {"hd3000", 2}};
int gpuVendor(const string &s) {
    string t = low(s);
    if (has(t, "nvidia") || has(t, "geforce") || has(t, "gtx") || has(t, "rtx")) return 1;
    if (has(t, "amd") || has(t, "radeon") || has(t, "rx ")) return 2;
    if (has(t, "intel") || has(t, "arc")) return 3;
    return 0;
}
static int vendOf(const string &k) {
    if (k.compare(0, 2, "rt") == 0 || k.compare(0, 2, "gt") == 0 || k.compare(0, 2, "mx") == 0) return 1;
    if (k.compare(0, 3, "arc") == 0 || k.compare(0, 3, "uhd") == 0 || has(k, "iris")) return 3;
    if (k == "hd3000" || k == "hd4000" || k == "hd4400" || k == "hd4600" || k == "hd520" || k == "hd530" || k == "hd620" ||
        k == "hd630")
        return 3;
    return 2;
}
double gpuScore(const string &src, bool req, int vendor) {
    string t = low(src);
    for (const char *x : {"(r)", "(tm)", "®", "™", "graphics"})
        for (size_t p; (p = t.find(x)) != string::npos;)
            t.replace(p, strlen(x), " ");
    t = squash(t);
    double best = -1, same = -1;
    for (size_t i = 0; i < t.size();) {
        size_t L = 0;
        int sc = 0;
        string key;
        for (auto &g : G) {
            string k = squash(g.first);
            if (k.size() > L && t.compare(i, k.size(), k) == 0) {
                L = k.size();
                sc = g.second;
                key = k;
            }
        }
        if (!L) {
            i++;
            continue;
        }
        double v = sc;
        if (!req && has(low(src), "laptop")) v *= .78;
        i += L;
        if (!req) return v;
        if (best < 0 || v < best) best = v;
        if (vendOf(key) == vendor && (same < 0 || v < same)) same = v;
    }
    return same > 0 ? same : best;
}
int cpuVendor(const string &s) {
    string t = low(s);
    return has(t, "ryzen") || has(t, "amd") || has(t, "fx-") ? 2 : has(t, "intel") || has(t, "core") ? 1 : 0;
}
static double cs(double single, double cores, bool ht) {
    double e = cores * (ht ? 1.25 : 1);
    return single * min(1.15, .4 + .1 * e);
}
double cpuScore(const string &src, bool req, int vendor) {
    string t = low(src);
    for (const char *x : {"(r)", "(tm)", "®", "™"})
        for (size_t p; (p = t.find(x)) != string::npos;)
            t.replace(p, strlen(x), " ");
    vector<pair<int, double>> f;
    smatch m;
    static const regex ri("i([3579])[\\s-]*(\\d{3,5})\\s?([a-z]{0,2})"), ru("ultra\\s*([579])\\s*(\\d)\\d\\d"),
        rr("ryzen\\s*(?:(?:tm)\\s*)?([3579])\\s*(?:pro\\s*)?(\\d{4})\\s?(x3d|[a-z]{0,2})"), rf("fx[\\s-]*(\\d)\\d{3}");
    for (sregex_iterator i(t.begin(), t.end(), ri), e; i != e; ++i) {
        int T = stoi((*i)[1]);
        string d = (*i)[2], s = (*i)[3];
        int gen = d.size() == 3 ? 1 : d.size() == 4 ? d[0] - '0' : stoi(d.substr(0, 2));
        if (d.size() == 4 && d[0] == '1') gen = stoi(d.substr(0, 2)); // 1035G1, 1135G7
        if (gen < 1 || gen > 14) continue;
        static const double S[] = {0, 45, 55, 58, 64, 66, 71, 75, 78, 82, 86, 95, 112, 120, 122};
        bool u = !s.empty() && (s[0] == 'u' || s[0] == 'g' || s[0] == 'y');
        double c;
        bool ht;
        if (gen <= 7) {
            c = T == 3 || (u && T < 9) ? 2 : 4;
            ht = T != 5 || u;
        } else if (gen <= 9) {
            c = T == 3 ? 4 : T == 5 ? 6 : T == 7 && gen == 8 ? 6 : 8;
            ht = T == 9 || (T == 7 && gen == 8);
            if (u) {
                c = 4;
                ht = true;
            }
        } else if (gen <= 11) {
            c = T == 3 ? 4 : T == 5 ? 6 : 8;
            ht = true;
            if (u) c = T == 3 ? 2 : 4;
        } else {
            c = T == 3 ? 4 : T == 5 ? 6 : 8;
            ht = true;
            if (u) c = 4;
        }
        f.push_back({1, cs(S[gen] * (u ? .85 : 1), c, ht)});
    }
    for (sregex_iterator i(t.begin(), t.end(), ru), e; i != e; ++i)
        f.push_back({1, cs((*i)[2] == "1" ? 108 : 124, stoi((*i)[1]) == 5 ? 6 : 8, true)});
    for (sregex_iterator i(t.begin(), t.end(), rr), e; i != e; ++i) {
        int T = stoi((*i)[1]), g = string((*i)[2])[0] - '0';
        string s = (*i)[3];
        static const double S[] = {0, 66, 70, 83, 82, 101, 102, 118, 112, 130};
        bool u = !s.empty() && s[0] == 'u';
        double v = S[g];
        if ((g == 3 || g == 2) && (u || s == "g" || s == "h")) v = 68;
        if (s == "x3d") v *= 1.13;
        if (u) v *= .88;
        bool ht = !(T == 3 && g <= 2);
        f.push_back({2, cs(v, T == 3 ? 4 : T == 5 ? (u && g <= 3 ? 4 : 6) : 8, ht)});
    }
    for (sregex_iterator i(t.begin(), t.end(), rf), e; i != e; ++i) {
        int c = stoi((*i)[1]);
        f.push_back({2, cs(45, c == 8 || c == 9 ? 6 : c == 6 ? 4.5 : 3, false)});
    }
    if (f.empty()) {
        if (has(t, "core 2 quad") || has(t, "q6600"))
            f.push_back({1, cs(30, 4, false)});
        else if (has(t, "core 2") || has(t, "core2"))
            f.push_back({1, cs(30, 2, false)});
        else if (has(t, "phenom"))
            f.push_back({2, cs(33, 4, false)});
    }
    if (f.empty()) return -1;
    if (!req) return f[0].second;
    double b = 1e9, s = 1e9;
    for (auto &x : f) {
        b = min(b, x.second);
        if (x.first == vendor) s = min(s, x.second);
    }
    return s < 1e9 ? s : b;
}
double gbOf(const string &s) {
    static const regex r("(\\d+(?:[.,]\\d+)?)\\s*(tb|gb|go|mb|mo)\\b", regex::icase);
    smatch m;
    double best = -1;
    for (sregex_iterator i(s.begin(), s.end(), r), e; i != e; ++i) {
        string n = (*i)[1], u = low((*i)[2]);
        replace(n.begin(), n.end(), ',', '.');
        double v = atof(n.c_str());
        if (u[0] == 't') v *= 1024;
        if (u[0] == 'm') v /= 1024;
        if (v > 0 && (best < 0 || v < best)) best = v;
    }
    return best;
}
static string unent(string s) {
    static const pair<const char *, const char *> E[] = {{"&amp;", "&"},   {"&quot;", "\""}, {"&lt;", "<"},
                                                         {"&gt;", ">"},    {"&nbsp;", " "},  {"&reg;", "®"},
                                                         {"&trade;", "™"}, {"&#39;", "'"},   {"\xC2\xA0", " "}};
    for (auto &e : E)
        for (size_t p = 0; (p = s.find(e.first, p)) != string::npos; p += strlen(e.second))
            s.replace(p, strlen(e.first), e.second);
    return s;
}
static string trim(string s) {
    while (!s.empty() && isspace((unsigned char)s.back()))
        s.pop_back();
    size_t i = 0;
    while (i < s.size() && isspace((unsigned char)s[i]))
        i++;
    return s.substr(i);
}
Req parseSteam(const string &h) {
    string t;
    for (size_t i = 0; i < h.size();) {
        if (h[i] == '<') {
            size_t e = h.find('>', i);
            if (e == string::npos) break;
            string g = low(h.substr(i, e - i + 1));
            if (g.compare(0, 3, "<br") == 0 || g.compare(0, 4, "</li") == 0 || g.compare(0, 3, "<li") == 0 ||
                g.compare(0, 3, "</p") == 0 || g.compare(0, 3, "<p>") == 0 || g.compare(0, 3, "<ul") == 0)
                t += '\n';
            i = e + 1;
        } else
            t += h[i++];
    }
    t = unent(t);
    Req r;
    stringstream ss(t);
    string l;
    while (getline(ss, l)) {
        size_t c = l.find(':');
        if (c == string::npos || c > 28) continue;
        string k = low(trim(l.substr(0, c))), v = trim(l.substr(c + 1));
        if (v.empty()) continue;
        auto put = [&](string &d) {
            if (d.empty()) d = v;
        };
        if (k.compare(0, 2, "os") == 0 || has(k, "operating"))
            put(r.os);
        else if (has(k, "processor") || k == "cpu")
            put(r.cpu);
        else if (has(k, "video memory") || k == "vram")
            put(r.vramTxt);
        else if (has(k, "memory") || k == "ram")
            put(r.ram);
        else if (has(k, "graphics") || has(k, "video") || k == "gpu")
            put(r.gpu);
        else if (has(k, "storage") || has(k, "hard d") || has(k, "disk"))
            put(r.storage);
    }
    return r;
}
vector<GameHit> parseSearch(const string &j) {
    vector<GameHit> r;
    json d = json::parse(j, nullptr, false);
    if (d.is_discarded() || !d.is_object() || !d.contains("items") || !d["items"].is_array()) return r;
    for (auto &i : d["items"]) {
        if (!i.is_object() || !i.contains("id") || !i["id"].is_number_integer() || !i.contains("name") || !i["name"].is_string())
            continue;
        r.push_back({i["name"], i["id"].get<long>()});
        if (r.size() == 8) break;
    }
    return r;
}
GameInfo parseDetails(const string &j, long id) {
    GameInfo g;
    g.source = "Steam";
    json d = json::parse(j, nullptr, false);
    string k = to_string(id);
    if (d.is_discarded() || !d.is_object() || !d.contains(k) || !d[k].is_object() || !d[k].contains("data") ||
        !d[k]["data"].is_object()) {
        g.err = "Steam n'a pas renvoyé la fiche de ce jeu.";
        return g;
    }
    auto &x = d[k]["data"];
    if (x.contains("name") && x["name"].is_string()) g.name = x["name"];
    if (x.contains("pc_requirements") && x["pc_requirements"].is_object()) {
        auto &q = x["pc_requirements"];
        if (q.contains("minimum") && q["minimum"].is_string()) g.mn = parseSteam(q["minimum"]);
        if (q.contains("recommended") && q["recommended"].is_string()) g.rc = parseSteam(q["recommended"]);
    }
    if (!g.mn.any() && !g.rc.any())
        g.err = "L'éditeur n'a pas publié de configuration requise lisible.";
    else
        g.ok = true;
    return g;
}
// Games not on Steam: requirements published by their makers, collected in December 2026
static const vector<pair<string, GameInfo>> &B() {
    static vector<pair<string, GameInfo>> b;
    if (b.empty()) {
        auto add = [&](string kw, string n, Req a, Req c) {
            GameInfo g;
            g.name = n;
            g.source = "Éditeur, relevé en décembre 2026";
            g.mn = a;
            g.rc = c;
            g.ok = true;
            b.push_back({kw, g});
        };
        add("fortnite", "Fortnite", {"Windows 10", "Core i3-3225", "Intel HD 4000 / Radeon Vega 8", "8 GB", "", ""},
            {"Windows 10/11", "Core i5-7300U / Ryzen 3 3300U", "GTX 960 / R9 280", "16 GB", "", "2 GB"});
        add("valorant riot", "VALORANT",
            {"Windows 10", "Intel i3-540 / Athlon 200GE", "Intel HD 4000 / Radeon R5 220", "4 GB", "", ""},
            {"Windows 10", "Intel i3-4150 / Ryzen 3 1200", "GT 730 / R7 240", "4 GB", "", "1 GB"});
        add("league of legends lol riot", "League of Legends", {"Windows 10", "Core i3-530", "HD 6570", "2 GB", "40 GB", ""},
            {"Windows 10", "Core i5-3300 / Ryzen 3 1200", "", "4 GB", "40 GB", ""});
        add("minecraft java edition", "Minecraft: Java Edition", {"Windows 10", "", "", "8 GB", "", "2 GB"},
            {"Windows 10", "", "RTX 2060", "16 GB", "", "6 GB"});
    }
    return b;
}
vector<GameHit> builtinSearch(const string &q) {
    vector<GameHit> r;
    string s = low(trim(q));
    if (s.size() < 2) return r;
    for (size_t i = 0; i < B().size(); i++) {
        string h = " " + B()[i].first + " " + low(B()[i].second.name);
        if (has(h, (" " + s).c_str())) r.push_back({B()[i].second.name, -(long)i - 1});
    }
    return r;
}
GameInfo builtinInfo(long id) { return B().at(-id - 1).second; }
static string num(double v) {
    char b[32];
    snprintf(b, 32, v < 10 && fabs(v - round(v)) > .05 ? "%.1f" : "%.0f", v);
    for (char *p = b; *p; p++)
        if (*p == '.') *p = gDec;
    return b;
}
Verdict judge(const GameInfo &g, const Pc &p) {
    Verdict v;
    auto lv = [](double me, double mn, double rc, double tol) {
        if (me <= 0 || (mn <= 0 && rc <= 0)) return -1;
        if (rc > 0 && me >= rc * tol && (mn <= 0 || me >= mn * tol)) return 2;
        if (mn > 0) return me >= mn * tol ? (rc <= 0 ? 2 : 1) : 0;
        return 1;
    };
    auto need = [](const string &a, const string &b) { return a.empty() ? b : a; };
    {
        Line l;
        l.label = "Carte graphique";
        l.mine = p.gpu;
        int w = gpuVendor(p.gpu);
        l.lvl = lv(gpuScore(p.gpu), gpuScore(g.mn.gpu, true, w), gpuScore(g.rc.gpu, true, w), .93);
        l.need = l.lvl == 2 || g.mn.gpu.empty() ? need(g.rc.gpu, g.mn.gpu) : l.lvl == 1 ? g.rc.gpu : g.mn.gpu;
        if (!l.need.empty() || l.lvl >= 0) v.lines.push_back(l);
    }
    {
        Line l;
        l.label = "VRAM";
        double a = gbOf(g.mn.vramTxt.empty() ? g.mn.gpu : g.mn.vramTxt), b = gbOf(g.rc.vramTxt.empty() ? g.rc.gpu : g.rc.vramTxt);
        l.mine = num(p.vramGb) + " " + gGo;
        l.lvl = lv(p.vramGb, a, b, .93);
        double n = l.lvl == 0 || b <= 0 ? a : b;
        if (n > 0) {
            l.need = num(n) + " " + gGo;
            v.lines.push_back(l);
        }
    }
    {
        Line l;
        l.label = "Processeur";
        l.mine = p.cpu;
        int w = cpuVendor(p.cpu);
        l.lvl = lv(cpuScore(p.cpu), cpuScore(g.mn.cpu, true, w), cpuScore(g.rc.cpu, true, w), .93);
        l.need = l.lvl == 2 || g.mn.cpu.empty() ? need(g.rc.cpu, g.mn.cpu) : l.lvl == 1 ? g.rc.cpu : g.mn.cpu;
        if (!l.need.empty()) v.lines.push_back(l);
    }
    {
        Line l;
        l.label = "RAM";
        double a = gbOf(g.mn.ram), b = gbOf(g.rc.ram);
        l.mine = num(p.ramGb) + " " + gGo;
        l.lvl = lv(p.ramGb, a, b, .97);
        double n = l.lvl == 0 || b <= 0 ? a : b;
        if (n > 0) {
            l.need = num(n) + " " + gGo;
            double m = a > 0 ? a : b;
            if (l.lvl > 0 && p.ramFreeGb < m * .65)
                l.note = "Seulement " + num(p.ramFreeGb) + " " + gGo + " libres là, ferme des programmes avant de jouer.";
            v.lines.push_back(l);
        }
    }
    {
        Line l;
        l.label = "Espace disque";
        double a = gbOf(g.mn.storage), b = gbOf(g.rc.storage), n = max(a, b);
        l.mine = num(p.diskGb) + " " + gGo + " libres (" + p.disk + ")";
        if (n > 0) {
            l.need = num(n) + " " + gGo;
            l.lvl = p.diskGb >= n ? 2 : 0;
            v.lines.push_back(l);
        }
    }
    {
        static const regex r("(?:windows|win)[^\\d]{0,12}(\\d+)|(\\d+)", regex::icase);
        smatch m;
        string s = g.mn.os;
        if (regex_search(s, m, regex("windows[^\\d]{0,14}(7|8|10|11)\\b", regex::icase))) {
            Line l;
            l.label = "Windows";
            int n = stoi(m[1]);
            l.mine = "Windows " + to_string(p.win);
            l.need = "Windows " + to_string(n);
            l.lvl = p.win >= n ? 2 : 0;
            v.lines.push_back(l);
        }
    }
    for (auto &l : v.lines) {
        for (size_t p; (p = l.need.find(" or ")) != string::npos;)
            l.need.replace(p, 4, " ou ");
        if (l.label == "VRAM" && l.lvl == 0 && v.lines[0].label == "Carte graphique" && v.lines[0].lvl == 2) {
            l.lvl = 1;
            l.note = "Textures à baisser.";
        }
    }
    string bad, unk;
    int mi = 3;
    for (auto &l : v.lines) {
        if (l.lvl < 0) {
            unk += (unk.empty() ? "" : ", ") + low(l.label);
            continue;
        }
        mi = min(mi, l.lvl);
        if (l.lvl == 0) bad += (bad.empty() ? "" : ", ") + (l.label == "RAM" || l.label == "VRAM" ? l.label : low(l.label));
    }
    bool key = false;
    for (auto &l : v.lines)
        if (l.label == "Carte graphique" && l.lvl >= 0) key = true;
    if (mi == 3) {
        v.title = "Impossible de comparer";
        v.text = "La configuration demandée n'est pas assez précise.";
    } else {
        v.lvl = mi;
        if (mi == 0) {
            v.title = "Sous le minimum requis";
            v.text = "Ça coince sur : " + bad + ".";
        } else if (!key) {
            v.lvl = -1;
            v.title = "À vérifier";
            v.text = "Le reste est bon, mais la carte graphique n'a pas pu être comparée.";
        } else if (mi == 1) {
            v.title = "Ça tourne, réglages à baisser";
            v.text = "Ton PC passe le minimum, pas tout le recommandé.";
        } else {
            v.title = "Prêt à jouer";
            v.text =
                g.rc.any() ? "Ton PC atteint la configuration recommandée." : "Ton PC dépasse la seule configuration publiée.";
        }
        if (!unk.empty() && key) v.text += " Non comparé : " + unk + ".";
    }
    return v;
}

// ---------- any .exe ----------
Pe parsePe(const vector<unsigned char> &b) {
    Pe r;
    auto u16 = [&](size_t o) -> unsigned { return o + 2 <= b.size() ? b[o] | b[o + 1] << 8 : 0; };
    auto u32 = [&](size_t o) -> size_t {
        return o + 4 <= b.size() ? (size_t)b[o] | (size_t)b[o + 1] << 8 | (size_t)b[o + 2] << 16 | (size_t)b[o + 3] << 24 : 0;
    };
    if (b.size() < 0x100 || b[0] != 'M' || b[1] != 'Z') return r;
    size_t p = u32(0x3c);
    if (p + 24 > b.size() || u32(p) != 0x4550) return r;
    int ns = u16(p + 6), os = u16(p + 20);
    size_t o = p + 24;
    unsigned mg = u16(o);
    if (mg != 0x10b && mg != 0x20b) return r;
    r.ok = true;
    r.x64 = mg == 0x20b;
    size_t dd = o + (r.x64 ? 112 : 96), sec = o + os;
    auto off = [&](size_t rva) -> size_t {
        for (int i = 0; i < ns && i < 96; i++) {
            size_t s = sec + i * 40, va = u32(s + 12), sz = max(u32(s + 8), u32(s + 16));
            if (rva >= va && rva < va + sz) return rva - va + u32(s + 20);
        }
        return b.size();
    };
    auto str = [&](size_t q) {
        string s;
        while (q < b.size() && b[q] && s.size() < 120)
            s += (char)b[q++];
        return low(s);
    };
    auto walk = [&](size_t rva, int step, int nameOff) {
        if (!rva) return;
        size_t q = off(rva);
        for (int i = 0; i < 600 && q + step <= b.size(); i++, q += step) {
            size_t n = u32(q + nameOff);
            if (!n) break;
            string s = str(off(n));
            if (!s.empty()) r.dlls.push_back(s);
        }
    };
    walk(u32(dd + 8), 20, 12);
    walk(u32(dd + 13 * 8), 32, 4);
    return r;
}
string cleanName(const string &s) {
    string t = unent(s);
    for (const char *x : {"®", "™", "©", "(R)", "(TM)", "(x64)", "(64-bit)", " x64", " Win64", " - Win64", "-Win64-Shipping",
                          "-WinGDK-Shipping", "-Shipping", " Launcher", " launcher"})
        for (size_t p; (p = t.find(x)) != string::npos;)
            t.erase(p, strlen(x));
    for (auto &c : t)
        if (c == '_') c = ' ';
    string r;
    for (char c : t)
        if (!(c == ' ' && (r.empty() || r.back() == ' '))) r += c;
    return trim(r);
}
bool genericName(const string &s) {
    string q = squash(s);
    if (q.size() < 2) return true;
    for (const char *g : {"unity",
                          "unityplayer",
                          "unityplaybackengine",
                          "unrealengine",
                          "unrealengine4",
                          "unrealengine5",
                          "bootstrappackagedgame",
                          "game",
                          "launcher",
                          "application",
                          "app",
                          "start",
                          "play",
                          "main",
                          "client",
                          "win64",
                          "binaries",
                          "bin",
                          "x64",
                          "electron",
                          "nwjs",
                          "gamemaker",
                          "createdwithgamemaker",
                          "mygame",
                          "setup",
                          "installer",
                          "crashreportclient",
                          "unitycrashhandler64",
                          "product",
                          "rpgmakermv",
                          "rpgmaker",
                          "renpy",
                          "godotengine",
                          "javaplatformse8"})
        if (q == g) return true;
    return false;
}
int bestMatch(const string &n, const vector<GameHit> &h) {
    string a = squash(cleanName(n));
    if (a.size() < 2) return -1;
    int b = -1;
    double best = 0;
    for (int i = 0; i < (int)h.size(); i++) {
        string c = squash(cleanName(h[i].name));
        if (c.empty()) continue;
        double s = 0;
        if (c == a)
            s = 2;
        else if (min(a.size(), c.size()) >= 4 && (c.compare(0, a.size(), a) == 0 || a.compare(0, c.size(), c) == 0))
            s = (double)min(a.size(), c.size()) / max(a.size(), c.size());
        if (s > best) {
            string l = low(h[i].name);
            if (s < 2 && (has(l, "soundtrack") || has(l, "demo") || has(l, "dlc") || has(l, "artbook"))) continue;
            best = s;
            b = i;
        }
    }
    return best >= .6 ? b : -1;
}
static string acfVal(const string &a, const char *k) {
    regex r(string("\"") + k + "\"\\s*\"([^\"]*)\"", regex::icase);
    smatch m;
    return regex_search(a, m, r) ? string(m[1]) : "";
}
long acfApp(const string &a, const string &d, string &n) {
    if (low(acfVal(a, "installdir")) != low(d)) return 0;
    n = acfVal(a, "name");
    return atol(acfVal(a, "appid").c_str());
}
string jsonStr(const string &j, const char *k) {
    json d = json::parse(j, nullptr, false);
    if (d.is_discarded() || !d.is_object() || !d.contains(k) || !d[k].is_string()) return "";
    return d[k];
}
int runtimeOf(const string &d, string &l) {
    auto pre = [&](const char *p) { return d.compare(0, strlen(p), p) == 0; };
    if (pre("vcruntime140") || pre("msvcp140") || pre("concrt140")) {
        l = "Visual C++ 2015-2022";
        return 1;
    }
    if (pre("msvcr120") || pre("msvcp120")) {
        l = "Visual C++ 2013";
        return 2;
    }
    if (pre("msvcr110") || pre("msvcp110")) {
        l = "Visual C++ 2012";
        return 2;
    }
    if (pre("msvcr100") || pre("msvcp100")) {
        l = "Visual C++ 2010";
        return 2;
    }
    if (pre("d3dx9_") || pre("d3dx10_") || pre("d3dx11_") || pre("xinput1_1") || pre("xinput1_2") || pre("xinput1_3") ||
        pre("x3daudio1_") || pre("xaudio2_7") || pre("d3dcompiler_43") || pre("xapofx1_")) {
        l = "DirectX (juin 2010)";
        return 3;
    }
    return 0;
}
Measure summarize(const vector<Sample> &v) {
    Measure m;
    m.n = (int)v.size();
    if (v.size() < 10) {
        m.title = "Mesure trop courte";
        m.text = "Joue au moins une minute dans une vraie partie, puis reviens ici.";
        return m;
    }
    vector<double> f;
    double k = v.size();
    for (auto &s : v) {
        if (s.fps > 1) f.push_back(s.fps);
        m.gpu += s.gpu / k;
        m.cpu += s.cpu / k;
        m.ram = max(m.ram, s.ram);
        m.vram = max(m.vram, s.vram);
    }
    if (f.size() >= v.size() / 3 && f.size() >= 8) {
        double t = 0;
        for (double x : f)
            t += x;
        m.fps = t / f.size();
        sort(f.begin(), f.end());
        m.low = f[f.size() / 10];
    }
    bool full = m.ram > 93 || m.vram > 96;
    string w = m.vram > 96  ? "VRAM pleine : baisse les textures."
               : m.ram > 93 ? "RAM pleine : ferme des programmes avant de jouer."
               : m.gpu > 92 ? "Carte graphique à fond : baisse la résolution ou les ombres pour gagner des FPS."
               : m.cpu > 85 ? "Processeur à fond : baisse foule, physique et distance d'affichage."
                            : "Aucun composant saturé.";
    if (m.fps < 0) {
        m.lvl = full ? 1 : -1;
        m.title = full ? "À la limite" : "FPS non lisibles sur ce jeu";
        m.text = w;
        return m;
    }
    m.lvl = m.fps >= 55 ? (m.low < 30 || full ? 1 : 2) : m.fps >= 29 ? 1 : 0;
    m.title = m.lvl == 2   ? "Tourne bien"
              : m.lvl == 1 ? (m.fps >= 55 ? "Fluide, avec des chutes" : "Jouable, réglages à baisser")
                           : "Trop lourd avec ces réglages";
    m.text = w;
    return m;
}
