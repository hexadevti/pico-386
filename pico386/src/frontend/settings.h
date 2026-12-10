// settings.h -- user settings, kept as "key=value" lines in <sd>/pico-386/pico386.cfg.
#pragma once

#include <stdint.h>
#include <string>

// The kinds of disk choice (pc_disks.cpp), each of which remembers its own folder.
enum { PICK_FLOPPY, PICK_HDD, PICK_CD, PICK_ZIP, PICK_FOLDER, PICK_COUNT };

struct Settings {
  int volume = 7;            // 0..10
  int frameskip = 0;         // 0 = auto, N = draw 1 frame in N+1
  bool showFps = false;
  bool diskLeds = false;     // the drives' letters top right, red while the guest uses them
  int fontSize = 0;          // 80x25 text: 0 = 4x12 cells (fills the panel), 1 = 4x8
  std::string lastDir;       // where the ROM browser was last
  // Settings > Root path: the folder of the startups, disks, snapshots and unpacked zips, relative
  // to the card root ("" = the root). pico386.cfg itself always stays in /pico-386, the app's own
  // folder, where PicoMultiLoader keeps the firmware.
  std::string dataDir = "pico-386";
  std::string startup;       // the .ini of the startup last chosen ("pc.ini"), for the home menu's cursor
  // What a new startup's [pico] section gets (Settings > New startups; pc_profiles' machineIni)
  int newMouse = 0;                    // MOUSE_ARROWS, MOUSE_ON, MOUSE_BOTH
  std::string newMouseLeft = "alt";    // kButtonKeys' .ini names
  std::string newMouseRight = "rshift";
  std::string newShiftKey = "f5";      // "Shift for arrows", a key's .ini name; "" = off
  std::string pickDir[PICK_COUNT];     // where each kind of disk was last chosen, relative to the card root ("/" is the root)
  // the network (netmenu.cpp, pc_net.cpp)
  bool netOn = false;        // the PC gets an NE2000 (I/O 300h, IRQ 9)
  std::string wifiSsid;      // "" = esp32loader's network
  std::string wifiPass;
  int proxy = 1;             // NET_PROXY_*
  int proxySpeed = 0;        // Protoweb's simulated line, kProtowebSpeeds
  std::string proxyCustom;   // "host:port"
};

enum { NET_PROXY_OFF, NET_PROXY_PROTOWEB, NET_PROXY_PROTOWEB2, NET_PROXY_CUSTOM, NET_PROXY_COUNT };

extern const char *const kPickKeys[PICK_COUNT];

extern Settings g_settings;

void settingsLoad();
void settingsSave();

// <sd root>/<rel>, and a mkdir -p for it (the path's own last component included).
std::string sdPath(const char *rel);
bool makeDirs(const std::string &path);
bool isDir(const std::string &path);
// The data folder (Settings > Root path): dataRel is relative to the card root, as the .ini files
// keep paths; dataPath is the full path. An empty rel is the folder itself.
std::string dataRel(const std::string &rel);
std::string dataPath(const std::string &rel);
