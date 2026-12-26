# MTVI

![MTVI Wheel Mod](docs/mtvi-banner.png)

Steering wheel and manual transmission mod for GTA VI on PC (offline ports). By Martin Phạm.

**[Tiếng Việt](README.vi.md)** · Free, with free updates · GPL-3.0

![The wheel page in game, on Tequila](docs/ingame-wheel.jpg)

![The port page in game, with the neon gauge](docs/ingame-port.jpg)

![The MTVI panel in English](docs/panel-english.png)

![The MTVI panel in Vietnamese](docs/panel-vietnamese.png)

## Contributors

<table><tr>
<td align="center" width="33%"><a href="https://github.com/MART1NVNNNN"><img src="https://github.com/MART1NVNNNN.png?size=120" width="80" alt="Martin Phạm"><br><b>Martin Phạm</b></a><br>Author of MTVI</td>
<td align="center" width="33%"><a href="https://github.com/maruyamajin"><img src="https://github.com/maruyamajin.png?size=120" width="80" alt="maruyamajin (mrmJin)"><br><b>maruyamajin (mrmJin)</b></a><br>Wheel Bridge, whose work MTVI builds on</td>
<td align="center" width="33%"><a href="https://github.com/ikt32"><img src="https://github.com/ikt32.png?size=120" width="80" alt="ikt"><br><b>ikt</b></a><br>Manual Transmission, whose work MTVI builds on</td>
</tr></table>

## What it does

- Automatic, semi-automatic and manual gearbox with a clutch. D, R, N and P can sit on rim buttons.
- Force feedback: road surface, tyre slip, gear shifts, ABS, turning the wheel while parked.
- Rev lights on MOZA and Logitech rims.
- Five gauge skins you can move and resize, with indicator, low beam and high beam lamps.
- Driver camera, head tracking through opentrack, eight filming views inside the car.
- Its own settings panel in Vietnamese and English. Every slider can go back to its default.

## You need

- The Xbox 1.0.2.1 build of the game on a port MTVI supports: **VODKA, Larp More Better or Tequila**. LarpSandwich and LarpCity are recognised too.
- [ViceHook](https://github.com/0x000NULL/vicehook/releases) in the game's `mods` folder. Larp More Better 0.9 brings its own beside the game.
- **Kerosene is optional** since 1.0. With it, MTVI also shows up under F4 > Addons. Without it, MTVI runs by itself.
- Wheel Bridge switched off. Two mods driving one wheel will fight.

> MTVI has only been tried on the ports that exist today and are listed here. A port that comes out later, or a new version of one, may need an MTVI update before it works.

## Install

New to modding? [INSTALL_GUIDE_EN.txt](INSTALL_GUIDE_EN.txt) goes step by step for every port. Short version:

1. Close the game and its launcher.
2. Extract the whole zip.
3. Run `INSTALL_MTVI.bat`. It looks for the game. With several copies, type the number of the one you want.
4. If it finds nothing, drag the game's `mods` folder onto `INSTALL_MTVI.bat`.
5. In game, get in a car and press **End** (**Page Down** on VODKA). The first time, MTVI walks you through the wheel setup.

MOZA rev lights need Pit House closed, because it holds the wheel's port. Test them under **Wheel > Test the rev lights**.

## Update, remove, go back

- Update: download the new version and run `INSTALL_MTVI.bat`. Your settings stay and the old version is kept.
- Remove, or go back to the previous version: run `UNINSTALL_MTVI.bat` and type 1 or 2.

## What has been tested

| Port | Status |
|---|---|
| Tequila 0.7.1 | Driven in game, with Kerosene and without it |
| Larp More Better 0.8.1, 0.9.0 | Driven in game on earlier versions of MTVI |
| VODKA | Driven in game on earlier versions of MTVI |
| LarpSandwich, LarpCity | Recognised, little tested |

| Hardware | Status |
|---|---|
| MOZA R3 with SR-P Lite pedals | Works in game |
| Other MOZA bases | Not tested |
| Logitech, Thrustmaster, others | Not tested, testers welcome |

Driver camera, SimHub output, head tracking, damage feel and the driver's hands on the wheel have mostly been tried in simulation, so reports help.

If something breaks, open **Tools** in the MTVI panel, make a report, and attach `MTVI_bao_loi.zip` to an issue. Say which port and which wheel you use.

## Credits

- **ikt**, author of [Manual Transmission](https://github.com/ikt32/GTAVManualTransmission): the base for the driving, force feedback and gearbox behaviour. Used with his OK.
- **maruyamajin (mrmJin)**, author of [Wheel Bridge](https://github.com/maruyamajin/wheel-bridge): many wheel features, the camera, gauge skins and sounds. GPL-3.0-or-later.
- **jackonick**, [Manual-6](https://github.com/jackonick/Manual-6): facts about the game's gearbox. GPL-3.0-or-later.

The full list is in [CREDITS.md](CREDITS.md).

## Licence

GPL-3.0-or-later. You may use, change and share it, as long as you keep the credits, include the source and keep this licence. The source is in the `source` folder.

A fan-made mod, not connected to Rockstar Games or Take-Two. No game files and no port are included. For offline play only.
