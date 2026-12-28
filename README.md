# Vigie

**A clear task manager for Windows, in 14 languages.** See which programs are eating your VRAM, RAM and bandwidth, and what each one is for.

"Vigie" is French for lookout, the sailor who keeps watch.

![Vigie's monitor](screenshot-1-monitor.png)

## Download

Go to [the latest release](../../releases/latest) and download `Vigie-Installation.exe`.

You need Windows 10 or 11, 64-bit. Vigie starts in your Windows language if it supports it, otherwise in English. You can change it from the menu at the top right.

## Windows shows a blue warning screen

On first launch, Windows may say "Windows protected your PC" and "Unknown publisher". It does this for programs that few people have downloaded and that have no paid signature, which is the case for Vigie. It does not mean a virus was found.

To continue, click **More info**, then **Run anyway**.

To check that your file is the one published here, open PowerShell in your download folder and type:

```powershell
Get-FileHash .\Vigie-Installation.exe
```

Expected result for version 1.0:

```
FE0D7257074D574FD6279BFAEB0F6E211672FF46FC2118E86BEC76B6B4A226E9
```

## Why Vigie asks for administrator rights

Windows only gives per-program network usage to an administrator. These rights are also needed to manage services and some programs. You can say no: Vigie still opens, with less information.

## What Vigie does

- VRAM, RAM, network, disk, GPU and CPU use per program, with graphs
- Explains each program when you hover over it, and tells you if Windows needs it
- Gaming tab: what to close before you play, and a Max FPS mode that restores your settings when you turn it off
- Compares your PC with a game's requirements (processor and graphics card are estimates)
- Startup programs, services, history, users and CSV export
- 14 themes and 14 languages
- Optional: opens instead of Windows Task Manager

![A tooltip explains a program](screenshot-2-tooltip.png)

![The Gaming tab](screenshot-3-gaming.png)

*The screenshots show the real interface, filled with sample programs and numbers.*

## Your data

No account, no ads. Your measurements stay on your PC. Vigie only uses the internet to look up a game on Steam, or to open a search or help page you ask for.

## Uninstall

Windows Settings > Apps > Vigie > Uninstall. If Vigie was replacing Task Manager, the Windows one comes back automatically.

## Build from source

Vigie is written in C++17 with Dear ImGui and DirectX 11. You can build it on Linux or in WSL on Windows:

```bash
sudo apt install g++-mingw-w64-x86-64 python3
bash build.sh
```

The result is `build/Vigie.exe`.

| Folder | Contents |
|---|---|
| `src` | Vigie's code: `main.cpp` for the window and monitor, `sys.cpp` for the measurements, `setup.cpp` for the installer |
| `tr` | Translations. The French text is the key, then one column per language |
| `res` | Icon, fonts and embedded tables |
| `third_party` | Dear ImGui and JSON for Modern C++ |

Licenses for the third-party components are in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).

## Found a bug or have an idea?

Open a ticket in the **Issues** tab, with your Windows version and graphics card.

---

Vigie is made by Quantic Crafting. It is not affiliated with Microsoft or Valve.
