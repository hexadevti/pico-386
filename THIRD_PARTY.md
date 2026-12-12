# Third-party code in pico-386

pico-386 is distributed under the GNU General Public License, version 2 or (at your option) any
later version (see `LICENSE`). Everything vendored here is GPL-compatible.

| Component | Path | Origin | License / terms |
|---|---|---|---|
| UI bitmap fonts | `pico386/src/frontend/fonts/uifont.h` | X11 misc-fixed 6x10 / 7x13 (via FabGL, via emu8) | Public domain |
| Frontend, HAL, P4 display/keyboard/audio bring-up | `pico386/src/frontend/`, `pico386/src/hal/` | pico-amiga / emu16 / emu8 | Same author as pico-386 |
| tiny386 PC emulator (i386 CPU + x87, PC chipset, VGA/VBE, IDE, i8042, SB16, Adlib, PC speaker) | `pico386/src/pc/tiny386/` | [hchunhui/tiny386](https://github.com/hchunhui/tiny386) @ `43b4b85412563915e61e69e3f740d326edaba912`, by Chunhui He; device models derived from QEMU | BSD-3-Clause (`tiny386/LICENSE`); the QEMU-derived files carry their MIT headers |
| OPL2 emulator (Adlib) | `pico386/src/pc/tiny386/fmopl.c`, `fmopl.h`, `fmopl_table.h` | The MAME fmopl 0.37a by Tatsuyuki Satoh, as relicensed in DOSBox/QEMU and carried by tiny386 | LGPL-2.1-or-later (header of `fmopl.c`) |
| ini parser | `pico386/src/pc/tiny386/ini.c`, `ini.h` | inih by Ben Hoyt, via tiny386 | BSD-3-Clause (headers) |

| SeaBIOS and SeaVGABIOS (the PC's BIOS and VGA BIOS), built into the firmware | `pico386/src/pc/bios_rom.h` | `bios.bin` and `vgabios.bin` from the [tiny386](https://github.com/hchunhui/tiny386/releases) release tarball, unmodified: SeaBIOS `rel-1.17.0-20-g81ec9ec0-dirty`, built by tiny386's CI on 2026-10-18 | LGPL-3.0 |

**SeaBIOS and SeaVGABIOS (2026-12-10).** They were files on the SD card until v0.4.0; now
`tools/gen_bios.py` turns them into `bios_rom.h`, and `load_rom` (`pc_platform.cpp`) copies them
into guest RAM from flash (`T386_BUILTIN_ROM` paths from `t386_start`). They run as a ROM image
in the emulated PC and are not linked with pico-386's code. LGPL-3.0's terms for conveying them:
- **Source:** SeaBIOS is at <https://github.com/coreboot/seabios> (SeaVGABIOS is its `vgasrc/`);
  this build is commit `81ec9ec0` (20 commits after `rel-1.17.0`) with tiny386's build
  configuration and changes, which are in tiny386's repository. Release zips should carry the
  matching SeaBIOS source.
- **Replacing them:** a `bios.bin` or `vgabios.bin` in `roms/` in the data folder on the card
  (`/pico-386/roms/` unless Settings > Root path names another) is used
  instead of the built-in one (each on its own), so a modified SeaBIOS needs no new firmware.
  `python -I tools/gen_bios.py --extract dir` writes the built-in images back out.
- The firmware's About screen names them and their license.

## Core selection (2026-10-18)

- **tiny386: chosen.** It is the only small emulator that has a real i386 (protected mode,
  paging, optional x87) together with VGA/VBE and SB16. It is flat C99 with five platform hooks,
  and it already runs Windows 9x on an ESP32-S3. Its licence is BSD-3/MIT, plus fmopl under
  LGPL-2.1+.
- **Rejected:**
  - FabGL PCEmulator, Faux86 and 8086tiny: 8086 with CGA only.
  - pico-286: built around the RP2040.
  - DOSBox, PCem and 86Box: far too big, and their dynarecs have no RISC-V backend.

## Changes to tiny386

The vendored copy is the upstream `src/` core. These were left out:

- the platform front ends (`main.c`, `win32.c`, `esp/`, `wasm/`, `android/`)
- `ne2000.c`, which needs a host network. `ne2000_stub.c` (new) gave `pc.c` an inert card. It was
  brought back on 2026-11-18 for the network (below); the stub stays for the RP2350.
- `adlib_nuked_opl3.h`, the alternative OPL3 that is not used (`USE_NUKED_OPL3` stays unset).
- the Makefile

Changes, all made on 2026-10-18 and all marked `pico-386` or `TINY386_PICO` in the source:

- **`tiny386_port.h` (new).** It replaces the Makefile defines: `BPP 16`, `I386_ENABLE_FPU`,
  `USE_FMOPL`, `FMOPL_USE_STATIC_TABLE` and `PC_STEP_COUNT 2048`. It also routes `malloc`/`free`/
  `fopen`/`fclose` to tracked versions in `pc_platform.cpp`, so a session can be torn down. Every
  `.c` file includes it first.
- **Renames.** Arduino only copies known source extensions:
  - `fmopl.inc` → `fmopl_table.h`, which was generated once with upstream's `make prepare`
    (`-DGENTABLE`)
  - `i386ins.def` → `i386ins_def.h`
  - `simd.inc` → `simd_inc.h`

  The `#include` lines in `fmopl.c`, `i386.c` and `fpu.c` follow.
- **`i386.c`, `pc.c`, `vga.c`:** `#pragma GCC optimize("O3")`, as upstream builds these at -O3.
  `i386.c` no longer `usleep(1)`s on HLT, because the frame loop paces itself.
- **`i386.c`:** `cpui386_get_pc` (declared in `i386.h`) reads CS and EIP without touching the CPU,
  for the RP2350's diagnostics task on the other core (`cpui386_get_state` refreshes the flags).
- **`i386.c`:** when `ESP_PLATFORM` is defined but `BUILD_ESP32` isn't (our P4 build), it includes
  `esp_attr.h` and puts `cpu_exec1` in IRAM (`IRAM_ATTR_CPU_EXEC1`) along with the functions
  already marked `IRAM_ATTR`. The flag getters, `refresh_flags`, `read_desc`, `set_seg`,
  `enter_helper`, the LSEG/XLAT helpers, `check_ioperm`, `pmcall`, `pmret`, `cpui386_step` and
  `cpu_getflags` gained `IRAM_ATTR`, and `parity_tab` gained `DRAM_ATTR`.
- **`pc.c`:** `PC_STEP_COUNT` can be overridden.
- **`vga.c`, `vga.h`:**
  - Under `TINY386_PICO`, graphics modes draw at their real size, top-left in the framebuffer.
    Line-doubled 320x200 is written as 320x200, not 640x400, and there is no `SCALE_*`/`SWAPXY`.
    The frontend scales the picture.
  - The size of the last picture is recorded.
  - `vga_pico_info()` (new) reports the mode, the text-mode registers, the text RAM, the font
    and the palette, for the frontend's own text renderer.
- **`misc.c`:** no host-console code (`termios`/`CaptureKeyboardInput` become no-ops).
  Emulink command 0x100 always reports two 1.44 MB floppy drives, so a disk can be put in A: or
  B: while the PC runs, even if the drive was empty at power-on.
  `emulink_attach_floppy` also takes a folder: it becomes a 1.44 MB FAT12 floppy over
  `pc_folder.cpp` (`fdf[]`, read and written a sector at a time through `fdbuf`), and taking it
  out writes the guest's changes back to the folder. `emulink_floppy_folder()` (new, `misc.h`)
  returns it. Commands 0x101/0x102 also reject a drive number above 1 before using it.
- **`ide.c`:** a CD drive given an empty path starts empty instead of `exit(1)`, and
  `block_device_reinit` with an empty path ejects the disc. This gives every machine a CD drive
  that can be filled later.
  TEST UNIT READY on an empty drive answers NOT READY / MEDIUM NOT PRESENT (2026-11-18).
  Upstream answered ready, so Windows 95's media poll (every ~4 s) saw a disc that READ TOC then
  denied, and retried about 30 times each poll (some 300 commands), with the hourglass showing.
  Now each poll is 4 commands, and a disc in the drive is still found (the CD's autorun opens).
  A hard disk whose path is a folder becomes a block device over `pc_folder.cpp` (a FAT16 disk
  built from that folder; see the D: drive in the README).
- **`pc.c`:** the IDE attach loop skips an empty path only for hard disks, so an empty CD drive
  is still created.
- **`fmopl.h`:** single-precision `FLOAT` under `TINY386_PICO`, as on upstream's ESP32 builds (the P4 FPU is single precision).
- **`fmopl.c`:** `YM3812UpdateOne` returns zeros without running the synthesis when every
  operator's envelope is off and holding (`evc >= EG_OFF`, `evs == 0`). It still advances the
  LFO counters and clears the feedback history, as the loop would. FastDoom with `-nomusic`
  spent about 7% of the P4's emulator core on a silent OPL (2026-11-10).
- **Compact OPL tables (2026-11-14, `FMOPL_COMPACT`, set in `tiny386_port.h` for the low-memory
  builds only):** upstream reads 128 KB of tables at random for every sample (`TL_TABLE`,
  `SIN_TABLE`, `ENV_CURVE`). On the RP2350 they sat in flash behind the 16 KB XIP cache.
  - `fmopl.c`'s `opl_out` builds `SIN_TABLE[wave][phase][env]` from a quarter sine of log
    indices (`SIN_LOG`, 513 x 16 bits) and a 256-entry exponential (`TL_EXP`) shifted right once
    per 256 steps, as the real chip does. `env_curve` computes `ENV_CURVE` (exact for all 8193
    entries). `OP_OUT` calls `opl_out`.
  - `fmopl.h`: `OPL_SLOT` keeps a wave number (`wave`) instead of the `wavetable` pointer; the
    three places that set it follow.
  - `fmopl_table.h`: `TL_TABLE`, `SIN_TABLE` and `ENV_CURVE` are left out under `FMOPL_COMPACT`.
  - `fmopl_compact.h` is generated from `fmopl_table.h` by `tools/gen_fmopl_compact.py`; never
    edit it.
  - The waves and the envelope are exact. With the exact `TL_TABLE` in place of `TL_EXP` the
    output is bit-identical to upstream's (a desktop harness of 737k samples: every wave,
    connection and feedback, the LFOs and random register writes). Upstream halves the level every
    6.02 dB and this every 6 dB, so levels differ by up to 0.31 dB, near -90 dB.
  - SimCity's title music on the device: mix 680 to 335 ms per 2 s, and the user found it sounds
    right. On the desktop the big tables
    fit in the cache and this is about 40% slower, and the P4 has not been measured, so both keep
    upstream's.
- **`sb16.c`:** the six `resample_*` functions are replaced by one resampler (`sb16_read` plus
  the loop in `sb16_audio_callback`, state in `rs_frac`/`rs_prev`/`rs_cur`). Upstream's restarted
  its rate counters on every mixer call and rounded the rate ratio to a fraction with a
  denominator of at most 8, so each call dropped or repeated a sample (a 60 Hz buzz) and rates like
  8000 Hz played off pitch. The new one keeps its 16.16 position between calls, interpolates
  linearly, and also plays signed 8-bit, which upstream left silent. When the DMA data runs out
  it holds the last value instead of dropping to silence, and counts it in `sb16_starved`.
  The held value fades to 0 (x1023/1024 a sample, about 23 ms; 2026-11-13): SimCity Classic's
  sound effects ended near the bottom of the range, and the hold kept the output at -29000 of DC.
  The DSP's write status (22Ch, `dsp_read`) now sets its busy bit on 8 reads in 16, as DOSBox
  does (2026-12-03); upstream always read 0. A real DSP's bit flips by itself, and Zone 66 stops
  its sound by waiting for one read with the bit set and then one with it clear, so it hung
  forever after its intro (Esc, or the end of the story). The counter is a static, not in
  `SB16State`, so snapshots keep their size.
- **The timer (2026-11-02).** Prince of Persia's 240 Hz music timer dragged and sped up on the
  RP2350. Only 140-160 IRQ0s a second got through there, and 15% of those were lost.
  - **`pc.c`:** `pc_step` calls `i8254_update_irq` every `PC_TIMER_STEP` (256) instructions
    instead of once per `PC_STEP_COUNT`, since a step can take 10 ms when guest RAM pages in.
  - **`i8254.c`, `i8259.c`:** an IRQ0 edge that found IRQ0 still pending in the PIC merged with
    it, and the tick was lost. The PIT now asks first (`i8254_set_irq_pending`,
    `i8259_irq_pending`) and keeps the tick for later, at most 50 ms (or two periods) of them.
  - **Counters for the RP2350 heartbeat:** `pit_irq0_fired`, `pic_irq0_merged` and
    `i8254_info`, read through `t386_timer_info`.
  - **Result on the device:** 450-495 IRQ0s every 2 s of the 480 due, and none lost.
  - **`i8254.c`, the tick count (2026-11-13):** `(uint64_t) us * PIT_FREQ / 1000000` was a libgcc
    call (`__udivmoddi4`) on the RP2350: 15% of the time with Prince of Persia's intro, and two
    thirds of it with the guest halted. `pit_ticks` gives the same result exactly (checked over 6M
    values) with 32-bit divisions.
- **The sound rate and the run loop (2026-11-02).**
  - **`adlib.c`, `pcspk.c`, `sb16.c`:** the fixed 44100 Hz output rate became `T386_AUDIO_RATE`
    (`tiny386_port.h`, the board's `AUDIO_OUT_RATE`). The RP2350 mixes at 22050 Hz, which halves
    the OPL synthesis. sb16.c's check of the guest's own rate (`freq >= 44100`) is unchanged.
  - **`pc.c`:** `pico_spk_writes` and `pico_adlib_writes` count guest writes to port 61h and to
    the Adlib/SB FM ports. `t386_run_until` reads them to mix right after the guest plays a note.
- **Skipping unchanged pictures (2026-11-14).** **`pc.c`:** `pico_vga_gen` (new) is bumped by every
  guest write to VGA memory (`iomem_write*`, the three linear-framebuffer write paths) and VGA
  ports. `pc_video` skips a graphics picture when it has not moved since the last one drawn.
  FastDoom on the P4: 1.8 to 2.1-2.2 MIPS, since each redraw read about 400 KB of PSRAM that the
  guest's RAM shares. The P4 no longer skips (2026-11-15): Prince of Persia's Adlib music crackled
  there with it, and was clean without it. The cause is not known yet.
- **Snapshots (2026-11-03).** `snap.h` (new, ours) moves each device's state through a `SnapIO`.
  Every struct is preceded by its size, so a build with another layout refuses the file.
  - **`pc.c`:** `pc_snap` saves the `PC` fields, then the CPU, PIC, PIT, CMOS, both IDE buses,
    VGA, i8042, both DMA controllers, SB16, speaker, Adlib, i440FX and emulink. The serial port
    is not saved.
  - **`i386.c`, `fpu.c`, `i8042.c`, `i8254.c`, `i8257.c`, `i8259.c`, `ide.c`, `misc.c`, `pci.c`,
    `pcspk.c`, `sb16.c`, `vga.c`:** a `*_snap` each (under `TINY386_PICO`). They save the whole
    struct, and on load keep the fields that point into this session (other devices, callbacks,
    host buffers, open files). The CPU's TLB is emptied on load.
  - **`adlib.c`:** the OPL's state holds pointers into itself, so `adlib_write` keeps a shadow of
    the 256 registers and the address latch, and a load replays them (key-on last, timer control
    left out). Notes that were playing restart from their attack.
  - **`tiny386_port.h`:** `fwrite` goes to `t386_fwrite` (`pc_platform.cpp`), so the first write
    to a disk image after a start or a snapshot marks that disk as changed.
- **The guest's debug port on the P4 (2026-11-03).** `tiny386_port.h` sends `putchar` to
  `t386_putchar` (`pc_platform.cpp`), which writes SeaBIOS's port 402h log a line at a time through
  `hal_log`. Written straight to the UART, it cut into the serial remote's screenshot rows.
- **`i386.c` fast paths (2026-11-03, not on the RP2350).** The P4 spent over a third of its time
  calling `translate`, the loads and stores and `fetch8` (sampled with `prof_p4.cpp`). Under
  `I386_FASTPATH` these became inline wrappers, with upstream's functions behind them as the slow
  path (`SLOW(name)` = `name_slow`, noinline):
  - `translate`: in real mode the address is base + offset. In protected and V86 mode, if the selector
    isn't null, it is the same with paging off, or a TLB hit that stays in its page and that the
    access is allowed (setting the dirty bit for writes).
  - `load8`-`32`/`store8`-`32`: a single translated address in RAM outside 0xa0000-0xbffff
    (`PLAIN_RAM`) goes straight to `pload`/`pstore`.
  - `fetch8`: the next byte from `ifetch.paddr`.
  CheckIt on the P4: 9.40x to 10.95x PC-XT under MS-DOS 6.22, and 7.65x to 8.68x under FreeDOS with
  JEMMEX (V86 mode). `cpu_exec1` grew by 8 KB of IRAM. The RP2350 keeps the original code
  (`SLOW(name)` = `name`), because its SRAM has no room for it.
- **Flat 32-bit fast path (2026-11-15, P4, `i386_flat.h`, new).** While CS/DS/SS have base 0,
  paging is off and the code is 32-bit (FastDoom under DOS/32A), `cpu_exec_flat` runs the common
  instructions with the registers in a local array and host pointers into guest RAM: the ALU ops
  (8/16/32-bit), MOV, LEA, PUSH/POP, Jcc, JMP/CALL/RET, the shifts, SHLD/SHRD, MOVZX/MOVSX, IMUL,
  the F6/F7/FE/FF groups, SETcc, CWDE/CDQ. The lazy flags are set exactly as `i386.c`'s helpers
  set them. Anything else (prefixes, the VGA window, a #DE) leaves with nothing changed and runs in
  `cpu_exec1`, hooked in `i386_exec.h`. Checked on the desktop with `-DT386_FLATCHECK` (each
  instruction run again by `cpu_exec1` and compared): 587M instructions in FastDoom, 0 differences.
  FastDoom on the P4: 1.75-2.1 to 3.7-4.1 MIPS, 215 to about 100 cycles per guest instruction,
  4-5 to about 10 fps.
- **`i8042.c`: one keyboard byte at a time (2026-11-06).** In Prince of Persia, keys piled up and
  the prince kept moving on his own. Upstream took the next queued byte on every read of port
  60h. A real 8042 keeps the byte it holds until the keyboard sends another, about 1 ms later. So
  an INT 9 handler that reads 60h and then chains to the BIOS's, which reads it again, lost every
  other byte while keys were queued (the typematic repeat queues them), key releases included.
  - Now a read takes a byte only when the output buffer is full (`KBD_PENDING_KBD`). Otherwise it
    returns the last byte again (`ps2_last_data`).
  - After each byte the next one waits `KBD_HOLD_US` (1 ms of guest time): `kbd_hold` keeps the
    IRQ down, and `kbd_step` raises it when the hold ends.
  - The hold is kept out of snapshots (it sits after the 4 bytes `i8042_snap` moves) and cleared
    on load.
  - During the hold, mouse data waiting behind the keyboard byte stays hidden: no `MOUSE_OBF`, no
    IRQ 12, and port 60h still gives the keyboard byte. `kbd_step` shows it when the hold ends.
    Prince masks IRQ 12, so mouse packets sent while it ran (the keyboard mouse, with CTMOUSE
    loaded) stayed queued for good. SeaBIOS's INT 9 then saw `MOUSE_OBF` after Prince's read
    and dropped every key ("ps2 keyboard irq but found mouse data?!"). Prince reads Shift from
    the BIOS's flags, so Shift+Down never picked up the sword.
  - The hold starts only while IRQ 1 is in service (`i8259_irq_in_service`), since it exists for
    INT 9 handlers (2026-11-13). The keyboard died after Ctrl+Alt+Del on the RP2350 (DOS-128,
    CTMOUSE loaded). The key releases were still queued (3-10 bytes). SeaBIOS's `i8042_flush`
    polls 16 reads 50 us apart, and the hold gave it the same byte each time. It gave up on the
    keyboard (mode 12h or 73h at the prompt). Gating on the keyboard-disable bit fixed the in-game
    Reset but not Ctrl+Alt+Del, where the keyboard is still enabled at the flush. A heartbeat line
    `diag: kbd` shows the queues, status, mode, hold and both PICs' IMR/ISR/IRR
    (`kbd_debug_info`, `i8259_debug_info`, `t386_kbd_info`).
- **`i8042.c`: `ps2_mouse_queued` (2026-11-13).** Returns how many mouse bytes the guest has not
  read. The keyboard mouse (`pckbd_tick`) sends a packet only when that is 0 and the guest has
  run `s_mouseInstr` (8.5k) instructions since the last one. Movement is not added up meanwhile,
  and a packet moves at most `s_mouseStep` (4 px on LOWMEM, 8 elsewhere). Windows 3.1 on the
  RP2350 (0.075 MIPS) read each packet at once but took seconds to act on them, so the pointer
  kept moving after the arrow was let go. 40k instructions with the movement added up (24 px)
  stopped it but made the pointer jump; 8.5k/4 px glides at about 20 packets a second with no
  drift (10k: 16), and 7.5k and 5k drifted again. `@mpace <instr> <step>` (`remote.py mpace`) tunes it live.
- **`misc.c`: CMOS memory size (2026-11-16).** `cmos_init` fills bytes 15h/16h (640 KB base) and
  17h/18h (extended KB, at most 65535), as QEMU does. They were 0, and Windows 95's setup stopped
  in its hardware analysis with SU0152, "Your computer has 0 bytes of memory".
- **`vga.c`: 16-colour planar pictures (2026-11-17).** For Windows 95 on the standard VGA driver
  (mode 12h). All under `TINY386_PICO`:
  - `vga_graphic_refresh` decodes them 8 dots at a time through `pico_spread` (four plane bytes
    OR into eight 4-bit pixels); the old per-pixel loop does the last dots and every other mode.
  - Not under `T386_PAGED`: `vga_mem_write` flags each planar word it stores (`pico_dirty`, one
    byte per 64 words), and everything else that can change the picture sets `pico_dirty_all`
    (`PICO_MARK_ALL`): chain-4 and odd/even stores, `vbe_write`, and port writes other than the
    ones a planar driver makes around each store (the indexes, SR2, GR0-4, GR7, GR8, GR5 with the
    same shift mode). `vga_ioport_write` is now a wrapper around the old body
    (`vga_ioport_write1`), so the flag is set after the change. With only planar stores since
    the last refresh, only the lines holding flagged words are decoded, and `VGAPicoInfo`
    reports them (`dirty_y0`/`dirty_y1`). Writers store first and flag after; the refresh clears
    the flags before it reads anything, because the two run on different cores on the P4.
- **`i386.c`: descriptor reads (2026-11-17).** Under `I386_FASTPATH` (P4 and desktop), `read_desc`
  reads the 8 bytes straight from guest RAM when the TLB already holds their page (or paging is
  off), ring 0 may read it, they sit in one page and the page is plain RAM; anything else takes
  upstream's two `translate_laddr` + `load32`. Windows 95's 16-bit code loads a segment register
  in about 30% of its instructions (`MOV Sreg`, `PUSH/POP DS/ES`, far returns). Checked on the
  desktop against upstream's path for 335M loads during Windows 95's Control Panel, 0 differ.
  On the P4, `set_seg` + `read_desc` went from about 10.7% of core 1 to 2.8%.
- **`i386.c`: TLB entries (2026-11-17).** For every build. `struct tlb_entry` keeps the four
  `pte_lookup` answers of its PTE as bits (`deny`, `TLB_DENIED`) instead of a pointer into the table,
  so a hit tests a byte of the entry. It also keeps `dirty`, the PTE's dirty bit at refill: a write
  through the entry sets the bit in the PTE only the first time (`TLB_DIRTY`), where upstream
  read-modify-wrote the PTE (in PSRAM on the P4) on every store. A 386 caches D the same way, so a
  guest clearing it must flush (INVLPG, CR3), which empties this TLB as well. Windows 95 behaved
  the same on the desktop with and without it. On the P4 `translate` went from 12.4% of core 1 to
  11.3%; MIPS did not move measurably.
- **The network card (2026-11-18, P4 and desktop).** `ne2000.c` is upstream's again (MIT, from
  QEMU), with its host backends (tuntap, libslirp, the ESP32 Wi-Fi bridge, wasm) taken out:
  - `qemu_send_packet` hands the guest's frame to `pcnet_guest_frame` (pc_net.cpp, ours: a NAT with
    DHCP, DNS, ARP, ICMP echo to the gateway, TCP and UDP over the host's sockets, and an
    optional HTTP proxy rewrite for Protoweb).
  - `ne2000_step` calls `pcnet_poll`, which feeds queued frames to `ne2000_receive` while
    `can_receive_cb` (not stopped, ring not full) allows. `ne2000_can_receive` and
    `ne2000_receive` are exported in `ne2000.h` for that.
  - `isa_ne2000_init` returns NULL unless `pcnet_enabled()` (Settings > Network > Network card),
    and the I/O and step functions take a NULL card as an empty slot, as the stub did. The MAC
    comes from `pcnet_guest_mac`.
  - Under `PICO386_LOWMEM` the whole file is compiled out and `ne2000_stub.c` is used instead.

- **Disk activity counters (2026-12-10, for Settings > Disk activity):** each drive counts its
  transfers, read through new accessors by `t386_disk_io` (pc_glue.c), which `pcvid_disk_leds`
  compares between frames.
  - `ide.c`: `IDEState.io_count`, bumped in `ide_sector_read`, `ide_sector_write_cb1` and before
    each `cd_read_sector` in `ide_atapi_cmd_reply_end`. `ide_drive_io` (new, in `ide.h`) returns
    whether the drive is there and holds something (a CD drive needs a disc) and its count.
  - `misc.c`: `EMULINK.fdio[2]`, bumped by each floppy read or write through emulink.
    `emulink_floppy_io` (new, in `misc.h`) returns whether the drive holds a disk and its count.

### The low-memory build (2026-10-27, for the RP2350)

`T386_PAGED` is set by `tiny386_port.h` when `board.h` selects `PICO386_LOWMEM` (the Pico 2 build,
or the desktop with `-DEMU_LOWMEM=ON`). Guest RAM then lives in the mainboard's PSRAM, which is
not memory-mapped, and is paged through 1 KB SRAM frames (`pc_pagemem.c`, ours). Under the flag:

- **`i386.c`:**
  - `pload*`/`pstore*` go through `pm_read*`/`pm_write*`.
  - The string fast paths take `PHYS_PTR` (`pm_ptr`) instead of `phys_mem + addr`.
  - Those paths cut a run at `STR_PAGE` instead of 4096 (2026-10-28): a `pm_ptr` pointer is good
    only to the end of its 1 KB frame. Without the flag `STR_PAGE` is 4096, as upstream.
  - On the RP2350 (2026-10-28) the file is built at -O2 -fno-inline-functions instead of -O3,
    and `IRAM_ATTR` puts `cpu_exec1` and the helpers in `.time_critical.i386`, which
    arduino-pico copies to SRAM. `cpu_exec1` is 90 KB that way (79 KB at -Os, 137 KB at -O3).
    From flash it ran through the 16 KB XIP cache: CheckIt gave 1.73x PC-XT, and 3.15x in SRAM
    at -Os.
  - The TLB uses the non-pointer form that upstream keeps for `BUILD_ESP32`.
  - It keeps the physical address of the PTE (`ppte`) instead of a host pointer, so setting the
    accessed and dirty bits is a paged store.
  - **Speed (2026-11-13/14, branch `fast-cpu`).** CheckIt on the device went from 5.21x to 6.72x
    PC-XT (1792 to 2310 Dhrystones):
    - **Instruction fetch:** `ifetch` gained `ptr`, `fbase` and `fladdr`: the frame holding the
      running code and the linear address of its first byte. `fetch8pf` is one subtraction and a
      load while the instruction (15 bytes, plus `try_jcc8`'s peek at two more) fits in the
      frame, and `fetch8` reads through `ptr` inline, with `fetch8_slow` behind it. The pager
      clears `ptr` and `fbase` before a frame changes hands (`PM_IF_DROP`, `pm_set_ifslot`).
    - **`translate` in real mode** returns base + offset at once, without `segcheck` or paging
      (PG needs PE); the two calls were 10% of CheckIt's CPU test. Only without `I386_FASTPATH`.
      In protected mode with paging off (FastDoom under DOS/32A), the null-selector test is done
      there too, and laddr returned without the calls (2026-11-14; worth little on the device).
    - **`I386_FASTPATH` is off in every `T386_PAGED` build,** so the desktop's LOWMEM build runs
      the RP2350's code. With it on there, SeaBIOS aborted on entering protected mode.
    - **Hot and cold `cpu_exec1`:** the decoder and instructions moved to `i386_exec.h`, which
      `i386.c` includes twice. `cpu_exec1_full` (noinline, in flash) has every instruction;
      `cpu_exec1` (in SRAM) sends the 70 opcodes named in `I386_COLD` (BCD, string I/O,
      descriptor-table and control-register instructions, CMPXCHG, BSF/BSR, SHLD/SHRD, RCR, BTC,
      CMPS, SCAS, LOOPE and others that DOS and Windows 3.x hardly run, counted with
      `T386_OPSTATS`) to its `punt` label, which runs the instruction again in `cpu_exec1_full`
      from its first prefix. GCC folds the name compares, so a cold body is dead code. HLT, STI,
      POPF, IRET and loads of SS must stay hot, since `cpu_exec1_full` runs only one instruction.
      `cpu_exec1` went from 90 KB of SRAM to 66.5 KB. `fetch8pf` is `always_inline` there,
      because with two callers GCC no longer inlined it (CheckIt fell to 6.18x).
    - **`T386_OPSTATS`** (desktop only): prints on stderr at exit how often each opcode ran in
      the hot copy.
- **`i8257.c`:** DMA reads and writes go through `DMA_LOAD`/`DMA_STORE` (`pm_read8`/`pm_write8`).
- **`pc.c`:**
  - `pc_new` allocates no RAM (`t386_start` sets up the pages), and VRAM is the start of the
    SRAM arena (`pm_vram`).
  - The kernel command line is written with `pm_write`.
  - `PICO_VRAM_SYNC` after VGA and VBE register writes, and `PICO_LFB_HOLD` in the linear
    framebuffer's `iomem_write*`: they take lent VRAM back from the pager (below). (2026-11-14)
- **`vga.c`, `vga.h`:**
  - There is no framebuffer: `fb_data` is one 800-pixel line.
  - Each finished graphics line goes to a sink, `vga_set_line_sink()` (new).
  - The text-mode framebuffer pass is skipped, since the frontend draws text from text RAM.
  - VRAM above the SRAM's 160 KB, up to 256 KB, is read and written through `pm_vram_hi`
    (PSRAM, one cached 256-byte line) in the latched and odd/even paths. Upstream dropped those
    writes and read 0xff, which garbled Windows 3.0: its VGA driver keeps bitmaps above 40 KB
    per plane. (2026-11-13)
  - The display reads that VRAM too (2026-12-12): in `vga_graphic_refresh`, a line that reaches
    past the SRAM's 160 KB is copied to `pico_hibuf` (`pico_hi_line`: the lower part from SRAM,
    the rest from PSRAM through `pm_vram_hi_copy`, wrapping at 256 KB) and decoded from there.
    Until then it was read in place, past the end of VRAM, which is the pager's frames:
    Wolfenstein 3D's third page (32768 bytes per plane) showed noise from line 102 down (a
    user's report). Not for VBE modes or lines over 400 bytes. The draw job runs on the other
    core, so the RP2350's `hal_psram_*` calls now take a lock.
  - `vga_set_line_window()` (new, 2026-11-18): a window of lines and columns for the zoom
    (Ctrl+Caps Lock, 1:1 crop that follows the mouse). Lines outside it skip the decode and the
    sink; the 16-colour fast path decodes only from the window's first column (rounded down
    to 8) to its last, and the slow loop only the window's columns. Off by default, so nothing
    changes without the zoom.
  - `vga_pico_hi_idle()` (new): true in chain-4 mode 13h with map mode 1, no bank and no VBE,
    where the VGA reaches only VRAM's first 64 KB. `t386_run_until` then lends the other 96 KB
    to the pager after 1 s (`pm_vram_lend`), which doubles its frames to 192. FastDoom on the
    device: about 12.3k to 6k page faults every 2 s, paging from 29.5% to 16% of the time.
    (2026-11-14)
- **`tiny386_port.h`, RP2350 only:** `CLOCK_MONOTONIC` is defined as `CLOCK_REALTIME`. newlib on
  arm-none-eabi has neither the constant nor `clock_gettime`; `posix_rp2350.cpp` supplies a
  `clock_gettime` that counts from boot, and `usleep`.
