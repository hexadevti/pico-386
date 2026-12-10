// settings.cpp -- see settings.h.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "settings.h"
#include "../hal/hal.h"

Settings g_settings;
const char *const kPickKeys[PICK_COUNT] = { "dir_floppy", "dir_hdd", "dir_cd", "dir_zip", "dir_folder" };

std::string sdPath(const char *rel) {
  std::string p = hal_sd_root();
  if (rel && *rel) {
    if (rel[0] != '/') p += '/';
    p += rel;
  }
  return p;
}

std::string dataRel(const std::string &rel) {
  if (g_settings.dataDir.empty()) return rel;
  return rel.empty() ? g_settings.dataDir : g_settings.dataDir + "/" + rel;
}

std::string dataPath(const std::string &rel) { return sdPath(dataRel(rel).c_str()); }

bool isDir(const std::string &path) {
  struct stat st;
  return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

static bool mkOne(const std::string &p) {
#if defined(_WIN32)
  return mkdir(p.c_str()) == 0 || isDir(p);
#else
  return mkdir(p.c_str(), 0777) == 0 || isDir(p);
#endif
}

bool makeDirs(const std::string &path) {
  for (size_t i = 1; i < path.size(); i++)
    if (path[i] == '/' && path[i - 1] != ':') mkOne(path.substr(0, i));
  return mkOne(path);
}

static std::string cfgPath() { return sdPath("pico-386/pico386.cfg"); }

void settingsLoad() {
  FILE *f = fopen(cfgPath().c_str(), "r");
  if (!f) return;
  char line[300];
  while (fgets(line, sizeof(line), f)) {
    char *eq = strchr(line, '=');
    if (!eq) continue;
    *eq = 0;
    char *v = eq + 1;
    v[strcspn(v, "\r\n")] = 0;
    if (!strcmp(line, "volume"))         g_settings.volume = atoi(v);
    else if (!strcmp(line, "frameskip")) g_settings.frameskip = atoi(v);
    else if (!strcmp(line, "showfps"))   g_settings.showFps = atoi(v) != 0;
    else if (!strcmp(line, "fontsize"))  g_settings.fontSize = atoi(v);
    else if (!strcmp(line, "diskleds"))  g_settings.diskLeds = atoi(v) != 0;
    else if (!strcmp(line, "lastdir"))   g_settings.lastDir = v;
    else if (!strcmp(line, "datadir"))   g_settings.dataDir = v;
    else if (!strcmp(line, "startup"))   g_settings.startup = v;
    else if (!strcmp(line, "new_mouse")) g_settings.newMouse = atoi(v);
    else if (!strcmp(line, "new_mouse_left")) g_settings.newMouseLeft = v;
    else if (!strcmp(line, "new_mouse_right")) g_settings.newMouseRight = v;
    else if (!strcmp(line, "new_shift_key")) g_settings.newShiftKey = v;
    else if (!strcmp(line, "net"))       g_settings.netOn = atoi(v) != 0;
    else if (!strcmp(line, "wifi_ssid")) g_settings.wifiSsid = v;
    else if (!strcmp(line, "wifi_pass")) g_settings.wifiPass = v;
    else if (!strcmp(line, "proxy"))     g_settings.proxy = atoi(v);
    else if (!strcmp(line, "proxy_speed")) g_settings.proxySpeed = atoi(v);
    else if (!strcmp(line, "proxy_custom")) g_settings.proxyCustom = v;
    else
      for (int i = 0; i < PICK_COUNT; i++)
        if (!strcmp(line, kPickKeys[i])) g_settings.pickDir[i] = v;
  }
  fclose(f);
  if (g_settings.volume < 0 || g_settings.volume > 10) g_settings.volume = 7;
  if (g_settings.frameskip < 0 || g_settings.frameskip > 3) g_settings.frameskip = 0;
  if (g_settings.fontSize < 0 || g_settings.fontSize > 1) g_settings.fontSize = 0;
  if (g_settings.proxy < 0 || g_settings.proxy >= NET_PROXY_COUNT) g_settings.proxy = NET_PROXY_PROTOWEB;
  if (g_settings.proxySpeed < 0) g_settings.proxySpeed = 0;
  while (!g_settings.dataDir.empty() && g_settings.dataDir[0] == '/') g_settings.dataDir.erase(0, 1);
  while (!g_settings.dataDir.empty() && g_settings.dataDir.back() == '/') g_settings.dataDir.pop_back();
  if (g_settings.newMouse < 0 || g_settings.newMouse > 2) g_settings.newMouse = 0;
}

void settingsSave() {
  makeDirs(sdPath("pico-386"));
  FILE *f = fopen(cfgPath().c_str(), "w");
  if (!f) { hal_log("settings: cannot write %s", cfgPath().c_str()); return; }
  fprintf(f, "volume=%d\nframeskip=%d\nshowfps=%d\nfontsize=%d\nlastdir=%s\nstartup=%s\ndatadir=%s\n",
          g_settings.volume, g_settings.frameskip, g_settings.showFps ? 1 : 0, g_settings.fontSize,
          g_settings.lastDir.c_str(), g_settings.startup.c_str(), g_settings.dataDir.c_str());
  fprintf(f, "diskleds=%d\n", g_settings.diskLeds ? 1 : 0);
  fprintf(f, "net=%d\nwifi_ssid=%s\nwifi_pass=%s\nproxy=%d\nproxy_speed=%d\nproxy_custom=%s\n",
          g_settings.netOn ? 1 : 0, g_settings.wifiSsid.c_str(), g_settings.wifiPass.c_str(), g_settings.proxy,
          g_settings.proxySpeed, g_settings.proxyCustom.c_str());
  fprintf(f, "new_mouse=%d\nnew_mouse_left=%s\nnew_mouse_right=%s\nnew_shift_key=%s\n", g_settings.newMouse,
          g_settings.newMouseLeft.c_str(), g_settings.newMouseRight.c_str(), g_settings.newShiftKey.c_str());
  for (int i = 0; i < PICK_COUNT; i++)
    if (!g_settings.pickDir[i].empty()) fprintf(f, "%s=%s\n", kPickKeys[i], g_settings.pickDir[i].c_str());
  fclose(f);
}
