#pragma once
#include <string>
#include <vector>
enum { W_FAIL = 2, W_BUSY = 3, W_REPL = 4, W_LNK = 5, W_REFUSED = 9 }; // exit codes of the administrator process
enum { PIN_IDLE, PIN_WAIT, PIN_OK, PIN_NO };
std::wstring InstDir();
std::wstring InstExe();
bool IsInstalled();
bool IsInstCopy();
void AppId();
bool HasDesk();
bool IsPinned();
bool IsReplacing();
bool SetReplacing(bool);
bool RealTaskmgr();
int RunSelf(const std::wstring &args, bool admin,
            bool wait); // exit code, W_REFUSED if approval is denied, -1 if the launch fails
int DoInstall(bool desk, bool repl);
int DoUninstall();
void WipeSettings();
int PinOld(bool on);
void PinStart();
int PinTick();
