# Build

Needs Python 3 and Zig: `pip install ziglang`

```
python -m ziglang c++ -target x86_64-windows-gnu -O2 -std=c++20 -fno-exceptions -fno-rtti -c mtvi_hands.cpp -o hands.o
python -m ziglang cc -target x86_64-windows-gnu -O2 -w -c mt6.c -o mt6.o
python -m ziglang c++ -target x86_64-windows-gnu -O2 -s -shared -o MTVI.dll mt6.o hands.o -ldinput8 -ldxguid -luser32 -lole32 -lsetupapi -lhid -lwinmm -ladvapi32 -lws2_32
```

Rename `MTVI.dll` to `MTVI.asi` and put it in the game's `mods` folder, next to `ViceHook.dll`.

`mtvi_rows.h` is made from `rows.json` by `gen.py`. Run `python gen.py` after changing either.

## Release zip

`INSTALL_MTVI.bat` and `UNINSTALL_MTVI.bat` in the root, plus `files/MTVI.asi` and `files/skins`.
