# Pico-386

<img src="docs/screenshots/splash.png" width="320" alt="The Pico-386 boot splash">

A 386 PC for the **ClockworkPi PicoCalc**: DOS, Windows 3.x, VGA, Sound Blaster 16, Adlib and
the PC speaker, on the PicoCalc's own screen and keyboard. It runs on two modules:

- a **Waveshare ESP32-P4-WIFI6**, the faster one, with up to 32 MB of guest RAM
- a plain **Raspberry Pi Pico 2** (RP2350), with 4 MB of guest RAM paged from the mainboard's PSRAM
- a **Pimoroni Pico LiPo 2** (RP2350B with 8 MB of PSRAM on the module), the same firmware as the
  Pico 2: it finds the module's PSRAM by itself and pages from it, about 20% faster

The same code also builds for the desktop (SDL2), for debugging. The emulator is
[tiny386](https://github.com/hchunhui/tiny386). The menus and the hardware layer come from the
author's pico-amiga and [emu8](https://github.com/hexadevti/emu8).

**Try it in the browser: [https://386.hexadevit.com/](https://386.hexadevit.com/).** The web
version runs on a phone, a tablet or a computer, with nothing to install. It boots FreeDOS, and
has a touch keyboard, a game keyboard, a trackpad and pinch zoom. You can upload your own disk
images and zips, or send them from a PC, and browse the old web through Protoweb.

<p>
<img src="docs/screenshots/home.png" width="320" alt="The home menu">
<img src="docs/screenshots/prince.png" width="320" alt="Prince of Persia's title screen">
<img src="docs/screenshots/msdos.png" width="320" alt="MS-DOS 6.22 at the C:\ prompt">
<img src="docs/screenshots/windows311.png" width="320" alt="Windows 3.11's Program Manager">
<img src="docs/screenshots/doom.png" width="320" alt="Doom's first level">
<img src="docs/screenshots/drives.png" width="320" alt="A startup's drives screen">
<img src="docs/screenshots/zips.png" width="320" alt="Choosing a game zip for D:">
<img src="docs/screenshots/ingame-menu.png" width="320" alt="The in-game menu">
<img src="docs/screenshots/snapshot-save.png" width="320" alt="Naming a new snapshot">
<img src="docs/screenshots/snapshots.png" width="320" alt="A startup's snapshots">
<img src="docs/screenshots/search.png" width="320" alt="Searching a long file list with F2">
<img src="docs/screenshots/disk-name.png" width="320" alt="Naming a new hard disk">
<img src="docs/screenshots/about.png" width="320" alt="The About screen with the credits">
</p>

The screenshots come from the desktop build, which draws the same 320x320 picture as the
PicoCalc.

## What it does

- **The PC:** a 386 with an FPU, SeaBIOS, a VGA card (with VBE modes on the P4), IDE hard
  disks, a CD-ROM drive, two floppy drives, a PS/2 keyboard and mouse, a
  Sound Blaster 16, an Adlib and the PC speaker.
- **Disks from the SD card:** raw hard-disk and floppy images, `.iso` CDs, and also a plain folder
  or a `.zip` as a drive, so a game zip can be played without making an image.
- **Disk swaps while the PC runs**, for multi-disk installers and games.
- **Startups:** named sets of drives in the home menu, one for each thing you run.
- **Snapshots:** save the running PC and start from that point next time, with the same drives,
  instead of booting DOS again.
- **Screen:** text mode is drawn in a hand-made 4x12 font that stays readable on 320 pixels.
  Graphics are scaled to 320x240: 320x200 is stretched, and 640x480 is averaged 2:1.
- **A mouse from the keyboard:** the arrows can move a PS/2 mouse pointer, for Windows and mouse games.

**What runs:** MS-DOS 6.22 and FreeDOS 1.3, Windows 3.11, and DOS games. On the P4, CheckIt rates
the PC at about 11x a PC-XT (2 MIPS), which is a slow 386: Prince of Persia and most 1980s-1990
games play well, and Doom runs but slowly. The RP2350 rates about 6.7x a PC-XT (1.4 MIPS) and slows
down further when a program uses more memory than its 96 KB of fast RAM holds (192 KB in 320x200
games). An optional overclock to 400 MHz makes it about 20% faster again (see below).

| | ESP32-P4 | Pico 2 (RP2350) |
|---|---|---|
| CPU | 386 + FPU | 386 + FPU |
| Guest RAM | as much as fits, up to 32 MB | 4 MB, paged from the mainboard's 8 MB PSRAM |
| Video RAM | 1 MB (SVGA/VBE) | 160 KB (VGA up to 640x480x16) |
| Speed (CheckIt) | about 11x PC-XT | about 6.7x PC-XT (300 MHz) |
| Sound | 44.1 kHz, I2S | 22 kHz, PWM |

## Installing

Download the files from the [releases page](https://github.com/hexadevti/pico-386/releases):

| File | For |
|---|---|
| `pico-386-pml-vX.Y.Z.zip` | [PicoMultiLoader](https://github.com/hexadevti/PicoMultiLoader), both modules |
| `pico-386-pml-rp2350-vX.Y.Z.zip`, `pico-386-pml-p4-vX.Y.Z.zip` | PicoMultiLoader, one module only |
| `pico-386-rp2350-vX.Y.Z.uf2` | a Pico 2 or a Pico LiPo 2 (RP2350) |
| `pico-386-p4-vX.Y.Z.bin` | an ESP32-P4: the app alone, for a loader |
| `pico-386-p4-merged-vX.Y.Z.bin` | an ESP32-P4: the whole flash image, for esptool |
| `pico-386-sdcard-vX.Y.Z.zip` | the SD card's data alone: FreeDOS and the empty disks |

- **PicoMultiLoader:** unzip the `pml` zip into the root of the SD card. It makes a `pico-386/`
  folder holding both builds and the free disks (`disks/`, see
  [The SD card](#the-sd-card)), and the loader picks the build for your module. Pico-386 then shows
  on the loader's Home screen.
- **Pico 2 without a loader:** hold **BOOTSEL** while plugging in USB, then copy the `.uf2` onto
  the `RP2350` drive. This replaces any loader you had.
- **ESP32-P4 without a loader:** write the merged image at offset 0 with
  `esptool.py --chip esp32p4 write_flash 0x0 pico-386-p4-merged-vX.Y.Z.bin`. This also replaces
  any loader.

**Ctrl-Shift-Up** in the menus, or **Ctrl-PgUp** while the PC runs, goes back to the loader.

## The SD card

The card must be FAT32. Everything pico-386 uses lives in one folder, `/pico-386`. We recommend
this layout, so the PC startup finds its hard disk and the file browser opens where your files
are. The BIOS (SeaBIOS) is built into the firmware, so the card needs none:

```
/pico-386/
├── c.img                 the hard disk the PC startup boots (C:)
├── disks/                floppy, hard-disk and CD images (.img, .ima, .vhd, .iso)
├── games/                game .zip files and folders, to use as D: or as a floppy
└── share/                a folder to swap files with your computer, used as D:
```

The easy way to get there: copy the repo's [`sdcard/pico-386/`](sdcard/) folder to the card's
root. It has `disks/` with the FreeDOS 1.3 install floppies, a FreeDOS hard
disk, empty hard-disk and floppy images, a CD driver floppy and some tests.
[`sdcard/README.md`](sdcard/README.md) says what each one is. Then copy
`disks/freedos-hdd-32mb.img` to `/pico-386/c.img`, and the PC startup boots FreeDOS. `games/` and `share/` are yours to make.

A few rules keep things working:

- **Name your hard disk `c.img`**, or pick another image as C: on the startup's drives screen.
- **Keep file and folder names short.** The card is FAT32 and zips are unpacked under
  `/pico-386/.unzipped/`. Very long names are shortened, but short ones are easier to find in
  the browser.
- **Don't touch the files pico-386 writes:**

```
/pico-386/pc.ini           the PC startup, written with defaults the first time
/pico-386/startN.ini       the startups made with "Create new startup"
/pico-386/pico386.cfg      the frontend settings (volume, FPS meter, font size, last startup, ...)
/pico-386/.unzipped/       zips unpacked for use as drives, and what the PC saved in them
/pico-386/.pico386-dN.tmp  a D: folder's pending writes while the PC runs
/pico-386/snapshots/       snapshots, one folder per startup (sN.snp), and disks.gen
```

If you use PicoMultiLoader, the app itself (`app.ini`, `icon.bmp`, `pico386-rp2350.uf2`,
`pico386-p4.bin`) shares `/pico-386/` with the data. Leave those files in place.

**Coming from v0.1.x?** The data folder was `/pc-386`. Move what is in it into `/pico-386/`,
and in each `.ini` change `pc-386/` to `pico-386/` in the drive paths (`hda`, `fda`, `cdc`...).
Snapshots taken before the move point at the old paths.

Disk images are raw. A hard disk is a flat sector dump (a `.vhd` must be a *fixed* VHD), and a
floppy is 160 KB to 2.88 MB. Guest writes go straight to the image on the card.

To use another SeaBIOS build, put its `bios.bin` and/or `vgabios.bin` in `roms/` in the data
folder (`/pico-386/roms/` unless Settings > Root path says otherwise): each file there replaces
the built-in one. A `roms/` folder left from an older release holds the same
files as the built-in ones, so it does no harm; it can be deleted.

MS-DOS, Windows and games are not included; use your own copies.

## Using it

The home menu lists the **startups**. The first, **PC**, uses `c.img` as C: (or `dos.img` or
`win.img` if there is no `c.img`). The P4's PC asks for 32 MB of RAM and steps down 4 MB at a
time until it fits. The CPU type only changes what programs detect, not the speed.

**Drives.** Choosing a startup opens its drives screen first:

| Row | What it does |
|---|---|
| **Start** | Turns the PC on. It boots from A: if a floppy is in, otherwise from C:. |
| **A: floppy**, **B: floppy** | Put in a floppy image, a folder or a `.zip`, or eject it. |
| **C: hard disk** | Pick the hard-disk image. |
| **D: SD folder** | Pick a folder or a `.zip` on the SD card. The PC sees it as drive D:. |
| **CD-ROM** | Put in an `.iso`, or eject it. |
| **Boot from** | C:, or the CD before C:. |
| **Rename**, **Delete** | Rename the startup, or delete it (every one but PC). |

The file browser shows only files that fit the drive, and labels each one with its type and
size: "Floppy 1.44 MB", "Hard disk 128 MB", "CD 650 MB", "Zip 226 KB". In a long list:

- **Typing a letter** jumps to the first name that starts with it. The same letter again goes to
  the next one, and several letters typed quickly add up.
- **F2** searches: type part of a name, and the list shows only the names that hold it. Esc
  brings the whole list back.
- A name or a value too long for its row scrolls while the row is selected.

**D: is a folder or a zip on the card.** It's the easy way to get files in and out of the PC.
Put programs or games in a folder from your computer, then pick that folder as D:.

- DOS sees the folder's files and subfolders as an ordinary hard disk. Windows 95 also sees their
  long names.
- What the PC changes on D: (new, edited, renamed or deleted files) is saved into the folder
  **when you turn the PC off** with Quit machine in the in-game menu, or when you change C: or D:.
  "Saving" shows while it writes. If the PicoCalc loses power first, those changes are lost.
- A zip is unpacked once to `/pico-386/.unzipped/`. The PC then runs from that copy, and its
  writes go there, never into the zip.
- Files DOS creates get DOS names (`NEW.TXT`). Files that were already there keep their names.
- If no C: is set, the folder is C: instead.
- Formatting or repartitioning D: is never written back, so it cannot wipe the folder.
- The disk is sized for the folder plus 32 MB free, up to 2 GB. Above 504 MB, plain MS-DOS
  can't read it; FreeDOS and Windows 95 can.
- `/pico-386` itself can't be D:, since it holds the PC's own disks.

**A: and B: take a folder or a zip too**, as a 1.44 MB floppy. Unlike D:, it can be swapped
while DOS runs, so you can go through a folder of game zips without restarting the PC.

- A zip that holds floppy images (`.ima`, `.img`, `.vfd`), such as a game's disk set, puts the
  images themselves in the drive. You pick the disk, and the drive's row then offers **Change
  disk**, with the next disk already selected.
- A folder or zip holding more than 1.44 MB is refused ("Too big for a floppy (use D:)").
- What the PC writes on the floppy is saved to its folder when you eject it, swap it, or turn
  the PC off. "Saving A:" shows while it writes.
- The same folder can't be in two drives at once.

**While it runs**, the in-game menu (**Ctrl-Esc** or **Ctrl-F1**) has the same drive rows:

- **A:, B: and the CD** change immediately, like swapping a real disk, and DOS sees the new disk.
  This is how you feed a multi-disk installer.
- **C: and D:** restart the PC with the new disk, as a real PC would need.

**Snapshots** keep the running PC: its memory, the screen, every device and the drives it had.
Boot DOS once, then save a snapshot at the prompt, and start from it next time in a second or
two.

- **To save:** pick **Save snapshot** in the in-game menu and type a name (for example
  "DOS ready"). A startup can have any number of snapshots.
- **To start from one:** pick **Snapshots** on the startup's drives screen, or **Load snapshot**
  in-game, choose one, then **Start from it**. The drives come back as they were in the snapshot,
  and the PC goes on from where it stopped. The same list has **Delete**.
- **When a disk changed since the snapshot:** DOS keeps parts of its disks in memory, so starting
  a snapshot after its C: (or another written disk) was changed can damage that disk. The list
  warns with "A disk was written since". Save a new snapshot after installing something.
- **A D: folder or a folder floppy with unsaved writes can't be snapshotted.** Their writes reach
  the folder only when the PC stops, so restart the PC first.
- The DOS clock goes on from the snapshot's time.

**Create a hard disk** (home menu) makes a new, empty, formatted C: drive:

1. Pick a size: 32, 64, 128, 256 or 504 MB.
2. Pick a file: `c.img`, a new `diskN.img`, or **Type a name** for a name of your own (`.img` is
   added).

The disk comes out partitioned and formatted (FAT16). Until DOS is installed on it, it shows
"This hard disk has no DOS yet". To install DOS, put a DOS install floppy in A:, then Start.

**Create new startup** asks for a name and opens the new startup's drives screen. Deleting a
startup removes only its `.ini`; the disk images stay.

**Everything is remembered.** The drives, the keyboard mouse's mode and buttons, and the
settings are saved to the startup as you change them, whether on the drives screen or in-game.
So the startup comes back the same way next time. A floppy left in A: boots again, as on a real
PC; eject it to boot from C:.

**Settings** has the volume, the FPS meter, the font size for 80x25 text (4x12, which fills the
screen, or 4x8), and these:

- **Disk activity** (off by default): the letters of the drives that hold something (A: B: C: D:,
  and CD) at the top right of the screen, blinking red while the PC reads or writes them. Also in
  the in-game menu.
- **Root path**: the data folder, `/pico-386` by default. Startups, disks, snapshots and unpacked
  zips live there, and the file browser opens there. Pick another folder on the card and the home
  menu lists its startups (a folder with none gets a new `pc.ini`). `pico386.cfg` stays in
  `/pico-386`.
- **New startups**: what a new startup gets for the arrow keys' mode, the two mouse-button keys
  and the "Shift for arrows" key (Arrows, Alt, Right Shift and F5 unless you change them). Each
  startup can still change its own in-game.

The FPS line also shows the PC's speed in MIPS (millions of instructions per second). It reads
low while DOS sits idle at a prompt.

**About** (home menu) shows the version and the credits: everyone whose work is in the firmware
or on the SD card.

### Keys

Every key goes to the PC except these:

| Keys | What they do |
|---|---|
| **Ctrl-Esc**, **Ctrl-F1** | the in-game menu: Resume, Reset, the drives, Save and Load snapshot, the arrows' mode, the mouse buttons, Ctrl+Alt+Del, Quit machine |
| **Both Shifts together**, or **Ctrl-Tab** | the next mode for the arrows (see below) |
| **Ctrl+Caps Lock** | zoom: a picture over 320x310 (Windows, 640x480 games) at 1:1, in a window that follows the mouse pointer |
| **Ctrl+Alt+Del**, **Ctrl+Alt+Backspace** | restart the PC |
| **Ctrl-PgUp** (in the PC), **Ctrl-Shift-Up** (in the menus) | back to the loader |
| **Ctrl-F8** (in the PC), **Ctrl-Shift-F3** (in the menus) | restart the PicoCalc |

The arrows have three modes. The current one shows for 2 s under the picture when it changes:

- **Arrows:** arrow keys, as normal.
- **Mouse:** the arrows move the mouse pointer, speeding up while held, and the button keys click.
- **Both:** the arrows move the pointer and are also sent as arrow keys.

In Mouse and Both, the button keys (Alt and Right Shift, unless changed in the in-game menu)
are only mouse buttons. DOS needs a mouse driver (CTMOUSE); Windows has its own.

**Zoom** (Ctrl+Caps Lock) shows graphics pictures larger than 320x310 at their own size,
cropped to a window centred on the mouse pointer. At the picture's edges the window stops and
the pointer moves on to the edge; back in the middle, the window follows it again. While it is on, the arrows move the pointer (Arrows mode becomes Mouse). The emulator only sends mouse movements, so the
pointer's place is estimated; if the window drifts off the pointer, push the pointer into a corner to line
the window up again. Text modes are not zoomed.

Shifted characters are sent as Shift plus the US-layout key, so set the PC to the US keyboard
layout. Keys repeat like a real keyboard (500 ms, then 30 a second). **Caps Lock** works on
letters; the PC's own Caps Lock stays off.

### The network (P4 only)

**Settings > Network** fits the PC with an NE2000 card (I/O 300h, IRQ 9) that reaches the
internet through the P4's Wi-Fi, as if a cable were plugged in. Turn on **Network card**, then
start the machine. **Wi-Fi** picks the network: the one esp32loader joins (the default), one
from a scan, or a typed name. **Status** shows whether it has joined.

The PC gets its address by DHCP (10.0.2.15, gateway 10.0.2.2, DNS 10.0.2.3). In DOS, load a
packet driver for the card and then a TCP/IP stack, for example
[mTCP](https://www.brutman.com/mTCP/) with Crynwr's `NE2000.COM`:

```
NE2000 0x60 9 0x300
SET MTCPCFG=C:\MTCP\MTCP.CFG
DHCP
```

In Windows 95, add the "Novell/Anachem NE2000 compatible" adapter at 300h, IRQ 9, with TCP/IP
on DHCP.

**Web proxy** sends the PC's web traffic (port 80) to [Protoweb](https://protoweb.org/), which
serves the web of the 1990s to period browsers, so a browser needs no proxy settings. **Line
speed** picks Protoweb's simulated modem or line. **Protoweb 2** and **Custom** (host:port) are
the other choices, and **Off** goes to the real web, where most sites now need HTTPS.

### The .ini files

A startup is a tiny386 `.ini` file. Every key tiny386 knows works in it (`fda`, `fdb`,
`hda`..`hdd`, `cda`..`cdd`, `mem_size`, `vga_mem_size`, `[cpu] gen`/`fpu`), and paths are
relative to the card root. Our keys are under `[pico]`:

- `name`: the name in the home menu
- `boot = cd`: try the CD before C:
- `mouse`: the arrows' mode (0 arrows, 1 mouse, 2 both)
- `mouse_left`, `mouse_right`: the button keys (`alt`, `rshift`, `lshift`, `ctrl`, `space`,
  `enter`, `tab`, `bs`, `z`, `x` or `none`)

### If the Pico 2 freezes

The RP2350 build starts the chip at its rated 150 MHz and then raises it to 300 MHz, twice that,
at 1.20 V (the chip's default is 1.10 V). Most boards cope, but some RP2350 boards freeze at random
within seconds. `pico-386/rp2350.ini`
(read at power-on, ignored by the P4) has four settings, all commented out. Uncomment one at a time
by removing the `;`:

- `vreg = 1.30`: more core voltage (1.10-1.30), keeps the speed
- `mhz = 250`: a lower clock (100-400), slower but steadier
- `psram_div = 3`: a slower clock for the mainboard's RAM chip (2-10)
- `psram_quad = 0`: talk to the mainboard's RAM chip over one data line instead of four (slower)

The last two have no effect on a Pico LiPo 2, which uses the RAM on the module.

### Overclocking the Pico 2

`mhz` also goes above 300, with more voltage: `mhz = 360` with `vreg = 1.25`, or `mhz = 400` with
`vreg = 1.30`. FastDoom runs about 10% faster at 360 and about 20% faster at 400 than at 300. Not
every chip runs it: if the PicoCalc freezes or a game crashes, go back a step. A Pico LiPo 2 ran
FastDoom at about 1.5 MIPS at 360 MHz and 1.30 V, but crashed at 400.

The serial log on the USB-C port (115200 baud) shows what was applied (`clock: ...`), the RAM in
use (`psram: ...`) and
the clock and voltage in use. Also make sure the keyboard runs ClockworkPi's official firmware
(1.7). Custom keyboard firmware has caused freezes.

## Making a disk image

A FreeDOS hard disk, all on the PicoCalc:

1. **Create a hard disk**: 128 MB, `c.img`.
2. **PC**: set A: to `disks/freedos/x86BOOT.img` (FreeDOS 1.3 FloppyEdition, in the repo's
   `sdcard/`). Then Start.
3. Answer the installer. When it asks for the next diskette, press Ctrl-Esc, set A: to
   `x86DSK01.img` (then 02, 03…), and press a key. Wait for each prompt: a disk takes a minute or
   more to read.
4. At the end, eject A: and restart. It boots from C:.

Or prepare an image on a PC with QEMU (`-hda c.img`) and copy it to the card.

**More free memory for games.** DOS games that need 560 KB or more want DOS loaded high. Add
`DOS=HIGH` to `C:\CONFIG.SYS` (with `DEVICE=C:\DOS\HIMEM.SYS` before it).

**A CD-ROM in DOS** needs a driver. Under MS-DOS, put a CD driver such as FreeDOS's `UDVD2.SYS`
in `C:\DOS`, add `DEVICE=C:\DOS\UDVD2.SYS /D:CDROM1 /UX` to `CONFIG.SYS`, and add
`C:\DOS\MSCDEX.EXE /D:CDROM1 /L:E` to `AUTOEXEC.BAT`, ahead of SMARTDRV.

## Building

**ESP32-P4.** Run the VS Code task **P4: Build** or **P4: Build & Upload** (COM9). It uses the
same Arduino-ESP32 3.x install as emu8, emu16 and pico-amiga (`~/.emu6502-p4`).

**RP2350.** Run the task **RP2350: Build** or **RP2350: Build & Upload** (COM7). It uses
[arduino-pico](https://github.com/earlephilhower/arduino-pico) 6.1.1 from the default
arduino-cli folder, with FreeRTOS at 150 MHz (raised to 300 MHz at start), and writes `build-rp2350/pico386-rp2350.uf2`.

**A release.** `tools/pml-app/package.ps1 -Version X.Y.Z` builds both firmwares and writes
`build-pml/pico-386/` and the PicoMultiLoader zip. The zip also carries the SD card's data: every
file under `sdcard/pico-386/` that git tracks (the BIOS, the FreeDOS and empty disks, the tests).
The version lives in [`pico386/src/version.h`](pico386/src/version.h), which the script rewrites;
the boot splash and the About screen show it. The splash picture is
[`docs/pico-386-splash.png`](docs/pico-386-splash.png): after changing it, run
`python tools/gen_splash.py` to regenerate `pico386/src/frontend/splash_img.h`.

**Desktop.** You need MSYS2 MinGW32 with SDL2 and CMake. Run the task **desktop: build**, or:

```sh
cmake -G "Unix Makefiles" -S . -B build -DCMAKE_BUILD_TYPE=Debug && make -C build -j8
```

`-DEMU_LOWMEM=ON` (in `build-lowmem`) simulates the RP2350's memory: 4 MB of guest RAM paged
through 64 KB. The repo's `sdcard/` folder plays the SD card. The test hooks `PC_INI`,
`PC_KEYS`, `PC_SHOT`, `PC_WAV` and `PC_SD` are described in `CLAUDE.md`.

## Layout

```
pico386/pico386.ino       setup()/loop() -> src/frontend/app.cpp
pico386/board.h           pins, screen geometry and memory model (P4, RP2350, desktop)
pico386/core.h            the interface the emulator core implements
pico386/src/hal/          hal.h, picocalc/ (ESP32-P4), picocalc_rp2350/ (Pico 2), desktop/ (SDL2)
pico386/src/frontend/     menus, file browser, settings, game loop
pico386/src/pc/           the PC: glue, keyboard, screen, startups, folder and zip disks, paging
pico386/src/pc/tiny386/   the vendored emulator (see THIRD_PARTY.md)
tools/                    font generator, PicoMultiLoader packaging, device remote control
docs/screenshots/         the pictures above
sdcard/                   a ready SD card: FreeDOS, empty disks and tests
```

## Third-party code

| Part | Origin | License |
|---|---|---|
| The PC emulator (CPU, chipset, VGA, IDE, SB16, Adlib, speaker) | [tiny386](https://github.com/hchunhui/tiny386) by Chunhui He, with device models from QEMU | BSD-3-Clause, MIT |
| The OPL2 emulator (Adlib) | MAME's fmopl by Tatsuyuki Satoh, via DOSBox, QEMU and tiny386 | LGPL-2.1-or-later |
| The .ini parser | [inih](https://github.com/benhoyt/inih) by Ben Hoyt | BSD-3-Clause |
| The UI fonts | X11 misc-fixed, via FabGL and emu8 | public domain |
| SeaBIOS and SeaVGABIOS (built into the firmware, `pico386/src/pc/bios_rom.h`) | [SeaBIOS](https://github.com/coreboot/seabios) rel-1.17.0-20-g81ec9ec0, from the tiny386 release; a `bios.bin`/`vgabios.bin` in `roms/` of the data folder replaces it | LGPL-3.0 |
| FreeDOS 1.3 and UDVD2.SYS (`sdcard/pico-386/disks/`) | [freedos.org](https://www.freedos.org/) | GPL and other free licenses |

`THIRD_PARTY.md` has the details, and lists every change made to tiny386.

## License

GPL-2.0-or-later for this project's own code (see `LICENSE`).
