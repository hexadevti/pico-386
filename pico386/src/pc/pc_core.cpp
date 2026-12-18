// pc_core.cpp -- the 386 PC (tiny386) as a pico-386 core.
//
// The in-game menu holds the drives: A:, B: and the CD change while the PC runs, C: restarts it.
// Every change (and the keyboard mouse on/off) is written to the machine's .ini, so the machine
// starts with it next time too.
//
// "ROM" here is a machine .ini (see pc_profiles.cpp). The guest runs on the wall clock: tiny386's
// timers read get_uticks(), so each frame emulates until the next 1/60 s boundary, as fast as the
// CPU allows, and the sound for the real time that passed is mixed and queued. When the emulation
// is slower than a real 386 the guest simply sees a slower CPU; its clock stays right.
//
// Video is drawn on the other core (hal_job_start), only when the display has finished sending the
// last frame and the last drawing is done, so neither a slow panel nor the drawing stalls the guest
// (the PC core does its own frameskip). Drawing reads VGA memory while the guest writes it, which
// at worst tears a frame, as on upstream tiny386's ESP32 builds.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "pc_internal.h"
#include "pc_glue.h"
#include "pc_folder.h"
#include "../frontend/ui.h"
#include "../frontend/browser.h"
#include "../frontend/settings.h"
#include "../hal/hal.h"
#include "../../core.h"

extern const EmuCore kPC386;

namespace {

constexpr uint32_t kRate = AUDIO_OUT_RATE;   // the mixer's rate too (T386_AUDIO_RATE)
constexpr uint32_t kFrameUs = 16667;
// Sound is mixed and queued 128 samples at a time (the RP2350's DMA buffer). In 1024-sample
// pieces a 30 ms gap was one piece that took 9 ms of OPL synthesis before any of it was queued,
// and the queue ran dry meanwhile.
constexpr int kMixMax = 128;

uint16_t *s_fb;
bool s_running;
char s_error[200];
uint32_t s_nextUs, s_lastAudioUs, s_lastAudioWait;
bool s_menuShown;                              // the in-game menu was open: the panel needs a whole picture
void audioHook(int written);
uint32_t s_speedT0, s_speedI0;     // the guest-speed meter's last sample
uint32_t s_mixUs, s_lowQueueUs = ~0u, s_heartGapUs;   // the RP2350 heartbeat's (pc_audioStats)
uint32_t s_maxGapUs;               // the longest time between two audio writes since the last meter
uint32_t s_gapPeakUs;              // the recent longest gap, fading over about 2 s (pc_audio)
uint32_t s_underrunsShown;         // the output underrun count at the last meter
char s_speed[72];
#if defined(BOARD_PICOCALC_P4)
// The core's own counters (the HP core has the standard cycle and instret), read around
// t386_run_until: IPC says whether the emulator stalls on memory (low) or is bound by its own
// work (near 1), and host instructions per guest instruction is the interpreter's cost.
static inline uint32_t rdCycle() { uint32_t v; asm volatile("csrr %0, cycle" : "=r"(v)); return v; }
static inline uint32_t rdInstret() { uint32_t v; asm volatile("csrr %0, instret" : "=r"(v)); return v; }
uint64_t s_perfCycles, s_perfInstret, s_perfGuest;   // since the last meter
#endif
uint64_t s_audioFrac;             // sample-microseconds not yet turned into samples
int16_t s_stereo[kMixMax * 2], s_mono[kMixMax];
std::string s_ini;                 // the machine's .ini: drive changes are saved to it
std::string s_drive[DRIVE_COUNT];  // what each drive holds (relative paths, "" = empty)
std::string s_driveLabel[DRIVE_COUNT];
int s_mouseSaved;                  // the keyboard mouse mode the .ini has
uint32_t s_noteUntil;              // a note in the bottom strip until then (ms), 0 = none
int s_zoomSeen;                    // pckbd_zoom_count() the last zoom note was for
// A snapshot to save or start from once the menu has closed: on the RP2350 the menu's canvas
// holds VRAM's place until then.
std::string s_snapSave, s_snapReplace, s_snapLoad;   // the save's name, the snapshot it overwrites

const char *baseName(const std::string &p) {
  const size_t s = p.find_last_of('/');
  return s == std::string::npos ? p.c_str() : p.c_str() + s + 1;
}

bool pc_loadRom(const char *ini);
void stopMachine();

#if defined(PICO386_LOWMEM)
// No framebuffer: tiny386 draws one line at a time into this and hands it to pc_video.
uint16_t s_fbLine[T386_FB_W];
#endif

bool pc_init() {
#if defined(PICO386_LOWMEM)
  s_fb = s_fbLine;
#else
  if (!s_fb) s_fb = (uint16_t *)hal_alloc_big(T386_FB_W * T386_FB_H * 2);
#endif
  return s_fb != nullptr;
}

// The BIOS is built into the firmware (bios_rom.h). A bios.bin or vgabios.bin in the data folder's
// roms/ takes its place, so a rebuilt SeaBIOS needs no new firmware (LGPL-3, THIRD_PARTY.md).

bool pc_loadRom(const char *ini) {
  s_error[0] = 0;
  s_snapSave.clear();
  s_snapLoad.clear();
  // From a snapshot: its .ini (its drives) first, then its state into the new machine.
  const std::string snap = pcsnap_take_pending();
  if (!snap.empty() && !pcsnap_write_ini(snap, ini)) {
    snprintf(s_error, sizeof s_error, "Cannot read the snapshot");
    return false;
  }
  const long snapRam = snap.empty() ? 0 : pcsnap_ram(snap);
  if (snapRam > 0) t386_limit_mem(snapRam);
  const int r =t386_start(ini, hal_sd_root(), dataRel("roms").c_str(), s_fb);
  if (r != T386_OK) {
    const char *f = t386_error_file();
    const char *root = hal_sd_root();
    if (!strncmp(f, root, strlen(root))) f += strlen(root);
    switch (r) {
      case T386_ERR_INI:    snprintf(s_error, sizeof s_error, "Cannot read %s", f); break;
      case T386_ERR_FILE:   snprintf(s_error, sizeof s_error, "Missing %s", f); break;
      case T386_ERR_ZIP:    snprintf(s_error, sizeof s_error, "Cannot unpack %s", f); break;
      default:              snprintf(s_error, sizeof s_error, "Not enough memory for this machine"); break;
    }
    return false;
  }
  if (!snap.empty()) {
    // Less RAM than the snapshot had (the PSRAM has less room now): say so, not "another version".
    if (snapRam > 0 && t386_mem_bytes() != snapRam) {
      snprintf(s_error, sizeof s_error, "The snapshot needs %ld MB of RAM, only %ld MB fit", snapRam >> 20,
               t386_mem_bytes() >> 20);
      hal_log("snapshot: %s", s_error);
      t386_stop();
      return false;
    }
    if (const char *e = pcsnap_restore(snap)) {
      t386_stop();
      snprintf(s_error, sizeof s_error, "%s", e);
      return false;
    }
  }
  s_running = true;
  s_ini = ini;
  for (int d = 0; d < DRIVE_COUNT; d++) s_drive[d] = pcdisk_drive(s_ini, d);
  pckbd_reset();
  for (int b = 0; b < 2; b++) {
    const std::string k = pcini_get_in(s_ini, "pico", b ? "mouse_right" : "mouse_left");
    pckbd_set_mouse_button(b, k.empty() ? (b ? "rshift" : "alt") : k.c_str());
  }
  s_mouseSaved = atoi(pcini_get_in(s_ini, "pico", "mouse").c_str());
  pckbd_set_mouse_mode(s_mouseSaved);
  s_mouseSaved = pckbd_mouse_mode();
  s_zoomSeen = pckbd_zoom_count();
  {
    // shift_key replaced shift_arrows and ctrl_arrows (2026-11-08): ctrl_arrows = 1 becomes Ctrl
    std::string k = pcini_get_in(s_ini, "pico", "shift_key");
    if (k.empty() && atoi(pcini_get_in(s_ini, "pico", "ctrl_arrows").c_str())) k = "ctrl";
    pckbd_set_shift_key_name(k.c_str());
  }
  s_noteUntil = 0;
  pcvid_reset();
  hal_audio_start(kRate);
  t386_set_audio_hook(audioHook);
  s_nextUs = get_uticks();
  s_lastAudioUs = hal_micros();
  s_lastAudioWait = hal_audio_wait_us();
  s_audioFrac = 0;
  s_gapPeakUs = 0;
  s_speedT0 = hal_micros();
  s_speedI0 = 0;
  hal_log("tiny386: %s started, %u KB of heap", ini, (unsigned)(t386_heap_bytes() >> 10));
  return true;
}

void pc_reset() {
  pckbd_reset();
  t386_reset();
}

void pc_audio() {
  // Sound is made for the real time since the last call, minus the time the last write spent
  // blocked on a full output queue. Counting that wait would make the next write bigger, so it
  // blocks longer: once the queue filled, frames grew until the 100 ms cap (10 fps) and the PC
  // ran only in the gaps.
  const uint32_t now = hal_micros(), wait = hal_audio_wait_us();
  uint32_t elapsed = now - s_lastAudioUs;
  const uint32_t blocked = wait - s_lastAudioWait;
  elapsed = blocked < elapsed ? elapsed - blocked : 0;
  s_lastAudioUs = now;
  s_lastAudioWait = wait;
  if (elapsed > s_maxGapUs) s_maxGapUs = elapsed;
  if (elapsed > s_heartGapUs) s_heartGapUs = elapsed;
  if (elapsed > 100000) elapsed = 100000;      // after a pause: no burst of stale sound
  // Keep a cushion queued. Making exactly as much sound as the real time that passed keeps the
  // queue at whatever it started with, which is empty: then any frame a little late ran it dry,
  // and the speaker played a moment of silence (a tick). So a little more or less sound is made,
  // steering the queue after this write to 30 ms plus the longest recent gap between writes: the
  // queue must last until the next write, and on the RP2350 it must still hold two buffers then
  // (11.6 ms), since the DMA picks the buffer after the one it starts; the rest covers a gap
  // longer than the recent ones. A fixed 25 ms before the write was not enough on the
  // RP2350, where writes come 25-30 ms apart while guest RAM pages in, and the queue ran dry
  // there a few times a second. At the start or after a dry spell that is a few ms extra per
  // write, and almost nothing once it is there.
  // The peak fades over about 2 s of real time; this runs up to 300 times a second when a game
  // writes the Adlib often, so fading per call forgot a 25 ms gap in a quarter of a second.
  if (elapsed > s_gapPeakUs) s_gapPeakUs = elapsed;
  else s_gapPeakUs -= (uint32_t)((uint64_t)s_gapPeakUs * elapsed / 2000000);
  uint32_t target = 30000 + s_gapPeakUs;
  if (target > 62000) target = 62000;        // the RP2350's ring holds 70 ms
  const uint32_t queued = hal_audio_queued_us();
  if (queued < s_lowQueueUs) s_lowQueueUs = queued;
  const int32_t cushion = (int32_t)target - (int32_t)(queued + elapsed);
  int32_t us = (int32_t)elapsed + cushion / 4;
  if (us < 0) us = 0;
  s_audioFrac += (uint64_t)us * kRate;
  int n = (int)(s_audioFrac / 1000000);
  s_audioFrac -= (uint64_t)n * 1000000;
  while (n > 0) {
    const int k = n > kMixMax ? kMixMax : n;
    const uint32_t t0 = hal_micros();
    t386_mix(s_stereo, k);
    s_mixUs += hal_micros() - t0;
    for (int i = 0; i < k; i++) s_mono[i] = (int16_t)((s_stereo[2 * i] + s_stereo[2 * i + 1]) >> 1);
    hal_audio_write(s_mono, k);
    n -= k;
  }
}

// From inside t386_run_until: makes the sound so far once the guest has written the Adlib or the
// speaker (and 1 ms has passed), or every 8 ms. Mixed only at the frame's end, every note written
// during a frame started at its end; frames run 17-35 ms on the RP2350, so a 240 Hz music driver
// came out uneven, and a long frame let the output queue run dry (a click).
void audioHook(int written) {
  pckbd_mouse_poll();                          // the zoom's small mouse packets, one per read
  const uint32_t since = hal_micros() - s_lastAudioUs;
  if (since >= (written ? 1000u : 8000u)) pc_audio();
}

// The drawing job (core 0 on the P4).
void drawJob(void *) {
#if defined(PICO386_LOWMEM)
  pcvid_disk_leds_begin(hal_millis());
  pcvid_render(nullptr, s_fb, hal_millis());   // pushes itself, in bands, with the disk letters
  pcvid_disk_leds_end();
  return;
#endif
  if (!hal_video_ready()) return;
  uint16_t *back = hal_video_back();
  // Only the rows it drew are pushed (never the bottom 10, which hold the FPS meter).
#if defined(EMU_WEB)
  // The browser shows the PC at its own resolution (pcvid_native). The 320x320 render still runs,
  // for its refresh of s_fb and for the snapshots' thumbnails (hal_video_front).
  const uint32_t now = hal_millis();
  if (pcvid_render(back, s_fb, now)) {
    int y, h;
    pcvid_span(&y, &h);
    hal_video_submit(y, h);
  }
  pcvid_native(s_fb, now);
  return;
#endif
  pcvid_disk_leds_begin(hal_millis());
  if (pcvid_render(back, s_fb, hal_millis())) {
    int y, h;
    pcvid_span(&y, &h);
    pcvid_disk_leds_overlay(back);          // in the frame itself, so the push never covers it
    hal_video_submit(y, h);
  }
  pcvid_disk_leds_end();
}

// A line of text in the bottom strip, under the picture (where the FPS meter goes), for 2 s;
// null clears the strip.
void showNote(const char *text) {
  const int y = PANEL_H - 10;
  ui::fill(0, y, PANEL_W, 10, 0);
  if (text) ui::text(PANEL_W / 2, y + 5, text, ui::kAccent, 1, ui::MC);
  hal_panel_push(0, y, PANEL_W, 10, ui::canvas() + y * PANEL_W, PANEL_W);
  s_noteUntil = text ? (hal_millis() + 2000) | 1 : 0;
#if defined(EMU_WEB)
  hal_web_status(0, text);
#endif
}

void pc_runFrame(bool draw) {
  if (!s_running) return;
#if defined(EMU_WEB)
  hal_web_ui_pc();                             // back from a menu: the page shows the PC again
#endif
  if (!s_snapSave.empty()) {
    hal_job_wait();
    showNote("Saving snapshot...");
    const char *e = pcsnap_save(s_ini, s_snapSave, s_snapReplace);
    showNote(e ? e : ("Saved: " + s_snapSave).c_str());
    s_snapSave.clear();
    s_snapReplace.clear();
  }
  if (!s_snapLoad.empty()) {
    const std::string snap = s_snapLoad, ini = s_ini;
    ui::message("Snapshot", "Restarting from it");
    pckbd_reset();
    stopMachine();
    s_running = false;
    pcsnap_set_pending(snap);
    if (!pc_loadRom(ini.c_str())) {
      ui::message("Error", s_error, 3000);
      if (!pc_loadRom(ini.c_str())) ui::message("Error", s_error, 3000);   // a plain start instead
      hal_panel_fill(0, 0, PANEL_W, PANEL_H, 0);
    }
    return;
  }
  uint32_t now = get_uticks();
  // Far behind the last deadline: the machine was stopped (the menu, the file browser). That
  // time is taken out of the guest's clock. Otherwise the PIT fires every missed tick back to
  // back, and Windows' DOS extender crashes or hangs on that burst (Win 3.1 setup, disk 3).
  if ((int32_t)(now - s_nextUs) > 100000) {
    t386_clock_skip(now - s_nextUs);
    now = s_nextUs;
  }
  // The menu drew over the panel: a whole picture again. Only then: a frame can also be late from
  // slow work (SD writes, page faults on the RP2350), and there the reset blanked the panel before
  // the redraw, so an install flickered (a user's report on a Pico 2 W, 2026-12-18).
  if (s_menuShown) {
    s_menuShown = false;
    hal_job_wait();
    pcvid_reset();
  }
  s_nextUs += kFrameUs;
  if ((int32_t)(s_nextUs - now) > 2 * (int32_t)kFrameUs) s_nextUs = now + kFrameUs;   // ahead

  pckbd_tick(hal_millis());
  if (pckbd_mouse_mode() != s_mouseSaved) {    // both Shifts, Ctrl-Tab or the menu: kept for the next start
    s_mouseSaved = pckbd_mouse_mode();
    pcini_set_in(s_ini, "pico", "mouse", std::to_string(s_mouseSaved));
    std::string note = std::string("Arrows: ") + (s_mouseSaved == MOUSE_ARROWS ? "keys" : s_mouseSaved == MOUSE_ON ? "mouse" : "keys + mouse");
    if (s_mouseSaved != MOUSE_ARROWS)
      note += std::string("   buttons: ") + pckbd_mouse_button_label(0) + " / " + pckbd_mouse_button_label(1);
    showNote(note.c_str());
  }
  if (pckbd_zoom_count() != s_zoomSeen) {      // Ctrl+Caps Lock
    s_zoomSeen = pckbd_zoom_count();
    VGAPicoInfo in;
    t386_info(&in);
    const bool big = in.mode == 2 && (in.gfx_w > SCREEN_W || in.gfx_h > SCREEN_H - 10);
    showNote(!pckbd_zoom() ? "Zoom off" : big ? "Zoom 1:1 (Ctrl+Caps Lock: off)"
                                              : "Zoom on: for pictures over 320x310");
  }
  if (s_noteUntil && (int32_t)(hal_millis() - s_noteUntil) >= 0) {
    s_noteUntil = 0;
    if (!g_settings.showFps) showNote(nullptr);              // the FPS meter repaints its own
  }
  // TEMP (RP2350 bring-up): the board resets during the first frames, so trace them.
  static int s_trace = 4;
  if (s_trace) hal_log("frame: run until %lu", (unsigned long)s_nextUs);
#if defined(BOARD_PICOCALC_P4)
  const uint32_t pc0 = rdCycle(), pi0 = rdInstret(), pg0 = t386_instructions();
#endif
  t386_run_until(s_nextUs);
#if defined(BOARD_PICOCALC_P4)
  s_perfCycles += rdCycle() - pc0;
  s_perfInstret += rdInstret() - pi0;
  s_perfGuest += t386_instructions() - pg0;
#endif
  if (s_trace) hal_log("frame: ran, %lu instr; audio", (unsigned long)t386_instructions());
  pc_audio();
  if (s_trace) hal_log("frame: draw");

  if (draw && hal_video_ready()) hal_job_start(drawJob, nullptr);   // false: still drawing the last one
  if (s_trace) { hal_log("frame: done"); s_trace--; }
}

// Millions of guest instructions per second since the last call (it reads low while the guest
// idles in HLT, so measure with something busy running), then the sound diagnostics: "g" output
// buffers that ran dry since the last meter, "s" mixes the Sound Blaster had no data for (since
// power-on), and the longest time between two sound writes since the last meter (over 70 ms = a gap).
// For the RP2350 heartbeat: time spent making sound, the audio queue's low point and the longest
// time between two sound writes, since the last call.
void audioStats(uint32_t *mixUs, uint32_t *lowQueueUs, uint32_t *gapUs) {
  *mixUs = s_mixUs; *lowQueueUs = s_lowQueueUs == ~0u ? 0 : s_lowQueueUs; *gapUs = s_heartGapUs;
  s_mixUs = 0; s_lowQueueUs = ~0u; s_heartGapUs = 0;
}

const char *pc_fpsText() {
  const uint32_t now = hal_micros(), ins = t386_instructions();
  const uint32_t us = now - s_speedT0;
  if (us) {
    const uint32_t tenths = (uint32_t)((uint64_t)(ins - s_speedI0) * 10 / us);
    snprintf(s_speed, sizeof s_speed, "%u.%u MIPS g%u s%u %ums", (unsigned)(tenths / 10),
             (unsigned)(tenths % 10), (unsigned)(hal_audio_underruns() - s_underrunsShown), (unsigned)t386_sb_starved(),
             (unsigned)(s_maxGapUs / 1000));
    s_maxGapUs = 0;
    s_underrunsShown = hal_audio_underruns();
#if defined(BOARD_PICOCALC_P4)
    // "ipc0.42 190i 450c": host instructions per host cycle while emulating, then host
    // instructions and cycles per guest instruction
    if (s_perfCycles && s_perfGuest) {
      const size_t l = strlen(s_speed);
      snprintf(s_speed + l, sizeof s_speed - l, " ipc0.%02u %ui %uc",
               (unsigned)(s_perfInstret * 100 / s_perfCycles > 99 ? 99 : s_perfInstret * 100 / s_perfCycles),
               (unsigned)(s_perfInstret / s_perfGuest), (unsigned)(s_perfCycles / s_perfGuest));
    }
    s_perfCycles = s_perfInstret = s_perfGuest = 0;
#endif
  }
  s_speedT0 = now;
  s_speedI0 = ins;
  return s_speed;
}

void pc_setInput(int, uint32_t) {}

uint32_t pc_frameRate() { return 60; }

// Powers the PC off. Folder disks and floppies get the guest's changes now, which can take a while.
void stopMachine() {
  hal_job_wait();
  if (pfolder_dirty()) ui::message("Saving", "Writing changes to the SD folders");
  t386_stop();
}

void pc_shutdown() {
  hal_job_wait();                              // the drawing job reads the machine and s_fb
  if (s_running) {
    pckbd_reset();
    stopMachine();                             // closes the disk images: guest writes reach the card
    s_running = false;
  }
#if !defined(PICO386_LOWMEM)
  hal_free(s_fb);
#endif
  s_fb = nullptr;
}

void pc_keyEvent(uint8_t code, uint8_t state) { pckbd_event(code, state); }

// The in-game rows, right below Resume (the user asked, 2026-11-15): the snapshots, Disks (a
// submenu with the drives), then the keyboard mouse, its two button keys, the key that is Shift
// for the arrows, and Ctrl+Alt+Del.
enum { ROW_SNAP_LOAD, ROW_SNAP_SAVE, ROW_DISKS, ROW_MOUSE, ROW_LEFT, ROW_RIGHT, ROW_SHIFT_KEY, ROW_CAD,
       ROW_COUNT };

int pc_menuItems(CoreMenuItem *out, int max) {
  s_menuShown = true;                          // the menu is on the panel: redraw after it
  if (max < ROW_COUNT) return 0;
  out[ROW_SNAP_LOAD] = { "Load snapshot", nullptr, false, ui::ICON_LOAD };
  out[ROW_SNAP_SAVE] = { "Save snapshot", nullptr, false, ui::ICON_SAVE };
  out[ROW_DISKS] = { "Disks", nullptr, false, ui::ICON_FOLDER };
  out[ROW_MOUSE] = { "Arrows (both Shifts)", pckbd_mouse_mode_name(pckbd_mouse_mode()), true };
  out[ROW_LEFT] = { "Mouse left button", pckbd_mouse_button_label(0), true };
  out[ROW_RIGHT] = { "Mouse right button", pckbd_mouse_button_label(1), true };
  out[ROW_SHIFT_KEY] = { "Shift for arrows", pckbd_shift_key_label(), true };
  out[ROW_CAD] = { "Ctrl+Alt+Del", nullptr, false };
  return ROW_COUNT;
}

bool changeDrive(int d);

// The Disks submenu: A:, B:, C:, D: and the CD. True when a drive changed (the menu then closes,
// as it did when the drives were rows of their own); Esc goes back to the in-game menu.
bool disksMenu() {
  int sel = 0;
  for (;;) {
    ui::Item items[DRIVE_COUNT];
    for (int d = 0; d < DRIVE_COUNT; d++) {
      s_driveLabel[d] = pcdisk_drive_label(s_drive[d]);
      items[d] = { pcdisk_drive_name(d), s_driveLabel[d].c_str(),
                   d == DRIVE_C ? ui::ICON_SAVE : d == DRIVE_D ? ui::ICON_FOLDER : ui::ICON_LOAD };
    }
    ui::Screen scr;
    scr.title = "Disks";
    scr.subtitle = "C: and D: restart the PC";
    scr.hints = "Enter|Change;Esc|Back";
    const uint8_t k = ui::list(scr, items, DRIVE_COUNT, &sel);
    if (k == KEY_ESC) return false;
    if (k != KEY_ENTER) continue;
    if (changeDrive(sel)) return true;
    ui::setBackdrop(hal_video_front());        // the file browser drew over it
  }
}

// A, B and the CD change at once. C: and D: cannot change under a running DOS, so the PC restarts.
bool changeDrive(int d) {
  std::string path;
  const bool hard = d == DRIVE_C || d == DRIVE_D;
  const int r = pcdisk_choose(d, s_drive[d], hard ? "The PC restarts" : nullptr, path);
  if (!r) return false;
  const std::string rel = r == 1 ? pcdisk_rel(path) : std::string();
  const std::string full = r == 1 ? path : std::string();
  if (hard) {
    if (!pcdisk_set_drive(s_ini, d, full)) {
      ui::message("Error", "Cannot write the .ini", 1500);
      return false;
    }
    const std::string letter = pcdisk_drive_letter(d);
    ui::message("Restarting", (rel.empty() ? "without " + letter : letter + " = " + pcdisk_drive_label(rel)).c_str());
    pckbd_reset();
    stopMachine();
    s_running = false;
    const std::string ini = s_ini;
    if (!pc_loadRom(ini.c_str())) ui::message("Error", s_error, 3000);
    return true;
  }
  if (d == DRIVE_CD) {
    t386_change_cd(pcdisk_cd_ide(s_ini), full.c_str());
  } else {
    // a folder floppy taken out is written back to its folder first
    if (t386_floppy_dirty(d))
      ui::message(("Saving " + std::string(pcdisk_drive_letter(d))).c_str(), "Writing changes to the SD folder");
    const int err = t386_swap_floppy(d, r == 1 ? full.c_str() : nullptr);
    if (err != 0) {
      s_drive[d].clear();
      pcdisk_set_drive(s_ini, d, "");
      ui::message(pcdisk_drive_letter(d),
                  err == T386_FD_TOO_BIG ? "Too big for a floppy (use D:)" :
                  err == T386_FD_IN_USE ? "Already in another drive" :
                  err == T386_FD_UNPACK ? "Cannot unpack this zip" :
                  err == T386_FD_MISSING ? "File not found" : "Not a floppy image size", 1800);
      return false;
    }
  }
  s_drive[d] = rel;
  pcdisk_set_drive(s_ini, d, full);
  ui::message(pcdisk_drive_letter(d), rel.empty() ? "Empty" : baseName(rel), 700);
  return true;
}

bool pc_menuAction(int i, uint8_t key) {
  if (i == ROW_DISKS) return key == KEY_ENTER && disksMenu();
  const int dir = key == KEY_LEFT ? -1 : 1;
  switch (i) {
    case ROW_SNAP_SAVE: {
      if (key != KEY_ENTER) return false;
      if (pfolder_dirty()) {
        ui::message("Save snapshot", "D: or a folder floppy has unsaved changes: restart first", 2200);
        return false;
      }
      std::string name, replace;
      if (!pcsnap_pick_save(s_ini, replace, name)) return false;
      s_snapSave = name;                       // saved once the menu has closed (pc_runFrame)
      s_snapReplace = replace;
      return true;
    }
    case ROW_SNAP_LOAD: {
      if (key != KEY_ENTER) return false;
      std::string snap;
      if (!pcsnap_pick(s_ini, "Load snapshot", snap)) return false;
      s_snapLoad = snap;
      return true;
    }
    case ROW_MOUSE: {
      const int mode = pckbd_mouse_mode();
      pckbd_set_mouse_mode((mode + (dir < 0 ? 2 : 1)) % 3);
      return false;
    }
    case ROW_LEFT:
    case ROW_RIGHT: {
      const int b = i - ROW_LEFT;
      pckbd_next_mouse_button(b, dir);
      pcini_set_in(s_ini, "pico", b ? "mouse_right" : "mouse_left", pckbd_mouse_button(b));
      return false;
    }
    case ROW_SHIFT_KEY: {
      // Waits for the key that will be Shift. Esc turns it off; keys that cannot be one (arrows,
      // PgUp/PgDn, Caps Lock) are ignored. Read straight from the keyboard, so PgUp does not
      // reboot to the loader as ui::waitKey's would.
      ui::message("Shift for arrows", "Press the key to use as Shift (Esc: off)");
      uint8_t k = 0;
      for (;;) {
        KeyEvent ev;
        if (!hal_key_poll(&ev)) { hal_delay(10); continue; }
        if (ev.state != KEYSTATE_PRESSED) continue;
        if (ev.code == KEY_ESC || pckbd_shift_key_ok(ev.code)) { k = ev.code; break; }
      }
      pckbd_set_shift_key(k == KEY_ESC ? 0 : k);
      pcini_set_in(s_ini, "pico", "shift_key", pckbd_shift_key_name());
      for (const char *old : { "shift_arrows", "ctrl_arrows" })   // the options it replaced
        if (!pcini_get_in(s_ini, "pico", old).empty()) pcini_set_in(s_ini, "pico", old, "");
      ui::message("Shift for arrows", pckbd_shift_key_label(), 700);
      return false;
    }
    case ROW_CAD:
      if (key != KEY_ENTER) return false;
      pckbd_ctrl_alt_del();
      return true;
  }
  return false;
}

const char *pc_lastError() { return s_error[0] ? s_error : "Cannot start this machine"; }

} // namespace

// The desktop's bigshot (hal_sdl.cpp) saves the guest's 800x600 picture from here.
uint16_t *pccore_fb() { return s_fb; }

const EmuCore kPC386 = {
  "386 PC", "pc", ".img.ima.iso.vhd",
  pc_init, pc_loadRom, pc_reset, pc_runFrame, pc_setInput, pc_frameRate,
  nullptr, nullptr, pc_shutdown,
  pc_keyEvent, pc_menuItems, pc_menuAction, pc_lastError, true, pc_fpsText,
};

void pc_audioStats(uint32_t *mixUs, uint32_t *lowQueueUs, uint32_t *gapUs) {   // diag_rp2350.cpp
  audioStats(mixUs, lowQueueUs, gapUs);
}
