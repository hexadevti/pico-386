// ui.cpp -- see ui.h.
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "ui.h"
#include "uitext.h"
#include "../hal/hal.h"
#include <string>
#include <vector>

namespace ui {

static uint16_t *s_cv = nullptr;       // what present() pushes
#if defined(PICO386_LOWMEM)
// The canvas is the start of the SRAM arena, which is the guest's VRAM while a machine runs. So
// in game only the bottom strip is drawn (strip mode): s_cv then points 310 rows before s_strip,
// and every writer clips to rows >= s_rowMin. The full canvas comes back while VRAM is parked.
// There is no room for a cached background either: drawBackground computes it each time.
static uint16_t  s_strip[PANEL_W * 10];
static uint16_t *s_full = nullptr;
static int       s_rowMin = 0;
#else
static uint16_t *s_bg = nullptr;       // the background, rebuilt when the backdrop changes
static bool      s_bgValid = false;
static constexpr int s_rowMin = 0;
#endif

// ------------------------------------------------------------------------------------------------
// colour helpers
// ------------------------------------------------------------------------------------------------
static inline uint16_t mix(uint16_t a, uint16_t b, int t) {      // t: 0 = a .. 256 = b
  const int ar = a >> 11, ag = (a >> 5) & 63, ab = a & 31;
  const int br = b >> 11, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)(((ar + ((br - ar) * t >> 8)) << 11) | ((ag + ((bg - ag) * t >> 8)) << 5) |
                    (ab + ((bb - ab) * t >> 8)));
}

static inline int alpha256(uint8_t a) { return a + (a >> 7); }

static inline bool onPanel(int x, int y) { return (unsigned)x < PANEL_W && y >= s_rowMin && y < PANEL_H; }

// Columns text may draw in, [s_clipL, s_clipR): the list's scrolling label stays inside its row.
static int s_clipL = 0, s_clipR = PANEL_W;

// ------------------------------------------------------------------------------------------------
#if defined(PICO386_LOWMEM)
bool begin() {
  size_t n = 0;
  uint8_t *a = hal_arena(&n);
  if (!a || n < PANEL_W * PANEL_H * 2) return false;
  s_cv = s_full = (uint16_t *)a;
  return true;
}

void setStrip(bool on) {
  s_rowMin = on ? PANEL_H - 10 : 0;
  // only rows >= s_rowMin are ever addressed through it
  s_cv = on ? (uint16_t *)((uintptr_t)s_strip - (uintptr_t)(PANEL_H - 10) * PANEL_W * 2) : s_full;
}
#else
bool begin() {
  if (!s_cv) s_cv = (uint16_t *)hal_alloc_big(PANEL_W * PANEL_H * 2);
  if (!s_bg) s_bg = (uint16_t *)hal_alloc_big(PANEL_W * PANEL_H * 2);
  return s_cv && s_bg;
}

void setStrip(bool) {}
#endif

uint16_t *canvas() { return s_cv; }

void fill(int x, int y, int w, int h, uint16_t c) {
  if (x < 0) { w += x; x = 0; }
  if (y < s_rowMin) { h -= s_rowMin - y; y = s_rowMin; }
  if (x + w > PANEL_W) w = PANEL_W - x;
  if (y + h > PANEL_H) h = PANEL_H - y;
  for (int r = 0; r < h; r++) {
    uint16_t *p = s_cv + (y + r) * PANEL_W + x;
    for (int i = 0; i < w; i++) p[i] = c;
  }
}

void blend(int x, int y, int w, int h, uint16_t c, uint8_t alpha) {
  if (x < 0) { w += x; x = 0; }
  if (y < s_rowMin) { h -= s_rowMin - y; y = s_rowMin; }
  if (x + w > PANEL_W) w = PANEL_W - x;
  if (y + h > PANEL_H) h = PANEL_H - y;
  const int t = alpha256(alpha);
  for (int r = 0; r < h; r++) {
    uint16_t *p = s_cv + (y + r) * PANEL_W + x;
    for (int i = 0; i < w; i++) p[i] = mix(p[i], c, t);
  }
}

// A rounded rectangle with antialiased corners. col(px, dst) gives the colour of a fully
// covered pixel at column px over the current pixel dst.
template <class Col>
static void roundShape(int x, int y, int w, int h, int r, Col col) {
  if (r * 2 > h) r = h / 2;
  if (r * 2 > w) r = w / 2;
  for (int j = 0; j < h; j++) {
    const int py = y + j;
    if (py < s_rowMin || py >= PANEL_H) continue;
    float inset = 0;
    const int d = j < r ? j : (j >= h - r ? h - 1 - j : -1);
    if (d >= 0) {
      const float dy = r - d - 0.5f;
      inset = r - sqrtf((float)(r * r) - dy * dy);
    }
    const float L = x + inset, R = x + w - inset;
    const int i0 = (int)floorf(L), i1 = (int)ceilf(R);
    uint16_t *row = s_cv + py * PANEL_W;
    for (int px = i0; px < i1; px++) {
      if ((unsigned)px >= PANEL_W) continue;
      float cov = 1;
      if (px < L) cov -= L - px;
      if (px + 1 > R) cov -= px + 1 - R;
      if (cov <= 0.02f) continue;
      const uint16_t c = col(px, row[px]);
      row[px] = cov >= 0.98f ? c : mix(row[px], c, (int)(cov * 256));
    }
  }
}

void fillRound(int x, int y, int w, int h, int r, uint16_t c) {
  roundShape(x, y, w, h, r, [c](int, uint16_t) { return c; });
}

void fillRoundGrad(int x, int y, int w, int h, int r, uint16_t left, uint16_t right) {
  roundShape(x, y, w, h, r, [=](int px, uint16_t) {
    return mix(left, right, w > 1 ? (px - x) * 256 / (w - 1) : 0);
  });
}

static void blendRound(int x, int y, int w, int h, int r, uint16_t c, uint8_t alpha) {
  const int t = alpha256(alpha);
  roundShape(x, y, w, h, r, [=](int, uint16_t dst) { return mix(dst, c, t); });
}

// ------------------------------------------------------------------------------------------------
// text
// ------------------------------------------------------------------------------------------------
int textWidth(const char *s, uint8_t font) { return uiTextWidth(s, font); }

// s cut to maxW pixels, ending in ".." when it had to be cut.
static void fitText(char *buf, size_t n, const char *s, uint8_t font, int maxW) {
  snprintf(buf, n, "%s", s);
  if (uiTextWidth(buf, font) <= maxW) return;
  for (size_t len = strlen(buf); len-- > 0;) {    // the first len characters, then ".."
    if (len + 3 > n) continue;
    buf[len] = buf[len + 1] = '.';
    buf[len + 2] = 0;
    if (uiTextWidth(buf, font) <= maxW) return;
  }
  buf[0] = 0;
}

// s broken into lines of at most maxW pixels, at spaces (a word wider than a line is split). The
// last line ends in ".." when the text needs more than maxLines. Returns the number of lines.
static int wrapText(const char *s, uint8_t font, int maxW, char (*lines)[96], int maxLines) {
  const int adv = uiFont(font).adv, maxC = maxW / adv < 95 ? maxW / adv : 95;
  int n = 0;
  while (s && *s && n < maxLines) {
    while (*s == ' ') s++;
    if (!*s) break;
    int len = (int)strlen(s), take = len;
    if (len > maxC) {
      take = maxC;
      while (take > 0 && s[take] != ' ') take--;     // the last space that fits
      if (take == 0) take = maxC;                     // one long word: split it
    }
    if (n == maxLines - 1 && take < len) {            // no room for the rest
      fitText(lines[n], sizeof lines[n], s, font, maxW);
      return n + 1;
    }
    snprintf(lines[n], sizeof lines[n], "%.*s", take, s);
    for (int e = take; e > 0 && lines[n][e - 1] == ' '; e--) lines[n][e - 1] = 0;
    n++;
    s += take;
  }
  return n;
}

template <class Col>
static void textWith(int x, int y, const char *s, uint8_t font, uint8_t datum, int scale, Col col) {
  int32_t left, top;
  uiTextOrigin(s, x, y, datum, font, left, top);
  if (scale > 1) {                       // re-anchor: the origin was computed for scale 1
    const int w = uiTextWidth(s, font), h = uiFont(font).boxH;
    const int horiz = datum % 3, vert = datum / 3;
    left = horiz == 1 ? x - w * scale / 2 : horiz == 2 ? x - w * scale : x;
    top  = vert == 1 ? y - h * scale / 2 : vert == 2 ? y - h * scale : y;
  }
  uiTextDraw(s, 0, 0, font, [&](int32_t px, int32_t py) {
    for (int dy = 0; dy < scale; dy++)
      for (int dx = 0; dx < scale; dx++) {
        const int X = left + px * scale + dx, Y = top + py * scale + dy;
        if (onPanel(X, Y) && X >= s_clipL && X < s_clipR) s_cv[Y * PANEL_W + X] = col(X, Y);
      }
  });
}

void text(int x, int y, const char *s, uint16_t c, uint8_t font, uint8_t datum, int scale) {
  textWith(x, y, s, font, datum, scale, [c](int, int) { return c; });
}

// ------------------------------------------------------------------------------------------------
// icons: 12x12, '#' = lit
// ------------------------------------------------------------------------------------------------
static const char *const kIcons[][12] = {
  {},
  { // pad
    "............", "............", "..########..", ".##########.", "##.#####.###", "#...###.#.##",
    "##.#####.###", "############", "####....####", ".##......##.", "............", "............" },
  { // gear
    ".....##.....", "..#.####.#..", ".##########.", "..###..###..", ".###....###.", "####....####",
    "####....####", ".###....###.", "..###..###..", ".##########.", "..#.####.#..", ".....##....." },
  { // exit
    "............", "######......", "#....#......", "#....#...#..", "#....#...##.", "#...########",
    "#...########", "#....#...##.", "#....#...#..", "#....#......", "######......", "............" },
  { // folder
    "............", "............", "####........", "######......", "###########.", "#.........#.",
    "###########.", "###########.", "###########.", "###########.", "............", "............" },
  { // up
    ".....##.....", "....####....", "...######...", "..###..###..", ".###....###.", ".##......##.",
    ".....##.....", ".....##.....", ".....##.....", ".....##.....", ".....##.....", "............" },
  { // cartridge
    "..########..", ".##########.", ".##......##.", ".##......##.", ".##......##.", ".##......##.",
    ".##########.", ".##########.", ".##########.", ".#.#.#.#.##.", ".#.#.#.#.##.", "............" },
  { // play
    "............", "..##........", "..####......", "..######....", "..########..", "..#########.",
    "..#########.", "..########..", "..######....", "..####......", "..##........", "............" },
  { // reset
    "....####.#..", "..##....###.", ".#.....####.", ".#..........", "#...........", "#...........",
    "#...........", "#..........#", ".#........#.", ".#........#.", "..##....##..", "....####...." },
  { // save (floppy)
    "##########..", "#.#....#.##.", "#.#....#..##", "#.######...#", "#..........#", "#.########.#",
    "#.#......#.#", "#.#......#.#", "#.#......#.#", "#.#......#.#", "############", "............" },
  { // load
    ".....##.....", ".....##.....", ".....##.....", ".....##.....", "..########..", "...######...",
    "....####....", ".....##.....", "#..........#", "#..........#", "############", "............" },
  { // volume
    "............", ".....#......", "....##...#..", "...###....#.", "#####..#..#.", "#####...#..#",
    "#####...#..#", "#####..#..#.", "...###....#.", "....##...#..", ".....#......", "............" },
  { // frameskip
    "............", "............", "#.....#.....", "##....##....", "###...###...", "####..####..",
    "####..####..", "###...###...", "##....##....", "#.....#.....", "............", "............" },
  { // chart
    "............", ".........##.", ".........##.", ".....##..##.", ".....##..##.", ".##..##..##.",
    ".##..##..##.", ".##..##..##.", ".##..##..##.", ".##..##..##.", "############", "............" },
  { // quit
    "............", ".##......##.", ".###....###.", "..###..###..", "...######...", "....####....",
    "....####....", "...######...", "..###..###..", ".###....###.", ".##......##.", "............" },
};

void icon(int x, int y, uint8_t id, uint16_t c) {
  if (id == ICON_NONE || id >= sizeof(kIcons) / sizeof(kIcons[0])) return;
  for (int r = 0; r < 12; r++)
    for (int i = 0; i < 12; i++)
      if (kIcons[id][r][i] == '#' && onPanel(x + i, y + r)) s_cv[(y + r) * PANEL_W + x + i] = c;
}

// ------------------------------------------------------------------------------------------------
// background
// ------------------------------------------------------------------------------------------------
// vertical gradient with two soft glows: violet top right, teal bottom left
static void gradient(uint16_t *dst) {
#if defined(EMU_WEB)
  // The page's own menus are flat; a glow at the top of a panel screen looked like a stray band.
  for (int i = 0; i < PANEL_W * PANEL_H; i++) dst[i] = kBgTop;
  return;
#endif
  for (int y = 0; y < PANEL_H; y++) {
    const uint16_t base = mix(kBgTop, kBgBot, y * 256 / PANEL_H);
    for (int x = 0; x < PANEL_W; x++) {
      uint16_t c = base;
      const float d1 = hypotf((float)(x - 270), (float)(y - 20)) / 200.0f;
      const float d2 = hypotf((float)(x - 30), (float)(y - 310)) / 180.0f;
      if (d1 < 1) c = mix(c, RGB565(78, 34, 130), (int)((1 - d1) * (1 - d1) * 150));
      if (d2 < 1) c = mix(c, RGB565(10, 74, 104), (int)((1 - d2) * (1 - d2) * 150));
      dst[y * PANEL_W + x] = c;
    }
  }
}

#if defined(PICO386_LOWMEM)
// No game frame to show behind the menu (there is no framebuffer), so it is always the gradient.
void setBackdrop(const uint16_t *) {}
void clearBackdrop() {}
void drawBackground() { gradient(s_cv); }
#else
static const uint16_t *s_backdrop = nullptr;   // non-null while a game frame is the backdrop
static uint16_t *s_frameCopy = nullptr;

static void buildBackground() {
  gradient(s_bg);
  if (s_backdrop) {                     // the paused game, dimmed into the gradient
    for (int y = 0; y < SCREEN_H; y++)
      for (int x = 0; x < SCREEN_W; x++) {
        uint16_t &d = s_bg[(SCREEN_Y0 + y) * PANEL_W + x];
        d = mix(d, s_backdrop[y * SCREEN_W + x], 84);
      }
  }
  s_bgValid = true;
}

void setBackdrop(const uint16_t *frame) {
  if (frame && !s_frameCopy) s_frameCopy = (uint16_t *)hal_alloc_big(SCREEN_W * SCREEN_H * 2);
  if (s_frameCopy && frame) {
    memcpy(s_frameCopy, frame, SCREEN_W * SCREEN_H * 2);
    s_backdrop = s_frameCopy;
  }
  s_bgValid = false;
}

void clearBackdrop() {
  s_backdrop = nullptr;
  s_bgValid = false;
}

void drawBackground() {
  if (!s_bgValid) buildBackground();
  memcpy(s_cv, s_bg, PANEL_W * PANEL_H * 2);
}
#endif

void present() {
#if defined(EMU_WEB)
  hal_web_ui_show("{\"t\":\"panel\"}");     // drawn straight on the panel: the page shows it
#endif
  hal_panel_push(0, 0, PANEL_W, PANEL_H, s_cv, PANEL_W);
}

// ------------------------------------------------------------------------------------------------
// pieces of a screen
// ------------------------------------------------------------------------------------------------
constexpr int kHeadH = 40, kFootY = PANEL_H - 22;

static void drawBattery() {
  const int pct = hal_battery_percent();
  if (pct < 0) return;
  const int x = PANEL_W - 30, y = 9;
  fillRound(x, y, 20, 11, 2, kDim);
  fill(x + 20, y + 3, 2, 5, kDim);
  fill(x + 1, y + 1, 18, 9, kCard);
  const int w = pct * 16 / 100;
  if (w > 0) fill(x + 2, y + 2, w, 7, pct <= 15 ? kWarn : kGood);
  char b[16];
  snprintf(b, sizeof(b), "%s%d%%", hal_battery_charging() ? "+" : "", pct);
  text(x - 4, y + 6, b, kText, 1, MR);
}

static void drawHeader(const Screen &s) {
  // translucent band, then a cyan-to-magenta rule under it
  for (int x = 0; x < PANEL_W; x++) {
    const uint16_t c = mix(kHeadA, kHeadB, x * 256 / PANEL_W);
    for (int y = 0; y < kHeadH; y++) {
      uint16_t &d = s_cv[y * PANEL_W + x];
      d = mix(d, c, 200);
    }
    const uint16_t rule = mix(kAccent, kAccent2, x * 256 / PANEL_W);
    s_cv[kHeadH * PANEL_W + x] = rule;
    s_cv[(kHeadH + 1) * PANEL_W + x] = mix(rule, kBgTop, 140);
  }
  if (s.logo) {
    textWith(14, 22, s.title, 2, ML, 2, [](int, int) { return (uint16_t)0; });            // shadow
    textWith(12, 20, s.title, 2, ML, 2, [](int, int y) {
      return mix(kAccent, kAccent2, (y - 8) * 256 / 24 < 0 ? 0 : (y - 8) * 256 / 24 > 256 ? 256 : (y - 8) * 256 / 24);
    });
    if (s.subtitle) text(12 + textWidth(s.title, 2) * 2 + 8, 25, s.subtitle, kDim, 1, ML);
  } else {
    char t[40];
    snprintf(t, sizeof(t), "%s", s.title);
    const int maxChars = (PANEL_W - 24 - 60) / 8;
    if ((int)strlen(t) > maxChars) { t[maxChars - 2] = '.'; t[maxChars - 1] = '.'; t[maxChars] = 0; }
    text(13, s.subtitle ? 14 : 21, t, 0, 2, ML);
    text(12, s.subtitle ? 13 : 20, t, kText, 2, ML);
    if (s.subtitle) {
      char sub[56];
      snprintf(sub, sizeof(sub), "%s", s.subtitle);
      const int maxSub = (PANEL_W - 24) / 6;
      if ((int)strlen(sub) > maxSub) {        // keep the end of a long path
        const int n = (int)strlen(sub);
        memmove(sub + 2, sub + n - (maxSub - 2), (size_t)(maxSub - 2) + 1);
        sub[0] = sub[1] = '.';
      }
      text(12, 30, sub, kDim, 1, ML);
    }
  }
  drawBattery();
}

static void drawHints(const char *hints) {
  blend(0, kFootY, PANEL_W, PANEL_H - kFootY, kCard, 170);
  fill(0, kFootY, PANEL_W, 1, kLine);
  if (!hints) return;
  // measure, then draw centred
  struct Pair { char key[12]; char label[24]; } pairs[6];
  int n = 0;
  for (const char *p = hints; *p && n < 6;) {
    const char *bar = strchr(p, '|');
    if (!bar) break;
    const char *semi = strchr(bar, ';');
    const size_t kl = (size_t)(bar - p), ll = semi ? (size_t)(semi - bar - 1) : strlen(bar + 1);
    snprintf(pairs[n].key, sizeof(pairs[n].key), "%.*s", (int)kl, p);
    snprintf(pairs[n].label, sizeof(pairs[n].label), "%.*s", (int)ll, bar + 1);
    n++;
    p = semi ? semi + 1 : bar + 1 + ll;
  }
  // the gap between pairs shrinks (12 down to 4 px) when they would not fit the panel
  int total = 0;
  for (int i = 0; i < n; i++) total += textWidth(pairs[i].key) + 8 + 4 + textWidth(pairs[i].label);
  int gap = 12;
  while (gap > 4 && total + gap * (n - 1) > PANEL_W - 8) gap--;
  total += gap * (n > 0 ? n - 1 : 0);
  int x = (PANEL_W - total) / 2;
  if (x < 2) x = 2;
  const int y = kFootY + 5;
  for (int i = 0; i < n; i++) {
    if (i) x += gap;
    const int kw = textWidth(pairs[i].key) + 8;
    fillRound(x, y, kw, 13, 3, kKeycap);
    fill(x + 2, y, kw - 4, 1, mix(kKeycap, kText, 70));
    text(x + kw / 2, y + 7, pairs[i].key, kText, 1, MC);
    x += kw + 4;
    text(x, y + 7, pairs[i].label, kDim, 1, ML);
    x += textWidth(pairs[i].label);
  }
}

// small left/right arrows around an adjustable value
static void arrow(int x, int y, bool right, uint16_t c) {
  for (int i = 0; i < 4; i++) fill(right ? x + i : x + 3 - i, y - 3 + i, 1, 7 - 2 * i, c);
}

static void drawMeter(int right, int cy, int level, bool on) {
  const int segW = 5, gap = 2, w = 10 * segW + 9 * gap, x0 = right - w;
  for (int i = 0; i < 10; i++) {
    const int h = 4 + i / 2 + i % 2, x = x0 + i * (segW + gap);
    const uint16_t lit = mix(kAccent, kAccent2, i * 256 / 9);
    fill(x, cy + 5 - h, segW, h, i < level ? (on ? kSelText : lit) : (on ? mix(kSelB, kSelText, 70) : kLine));
  }
}


#if defined(EMU_WEB)
// ------------------------------------------------------------------------------------------------
// The browser: the page draws message, editText and list itself as touch screens (web/shell/app.js).
// Each screen goes out as JSON (hal_web_ui_show); a tap comes back as the key it stands for and
// the row it was on, so the callers see exactly what the keys would have given them. Keys typed
// on a real keyboard still work, through hal_key_poll as before.
// ------------------------------------------------------------------------------------------------
namespace web {

void str(std::string &o, const char *s) {
  if (!s) { o += "null"; return; }
  o += '"';
  for (; *s; s++) {
    const unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
    else if (c < 0x20 || c >= 0x80) { char b[8]; snprintf(b, sizeof b, "\\u%04x", c); o += b; }  // Latin-1 names
    else o += (char)c;
  }
  o += '"';
}

void base64(std::string &o, const uint8_t *p, size_t n) {
  static const char k[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  o += '"';
  for (size_t i = 0; i < n; i += 3) {
    const uint32_t v = (uint32_t)p[i] << 16 | (i + 1 < n ? p[i + 1] << 8 : 0) | (i + 2 < n ? p[i + 2] : 0);
    o += k[v >> 18 & 63];
    o += k[v >> 12 & 63];
    o += i + 1 < n ? k[v >> 6 & 63] : '=';
    o += i + 2 < n ? k[v & 63] : '=';
  }
  o += '"';
}

// One key from a real keyboard, or 0; the global hotkeys as in waitKey.
uint8_t pollKey() {
  KeyEvent ev;
  while (hal_key_poll(&ev)) {
    if (ev.state != KEYSTATE_PRESSED && ev.state != KEYSTATE_HELD) continue;
    if (ev.code == KEY_PGUP && ev.state == KEYSTATE_PRESSED) hal_reboot_to_loader();
    if (ev.code == KEY_F8 && ev.state == KEYSTATE_PRESSED) hal_reboot();
    return ev.code;
  }
  return 0;
}

} // namespace web
#endif

// ------------------------------------------------------------------------------------------------
void message(const char *title, const char *line, uint32_t holdMs) {
#if defined(EMU_WEB)
  std::string j = "{\"t\":\"msg\",\"title\":";
  web::str(j, title);
  j += ",\"line\":";
  web::str(j, line);
  j += '}';
  hal_web_ui_show(j.c_str());
  if (holdMs) hal_delay(holdMs);
  return;
#endif
  // 248 wide for one short line; a longer line gets the panel's width less a margin, and wraps
  constexpr int kMaxLines = 8, kLineH = 15;
  const int w = line && textWidth(line, 3) > 248 - 24 ? PANEL_W - 16 : 248;
  char lines[kMaxLines][96];
  const int nl = line ? wrapText(line, 3, w - 24, lines, kMaxLines) : 0;
  const int h = 74 + (nl > 1 ? (nl - 1) * kLineH : 0), x = (PANEL_W - w) / 2, y = (PANEL_H - h) / 2;
  blendRound(x + 4, y + 5, w, h, 8, 0, 130);                 // shadow
  fillRoundGrad(x - 1, y - 1, w + 2, h + 2, 9, kAccent, kAccent2);
  fillRound(x + 1, y + 1, w - 2, h - 2, 7, kCard);
  char t[48];
  fitText(t, sizeof t, title, 2, w - 20);
  text(PANEL_W / 2, y + 17, t, kText, 2, MC);
  for (int i = 0; i < 120; i++)
    fill(PANEL_W / 2 - 60 + i, y + 29, 1, 1, mix(kAccent, kAccent2, i * 256 / 120));
  for (int i = 0; i < nl; i++) text(PANEL_W / 2, y + 50 + i * kLineH, lines[i], kDim, 3, MC);
  present();
  if (holdMs) hal_delay(holdMs);
}

bool editText(const char *title, const char *prompt, char *buf, size_t cap) {
  char text_[64];
  if (cap > sizeof text_) cap = sizeof text_;
#if defined(EMU_WEB)
  // The page's own text field (the phone's keyboard): only its final text comes back, at OK.
  for (;;) {
    std::string j = "{\"t\":\"edit\",\"title\":";
    web::str(j, title);
    j += ",\"prompt\":";
    web::str(j, prompt);
    j += ",\"text\":";
    web::str(j, buf);
    j += ",\"cap\":" + std::to_string(cap - 1) + "}";
    const uint32_t seq = hal_web_ui_show(j.c_str());
    int key = 0, sel = 0;
    for (;;) {
      if (hal_web_ui_take(seq, &key, &sel)) break;
      if (web::pollKey() == KEY_ESC) return false;
      hal_delay(10);
    }
    if (key != KEY_ENTER) return false;
    // printable ASCII only, as the PicoCalc types: the names go into .ini files and the panel's font
    size_t len = 0;
    for (const char *t = hal_web_ui_text(); *t && len + 1 < cap; t++)
      if (*t >= 0x20 && *t < 0x7F && (len || *t != ' ')) text_[len++] = *t;
    while (len && text_[len - 1] == ' ') len--;
    text_[len] = 0;
    if (!len) continue;
    snprintf(buf, cap, "%s", text_);
    return true;
  }
#endif
  snprintf(text_, cap, "%s", buf);
  size_t len = strlen(text_);
  for (;;) {
    drawBackground();
    const int w = 280, h = 96, x = (PANEL_W - w) / 2, y = (PANEL_H - h) / 2;
    blendRound(x + 4, y + 5, w, h, 8, 0, 130);               // shadow
    fillRoundGrad(x - 1, y - 1, w + 2, h + 2, 9, kAccent, kAccent2);
    fillRound(x + 1, y + 1, w - 2, h - 2, 7, kCard);
    ui::text(PANEL_W / 2, y + 17, title, kText, 2, MC);
    if (prompt) {
      char pbuf[64];
      fitText(pbuf, sizeof pbuf, prompt, 3, w - 24);
      ui::text(PANEL_W / 2, y + 36, pbuf, kDim, 3, MC);
    }
    // the field: the end of the text when it is wider than the box, then the cursor
    const int fx = x + 12, fw = w - 24, fy = y + 50;
    fillRound(fx, fy, fw, 22, 4, kLine);
    const char *shown = text_;
    while (*shown && textWidth(shown) > fw - 16) shown++;
    ui::text(fx + 6, fy + 11, shown, kSelText, 1, ML);
    fill(fx + 7 + textWidth(shown), fy + 5, 2, 12, kAccent);
    drawHints("Enter|OK;Del|Erase;Esc|Cancel");
    present();
    const uint8_t k = waitKey();
    if (k == KEY_ESC) return false;
    if (k == KEY_ENTER) {
      while (len && text_[len - 1] == ' ') text_[--len] = 0;  // trailing spaces
      if (!len) continue;
      snprintf(buf, cap, "%s", text_);
      return true;
    }
    if (k == KEY_BACKSPACE || k == KEY_DEL) {
      if (len) text_[--len] = 0;
    } else if (k >= 0x20 && k < 0x7F && len + 1 < cap && (len || k != ' ')) {
      text_[len++] = (char)k;
      text_[len] = 0;
    }
  }
}

uint8_t waitKey(uint32_t timeoutMs) {
  const uint32_t t0 = hal_millis();
  for (;;) {
    KeyEvent ev;
    while (hal_key_poll(&ev)) {
      if (ev.state != KEYSTATE_PRESSED && ev.state != KEYSTATE_HELD) continue;
      // global hotkeys: Ctrl-Shift-Up arrives as PgUp, Ctrl-Shift-F3 as F8
      if (ev.code == KEY_PGUP && ev.state == KEYSTATE_PRESSED) hal_reboot_to_loader();
      if (ev.code == KEY_F8 && ev.state == KEYSTATE_PRESSED) hal_reboot();
      return ev.code;
    }
    if (timeoutMs && hal_millis() - t0 >= timeoutMs) return 0;
    hal_delay(10);
  }
}

// The row typing k jumps to, or sel when none matches. One letter goes to the first row starting
// with it, or, when the selected row already does, to the next one, so pressing it again cycles
// through them; several different letters typed in a row find the first row from sel on that
// starts with them.
static Item rowOf(const Screen &screen, const Item *items, int i) {
  return items ? items[i] : screen.itemAt(screen.ctx, i);
}

static int typeAhead(const Screen &screen, const Item *items, int n, int sel, uint8_t k) {
  static char typed[16];
  static size_t len;
  static uint32_t at;
  const uint32_t now = hal_millis();
  if (now - at > 1000) len = 0;
  at = now;
  const char c = (char)((k >= 'A' && k <= 'Z') ? k + 32 : k);
  if (len < sizeof typed - 1) typed[len++] = c;
  bool same = true;
  for (size_t i = 0; i < len; i++) same &= typed[i] == c;
  const char *want = same ? &typed[len - 1] : typed;
  const size_t wantLen = same ? 1 : len;
  auto startsWith = [&](const char *l, const char *w, size_t wl) {
    size_t m = 0;
    while (m < wl && l[m] && ((l[m] >= 'A' && l[m] <= 'Z') ? l[m] + 32 : l[m]) == w[m]) m++;
    return m == wl;
  };
  int start = sel;
  if (same) {
    const char *cur = sel >= 0 && sel < n ? rowOf(screen, items, sel).label : nullptr;
    start = cur && startsWith(cur, want, 1) ? sel + 1 : 0;
  }
  for (int i = 0; i < n; i++) {
    const int j = (start + i) % n;
    if (j < screen.typeFrom) continue;
    const char *l = rowOf(screen, items, j).label;
    if (l && startsWith(l, want, wantLen)) return j;
  }
  return sel;
}

// F2 in a list longer than the screen: asks for part of a name and lists only the rows whose label
// holds it (any case), through itemAt. Returns what that list returns, with *sel the row in the
// full list; Esc or Backspace there come back here as -1 (the full list again).
struct Filtered {
  const Screen *base;
  const Item *items;
  std::vector<uint16_t> idx;
};

static bool holds(const char *l, const char *w) {
  auto low = [](char c) { return (char)((c >= 'A' && c <= 'Z') ? c + 32 : c); };
  for (; *l; l++) {
    size_t m = 0;
    while (w[m] && l[m] && low(l[m]) == low(w[m])) m++;
    if (!w[m]) return true;
  }
  return false;
}

static int searchList(const Screen &screen, const Item *items, int n, int *sel) {
  char want[32] = "";
  if (!editText(screen.title, "Search: part of the name", want, sizeof want)) return -1;
  Filtered f;
  f.base = &screen;
  f.items = items;
  try {
    for (int i = screen.typeFrom; i < n && i < 65536; i++) {
      const Item it = rowOf(screen, items, i);
      if (it.label && holds(it.label, want)) f.idx.push_back((uint16_t)i);
    }
  } catch (...) {
    message("Search", "Not enough memory", 1500);
    return -1;
  }
  if (f.idx.empty()) {
    drawBackground();
    message("Search", (std::string("Nothing holds \"") + want + "\"").c_str(), 1500);
    return -1;
  }
  Screen fs = screen;
  fs.ctx = &f;
  fs.typeFrom = 0;
  fs.itemAt = [](void *c, int i) {
    const Filtered &f = *(const Filtered *)c;
    return rowOf(*f.base, f.items, f.idx[i]);
  };
  if (screen.prepare) fs.prepare = [](void *c, int first, int count) {
    const Filtered &f = *(const Filtered *)c;
    for (int i = first; i < first + count; i++) f.base->prepare(f.base->ctx, f.idx[i], 1);
  };
  if (screen.picture) fs.picture = [](void *c, int i, int x, int y, bool on) {
    const Filtered &f = *(const Filtered *)c;
    f.base->picture(f.base->ctx, f.idx[i], x, y, on);
  };
  const std::string sub = std::string("\"") + want + "\": " + std::to_string(f.idx.size()) + " found";
  fs.subtitle = sub.c_str();
  fs.hints = "Enter|Select;F2|Search;Esc|All";
  int fsel = 0;
  for (size_t i = 0; i < f.idx.size(); i++) if (f.idx[i] >= *sel) { fsel = (int)i; break; }
  const uint8_t k = list(fs, nullptr, (int)f.idx.size(), &fsel);
  if (k == KEY_ESC || k == KEY_BACKSPACE) return -1;
  *sel = f.idx[fsel];
  return k;
}

// The selected row's label, second line and value, when they are wider than the room they have:
// they scroll left to show their end and come back, redrawn alone (and pushed alone) between keys.
struct Marquee {
  struct Piece {
    char text[128];
    uint8_t font = 0;
    int y = 0, x0 = 0, x1 = 0;       // middle row; its room, x0 to x1
    int over = 0, off = -1;          // pixels it is too wide; offset drawn
    uint16_t col = 0;
  } piece[3];                        // label, second line, value
  int rowX = 0, rowW = 1;
  bool active() const { return piece[0].over > 0 || piece[1].over > 0 || piece[2].over > 0; }
};

// Pixels scrolled at t ms: a pause, a scroll at 40 px/s to the end, a pause there, then again.
static int marqueeOffset(int over, uint32_t t) {
  constexpr uint32_t kHold = 1200, kPerPx = 25;
  const uint32_t run = (uint32_t)over * kPerPx, cycle = 2 * kHold + run;
  t %= cycle;
  return t < kHold ? 0 : t < kHold + run ? (int)((t - kHold) / kPerPx) : over;
}

static void marqueeStep(Marquee &m, uint32_t t) {
  for (Marquee::Piece &p : m.piece) {
    if (p.over <= 0) continue;
    const int off = marqueeOffset(p.over, t);
    if (off == p.off) continue;
    p.off = off;
    const UiFont &f = uiFont(p.font);
    const int top = p.y - f.boxH / 2 - 1, h = f.rows - f.r0 + 2;
    for (int px = p.x0; px < p.x1; px++) {      // the highlight's gradient under the text, as drawn
      const uint16_t c = mix(kSelA, kSelB, m.rowW > 1 ? (px - m.rowX) * 256 / (m.rowW - 1) : 0);
      for (int py = top; py < top + h; py++) s_cv[py * PANEL_W + px] = c;
    }
    s_clipL = p.x0; s_clipR = p.x1;
    text(p.x0 - off, p.y, p.text, p.col, p.font, ML);
    s_clipL = 0; s_clipR = PANEL_W;
    hal_panel_push(p.x0, top, p.x1 - p.x0, h, s_cv + top * PANEL_W + p.x0, PANEL_W);
  }
}

uint8_t list(const Screen &screen, const Item *items, int n, int *sel) {
#if defined(EMU_WEB)
  // The rows are built once a call; a key that only moves the selection sends them again with the
  // new one (the page sees the same rows and only moves its highlight).
  std::string rowsJ = "[";
  for (int i = 0; i < n; i++) {
    if (screen.prepare && i % 16 == 0) screen.prepare(screen.ctx, i, n - i < 16 ? n - i : 16);
    const Item it = rowOf(screen, items, i);   // itemAt's strings last until its next call: copy now
    if (i) rowsJ += ',';
    rowsJ += "{\"l\":";
    web::str(rowsJ, it.label);
    if (it.value) { rowsJ += ",\"v\":"; web::str(rowsJ, it.value); }
    if (it.sub) { rowsJ += ",\"s\":"; web::str(rowsJ, it.sub); }
    if (it.icon) rowsJ += ",\"i\":" + std::to_string(it.icon);
    if (it.meter >= 0) rowsJ += ",\"m\":" + std::to_string(it.meter);
    if (it.adjust) rowsJ += ",\"a\":1";
    if (screen.picture && screen.pictureW > 0 && screen.rowH > 6) {
      // drawn on the canvas as on the panel, then read back: RGB565, little-endian
      const int pw = screen.pictureW, ph = screen.rowH - 6;
      fill(0, 0, pw + 4, ph + 4, 0);
      screen.picture(screen.ctx, i, 2, 2, false);
      std::string px((size_t)pw * ph * 2, 0);
      for (int y = 0; y < ph; y++) memcpy(&px[(size_t)y * pw * 2], s_cv + (y + 2) * PANEL_W + 2, (size_t)pw * 2);
      rowsJ += ",\"p\":";
      web::base64(rowsJ, (const uint8_t *)px.data(), px.size());
      rowsJ += ",\"pw\":" + std::to_string(pw) + ",\"ph\":" + std::to_string(ph);
    }
    rowsJ += '}';
  }
  rowsJ += ']';
  std::string head = "{\"t\":\"list\",\"title\":";
  web::str(head, screen.title);
  head += ",\"subtitle\":";
  web::str(head, screen.subtitle);
  head += ",\"hints\":";
  web::str(head, screen.hints);
  if (screen.logo) head += ",\"logo\":1";
  const uint32_t t0 = hal_millis();
  for (;;) {
    if (n <= 0 || *sel < 0) *sel = 0;
    else if (*sel >= n) *sel = n - 1;
    const std::string j = head + ",\"sel\":" + std::to_string(*sel) + ",\"rows\":" + rowsJ + "}";
    const uint32_t seq = hal_web_ui_show(j.c_str());
    for (;;) {
      int key = 0, s = 0;
      if (hal_web_ui_take(seq, &key, &s)) {
        if (s >= 0 && s < n) *sel = s;
        return (uint8_t)key;
      }
      const uint8_t k = web::pollKey();
      if (k == KEY_ENTER || k == KEY_LEFT || k == KEY_RIGHT || k == KEY_ESC || k == KEY_BACKSPACE) return k;
      if (k == KEY_UP) *sel = *sel > 0 ? *sel - 1 : n - 1;
      else if (k == KEY_DOWN) *sel = *sel < n - 1 ? *sel + 1 : 0;
      else if (k == KEY_PGDN) *sel += 8;
      else if (k == KEY_HOME) *sel = 0;
      else if (k == KEY_END) *sel = n - 1;
      else if (n > 0 && ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')))
        *sel = typeAhead(screen, items, n, *sel, k);
      if (k) break;                              // the selection moved: send it
      if (screen.refreshMs && hal_millis() - t0 >= screen.refreshMs) return 0;
      hal_delay(10);
    }
  }
#endif
  bool tall = false;
  for (int i = 0; i < n; i++) tall |= rowOf(screen, items, i).sub != nullptr;
  const int rowH = screen.rowH ? screen.rowH : tall ? 40 : 24;
  const int cardX = 6, cardY = kHeadH + 8, cardW = PANEL_W - 12;
  const int rows = (kFootY - 6 - cardY - 8) / rowH;
  const int cardH = (n < rows ? (n > 0 ? n : 1) : rows) * rowH + 8;      // shrink to the content
  const int top = cardY + 4;
  int first = 0;
  for (;;) {
    if (n <= 0) *sel = 0;
    else if (*sel < 0) *sel = 0;
    else if (*sel >= n) *sel = n - 1;
    if (*sel < first) first = *sel;
    if (*sel >= first + rows) first = *sel - rows + 1;

    drawBackground();
    drawHeader(screen);
    blendRound(cardX, cardY, cardW, cardH, 10, kCard, 190);

    if (screen.prepare && n > 0) screen.prepare(screen.ctx, first, n - first < rows ? n - first : rows);
    const bool scroll = n > rows;
    Marquee mq;
    const int rowX = cardX + 4, rowW = cardW - 8 - (scroll ? 8 : 0);
    mq.rowX = rowX; mq.rowW = rowW;
    for (int i = 0; i < rows && first + i < n; i++) {
      const Item it = rowOf(screen, items, first + i);
      const int y = top + i * rowH, cy = y + rowH / 2;
      const bool on = first + i == *sel;
      if (on) {
        fillRoundGrad(rowX, y + 1, rowW, rowH - 2, 6, kSelA, kSelB);
        blend(rowX + 5, y + 2, rowW - 10, 1, kSelText, 70);         // gloss
      } else if (i > 0 && first + i - 1 != *sel) {
        fill(rowX + 10, y, rowW - 20, 1, kLine);
      }
      const uint16_t fg = on ? kSelText : kText;
      int lx = rowX + 10;
      if (screen.picture) {
        screen.picture(screen.ctx, first + i, lx - 4, y + 3, on);
        lx += screen.pictureW + 4;
      }
      if (it.icon) {
        icon(lx, cy - 6, it.icon, on ? kSelText : kAccent);
        lx += 20;
      }

      // value column
      int valueW = 0;
      const int right = rowX + rowW - 10;
      if (it.meter >= 0) {
        drawMeter(right - (it.adjust ? 10 : 0), cy, it.meter, on);
        valueW = 68 + (it.adjust ? 20 : 0);
        if (on && it.adjust) { arrow(right - 88, cy, false, kSelText); arrow(right - 4, cy, true, kSelText); }
      } else if (it.value) {
        // a long value (a game's file name) gets what the label leaves, and at least half the row
        const int lw = textWidth(it.label, it.sub ? 2 : 3), avail = right - lx - (it.adjust ? 20 : 0) - 10;
        char vbuf[96];
        fitText(vbuf, sizeof vbuf, it.value, 3, avail - (lw < avail / 2 ? lw : avail / 2));
        const int vw = textWidth(vbuf, 3);
        const int vr = right - (it.adjust ? 10 : 0);
        text(vr, cy, vbuf, on ? kSelText : kAccent, 3, MR);
        valueW = vw + (it.adjust ? 20 : 0);
        if (on && vw > 0) {                      // cut: the whole value scrolls in the room it got
          Marquee::Piece &v = mq.piece[2];
          snprintf(v.text, sizeof v.text, "%s", it.value);
          v.font = 3; v.y = cy; v.x0 = vr - vw; v.x1 = vr; v.col = kSelText; v.off = 0;
          v.over = textWidth(v.text, 3) - vw;
        }
        if (on && it.adjust) { arrow(vr - vw - 10, cy, false, kSelText); arrow(right - 4, cy, true, kSelText); }
      }

      // the label, cut to fit before the value column, and the second line, cut at the row's end;
      // on the selected row, what does not fit scrolls instead (Marquee)
      const int labelR = right - (valueW ? valueW + 10 : 0);
      const int subR = valueW ? labelR : right;   // the value's descenders reach the second line
      const uint8_t lfont = it.sub ? 2 : 3;
      const int ly = it.sub ? cy - 7 : cy, sy = cy + 8;
      const uint16_t subCol = on ? mix(kSelText, kSelA, 70) : kDim;
      char buf[128];
      fitText(buf, sizeof buf, it.label, lfont, labelR - lx);
      text(lx, ly, buf, fg, lfont, ML);
      if (it.sub) {
        fitText(buf, sizeof buf, it.sub, 1, subR - lx);
        text(lx, sy, buf, subCol, 1, ML);
      }
      if (on && labelR > lx) {
        Marquee::Piece &l = mq.piece[0], &sb = mq.piece[1];
        snprintf(l.text, sizeof l.text, "%s", it.label ? it.label : "");
        l.font = lfont; l.y = ly; l.x0 = lx; l.x1 = labelR; l.col = fg; l.off = 0;
        l.over = textWidth(l.text, lfont) - (labelR - lx);
        if (it.sub) {
          snprintf(sb.text, sizeof sb.text, "%s", it.sub);
          sb.font = 1; sb.y = sy; sb.x0 = lx; sb.x1 = subR; sb.col = subCol; sb.off = 0;
          sb.over = textWidth(sb.text, 1) - (subR - lx);
        }
      }
    }
    if (scroll) {
      const int trackY = top + 2, trackH = rows * rowH - 4;
      const int barH = trackH * rows / n > 14 ? trackH * rows / n : 14;
      const int barY = trackY + (trackH - barH) * first / (n - rows);
      fillRound(cardX + cardW - 9, trackY, 4, trackH, 2, kLine);
      fillRound(cardX + cardW - 9, barY, 4, barH, 2, kAccent);
    }
    std::string hints = screen.hints ? screen.hints : "";
    if (scroll) {                        // F2 goes in before Esc, the last
      const size_t esc = hints.rfind(";Esc|");
      hints.insert(esc == std::string::npos ? hints.size() : esc, hints.empty() ? "F2|Search" : ";F2|Search");
    }
    drawHints(hints.empty() ? nullptr : hints.c_str());
    present();

    uint8_t k;
    if (mq.active()) {                   // wait for a key, scrolling the selected row meanwhile
      const uint32_t t0 = hal_millis();
      for (;;) {
        uint32_t wait = 30;
        const uint32_t el = hal_millis() - t0;
        if (screen.refreshMs) {
          if (el >= screen.refreshMs) { k = 0; break; }
          if (screen.refreshMs - el < wait) wait = screen.refreshMs - el;
        }
        if ((k = waitKey(wait)) != 0) break;
        marqueeStep(mq, hal_millis() - t0);
      }
    } else {
      k = waitKey(screen.refreshMs);
    }
    switch (k) {
      case 0: return 0;                  // refreshMs passed with no key
      case KEY_UP:   *sel = *sel > 0 ? *sel - 1 : n - 1; break;
      case KEY_DOWN: *sel = *sel < n - 1 ? *sel + 1 : 0; break;
      case KEY_PGDN: *sel += rows; break;
      case KEY_HOME: *sel = 0; break;
      case KEY_END:  *sel = n - 1; break;
      case KEY_ENTER: case KEY_LEFT: case KEY_RIGHT: case KEY_ESC: case KEY_BACKSPACE:
        return k;
      case KEY_F2:
        if (scroll) {
          const int r = searchList(screen, items, n, sel);
          if (r >= 0) return (uint8_t)r;
        }
        break;
      default:
        if (n > 0 && ((k >= 'a' && k <= 'z') || (k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')))
        {
          const int found = typeAhead(screen, items, n, *sel, k);
          // a row found off screen comes in at the top, with the rows after it below
          if (found != *sel && (found < first || found >= first + rows)) first = found < n - rows ? found : n - rows;
          *sel = found;
        }
        break;
    }
  }
}

} // namespace ui
