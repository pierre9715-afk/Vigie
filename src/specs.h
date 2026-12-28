#pragma once
#include <string>
#include <vector>
struct Req {
    std::string os, cpu, gpu, ram, storage, vramTxt;
    bool any() const { return !(os + cpu + gpu + ram + storage).empty(); }
};
struct GameHit {
    std::string name;
    long id = 0;
}; // id<0: built-in entry
struct GameInfo {
    std::string name, source;
    Req mn, rc;
    bool ok = false;
    std::string err;
};
struct Pc {
    std::string cpu, gpu;
    double ramGb = 0, ramFreeGb = 0, vramGb = 0, diskGb = 0;
    std::string disk;
    int win = 10;
    bool integrated = false;
};
struct Line {
    std::string label, mine, need;
    int lvl = -1;
    std::string note;
}; // -1 unknown, 0 too low, 1 minimum, 2 recommended
struct Verdict {
    int lvl = -1;
    std::string title, text;
    std::vector<Line> lines;
};
double gpuScore(const std::string &, bool req = false, int vendor = 0);
int gpuVendor(const std::string &);
double cpuScore(const std::string &, bool req = false, int vendor = 0);
int cpuVendor(const std::string &);
double gbOf(const std::string &);
Req parseSteam(const std::string &html);
std::vector<GameHit> parseSearch(const std::string &json);
GameInfo parseDetails(const std::string &json, long id);
std::vector<GameHit> builtinSearch(const std::string &q);
GameInfo builtinInfo(long id);
Verdict judge(const GameInfo &, const Pc &);

struct Pe {
    bool ok = false, x64 = false;
    std::vector<std::string> dlls;
};
Pe parsePe(const std::vector<unsigned char> &);
std::string cleanName(const std::string &);
bool genericName(const std::string &);
int bestMatch(const std::string &name, const std::vector<GameHit> &); // -1 if no title is close enough
long acfApp(const std::string &acf, const std::string &dir,
            std::string &name); // appid if the Steam manifest describes this folder
std::string jsonStr(const std::string &json, const char *key);
struct Runtime {
    int kind;
    std::string label;
}; // 1 VC++ 2015+, 2 older VC++, 3 DirectX June 2010
int runtimeOf(const std::string &dll, std::string &label);
struct Sample {
    double fps = 0, gpu = 0, cpu = 0, ram = 0, vram = 0;
}; // in % except fps
struct Measure {
    int n = 0;
    double fps = -1, low = -1, gpu = 0, cpu = 0, ram = 0, vram = 0;
    int lvl = -1;
    std::string title, text;
};
Measure summarize(const std::vector<Sample> &);
