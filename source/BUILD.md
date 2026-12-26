# Build

Needs Python 3 and Zig: `pip install ziglang`

```
python -m ziglang cc -target x86_64-windows-gnu -O2 -shared -o MTVI.dll mt6.c -ldinput8 -ldxguid -luser32 -lole32 -lsetupapi -lhid -lwinmm -ladvapi32 -lws2_32
```

Rename `MTVI.dll` to `MTVI.asi` and put it in the game's `mods` folder, next to `Kerosene.asi`.

`mtvi_rows.h` is made from `rows.json` by `gen.py`. Run `python gen.py` after changing either.

## Release zip

`INSTALL_MTVI.bat` and `UNINSTALL_MTVI.bat` in the root, plus `files/MTVI.asi` and `files/skins`. In the repository the two bats are in `installer` and the skins are in `source/skins.zip`.
