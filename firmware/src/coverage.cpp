// Wi-Fi coverage map on the M5Stack CoreS3 / CoreS3 SE: walk around with it, tap where you
// are on the screen's grid (a rough floor plan), and it maps your router's signal: green
// strong, through yellow and orange, to red dead spots. It only listens (passive scans) and
// joins no network.
//
// The CoreS3 has no way to know where it is, so you tell it with a tap. The signal is your
// network's strongest router heard (with a mesh, whichever one is nearest), averaged over the
// last three scans of about 1.5 s each. Between the dots it fills in the colour by distance:
// each spot takes the signal of the dots near it, closer dots counting more.
//
// First start: pick your network on the screen (kept; Network changes it). Serial: "log"
// prints each scan; "shot" saves the screen; "tap X Y" touches the screen there.
#include <M5Unified.h>
#include <WiFi.h>
#include <Preferences.h>

static const uint32_t SCAN_MS_PER_CHANNEL = 110;   // a beacon is sent about every 102 ms

// ---- screen ------------------------------------------------------------------------------
static int W, H;
static const int TOP_H = 44, MAP_Y = 48, MAP_H = 218, BTN_Y = 272, BTN_H = 42;
static M5Canvas canvas(&M5.Display);

static void drawTop(const char *l1, const char *l2, uint16_t bg = TFT_NAVY) {
  M5.Display.fillRect(0, 0, W, TOP_H, bg);
  M5.Display.setTextColor(TFT_WHITE, bg);
  M5.Display.setTextDatum(top_left);
  M5.Display.setFont(&fonts::FreeSansBold9pt7b);
  M5.Display.drawString(l1, 8, 4);
  M5.Display.setFont(&fonts::Font2);
  M5.Display.drawString(l2, 8, 25);
}

static void drawButton(int x, int w, const char *label, uint16_t bg) {
  M5.Display.fillRoundRect(x, BTN_Y, w, BTN_H, 8, bg);
  M5.Display.setTextColor(TFT_WHITE, bg);
  M5.Display.setTextDatum(middle_center);
  M5.Display.setFont(&fonts::FreeSansBold9pt7b);
  M5.Display.drawString(label, x + w / 2, BTN_Y + BTN_H / 2);
}

static void screenshot() {
  static uint16_t row[320];
  Serial.printf("SHOT %d %d\n", W, H);
  for (int y = 0; y < H; y++) {
    M5.Display.readRect(0, y, W, 1, row);
    Serial.write((const uint8_t *)row, W * 2);
  }
  Serial.flush();
}

// ---- input -------------------------------------------------------------------------------
static int fakeX = -1, fakeY = -1;                // "tap X Y" over serial: a touch there
static bool logging;
static bool clicked(int &x, int &y) {
  static char line[24];
  static int len;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      line[len] = 0;
      if (!strcmp(line, "shot")) screenshot();
      if (!strcmp(line, "log")) logging = !logging;
      if (!strncmp(line, "tap ", 4)) sscanf(line + 4, "%d %d", &fakeX, &fakeY);
      len = 0;
    } else if (len < 23) line[len++] = c;
  }
  M5.update();
  if (fakeX >= 0) { x = fakeX; y = fakeY; fakeX = -1; return true; }
  auto t = M5.Touch.getDetail();
  if (!t.wasClicked()) return false;
  x = t.x;
  y = t.y;
  return true;
}

// ---- choosing the network: on the screen, kept in flash ---------------------------------
static Preferences prefs;
static char myName[33];

struct Seen { char name[33]; int channel, rssi; };
enum { MAXSEEN = 7 };
static Seen seen[MAXSEEN];
static int nSeen;

static void scanList() {
  nSeen = 0;
  int n = WiFi.scanNetworks(false, false, true, SCAN_MS_PER_CHANNEL);
  for (int i = 0; i < n && nSeen < MAXSEEN; i++) {          // results come strongest first
    String name = WiFi.SSID(i);
    if (!name.length() || WiFi.channel(i) > 14) continue;
    bool dup = false;
    for (int j = 0; j < nSeen; j++) dup |= name == seen[j].name;
    if (dup) continue;
    Seen &x = seen[nSeen++];
    strlcpy(x.name, name.c_str(), sizeof x.name);
    x.channel = WiFi.channel(i);
    x.rssi = WiFi.RSSI(i);
  }
  WiFi.scanDelete();
}

// Tap your own network: it is saved and the CoreS3 restarts. Never returns.
static void pickNetwork() {
  const int ROW_Y = 48, ROW = 31;
  for (;;) {
    M5.Display.fillScreen(TFT_BLACK);
    drawTop("Pick your network", "Your own router or mesh.");
    M5.Display.setTextDatum(middle_center);
    M5.Display.setFont(&fonts::Font2);
    M5.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5.Display.drawString("Scanning...", W / 2, 150);
    scanList();
    M5.Display.fillRect(0, ROW_Y, W, BTN_Y - ROW_Y, TFT_BLACK);
    if (!nSeen) M5.Display.drawString("No 2.4 GHz networks found", W / 2, 150);
    for (int i = 0; i < nSeen; i++) {
      int y = ROW_Y + i * ROW;
      M5.Display.fillRoundRect(6, y, W - 12, ROW - 4, 6, 0x2104);
      M5.Display.setTextColor(TFT_WHITE, 0x2104);
      M5.Display.setTextDatum(middle_left);
      String name = seen[i].name;
      while (name.length() > 1 && M5.Display.textWidth(name) > W - 120) name.remove(name.length() - 1);
      M5.Display.drawString(name, 14, y + (ROW - 4) / 2);
      char s[24];
      snprintf(s, sizeof s, "ch %d  %d dBm", seen[i].channel, seen[i].rssi);
      M5.Display.setTextDatum(middle_right);
      M5.Display.drawString(s, W - 14, y + (ROW - 4) / 2);
    }
    drawButton(6, W - 12, "Rescan", TFT_DARKGREY);
    for (;;) {
      int tx, ty;
      if (!clicked(tx, ty)) { delay(10); continue; }
      if (ty >= BTN_Y) break;
      int i = (ty - ROW_Y) / ROW;
      if (ty >= ROW_Y && i < nSeen) {
        prefs.begin("coverage", false);
        prefs.putString("net", seen[i].name);
        prefs.end();
        ESP.restart();
      }
    }
  }
}

// ---- measuring ---------------------------------------------------------------------------
// A scan runs in the background; each one gives your network's strongest router heard.
static int recent[3], nRecent;                    // the last three scans
static int scans, missed;                      // missed: scans your network wasn't in

static void startScan() { WiFi.scanNetworks(true, false, true, SCAN_MS_PER_CHANNEL); }

static void checkScan() {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  if (n >= 0) {
    int best = -127, bestCh = 0;
    for (int i = 0; i < n; i++)
      if (WiFi.SSID(i) == myName && WiFi.RSSI(i) > best) { best = WiFi.RSSI(i); bestCh = WiFi.channel(i); }
    WiFi.scanDelete();
    scans++;
    if (best == -127) { best = -95; missed++; }   // not heard: counts as a dead spot
    if (nRecent == 3) memmove(recent, recent + 1, 2 * sizeof(int)), nRecent--;
    recent[nRecent++] = best;
    if (logging) Serial.printf("scan %d: %s %d dBm ch %d\n", scans, myName, best, bestCh);
  }
  startScan();
}

static int signalNow() {                           // average of the last three, -127 if none
  if (!nRecent) return -127;
  int s = 0;
  for (int i = 0; i < nRecent; i++) s += recent[i];
  return s / nRecent;
}

// What a signal is good for, roughly.
static const char *meaning(int dbm) {
  if (dbm >= -60) return "strong: anything works";
  if (dbm >= -67) return "good: video calls fine";
  if (dbm >= -72) return "fair: browsing, slow video";
  if (dbm >= -80) return "weak: drops out";
  return "dead spot";
}

static uint16_t colourOf(float dbm) {              // green to red, smoothly
  float t = constrain((dbm + 85) / 30, 0.0f, 1.0f);   // -85: 0, -55: 1
  uint8_t r = t < 0.5f ? 255 : (uint8_t)(255 * (1 - t) * 2);
  uint8_t g = t < 0.5f ? (uint8_t)(255 * t * 2) : 255;
  return M5.Display.color565(r, g, 40);
}

// ---- the map -----------------------------------------------------------------------------
struct Point { int16_t x, y; int8_t dbm; };
enum { MAXPOINTS = 60 };
static Point pts[MAXPOINTS];
static int nPts;

static void savePoints() {
  prefs.begin("coverage", false);
  prefs.putBytes("pts", pts, nPts * sizeof(Point));
  prefs.end();
}

// Each 6-pixel cell takes the signal of the dots near it, closer dots counting more (inverse
// distance squared), faded out further than 70 pixels from any dot.
static void drawMap() {
  canvas.fillSprite(TFT_BLACK);
  for (int x = 0; x < W; x += 20) canvas.drawFastVLine(x, 0, MAP_H, 0x18C3);
  for (int y = 0; y < MAP_H; y += 20) canvas.drawFastHLine(0, y, W, 0x18C3);
  if (nPts) {
    const int C = 6;
    for (int cy = 0; cy < MAP_H; cy += C)
      for (int cx = 0; cx < W; cx += C) {
        float wsum = 0, vsum = 0, nearest = 1e9;
        for (int i = 0; i < nPts; i++) {
          float dx = cx + C / 2 - pts[i].x, dy = cy + C / 2 - pts[i].y, d2 = dx * dx + dy * dy + 1;
          nearest = fminf(nearest, d2);
          wsum += 1 / d2;
          vsum += pts[i].dbm / d2;
        }
        if (nearest > 70 * 70) continue;
        uint16_t c = colourOf(vsum / wsum);
        float fade = 1 - sqrtf(nearest) / 70;       // dimmer away from the dots
        uint8_t r = ((c >> 11) & 31) * fade, g = ((c >> 5) & 63) * fade, b = (c & 31) * fade;
        canvas.fillRect(cx, cy, C, C, (r << 11) | (g << 5) | b);
      }
    canvas.setFont(&fonts::Font0);
    canvas.setTextDatum(middle_center);
    for (int i = 0; i < nPts; i++) {
      canvas.fillCircle(pts[i].x, pts[i].y, 9, TFT_BLACK);
      canvas.drawCircle(pts[i].x, pts[i].y, 9, colourOf(pts[i].dbm));
      char s[6];
      snprintf(s, sizeof s, "%d", -pts[i].dbm);
      canvas.setTextColor(TFT_WHITE);
      canvas.drawString(s, pts[i].x, pts[i].y + 1);
    }
  } else {
    canvas.setFont(&fonts::Font2);
    canvas.setTextDatum(middle_center);
    canvas.setTextColor(TFT_LIGHTGREY);
    canvas.drawString("The grid is your floor plan.", W / 2, MAP_H / 2 - 20);
    canvas.drawString("Walk somewhere, then tap", W / 2, MAP_H / 2);
    canvas.drawString("where you are on it.", W / 2, MAP_H / 2 + 18);
  }
  canvas.pushSprite(0, MAP_Y);
}

static void drawLive() {
  char l1[48], l2[48];
  int s = signalNow();
  int level = M5.Power.getBatteryLevel();
  snprintf(l1, sizeof l1, "%s", myName);
  if (s == -127) snprintf(l2, sizeof l2, "Listening...");
  else snprintf(l2, sizeof l2, "%d dBm, %s", s, meaning(s));
  uint16_t bg = s == -127 ? TFT_MAROON : TFT_NAVY;
  drawTop(l1, l2, bg);
  if (level > 0 && level <= 100) {                // battery: the CoreS3 SE has none, and reads 0
    char b[8];
    snprintf(b, sizeof b, "%d%%", level);
    M5.Display.setTextDatum(top_right);
    M5.Display.setFont(&fonts::Font2);
    M5.Display.drawString(b, W - 6, 6);
  }
  M5.Display.fillRect(W - 22, 26, 16, 14, s == -127 ? TFT_DARKGREY : colourOf(s));
}

static void drawButtons() {
  M5.Display.fillRect(0, BTN_Y, W, H - BTN_Y, TFT_BLACK);
  int w = (W - 24) / 3;
  drawButton(6, w, "Network", TFT_DARKGREY);
  drawButton(12 + w, w, "Undo", nPts ? TFT_DARKCYAN : 0x2104);
  drawButton(18 + 2 * w, w, "Clear", nPts ? TFT_MAROON : 0x2104);
}

// ---- main ----------------------------------------------------------------------------------
void setup() {
  M5.begin();
  Serial.begin(115200);
  M5.Display.setRotation(1);                      // portrait on the CoreS3, as the other demos
  W = M5.Display.width();
  H = M5.Display.height();
  M5.Display.fillScreen(TFT_BLACK);
  canvas.setPsram(true);
  canvas.createSprite(W, MAP_H);
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  prefs.begin("coverage", true);
  strlcpy(myName, prefs.getString("net", "").c_str(), sizeof myName);
  nPts = prefs.getBytes("pts", pts, sizeof pts) / sizeof(Point);
  prefs.end();
  if (!myName[0]) pickNetwork();
  drawLive();
  drawMap();
  drawButtons();
  startScan();
}

void loop() {
  static uint32_t lastLive;
  checkScan();
  int x, y;
  if (clicked(x, y)) {
    int w = (W - 24) / 3;
    if (y >= BTN_Y) {
      if (x < 6 + w) {                            // a new network: the old map goes
        while (WiFi.scanComplete() == WIFI_SCAN_RUNNING) delay(10);
        WiFi.scanDelete();
        nPts = 0;
        savePoints();
        pickNetwork();
      } else if (x < 12 + 2 * w) { if (nPts) nPts--; }
      else nPts = 0;
      savePoints();
      drawMap();
      drawButtons();
    } else if (y >= MAP_Y && y < MAP_Y + MAP_H) { // a dot where you are
      int s = signalNow();
      if (s != -127 && nPts < MAXPOINTS) {        // nothing until the first scan is in
        pts[nPts++] = {(int16_t)x, (int16_t)(y - MAP_Y), (int8_t)s};
        savePoints();
        if (logging) Serial.printf("point %d at %d,%d: %d dBm\n", nPts, x, y - MAP_Y, s);
      }
      drawMap();
      drawButtons();
    }
  }
  if (millis() - lastLive >= 1000) { lastLive = millis(); drawLive(); }
  delay(5);
}
