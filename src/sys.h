#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include <memory>
#include <cstdint>
struct Proc {
    DWORD pid = 0;
    uint64_t ctime = 0;
    std::string name, path, desc, company, services;
    std::string title;
    DWORD ppid = 0;
    double cpuSec = 0, rd = 0, wr = 0;
    uint64_t rdTot = 0, wrTot = 0;
    bool win = false, hung = false, susp = false;
    double cpu = 0, gpu = 0, down = 0, up = 0, fps = 0;
    uint64_t vram = 0, vshared = 0, ram = 0, ws = 0, commit = 0, downTot = 0, upTot = 0;
    int threads = 0, handles = 0, session = 0;
    bool critical = false, windows = false;
};
struct Conn {
    DWORD pid;
    std::string addr;
    int port;
    bool established;
};
struct IconPix {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
}; // RGBA, not premultiplied
struct DiskP {
    int n = 0;
    std::string letters;
    double active = 0, rd = 0, wr = 0, ms = 0;
};
struct NetP {
    uint64_t luid = 0;
    std::string alias, desc, mac, ip4, ip6;
    uint64_t speed = 0;
    double down = 0, up = 0;
    bool wifi = false;
    uint64_t inTot = 0, outTot = 0;
};
struct Perf {
    std::vector<double> cores;
    std::vector<DiskP> disks;
    std::vector<NetP> nets;
    std::vector<std::pair<std::string, double>> eng;
    double mhz = 0, gpuTemp = 0, gpuFan = 0;
    uint64_t commit = 0, commitMax = 0, cached = 0, paged = 0, nonpaged = 0, compressed = 0, vshared = 0, vsharedMax = 0;
    uint32_t procs = 0, threads = 0, handles = 0;
};
struct Snap {
    Perf perf;
    double dt = 1;
    std::vector<Proc> procs;
    std::vector<Conn> conns;
    uint64_t ramUsed = 0, ramTotal = 0, vramUsed = 0, vramTotal = 0;
    double cpu = 0, gpu = 0, down = 0, up = 0;
    std::string gpuName;
    bool gpuOk = false, netOk = false, integrated = false;
    std::vector<std::pair<std::string, std::shared_ptr<IconPix>>> icons;
};
std::string U8(const std::wstring &);
std::wstring W16(const std::string &);
bool IsElevated();
void SysStart(HANDLE evt);
void SysStop();
void SysInterval(int ms);
void SysPause(bool);
std::shared_ptr<Snap> SysTake(); // null if nothing new
struct CloseItem {
    std::string title;
    std::vector<std::pair<DWORD, uint64_t>> p;
};
struct CloseRes {
    int closed = 0;
    std::vector<std::string> waiting, failed;
    double freedMb = 0;
};
CloseRes CloseApps(const std::vector<CloseItem> &); // blocking: run it in a thread
struct HwInfo {
    std::string cpu, gpu;
    double ramGb = 0;
    int sticks = 0, ramMax = 0, ramNow = 0, win = 10, hz = 0, hzMax = 0;
    std::string disk;
    double diskGb = 0;
    bool battery = false;
};
HwInfo ReadHw(HWND);
struct BoostOpt {
    bool power = true, background = true, gameMode = true, dvr = true;
};
struct BoostRes {
    int power = 0, gameMode = 0, dvr = 0;
}; // 0 not requested, 1 done, 2 already fine, -1 not possible
BoostRes BoostOn(const BoostOpt &);
void BoostOff();
void BoostRecover();
bool Lower(DWORD pid, uint64_t ctime);
void Restore(DWORD pid, uint64_t ctime);
void SysFps(bool); // counts the frames displayed per process
struct ExeInfo {
    std::string path, root, name, api, fixLabel;
    std::vector<std::string> missing;
    long appid = 0;
    bool ok = false, x64 = true, wide = false;
    int fix = 0, dx12 = -1;
    std::string err;
};
ExeInfo IdentifyExe(const std::string &path);
bool OpenAsUser(const std::string &target, const std::string &dir,
                const std::string &args = ""); // launches without Vigie's administrator rights
int SetHz(int hz);
bool KeepHz(int hz);
void RevertHz(); // SetHz: temporary until KeepHz
bool IsUefi();
bool RebootBios(std::string &err);
std::string HttpGet(const std::string &host, const std::string &path, std::string &err);
std::wstring AppDir();
// ---- Full task manager ----
struct CpuInfo {
    int sockets = 0, cores = 0, logical = 0, baseMhz = 0;
    uint64_t l1 = 0, l2 = 0, l3 = 0;
    bool virt = false;
};
CpuInfo ReadCpu();
struct DiskInfo {
    std::string model, bus;
    uint64_t size = 0;
    int ssd = -1;
};
DiskInfo ReadDisk(int n);
std::string GpuDriver();
std::string MemForm(int &slots, int &used);
struct ProcMore {
    std::string user, cmd, arch, parent, version;
    int prio = 0, gdi = 0, uobj = 0, elev = -1;
    bool eco = false;
    uint64_t aff = 0, affSys = 0;
};
ProcMore ReadMore(DWORD pid);
bool SetPrio(DWORD, uint64_t, DWORD cls, std::string &);
bool SetAff(DWORD, uint64_t, uint64_t mask, std::string &);
bool Suspend(DWORD, uint64_t, bool on, std::string &);
bool SetEco(DWORD, uint64_t, bool on, std::string &);
std::string Dump(DWORD, uint64_t, const std::string &name, std::string &err);
struct StartupItem {
    std::string name, cmd, path, company, where;
    bool on = true;
    int kind = 0;
    std::string key, val;
}; // kind: 0-2 Run key, 3-4 folder, 5 Store app
std::vector<StartupItem> ReadStartup();
bool SetStartup(const StartupItem &, bool on);
struct Svc {
    std::string name, disp, desc, path;
    DWORD pid = 0;
    int state = 0, start = -1;
    bool delayed = false, canStop = false;
};
std::vector<Svc> ReadServices();
std::string SvcDesc(const std::string &name);
bool SvcDo(const std::string &name, int what, std::string &err);    // 0 stop, 1 start, 2 restart
bool SvcStart(const std::string &name, int type, std::string &err); // 2 automatic, 3 manual, 4 disabled
struct Sess {
    DWORD id = 0;
    std::string user, station;
    int state = 0;
    bool me = false;
};
std::vector<Sess> ReadSessions();
bool SessDo(DWORD id, bool logoff);
bool RunTask(const std::string &line, bool admin, std::string &err);
void RestartExplorer();
bool KillProc(DWORD pid, uint64_t ctime, std::string &err);
