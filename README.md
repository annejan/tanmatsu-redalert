# Red Alert for Tanmatsu

Command & Conquer: Red Alert (1996) for the Tanmatsu badge (ESP32-P4) from
Nicolai Electronics and Badge.Team. The game runs on
[Vanilla Conquer](https://github.com/TheAssemblyArmada/Vanilla-Conquer), the
portable version of the source code that Electronic Arts released under the
GPL.

> **Status: work in progress.** The menus, movies, missions, sound and a USB
> mouse work on the Tanmatsu. Network play is in, but **untested**: the
> badge joins Wi-Fi and opens the network lobby, but nobody has played a
> network game with it yet.

The app also builds for the Konsool, which is the same hardware.

## Game data

This repository and the app do not include game data. Electronic Arts made
Red Alert freeware in 2008, so you can use the freeware CD images. The
[C&C Comm](https://cnc-comm.com/) images (also on
[archive.org](https://archive.org/details/red_alert_cd)) work.

Copy these files to the SD card:

| From | To |
|---|---|
| `INSTALL/REDALERT.MIX` (either CD) | `/redalert/REDALERT.MIX` |
| `MAIN.MIX` from the Allied CD | `/redalert/allied/MAIN.MIX` |
| `MAIN.MIX` from the Soviet CD | `/redalert/soviet/MAIN.MIX` |
| `MAIN.MIX` from Counterstrike (optional) | `/redalert/counterstrike/MAIN.MIX` |
| `MAIN.MIX` from Aftermath (optional) | `/redalert/aftermath/MAIN.MIX` |

With one CD only, you can play that side's campaign and skirmish.

The expansions also need files that are not on their CDs: the expansion
installers make them. The game shows the Counterstrike missions only with
`EXPAND.MIX`, and the Aftermath missions only with `EXPAND2.MIX`,
`HIRES1.MIX` and `LORES1.MIX`. Copy them from an installed copy of the game
to `/redalert`.

The Steam release ("Command & Conquer Red Alert") has everything in its
install folder, and it does not have to run. Copy `REDALERT.MIX`,
`EXPAND.MIX`, `EXPAND2.MIX`, `HIRES1.MIX` and `LORES1.MIX` to `/redalert`,
and `MAIN1.MIX` to `MAIN4.MIX` as the `MAIN.MIX` of the Allied, Soviet,
Counterstrike and Aftermath folders, in that order.

The game keeps its settings (`REDALERT.INI`) and saved games in `/redalert`.

## Controls

Red Alert is played with a mouse. Plug a USB mouse into the USB-A host port,
or use the badge's own keys:

| Key | Action |
|---|---|
| Arrow keys | Move the cursor. Hold to go faster. Push against a screen edge to scroll the map. |
| Left space bar | Left mouse button |
| Right space bar | Right mouse button |
| Middle space bar | Space |
| Volume keys | Speaker volume |
| Other keys | The game's own keyboard commands |

To stop playing, choose Exit in the game's main menu: the badge then returns
to the launcher. Do not use the power button while the game runs. Once, after
that, the badge did not start again until its battery was disconnected.

## Network play (untested)

Network play uses the game's LAN mode, which runs over UDP broadcasts on
port 1234. Choose Multiplayer, then Network. The badge then switches its
radio on and joins the strongest Wi-Fi network that is stored in the
launcher's Wi-Fi settings. This takes about 8 seconds, and the screen does
not update meanwhile. The radio stays off until then: it shares the SD card's
controller, and with the radio on, SD card reads can stall.

It is untested: the lobby opens, but a game between two players has not been
tried yet. Known requirements:

- All players must be on the same network, and that network must not have
  client isolation (guest networks often do). A phone hotspot is an option.
- A PC player can use Vanilla Conquer. Allow UDP port 1234 in the PC's
  firewall. With more than one network interface (Docker, VPN), Vanilla
  Conquer broadcasts only on the last one it finds.

Please report what you find in an issue.

## Releases

Every push builds the app for the Tanmatsu and the Konsool on GitHub
Actions. A tag such as `v0.1.0` makes a GitHub release with
`redalert-tanmatsu.bin` and `redalert-konsool.bin`.

## Building

Install ESP-IDF v6.0.2 (`make prepare`), or put the path of an existing copy
in a file called `.IDF_PATH`. Then:

```sh
git clone --recursive https://github.com/annejan/tanmatsu-redalert.git
cd tanmatsu-redalert
make build DEVICE=tanmatsu
make badgelink                      # once, gets the upload tool
make install DEVICE=tanmatsu        # upload the app over USB
make run DEVICE=tanmatsu            # start it
```

Use `DEVICE=konsool` for the Konsool.

## How it works

- `components/vanillaconquer/vc` is Vanilla Conquer as a git submodule,
  without changes. The component reads its source lists from upstream's
  CMake files.
- The build uses the engine's SDL2 code paths without SDL. `shim/` has the
  few SDL names that the engine uses outside its SDL backends.
- `port/` has the Tanmatsu backends:
  - `video_tanmatsu.cpp` turns the 8-bit game picture into RGB565 and draws
    the mouse cursor on it.
  - `display.c` uses the P4's Pixel Processing Accelerator (PPA) to scale
    the 640×400 picture by 1.1875 and rotate it onto the 800×480 panel, on
    the second core. It comes from
    [tanmatsu-lara](https://github.com/annejan/tanmatsu-lara).
  - `wwkeyboard_tanmatsu.cpp` turns the BSP's PC scancodes into the
    engine's key numbers and lets the keys stand in for the mouse.
  - `paths_tanmatsu.cpp` puts all files in `/sd/redalert`.
  - `minial.cpp` implements the small part of OpenAL that upstream's sound
    and movie audio backends use, with a software mixer. `audio.c` sends
    the mix to the codec at 44100 Hz.
  - `main/usb_mouse.c` reads a USB mouse through `components/badge_hid`
    (from tanmatsu-lara).
  - `main/network.c` starts the radio (ESP-Hosted on the ESP32-C6) and
    joins Wi-Fi when network play starts, not before. `net_tanmatsu.c` adds the
    `getifaddrs()` that upstream's UDP code needs.
  - The log goes to `/sd/redalert/log.txt`, and the engine's own messages
    to `/sd/redalert/stderr.txt`, because the P4 has no serial console on
    the Tanmatsu. After a crash, `crashlog.c` writes the registers and the
    code addresses on the stack to the log of the next run. When the game
    makes no progress for 30 s, it records where every task waits and
    restarts.
  - `dircache.c` answers the engine's many lookups of files that are not
    there from cached directory listings, which saves seconds at start-up.
  - `vc_tanmatsu.cpp` starts the game on a task with a 256 KB stack in
    PSRAM. When the game exits, the badge returns to the launcher.
- The engine has about 700 KB of static data. `linker.lf` puts it in PSRAM.

## Licence

Red Alert for Tanmatsu is licensed like Vanilla Conquer: under the GNU
General Public License, version 3 or later, with the additional terms that
Electronic Arts set under section 7 of the GPL. [LICENSE](LICENSE) has the
full text, as it comes with Vanilla Conquer. The additional terms are also in
[LICENSES/LicenseRef-EA-GPL-Section-7.txt](LICENSES/LicenseRef-EA-GPL-Section-7.txt).

Some parts keep their own licence:

| Part | Licence |
|---|---|
| Vanilla Conquer (`components/vanillaconquer/vc`) | GPL-3.0-or-later with the EA terms |
| Tanmatsu port (`main/`, `components/vanillaconquer/port/`, `shim/`) | GPL-3.0-or-later; the backends that stand in for upstream files also have the EA terms |
| `port/display.c`, `port/display.h` (from tanmatsu-lara) | MIT |
| `port/sdlog.c`, `port/sdlog.h`, `port/audio.c`, `port/audio.h` (from tanmatsu-lara) | BSD-2-Clause |
| `components/badge_hid` (USB HID host) | MIT, Unlicense or CC0-1.0 (see each file) |
| `shim/SDL_scancode.h` (values from SDL2) | Zlib |
| Build scaffolding from tanmatsu-template | CC0-1.0 |

The project follows the [REUSE](https://reuse.software/) specification:
every file has its copyright and licence in an SPDX header or in
`REUSE.toml`, and the licence texts are in `LICENSES/`. Run `reuse lint` to
check.

Command & Conquer and Red Alert are trademarks of Electronic Arts. This
project is not affiliated with or endorsed by Electronic Arts.
