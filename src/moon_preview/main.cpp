// Moon table preview.
//
// Walks the moon table phase by phase and shows, for each step, what the lamp
// would do on that date: the phase and date on the ePaper, and the LED ring lit
// in that phase and colour. It is built from the lamp's own moon_table.cpp,
// moon_leds.cpp and settings.cpp (see [env:moon_preview] in platformio.ini), so
// it exercises exactly the code and colour rule the lamp runs.
//
// The table lists only new and full moons. Between them, the in-between phases
// are placed at a quarter, half and three quarters of the way to the next
// event - close enough to show which moon's colour each phase takes.
//
// Controls:
//   - advances every STEP_MS on its own
//   - press the button: next step now
//   - hold the button (1 s): jump to the next new moon
//
// If WiFi credentials are stored on the lamp it connects first, downloads the
// latest moon_table.json from GitHub and starts at today's phase; otherwise it
// uses the copy saved on the lamp (or the built-in one) and starts at the top.
// Flash lamp_v2 again over USB to return to normal; settings and the saved
// table are kept.

#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeMonoBold9pt7b.h>
#include <Fonts/FreeSerif12pt7b.h>

#include "moon_bitmaps.h"
#include "moon_leds.h"
#include "moon_phase.h"
#include "moon_table.h"
#include "settings.h"

GxEPD2_BW<GxEPD2_213_GDEY0213B74, GxEPD2_213_GDEY0213B74::HEIGHT>
    display(GxEPD2_213_GDEY0213B74(D1, D3, D0, D5));

static const uint8_t  BUTTON_GPIO   = D2;
static const uint32_t STEP_MS       = 6000;   // auto-advance interval
static const uint32_t HOLD_MS       = 1000;   // hold this long to skip a cycle
static const uint8_t  FULL_EVERY    = 8;      // full ePaper refresh every N steps
static const char*    TZ_PACIFIC    = "PST8PDT,M3.2.0,M11.1.0";

static const GFXfont* smallFont = &FreeMonoBold9pt7b;
static const GFXfont* largeFont = &FreeSerif12pt7b;

// One step per phase: four steps between each pair of consecutive events.
struct Step {
  MoonPhase phase;
  uint64_t  whenMs;
};

static size_t stepCount() {
  const size_t n = moonTableCount();
  return n < 2 ? 0 : (n - 1) * 4;
}

static Step stepAt(size_t s) {
  const MoonEvent* a = moonTableAt(s / 4);
  const MoonEvent* b = moonTableAt(s / 4 + 1);
  const uint8_t sub = s % 4;
  const bool fromNew = strcmp(a->phase, "New") == 0;
  static const MoonPhase AFTER_NEW[]  = {NEW_MOON, WAXING_CRESCENT, FIRST_QUARTER, WAXING_GIBBOUS};
  static const MoonPhase AFTER_FULL[] = {FULL_MOON, WANING_GIBBOUS, LAST_QUARTER, WANING_CRESCENT};
  Step st;
  st.phase  = fromNew ? AFTER_NEW[sub] : AFTER_FULL[sub];
  st.whenMs = a->utcMillis + (b->utcMillis - a->utcMillis) * sub / 4;
  return st;
}

static const char* phaseName(MoonPhase p) {
  switch (p) {
    case NEW_MOON:        return "New Moon";
    case WAXING_CRESCENT: return "Waxing Crescent";
    case FIRST_QUARTER:   return "First Quarter";
    case WAXING_GIBBOUS:  return "Waxing Gibbous";
    case FULL_MOON:       return "Full Moon";
    case WANING_GIBBOUS:  return "Waning Gibbous";
    case LAST_QUARTER:    return "Last Quarter";
    case WANING_CRESCENT: return "Waning Crescent";
    default:              return "?";
  }
}

// The moon disc, drawn the same way as the lamp's display (radius 16, so the
// gibbous masks in moon_bitmaps.h fit).
static void drawMoon(int16_t cx, int16_t cy, MoonPhase p) {
  const int16_t r = 16;
  display.fillCircle(cx, cy, r, GxEPD_BLACK);
  switch (p) {
    case NEW_MOON:        display.fillCircle(cx, cy, r - 2, GxEPD_WHITE); break;
    case WAXING_CRESCENT: display.fillCircle(cx - 10, cy, r + 1, GxEPD_WHITE); break;
    case FIRST_QUARTER:   display.fillRect(cx - r, cy - r, r, r * 2 + 1, GxEPD_WHITE); break;
    case WAXING_GIBBOUS:
      display.drawBitmap(cx - r - 1, cy - r, WAX_GIB_MASK_BITS, GIB_MASK_WIDTH, GIB_MASK_HEIGHT, GxEPD_WHITE);
      break;
    case WANING_GIBBOUS:
      display.drawBitmap(cx - r, cy - r, WAN_GIB_MASK_BITS, GIB_MASK_WIDTH, GIB_MASK_HEIGHT, GxEPD_WHITE);
      break;
    case LAST_QUARTER:    display.fillRect(cx + 1, cy - r, r, r * 2 + 1, GxEPD_WHITE); break;
    case WANING_CRESCENT: display.fillCircle(cx + 10, cy, r + 1, GxEPD_WHITE); break;
    default: break;
  }
}

static void showStep(size_t s, bool fullRefresh) {
  const Step st = stepAt(s);

  uint32_t rgb = 0;
  const char* moonName = nullptr;
  const bool tinted = moonTableColourForPhase(st.phase, st.whenMs, &rgb, &moonName);

  // LEDs: exactly what the lamp would show, lamp switched on.
  moonLedsApply(st.phase, tinted, rgb);
  moonLedsSetEnabled(true);

  // Text for the display.
  const time_t t = (time_t)(st.whenMs / 1000ULL);
  struct tm lt;
  localtime_r(&t, &lt);
  char dateLine[24];
  strftime(dateLine, sizeof(dateLine), "%a %b %d %Y", &lt);

  // Which named moon this phase belongs to: the full moon it grows toward, or
  // the one it is waning from.
  char moonLine[28];
  if (moonName != nullptr) {
    snprintf(moonLine, sizeof(moonLine), st.phase == FULL_MOON ? "%s Moon" : "to %s Moon", moonName);
  } else {
    const MoonEvent* prevFull = nullptr;
    const MoonEvent* nextFull = moonTableNextFull(st.whenMs);
    for (size_t i = 0; i < moonTableCount(); i++) {
      const MoonEvent* e = moonTableAt(i);
      if (e->utcMillis <= st.whenMs && strcmp(e->phase, "Full") == 0) prevFull = e;
    }
    if (st.phase == NEW_MOON && nextFull)
      snprintf(moonLine, sizeof(moonLine), "starts %s", nextFull->name);
    else if (prevFull)
      snprintf(moonLine, sizeof(moonLine), "from %s Moon", prevFull->name);
    else
      snprintf(moonLine, sizeof(moonLine), "-");
  }

  char colourLine[28];
  if (tinted) {
    snprintf(colourLine, sizeof(colourLine), "colour #%06X", (unsigned)rgb);
  } else if (st.phase == NEW_MOON || st.phase >= WANING_GIBBOUS) {
    snprintf(colourLine, sizeof(colourLine), "white (%s)", st.phase == NEW_MOON ? "new" : "waning");
  } else {
    snprintf(colourLine, sizeof(colourLine), "white (no colour)");
  }

  char footer[28];
  snprintf(footer, sizeof(footer), "%u/%u %s", (unsigned)s + 1, (unsigned)stepCount(),
           strncmp(moonTableSource(), "GitHub", 6) == 0 ? "GitHub" : "built-in");

  Serial.printf("[%u] %s  %-15s  %-18s %s\n", (unsigned)s + 1, dateLine, phaseName(st.phase),
                moonLine, colourLine);

  if (fullRefresh) display.setFullWindow();
  else display.setPartialWindow(0, 0, display.width(), display.height());
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    display.setTextColor(GxEPD_BLACK);

    display.setFont(smallFont);
    display.setCursor(2, 14);
    display.print(dateLine);

    display.setFont(largeFont);
    display.setCursor(2, 42);
    display.print(phaseName(st.phase));

    drawMoon(display.width() - 22, 50, st.phase);

    display.setFont(smallFont);
    display.setCursor(2, 70);
    display.print(moonLine);
    display.setCursor(2, 90);
    display.print(colourLine);
    display.setCursor(2, 116);
    display.print(footer);
  } while (display.nextPage());
}

static bool connectAndSync() {
  if (settings.wifiSsid[0] == '\0') return false;
  WiFi.begin(settings.wifiSsid, settings.wifiPassword);
  Serial.print("WiFi");
  for (int i = 0; i < 30 && WiFi.status() != WL_CONNECTED; i++) {
    delay(500);
    Serial.print(".");
  }
  Serial.println(WiFi.status() == WL_CONNECTED ? " connected" : " failed");
  if (WiFi.status() != WL_CONNECTED) return false;

  configTzTime(TZ_PACIFIC, "pool.ntp.org");
  struct tm tmp;
  for (int i = 0; i < 20 && !getLocalTime(&tmp, 200); i++) {}
  return true;
}

// Button: polled, with a 40 ms debounce. Returns 1 for a short press, 2 for a
// hold (fired once, as soon as HOLD_MS is reached), 0 for nothing.
static int pollButton() {
  static bool     down = false, holdFired = false;
  static uint32_t changedAt = 0, downAt = 0;
  static int      lastRaw = HIGH;
  const int raw = digitalRead(BUTTON_GPIO);
  const uint32_t now = millis();
  if (raw != lastRaw) { lastRaw = raw; changedAt = now; }
  if (now - changedAt < 40) return 0;

  if (!down && raw == LOW) { down = true; holdFired = false; downAt = now; }
  if (down && raw == LOW && !holdFired && now - downAt >= HOLD_MS) { holdFired = true; return 2; }
  if (down && raw == HIGH) { down = false; return holdFired ? 0 : 1; }
  return 0;
}

static size_t current = 0;
static uint32_t lastStepAt = 0;
static uint8_t sinceFull = 0;

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\nMoon table preview");

  setenv("TZ", TZ_PACIFIC, 1);
  tzset();

  pinMode(BUTTON_GPIO, INPUT_PULLUP);
  moonLedsBegin();

  display.init(115200);
  display.setRotation(1);

  settingsBegin();
  moonTableBegin();
  const bool online = connectAndSync();
  if (online) moonTableRefresh();
  WiFi.disconnect(true);   // nothing else needs the network

  if (stepCount() == 0) {
    Serial.println("Moon table has fewer than two events - nothing to preview");
    return;
  }

  // Start at today's phase if the clock is set, otherwise at the beginning.
  const time_t now = time(nullptr);
  if (online && now > 1700000000) {
    const uint64_t nowMs = (uint64_t)now * 1000ULL;
    for (size_t s = 0; s + 1 < stepCount(); s++) {
      if (stepAt(s + 1).whenMs > nowMs) { current = s; break; }
    }
  }
  Serial.printf("Table from %s, %u events, %u steps; starting at step %u\n",
                moonTableSource(), (unsigned)moonTableCount(), (unsigned)stepCount(),
                (unsigned)current + 1);
  showStep(current, true);
  lastStepAt = millis();
}

void loop() {
  const size_t n = stepCount();
  if (n == 0) { delay(1000); return; }

  const int btn = pollButton();
  bool advance = false;
  if (btn == 1) {
    current = (current + 1) % n;
    advance = true;
  } else if (btn == 2) {
    // Jump to the next new moon step.
    do { current = (current + 1) % n; } while (stepAt(current).phase != NEW_MOON);
    advance = true;
  } else if (millis() - lastStepAt >= STEP_MS) {
    current = (current + 1) % n;
    advance = true;
  }

  if (advance) {
    const bool full = ++sinceFull >= FULL_EVERY;
    if (full) sinceFull = 0;
    showStep(current, full);
    lastStepAt = millis();
  }
  delay(5);
}
