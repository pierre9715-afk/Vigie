#!/bin/bash
# Builds build/Vigie.exe with MinGW-w64 (Linux or WSL).
# Debian/Ubuntu: sudo apt install g++-mingw-w64-x86-64 python3
set -e
cd "$(dirname "$0")"
CXX=${CXX:-x86_64-w64-mingw32-g++-posix}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
IMGUI=third_party/imgui
FLAGS="-std=c++17 -O2 -D_WIN32_WINNT=0x0A00 -DUNICODE -D_UNICODE -Isrc -Ithird_party -I$IMGUI -ffunction-sections -fdata-sections"
LIBS="-ld3d11 -ldxgi -ld3dcompiler -ldwmapi -lpdh -liphlpapi -lws2_32 -lversion -lwinhttp -lcomdlg32 -lwtsapi32 -lpsapi -loleaut32 -lshlwapi -lpowrprof -ladvapi32 -lshell32 -lole32 -lgdi32 -limm32 -luuid"
mkdir -p build

# Translations: the tr/ files are merged into one table embedded in the .exe
python3 tr/split.py
python3 tr/check.py
cat tr/?.txt > res/lang.txt
(cd res && "$WINDRES" app.rc -O coff -o ../build/res.o)

OBJS=build/res.o
for f in src/*.cpp $IMGUI/imgui.cpp $IMGUI/imgui_draw.cpp $IMGUI/imgui_tables.cpp $IMGUI/imgui_widgets.cpp $IMGUI/backends/imgui_impl_win32.cpp $IMGUI/backends/imgui_impl_dx11.cpp; do
  o=build/$(basename "$f" .cpp).o
  echo "$f"
  "$CXX" $FLAGS -c "$f" -o "$o"
  OBJS="$OBJS $o"
done
"$CXX" $OBJS -o build/Vigie.exe -static -municode -mwindows -Wl,--gc-sections -s $LIBS
echo "Done: build/Vigie.exe"
