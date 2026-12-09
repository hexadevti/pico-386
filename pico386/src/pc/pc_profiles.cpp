// pc_profiles.cpp -- the startups and the home menu that starts them.
//
// A startup is the one PC (see machineIni) with a set of drives: a tiny386 .ini in /pico-386 whose
// [pico] name the home menu shows. pc.ini is the first, written with the defaults below the first
// time it is needed ("PC" until renamed); "Create new startup" adds startN.ini files. Any other
// .ini in the folder (test machines) has no name and is not listed. Choosing a startup opens its
// drives screen (pc_disks.cpp), which edits that .ini, as does everything else chosen for it (the
// keyboard mouse, the boot order), so it starts the same next time.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <dirent.h>
#include <string>
#include <vector>
#include <algorithm>
#include "pc_internal.h"
#include "pc_glue.h"
#include "../frontend/ui.h"
#include "../frontend/browser.h"
#include "../frontend/settings.h"
#include "../hal/hal.h"
#include "../../core.h"
#include "../version.h"

extern const EmuCore kPC386;

namespace {

bool exists(const std::string &p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0;
}

bool writeText(const std::string &path, const char *text) {
  makeDirs(sdPath("pico-386"));
  FILE *f = fopen(path.c_str(), "w");
  if (!f) {
    hal_log("cannot write %s", path.c_str());
    return false;
  }
  fputs(text, f);
  fclose(f);
  return true;
}

// The C: a new pc.ini starts with: the first of these on the card (the last two are the old DOS
// and Windows machines' disks), else none.
std::string defaultHardDisk() {
  for (const char *n : { "pico-386/c.img", "pico-386/dos.img", "pico-386/win.img" })
    if (exists(sdPath(n))) return n;
  return "";
}

// The one machine: a 386 with an FPU (gen = 4 only changes what CPUID reports) and as much RAM
// as tiny386 takes (t386_start lowers it to what PSRAM has room for). 1 MB of VGA memory covers every mode the 800x600 framebuffer shows.
std::string machineIni(const std::string &drives, const char *header) {
  return std::string(header) +
      "[pc]\n"
      "; t386_start lowers it when PSRAM has no room\n"
      "mem_size = " + std::to_string(T386_MEM_MAX_MB) + "M\n"
      "vga_mem_size = 1M\n" + drives +
      "fill_cmos = 1\n"
      "\n"
      "[cpu]\n"
      "gen = 4\n"
      "fpu = 1\n"
      "\n"
      "[pico]\n"
      "; the keyboard mouse (both Shifts or Ctrl+Tab): 0 arrows, 1 mouse, 2 both; saved when it changes\n"
      "mouse = 0\n"
      "; its button keys: alt rshift lshift ctrl space enter tab bs z x none (the in-game menu)\n"
      "mouse_left = alt\n"
      "mouse_right = rshift\n"
      "; the name the home menu shows (Rename on the drives screen)\n"
      ";name = PC\n"
      "; cd: boot from the CD before C: (Boot from, on the drives screen)\n"
      ";boot = cd\n";
}

std::string pcIni() {
  const std::string p = sdPath("pico-386/pc.ini");
  if (!exists(p)) {
    hal_log("writing the default %s", p.c_str());
    const std::string c = defaultHardDisk();
    const std::string drives = (c.empty() ? std::string(";hda = pico-386/c.img\n") : "hda = " + c + "\n") +
        ";fda = pico-386/boot.img\n"
        ";cdc = pico-386/cd.iso\n";
    writeText(p, machineIni(drives, "; pico-386 PC. tiny386's .ini keys; paths are relative to the SD card root.\n").c_str());
  }
  return p;
}

constexpr size_t kNameMax = 28;          // characters in a startup's name

// What the home menu calls a startup: [pico] name, "PC" for a pc.ini that has none.
std::string startupName(const std::string &ini) {
  const std::string n = pcini_get_in(ini, "pico", "name");
  return n.empty() ? "PC" : n;
}

struct Startup {
  std::string ini, file, name;           // full path, the file name ("pc.ini"), what is shown
};

// pc.ini first, then every named .ini in /pico-386 by name.
std::vector<Startup> listStartups() {
  std::vector<Startup> v;
  const std::string pc = pcIni();
  v.push_back({ pc, "pc.ini", startupName(pc) });
  const std::string dir = sdPath("pico-386");
  std::vector<Startup> more;
  if (DIR *d = opendir(dir.c_str())) {
    while (dirent *e = readdir(d)) {
      const std::string f = e->d_name;
      if (f.size() < 5 || strcasecmp(f.c_str() + f.size() - 4, ".ini") || !strcasecmp(f.c_str(), "pc.ini")) continue;
      const std::string ini = dir + "/" + f;
      const std::string name = pcini_get_in(ini, "pico", "name");
      if (!name.empty()) more.push_back({ ini, f, name });
    }
    closedir(d);
  }
  std::sort(more.begin(), more.end(),
            [](const Startup &a, const Startup &b) { return strcasecmp(a.name.c_str(), b.name.c_str()) < 0; });
  v.insert(v.end(), more.begin(), more.end());
  return v;
}

// Asks for a name: true with it in name, false on Esc.
bool askName(const char *title, std::string &name) {
  char buf[kNameMax + 1];
  snprintf(buf, sizeof buf, "%s", name.c_str());
  if (!ui::editText(title, "Its name on the home menu", buf, sizeof buf)) return false;
  name = buf;
  return true;
}

// "Create new startup": asks the name and writes the first free /pico-386/startN.ini, with the
// default C: and the rest empty. Returns its path, or "" (Esc, or the card cannot be written).
std::string createStartup() {
  std::string name = "New startup";
  if (!askName("Create new startup", name)) return "";
  std::string ini;
  for (int i = 1; i < 1000; i++) {
    ini = sdPath(("pico-386/start" + std::to_string(i) + ".ini").c_str());
    if (!exists(ini)) break;
  }
  const std::string c = defaultHardDisk();
  const std::string drives = (c.empty() ? std::string(";hda = pico-386/c.img\n") : "hda = " + c + "\n") +
      ";fda = pico-386/boot.img\n"
      ";cdc = pico-386/cd.iso\n";
  if (!writeText(ini, machineIni(drives, "; a pico-386 startup. tiny386's .ini keys; paths are relative to the SD card root.\n").c_str()) ||
      !pcini_set_in(ini, "pico", "name", name)) {
    ui::message("Error", "Cannot write the startup (card full?)", 2000);
    return "";
  }
  return ini;
}

std::string s_title;

} // namespace

const char *pcprof_title() { return s_title.c_str(); }

// The second line of a machine row: what its drives hold.
static std::string drivesLine(const std::string &ini) {
  std::string line;
  for (int d : { DRIVE_C, DRIVE_D, DRIVE_A, DRIVE_B, DRIVE_CD }) {
    const std::string rel = pcdisk_drive(ini, d);
    if (rel.empty() && d != DRIVE_C) continue;
    if (!line.empty()) line += "  ";
    line += std::string(pcdisk_drive_letter(d)) + " " + pcdisk_drive_label(rel);
  }
  return line;
}

// A startup's drives screen, then Start, Rename or Delete. true = start it.
static bool openStartup(const Startup &st, std::string &iniOut) {
  const bool isPc = st.file == "pc.ini";
  std::string name = st.name;
  for (;;) {
    switch (pcdisk_machine_menu(st.ini, name.c_str(), !isPc)) {
      case MACHINE_START:
      case MACHINE_SNAPSHOT:              // pc_loadRom restores the snapshot set pending
        s_title = name;
        iniOut = st.ini;
        return true;
      case MACHINE_RENAME:
        if (askName("Rename", name) && !pcini_set_in(st.ini, "pico", "name", name))
          ui::message("Error", "Cannot write the .ini", 1500);
        name = startupName(st.ini);
        continue;
      case MACHINE_DELETE:
        if (remove(st.ini.c_str()) != 0) ui::message("Error", "Cannot delete the .ini", 1500);
        return false;
      default:
        return false;
    }
  }
}

// The About screen: the version and everyone whose work is in the firmware or on the card
// (README's and THIRD_PARTY.md's tables). A selected row's long text scrolls by itself.
static void aboutMenu() {
  static const ui::Item kRows[] = {
    { "Pico-386 v" PICO386_VERSION_STR, nullptr, ui::ICON_PLAY,
      "By Hexadev (github.com/hexadevti), GPL-2.0-or-later" },
    { "tiny386", nullptr, ui::ICON_CHART,
      "The 386 PC emulator, by Chunhui He (github.com/hchunhui/tiny386), BSD-3-Clause" },
    { "QEMU device models", nullptr, ui::ICON_CHART,
      "VGA, IDE, PIC, PIT, i8042, NE2000 by Fabrice Bellard; SB16, DMA, Adlib by Vassili Karpov; speaker by Joachim Henke (MIT)" },
    { "OPL2 (fmopl)", nullptr, ui::ICON_VOLUME,
      "By Tatsuyuki Satoh (MAME), via DOSBox, QEMU and tiny386, LGPL-2.1-or-later" },
    { "inih", nullptr, ui::ICON_GEAR, "The .ini parser, by Ben Hoyt, BSD-3-Clause" },
    { "UI fonts", nullptr, ui::ICON_GEAR, "X11 misc-fixed 6x10 and 7x13, via FabGL and emu8, public domain" },
    { "SeaBIOS and SeaVGABIOS", nullptr, ui::ICON_LOAD,
      "The BIOS on the SD card (from the tiny386 release), LGPL-3.0" },
    { "FreeDOS 1.3 and UDVD2.SYS", nullptr, ui::ICON_LOAD,
      "The free DOS and CD driver on the SD card (freedos.org), GPL" },
#if defined(BOARD_PICOCALC_P4)
    { "Arduino-ESP32 and ESP-IDF", nullptr, ui::ICON_GEAR, "By Espressif Systems, Apache-2.0 / LGPL" },
#elif !defined(BOARD_DESKTOP) && !defined(EMU_WEB)
    { "arduino-pico", nullptr, ui::ICON_GEAR, "The RP2350 core, by Earle F. Philhower III, LGPL-2.1" },
#endif
#if defined(EMU_WEB)
    { "Emscripten", nullptr, ui::ICON_GEAR, "The web build's compiler, MIT / UIUC" },
#elif defined(BOARD_DESKTOP)
    { "SDL2", nullptr, ui::ICON_GEAR, "The desktop window, sound and keys, zlib license" },
#endif
    { "Frontend", nullptr, ui::ICON_PAD, "Menus and HAL from pico-amiga, emu16 and emu8, by Hexadev" },
    { "PicoMultiLoader", nullptr, ui::ICON_EXIT, "The loader that starts Pico-386 on the PicoCalc" },
    { "ClockworkPi PicoCalc", nullptr, ui::ICON_PAD, "The handheld this was made for" },
  };
  const int n = (int)(sizeof kRows / sizeof kRows[0]);
  int sel = 0;
  ui::Screen scr;
  scr.title = "About";
  scr.subtitle = "Pico-386 v" PICO386_VERSION_STR " and credits";
  scr.hints = "Up/Dn|Move;Esc|Back";
  for (;;) {
    const uint8_t k = ui::list(scr, kRows, n, &sel);
    if (k == KEY_ESC || k == KEY_BACKSPACE) return;
  }
}

bool pcprof_home(std::string &iniOut) {
  int sel = -1;
  for (;;) {
    const std::vector<Startup> startups = listStartups();
    const int ns = (int)startups.size();
#if defined(EMU_WEB)
    const int top = 1;                    // the browser's Files row comes first: disks arrive there
#else
    const int top = 0;
#endif
    const int rowNew = top + ns, rowCreate = rowNew + 1, rowSettings = rowNew + 2, rowAbout = rowNew + 3,
              rowExit = rowNew + 4, rows = rowNew + 5;
    if (sel < 0) {                        // the startup last chosen
      sel = top;
      for (int i = 0; i < ns; i++)
        if (startups[i].file == g_settings.startup) sel = top + i;
    }
    if (sel >= rows) sel = rows - 1;
    std::vector<std::string> drives(ns);
    std::vector<ui::Item> items(rows);
    for (int i = 0; i < ns; i++) {
      drives[i] = drivesLine(startups[i].ini);
      items[top + i] = { startups[i].name.c_str(), nullptr, ui::ICON_PLAY, drives[i].c_str() };
    }
#if defined(EMU_WEB)
    items[0] = { "Files", nullptr, ui::ICON_FOLDER, "Upload, receive from a PC, download, delete" };
#endif
    items[rowNew] = { "Create new startup", nullptr, ui::ICON_FOLDER, "A named set of drives (C:, a CD, a zip...)" };
    items[rowCreate] = { "Create a hard disk", nullptr, ui::ICON_SAVE, "A new, formatted C: drive (32-504 MB)" };
    items[rowSettings] = { "Settings", nullptr, ui::ICON_GEAR, "Volume, FPS meter" };
    items[rowAbout] = { "About", nullptr, ui::ICON_CHART, "Version and credits" };
#if defined(EMU_WEB)
    items[rowExit] = { "Restart", nullptr, ui::ICON_EXIT, "Save the files and reload the page" };
#elif defined(BOARD_DESKTOP)
    items[rowExit] = { "Quit", nullptr, ui::ICON_EXIT, "Close the window" };
#else
    items[rowExit] = { "Exit to loader", nullptr, ui::ICON_EXIT, "Back to the esp32loader menu" };
#endif
    ui::Screen scr;
    scr.title = "Pico-386";
    scr.subtitle = "386 PC + VGA";
    scr.hints = "Up/Dn|Move;Enter|Select";
    scr.logo = true;
    const uint8_t k = ui::list(scr, items.data(), rows, &sel);
    if (k != KEY_ENTER) continue;
#if defined(EMU_WEB)
    if (sel == 0) { hal_web_files(); continue; }
#endif
    if (sel >= top && sel < top + ns) {
      const Startup &st = startups[sel - top];
      g_settings.startup = st.file;
      settingsSave();
      if (openStartup(st, iniOut)) return true;
      sel = -1;                           // renamed (re-sorted) or deleted: find it again
      continue;
    }
    if (sel == rowNew) {
      const std::string ini = createStartup();
      if (ini.empty()) continue;
      g_settings.startup = ini.substr(ini.rfind('/') + 1);
      settingsSave();
      sel = -1;                           // its row, wherever the sort put it
      if (openStartup({ ini, g_settings.startup, startupName(ini) }, iniOut)) return true;
      continue;
    }
    if (sel == rowCreate) { pcdisk_create_menu(); continue; }
    if (sel == rowSettings) { pcprof_settings_menu(); continue; }
    if (sel == rowAbout) { aboutMenu(); continue; }
    if (sel == rowExit) {
      hal_reboot_to_loader();
      return false;
    }
  }
}
